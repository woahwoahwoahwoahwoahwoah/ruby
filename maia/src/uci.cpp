#include "uci.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <istream>
#include <limits>
#include <ostream>
#include <sstream>

namespace maia {

namespace {

using Clock = std::chrono::steady_clock;

constexpr const char* Models[] = {"5M", "23M", "79M"};
constexpr const char* Devices[] = {"Auto", "CPU", "GPU"};

std::string lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return text;
}

int whole(const std::string& text, int least, int most, int otherwise) {
  std::istringstream in(text);
  int value;
  return in >> value ? std::clamp(value, least, most) : otherwise;
}

double decimal(const std::string& text, double least, double most, double otherwise) {
  std::istringstream in(text);
  double value;
  return in >> value ? std::clamp(value, least, most) : otherwise;
}

template <std::size_t N>
std::string one_of(const char* const (&choices)[N], const std::string& text, const std::string& otherwise) {
  for (const char* choice : choices)
    if (lower(choice) == lower(text)) return choice;
  return otherwise;
}

template <std::size_t N>
std::string list(const char* const (&choices)[N]) {
  std::string text;
  for (const char* choice : choices) text += std::string(" var ") + choice;
  return text;
}

}  // namespace

Uci::Uci(std::istream& in, std::ostream& out, std::filesystem::path models)
    : in_(in), out_(out), models_(std::move(models)), game_{*Board::from_fen(Board::Start)} {
  wanted_.threads = std::clamp(int(std::thread::hardware_concurrency()) / 2, 1, 8);
}

Uci::~Uci() {
  if (listener_.joinable()) listener_.join();
}

void Uci::send(const std::string& text) { out_ << text << std::endl; }

void Uci::listen() {
  int searches = 0;
  for (std::string line; std::getline(in_, line);) {
    const std::string word = line.substr(0, line.find_first_of(" \r"));
    if (word == "go") ++searches;
    if (word == "stop") {
      stopped_ = searches;
      stopped_.notify_one();
    }
    if (word == "quit") break;
    const std::lock_guard lock(mutex_);
    commands_.push_back(line);
    arrived_.notify_one();
  }
  stopped_ = std::numeric_limits<int>::max();
  stopped_.notify_one();
  const std::lock_guard lock(mutex_);
  commands_.push_back("quit");
  arrived_.notify_one();
}

void Uci::run() {
  listener_ = std::thread(&Uci::listen, this);
  int searches = 0;
  for (;;) {
    std::unique_lock lock(mutex_);
    arrived_.wait(lock, [this] { return !commands_.empty(); });
    std::istringstream words(commands_.front());
    commands_.pop_front();
    lock.unlock();

    std::string word;
    words >> word;
    if (word == "quit") return;
    if (word == "uci") identify();
    if (word == "isready") {
      prepare();
      send("readyok");
    }
    if (word == "setoption") set_option(words);
    if (word == "position") set_position(words);
    if (word == "go") go(words, ++searches);
  }
}

void Uci::identify() {
  const Settings standard;
  send("id name Maia-3");
  send("id author CSSLab, University of Toronto (models); this program is part of Ruby");
  send("option name Model type combo default " + Setup().model + list(Models));
  send("option name Device type combo default " + Setup().device + list(Devices));
  send("option name Threads type spin default " + std::to_string(wanted_.threads) + " min 1 max 64");
  for (const char* name : {"Elo", "SelfElo", "OppoElo"})
    send(std::string("option name ") + name + " type spin default " + std::to_string(standard.rating) +
         " min 0 max 5000");
  send("option name Temperature type string default 0");
  send("option name TopP type string default 1");
  send("option name MultiPV type spin default " + std::to_string(standard.lines) + " min 1 max 20");
  send("option name History type check default true");
  send("option name Seed type spin default 0 min 0 max 2147483647");
  send("uciok");
}

void Uci::set_option(std::istream& words) {
  std::string word, name, value;
  bool inValue = false;
  words >> word;
  while (words >> word) {
    if (word == "value" && !inValue) {
      inValue = true;
      continue;
    }
    std::string& text = inValue ? value : name;
    text += (text.empty() ? "" : " ") + word;
  }
  name = lower(name);
  if (name == "model") wanted_.model = one_of(Models, value, wanted_.model);
  if (name == "device") wanted_.device = one_of(Devices, value, wanted_.device);
  if (name == "threads") wanted_.threads = whole(value, 1, 64, wanted_.threads);
  if (name == "elo" || name == "selfelo") settings_.rating = whole(value, 0, 5000, settings_.rating);
  if (name == "elo" || name == "oppoelo") settings_.opponent = whole(value, 0, 5000, settings_.opponent);
  if (name == "temperature") settings_.temperature = decimal(value, 0, 10, settings_.temperature);
  if (name == "topp") settings_.topP = decimal(value, 0, 1, settings_.topP);
  if (name == "multipv") settings_.lines = whole(value, 1, 20, settings_.lines);
  if (name == "history") settings_.history = lower(value) == "true";
  if (name == "seed") player_.seed(std::uint64_t(whole(value, 0, std::numeric_limits<int>::max(), 0)));
}

void Uci::set_position(std::istream& words) {
  std::string word, fen;
  words >> word;
  if (word == "startpos") {
    fen = Board::Start;
    words >> word;
  } else {
    while (words >> word && word != "moves") fen += word + ' ';
  }
  const auto board = Board::from_fen(fen);
  if (!board) {
    send("info string error This position cannot be played: " + fen);
    return;
  }
  game_ = {*board};
  while (words >> word) {
    const auto move = game_.back().find_move(word);
    if (!move) {
      send("info string error This move is not possible: " + word);
      return;
    }
    game_.push_back(game_.back());
    game_.back().play(*move);
  }
}

// Loads the chosen model unless it is in place already, and says what is used or what went wrong.
bool Uci::prepare() {
  if (network_ && loaded_ == wanted_) return true;
  network_.reset();
  const std::filesystem::path file = models_ / ("maia3-" + lower(wanted_.model) + ".pt");
  const auto card = Network::graphics_card(wanted_.device == "GPU");
  std::string trouble;
  if (wanted_.device == "GPU" && !card) trouble = "no graphics card was found";
  if (wanted_.device != "CPU" && card) {
    try {
      network_.emplace(file, wanted_.threads, card);
    } catch (const std::exception& error) {
      trouble = error.what();
    }
  }
  const bool graphics = network_.has_value();
  if (!graphics) {
    if (!trouble.empty()) send("info string The graphics card is not used: " + trouble);
    try {
      network_.emplace(file, wanted_.threads);
    } catch (const std::exception& error) {
      send("info string error The model Maia3-" + wanted_.model + " cannot be used: " + error.what());
      return false;
    }
  }
  loaded_ = wanted_;
  send("info string using Maia3-" + wanted_.model + " on " + (graphics ? "GPU" : "CPU"));
  return true;
}

void Uci::go(std::istream& words, int number) {
  const Clock::time_point start = Clock::now();
  Limits limits;
  bool infinite = false;
  double time = 0;
  double increment = 0;
  double budget = 0;
  const bool white = game_.back().white_to_move();
  for (std::string word; words >> word;) {
    if (word == "infinite") infinite = true;
    if (word == "depth") words >> limits.depth;
    if (word == "nodes") words >> limits.nodes;
    if (word == "movetime") words >> budget;
    if (word == (white ? "wtime" : "btime")) words >> time;
    if (word == (white ? "winc" : "binc")) words >> increment;
  }
  if (time > 0) budget = time / 40 + increment / 2;
  limits.stopped = [&, end = start + std::chrono::milliseconds(std::int64_t(budget))] {
    return stopped_ >= number || (budget > 0 && Clock::now() >= end);
  };

  std::optional<Move> best;
  if (prepare()) {
    try {
      best = player_.choose(*network_, game_, settings_, limits,
                            [&](const Report& report) { show(report, start); });
    } catch (const std::exception& error) {
      // A graphics card can disappear at any time, for example when its driver is updated.
      network_.reset();
      send(std::string("info string error Maia-3 stopped calculating: ") + error.what());
    }
  }
  if (infinite)
    for (int seen = stopped_; seen < number; seen = stopped_) stopped_.wait(seen);
  send("bestmove " + (best ? to_string(*best) : "0000"));
}

// The score is what the original program reports for the sake of chess interfaces: how much likelier a
// win is than a loss, in thousandths. It is no evaluation in pawns.
void Uci::show(const Report& report, Clock::time_point start) {
  const auto time = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
  std::ostringstream text;
  for (std::size_t i = 0; i < report.candidates.size(); ++i) {
    const Candidate& candidate = report.candidates[i];
    const long win = std::lround(1000 * candidate.win);
    const long loss = std::min(std::lround(1000 * candidate.loss), 1000 - win);
    text << "info depth " << report.depth << " multipv " << i + 1 << " score cp " << win - loss;
    if (candidate.win + candidate.draw + candidate.loss > 0)
      text << " wdl " << win << ' ' << 1000 - win - loss << ' ' << loss;
    text << " policy " << candidate.probability << " nodes " << report.nodes << " time " << time << " pv";
    for (const Move& move : candidate.line) text << ' ' << to_string(move);
    text << '\n';
  }
  out_ << text.str() << std::flush;
}

}  // namespace maia
