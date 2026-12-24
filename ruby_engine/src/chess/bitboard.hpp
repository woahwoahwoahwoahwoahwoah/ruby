#pragma once

#include <bit>
#include <string>

#include "chess/types.hpp"

#ifdef RUBY_USE_PEXT
#include <immintrin.h>
#endif

namespace ruby {

inline constexpr Bitboard AllSquares = ~Bitboard(0);
inline constexpr Bitboard FileABB = 0x0101010101010101ULL;
inline constexpr Bitboard FileHBB = FileABB << 7;
inline constexpr Bitboard Rank1BB = 0xFFULL;
inline constexpr Bitboard Rank2BB = Rank1BB << 8;
inline constexpr Bitboard Rank3BB = Rank1BB << 16;
inline constexpr Bitboard Rank4BB = Rank1BB << 24;
inline constexpr Bitboard Rank5BB = Rank1BB << 32;
inline constexpr Bitboard Rank6BB = Rank1BB << 40;
inline constexpr Bitboard Rank7BB = Rank1BB << 48;
inline constexpr Bitboard Rank8BB = Rank1BB << 56;
inline constexpr Bitboard DarkSquares = 0xAA55AA55AA55AA55ULL;
inline constexpr Bitboard LightSquares = ~DarkSquares;

constexpr Bitboard square_bb(Square s) { return Bitboard(1) << s; }
constexpr Bitboard file_bb(File f) { return FileABB << f; }
constexpr Bitboard file_bb(Square s) { return file_bb(file_of(s)); }
constexpr Bitboard rank_bb(Rank r) { return Rank1BB << (8 * r); }
constexpr Bitboard rank_bb(Square s) { return rank_bb(rank_of(s)); }

constexpr Bitboard operator&(Bitboard b, Square s) { return b & square_bb(s); }
constexpr Bitboard operator|(Bitboard b, Square s) { return b | square_bb(s); }
constexpr Bitboard operator^(Bitboard b, Square s) { return b ^ square_bb(s); }
constexpr Bitboard& operator|=(Bitboard& b, Square s) { return b |= square_bb(s); }
constexpr Bitboard& operator^=(Bitboard& b, Square s) { return b ^= square_bb(s); }

constexpr int popcount(Bitboard b) { return std::popcount(b); }
constexpr Square lsb(Bitboard b) { return Square(std::countr_zero(b)); }
constexpr Square msb(Bitboard b) { return Square(63 - std::countl_zero(b)); }
constexpr bool more_than_one(Bitboard b) { return (b & (b - 1)) != 0; }

constexpr Square pop_lsb(Bitboard& b) {
  const Square s = lsb(b);
  b &= b - 1;
  return s;
}

template <Direction D>
constexpr Bitboard shift(Bitboard b) {
  if constexpr (D == North) return b << 8;
  if constexpr (D == South) return b >> 8;
  if constexpr (D == East) return (b & ~FileHBB) << 1;
  if constexpr (D == West) return (b & ~FileABB) >> 1;
  if constexpr (D == NorthEast) return (b & ~FileHBB) << 9;
  if constexpr (D == NorthWest) return (b & ~FileABB) << 7;
  if constexpr (D == SouthEast) return (b & ~FileHBB) >> 7;
  if constexpr (D == SouthWest) return (b & ~FileABB) >> 9;
}

constexpr Bitboard shift_up(Color c, Bitboard b) { return c == White ? b << 8 : b >> 8; }

template <Color C>
constexpr Bitboard pawn_attacks_bb(Bitboard pawns) {
  return C == White ? shift<NorthEast>(pawns) | shift<NorthWest>(pawns)
                    : shift<SouthEast>(pawns) | shift<SouthWest>(pawns);
}

constexpr Bitboard adjacent_files(Bitboard files) {
  return shift<East>(files) | shift<West>(files);
}

constexpr Bitboard forward_ranks(Color c, Square s) {
  return c == White ? (AllSquares << 8) << (8 * rank_of(s))
                    : (AllSquares >> 8) >> (8 * (7 - rank_of(s)));
}
constexpr Bitboard forward_file(Color c, Square s) { return forward_ranks(c, s) & file_bb(s); }
constexpr Bitboard pawn_attack_span(Color c, Square s) {
  return forward_ranks(c, s) & adjacent_files(file_bb(s));
}
constexpr Bitboard passed_pawn_span(Color c, Square s) {
  return forward_file(c, s) | pawn_attack_span(c, s);
}

struct SliderEntry {
  Bitboard mask;
  const Bitboard* attacks;
  Bitboard magic;
  unsigned shift;

  unsigned index(Bitboard occupied) const {
#ifdef RUBY_USE_PEXT
    return unsigned(_pext_u64(occupied, mask));
#else
    return unsigned(((occupied & mask) * magic) >> shift);
#endif
  }
};

namespace tables {
extern Bitboard PawnAttacks[ColorNb][SquareNb];
extern Bitboard EmptyAttacks[PieceTypeNb][SquareNb];
extern Bitboard Between[SquareNb][SquareNb];
extern Bitboard Line[SquareNb][SquareNb];
extern std::uint8_t Distance[SquareNb][SquareNb];
extern SliderEntry BishopEntries[SquareNb];
extern SliderEntry RookEntries[SquareNb];
}  // namespace tables

inline Bitboard pawn_attacks(Color c, Square s) { return tables::PawnAttacks[c][s]; }
inline Bitboard knight_attacks(Square s) { return tables::EmptyAttacks[Knight][s]; }
inline Bitboard king_attacks(Square s) { return tables::EmptyAttacks[King][s]; }

inline Bitboard bishop_attacks(Square s, Bitboard occupied) {
  const SliderEntry& entry = tables::BishopEntries[s];
  return entry.attacks[entry.index(occupied)];
}

inline Bitboard rook_attacks(Square s, Bitboard occupied) {
  const SliderEntry& entry = tables::RookEntries[s];
  return entry.attacks[entry.index(occupied)];
}

inline Bitboard queen_attacks(Square s, Bitboard occupied) {
  return bishop_attacks(s, occupied) | rook_attacks(s, occupied);
}

inline Bitboard empty_board_attacks(PieceType pt, Square s) { return tables::EmptyAttacks[pt][s]; }

inline Bitboard attacks_bb(PieceType pt, Square s, Bitboard occupied) {
  switch (pt) {
    case Bishop: return bishop_attacks(s, occupied);
    case Rook: return rook_attacks(s, occupied);
    case Queen: return queen_attacks(s, occupied);
    default: return tables::EmptyAttacks[pt][s];
  }
}

inline Bitboard between_bb(Square a, Square b) { return tables::Between[a][b]; }
inline Bitboard line_bb(Square a, Square b) { return tables::Line[a][b]; }
inline bool aligned(Square a, Square b, Square c) { return (line_bb(a, b) & c) != 0; }
inline int distance(Square a, Square b) { return tables::Distance[a][b]; }

std::string to_string(Bitboard b);

}  // namespace ruby
