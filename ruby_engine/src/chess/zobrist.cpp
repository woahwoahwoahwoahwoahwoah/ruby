#include "chess/zobrist.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>

namespace ruby::zobrist {

namespace {

constexpr std::uint64_t mix(std::uint64_t& state) {
  std::uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}

constexpr Keys make_keys() {
  Keys keys{};
  std::uint64_t state = 0x52756279ULL;
  for (Color c : {White, Black})
    for (int pt = Pawn; pt <= King; ++pt)
      for (int s = A1; s <= H8; ++s) keys.piece[make_piece(c, PieceType(pt))][s] = mix(state);
  for (Key& key : keys.enPassant) key = mix(state);

  Key single[4] = {mix(state), mix(state), mix(state), mix(state)};
  for (int rights = 0; rights < CastlingNb; ++rights)
    for (int bit = 0; bit < 4; ++bit)
      if (rights & (1 << bit)) keys.castling[rights] ^= single[bit];

  keys.side = mix(state);
  return keys;
}

}  // namespace

constexpr Keys Table = make_keys();

namespace {

constexpr int CuckooSize = 8192;

struct CuckooTable {
  std::array<Key, CuckooSize> keys{};
  std::array<Move, CuckooSize> moves{};

  static int first_slot(Key key) { return int(key & (CuckooSize - 1)); }
  static int second_slot(Key key) { return int((key >> 16) & (CuckooSize - 1)); }

  CuckooTable() {
    for (Color c : {White, Black})
      for (PieceType pt : {Knight, Bishop, Rook, Queen, King})
        for (Square a = A1; a <= H8; ++a)
          for (Square b = Square(a + 1); b <= H8; ++b)
            if (reaches(pt, a, b)) insert(make_piece(c, pt), a, b);
  }

  static bool reaches(PieceType pt, Square a, Square b) {
    const int files = std::abs(file_of(a) - file_of(b));
    const int ranks = std::abs(rank_of(a) - rank_of(b));
    const bool diagonal = files == ranks;
    const bool straight = files == 0 || ranks == 0;
    switch (pt) {
      case Knight: return files * ranks == 2;
      case Bishop: return diagonal;
      case Rook: return straight;
      case Queen: return diagonal || straight;
      default: return std::max(files, ranks) == 1;
    }
  }

  void insert(Piece piece, Square a, Square b) {
    Key key = Table.piece[piece][a] ^ Table.piece[piece][b] ^ Table.side;
    Move move(a, b);
    int slot = first_slot(key);
    while (true) {
      std::swap(keys[slot], key);
      std::swap(moves[slot], move);
      if (!move) return;
      slot = slot == first_slot(key) ? second_slot(key) : first_slot(key);
    }
  }
};

const CuckooTable Cuckoo;

}  // namespace

Move reversible_move(Key difference) {
  int slot = CuckooTable::first_slot(difference);
  if (Cuckoo.keys[slot] == difference) return Cuckoo.moves[slot];
  slot = CuckooTable::second_slot(difference);
  if (Cuckoo.keys[slot] == difference) return Cuckoo.moves[slot];
  return Move::none();
}

}  // namespace ruby::zobrist
