#pragma once

#include <cstdint>

namespace ruby {

// How the engine holds back to play at a rating below its own.
struct Handicap {
  std::uint64_t nodes = 0;  // Positions it may look at for a move, 0 for no limit.
  int candidates = 1;       // Moves it chooses among.
  double error = 0;         // How far it typically misjudges each of them, in centipawns.
};

constexpr int LowestRating = 1000;
constexpr int HighestRating = 3000;

// The ratings are those of Stockfish's UCI_Elo, against which the engine was measured.
Handicap handicap_for(int rating);

}  // namespace ruby
