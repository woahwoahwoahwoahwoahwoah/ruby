#include "engine/move_ordering.hpp"

#include <utility>

namespace ruby {

namespace {

constexpr int NoisyWeight = 7;

// Sorts the moves scoring at least the limit to the front, best first.
void partial_sort(ScoredMove* begin, ScoredMove* end, int limit) {
  ScoredMove* sorted = begin;
  for (ScoredMove* p = begin; p < end; ++p) {
    if (p->score < limit) continue;
    const ScoredMove entry = *p;
    *p = *sorted;
    ScoredMove* q = sorted;
    for (; q > begin && (q - 1)->score < entry.score; --q) *q = *(q - 1);
    *q = entry;
    ++sorted;
  }
}

}  // namespace

void Histories::clear() {
  for (auto& side : quiet)
    for (auto& entry : side) entry.reset(0);
  for (auto& piece : capture)
    for (auto& square : piece)
      for (auto& entry : square) entry.reset(-600);
  for (auto& bucket : pawn)
    for (auto& piece : bucket)
      for (auto& entry : piece) entry.reset(-1000);
  for (auto& check : continuation)
    for (auto& noisy : check)
      for (auto& piece : noisy)
        for (auto& square : piece)
          for (auto& inner : square)
            for (auto& entry : inner) entry.reset(-500);
  for (auto& piece : counter) piece.fill(Move::none());
  for (auto& side : pawnCorrection) side.fill({});
  for (auto& owner : nonPawnCorrection)
    for (auto& side : owner) side.fill({});
  for (auto& piece : continuationCorrection)
    for (auto& square : piece)
      for (auto& inner : square) inner.fill({});
}

MovePicker::MovePicker(const Position& pos, const Histories& histories,
                       const ContinuationSet& continuation, Move ttMove,
                       const Refutations& refutations, int depth)
    : pos_(pos), histories_(histories), continuation_(continuation), ttMove_(ttMove),
      refutations_(refutations), depth_(depth),
      stage_(pos.checkers() ? Stage::EvasionHash : Stage::MainHash) {
  if (refutations_.counter == refutations_.killers[0] ||
      refutations_.counter == refutations_.killers[1])
    refutations_.counter = Move::none();
  if (!ttMove_) advance();
}

MovePicker::MovePicker(const Position& pos, const Histories& histories,
                       const ContinuationSet& continuation, Move ttMove)
    : pos_(pos), histories_(histories), continuation_(continuation), ttMove_(ttMove),
      stage_(pos.checkers() ? Stage::EvasionHash : Stage::QuiesceHash) {
  if (!ttMove_) advance();
}

MovePicker::MovePicker(const Position& pos, const Histories& histories, Move ttMove, int threshold)
    : pos_(pos), histories_(histories), ttMove_(ttMove), threshold_(threshold), stage_(Stage::ProbHash) {
  if (ttMove_ && !(pos.is_capture(ttMove_) && pos.see_ge(ttMove_, threshold))) ttMove_ = Move::none();
  if (!ttMove_) advance();
}

void MovePicker::score_noisy() {
  for (ScoredMove* p = current_; p < end_; ++p) {
    const Move m = p->move;
    const PieceType captured = pos_.captured_type(m);
    p->score = NoisyWeight * SeeValue[captured] +
               histories_.capture[pos_.piece_on(m.from())][m.to()][captured];
    if (m.type() == MoveType::Promotion)
      p->score += m.promoted_to() == Queen ? NoisyWeight * SeeValue[Queen] : -20000;
  }
}

void MovePicker::score_quiets() {
  const Color us = pos_.side_to_move();
  const Color them = ~us;
  const Bitboard occupied = pos_.occupied();
  const Bitboard enemyPawns = pos_.pieces(them, Pawn);

  const Bitboard byPawn =
      them == White ? pawn_attacks_bb<White>(enemyPawns) : pawn_attacks_bb<Black>(enemyPawns);
  Bitboard byMinor = byPawn;
  for (Bitboard b = pos_.pieces(them, Knight); b;) byMinor |= knight_attacks(pop_lsb(b));
  for (Bitboard b = pos_.pieces(them, Bishop); b;) byMinor |= bishop_attacks(pop_lsb(b), occupied);
  Bitboard byRook = byMinor;
  for (Bitboard b = pos_.pieces(them, Rook); b;) byRook |= rook_attacks(pop_lsb(b), occupied);

  const auto& side = histories_.quiet[us];
  const auto& pawnTable = histories_.pawn_table(pos_);

  for (ScoredMove* p = current_; p < end_; ++p) {
    const Move m = p->move;
    const Square from = m.from();
    const Square to = m.to();
    const Piece piece = pos_.piece_on(from);
    const PieceType pt = type_of(piece);

    int score = 2 * side[std::size_t(m.from_to())];
    score += 2 * pawnTable[piece][to];
    score += 2 * (*continuation_[0])[piece][to];
    score += (*continuation_[1])[piece][to];
    score += (*continuation_[2])[piece][to] / 3;
    score += (*continuation_[3])[piece][to];
    score += (*continuation_[5])[piece][to];

    if ((pos_.check_squares(pt) & to) && pos_.see_ge(m, -75)) score += 16000;

    if (pt == Queen) {
      if (byRook & from) score += 50000;
      if (byRook & to) score -= 48000;
    } else if (pt == Rook) {
      if (byMinor & from) score += 25000;
      if (byMinor & to) score -= 24000;
    } else if (pt == Knight || pt == Bishop) {
      if (byPawn & from) score += 14500;
      if (byPawn & to) score -= 15000;
    }
    p->score = score;
  }
}

void MovePicker::score_evasions() {
  const Color us = pos_.side_to_move();
  for (ScoredMove* p = current_; p < end_; ++p) {
    const Move m = p->move;
    const Piece piece = pos_.piece_on(m.from());
    if (pos_.is_noisy(m)) {
      p->score = (1 << 28) + SeeValue[pos_.captured_type(m)] - int(type_of(piece));
    } else {
      p->score = histories_.quiet[us][std::size_t(m.from_to())] + (*continuation_[0])[piece][m.to()] +
                 histories_.pawn_table(pos_)[piece][m.to()];
    }
  }
}

Move MovePicker::select_best() {
  ScoredMove* best = current_;
  for (ScoredMove* p = current_ + 1; p < end_; ++p)
    if (p->score > best->score) best = p;
  std::swap(*current_, *best);
  return (current_++)->move;
}

Move MovePicker::next() {
  while (true) {
    switch (stage_) {
      case Stage::MainHash:
      case Stage::EvasionHash:
      case Stage::QuiesceHash:
      case Stage::ProbHash:
        advance();
        return ttMove_;

      case Stage::MainNoisyInit:
      case Stage::QuiesceInit:
      case Stage::ProbInit:
        end_ = generate_moves<MoveSet::Noisy>(pos_, current_);
        score_noisy();
        advance();
        break;

      case Stage::MainGoodNoisy:
        while (current_ < end_) {
          const Move m = select_best();
          if (m == ttMove_) continue;
          const int score = (current_ - 1)->score;
          if (pos_.see_ge(m, -score / 24)) return m;
          *badEnd_++ = *(current_ - 1);
        }
        advance();
        break;

      case Stage::MainKillerOne:
      case Stage::MainKillerTwo: {
        const Move m = refutations_.killers[stage_ == Stage::MainKillerTwo];
        advance();
        if (!skipQuiets_ && m && m != ttMove_) return m;
        break;
      }

      case Stage::MainCounter:
        advance();
        if (!skipQuiets_ && refutations_.counter && refutations_.counter != ttMove_)
          return refutations_.counter;
        break;

      case Stage::MainQuietInit:
        if (!skipQuiets_) {
          current_ = end_;
          end_ = generate_moves<MoveSet::Quiet>(pos_, current_);
          score_quiets();
          partial_sort(current_, end_, -3500 * depth_);
        }
        advance();
        break;

      case Stage::MainQuiet:
        while (!skipQuiets_ && current_ < end_) {
          const Move m = (current_++)->move;
          if (m != ttMove_ && !is_refutation(m)) return m;
        }
        current_ = moves_;
        end_ = badEnd_;
        advance();
        break;

      case Stage::MainBadNoisy:
        if (current_ < end_) return (current_++)->move;
        stage_ = Stage::Done;
        break;

      case Stage::EvasionInit:
        end_ = generate_moves<MoveSet::All>(pos_, current_);
        score_evasions();
        advance();
        break;

      case Stage::Evasion:
      case Stage::Quiesce:
        while (current_ < end_)
          if (const Move m = select_best(); m != ttMove_) return m;
        stage_ = Stage::Done;
        break;

      case Stage::Prob:
        while (current_ < end_)
          if (const Move m = select_best(); m != ttMove_ && pos_.see_ge(m, threshold_)) return m;
        stage_ = Stage::Done;
        break;

      case Stage::Done:
        return Move::none();
    }
  }
}

}  // namespace ruby
