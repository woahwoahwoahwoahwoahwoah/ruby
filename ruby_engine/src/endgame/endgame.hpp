#pragma once

#include <optional>

#include "chess/position.hpp"

namespace ruby::endgame {

inline constexpr int NormalScale = 64;
// Scores from here on mean the ending is won and say how close the mate is.
inline constexpr Value KnownWin = 5000;

// Scores material configurations that need specialised knowledge, from the side to move.
std::optional<Value> evaluate(const Position& pos);

// Share of an endgame advantage the stronger side can expect to convert, out of NormalScale.
int scale(const Position& pos, Color strong);

// King and pawn against king, seen from the side with the pawn moving up the board.
bool kpk_is_win(Square strongKing, Square pawn, Square weakKing, bool strongToMove);

}  // namespace ruby::endgame
