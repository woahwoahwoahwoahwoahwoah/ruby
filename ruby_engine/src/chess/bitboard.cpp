#include "chess/bitboard.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace ruby {

namespace tables {
Bitboard PawnAttacks[ColorNb][SquareNb];
Bitboard EmptyAttacks[PieceTypeNb][SquareNb];
Bitboard Between[SquareNb][SquareNb];
Bitboard Line[SquareNb][SquareNb];
std::uint8_t Distance[SquareNb][SquareNb];
SliderEntry BishopEntries[SquareNb];
SliderEntry RookEntries[SquareNb];
}  // namespace tables

namespace {

constexpr int BishopTableSize = 5248;
constexpr int RookTableSize = 102400;

alignas(64) Bitboard BishopStorage[BishopTableSize];
alignas(64) Bitboard RookStorage[RookTableSize];

using Steps = std::array<Direction, 4>;
constexpr Steps BishopSteps = {NorthEast, NorthWest, SouthEast, SouthWest};
constexpr Steps RookSteps = {North, South, East, West};

int coordinate_distance(Square a, Square b) {
  return std::max(std::abs(file_of(a) - file_of(b)), std::abs(rank_of(a) - rank_of(b)));
}

Bitboard walk(Square s, Bitboard occupied, const Steps& steps) {
  Bitboard result = 0;
  for (Direction step : steps) {
    Square current = s;
    while (true) {
      const Square next = current + step;
      if (!is_ok(next) || coordinate_distance(current, next) != 1) break;
      result |= next;
      if (occupied & next) break;
      current = next;
    }
  }
  return result;
}

#ifndef RUBY_USE_PEXT
class SparseRandom {
 public:
  explicit SparseRandom(std::uint64_t seed) : state_(seed) {}
  std::uint64_t next() { return step() & step() & step(); }

 private:
  std::uint64_t step() {
    state_ ^= state_ >> 12;
    state_ ^= state_ << 25;
    state_ ^= state_ >> 27;
    return state_ * 2685821657736338717ULL;
  }
  std::uint64_t state_;
};

void find_magic(SliderEntry& entry, Bitboard* storage, const Bitboard* occupancies,
                const Bitboard* references, int count, SparseRandom& random) {
  static int epoch[4096];
  static int attempt = 0;
  for (int verified = 0; verified < count;) {
    do {
      entry.magic = random.next();
    } while (popcount((entry.magic * entry.mask) >> 56) < 6);

    ++attempt;
    for (verified = 0; verified < count; ++verified) {
      const unsigned index = entry.index(occupancies[verified]);
      if (epoch[index] < attempt) {
        epoch[index] = attempt;
        storage[index] = references[verified];
      } else if (storage[index] != references[verified]) {
        break;
      }
    }
  }
}
#endif

void init_sliders(SliderEntry (&entries)[SquareNb], Bitboard* storage, const Steps& steps) {
  static Bitboard occupancies[4096];
  static Bitboard references[4096];
#ifndef RUBY_USE_PEXT
  SparseRandom random(1070372);
#endif

  for (Square s = A1; s <= H8; ++s) {
    const Bitboard edges = ((Rank1BB | Rank8BB) & ~rank_bb(s)) | ((FileABB | FileHBB) & ~file_bb(s));
    SliderEntry& entry = entries[s];
    entry.mask = walk(s, 0, steps) & ~edges;
    entry.shift = unsigned(64 - popcount(entry.mask));
    entry.attacks = storage;

    int count = 0;
    Bitboard subset = 0;
    do {
      occupancies[count] = subset;
      references[count] = walk(s, subset, steps);
      ++count;
      subset = (subset - entry.mask) & entry.mask;
    } while (subset);

#ifdef RUBY_USE_PEXT
    for (int i = 0; i < count; ++i) storage[entry.index(occupancies[i])] = references[i];
#else
    find_magic(entry, storage, occupancies, references, count, random);
#endif
    storage += count;
  }
}

bool init_tables() {
  using namespace tables;

  for (Square a = A1; a <= H8; ++a)
    for (Square b = A1; b <= H8; ++b) Distance[a][b] = std::uint8_t(coordinate_distance(a, b));

  init_sliders(BishopEntries, BishopStorage, BishopSteps);
  init_sliders(RookEntries, RookStorage, RookSteps);

  for (Square s = A1; s <= H8; ++s) {
    PawnAttacks[White][s] = pawn_attacks_bb<White>(square_bb(s));
    PawnAttacks[Black][s] = pawn_attacks_bb<Black>(square_bb(s));

    for (int step : {-17, -15, -10, -6, 6, 10, 15, 17}) {
      const Square to = Square(s + step);
      if (is_ok(to) && coordinate_distance(s, to) == 2) EmptyAttacks[Knight][s] |= to;
    }
    for (int step : {-9, -8, -7, -1, 1, 7, 8, 9}) {
      const Square to = Square(s + step);
      if (is_ok(to) && coordinate_distance(s, to) == 1) EmptyAttacks[King][s] |= to;
    }
    EmptyAttacks[Bishop][s] = bishop_attacks(s, 0);
    EmptyAttacks[Rook][s] = rook_attacks(s, 0);
    EmptyAttacks[Queen][s] = EmptyAttacks[Bishop][s] | EmptyAttacks[Rook][s];
  }

  for (Square a = A1; a <= H8; ++a) {
    for (Square b = A1; b <= H8; ++b) {
      if (a == b) continue;
      for (PieceType pt : {Bishop, Rook}) {
        if (!(EmptyAttacks[pt][a] & b)) continue;
        Line[a][b] = (EmptyAttacks[pt][a] & EmptyAttacks[pt][b]) | a | b;
        Between[a][b] = attacks_bb(pt, a, square_bb(b)) & attacks_bb(pt, b, square_bb(a));
      }
    }
  }
  return true;
}

[[maybe_unused]] const bool TablesReady = init_tables();

}  // namespace

std::string to_string(Bitboard b) {
  std::string text;
  for (int rank = Rank8; rank >= Rank1; --rank) {
    for (int file = FileA; file <= FileH; ++file)
      text += (b & make_square(File(file), Rank(rank))) ? "1 " : ". ";
    text += '\n';
  }
  return text;
}

}  // namespace ruby
