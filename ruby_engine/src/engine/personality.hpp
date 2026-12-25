#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace ruby {

struct Personality {
  int attack = 0;
  int safety = 0;
  int activity = 0;
  int structure = 0;
  int prevention = 0;
  int complexity = 0;
  int sacrifices = 0;
  int endgames = 0;
  int originality = 0;
  int pressure = 0;
  int adaptability = 0;

  bool operator==(const Personality&) const = default;
};

struct Humanization {
  int imperfection = 0;
  int timeVariation = 0;
  int consistency = 100;
  int risk = 50;
  int mistakes = 0;
  int guard = 100;
  int familiarity = 0;
  int endgamePrecision = 50;
  int awareness = 100;
  int unevenness = 0;

  bool operator==(const Humanization&) const = default;
};

struct Trait {
  std::string_view name;
  int Personality::*value;
  int least;
};
struct Habit {
  std::string_view name;
  int Humanization::*value;
  int most;
};

inline constexpr int MostMistakes = 25;

inline constexpr std::array Traits = {
    Trait{"King Attack", &Personality::attack, -100},
    Trait{"King Safety", &Personality::safety, -100},
    Trait{"Piece Activity", &Personality::activity, -100},
    Trait{"Pawn Structure", &Personality::structure, -100},
    Trait{"Prophylaxis", &Personality::prevention, -100},
    Trait{"Complexity", &Personality::complexity, -100},
    Trait{"Sacrifices", &Personality::sacrifices, -100},
    Trait{"Endgame Play", &Personality::endgames, -100},
    Trait{"Originality", &Personality::originality, 0},
    Trait{"Practical Pressure", &Personality::pressure, 0},
    Trait{"Adaptability", &Personality::adaptability, 0},
};
inline constexpr std::array Habits = {
    Habit{"Move Imperfection", &Humanization::imperfection, 100},
    Habit{"Thinking Time Variation", &Humanization::timeVariation, 100},
    Habit{"Consistency", &Humanization::consistency, 100},
    Habit{"Risk Tolerance", &Humanization::risk, 100},
    Habit{"Mistake Frequency", &Humanization::mistakes, MostMistakes},
    Habit{"Blunder Prevention", &Humanization::guard, 100},
    Habit{"Opening Familiarity", &Humanization::familiarity, 100},
    Habit{"Endgame Precision", &Humanization::endgamePrecision, 100},
    Habit{"Tactical Awareness", &Humanization::awareness, 100},
    Habit{"Performance Variation", &Humanization::unevenness, 100},
};

enum class Style : std::uint8_t {
  None, Solid, Balanced, Aggressive, Tactical, Positional, Defensive,
  Creative, Universal, Endgame, Attacking, Counterattacking, Practical
};
inline constexpr std::array<std::string_view, 13> StyleNames = {
    "None",     "Solid",     "Balanced",           "Aggressive", "Tactical",         "Positional", "Defensive",
    "Creative", "Universal", "Endgame Specialist", "Attacking",  "Counterattacking", "Practical",
};

enum class Humanness : std::uint8_t { Off, Minimal, Subtle, Natural, Moderate, Strong };
inline constexpr std::array<std::string_view, 6> HumannessNames = {"Off",     "Minimal",  "Subtle",
                                                                   "Natural", "Moderate", "Strong"};

Personality personality_of(Style style);
Humanization humanization_of(Humanness humanness);

using TraitChanges = std::array<int, Traits.size()>;
using HabitChanges = std::array<int, Habits.size()>;
Personality adjusted(Personality personality, const TraitChanges& changes);
Humanization adjusted(Humanization humanization, const HabitChanges& changes);

Personality inclined(Personality personality, int risk);
Personality showing(Personality personality, double mood);

class Chance {
 public:
  explicit constexpr Chance(std::uint64_t seed) : state_(scrambled(seed)) {}

  constexpr Chance about(std::uint64_t subject) const { return Chance(state_ ^ scrambled(~subject)); }
  constexpr std::uint64_t bits(int index = 0) const { return scrambled(state_ + std::uint64_t(index)); }
  double uniform(int index = 0) const { return double(bits(index) >> 11) * 0x1p-53; }
  double normal(int index = 0) const;
  double drift(int step) const;

 private:
  static constexpr std::uint64_t scrambled(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
  }

  std::uint64_t state_;
};

}
