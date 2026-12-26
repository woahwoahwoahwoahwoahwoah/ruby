#pragma once

#include <array>
#include <vector>

#include "chess/position.hpp"
#include "engine/evaluation.hpp"
#include "engine/personality.hpp"

namespace ruby {

struct Situation {
  double opening = 0;
  double endgame = 0;
  double closed = 0;
  double tactical = 0;
  int choices = 0;
  int kind = 0;

  double demand() const;
};

Situation situation_of(const Position& pos);

struct Flow {
  double heat = 0;
  std::array<double, ColorNb> lost{};

  void follow(const Position& before, Move move);
  double setback(Color side) const;
};

struct Condition {
  double form = 0;
  double roughness = 0;
  double mood = 1;
  double slips = 0;
};

Condition condition_of(const Humanization& habits, const Situation& situation, int move, const Chance& person);

inline constexpr double FinestComparison = 0.4;

double roughness_at_best(const Condition& condition);

Personality adapted(Personality personality, const Position& pos, PawnTable& pawns);

std::vector<double> surprise_of(const Position& pos, const std::vector<Move>& moves, PawnTable& pawns);

double difficulty_of(const Position& pos);

}
