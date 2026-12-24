#pragma once

#include <cstdint>

#include "chess/position.hpp"
#include "chess/types.hpp"

namespace ruby {

// Noisy holds captures and queen promotions; Quiet holds everything else.
enum class MoveSet { All, Noisy, Quiet };

// Writes strictly legal moves and returns the end of the list.
template <MoveSet Set>
ScoredMove* generate_moves(const Position& pos, ScoredMove* out);

template <MoveSet Set>
class MoveList {
 public:
  explicit MoveList(const Position& pos) : end_(generate_moves<Set>(pos, moves_)) {}

  const ScoredMove* begin() const { return moves_; }
  const ScoredMove* end() const { return end_; }
  int size() const { return int(end_ - moves_); }
  Move operator[](int index) const { return moves_[index].move; }
  bool contains(Move m) const {
    for (const ScoredMove& entry : *this)
      if (entry.move == m) return true;
    return false;
  }

 private:
  ScoredMove moves_[MaxMoves];
  ScoredMove* end_;
};

using LegalMoves = MoveList<MoveSet::All>;

std::uint64_t perft(Position& pos, int depth);

}  // namespace ruby
