#include "uci_client.hpp"

#include <filesystem>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace ruby {

namespace {

using std::chrono::milliseconds;
using SteadyClock = std::chrono::steady_clock;

// Handles are inheritable while a child is being created, so creation is serialised.
std::mutex creationMutex;

// Existing files are started by their full path; anything else is left to the system.
std::string command_line(const std::string& command) {
  std::error_code ignored;
  if (!std::filesystem::is_regular_file(command, ignored)) return command;
  return '"' + std::filesystem::absolute(command).string() + '"';
}

}  // namespace

#ifdef _WIN32

struct Subprocess::Native {
  HANDLE process = nullptr;
  HANDLE job = nullptr;
  HANDLE input = nullptr;
  HANDLE output = nullptr;
};

Subprocess::Subprocess(const std::string& command) : native_(std::make_unique<Native>()) {
  {
    const std::lock_guard lock(creationMutex);
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE childInput = nullptr;
    HANDLE childOutput = nullptr;
    if (!CreatePipe(&childInput, &native_->input, &inherit, 0)) return;
    if (!CreatePipe(&native_->output, &childOutput, &inherit, 0)) return;
    SetHandleInformation(native_->input, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(native_->output, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = childInput;
    startup.hStdOutput = childOutput;
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION info{};
    std::string line = command_line(command);
    started_ = CreateProcessA(nullptr, line.data(), nullptr, nullptr, TRUE,
                              CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &startup, &info);
    CloseHandle(childInput);
    CloseHandle(childOutput);
    if (!started_) return;

    // The job ends the child if this process disappears without cleaning up.
    native_->process = info.hProcess;
    native_->job = CreateJobObjectA(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(native_->job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    AssignProcessToJobObject(native_->job, native_->process);
    ResumeThread(info.hThread);
    CloseHandle(info.hThread);
  }
  reader_ = std::thread([this] { pump_output(); });
}

int Subprocess::read_some(char* buffer, int size) {
  DWORD count = 0;
  return ReadFile(native_->output, buffer, DWORD(size), &count, nullptr) ? int(count) : 0;
}

bool Subprocess::write_line(std::string line) {
  if (!native_->input) return false;
  line += '\n';
  DWORD count = 0;
  return WriteFile(native_->input, line.data(), DWORD(line.size()), &count, nullptr) &&
         count == line.size();
}

void Subprocess::close_input() {
  if (native_->input) CloseHandle(native_->input);
  native_->input = nullptr;
}

void Subprocess::terminate(milliseconds grace) {
  if (native_->process) {
    if (WaitForSingleObject(native_->process, DWORD(grace.count())) != WAIT_OBJECT_0) {
      TerminateProcess(native_->process, 1);
      WaitForSingleObject(native_->process, 2000);
    }
    CloseHandle(native_->process);
  }
  if (native_->job) CloseHandle(native_->job);
  if (reader_.joinable()) reader_.join();
  if (native_->output) CloseHandle(native_->output);
}

#else

struct Subprocess::Native {
  pid_t process = -1;
  int input = -1;
  int output = -1;
};

Subprocess::Subprocess(const std::string& command) : native_(std::make_unique<Native>()) {
  {
    const std::lock_guard lock(creationMutex);
    std::signal(SIGPIPE, SIG_IGN);
    int toChild[2];
    int fromChild[2];
    if (pipe(toChild) != 0) return;
    if (pipe(fromChild) != 0) return;
    const std::string shellCommand = "exec " + command_line(command);
    native_->process = fork();
    if (native_->process == 0) {
      dup2(toChild[0], STDIN_FILENO);
      dup2(fromChild[1], STDOUT_FILENO);
      for (int fd : {toChild[0], toChild[1], fromChild[0], fromChild[1]}) close(fd);
      execl("/bin/sh", "sh", "-c", shellCommand.c_str(), static_cast<char*>(nullptr));
      _exit(127);
    }
    close(toChild[0]);
    close(fromChild[1]);
    native_->input = toChild[1];
    native_->output = fromChild[0];
    started_ = native_->process > 0;
    if (!started_) return;
  }
  reader_ = std::thread([this] { pump_output(); });
}

int Subprocess::read_some(char* buffer, int size) {
  return int(read(native_->output, buffer, std::size_t(size)));
}

bool Subprocess::write_line(std::string line) {
  if (native_->input < 0) return false;
  line += '\n';
  return write(native_->input, line.data(), line.size()) == ssize_t(line.size());
}

void Subprocess::close_input() {
  if (native_->input >= 0) close(native_->input);
  native_->input = -1;
}

void Subprocess::terminate(milliseconds grace) {
  if (native_->process > 0) {
    const auto deadline = SteadyClock::now() + grace;
    bool exited = false;
    while (!(exited = waitpid(native_->process, nullptr, WNOHANG) != 0) && SteadyClock::now() < deadline)
      std::this_thread::sleep_for(milliseconds(5));
    if (!exited) {
      kill(native_->process, SIGKILL);
      waitpid(native_->process, nullptr, 0);
    }
  }
  if (reader_.joinable()) reader_.join();
  if (native_->output >= 0) close(native_->output);
}

#endif

Subprocess::~Subprocess() {
  close_input();
  terminate(milliseconds(1000));
}

void Subprocess::pump_output() {
  std::string pending;
  char buffer[4096];
  for (int count; (count = read_some(buffer, sizeof(buffer))) > 0;) {
    pending.append(buffer, std::size_t(count));
    std::size_t begin = 0;
    const std::lock_guard lock(mutex_);
    for (std::size_t end; (end = pending.find('\n', begin)) != std::string::npos; begin = end + 1) {
      std::string line = pending.substr(begin, end - begin);
      if (!line.empty() && line.back() == '\r') line.pop_back();
      lines_.push_back(std::move(line));
    }
    pending.erase(0, begin);
    arrived_.notify_one();
  }
  const std::lock_guard lock(mutex_);
  ended_ = true;
  arrived_.notify_one();
}

std::optional<std::string> Subprocess::read_line(milliseconds timeout) {
  std::unique_lock lock(mutex_);
  arrived_.wait_for(lock, timeout, [this] { return !lines_.empty() || ended_; });
  if (lines_.empty()) return std::nullopt;
  std::string line = std::move(lines_.front());
  lines_.pop_front();
  return line;
}

bool UciClient::wait_for(const std::string& token, milliseconds timeout) {
  const auto deadline = SteadyClock::now() + timeout;
  while (true) {
    const auto left = std::chrono::duration_cast<milliseconds>(deadline - SteadyClock::now());
    if (left.count() <= 0) return false;
    const auto line = process_.read_line(left);
    if (!line) return false;
    if (*line == token) return true;
  }
}

bool UciClient::initialise() {
  if (!process_.started()) return false;
  send("uci");
  return wait_for("uciok", milliseconds(120000));
}

void UciClient::set_option(const std::string& name, const std::string& value) {
  send("setoption name " + name + " value " + value);
}

bool UciClient::ready() {
  send("isready");
  return wait_for("readyok", milliseconds(60000));
}

bool UciClient::new_game() {
  send("ucinewgame");
  return ready();
}

std::optional<UciReply> UciClient::wait_for_move(milliseconds timeout) {
  UciReply reply;
  const auto deadline = SteadyClock::now() + timeout;
  while (true) {
    const auto left = std::chrono::duration_cast<milliseconds>(deadline - SteadyClock::now());
    if (left.count() <= 0) return std::nullopt;
    const auto line = process_.read_line(left);
    if (!line) return std::nullopt;

    std::istringstream words(*line);
    std::string word;
    words >> word;
    if (word == "bestmove") {
      words >> reply.best;
      if (words >> word && word == "ponder") words >> reply.ponder;
      return reply;
    }
    if (word != "info") continue;
    while (words >> word) {
      if (word == "string" || word == "pv") break;
      if (word == "depth") {
        words >> reply.depth;
      } else if (word == "nodes") {
        words >> reply.nodes;
      } else if (word == "time") {
        words >> reply.timeMs;
      } else if (word == "score") {
        int value = 0;
        words >> word >> value;
        if (word == "cp") reply.score = value;
        if (word == "mate") reply.score = value > 0 ? MateScore - value : -MateScore - value;
      }
    }
  }
}

}  // namespace ruby
