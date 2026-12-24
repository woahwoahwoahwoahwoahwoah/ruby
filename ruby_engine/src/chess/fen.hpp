#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "chess/position.hpp"

namespace ruby {

inline constexpr std::string_view StartFen =
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

// Accepts full FEN as well as the four-field form used by EPD.
std::optional<Position> parse_fen(std::string_view fen, std::string* error = nullptr);
std::string to_fen(const Position& pos);

}  // namespace ruby
