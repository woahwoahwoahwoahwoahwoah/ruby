#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace ruby {

// A child process driven line by line through its standard input and output.
class Subprocess {
 public:
  explicit Subprocess(const std::string& command);
  ~Subprocess();
  Subprocess(const Subprocess&) = delete;
  Subprocess& operator=(const Subprocess&) = delete;

  bool started() const { return started_; }
  bool write_line(std::string line);
  // Empty when the timeout expires or the output has ended.
  std::optional<std::string> read_line(std::chrono::milliseconds timeout);

 private:
  struct Native;

  void pump_output();
  int read_some(char* buffer, int size);
  void close_input();
  void terminate(std::chrono::milliseconds grace);

  std::unique_ptr<Native> native_;
  bool started_ = false;
  std::thread reader_;
  std::mutex mutex_;
  std::condition_variable arrived_;
  std::deque<std::string> lines_;
  bool ended_ = false;
};

struct UciReply {
  std::string best;
  std::string ponder;
  // Mate scores are mapped onto +-(MateScore - distance in moves).
  int score = 0;
  int depth = 0;
  std::uint64_t nodes = 0;
  std::int64_t timeMs = 0;
};

class UciClient {
 public:
  static constexpr int MateScore = 100000;

  explicit UciClient(const std::string& command) : process_(command) {}
  ~UciClient() { send("quit"); }

  bool initialise();
  void set_option(const std::string& name, const std::string& value);
  bool new_game();
  bool ready();
  void send(const std::string& line) { process_.write_line(line); }
  // Waits for bestmove; empty when the engine crashes or stays silent for too long.
  std::optional<UciReply> wait_for_move(std::chrono::milliseconds timeout);

 private:
  bool wait_for(const std::string& token, std::chrono::milliseconds timeout);

  Subprocess process_;
};

}  // namespace ruby
