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
  double temperature = 0;
  double topP = 1;
  int lookAhead = 0;
  int lines = 5;
  bool history = true;
};

struct Limits {
  int depth = 6;
  std::int64_t nodes = 0;
  std::function<bool()> stopped;
};

struct Candidate {
  double probability = 0;
  double win = 0;
  double draw = 0;
  double loss = 0;
  std::vector<Move> line;
};

struct Report {
  int depth = 0;
  int lookAhead = 0;
  std::int64_t nodes = 0;
  std::vector<Candidate> candidates;
};

class Player {
 public:
  using Publish = std::function<void(const Report&)>;

  void seed(std::uint64_t value) { random_.seed(value); }

  std::optional<Move> choose(Network& network, const std::vector<Board>& game, const Settings& settings,
                             const Limits& limits, const Publish& publish);

 private:
  std::size_t pick(const std::vector<double>& weights, const Settings& settings);

  std::mt19937_64 random_{std::random_device{}()};
};

}
