#include "engine/strength.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace ruby {

namespace {

struct Level {
  int rating;
  double nodes;
  double error;
};

// Measured in matches against Stockfish at these ratings.
constexpr Level Levels[] = {
    {1000, 60, 300},  {1200, 250, 138},  {1500, 600, 45},    {1800, 2200, 29},
    {2100, 3600, 28}, {2400, 10000, 24}, {2700, 30000, 14},  {3000, 250000, 4},
};
constexpr int Candidates = 4;

}  // namespace

Handicap handicap_for(int rating) {
  rating = std::clamp(rating, LowestRating, HighestRating);
  const Level* above = std::begin(Levels) + 1;
  while (above->rating < rating) ++above;
  const Level* below = above - 1;
  const double way = double(rating - below->rating) / (above->rating - below->rating);
  // Each doubling of the work is worth about the same, hence the geometric mean.
  return {.nodes = std::uint64_t(below->nodes * std::pow(above->nodes / below->nodes, way)),
          .candidates = Candidates,
          .error = below->error + (above->error - below->error) * way};
}

}  // namespace ruby
