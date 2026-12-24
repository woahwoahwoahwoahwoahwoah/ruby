#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <iosfwd>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "player.hpp"

namespace maia {

// Speaks UCI, with the option names of the original Maia-3 program where it has them.
class Uci {
 public:
  Uci(std::istream& in, std::ostream& out, std::filesystem::path models);
  ~Uci();

  // Follows commands until "quit" or the end of the input.
  void run();

 private:
  // What a loaded model depends on.
  struct Setup {
    std::string model = "23M";
    std::string device = "Auto";
    int threads = 1;
    bool operator==(const Setup&) const = default;
  };

  void listen();
  void identify();
  void set_option(std::istream& words);
  void set_position(std::istream& words);
  void go(std::istream& words, int number);
  void show(const Report& report, std::chrono::steady_clock::time_point start);
  bool prepare();
  void send(const std::string& text);

  std::istream& in_;
  std::ostream& out_;
  std::filesystem::path models_;

  Setup wanted_;
  Setup loaded_;
  std::optional<Network> network_;
  Player player_;
  Settings settings_;
  std::vector<Board> game_;

  // Commands arrive on a thread of their own, so that "stop" is noticed during a calculation. It ends
  // all searches asked for before it, which are counted for that purpose.
  std::mutex mutex_;
  std::condition_variable arrived_;
  std::deque<std::string> commands_;
  std::atomic<int> stopped_ = 0;
  std::thread listener_;
};

}  // namespace maia
