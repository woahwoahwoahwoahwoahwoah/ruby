#include "chess/position.hpp"

#include <algorithm>
#include <cassert>
#include <cstdlib>

#include "chess/movegen.hpp"

namespace ruby {

namespace {

constexpr std::size_t InitialStates = 16;

constexpr std::array<int, SquareNb> make_castling_loss() {
  std::array<int, SquareNb> loss{};
  loss[E1] = WhiteKingside | WhiteQueenside;
  loss[H1] = WhiteKingside;
  loss[A1] = WhiteQueenside;
  loss[E8] = BlackKingside | BlackQueenside;
  loss[H8] = BlackKingside;
  loss[A8] = BlackQueenside;
  return loss;
}
constexpr std::array<int, SquareNb> CastlingLoss = make_castling_loss();

constexpr std::array<Piece, SquareNb> make_initial_board() {
  std::array<Piece, SquareNb> board{};
  constexpr PieceType BackRank[FileNb] = {Rook, Knight, Bishop, Queen, King, Bishop, Knight, Rook};
  for (int file = FileA; file <= FileH; ++file) {
    board[make_square(File(file), Rank1)] = make_piece(White, BackRank[file]);
    board[make_square(File(file), Rank2)] = WhitePawn;
    board[make_square(File(file), Rank7)] = BlackPawn;
    board[make_square(File(file), Rank8)] = make_piece(Black, BackRank[file]);
  }
  return board;
}

bool fail(std::string* error, const char* reason) {
  if (error) *error = reason;
  return false;
}

bool validate(const PositionSetup& setup, std::string* error) {
  int count[PieceNb] = {};
  for (Square s = A1; s <= H8; ++s) {
    const Piece piece = setup.board[s];
    ++count[piece];
    if (type_of(piece) == Pawn && (rank_of(s) == Rank1 || rank_of(s) == Rank8))
      return fail(error, "pawn on the first or last rank");
  }
  for (Color c : {White, Black}) {
    const auto n = [&](PieceType pt) { return count[make_piece(c, pt)]; };
    if (n(King) != 1) return fail(error, "each side needs exactly one king");
    const int promoted = std::max(0, n(Knight) - 2) + std::max(0, n(Bishop) - 2) +
                         std::max(0, n(Rook) - 2) + std::max(0, n(Queen) - 1);
    if (n(Pawn) + promoted > 8) return fail(error, "too many pieces for one side");
  }
  return true;
}

}  // namespace

Position::Position() : Position(*from_setup({.board = make_initial_board(), .castling = AllCastling})) {}

Position::Position(const Position& other) : Position(other.states_.size()) { *this = other; }

Position& Position::operator=(const Position& other) {
  if (this == &other) return *this;
  board_ = other.board_;
  byType_ = other.byType_;
  byColor_ = other.byColor_;
  side_ = other.side_;
  gamePly_ = other.gamePly_;
  const std::ptrdiff_t index = other.state_ - other.states_.data();
  if (states_.size() < std::size_t(index) + 1) states_.resize(other.states_.size());
  std::copy_n(other.states_.data(), index + 1, states_.data());
  state_ = states_.data() + index;
  return *this;
}

std::optional<Position> Position::from_setup(const PositionSetup& setup, std::string* error) {
  if (!validate(setup, error)) return std::nullopt;

  Position pos(InitialStates);
  for (Square s = A1; s <= H8; ++s)
    if (setup.board[s] != NoPiece) pos.put_piece(setup.board[s], s);

  pos.side_ = setup.sideToMove;
  pos.gamePly_ = 2 * (std::max(1, setup.fullmove) - 1) + (setup.sideToMove == Black);

  if (pos.is_attacked_by(pos.side_, pos.king_square(~pos.side_), pos.occupied())) {
    fail(error, "the side not to move is in check");
    return std::nullopt;
  }

  State& state = *pos.state_;
  state.rule50 = std::clamp(setup.rule50, 0, 150);
  state.captured = NoPiece;

  state.castling = setup.castling;
  for (Color c : {White, Black}) {
    const Square king = relative_square(c, E1);
    const Square kingRook = relative_square(c, H1);
    const Square queenRook = relative_square(c, A1);
    const bool kingHome = pos.piece_on(king) == make_piece(c, King);
    const Piece rook = make_piece(c, Rook);
    if (!kingHome || pos.piece_on(kingRook) != rook)
      state.castling &= ~(c == White ? WhiteKingside : BlackKingside);
    if (!kingHome || pos.piece_on(queenRook) != rook)
      state.castling &= ~(c == White ? WhiteQueenside : BlackQueenside);
  }

  state.epSquare = NoSquare;
  const Square ep = setup.epSquare;
  const Color us = pos.side_;
  if (is_ok(ep) && relative_rank(us, ep) == Rank6 && pos.is_empty(ep) &&
      pos.is_empty(ep + pawn_push(us)) &&
      pos.piece_on(ep - pawn_push(us)) == make_piece(~us, Pawn) && pos.en_passant_is_legal(us, ep))
    state.epSquare = ep;

  pos.compute_keys(state);
  state.checkers = pos.attackers_to(pos.king_square(us), pos.occupied()) & pos.pieces(~us);
  pos.update_check_info();
  return pos;
}

PositionSetup Position::to_setup() const {
  return {.board = board_,
          .sideToMove = side_,
          .castling = state_->castling,
          .epSquare = state_->epSquare,
          .rule50 = state_->rule50,
          .fullmove = fullmove()};
}

void Position::put_piece(Piece p, Square s) {
  board_[s] = p;
  byType_[NoPieceType] |= s;
  byType_[type_of(p)] |= s;
  byColor_[color_of(p)] |= s;
}

void Position::remove_piece(Square s) {
  const Piece p = board_[s];
  board_[s] = NoPiece;
  byType_[NoPieceType] ^= s;
  byType_[type_of(p)] ^= s;
  byColor_[color_of(p)] ^= s;
}

void Position::move_piece(Square from, Square to) {
  const Piece p = board_[from];
  const Bitboard change = square_bb(from) | to;
  board_[from] = NoPiece;
  board_[to] = p;
  byType_[NoPieceType] ^= change;
  byType_[type_of(p)] ^= change;
  byColor_[color_of(p)] ^= change;
}

void Position::compute_keys(State& state) const {
  state.key = zobrist::castling(state.castling);
  state.pawnKey = 0;
  state.nonPawnKey[White] = state.nonPawnKey[Black] = 0;
  state.material = 0;
  if (side_ == Black) state.key ^= zobrist::side();
  if (state.epSquare != NoSquare) state.key ^= zobrist::en_passant(state.epSquare);
  for (Square s = A1; s <= H8; ++s) {
    const Piece p = board_[s];
    if (p == NoPiece) continue;
    const Key key = zobrist::piece(p, s);
    state.key ^= key;
    state.material += material_unit(p);
    if (type_of(p) == Pawn)
      state.pawnKey ^= key;
    else
      state.nonPawnKey[color_of(p)] ^= key;
  }
}

bool Position::is_consistent() const {
  State fresh = *state_;
  compute_keys(fresh);
  Bitboard colors[ColorNb] = {};
  Bitboard types[PieceTypeNb] = {};
  for (Square s = A1; s <= H8; ++s) {
    const Piece p = board_[s];
    if (p == NoPiece) continue;
    colors[color_of(p)] |= s;
    types[type_of(p)] |= s;
    types[NoPieceType] |= s;
  }
  const Bitboard checkers = attackers_to(king_square(side_), occupied()) & pieces(~side_);
  return fresh.key == state_->key && fresh.pawnKey == state_->pawnKey &&
         fresh.nonPawnKey[White] == state_->nonPawnKey[White] &&
         fresh.nonPawnKey[Black] == state_->nonPawnKey[Black] &&
         fresh.material == state_->material && checkers == state_->checkers &&
         std::equal(colors, colors + ColorNb, byColor_.begin()) &&
         std::equal(types, types + PieceTypeNb, byType_.begin());
}

Bitboard Position::attackers_to(Square s, Bitboard occupied) const {
  return (pawn_attacks(White, s) & pieces(Black, Pawn)) |
         (pawn_attacks(Black, s) & pieces(White, Pawn)) | (knight_attacks(s) & pieces(Knight)) |
         (bishop_attacks(s, occupied) & pieces(Bishop, Queen)) |
         (rook_attacks(s, occupied) & pieces(Rook, Queen)) | (king_attacks(s) & pieces(King));
}

Bitboard Position::slider_blockers(Bitboard sliders, Square s, Bitboard& pinners) const {
  Bitboard blockers = 0;
  pinners = 0;
  Bitboard snipers = sliders & ((empty_board_attacks(Rook, s) & pieces(Rook, Queen)) |
                                (empty_board_attacks(Bishop, s) & pieces(Bishop, Queen)));
  const Bitboard occupancy = occupied() ^ snipers;
  const Bitboard own = pieces(color_of(board_[s]));
  while (snipers) {
    const Square sniper = pop_lsb(snipers);
    const Bitboard between = between_bb(s, sniper) & occupancy;
    if (between && !more_than_one(between)) {
      blockers |= between;
      if (between & own) pinners |= sniper;
    }
  }
  return blockers;
}

void Position::update_check_info() {
  State& state = *state_;
  state.blockers[White] = slider_blockers(pieces(Black), king_square(White), state.pinners[Black]);
  state.blockers[Black] = slider_blockers(pieces(White), king_square(Black), state.pinners[White]);

  const Square king = king_square(~side_);
  state.checkSquares[Pawn] = pawn_attacks(~side_, king);
  state.checkSquares[Knight] = knight_attacks(king);
  state.checkSquares[Bishop] = bishop_attacks(king, occupied());
  state.checkSquares[Rook] = rook_attacks(king, occupied());
  state.checkSquares[Queen] = state.checkSquares[Bishop] | state.checkSquares[Rook];
  state.checkSquares[King] = 0;
}

bool Position::en_passant_is_legal(Color capturer, Square ep) const {
  const Square captured = ep - pawn_push(capturer);
  const Square king = king_square(capturer);
  const Bitboard enemies = pieces(~capturer) ^ captured;
  Bitboard candidates = pawn_attacks(~capturer, ep) & pieces(capturer, Pawn);
  while (candidates) {
    const Square from = pop_lsb(candidates);
    const Bitboard after = (occupied() ^ from ^ captured) | ep;
    if (!(attackers_to(king, after) & enemies)) return true;
  }
  return false;
}

void Position::make(Move move, bool givesCheck) {
  if (state_ + 1 == states_.data() + states_.size()) [[unlikely]] reserve(MaxPly);
  const State& previous = *state_;
  State& next = *++state_;

  const Color us = side_;
  const Color them = ~us;
  const Square from = move.from();
  const Square to = move.to();
  const Piece piece = board_[from];

  next.pawnKey = previous.pawnKey;
  next.nonPawnKey[White] = previous.nonPawnKey[White];
  next.nonPawnKey[Black] = previous.nonPawnKey[Black];
  next.material = previous.material;
  next.castling = previous.castling;
  next.epSquare = NoSquare;
  next.rule50 = previous.rule50 + 1;
  next.pliesFromNull = previous.pliesFromNull + 1;
  next.captured = NoPiece;
  next.changeCount = 1;
  next.changes[0] = {piece, from, to};

  Key key = previous.key ^ zobrist::side();
  if (previous.epSquare != NoSquare) key ^= zobrist::en_passant(previous.epSquare);

  if (move.type() == MoveType::Castling) {
    const bool kingside = to > from;
    const Square rookFrom = kingside ? Square(to + 1) : Square(to - 2);
    const Square rookTo = kingside ? Square(to - 1) : Square(to + 1);
    const Piece rook = board_[rookFrom];
    move_piece(from, to);
    move_piece(rookFrom, rookTo);
    const Key change = zobrist::piece(piece, from) ^ zobrist::piece(piece, to) ^
                       zobrist::piece(rook, rookFrom) ^ zobrist::piece(rook, rookTo);
    key ^= change;
    next.nonPawnKey[us] ^= change;
    next.changes[next.changeCount++] = {rook, rookFrom, rookTo};
  } else {
    const Square captureSquare = move.type() == MoveType::EnPassant ? to - pawn_push(us) : to;
    const Piece captured = board_[captureSquare];
    if (captured != NoPiece) {
      remove_piece(captureSquare);
      const Key change = zobrist::piece(captured, captureSquare);
      key ^= change;
      if (type_of(captured) == Pawn)
        next.pawnKey ^= change;
      else
        next.nonPawnKey[them] ^= change;
      next.material -= material_unit(captured);
      next.rule50 = 0;
      next.captured = captured;
      next.changes[next.changeCount++] = {captured, captureSquare, NoSquare};
    }

    move_piece(from, to);
    const Key change = zobrist::piece(piece, from) ^ zobrist::piece(piece, to);
    key ^= change;

    if (type_of(piece) == Pawn) {
      next.pawnKey ^= change;
      next.rule50 = 0;
      if (move.type() == MoveType::Promotion) {
        const Piece promoted = make_piece(us, move.promoted_to());
        remove_piece(to);
        put_piece(promoted, to);
        key ^= zobrist::piece(piece, to) ^ zobrist::piece(promoted, to);
        next.pawnKey ^= zobrist::piece(piece, to);
        next.nonPawnKey[us] ^= zobrist::piece(promoted, to);
        next.material += material_unit(promoted) - material_unit(piece);
        next.changes[0].to = NoSquare;
        next.changes[next.changeCount++] = {promoted, NoSquare, to};
      } else if (std::abs(to - from) == 16) {
        const Square ep = Square((from + to) / 2);
        if ((pawn_attacks(us, ep) & pieces(them, Pawn)) && en_passant_is_legal(them, ep)) {
          next.epSquare = ep;
          key ^= zobrist::en_passant(ep);
        }
      }
    } else {
      next.nonPawnKey[us] ^= change;
    }
  }

  const int lost = CastlingLoss[from] | CastlingLoss[to];
  if (next.castling & lost) {
    key ^= zobrist::castling(next.castling);
    next.castling &= ~lost;
    key ^= zobrist::castling(next.castling);
  }

  next.key = key;
  side_ = them;
  ++gamePly_;
  next.checkers =
      givesCheck ? attackers_to(king_square(them), occupied()) & pieces(us) : Bitboard(0);
  update_check_info();
  detect_repetition();
  assert(is_consistent());
}

void Position::unmake(Move move) {
  side_ = ~side_;
  --gamePly_;
  const Color us = side_;
  const Square from = move.from();
  const Square to = move.to();

  if (move.type() == MoveType::Castling) {
    const bool kingside = to > from;
    move_piece(kingside ? Square(to - 1) : Square(to + 1), kingside ? Square(to + 1) : Square(to - 2));
    move_piece(to, from);
  } else {
    if (move.type() == MoveType::Promotion) {
      remove_piece(to);
      put_piece(make_piece(us, Pawn), to);
    }
    move_piece(to, from);
    if (state_->captured != NoPiece)
      put_piece(state_->captured, move.type() == MoveType::EnPassant ? to - pawn_push(us) : to);
  }
  --state_;
}

void Position::make_null() {
  assert(!checkers());
  if (state_ + 1 == states_.data() + states_.size()) [[unlikely]] reserve(MaxPly);
  const State& previous = *state_;
  State& next = *++state_;
  next = previous;
  next.key ^= zobrist::side();
  if (previous.epSquare != NoSquare) {
    next.key ^= zobrist::en_passant(previous.epSquare);
    next.epSquare = NoSquare;
  }
  ++next.rule50;
  next.pliesFromNull = 0;
  next.repetition = 0;
  next.captured = NoPiece;
  next.changeCount = 0;
  side_ = ~side_;
  ++gamePly_;
  update_check_info();
}

void Position::unmake_null() {
  side_ = ~side_;
  --gamePly_;
  --state_;
}

void Position::detect_repetition() {
  State& state = *state_;
  state.repetition = 0;
  const int limit = std::min(state.rule50, state.pliesFromNull);
  for (int plies = 4; plies <= limit; plies += 2) {
    const State& earlier = *(state_ - plies);
    if (earlier.key == state.key) {
      state.repetition = earlier.repetition ? -plies : plies;
      return;
    }
  }
}

Key Position::key_after(Move m) const {
  const Square from = m.from();
  const Square to = m.to();
  const Piece piece = board_[from];
  Key key = state_->key ^ zobrist::side() ^ zobrist::piece(piece, from) ^ zobrist::piece(piece, to);
  if (board_[to] != NoPiece) key ^= zobrist::piece(board_[to], to);
  if (state_->epSquare != NoSquare) key ^= zobrist::en_passant(state_->epSquare);
  return key;
}

bool Position::is_legal(Move m) const {
  if (!m) return false;
  const Color us = side_;
  const Square from = m.from();
  const Square to = m.to();
  const Piece piece = board_[from];
  if (piece == NoPiece || color_of(piece) != us) return false;

  if (m.type() != MoveType::Normal) return MoveList<MoveSet::All>(*this).contains(m);
  if (m.raw() & 0x3000) return false;
  if (pieces(us) & to) return false;

  const PieceType pt = type_of(piece);
  if (pt == Pawn) {
    if (relative_rank(us, to) == Rank8) return false;
    const Square push = from + pawn_push(us);
    const bool capture = (pawn_attacks(us, from) & pieces(~us) & to) != 0;
    const bool single = to == push && is_empty(to);
    const bool twice = to == push + pawn_push(us) && relative_rank(us, from) == Rank2 &&
                       is_empty(push) && is_empty(to);
    if (!capture && !single && !twice) return false;
  } else if (!(attacks_bb(pt, from, occupied()) & to)) {
    return false;
  }

  if (pt == King) return !is_attacked_by(~us, to, occupied() ^ from);

  const Square king = king_square(us);
  if (const Bitboard checking = checkers()) {
    if (more_than_one(checking)) return false;
    if (!((between_bb(king, lsb(checking)) | checking) & to)) return false;
  }
  return !(blockers(us) & from) || aligned(from, to, king);
}

bool Position::gives_check(Move m) const {
  const Square from = m.from();
  const Square to = m.to();
  if (check_squares(type_of(board_[from])) & to) return true;

  const Color us = side_;
  const Square king = king_square(~us);
  if ((blockers(~us) & from) && (!aligned(from, to, king) || m.type() == MoveType::Castling))
    return true;

  switch (m.type()) {
    case MoveType::Normal: return false;
    case MoveType::Promotion:
      return (attacks_bb(m.promoted_to(), to, occupied() ^ from) & king) != 0;
    case MoveType::EnPassant: {
      const Bitboard after = (occupied() ^ from ^ (to - pawn_push(us))) | to;
      return ((rook_attacks(king, after) & pieces(us, Rook, Queen)) |
              (bishop_attacks(king, after) & pieces(us, Bishop, Queen))) != 0;
    }
    case MoveType::Castling: {
      const bool kingside = to > from;
      const Square rookFrom = kingside ? Square(to + 1) : Square(to - 2);
      const Square rookTo = kingside ? Square(to - 1) : Square(to + 1);
      const Bitboard after = (occupied() ^ from ^ rookFrom) | to | rookTo;
      return (rook_attacks(rookTo, after) & king) != 0;
    }
  }
  return false;
}

bool Position::see_ge(Move m, int threshold) const {
  if (m.type() == MoveType::Castling) return threshold <= 0;

  const Square from = m.from();
  const Square to = m.to();
  int gain = SeeValue[captured_type(m)];
  int risk = SeeValue[type_of(board_[from])];
  if (m.type() == MoveType::Promotion) {
    risk = SeeValue[m.promoted_to()];
    gain += risk - SeeValue[Pawn];
  }

  int swap = gain - threshold;
  if (swap < 0) return false;
  swap = risk - swap;
  if (swap <= 0) return true;

  Bitboard occupancy = (occupied() ^ from) | to;
  if (m.type() == MoveType::EnPassant) occupancy ^= to - pawn_push(side_);

  const Bitboard diagonal = pieces(Bishop, Queen);
  const Bitboard straight = pieces(Rook, Queen);
  Bitboard attackers = attackers_to(to, occupancy);
  Color side = side_;
  bool result = true;

  while (true) {
    side = ~side;
    attackers &= occupancy;
    Bitboard candidates = attackers & pieces(side);
    if (!candidates) break;
    if (pinners(~side) & occupancy) {
      candidates &= ~blockers(side);
      if (!candidates) break;
    }

    result = !result;
    Bitboard next;
    if ((next = candidates & pieces(Pawn))) {
      if ((swap = SeeValue[Pawn] - swap) < int(result)) break;
      occupancy ^= lsb(next);
      attackers |= bishop_attacks(to, occupancy) & diagonal;
    } else if ((next = candidates & pieces(Knight))) {
      if ((swap = SeeValue[Knight] - swap) < int(result)) break;
      occupancy ^= lsb(next);
    } else if ((next = candidates & pieces(Bishop))) {
      if ((swap = SeeValue[Bishop] - swap) < int(result)) break;
      occupancy ^= lsb(next);
      attackers |= bishop_attacks(to, occupancy) & diagonal;
    } else if ((next = candidates & pieces(Rook))) {
      if ((swap = SeeValue[Rook] - swap) < int(result)) break;
      occupancy ^= lsb(next);
      attackers |= rook_attacks(to, occupancy) & straight;
    } else if ((next = candidates & pieces(Queen))) {
      swap = SeeValue[Queen] - swap;
      occupancy ^= lsb(next);
      attackers |= (bishop_attacks(to, occupancy) & diagonal) | (rook_attacks(to, occupancy) & straight);
    } else {
      return (attackers & pieces(~side)) ? !result : result;
    }
  }
  return result;
}

bool Position::is_draw_by_rule(int ply) const {
  if (state_->rule50 > 99 && (!checkers() || MoveList<MoveSet::All>(*this).size() > 0)) return true;
  if (state_->repetition && state_->repetition < ply) return true;
  return has_insufficient_material();
}

bool Position::has_repeated() const {
  const int limit = std::min(state_->rule50, state_->pliesFromNull);
  for (int plies = 0; plies <= limit; ++plies)
    if ((state_ - plies)->repetition) return true;
  return false;
}

bool Position::has_upcoming_repetition(int ply) const {
  const int limit = std::min(state_->rule50, state_->pliesFromNull);
  if (limit < 3) return false;

  const Key current = state_->key;
  Key opponentDifference = current ^ (state_ - 1)->key ^ zobrist::side();
  for (int plies = 3; plies <= limit; plies += 2) {
    const State& earlier = *(state_ - plies);
    opponentDifference ^= (state_ - plies + 1)->key ^ earlier.key ^ zobrist::side();
    if (opponentDifference) continue;

    const Move move = zobrist::reversible_move(current ^ earlier.key);
    if (!move) continue;
    if (between_bb(move.from(), move.to()) & occupied()) continue;
    if (ply > plies || earlier.repetition) return true;
  }
  return false;
}

bool Position::has_insufficient_material() const {
  if (pieces(Pawn) | pieces(Rook, Queen)) return false;
  const Bitboard minors = pieces(Knight, Bishop);
  if (!more_than_one(minors)) return true;
  return !pieces(Knight) && (!(minors & LightSquares) || !(minors & DarkSquares));
}

void Position::reserve(int plies) {
  const std::size_t index = std::size_t(state_ - states_.data());
  if (index + std::size_t(plies) + 1 < states_.size()) return;
  states_.resize(index + std::size_t(plies) + 2);
  state_ = states_.data() + index;
}

void Position::trim_history() {
  const std::ptrdiff_t reachable = std::min(state_->rule50, state_->pliesFromNull);
  const std::ptrdiff_t index = state_ - states_.data();
  if (index <= reachable) return;
  std::copy(state_ - reachable, state_ + 1, states_.data());
  state_ = states_.data() + reachable;
}

}  // namespace ruby
