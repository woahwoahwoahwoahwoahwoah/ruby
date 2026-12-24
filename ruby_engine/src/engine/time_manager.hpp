#pragma once

#include <chrono>
#include <cstdint>
#include <vector>

#include "chess/types.hpp"

namespace ruby {

using Clock = std::chrono::steady_clock;

struct SearchLimits {
  bool clock = false;
  std::int64_t time[ColorNb] = {};
  std::int64_t increment[ColorNb] = {};
  int movesToGo = 0;
  int depth = 0;
  int mate = 0;
  std::uint64_t nodes = 0;
  // Stops between iterations once passed, unlike the exact node limit.
  std::uint64_t softNodes = 0;
  std::int64_t moveTime = 0;
  bool infinite = false;
  bool ponder = false;
  std::vector<Move> searchMoves;
  Clock::time_point start = Clock::now();
};

// What the search has learnt about the root after finishing an iteration.
struct RootSignals {
  int legalMoves = 0;
  int stableIterations = 0;
  double bestMoveChanges = 0;
  double bestMoveNodeShare = 0;
  int scoreDrop = 0;
  int evalGap = 0;
  bool threatened = false;
};

class TimeManager {
 public:
  void start(const SearchLimits& limits, Color us, int gamePly, std::int64_t overhead, bool canPonder);
  void finish(std::int64_t spent) { spent_ = spent; }

  std::int64_t elapsed() const { return milliseconds(Clock::now() - start_); }
  bool active() const { return active_; }
  std::int64_t optimum() const { return optimum_; }
  std::int64_t maximum() const { return maximum_; }

  // Time after which no further iteration should begin.
  std::int64_t target(const RootSignals& signals) const;

 private:
  static std::int64_t milliseconds(Clock::duration time) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(time).count();
  }
  void learn_delay(const SearchLimits& limits, Color us, int gamePly);

  Clock::time_point start_ = Clock::now();
  std::int64_t optimum_ = 0;
  std::int64_t maximum_ = 0;
  bool active_ = false;

  // The clock expected at the next move before our own thinking is deducted.
  std::int64_t expected_ = 0;
  int expectedPly_ = -1;
  std::int64_t spent_ = 0;
  int readings_ = 0;
  double averageDelay_ = 0;
  double worstDelay_ = 0;
};

}  // namespace ruby
