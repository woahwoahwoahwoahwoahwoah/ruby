#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "chess/position.hpp"
#include "engine/personality.hpp"
#include "engine/situation.hpp"

namespace ruby {

struct Lapses {
  int chance = 0;
  int inaccuracies = 0;
  int blunders = 0;
  int least = 60;
  int most = 150;
  int limit = 300;
  int protection = 1;
  int fluid = 0;
  int adaptation = 50;
  int complexity = 50;
  int fewest = 0;
  int frequent = 40;

  bool any() const { return chance > 0 || inaccuracies > 0 || fluid > 0; }
  bool operator==(const Lapses&) const = default;
};

struct LapseSetting {
  std::string_view name;
  int Lapses::*value;
  int least;
  int most;
};

inline constexpr std::array LapseSettings = {
    LapseSetting{"Mistake Chance", &Lapses::chance, 0, 100},
    LapseSetting{"Inaccuracy Frequency", &Lapses::inaccuracies, 0, 100},
    LapseSetting{"Blunder Chance", &Lapses::blunders, 0, 100},
    LapseSetting{"Least Mistake", &Lapses::least, 10, 1000},
    LapseSetting{"Greatest Mistake", &Lapses::most, 10, 1000},
    LapseSetting{"Maximum Loss", &Lapses::limit, 0, 2000},
    LapseSetting{"Mistake Protection", &Lapses::protection, 0, 3},
    LapseSetting{"Fluid Humanization", &Lapses::fluid, 0, 100},
    LapseSetting{"Fluid Adaptation", &Lapses::adaptation, 0, 100},
    LapseSetting{"Fluid Complexity", &Lapses::complexity, 0, 100},
    LapseSetting{"Fluid Least Chance", &Lapses::fewest, 0, 100},
    LapseSetting{"Fluid Greatest Chance", &Lapses::frequent, 0, 100},
};

enum class Influence { Complexity, Opening, Endgame, King, Decided, Setback, Action, Form, Safeguard };
using Influences = std::array<double, 9>;

double weakness_of(int rating, int depth);

Lapses flowing(const Lapses& wanted, const Position& pos, const Flow& flow, double weakness, const Chance& person,
               Influences* influences = nullptr);

class Lapse {
 public:
  enum Kind { None, Inaccuracy, Mistake, Blunder };

  Lapse() = default;
  Lapse(const Lapses& now, const Position& pos, const Chance& chance);

  Kind kind() const { return kind_; }
  int least() const { return least_; }
  int most() const { return most_; }
  int candidates() const;
  std::size_t choose(const Position& pos, const std::vector<Move>& moves, const std::vector<double>& losses,
                     const std::vector<double>& likelihoods = {}) const;

 private:
  bool allowed(const Position& pos, Move move, int hanging) const;

  Kind kind_ = None;
  int least_ = 0;
  int most_ = 0;
  int protection_ = 0;
  double attention_ = 0;
  Chance chance_ = Chance(0);
};

Lapse lapse_for(const Lapses& wanted, const Position& pos, const Flow& flow, double weakness, std::uint64_t seed);

}
