#include "chess/movegen.hpp"

namespace ruby {

namespace {

ScoredMove* add_moves(Square from, Bitboard targets, ScoredMove* out) {
  while (targets) (out++)->move = Move(from, pop_lsb(targets));
  return out;
}

template <MoveSet Set>
ScoredMove* add_promotions(Square from, Square to, bool capture, ScoredMove* out) {
  if (Set != MoveSet::Quiet) (out++)->move = Move::promotion(from, to, Queen);
  if (Set == MoveSet::All || (Set == MoveSet::Noisy) == capture) {
    (out++)->move = Move::promotion(from, to, Knight);
    (out++)->move = Move::promotion(from, to, Rook);
    (out++)->move = Move::promotion(from, to, Bishop);
  }
  return out;
}

template <Color Us, MoveSet Set>
ScoredMove* generate_pawn_moves(const Position& pos, Bitboard checkMask, ScoredMove* out) {
  constexpr Color Them = ~Us;
  constexpr Direction Up = pawn_push(Us);
  constexpr Direction UpRight = Us == White ? NorthEast : SouthWest;
  constexpr Direction UpLeft = Us == White ? NorthWest : SouthEast;
  constexpr Bitboard LastButOne = Us == White ? Rank7BB : Rank2BB;
  constexpr Bitboard ThirdRank = Us == White ? Rank3BB : Rank6BB;

  const Square king = pos.king_square(Us);
  const Bitboard pinned = pos.blockers(Us);
  const Bitboard empty = ~pos.occupied();
  const Bitboard enemies = pos.pieces(Them) & checkMask;
  const Bitboard promoting = pos.pieces(Us, Pawn) & LastButOne;
  const Bitboard ordinary = pos.pieces(Us, Pawn) & ~LastButOne;

  const auto allowed = [&](Square from, Square to) {
    return !(pinned & from) || aligned(from, to, king);
  };
  const auto emit = [&](Bitboard targets, int step) {
    while (targets) {
      const Square to = pop_lsb(targets);
      const Square from = Square(to - step);
      if (allowed(from, to)) (out++)->move = Move(from, to);
    }
  };
  const auto promote = [&](Bitboard targets, int step, bool capture) {
    while (targets) {
      const Square to = pop_lsb(targets);
      const Square from = Square(to - step);
      if (allowed(from, to)) out = add_promotions<Set>(from, to, capture, out);
    }
  };

  if constexpr (Set != MoveSet::Noisy) {
    const Bitboard single = shift<Up>(ordinary) & empty;
    const Bitboard twice = shift<Up>(single & ThirdRank) & empty;
    emit(single & checkMask, Up);
    emit(twice & checkMask, 2 * Up);
  }

  if (promoting) {
    promote(shift<UpRight>(promoting) & enemies, UpRight, true);
    promote(shift<UpLeft>(promoting) & enemies, UpLeft, true);
    promote(shift<Up>(promoting) & empty & checkMask, Up, false);
  }

  if constexpr (Set != MoveSet::Quiet) {
    emit(shift<UpRight>(ordinary) & enemies, UpRight);
    emit(shift<UpLeft>(ordinary) & enemies, UpLeft);

    if (const Square ep = pos.ep_square(); ep != NoSquare) {
      const Square captured = ep - Up;
      const Bitboard attackersLeft = pos.pieces(Them) ^ captured;
      Bitboard candidates = pawn_attacks(Them, ep) & ordinary;
      while (candidates) {
        const Square from = pop_lsb(candidates);
        const Bitboard after = (pos.occupied() ^ from ^ captured) | ep;
        if (!(pos.attackers_to(king, after) & attackersLeft))
          (out++)->move = Move::special(MoveType::EnPassant, from, ep);
      }
    }
  }
  return out;
}

template <Color Us>
ScoredMove* generate_castling(const Position& pos, ScoredMove* out) {
  constexpr Color Them = ~Us;
  constexpr Square Home = relative_square(Us, E1);
  const auto safe = [&](Square a, Square b) {
    return !pos.is_attacked_by(Them, a, pos.occupied()) &&
           !pos.is_attacked_by(Them, b, pos.occupied());
  };

  if (pos.can_castle(Us == White ? WhiteKingside : BlackKingside)) {
    constexpr Bitboard Path = square_bb(relative_square(Us, F1)) | square_bb(relative_square(Us, G1));
    if (!(pos.occupied() & Path) && safe(relative_square(Us, F1), relative_square(Us, G1)))
      (out++)->move = Move::special(MoveType::Castling, Home, relative_square(Us, G1));
  }
  if (pos.can_castle(Us == White ? WhiteQueenside : BlackQueenside)) {
    constexpr Bitboard Path = square_bb(relative_square(Us, B1)) |
                              square_bb(relative_square(Us, C1)) |
                              square_bb(relative_square(Us, D1));
    if (!(pos.occupied() & Path) && safe(relative_square(Us, D1), relative_square(Us, C1)))
      (out++)->move = Move::special(MoveType::Castling, Home, relative_square(Us, C1));
  }
  return out;
}

template <Color Us, MoveSet Set>
ScoredMove* generate_for(const Position& pos, ScoredMove* out) {
  constexpr Color Them = ~Us;
  const Square king = pos.king_square(Us);
  const Bitboard occupied = pos.occupied();
  const Bitboard checkers = pos.checkers();
  const Bitboard targets = Set == MoveSet::Noisy   ? pos.pieces(Them)
                           : Set == MoveSet::Quiet ? ~occupied
                                                   : ~pos.pieces(Us);

  if (!more_than_one(checkers)) {
    const Bitboard checkMask =
        checkers ? between_bb(king, lsb(checkers)) | checkers : AllSquares;
    const Bitboard allowed = targets & checkMask;
    const Bitboard pinned = pos.blockers(Us);

    out = generate_pawn_moves<Us, Set>(pos, checkMask, out);

    Bitboard knights = pos.pieces(Us, Knight) & ~pinned;
    while (knights) {
      const Square from = pop_lsb(knights);
      out = add_moves(from, knight_attacks(from) & allowed, out);
    }
    for (PieceType pt : {Bishop, Rook, Queen}) {
      Bitboard sliders = pos.pieces(Us, pt);
      while (sliders) {
        const Square from = pop_lsb(sliders);
        Bitboard moves = attacks_bb(pt, from, occupied) & allowed;
        if (pinned & from) moves &= line_bb(king, from);
        out = add_moves(from, moves, out);
      }
    }
    if (Set != MoveSet::Noisy && !checkers) out = generate_castling<Us>(pos, out);
  }

  Bitboard kingTargets = king_attacks(king) & targets;
  while (kingTargets) {
    const Square to = pop_lsb(kingTargets);
    if (!pos.is_attacked_by(Them, to, occupied ^ king)) (out++)->move = Move(king, to);
  }
  return out;
}

}  // namespace

template <MoveSet Set>
ScoredMove* generate_moves(const Position& pos, ScoredMove* out) {
  return pos.side_to_move() == White ? generate_for<White, Set>(pos, out)
                                     : generate_for<Black, Set>(pos, out);
}

template ScoredMove* generate_moves<MoveSet::All>(const Position&, ScoredMove*);
template ScoredMove* generate_moves<MoveSet::Noisy>(const Position&, ScoredMove*);
template ScoredMove* generate_moves<MoveSet::Quiet>(const Position&, ScoredMove*);

std::uint64_t perft(Position& pos, int depth) {
  if (depth <= 0) return 1;
  const LegalMoves moves(pos);
  if (depth == 1) return std::uint64_t(moves.size());
  std::uint64_t nodes = 0;
  for (const ScoredMove& entry : moves) {
    pos.make(entry.move);
    nodes += perft(pos, depth - 1);
    pos.unmake(entry.move);
  }
  return nodes;
}

}  // namespace ruby
