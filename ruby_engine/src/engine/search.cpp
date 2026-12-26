#include "engine/search.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <new>
#include <optional>
#include <random>
#include <thread>
#include <utility>

#include "chess/movegen.hpp"
#include "endgame/endgame.hpp"
#include "engine/evaluation.hpp"
#include "engine/move_ordering.hpp"
#include "neural/evaluator.hpp"

namespace ruby {

struct RootMove {
  explicit RootMove(Move m) : pv{m} {}
  bool operator<(const RootMove& other) const {
    return score != other.score ? score > other.score : previousScore > other.previousScore;
  }

  std::vector<Move> pv;
  Value score = -ValueInfinite;
  Value previousScore = -ValueInfinite;
  Value averageScore = -ValueInfinite;
  Value reported = -ValueInfinite;
  Value most = ValueInfinite;
  Value charm = 0;
  Bound bound = Bound::Exact;
  int depth = 0;
  int selDepth = 0;
  int tableRank = 0;
  Value tableScore = ValueNone;
  std::uint64_t nodes = 0;
};

namespace {

constexpr int FramesBefore = 7;
constexpr int FramesAfter = 4;
constexpr int MaxTracked = 32;
constexpr int EvalOnlyDepth = -4;
constexpr int QuiesceDepth = 0;
constexpr int MaxPollInterval = 512;

struct Frame {
  PieceToHistory* continuation;
  PieceToCorrection* correction;
  Move move;
  Move excluded;
  Move killers[2];
  Value staticEval;
  int ply;
  int moveCount;
  int statScore;
  int cutoffs;
  bool inCheck;
  bool ttPv;
  bool ttHit;
  bool noisy;
};

bool better_root(const RootMove& a, const RootMove& b) {
  return a.tableRank != b.tableRank ? a.tableRank > b.tableRank : a < b;
}

std::vector<Candidate> candidates_among(const std::vector<RootMove>& roots) {
  std::vector<Candidate> found;
  Value before = -ValueInfinite;
  for (const RootMove& root : roots) before = std::max(before, root.previousScore);
  for (const RootMove& root : roots) {
    Value score = ValueNone;
    if (root.score != -ValueInfinite) score = root.score;
    else if (root.previousScore != -ValueInfinite && !found.empty() && found.front().score != ValueNone)
      score = found.front().score - (before - root.previousScore);
    found.push_back({root.pv[0], score, root.charm});
  }
  return found;
}

struct TrackedMoves {
  Move moves[MaxTracked];
  int count = 0;
  void add(Move m) {
    if (count < MaxTracked) moves[count++] = m;
  }
  const Move* begin() const { return moves; }
  const Move* end() const { return moves + count; }
};

struct ReductionTable {
  int entry[MaxMoves];
  ReductionTable() {
    entry[0] = 0;
    for (int i = 1; i < MaxMoves; ++i) entry[i] = int(20.85 * std::log(i));
  }
};
const ReductionTable Reductions;

int history_bonus(int depth) { return std::min(150 * depth - 90, 1600); }
int history_malus(int depth) { return std::min(620 * depth - 200, 2200); }

Value to_table(Value value, int ply) {
  return is_win(value) ? value + ply : is_loss(value) ? value - ply : value;
}

Value from_table(Value value, int ply, int rule50) {
  if (value == ValueNone) return ValueNone;
  if (is_win(value)) {
    if (value >= ValueMateInMaxPly && ValueMate - value > 100 - rule50) return ValueTbWinInMaxPly - 1;
    if (value < ValueMateInMaxPly && ValueTbWin - value > 100 - rule50) return ValueTbWinInMaxPly - 1;
    return value - ply;
  }
  if (is_loss(value)) {
    if (value <= -ValueMateInMaxPly && ValueMate + value > 100 - rule50) return -ValueTbWinInMaxPly + 1;
    if (value > -ValueMateInMaxPly && ValueTbWin + value > 100 - rule50) return -ValueTbWinInMaxPly + 1;
    return value + ply;
  }
  return value;
}

Key table_key(const Position& pos) {
  const int rule50 = pos.rule50();
  return rule50 < 14 ? pos.key() : pos.key() ^ (Key((rule50 - 6) / 8) * 0x9E3779B97F4A7C15ULL);
}

Value evaluate_neural(const Position& pos, NetworkEvaluator& evaluator, PawnTable& pawns, int ply,
                      const Taste& taste = {}) {
  const bool fewPieces = popcount(pos.occupied()) <= 8;
  if (fewPieces)
    if (const auto known = endgame::evaluate(pos)) return *known;
  Value base = 0;
  if (evaluator.network()->shape().correction)
    base = evaluate_handcrafted(pos, pawns, taste);
  else if (taste.any)
    base = evaluate_handcrafted(pos, pawns, taste) - evaluate_handcrafted(pos, pawns);
  Value judgement = evaluator.evaluate(pos, ply);
  if (fewPieces) {
    const Color stronger = base + judgement > 0 ? pos.side_to_move() : ~pos.side_to_move();
    const int scale = endgame::scale(pos, stronger);
    if (scale <= endgame::NormalScale / 4) judgement = judgement * scale / endgame::NormalScale;
  }
  return base + judgement;
}

}

class Worker {
 public:
  Worker(Search& owner, int index)
      : owner_(owner), index_(index), histories_(std::make_unique<Histories>()) {
    histories_->clear();
  }

  void clear() { histories_->clear(); }
  void start(const Position& pos, const std::vector<RootMove>& roots);
  void iterate();
  void report() const;
  void rewind();
  void restore(std::vector<RootMove> roots) { roots_ = std::move(roots); }
  void swap(std::unique_ptr<Histories>& histories) { histories_.swap(histories); }
  const RootMove& settle(std::size_t chosen);

  std::uint64_t nodes() const { return nodes_.load(std::memory_order_relaxed); }
  std::uint64_t tb_hits() const { return tbHits_.load(std::memory_order_relaxed); }
  const RootMove& best_root() const { return roots_.front(); }
  const std::vector<RootMove>& roots() const { return roots_; }
  int completed_depth() const { return completedDepth_; }
  bool finished() const { return finished_.load(std::memory_order_acquire); }
  std::int64_t stalled_ms() const {
    return std::chrono::duration_cast<std::chrono::milliseconds>(stalled_).count();
  }

  std::atomic<std::uint32_t> bestMoveChanges{0};

 private:
  enum class Node { Root, Pv, NonPv };

  template <Node N>
  Value search(Frame* ss, Value alpha, Value beta, int depth, bool cutNode);
  template <bool Pv>
  Value quiesce(Frame* ss, Value alpha, Value beta);

  bool stopped() const { return owner_.halted() && hasMove_; }
  std::optional<int> probe_tables(int depth);
  void poll_limits();
  void count_node() { nodes_.store(nodes() + 1, std::memory_order_relaxed); }
  Value draw_value() const {
    const Value cost = pos_.side_to_move() == owner_.taste_.side ? owner_.drawCost_ : -owner_.drawCost_;
    return ValueDraw - 1 + Value(nodes() & 2) - cost;
  }

  Key key_at(const Frame* ss) const {
    const Key key = table_key(pos_) ^ owner_.tasteKey_;
    if (vision_ > MaxPly) return key;
    const int seen = std::max(vision_ - ss->ply, 0);
    const int recapture = seen || !(ss - 1)->noisy ? 0 : 1 + (ss - 1)->move.to();
    return key ^ Key(1 + seen + 128 * recapture) * 0xD6E8FEB86659FD93ULL;
  }
  bool overlooks(const Frame* ss, Move m) const;

  void make(Frame* ss, Move m, bool givesCheck);
  void unmake(Move m) { pos_.unmake(m); }

  Value evaluate(int ply);
  int correction(const Frame* ss) const;
  void update_correction(const Frame* ss, int bonus);
  static Value corrected(Value raw, int correction) {
    return std::clamp(raw + correction, -ValueTbWinInMaxPly + 1, ValueTbWinInMaxPly - 1);
  }

  ContinuationSet continuation_set(const Frame* ss) const {
    return {(ss - 1)->continuation, (ss - 2)->continuation, (ss - 3)->continuation,
            (ss - 4)->continuation, (ss - 5)->continuation, (ss - 6)->continuation};
  }
  void update_continuation(Frame* ss, Piece piece, Square to, int bonus);
  void update_quiet(Frame* ss, Move m, int bonus);
  void update_noisy(Move m, int bonus);
  void reward_cutoff(Frame* ss, Move best, const TrackedMoves& quiets, const TrackedMoves& noisies,
                     int depth, bool wasHashMove);

  int reduction(bool improving, int depth, int moveCount, int delta) const {
    const int base = Reductions.entry[depth] * Reductions.entry[moveCount];
    return base + 1250 - delta * 850 / rootDelta_ + (improving ? 0 : base * 200 / 512);
  }

  void copy_pv(int ply, Move m) {
    pv_[ply][0] = m;
    std::copy_n(pv_[ply + 1], pvLength_[ply + 1], pv_[ply] + 1);
    pvLength_[ply] = pvLength_[ply + 1] + 1;
  }

  Search& owner_;
  const int index_;
  std::unique_ptr<Histories> histories_;
  PawnTable pawnTable_;
  NetworkEvaluator evaluator_;
  Position pos_;
  std::vector<RootMove> roots_;
  std::atomic<std::uint64_t> nodes_{0};
  std::atomic<std::uint64_t> tbHits_{0};
  std::atomic<bool> finished_{false};
  Frame frames_[FramesBefore + MaxPly + FramesAfter];
  Move pv_[MaxPly + 2][MaxPly + 2];
  int pvLength_[MaxPly + 2];
  int pollCountdown_ = 0;
  int pollInterval_ = MaxPollInterval;
  Clock::time_point lastPoll_{};
  Clock::duration stalled_{};
  int pvIndex_ = 0;
  int pvGroupEnd_ = 0;
  int selDepth_ = 0;
  int rootDepth_ = 0;
  int completedDepth_ = 0;
  int rootDelta_ = 1;
  int nullMinPly_ = 0;
  bool hasMove_ = false;
  Value rootEval_ = ValueNone;
  int vision_ = 0;
};

void Worker::start(const Position& pos, const std::vector<RootMove>& roots) {
  pos_ = pos;
  pos_.reserve(MaxPly + FramesAfter);
  roots_ = roots;
  evaluator_.set_network(owner_.network_);
  evaluator_.position_changed(0);
  nodes_ = 0;
  tbHits_ = 0;
  finished_ = false;
  bestMoveChanges = 0;
  pollCountdown_ = 0;
  lastPoll_ = owner_.limits_.start;
  stalled_ = {};
  completedDepth_ = 0;
  hasMove_ = false;
  nullMinPly_ = 0;
  selDepth_ = 0;
  vision_ = owner_.settings.tacticalVision ? 2 * owner_.settings.tacticalVision : MaxPly + 1;
}

bool Worker::overlooks(const Frame* ss, Move m) const {
  if (ss->ply < vision_ || ss->inCheck) return false;
  if (pos_.is_capture(m)) return !(ss - 1)->noisy || m.to() != (ss - 1)->move.to();
  return m.type() != MoveType::Promotion && (pos_.gives_check(m) || !pos_.see_ge(m, 0));
}

void Worker::poll_limits() {
  if (--pollCountdown_ > 0) return;
  const SearchLimits& limits = owner_.limits_;

  const Clock::time_point now = Clock::now();
  const auto gap = now - lastPoll_;
  lastPoll_ = now;
  if (gap > std::chrono::milliseconds(3)) {
    pollInterval_ = std::max(pollInterval_ / 4, 1);
    stalled_ += gap;
  } else if (gap < std::chrono::milliseconds(1)) {
    pollInterval_ = std::min(pollInterval_ * 2, MaxPollInterval);
  }

  pollCountdown_ = pollInterval_;
  if (limits.nodes) {
    const std::uint64_t total = owner_.total_nodes();
    if (total >= limits.nodes) {
      owner_.finish();
      return;
    }
    pollCountdown_ = int(std::clamp<std::uint64_t>((limits.nodes - total) / 2, 1, std::uint64_t(pollInterval_)));
  }
  if (owner_.pondering_.load(std::memory_order_relaxed)) return;
  if (owner_.clock_.active() && owner_.clock_.elapsed() >= owner_.clock_.maximum()) owner_.finish();
}

std::optional<int> Worker::probe_tables(int depth) {
  const int pieces = popcount(pos_.occupied());
  if (pieces > owner_.probePieces_ || pos_.rule50() != 0 || pos_.castling() ||
      (pieces == owner_.probePieces_ && depth < owner_.settings.tablebaseDepth))
    return std::nullopt;
  const auto wdl = owner_.tablebases_.probe_wdl(pos_);
  if (!wdl) return std::nullopt;
  tbHits_.store(tb_hits() + 1, std::memory_order_relaxed);
  return int(*wdl);
}

void Worker::make(Frame* ss, Move m, bool givesCheck) {
  const Piece piece = pos_.piece_on(m.from());
  ss->move = m;
  ss->noisy = pos_.is_noisy(m);
  ss->continuation = &histories_->continuation[ss->inCheck][ss->noisy][piece][m.to()];
  ss->correction = &histories_->continuationCorrection[piece][m.to()];
  count_node();
  pos_.make(m, givesCheck);
  evaluator_.position_changed(ss->ply + 1);
}

Value Worker::evaluate(int ply) {
  const Value value = evaluator_.network() ? evaluate_neural(pos_, evaluator_, pawnTable_, ply, owner_.taste_)
                                           : evaluate_handcrafted(pos_, pawnTable_, owner_.taste_);
  const Value faded = std::abs(value) >= endgame::KnownWin ? value : value - value * pos_.rule50() / 220;
  return std::clamp(faded, -ValueTbWinInMaxPly + 1, ValueTbWinInMaxPly - 1);
}

int Worker::correction(const Frame* ss) const {
  const Color us = pos_.side_to_move();
  const Histories& h = *histories_;
  constexpr std::size_t Buckets = Histories::CorrectionBuckets;
  int sum = 7 * h.pawnCorrection[us][pos_.pawn_key() % Buckets];
  sum += 6 * h.nonPawnCorrection[White][us][pos_.non_pawn_key(White) % Buckets];
  sum += 6 * h.nonPawnCorrection[Black][us][pos_.non_pawn_key(Black) % Buckets];
  const Move previous = (ss - 1)->move;
  if (previous && previous != Move::null() && (ss - 2)->correction)
    sum += 6 * (*(ss - 2)->correction)[pos_.piece_on(previous.to())][previous.to()];
  return sum / 128;
}

void Worker::update_correction(const Frame* ss, int bonus) {
  const Color us = pos_.side_to_move();
  Histories& h = *histories_;
  constexpr std::size_t Buckets = Histories::CorrectionBuckets;
  h.pawnCorrection[us][pos_.pawn_key() % Buckets].update(bonus);
  h.nonPawnCorrection[White][us][pos_.non_pawn_key(White) % Buckets].update(bonus);
  h.nonPawnCorrection[Black][us][pos_.non_pawn_key(Black) % Buckets].update(bonus);
  const Move previous = (ss - 1)->move;
  if (previous && previous != Move::null() && (ss - 2)->correction)
    (*(ss - 2)->correction)[pos_.piece_on(previous.to())][previous.to()].update(bonus);
}

void Worker::update_continuation(Frame* ss, Piece piece, Square to, int bonus) {
  constexpr std::pair<int, int> Plies[] = {{1, 128}, {2, 84}, {3, 38}, {4, 70}, {6, 58}};
  for (const auto& [plies, weight] : Plies) {
    if (ss->inCheck && plies > 2) break;
    const Move earlier = (ss - plies)->move;
    if (earlier && earlier != Move::null())
      (*(ss - plies)->continuation)[piece][to].update(bonus * weight / 128);
  }
}

void Worker::update_quiet(Frame* ss, Move m, int bonus) {
  const Piece piece = pos_.piece_on(m.from());
  histories_->quiet[pos_.side_to_move()][std::size_t(m.from_to())].update(bonus);
  histories_->pawn_table(pos_)[piece][m.to()].update(bonus * (bonus > 0 ? 108 : 70) / 128);
  update_continuation(ss, piece, m.to(), bonus);
}

void Worker::update_noisy(Move m, int bonus) {
  histories_->capture[pos_.piece_on(m.from())][m.to()][pos_.captured_type(m)].update(bonus);
}

void Worker::reward_cutoff(Frame* ss, Move best, const TrackedMoves& quiets,
                           const TrackedMoves& noisies, int depth, bool wasHashMove) {
  const int bonus = history_bonus(depth) + 300 * wasHashMove;
  const int malus = history_malus(depth);
  const Move previous = (ss - 1)->move;
  const bool hasPrevious = previous && previous != Move::null();

  if (!pos_.is_noisy(best)) {
    update_quiet(ss, best, bonus);
    for (Move m : quiets) update_quiet(ss, m, -malus);
    if (ss->killers[0] != best) {
      ss->killers[1] = ss->killers[0];
      ss->killers[0] = best;
    }
    if (hasPrevious) histories_->counter[pos_.piece_on(previous.to())][previous.to()] = best;
  } else {
    update_noisy(best, bonus);
  }

  if (hasPrevious && !(ss - 1)->noisy && (ss - 1)->moveCount == 1 + (ss - 1)->ttHit)
    update_continuation(ss - 1, pos_.piece_on(previous.to()), previous.to(), -malus * 7 / 8);
  for (Move m : noisies) update_noisy(m, -malus);
}

template <Worker::Node N>
Value Worker::search(Frame* ss, Value alpha, Value beta, int depth, bool cutNode) {
  constexpr bool Root = N == Node::Root;
  constexpr bool Pv = N != Node::NonPv;

  if (depth <= 0) return quiesce<Pv>(ss, alpha, beta);
  depth = std::min(depth, MaxPly - 1);

  if (!Root && alpha < ValueDraw && pos_.has_upcoming_repetition(ss->ply)) {
    alpha = draw_value();
    if (alpha >= beta) return alpha;
  }

  Histories& histories = *histories_;
  const Color us = pos_.side_to_move();
  const bool inCheck = pos_.checkers() != 0;
  ss->inCheck = inCheck;
  ss->moveCount = 0;
  if constexpr (Pv) {
    pvLength_[ss->ply] = 0;
    selDepth_ = std::max(selDepth_, ss->ply + 1);
  }
  if (index_ == 0) poll_limits();

  if constexpr (!Root) {
    if (stopped()) return ValueDraw;
    if (pos_.is_draw_by_rule(ss->ply)) return draw_value();
    if (ss->ply >= MaxPly) return inCheck ? ValueDraw : evaluate(ss->ply);
    alpha = std::max(mated_in(ss->ply), alpha);
    beta = std::min(mate_in(ss->ply + 1), beta);
    if (alpha >= beta) return alpha;
  }

  (ss + 1)->excluded = Move::none();
  (ss + 2)->cutoffs = 0;
  (ss + 2)->killers[0] = (ss + 2)->killers[1] = Move::none();
  ss->statScore = 0;

  const Move excluded = ss->excluded;
  const Key key = key_at(ss);
  const auto [ttHit, tt, slot] = owner_.table_.probe(key);
  ss->ttHit = ttHit;
  const Value ttValue = ttHit ? from_table(tt.value, ss->ply, pos_.rule50()) : ValueNone;
  Move ttMove = Root ? roots_[std::size_t(pvIndex_)].pv[0] : tt.move;
  if (!Root && ttMove && !pos_.is_legal(ttMove)) ttMove = Move::none();
  const bool ttNoisy = ttMove && pos_.is_noisy(ttMove);
  if (!excluded) ss->ttPv = Pv || (ttHit && tt.pv);

  const Move previous = (ss - 1)->move;
  const bool hasPrevious = previous && previous != Move::null();
  const Square previousTo = hasPrevious ? previous.to() : NoSquare;
  const bool previousNoisy = (ss - 1)->noisy;

  if (!Pv && !excluded && ttHit && ttValue != ValueNone && tt.depth > depth - (ttValue <= beta) &&
      has_bound(tt.bound, ttValue >= beta ? Bound::Lower : Bound::Upper)) {
    if (ttMove && ttValue >= beta) {
      if (!ttNoisy) update_quiet(ss, ttMove, history_bonus(depth));
      if (hasPrevious && !previousNoisy && (ss - 1)->moveCount <= 3)
        update_continuation(ss - 1, pos_.piece_on(previousTo), previousTo, -history_malus(depth + 1));
    }
    if (pos_.rule50() < 90) return ttValue;
  }

  Value bestValue = -ValueInfinite;
  Value highestValue = ValueInfinite;
  if (!Root && !excluded && owner_.probePieces_) {
    if (const auto result = probe_tables(depth)) {
      const int margin = owner_.settings.tablebaseFiftyMoveRule;
      const Value certain = ValueTbWin - ss->ply;
      const Value value = *result > margin    ? certain
                          : *result < -margin ? -certain
                                              : ValueDraw + 2 * *result * margin;
      const Bound bound = *result > margin    ? Bound::Lower
                          : *result < -margin ? Bound::Upper
                                              : Bound::Exact;
      if (bound == Bound::Exact || (bound == Bound::Lower ? value >= beta : value <= alpha)) {
        owner_.table_.store(slot, key, Move::none(), to_table(value, ss->ply), ValueNone,
                            std::min(depth + 6, MaxPly - 1), bound, ss->ttPv);
        return value;
      }
      if (Pv && bound == Bound::Lower) {
        bestValue = value;
        alpha = std::max(alpha, bestValue);
      } else if (Pv) {
        highestValue = value;
      }
    }
  }

  Value rawEval = ValueNone;
  Value eval = ValueNone;
  int correctionValue = 0;
  bool improving = false;
  bool opponentWorsening = false;

  if (inCheck) {
    ss->staticEval = (ss - 2)->staticEval;
  } else {
    if (excluded) {
      rawEval = eval = ss->staticEval;
    } else {
      rawEval = ttHit && tt.eval != ValueNone ? tt.eval : evaluate(ss->ply);
      correctionValue = correction(ss);
      ss->staticEval = eval = corrected(rawEval, correctionValue);
      if (!ttHit)
        owner_.table_.store(slot, key, Move::none(), ValueNone, rawEval, EvalOnlyDepth, Bound::None,
                            ss->ttPv);
      else if (ttValue != ValueNone &&
               has_bound(tt.bound, ttValue > eval ? Bound::Lower : Bound::Upper))
        eval = ttValue;
    }

    if (hasPrevious && !(ss - 1)->inCheck && !previousNoisy && (ss - 1)->staticEval != ValueNone) {
      const int swing =
          std::clamp(-18 * ((ss - 1)->staticEval + ss->staticEval), -1700, 1400) + 560;
      histories.quiet[~us][std::size_t(previous.from_to())].update(swing);
      if (type_of(pos_.piece_on(previousTo)) != Pawn && previous.type() != MoveType::Promotion)
        histories.pawn_table(pos_)[pos_.piece_on(previousTo)][previousTo].update(swing * 3 / 4);
    }

    improving = (ss - 2)->staticEval != ValueNone && ss->staticEval > (ss - 2)->staticEval;
    opponentWorsening =
        (ss - 1)->staticEval != ValueNone && ss->staticEval > -(ss - 1)->staticEval;

    if constexpr (!Pv) {
      if (eval < alpha - 230 - 150 * depth * depth) {
        const Value value = quiesce<false>(ss, alpha - 1, alpha);
        if (value < alpha && !is_decisive(value)) return value;
      }

      const int margin = (75 - 18 * (cutNode && !ttHit)) * (depth - improving) -
                         22 * opponentWorsening + (ss - 1)->statScore / 700;
      if (!ss->ttPv && depth < 11 && eval >= beta && eval - margin >= beta &&
          (!ttMove || ttNoisy) && !is_loss(beta) && !is_win(eval))
        return beta + (eval - beta) / 3;

      if (cutNode && (ss - 1)->move != Move::null() && eval >= beta &&
          ss->staticEval >= beta - 11 * depth + 190 && !excluded && pos_.has_non_pawn_material(us) &&
          ss->ply >= nullMinPly_ && !is_loss(beta)) {
        const int reduced = depth - (std::min((eval - beta) / 140, 5) + depth / 3 + 4);
        ss->move = Move::null();
        ss->noisy = false;
        ss->continuation = &histories.continuation[0][0][NoPiece][A1];
        ss->correction = nullptr;
        owner_.table_.prefetch(pos_.key() ^ zobrist::side());
        pos_.make_null();
        evaluator_.position_changed(ss->ply + 1);
        const Value value = -search<Node::NonPv>(ss + 1, -beta, -beta + 1, reduced, false);
        pos_.unmake_null();
        if (stopped()) return ValueDraw;
        if (value >= beta && !is_win(value)) {
          if (nullMinPly_ || depth < 16) return value;
          nullMinPly_ = ss->ply + 3 * reduced / 4;
          const Value verified = search<Node::NonPv>(ss, beta - 1, beta, reduced, false);
          nullMinPly_ = 0;
          if (verified >= beta) return value;
        }
      }
    }

    if (Pv && !ttMove) depth -= 2;
    if (depth <= 0) return quiesce<Pv>(ss, alpha, beta);
    if (cutNode && depth >= 7 && (!ttMove || tt.bound == Bound::Upper)) depth -= 1 + !ttMove;

    const Value probBeta = beta + 150 - 45 * improving;
    if (!Pv && depth > 4 && !excluded && !is_decisive(beta) && ss->ply < vision_ &&
        !(ttHit && tt.depth >= depth - 3 && ttValue != ValueNone && ttValue < probBeta)) {
      MovePicker picker(pos_, histories, ttMove, probBeta - ss->staticEval);
      while (const Move m = picker.next()) {
        owner_.table_.prefetch(pos_.key_after(m));
        make(ss, m, pos_.gives_check(m));
        Value value = -quiesce<false>(ss + 1, -probBeta, -probBeta + 1);
        if (value >= probBeta)
          value = -search<Node::NonPv>(ss + 1, -probBeta, -probBeta + 1, depth - 4, !cutNode);
        unmake(m);
        if (stopped()) return ValueDraw;
        if (value >= probBeta) {
          update_noisy(m, history_bonus(depth - 2));
          owner_.table_.store(slot, key, m, to_table(value, ss->ply), rawEval, depth - 3,
                              Bound::Lower, ss->ttPv);
          return is_decisive(value) ? value : value - (probBeta - beta);
        }
      }
    }
  }

  const ContinuationSet continuation = continuation_set(ss);
  MovePicker::Refutations refutations{
      {ss->killers[0], ss->killers[1]},
      hasPrevious ? histories.counter[pos_.piece_on(previousTo)][previousTo] : Move::none()};
  for (Move* m : {&refutations.killers[0], &refutations.killers[1], &refutations.counter})
    if (*m && (pos_.is_capture(*m) || pos_.is_noisy(*m) || !pos_.is_legal(*m))) *m = Move::none();

  MovePicker picker(pos_, histories, continuation, ttMove, refutations, depth);
  TrackedMoves quiets;
  TrackedMoves noisies;
  Move bestMove = Move::none();
  int moveCount = 0;
  bool overlooked = false;

  while (const Move m = picker.next()) {
    if (m == excluded) continue;
    if (!Root && overlooks(ss, m)) {
      overlooked = true;
      continue;
    }
    Value charm = 0;
    [[maybe_unused]] RootMove* root = nullptr;
    if constexpr (Root) {
      const auto end = roots_.begin() + pvGroupEnd_;
      const auto found = std::find_if(roots_.begin() + pvIndex_, end,
                                      [m](const RootMove& entry) { return entry.pv[0] == m; });
      if (found == end) continue;
      root = &*found;
      charm = root->charm;
    }
    const auto charmed = [charm](Value value) { return is_decisive(value) ? value : value + charm; };
    const auto uncharmed = [charm](Value bound) { return is_decisive(bound) ? bound : bound - charm; };

    ss->moveCount = ++moveCount;
    if (Root && index_ == 0 && owner_.onCurrentMove && owner_.clock_.elapsed() > 3000)
      owner_.onCurrentMove(rootDepth_, m, moveCount + pvIndex_);
    if constexpr (Pv) pvLength_[ss->ply + 1] = 0;

    const Piece piece = pos_.piece_on(m.from());
    const Square to = m.to();
    const bool noisy = pos_.is_noisy(m);
    const bool givesCheck = pos_.gives_check(m);
    int extension = 0;
    int newDepth = depth - 1;
    int r = reduction(improving, depth, std::min(moveCount, MaxMoves - 1), beta - alpha);

    if (!Root && pos_.has_non_pawn_material(us) && !is_loss(bestValue)) {
      if (moveCount >= (3 + depth * depth) / (2 - improving)) picker.skip_quiets();
      int lmrDepth = newDepth - r / 1024;

      if (noisy || givesCheck) {
        const PieceType captured = pos_.captured_type(m);
        const int history = histories.capture[piece][to][captured];
        if (!givesCheck && lmrDepth < 7 && !inCheck) {
          const Value futility =
              ss->staticEval + 170 + 130 * lmrDepth + SeeValue[captured] + history / 12;
          if (futility <= alpha) continue;
        }
        const int slack = std::clamp(history / 60, -90 * depth, 75 * depth);
        if (!pos_.see_ge(m, -80 * depth - slack)) continue;
      } else {
        int history = (*continuation[0])[piece][to] + (*continuation[1])[piece][to] +
                      histories.pawn_table(pos_)[piece][to];
        if (history < -4200 * depth) continue;
        history += 2 * histories.quiet[us][std::size_t(m.from_to())];
        lmrDepth += history / 3800;

        const Value futility = ss->staticEval + (bestMove ? 45 : 110) + 80 * lmrDepth;
        if (!inCheck && lmrDepth < 12 && futility <= alpha) {
          if (bestValue <= futility && !is_decisive(bestValue) && !is_win(futility))
            bestValue = futility;
          continue;
        }
        lmrDepth = std::max(lmrDepth, 0);
        if (!pos_.see_ge(m, -16 * lmrDepth * lmrDepth)) continue;
      }
    }

    if (ss->ply < rootDepth_ * 2) {
      if (!Root && m == ttMove && !excluded && depth >= 5 + ss->ttPv && ttValue != ValueNone &&
          !is_decisive(ttValue) && has_bound(tt.bound, Bound::Lower) && tt.depth >= depth - 3) {
        const Value singularBeta = ttValue - (42 + 44 * (ss->ttPv && !Pv)) * depth / 64;
        ss->excluded = m;
        const Value value =
            search<Node::NonPv>(ss, singularBeta - 1, singularBeta, newDepth / 2, cutNode);
        ss->excluded = Move::none();
        ss->moveCount = moveCount;
        if (stopped()) return ValueDraw;

        if (value < singularBeta) {
          const int doubleMargin = 120 * Pv - 80 * !ttNoisy + 12;
          const int tripleMargin = 60 + 150 * Pv - 90 * !ttNoisy + 40 * ss->ttPv;
          extension = 1 + (value < singularBeta - std::max(doubleMargin, Pv ? 20 : 4)) +
                      (value < singularBeta - std::max(tripleMargin, 40));
          depth += !Pv && depth < 14;
        } else if (value >= beta && !is_decisive(value)) {
          return value;
        } else if (ttValue >= beta) {
          extension = -3;
        } else if (cutNode) {
          extension = -2;
        }
      } else if (givesCheck && depth > 7 && pos_.see_ge(m, 0)) {
        extension = 1;
      }
    }
    newDepth += extension;

    owner_.table_.prefetch(pos_.key_after(m));
    const std::uint64_t nodesBefore = nodes();
    const PieceType captured = pos_.captured_type(m);
    if (noisy)
      ss->statScore = 7 * SeeValue[captured] + histories.capture[piece][to][captured] - 4500;
    else
      ss->statScore = 2 * histories.quiet[us][std::size_t(m.from_to())] +
                      (*continuation[0])[piece][to] + (*continuation[1])[piece][to] - 3800;

    make(ss, m, givesCheck);

    if (ss->ttPv)
      r -= 1900 + 900 * (ttValue != ValueNone && ttValue > alpha) +
           900 * (ttHit && tt.depth >= depth);
    if (Pv) r -= 1000;
    r += 300 - 60 * moveCount - std::abs(correctionValue) * 6;
    if (cutNode) r += 2500 + 900 * !ttMove;
    if (ttNoisy) r += 1050;
    if ((ss + 1)->cutoffs > 3) r += 950;
    if (m == ttMove) r -= 2000;
    r -= ss->statScore / 9;

    Value value = -ValueInfinite;
    if (depth >= 2 && moveCount > 1) {
      const int reducedDepth =
          std::max(1, std::min(newDepth - r / 1024, newDepth + (Pv || cutNode)));
      const Value bound = uncharmed(alpha);
      value = charmed(-search<Node::NonPv>(ss + 1, -(bound + 1), -bound, reducedDepth, true));
      if (value > alpha && reducedDepth < newDepth) {
        newDepth += value > bestValue + 35 + 2 * newDepth;
        newDepth -= value < bestValue + 8;
        if (newDepth > reducedDepth)
          value = charmed(-search<Node::NonPv>(ss + 1, -(bound + 1), -bound, newDepth, !cutNode));
        const int bonus = value <= alpha  ? -history_malus(newDepth)
                          : value >= beta ? history_bonus(newDepth)
                                          : 0;
        if (bonus) update_continuation(ss, piece, to, bonus);
      }
    } else if (!Pv || moveCount > 1) {
      if (!ttMove) r += 1100;
      const Value bound = uncharmed(alpha);
      value = charmed(-search<Node::NonPv>(ss + 1, -(bound + 1), -bound, newDepth - (r > 3600), !cutNode));
    }

    if (Pv && (moveCount == 1 || value > alpha)) {
      pvLength_[ss->ply + 1] = 0;
      value = charmed(-search<Node::Pv>(ss + 1, -uncharmed(beta), -uncharmed(alpha), newDepth, false));
    }
    unmake(m);
    if (stopped()) return ValueDraw;

    if constexpr (Root) {
      root->nodes += nodes() - nodesBefore;
      root->most = value;
      root->averageScore =
          root->averageScore == -ValueInfinite ? value : (value + root->averageScore) / 2;
      if (moveCount == 1 || value > alpha) {
        root->score = root->reported = value;
        root->depth = rootDepth_;
        root->selDepth = selDepth_;
        root->bound = value >= beta ? Bound::Lower : value <= alpha ? Bound::Upper : Bound::Exact;
        if (root->bound != Bound::Exact) root->reported = value >= beta ? beta : alpha;
        const Move* const line = pv_[1];
        const std::size_t length = std::size_t(pvLength_[1]);
        if (root->bound == Bound::Exact || length >= root->pv.size() ||
            !std::equal(line, line + length, root->pv.begin() + 1)) {
          root->pv.resize(1);
          root->pv.insert(root->pv.end(), line, line + length);
        }
        if (moveCount > 1 && !pvIndex_) bestMoveChanges.fetch_add(1, std::memory_order_relaxed);
      } else {
        root->score = -ValueInfinite;
      }
    }

    if (value > bestValue) {
      bestValue = value;
      if (value > alpha) {
        bestMove = m;
        if (Pv && !Root) copy_pv(ss->ply, m);
        if (value >= beta) {
          ss->cutoffs += extension < 2 || Pv;
          break;
        }
        if (depth > 2 && depth < 12 && !is_decisive(value)) depth -= 1 + (depth < 8);
        depth = std::max(depth, 1);
        alpha = value;
      }
    }
    if (m != bestMove) (noisy ? noisies : quiets).add(m);
  }

  if (moveCount == 0) {
    bestValue = excluded     ? alpha
                : inCheck    ? mated_in(ss->ply)
                : overlooked ? ss->staticEval
                             : ValueDraw;
  } else if (bestMove) {
    reward_cutoff(ss, bestMove, quiets, noisies, depth, bestMove == ttMove);
  } else if (hasPrevious && !previousNoisy) {
    const int weight = 60 * (depth > 5) + 70 * (Pv || cutNode) + 80 * ((ss - 1)->moveCount > 8) +
                       60 * (!inCheck && bestValue <= ss->staticEval - 45) +
                       60 * (!(ss - 1)->inCheck && (ss - 1)->staticEval != ValueNone &&
                             bestValue <= -(ss - 1)->staticEval - 35);
    if (weight) {
      const int bonus = history_bonus(depth) * weight / 128;
      const Piece piece = pos_.piece_on(previousTo);
      update_continuation(ss - 1, piece, previousTo, bonus);
      histories.quiet[~us][std::size_t(previous.from_to())].update(bonus / 2);
    }
  }

  if (Pv) bestValue = std::min(bestValue, highestValue);
  if (bestValue >= beta && !is_decisive(bestValue) && !is_decisive(beta) && !is_decisive(alpha))
    bestValue = (bestValue * depth + beta) / (depth + 1);
  if (bestValue <= alpha) ss->ttPv = ss->ttPv || ((ss - 1)->ttPv && depth > 3);

  if (!excluded && !(Root && pvIndex_)) {
    const Bound bound = bestValue >= beta    ? Bound::Lower
                        : (Pv && bestMove) ? Bound::Exact
                                           : Bound::Upper;
    owner_.table_.store(slot, key, bestMove, to_table(bestValue, ss->ply), rawEval, depth, bound,
                        ss->ttPv);
  }

  if (!inCheck && !excluded && !(bestMove && pos_.is_noisy(bestMove)) &&
      !(bestValue >= beta && bestValue <= ss->staticEval) &&
      !(!bestMove && bestValue >= ss->staticEval))
    update_correction(ss, std::clamp((bestValue - ss->staticEval) * depth / 4, -256, 256));

  return bestValue;
}

template <bool Pv>
Value Worker::quiesce(Frame* ss, Value alpha, Value beta) {
  if (alpha < ValueDraw && pos_.has_upcoming_repetition(ss->ply)) {
    alpha = draw_value();
    if (alpha >= beta) return alpha;
  }

  const bool inCheck = pos_.checkers() != 0;
  ss->inCheck = inCheck;
  ss->moveCount = 0;
  if constexpr (Pv) {
    pvLength_[ss->ply] = 0;
    selDepth_ = std::max(selDepth_, ss->ply + 1);
  }
  if (index_ == 0) poll_limits();
  if (stopped()) return ValueDraw;
  if (pos_.is_draw_by_rule(ss->ply)) return draw_value();
  if (ss->ply >= MaxPly) return inCheck ? ValueDraw : evaluate(ss->ply);

  const Key key = key_at(ss);
  const auto [ttHit, tt, slot] = owner_.table_.probe(key);
  ss->ttHit = ttHit;
  const Value ttValue = ttHit ? from_table(tt.value, ss->ply, pos_.rule50()) : ValueNone;
  const bool ttPv = ttHit && tt.pv;
  Move ttMove = tt.move;
  if (ttMove && ((!inCheck && !pos_.is_noisy(ttMove)) || !pos_.is_legal(ttMove)))
    ttMove = Move::none();

  if (!Pv && ttHit && ttValue != ValueNone && tt.depth >= QuiesceDepth &&
      has_bound(tt.bound, ttValue >= beta ? Bound::Lower : Bound::Upper))
    return ttValue;

  Value rawEval = ValueNone;
  Value bestValue = -ValueInfinite;
  Value futilityBase = -ValueInfinite;
  if (inCheck) {
    ss->staticEval = (ss - 2)->staticEval;
  } else {
    rawEval = ttHit && tt.eval != ValueNone ? tt.eval : evaluate(ss->ply);
    ss->staticEval = bestValue = corrected(rawEval, correction(ss));
    if (ttValue != ValueNone && !is_decisive(ttValue) &&
        has_bound(tt.bound, ttValue > bestValue ? Bound::Lower : Bound::Upper))
      bestValue = ttValue;
    if (bestValue >= beta) {
      if (!is_decisive(bestValue)) bestValue = (bestValue + beta) / 2;
      if (!ttHit)
        owner_.table_.store(slot, key, Move::none(), to_table(bestValue, ss->ply), rawEval,
                            EvalOnlyDepth, Bound::Lower, false);
      return bestValue;
    }
    alpha = std::max(alpha, bestValue);
    futilityBase = ss->staticEval + 190;
  }

  const Histories& histories = *histories_;
  const ContinuationSet continuation = continuation_set(ss);
  const Move previous = (ss - 1)->move;
  const Square previousTo = previous && previous != Move::null() ? previous.to() : NoSquare;
  MovePicker picker(pos_, histories, continuation, ttMove);
  Move bestMove = Move::none();
  int moveCount = 0;

  while (const Move m = picker.next()) {
    if (overlooks(ss, m)) continue;
    const bool givesCheck = pos_.gives_check(m);
    const bool noisy = pos_.is_noisy(m);
    ++moveCount;

    if (!is_loss(bestValue)) {
      if (!givesCheck && m.to() != previousTo && !inCheck && m.type() != MoveType::Promotion) {
        if (moveCount > 2) continue;
        const Value futility = futilityBase + SeeValue[pos_.captured_type(m)];
        if (futility <= alpha) {
          bestValue = std::max(bestValue, futility);
          continue;
        }
        if (!pos_.see_ge(m, alpha - futilityBase)) {
          bestValue = std::max(bestValue, std::min(alpha, futilityBase));
          continue;
        }
      }
      if (!noisy) {
        const Piece piece = pos_.piece_on(m.from());
        if ((*continuation[0])[piece][m.to()] + histories.pawn_table(pos_)[piece][m.to()] <= 4500)
          continue;
      }
      if (!pos_.see_ge(m, -40)) continue;
    }

    owner_.table_.prefetch(pos_.key_after(m));
    make(ss, m, givesCheck);
    const Value value = -quiesce<Pv>(ss + 1, -beta, -alpha);
    unmake(m);
    if (stopped()) return ValueDraw;

    if (value > bestValue) {
      bestValue = value;
      if (value > alpha) {
        bestMove = m;
        if constexpr (Pv) copy_pv(ss->ply, m);
        if (value >= beta) break;
        alpha = value;
      }
    }
  }

  if (inCheck && moveCount == 0) return mated_in(ss->ply);
  if (bestValue > beta && !is_decisive(bestValue)) bestValue = (bestValue + beta) / 2;

  owner_.table_.store(slot, key, bestMove, to_table(bestValue, ss->ply), rawEval, QuiesceDepth,
                      bestValue >= beta ? Bound::Lower : Bound::Upper, ttPv);
  return bestValue;
}

void Worker::report() const {
  if (!owner_.onInfo) return;
  const int lines = std::min(owner_.settings.multiPv, int(roots_.size()));
  for (int i = 0; i < lines; ++i) {
    const RootMove& root = roots_[std::size_t(i)];
    const bool updated = root.score != -ValueInfinite;
    if (!root.depth) continue;
    SearchInfo info;
    info.depth = root.depth;
    info.selDepth = root.selDepth;
    info.multiPv = i + 1;
    info.score = updated ? root.reported : root.previousScore;
    info.bound = updated ? root.bound : Bound::Exact;
    if (owner_.rootInTables_ && std::abs(info.score) <= ValueTbWin) {
      info.score = root.tableScore;
      info.bound = Bound::Exact;
    }
    if (info.score == -ValueInfinite) info.score = ValueDraw;
    if (!is_decisive(info.score)) info.score -= owner_.tasteOffset_ + root.charm;
    info.nodes = owner_.total_nodes();
    info.tbHits = owner_.total_tb_hits();
    info.timeMs = owner_.clock_.elapsed();
    info.hashPermille = owner_.table_.permille_used();
    info.pv = &root.pv;
    owner_.reportedNodes_ = info.nodes;
    owner_.onInfo(info);
  }
}

void Worker::rewind() {
  const auto fresh = [this](const RootMove& root) { return root.depth > completedDepth_; };
  if (!completedDepth_ || std::none_of(roots_.begin(), roots_.end(), fresh)) return;
  for (RootMove& root : roots_) {
    if (fresh(root) && root.score != -ValueInfinite && is_decisive(root.score)) continue;
    root.score = root.reported = root.previousScore;
    root.bound = Bound::Exact;
    root.depth = std::min(root.depth, completedDepth_);
  }
  std::stable_sort(roots_.begin(), roots_.end(), better_root);
}

const RootMove& Worker::settle(std::size_t chosen) {
  RootMove& root = roots_[chosen];
  if (root.score == -ValueInfinite && root.previousScore == -ValueInfinite) {
    root.score = root.most;
    for (const RootMove& other : roots_)
      if (other.score != -ValueInfinite) root.score = std::min(root.score, other.score);
    root.reported = root.score;
    root.bound = Bound::Upper;
    root.depth = completedDepth_;
  }
  const std::size_t last = std::size_t(owner_.settings.multiPv) - 1;
  if (chosen <= last) return roots_[chosen];
  const auto moved = roots_.begin() + std::ptrdiff_t(chosen);
  std::rotate(roots_.begin() + std::ptrdiff_t(last), moved, moved + 1);
  report();
  return roots_[last];
}

void Worker::iterate() {
  Frame* const ss = frames_ + FramesBefore;
  for (Frame& frame : frames_) {
    frame = {};
    frame.continuation = &histories_->continuation[0][0][NoPiece][A1];
    frame.staticEval = ValueNone;
    frame.move = frame.excluded = frame.killers[0] = frame.killers[1] = Move::none();
  }
  for (int i = 0; i < MaxPly + FramesAfter; ++i) ss[i].ply = i;

  const SearchLimits& limits = owner_.limits_;
  TimeManager& clock = owner_.clock_;
  const bool main = index_ == 0;
  const int lines = std::min(owner_.lines_, int(roots_.size()));
  rootEval_ = pos_.checkers() ? ValueNone : evaluate(0);

  Move stableMove = Move::none();
  int stableIterations = 0;
  double changes = 0;
  int repeats = 0;
  bool deepen = true;
  Value lastIterationScore = ValueNone;

  for (rootDepth_ = 1; rootDepth_ < MaxPly && !stopped(); ++rootDepth_) {
    if (main && limits.depth && rootDepth_ > limits.depth) break;
    changes /= 2;
    for (RootMove& root : roots_) root.previousScore = root.score;
    if (!deepen) ++repeats;

    pvGroupEnd_ = 0;
    for (pvIndex_ = 0; pvIndex_ < lines && !stopped(); ++pvIndex_) {
      RootMove& candidate = roots_[std::size_t(pvIndex_)];
      if (pvIndex_ == pvGroupEnd_)
        while (pvGroupEnd_ < int(roots_.size()) &&
               roots_[std::size_t(pvGroupEnd_)].tableRank == candidate.tableRank)
          ++pvGroupEnd_;
      selDepth_ = 0;
      int delta = 9 + std::abs(candidate.averageScore) / 60;
      Value alpha = -ValueInfinite;
      Value beta = ValueInfinite;
      if (rootDepth_ >= 4 && candidate.averageScore != -ValueInfinite) {
        alpha = std::max(candidate.averageScore - delta, -ValueInfinite);
        beta = std::min(candidate.averageScore + delta, ValueInfinite);
      }

      const bool spare = pvIndex_ >= owner_.settings.multiPv && std::isfinite(owner_.reach_);
      const auto rule_out = [this](std::vector<RootMove>::iterator first) {
        for (; first != roots_.end(); ++first) first->score = first->previousScore = -ValueInfinite;
      };
      if (spare) {
        alpha = score_behind(roots_.front().score, owner_.reach_, owner_.fall_);
        beta = roots_[std::size_t(pvIndex_ - 1)].score;
        const auto rest = std::stable_partition(roots_.begin() + pvIndex_, roots_.begin() + pvGroupEnd_,
                                                [alpha](const RootMove& root) { return root.most > alpha; });
        rule_out(rest);
        pvGroupEnd_ = int(rest - roots_.begin());
        if (pvGroupEnd_ == pvIndex_ || beta <= alpha) break;
      }

      int failedHigh = 0;
      while (true) {
        rootDelta_ = std::max(1, beta - alpha);
        const int depth = std::max(1, rootDepth_ - failedHigh - 3 * (repeats + 1) / 4);
        const Value value = search<Node::Root>(ss, alpha, beta, depth, false);
        std::stable_sort(roots_.begin() + pvIndex_, roots_.begin() + pvGroupEnd_);
        if (stopped() || spare) break;

        if (main && lines == 1 && (value <= alpha || value >= beta) && clock.elapsed() > 3000)
          report();
        if (value <= alpha) {
          beta = (alpha + beta) / 2;
          alpha = std::max(value - delta, -ValueInfinite);
          failedHigh = 0;
          if (main) owner_.stopOnPonderhit_.store(false, std::memory_order_relaxed);
        } else if (value >= beta) {
          beta = std::min(value + delta, ValueInfinite);
          ++failedHigh;
        } else {
          break;
        }
        delta += delta / 2;
      }
      if (spare) {
        if (candidate.score <= alpha && !stopped()) {
          rule_out(roots_.begin() + pvIndex_);
          break;
        }
        candidate.score = candidate.reported = std::min(candidate.score, beta);
        candidate.bound = Bound::Exact;
      }
      std::stable_sort(roots_.begin(), roots_.begin() + pvIndex_ + 1, better_root);
      if (main && !stopped() && pvIndex_ + 1 < lines && clock.elapsed() > 3000) report();
    }

    if (stopped()) break;
    if (main) report();
    completedDepth_ = rootDepth_;
    hasMove_ = true;
    const RootMove& best = roots_.front();
    stableIterations = best.pv[0] == stableMove ? stableIterations + 1 : 0;
    stableMove = best.pv[0];
    if (!main) continue;

    if (limits.mate && best.score >= ValueMateInMaxPly && ValueMate - best.score <= 2 * limits.mate)
      owner_.finish();
    if (limits.softNodes && nodes() >= limits.softNodes) owner_.finish();

    changes += owner_.take_best_move_changes();
    if (clock.active() && !owner_.stopOnPonderhit_.load(std::memory_order_relaxed)) {
      RootSignals signals;
      signals.legalMoves = int(roots_.size());
      signals.stableIterations = stableIterations;
      signals.bestMoveChanges = changes / owner_.threads();
      signals.bestMoveNodeShare = double(best.nodes) / double(std::max<std::uint64_t>(1, nodes()));
      const Value previousMove =
          owner_.previousScore_ != ValueNone ? owner_.previousScore_ : best.score;
      const Value previousIteration =
          lastIterationScore != ValueNone ? lastIterationScore : best.score;
      signals.scoreDrop = std::clamp(
          (6 * (previousMove - best.score) + 5 * (previousIteration - best.score)) / 10, -200, 200);
      signals.evalGap = rootEval_ == ValueNone ? 0 : std::abs(best.score - rootEval_);
      signals.threatened = pos_.checkers() != 0;

      const std::int64_t target = clock.target(signals);
      const std::int64_t elapsed = clock.elapsed();
      if (elapsed >= target) {
        if (owner_.pondering_.load(std::memory_order_relaxed))
          owner_.stopOnPonderhit_.store(true, std::memory_order_relaxed);
        else
          owner_.finish();
      }
      deepen = owner_.pondering_.load(std::memory_order_relaxed) || elapsed <= target / 2;
    }
    lastIterationScore = best.score;
  }
  finished_.store(true, std::memory_order_release);
}

struct Search::Memory {
  Memory() : table(Megabytes), histories(std::make_unique<Histories>()) { histories->clear(); }

  static constexpr std::size_t Megabytes = 4;
  TranspositionTable table;
  std::unique_ptr<Histories> histories;
};

Search::Search(std::size_t hashMegabytes, int threads) : table_(hashMegabytes) {
  set_threads(threads);
  seed(0);
}

Search::~Search() {
  stop();
  wait();
}

void Search::wait() {
  for (std::thread& helper : helpers_) helper.join();
  helpers_.clear();
}

bool Search::set_threads(int count) {
  wait();
  const std::size_t previous = workers_.size();
  const std::size_t wanted = std::size_t(std::max(1, count));
  if (wanted < previous) workers_.resize(wanted);
  try {
    while (workers_.size() < wanted) workers_.push_back(std::make_unique<Worker>(*this, threads()));
  } catch (const std::bad_alloc&) {
    if (!previous) throw;
    workers_.resize(previous);
    return false;
  }
  return true;
}

bool Search::set_hash(std::size_t megabytes) {
  wait();
  return table_.resize(megabytes, threads());
}

void Search::set_network(std::shared_ptr<const Network> network) {
  wait();
  network_ = std::move(network);
}

int Search::open_tablebases(const std::string& directories) {
  wait();
  return tablebases_.open(directories);
}

void Search::clear() {
  wait();
  apart_.reset();
  table_.clear(threads());
  for (auto& worker : workers_) worker->clear();
  previousScore_ = ValueNone;
  if (!seedFixed_) seed(0);
}

void Search::seed(std::uint64_t value) {
  seedFixed_ = value != 0;
  std::random_device random;
  seed_ = seedFixed_ ? value : std::uint64_t(random()) << 32 | random();
}

void Search::prepare(const SearchLimits& limits) {
  wait();
  halt_.store(Halt::None, std::memory_order_relaxed);
  stopOnPonderhit_.store(false, std::memory_order_relaxed);
  pondering_.store(limits.ponder, std::memory_order_relaxed);
  prepared_ = true;
}

void Search::ponderhit() {
  pondering_.store(false, std::memory_order_relaxed);
  if (stopOnPonderhit_.load(std::memory_order_relaxed)) stop();
}

Value Search::static_evaluation(const Position& pos) const {
  NetworkEvaluator evaluator;
  evaluator.set_network(network_);
  PawnTable pawns;
  return network_ ? evaluate_neural(pos, evaluator, pawns, 0) : evaluate_handcrafted(pos, pawns);
}

std::uint64_t Search::total_nodes() const {
  std::uint64_t total = 0;
  for (const auto& worker : workers_) total += worker->nodes();
  return total;
}

std::uint64_t Search::total_tb_hits() const {
  std::uint64_t total = rootInTables_ ? workers_.front()->roots().size() : 0;
  for (const auto& worker : workers_) total += worker->tb_hits();
  return total;
}

double Search::take_best_move_changes() {
  double total = 0;
  for (auto& worker : workers_) total += worker->bestMoveChanges.exchange(0, std::memory_order_relaxed);
  return total;
}

Worker& Search::best_worker() {
  Worker* best = workers_.front().get();
  if (threads() == 1 || lines_ > 1 || limits_.depth || limits_.mate) return *best;

  std::vector<Worker*> voters;
  for (const auto& worker : workers_)
    if (worker->finished() && worker->completed_depth()) voters.push_back(worker.get());
  Value lowest = ValueNone;
  for (const Worker* worker : voters) lowest = std::min(lowest, worker->best_root().score);
  std::map<std::uint16_t, std::int64_t> votes;
  for (const Worker* worker : voters)
    votes[worker->best_root().pv[0].raw()] +=
        std::int64_t(worker->best_root().score - lowest + 10) * worker->completed_depth();

  for (Worker* worker : voters) {
    const RootMove& challenger = worker->best_root();
    const RootMove& holder = best->best_root();
    if (is_decisive(holder.score)) {
      if (challenger.score > holder.score) best = worker;
    } else if (is_win(challenger.score)) {
      best = worker;
    } else if (!is_loss(challenger.score)) {
      const std::int64_t challengerVotes = votes[challenger.pv[0].raw()];
      const std::int64_t holderVotes = votes[holder.pv[0].raw()];
      if (challengerVotes > holderVotes ||
          (challengerVotes == holderVotes && challenger.bound == Bound::Exact &&
           worker->completed_depth() > best->completed_depth()))
        best = worker;
    }
  }
  return *best;
}

void Search::rank_roots(const Position& pos, std::vector<RootMove>& roots) {
  probePieces_ = std::min(settings.tablebasePieces, tablebases_.max_pieces());
  rootInTables_ = false;
  if (popcount(pos.occupied()) > probePieces_ || pos.castling()) return;

  Position work = pos;
  std::vector<Move> moves;
  for (const RootMove& root : roots) moves.push_back(root.pv[0]);
  const auto ranking = tablebases_.rank_moves(work, moves, settings.tablebaseFiftyMoveRule);
  if (!ranking) return;
  for (std::size_t i = 0; i < roots.size(); ++i) {
    roots[i].tableRank = ranking->moves[i].rank;
    roots[i].tableScore = ranking->moves[i].score;
  }
  std::stable_sort(roots.begin(), roots.end(),
                   [](const RootMove& a, const RootMove& b) { return a.tableRank > b.tableRank; });
  rootInTables_ = true;
  if (ranking->byDistance || roots.front().tableScore <= ValueDraw) probePieces_ = 0;
}

Lapse Search::lapse(const Position& pos, const SearchLimits& limits, const Flow& flow) const {
  return lapse_for(settings.lapses, pos, flow, weakness_of(settings.rating, limits.depth), seed_);
}

void Search::aim(const Judgement& judgement, const SearchLimits& limits) {
  lines_ = std::max(settings.multiPv, judgement.candidates());
  reach_ = judgement.reach();
  fall_ = judgement.fall();
  limits_ = limits;
  if (const std::uint64_t nodes = judgement.nodes(lines_))
    limits_.nodes = limits.nodes ? std::min(limits.nodes, nodes) : nodes;
}

Move Search::usual_move(const Position& pos, const SearchLimits& limits, const std::vector<RootMove>& roots) {
  const Judgement judgement(pos, settings.rating, settings.personality, settings.humanization, seed_);
  aim(judgement, limits);
  const InfoHandler told = std::exchange(onInfo, nullptr);
  Worker& worker = *workers_.front();
  table_.new_search();
  worker.start(pos, roots);
  worker.iterate();
  onInfo = told;
  turn(Halt::Finished, Halt::None);
  return worker.roots()[judgement.choose(candidates_among(worker.roots()))].pv[0];
}

void Search::swap_memory() {
  if (!apart_) apart_ = std::make_unique<Memory>();
  std::swap(table_, apart_->table);
  workers_.front()->swap(apart_->histories);
}

SearchResult Search::run(const Position& pos, const SearchLimits& limits, const Lapse& lapse) {
  if (!prepared_) prepare(limits);
  prepared_ = false;
  const Judgement judgement(pos, settings.rating, settings.personality, settings.humanization, seed_, lapse);

  std::vector<RootMove> roots;
  for (const ScoredMove& entry : LegalMoves(pos))
    if (limits.searchMoves.empty() || std::find(limits.searchMoves.begin(), limits.searchMoves.end(),
                                                entry.move) != limits.searchMoves.end())
      roots.emplace_back(entry.move);

  const auto hold_answer = [&] {
    while (!halted() && (pondering_.load(std::memory_order_relaxed) || limits.infinite))
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
  };
  if (roots.empty()) {
    SearchResult result;
    result.score = pos.checkers() ? mated_in(0) : ValueDraw;
    SearchInfo info;
    info.score = result.score;
    info.pv = &result.pv;
    if (onInfo) onInfo(info);
    hold_answer();
    return result;
  }
  rank_roots(pos, roots);
  std::vector<Move> moves;
  for (const RootMove& root : roots) moves.push_back(root.pv[0]);
  const std::vector<Value> charms = judgement.charms(moves);
  for (std::size_t i = 0; i < roots.size(); ++i) roots[i].charm = charms[i];

  constexpr Value HighestDrawCost = 30;
  const Personality& personality = judgement.personality();
  taste_ = Taste(personality, pos.side_to_move());
  drawCost_ = std::clamp(personality.sacrifices, 0, HighestDrawCost);
  tasteKey_ = 0;
  tasteOffset_ = 0;
  if (taste_.any) {
    for (const Trait& trait : Traits)
      tasteKey_ = (tasteKey_ + Key(personality.*trait.value - trait.least + 1)) * 0xA0761D6478BD642FULL;
    tasteKey_ ^= Key(taste_.side);
    PawnTable pawns;
    tasteOffset_ = evaluate_handcrafted(pos, pawns, taste_) - evaluate_handcrafted(pos, pawns);
  }

  clock_.start(limits, pos.side_to_move(), pos.game_ply(), settings.moveOverhead, settings.ponder,
               judgement.share_of_time());
  Move usual = Move::none();
  if (settings.rating && lapse.kind() != Lapse::None) usual = usual_move(pos, limits, roots);
  aim(judgement, limits);
  if (usual) {
    swap_memory();
    limits_.start = Clock::now();
  }
  table_.new_search();
  reportedNodes_ = 0;
  for (auto& worker : workers_) worker->start(pos, roots);

  const std::size_t working = settings.rating ? 1 : workers_.size();
  for (std::size_t i = 1; i < working; ++i)
    helpers_.emplace_back([worker = workers_[i].get()] { worker->iterate(); });
  workers_.front()->iterate();

  hold_answer();
  stop();

  const Clock::time_point patience = Clock::now() + std::chrono::milliseconds(3);
  const auto resting = [](const std::unique_ptr<Worker>& worker) { return worker->finished(); };
  while (!std::all_of(workers_.begin(), workers_.begin() + std::ptrdiff_t(working), resting) &&
         Clock::now() < patience) {
  }

  Worker& winner = best_worker();
  std::optional<std::size_t> chosen;
  if (lapse.kind() != Lapse::None) {
    std::vector<RootMove> latest = winner.roots();
    winner.rewind();
    std::vector<Candidate> found;
    for (const RootMove& root : winner.roots()) {
      const bool ruled = rootInTables_ && std::abs(root.score) <= ValueTbWin;
      found.push_back({root.pv[0], ruled ? root.tableScore : root.score == -ValueInfinite ? ValueNone : root.score, root.charm});
    }
    chosen = judgement.lapse(found, usual);
    if (!chosen) winner.restore(std::move(latest));
  }
  if (!chosen) chosen = judgement.choose(candidates_among(winner.roots()));
  const RootMove& best = winner.settle(*chosen);
  SearchResult result;
  result.best = best.pv[0];
  result.pv = best.pv;
  result.score = best.score != -ValueInfinite ? best.score : best.previousScore;
  if (rootInTables_ && std::abs(result.score) <= ValueTbWin) result.score = best.tableScore;
  if (result.score == -ValueInfinite) result.score = ValueDraw;
  if (!is_decisive(result.score)) result.score -= tasteOffset_ + best.charm;
  result.depth = winner.completed_depth();
  result.selDepth = best.selDepth;
  result.nodes = total_nodes();
  result.tbHits = total_tb_hits();
  result.timeMs = clock_.elapsed();
  clock_.finish(result.timeMs - workers_.front()->stalled_ms());
  previousScore_ = result.score;

  if (result.nodes != reportedNodes_ || &winner != workers_.front().get()) winner.report();

  if (best.pv.size() > 1) {
    result.ponder = best.pv[1];
  } else {
    Position next = pos;
    next.make(result.best);
    const auto probe = table_.probe(table_key(next));
    if (probe.hit && next.is_legal(probe.entry.move)) result.ponder = probe.entry.move;
  }
  if (usual) swap_memory();
  return result;
}

}
