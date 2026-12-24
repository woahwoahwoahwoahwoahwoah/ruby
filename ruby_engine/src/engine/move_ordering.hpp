#pragma once

#include <algorithm>
#include <array>
#include <cstdlib>

#include "chess/movegen.hpp"
#include "chess/position.hpp"

namespace ruby {

// Bounded counter that decays towards its new evidence, so old results fade out.
template <int Limit>
class HistoryEntry {
 public:
  operator int() const { return value_; }
  void update(int bonus) {
    bonus = std::clamp(bonus, -Limit, Limit);
    value_ = std::int16_t(value_ + bonus - value_ * std::abs(bonus) / Limit);
  }
  void reset(int value) { value_ = std::int16_t(value); }

 private:
  std::int16_t value_ = 0;
};

using PieceToHistory = std::array<std::array<HistoryEntry<30000>, SquareNb>, PieceNb>;
using CorrectionEntry = HistoryEntry<1024>;
using PieceToCorrection = std::array<std::array<CorrectionEntry, SquareNb>, PieceNb>;

struct Histories {
  static constexpr int PawnBuckets = 512;
  static constexpr int CorrectionBuckets = 16384;

  std::array<std::array<HistoryEntry<7168>, 4096>, ColorNb> quiet;
  std::array<std::array<std::array<HistoryEntry<10000>, PieceTypeNb>, SquareNb>, PieceNb> capture;
  std::array<std::array<std::array<HistoryEntry<8192>, SquareNb>, PieceNb>, PawnBuckets> pawn;
  std::array<std::array<std::array<std::array<PieceToHistory, SquareNb>, PieceNb>, 2>, 2> continuation;
  std::array<std::array<Move, SquareNb>, PieceNb> counter;

  std::array<std::array<CorrectionEntry, CorrectionBuckets>, ColorNb> pawnCorrection;
  std::array<std::array<std::array<CorrectionEntry, CorrectionBuckets>, ColorNb>, ColorNb> nonPawnCorrection;
  std::array<std::array<PieceToCorrection, SquareNb>, PieceNb> continuationCorrection;

  void clear();

  const auto& pawn_table(const Position& pos) const { return pawn[pos.pawn_key() % PawnBuckets]; }
  auto& pawn_table(const Position& pos) { return pawn[pos.pawn_key() % PawnBuckets]; }
};

using ContinuationSet = std::array<const PieceToHistory*, 6>;

// Yields legal moves in the order most likely to cause an early cutoff.
// The hash move, killers and countermove must be legal or Move::none().
class MovePicker {
 public:
  struct Refutations {
    Move killers[2];
    Move counter;
  };

  // Main search.
  MovePicker(const Position& pos, const Histories& histories, const ContinuationSet& continuation,
             Move ttMove, const Refutations& refutations, int depth);
  // Quiescence search: noisy moves, or every evasion when in check.
  MovePicker(const Position& pos, const Histories& histories, const ContinuationSet& continuation,
             Move ttMove);
  // ProbCut: noisy moves winning at least the threshold.
  MovePicker(const Position& pos, const Histories& histories, Move ttMove, int threshold);

  Move next();
  void skip_quiets() { skipQuiets_ = true; }

 private:
  enum class Stage {
    MainHash, MainNoisyInit, MainGoodNoisy, MainKillerOne, MainKillerTwo, MainCounter,
    MainQuietInit, MainQuiet, MainBadNoisy,
    EvasionHash, EvasionInit, Evasion,
    QuiesceHash, QuiesceInit, Quiesce,
    ProbHash, ProbInit, Prob,
    Done
  };

  void advance() { stage_ = Stage(int(stage_) + 1); }
  void score_noisy();
  void score_quiets();
  void score_evasions();
  Move select_best();
  bool is_refutation(Move m) const {
    return m == refutations_.killers[0] || m == refutations_.killers[1] || m == refutations_.counter;
  }

  const Position& pos_;
  const Histories& histories_;
  ContinuationSet continuation_{};
  Move ttMove_;
  Refutations refutations_{};
  int depth_ = 0;
  int threshold_ = 0;
  Stage stage_;
  bool skipQuiets_ = false;
  ScoredMove* current_ = moves_;
  ScoredMove* end_ = moves_;
  ScoredMove* badEnd_ = moves_;
  ScoredMove moves_[MaxMoves];
};

}  // namespace ruby
