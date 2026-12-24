#include "engine/time_manager.hpp"

#include <algorithm>
#include <cmath>

namespace ruby {

// The interface, the delivery of a move and a busy machine cost clock time the engine cannot see.
// The loss shows when the clock at the next move is compared with the one expected.
void TimeManager::learn_delay(const SearchLimits& limits, Color us, int gamePly) {
  if (limits.clock && gamePly == expectedPly_) {
    const std::int64_t sinceAnswer = milliseconds(limits.start - start_) - spent_;
    const double loss = double(std::min(expected_ - spent_ - limits.time[us], sinceAnswer));
    const bool newTimeControl = loss < -1000;
    if (!newTimeControl) {
      // A single long interruption says little about the moves to come.
      const double delay = std::min(loss, std::max(2000.0, 4 * averageDelay_));
      averageDelay_ += (delay - averageDelay_) / std::min(++readings_, 8);
      worstDelay_ = std::max(delay, 0.9 * worstDelay_);
    }
  }
  expected_ = limits.time[us] + limits.increment[us];
  expectedPly_ = limits.clock && !limits.ponder ? gamePly + 2 : -1;
}

void TimeManager::start(const SearchLimits& limits, Color us, int gamePly, std::int64_t overhead,
                        bool canPonder) {
  learn_delay(limits, us, gamePly);
  start_ = limits.start;
  active_ = limits.clock || limits.moveTime > 0;
  if (!active_) return;

  if (limits.moveTime > 0) {
    optimum_ = maximum_ = std::max<std::int64_t>(1, limits.moveTime - overhead);
    if (!limits.clock) return;
  }

  const std::int64_t remaining = std::max<std::int64_t>(1, limits.time[us]);
  const std::int64_t increment = std::max<std::int64_t>(0, limits.increment[us]);
  const int horizon = limits.movesToGo > 0 ? std::min(limits.movesToGo, 50) : 50;
  const double reserve = std::max(double(overhead) * (2 + horizon),
                                  std::min(averageDelay_ * (2 + horizon), 0.85 * double(remaining)));
  const double budget = std::max(1.0, double(remaining + increment * (horizon - 1)) - reserve);

  double fraction;
  double ceiling;
  if (limits.movesToGo > 0) {
    fraction = std::min((0.9 + gamePly / 120.0) / horizon, 0.88 * double(remaining) / budget);
    ceiling = std::min(6.0, 1.5 + 0.11 * horizon);
  } else {
    const double growth = 0.0029 + 0.00034 * std::log10(std::max(1.0, double(remaining) / 1000.0));
    fraction = std::min(0.0122 + std::pow(gamePly + 3.0, 0.46) * std::min(growth, 0.0049),
                        0.21 * double(remaining) / budget);
    ceiling = std::min(6.7, 3.4 + gamePly / 12.0);
  }

  double optimum = fraction * budget;
  if (canPonder) optimum *= 1.25;
  const double limit =
      std::max(1.0, 0.82 * double(remaining) - std::max(double(overhead), 2 * worstDelay_));
  std::int64_t best = std::int64_t(std::clamp(optimum, 1.0, limit));
  std::int64_t most = std::int64_t(std::clamp(ceiling * optimum, 1.0, limit));
  if (limits.moveTime > 0) {
    best = std::min(best, optimum_);
    most = std::min(most, maximum_);
  }
  optimum_ = best;
  maximum_ = std::max(best, most);
}

std::int64_t TimeManager::target(const RootSignals& signals) const {
  if (optimum_ == maximum_) return maximum_;
  if (signals.legalMoves == 1) return std::min<std::int64_t>(optimum_ / 10, 500);

  const double falling = std::clamp(1.0 + signals.scoreDrop / 90.0, 0.6, 1.7);
  const double stability = std::clamp(1.45 - 0.08 * signals.stableIterations, 0.68, 1.45);
  const double instability = 1.0 + 1.5 * std::min(signals.bestMoveChanges, 2.0);
  const double effort = std::clamp(1.95 - 1.35 * signals.bestMoveNodeShare, 0.62, 1.4);
  const double complexity = 1.0 + std::clamp(signals.evalGap / 700.0, 0.0, 0.25);
  const double choice = signals.legalMoves <= 3 ? 0.75 : 1.0;
  const double pressure = signals.threatened ? 1.08 : 1.0;

  const double scale = falling * stability * instability * effort * complexity * choice * pressure;
  return std::min(maximum_, std::int64_t(double(optimum_) * scale));
}

}  // namespace ruby
