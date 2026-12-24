#include "endgame/endgame.hpp"

#include <algorithm>
#include <bitset>
#include <vector>

namespace ruby::endgame {

namespace {

constexpr Value MatingBase = 2 * KnownWin;

constexpr int edge_distance(Square s) {
  const int file = std::min<int>(file_of(s), 7 - file_of(s));
  const int rank = std::min<int>(rank_of(s), 7 - rank_of(s));
  return std::min(file, rank);
}
constexpr int centre_distance(Square s) {
  const int file = std::max<int>(3 - file_of(s), file_of(s) - 4);
  const int rank = std::max<int>(3 - rank_of(s), rank_of(s) - 4);
  return file + rank;
}
constexpr bool is_light(Square s) { return (LightSquares & s) != 0; }

// Win/draw table for king and pawn against king, with the pawn on files a to d moving up.
class KpkTable {
 public:
  KpkTable() {
    std::vector<std::uint8_t> state(Size);
    for (int i = 0; i < Size; ++i) state[i] = classify_initial(i);
    for (bool changed = true; changed;) {
      changed = false;
      for (int i = 0; i < Size; ++i)
        if (state[i] == Unknown && (state[i] = classify(i, state)) != Unknown) changed = true;
    }
    for (int i = 0; i < Size; ++i) wins_[i] = state[i] == Win;
  }

  bool is_win(Square strongKing, Square pawn, Square weakKing, bool strongToMove) const {
    return wins_[index(strongKing, pawn, weakKing, strongToMove)];
  }

 private:
  enum : std::uint8_t { Unknown, Invalid, Draw, Win };
  static constexpr int Size = 2 * 24 * 64 * 64;

  static int index(Square strongKing, Square pawn, Square weakKing, bool strongToMove) {
    return strongKing | weakKing << 6 | int(strongToMove) << 12 | file_of(pawn) << 13 |
           (Rank7 - rank_of(pawn)) << 15;
  }

  struct Setup {
    Square strongKing, weakKing, pawn;
    bool strongToMove;
  };
  static Setup decode(int i) {
    return {Square(i & 63), Square((i >> 6) & 63),
            make_square(File((i >> 13) & 3), Rank(Rank7 - (i >> 15))), ((i >> 12) & 1) != 0};
  }

  static std::uint8_t classify_initial(int i) {
    const auto [strong, weak, pawn, strongToMove] = decode(i);
    if (distance(strong, weak) <= 1 || strong == pawn || weak == pawn ||
        (strongToMove && (pawn_attacks(White, pawn) & weak)))
      return Invalid;
    if (strongToMove && rank_of(pawn) == Rank7) {
      const Square queen = pawn + North;
      if (strong != queen && weak != queen && (distance(weak, queen) > 1 || (king_attacks(strong) & queen)))
        return Win;
    }
    if (!strongToMove) {
      const Bitboard escapes = king_attacks(weak) & ~(king_attacks(strong) | pawn_attacks(White, pawn));
      if (!escapes || (escapes & pawn & ~king_attacks(strong))) return Draw;
    }
    return Unknown;
  }

  static std::uint8_t classify(int i, const std::vector<std::uint8_t>& state) {
    const auto [strong, weak, pawn, strongToMove] = decode(i);
    bool sawUnknown = false;
    bool sawDraw = false;
    bool sawWin = false;
    const auto visit = [&](int next) {
      sawUnknown |= state[next] == Unknown;
      sawDraw |= state[next] == Draw;
      sawWin |= state[next] == Win;
    };
    Bitboard moves = king_attacks(strongToMove ? strong : weak);
    while (moves) {
      const Square to = pop_lsb(moves);
      visit(strongToMove ? index(to, pawn, weak, false) : index(strong, pawn, to, true));
    }
    if (strongToMove && rank_of(pawn) < Rank7) {
      const Square push = pawn + North;
      visit(index(strong, push, weak, false));
      if (rank_of(pawn) == Rank2 && push != strong && push != weak)
        visit(index(strong, push + North, weak, false));
    }
    if (strongToMove) return sawWin ? Win : sawUnknown ? Unknown : Draw;
    return sawDraw ? Draw : sawUnknown ? Unknown : Win;
  }

  std::bitset<Size> wins_;
};

int non_pawn_value(const Position& pos, Color c) {
  int value = 0;
  for (PieceType pt : {Knight, Bishop, Rook, Queen}) value += SeeValue[pt] * pos.count(c, pt);
  return value;
}

// Rewards driving the bare king towards the edge with the winning king close by.
Value mating_value(const Position& pos, Color strong) {
  const Square winner = pos.king_square(strong);
  const Square loser = pos.king_square(~strong);
  Value value = MatingBase + non_pawn_value(pos, strong) + 100 * pos.count(strong, Pawn);

  const bool bishopAndKnight = pos.count(strong, Bishop) == 1 && pos.count(strong, Knight) == 1 &&
                               popcount(pos.pieces(strong)) == 3;
  if (bishopAndKnight) {
    const bool light = is_light(lsb(pos.pieces(strong, Bishop)));
    const int corner = light ? std::min(distance(loser, A8), distance(loser, H1))
                             : std::min(distance(loser, A1), distance(loser, H8));
    const int file = file_of(loser);
    const int rank = light ? 7 - rank_of(loser) : int(rank_of(loser));
    const int manhattan = std::min(file + rank, 14 - file - rank);
    value += 40 * (7 - corner) + 30 * (14 - manhattan);
  } else {
    value += 40 * centre_distance(loser) + 30 * (3 - edge_distance(loser));
  }
  return value + 20 * (7 - distance(winner, loser));
}

bool can_force_mate(const Position& pos, Color strong) {
  if (pos.pieces(strong, Queen) | pos.pieces(strong, Rook)) return true;
  const Bitboard bishops = pos.pieces(strong, Bishop);
  if ((bishops & LightSquares) && (bishops & DarkSquares)) return true;
  if (bishops && pos.pieces(strong, Knight)) return true;
  return pos.count(strong, Knight) > 2;
}

Value king_and_pawn(const Position& pos, Color strong) {
  const Square king = relative_square(strong, pos.king_square(strong));
  const Square loser = relative_square(strong, pos.king_square(~strong));
  const Square pawn = relative_square(strong, lsb(pos.pieces(strong, Pawn)));
  if (!kpk_is_win(king, pawn, loser, pos.side_to_move() == strong)) return ValueDraw;
  return KnownWin + 100 * rank_of(pawn);
}

Value rook_against_pawn(const Position& pos, Color strong) {
  const Square king = relative_square(strong, pos.king_square(strong));
  const Square loser = relative_square(strong, pos.king_square(~strong));
  const Square rook = relative_square(strong, lsb(pos.pieces(strong, Rook)));
  const Square pawn = relative_square(strong, lsb(pos.pieces(~strong, Pawn)));
  const Square promotion = make_square(file_of(pawn), Rank1);
  const int tempo = pos.side_to_move() == strong;

  if (forward_file(Black, pawn) & king) return 500 - distance(king, pawn);
  if (distance(loser, pawn) >= 3 + !tempo && distance(loser, rook) >= 3)
    return 500 - distance(king, pawn);
  if (rank_of(loser) <= Rank3 && distance(loser, pawn) == 1 && rank_of(king) >= Rank4 &&
      distance(king, pawn) > 2 + tempo)
    return 40 - 4 * distance(king, pawn);
  return 120 - 8 * (distance(king, pawn + South) - distance(loser, pawn + South) -
                    distance(pawn, promotion));
}

Value queen_against_pawn(const Position& pos, Color strong) {
  const Square king = pos.king_square(strong);
  const Square loser = pos.king_square(~strong);
  const Square pawn = lsb(pos.pieces(~strong, Pawn));
  const bool drawishFile = (file_bb(pawn) & (FileABB | FileHBB | FileABB << 2 | FileABB << 5)) != 0;
  const Value closeness = 10 * (7 - distance(king, loser));
  if (relative_rank(~strong, pawn) != Rank7 || distance(loser, pawn) != 1 || !drawishFile)
    return SeeValue[Queen] - SeeValue[Pawn] + closeness;
  return closeness;
}

bool only_pieces(const Position& pos, Color c, PieceType pt) {
  const Bitboard allowed = pos.pieces(King) | (pt == NoPieceType ? Bitboard(0) : pos.pieces(pt));
  return !(pos.pieces(c) & ~allowed);
}

std::optional<Value> evaluate_for(const Position& pos, Color strong) {
  const Color weak = ~strong;
  const int strongPieces = popcount(pos.pieces(strong)) - 1;
  const int weakPieces = popcount(pos.pieces(weak)) - 1;

  if (weakPieces == 0) {
    if (strongPieces == 1 && pos.pieces(strong, Pawn)) return king_and_pawn(pos, strong);
    if (can_force_mate(pos, strong)) return mating_value(pos, strong);
    if (!pos.pieces(strong, Pawn)) return ValueDraw;
    return std::nullopt;
  }
  if (strongPieces != 1 || weakPieces != 1) return std::nullopt;

  const Square loser = pos.king_square(weak);
  const Square winner = pos.king_square(strong);
  if (pos.pieces(strong, Rook)) {
    if (pos.pieces(weak, Pawn)) return rook_against_pawn(pos, strong);
    if (pos.pieces(weak, Bishop)) return 8 * centre_distance(loser);
    if (pos.pieces(weak, Knight))
      return 8 * centre_distance(loser) + 10 * distance(loser, lsb(pos.pieces(weak, Knight)));
  }
  if (pos.pieces(strong, Queen)) {
    if (pos.pieces(weak, Pawn)) return queen_against_pawn(pos, strong);
    if (pos.pieces(weak, Rook))
      return SeeValue[Queen] - SeeValue[Rook] + 20 * centre_distance(loser) +
             10 * (7 - distance(winner, loser));
  }
  return std::nullopt;
}

// A rook's pawn whose promotion square the bishop cannot control, with the king in time.
bool wrong_bishop_draw(const Position& pos, Color strong) {
  const Bitboard pawns = pos.pieces(strong, Pawn);
  if (!pawns || ((pawns & ~FileABB) && (pawns & ~FileHBB))) return false;
  const Square promotion = relative_square(strong, make_square(file_of(lsb(pawns)), Rank8));
  const Bitboard bishops = pos.pieces(strong, Bishop);
  if (is_light(promotion) ? (bishops & LightSquares) : (bishops & DarkSquares)) return false;
  return distance(pos.king_square(~strong), promotion) <= 1;
}

}  // namespace

bool kpk_is_win(Square strongKing, Square pawn, Square weakKing, bool strongToMove) {
  static const KpkTable table;
  if (file_of(pawn) > FileD) {
    strongKing = flip_file(strongKing);
    weakKing = flip_file(weakKing);
    pawn = flip_file(pawn);
  }
  return table.is_win(strongKing, pawn, weakKing, strongToMove);
}

std::optional<Value> evaluate(const Position& pos) {
  const Bitboard bareKings = pos.pieces(King);
  const bool whiteBare = !(pos.pieces(White) & ~bareKings);
  const bool blackBare = !(pos.pieces(Black) & ~bareKings);
  if (!whiteBare && !blackBare && popcount(pos.occupied()) != 4) return std::nullopt;

  for (Color strong : {White, Black})
    if (const auto value = evaluate_for(pos, strong))
      return pos.side_to_move() == strong ? *value : -*value;
  return std::nullopt;
}

int scale(const Position& pos, Color strong) {
  const Color weak = ~strong;
  const int pawns = pos.count(strong, Pawn);
  const int strongValue = non_pawn_value(pos, strong);
  const int weakValue = non_pawn_value(pos, weak);

  if (pawns == 0) {
    if (strongValue - weakValue <= SeeValue[Bishop])
      return strongValue < SeeValue[Rook] ? 0 : weakValue <= SeeValue[Bishop] ? 6 : 16;
    if (only_pieces(pos, strong, Knight) && pos.count(strong, Knight) == 2) return 6;
  }
  if (pawns && pos.pieces(strong, Bishop) &&
      !(pos.pieces(strong) & (pos.pieces(Knight) | pos.pieces(Rook, Queen))) &&
      wrong_bishop_draw(pos, strong))
    return 0;
  if (only_pieces(pos, strong, Pawn) && only_pieces(pos, weak, NoPieceType)) {
    const Bitboard own = pos.pieces(strong, Pawn);
    if (!(own & ~FileABB) || !(own & ~FileHBB)) {
      const Square promotion = relative_square(strong, make_square(file_of(lsb(own)), Rank8));
      if (distance(pos.king_square(weak), promotion) <= 1) return 0;
    }
  }

  const Bitboard bishops = pos.pieces(Bishop);
  const bool oppositeBishops = pos.count(White, Bishop) == 1 && pos.count(Black, Bishop) == 1 &&
                               (bishops & LightSquares) && (bishops & DarkSquares);
  if (oppositeBishops) {
    if (strongValue == SeeValue[Bishop] && weakValue == SeeValue[Bishop])
      return std::min(NormalScale, 20 + 4 * pawns);
    return std::min(NormalScale, 36 + 3 * pawns);
  }
  if (strongValue == SeeValue[Rook] && weakValue == SeeValue[Rook] &&
      pawns - pos.count(weak, Pawn) <= 1) {
    constexpr Bitboard QueenSide = FileABB | FileABB << 1 | FileABB << 2 | FileABB << 3;
    const Bitboard own = pos.pieces(strong, Pawn);
    const bool oneFlank = !(own & QueenSide) || !(own & ~QueenSide);
    if (oneFlank && (king_attacks(pos.king_square(weak)) & pos.pieces(weak, Pawn))) return 36;
  }
  return std::min(NormalScale, 40 + 6 * pawns);
}

}  // namespace ruby::endgame
