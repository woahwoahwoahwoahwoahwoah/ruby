#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <vector>

#include "network.hpp"

namespace maia {

struct Settings {
  int rating = 1500;
  int opponent = 1500;
  double temperature = 0;  // 0 plays the likeliest move, 1 plays every move as often as people do.
  double topP = 1;         // Only the likeliest moves that together reach this share are played.
  int lines = 5;           // Moves to report.
  bool history = true;     // Whether the network sees the positions before the current one.
};

struct Limits {
  int depth = 6;           // Half-moves in the reported lines.
  std::int64_t nodes = 0;  // Positions to calculate, 0 for as many as it takes.
  std::function<bool()> stopped;
};

struct Candidate {
  double probability = 0;
  double win = 0;
  double draw = 0;
  double loss = 0;
  std::vector<Move> line;  // The move and what people are likely to play after it.
};

struct Report {
  int depth = 0;
  std::int64_t nodes = 0;
  std::vector<Candidate> candidates;  // The chosen move first, then the likeliest others.
};

// Chooses moves as the original Maia-3 program does, by how likely people are to play them.
class Player {
 public:
  using Publish = std::function<void(const Report&)>;

  void seed(std::uint64_t value) { random_.seed(value); }

  // The last position of the game is the one to move in. Empty when no move is possible.
  std::optional<Move> choose(Network& network, const std::vector<Board>& game, const Settings& settings,
                             const Limits& limits, const Publish& publish);

 private:
  void pick(std::vector<Reply>& replies, const Settings& settings);

  std::mt19937_64 random_{std::random_device{}()};
};

}  // namespace maia
