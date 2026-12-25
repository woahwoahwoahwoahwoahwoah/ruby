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

constexpr Level Levels[] = {
    {1000, 60, 300},  {1200, 250, 138},  {1500, 600, 45},    {1800, 2200, 29},
    {2100, 3600, 28}, {2400, 10000, 24}, {2700, 30000, 14},  {3000, 250000, 4},
};

}

Handicap handicap_for(int rating) {
  rating = std::clamp(rating, LowestRating, HighestRating);
  const Level* above = std::begin(Levels) + 1;
  while (above->rating < rating) ++above;
  const Level* below = above - 1;
  const double way = double(rating - below->rating) / (above->rating - below->rating);
  return {.nodes = std::uint64_t(below->nodes * std::pow(above->nodes / below->nodes, way)),
          .error = below->error + (above->error - below->error) * way};
}

}
