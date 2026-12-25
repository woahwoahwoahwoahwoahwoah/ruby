#pragma once

#include <cstdint>

namespace ruby {

struct Handicap {
  std::uint64_t nodes = 0;
  double error = 0;
};

constexpr int LowestRating = 1000;
constexpr int HighestRating = 3000;

Handicap handicap_for(int rating);

}
