#pragma once

#include <cstdint>

namespace ruby {

using Bitboard = std::uint64_t;
using Key = std::uint64_t;
using Value = int;

inline constexpr int MaxMoves = 256;
inline constexpr int MaxPly = 246;

enum Color : int { White, Black, ColorNb };

enum PieceType : int { NoPieceType, Pawn, Knight, Bishop, Rook, Queen, King, PieceTypeNb };

enum Piece : int {
  NoPiece,
  WhitePawn,
  WhiteKnight,
  WhiteBishop,
  WhiteRook,
  WhiteQueen,
  WhiteKing,
  BlackPawn = 9,
  BlackKnight,
  BlackBishop,
  BlackRook,
  BlackQueen,
  BlackKing,
  PieceNb = 16
};

enum File : int { FileA, FileB, FileC, FileD, FileE, FileF, FileG, FileH, FileNb };
enum Rank : int { Rank1, Rank2, Rank3, Rank4, Rank5, Rank6, Rank7, Rank8, RankNb };

// clang-format off
enum Square : int {
  A1, B1, C1, D1, E1, F1, G1, H1,
  A2, B2, C2, D2, E2, F2, G2, H2,
  A3, B3, C3, D3, E3, F3, G3, H3,
  A4, B4, C4, D4, E4, F4, G4, H4,
  A5, B5, C5, D5, E5, F5, G5, H5,
  A6, B6, C6, D6, E6, F6, G6, H6,
  A7, B7, C7, D7, E7, F7, G7, H7,
  A8, B8, C8, D8, E8, F8, G8, H8,
  NoSquare,
  SquareNb = 64
};
// clang-format on

enum Direction : int {
  North = 8,
  South = -8,
  East = 1,
  West = -1,
  NorthEast = 9,
  NorthWest = 7,
  SouthEast = -7,
  SouthWest = -9
};

enum CastlingRights : int {
  NoCastling = 0,
  WhiteKingside = 1,
  WhiteQueenside = 2,
  BlackKingside = 4,
  BlackQueenside = 8,
  AllCastling = 15,
  CastlingNb = 16
};

constexpr Color operator~(Color c) { return Color(c ^ 1); }

constexpr Square operator+(Square s, Direction d) { return Square(int(s) + int(d)); }
constexpr Square operator-(Square s, Direction d) { return Square(int(s) - int(d)); }
constexpr Square& operator++(Square& s) { return s = Square(int(s) + 1); }
constexpr File& operator++(File& f) { return f = File(int(f) + 1); }
constexpr Rank& operator++(Rank& r) { return r = Rank(int(r) + 1); }

constexpr Square make_square(File f, Rank r) { return Square(r * 8 + f); }
constexpr File file_of(Square s) { return File(s & 7); }
constexpr Rank rank_of(Square s) { return Rank(s >> 3); }
constexpr bool is_ok(Square s) { return s >= A1 && s <= H8; }
constexpr Square flip_rank(Square s) { return Square(s ^ 56); }
constexpr Square flip_file(Square s) { return Square(s ^ 7); }
constexpr Square relative_square(Color c, Square s) { return Square(s ^ (c * 56)); }
constexpr Rank relative_rank(Color c, Rank r) { return Rank(r ^ (c * 7)); }
constexpr Rank relative_rank(Color c, Square s) { return relative_rank(c, rank_of(s)); }

constexpr Piece make_piece(Color c, PieceType pt) { return Piece((c << 3) | pt); }
constexpr PieceType type_of(Piece p) { return PieceType(p & 7); }
constexpr Color color_of(Piece p) { return Color(p >> 3); }

constexpr Direction pawn_push(Color c) { return c == White ? North : South; }

inline constexpr Value ValueDraw = 0;
inline constexpr Value ValueMate = 32000;
inline constexpr Value ValueInfinite = 32001;
inline constexpr Value ValueNone = 32002;
inline constexpr Value ValueMateInMaxPly = ValueMate - MaxPly;
inline constexpr Value ValueTbWin = ValueMateInMaxPly - 1;
inline constexpr Value ValueTbWinInMaxPly = ValueTbWin - MaxPly;

constexpr Value mate_in(int ply) { return ValueMate - ply; }
constexpr Value mated_in(int ply) { return -ValueMate + ply; }
constexpr bool is_win(Value v) { return v >= ValueTbWinInMaxPly; }
constexpr bool is_loss(Value v) { return v <= -ValueTbWinInMaxPly; }
constexpr bool is_decisive(Value v) { return is_win(v) || is_loss(v); }

enum class MoveType : int { Normal, Promotion, EnPassant, Castling };

// Default-initialised moves are left unset so that move buffers cost nothing to create.
class Move {
 public:
  constexpr Move() = default;
  constexpr explicit Move(std::uint16_t raw) : data_(raw) {}
  constexpr Move(Square from, Square to) : data_(std::uint16_t(from | (to << 6))) {}

  static constexpr Move special(MoveType type, Square from, Square to) {
    return Move(std::uint16_t(from | (to << 6) | (int(type) << 14)));
  }
  static constexpr Move promotion(Square from, Square to, PieceType pt) {
    return Move(std::uint16_t(from | (to << 6) | ((pt - Knight) << 12) |
                              (int(MoveType::Promotion) << 14)));
  }
  static constexpr Move none() { return Move(std::uint16_t(0)); }
  static constexpr Move null() { return Move(std::uint16_t(65)); }

  constexpr Square from() const { return Square(data_ & 63); }
  constexpr Square to() const { return Square((data_ >> 6) & 63); }
  constexpr MoveType type() const { return MoveType(data_ >> 14); }
  constexpr PieceType promoted_to() const { return PieceType(((data_ >> 12) & 3) + Knight); }
  constexpr int from_to() const { return data_ & 0xFFF; }
  constexpr std::uint16_t raw() const { return data_; }

  constexpr explicit operator bool() const { return data_ != 0; }
  constexpr bool operator==(const Move&) const = default;

 private:
  std::uint16_t data_;
};

struct ScoredMove {
  Move move;
  int score;
};

}  // namespace ruby
