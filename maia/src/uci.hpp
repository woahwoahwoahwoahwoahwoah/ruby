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

class Uci {
 public:
  Uci(std::istream& in, std::ostream& out, std::filesystem::path models);
  ~Uci();

  void run();

 private:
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

  std::mutex mutex_;
  std::condition_variable arrived_;
  std::deque<std::string> commands_;
  std::atomic<int> stopped_ = 0;
  std::thread listener_;
};

}
