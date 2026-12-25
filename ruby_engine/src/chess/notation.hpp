#pragma once

#include <string>
#include <string_view>

#include "chess/position.hpp"

namespace ruby {

std::string to_string(Square s);
std::string to_uci(Move m);
std::string to_san(const Position& pos, Move m);

Move parse_uci(const Position& pos, std::string_view text);
Move parse_san(const Position& pos, std::string_view text);

}
