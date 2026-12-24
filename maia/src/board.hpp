#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace maia {

struct Move {
  int from = 0;
  int to = 0;
  char promotion = 0;  // q, r, b or n

  bool operator==(const Move&) const = default;
};

std::string to_string(const Move& move);

// Squares run from a1 = 0 to h8 = 63. White's pawn, knight, bishop, rook, queen and king are the
// numbers 1 to 6, Black's are the same numbers below zero, and an empty square is 0.
class Board {
 public:
  static constexpr const char* Start = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

  // Empty when the text is no position that can be played.
  static std::optional<Board> from_fen(std::string_view fen);

  int piece_on(int square) const { return squares_[std::size_t(square)]; }
  bool white_to_move() const { return side_ > 0; }
  bool in_check() const;

  std::vector<Move> legal_moves() const;
  std::optional<Move> find_move(std::string_view text) const;
  void play(const Move& move);

  // No mate is possible any more, or no capture and no pawn move for fifty moves.
  bool dead() const;
  // Equal in the sense of the repetition rule.
  bool operator==(const Board& other) const;

 private:
  bool attacked(int square, int by) const;
  int king_square(int side) const;
  void add_pawn_moves(int from, std::vector<Move>& moves) const;
  void add_castling(std::vector<Move>& moves) const;

  std::array<std::int8_t, 64> squares_{};
  int side_ = 1;
  int castling_ = 0;     // One bit each for K, Q, k and q.
  int enPassant_ = -1;   // Set only while a pawn stands ready to capture there.
  int quietMoves_ = 0;
};

}  // namespace maia
