#pragma once

#include <optional>

#include "chess/position.hpp"

namespace ruby::endgame {

inline constexpr int NormalScale = 64;
inline constexpr Value KnownWin = 5000;

std::optional<Value> evaluate(const Position& pos);

int scale(const Position& pos, Color strong);

bool kpk_is_win(Square strongKing, Square pawn, Square weakKing, bool strongToMove);

}
