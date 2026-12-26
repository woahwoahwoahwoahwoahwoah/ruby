#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "chess/position.hpp"
#include "engine/lapses.hpp"
#include "engine/personality.hpp"
#include "engine/situation.hpp"
#include "engine/strength.hpp"

namespace ruby {

struct Candidate {
  Move move;
  Value score;
  Value charm = 0;
};

class Judgement {
 public:
  Judgement(const Position& pos, int rating, const Personality& personality, const Humanization& habits,
            std::uint64_t seed, const Lapse& lapse = {});

  const Personality& personality() const { return personality_; }
  int candidates() const;
  double reach() const;
  int fall() const { return lapse_.most(); }
  std::uint64_t nodes(int lines) const;
  double share_of_time() const { return shareOfTime_; }
  std::vector<Value> charms(const std::vector<Move>& moves) const;
  std::optional<std::size_t> lapse(const std::vector<Candidate>& moves, Move usual) const;
  std::size_t choose(const std::vector<Candidate>& moves) const;

 private:
  enum Subject { Effort, Slip, Errors };

  int choices() const;

  const Position& position_;
  const Humanization habits_;
  const bool humane_;
  const Handicap handicap_;
  const Chance chance_;
  Personality personality_;
  const double limit_;
  double effort_;
  Situation situation_;
  Condition condition_;
  double shareOfTime_ = 1;
  bool slips_ = false;
  const Lapse lapse_;
};

Value score_behind(Value best, double by, int fall = 0);

}
