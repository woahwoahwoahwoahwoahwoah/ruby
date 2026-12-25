#include "engine/personality.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ruby {

Personality personality_of(Style style) {
  switch (style) {
    case Style::None: break;
    case Style::Solid:
      return {.attack = -30, .safety = 60, .activity = -15, .structure = 30, .prevention = 15, .complexity = -20, .sacrifices = -30};
    case Style::Balanced:
      return {.attack = 25, .safety = 25, .activity = 25, .structure = 20, .prevention = 10};
    case Style::Aggressive:
      return {.attack = 45, .safety = -25, .activity = 70, .complexity = 20, .sacrifices = 20};
    case Style::Tactical:
      return {.attack = 20, .activity = 60, .structure = -10, .complexity = 70, .sacrifices = 30, .endgames = -20, .pressure = 50};
    case Style::Positional:
      return {.attack = -10, .safety = 20, .activity = 20, .structure = 80, .prevention = 50, .complexity = -10,
              .sacrifices = -20, .endgames = 20};
    case Style::Defensive:
      return {.attack = -50, .safety = 70, .activity = -20, .structure = 25, .prevention = 65, .complexity = -35,
              .sacrifices = -40};
    case Style::Creative:
      return {.attack = 10, .activity = 25, .structure = -10, .complexity = 30, .sacrifices = 20, .originality = 80,
              .pressure = 10};
    case Style::Universal:
      return {.adaptability = 100};
    case Style::Endgame:
      return {.attack = -30, .structure = 40, .prevention = 10, .complexity = -60, .sacrifices = -20, .endgames = 90};
    case Style::Attacking:
      return {.attack = 80, .safety = -10, .activity = 35, .complexity = 35, .sacrifices = 35, .endgames = -20, .pressure = 15};
    case Style::Counterattacking:
      return {.attack = 20, .safety = 50, .activity = 10, .prevention = -35, .complexity = 35, .pressure = 20, .adaptability = 40};
    case Style::Practical:
      return {.attack = 10, .safety = 15, .activity = 25, .prevention = 10, .complexity = 20, .pressure = 90, .adaptability = 30};
  }
  return {};
}

Humanization humanization_of(Humanness humanness) {
  switch (humanness) {
    case Humanness::Off: break;
    case Humanness::Minimal: return {10, 10, 95, 50, 0, 95, 80, 60, 90, 10};
    case Humanness::Subtle: return {20, 25, 85, 50, 1, 90, 70, 55, 80, 20};
    case Humanness::Natural: return {35, 45, 75, 50, 3, 80, 60, 50, 70, 35};
    case Humanness::Moderate: return {50, 60, 60, 55, 5, 70, 50, 45, 55, 50};
    case Humanness::Strong: return {75, 80, 45, 60, 9, 55, 35, 40, 40, 70};
  }
  return {};
}

Personality adjusted(Personality personality, const TraitChanges& changes) {
  for (std::size_t i = 0; i < Traits.size(); ++i) {
    int& value = personality.*Traits[i].value;
    value = std::clamp(value + changes[i], Traits[i].least, 100);
  }
  return personality;
}

Humanization adjusted(Humanization humanization, const HabitChanges& changes) {
  for (std::size_t i = 0; i < Habits.size(); ++i) {
    int& value = humanization.*Habits[i].value;
    value = std::clamp(value + changes[i], 0, Habits[i].most);
  }
  return humanization;
}

Personality inclined(Personality personality, int risk) {
  const auto lean = [appetite = risk - 50](int& value, int percent) {
    value = std::clamp(value + appetite * percent / 100, -100, 100);
  };
  lean(personality.complexity, 80);
  lean(personality.sacrifices, 60);
  lean(personality.attack, 40);
  lean(personality.safety, -60);
  return personality;
}

Personality showing(Personality personality, double mood) {
  if (mood == 1) return personality;
  for (const Trait& trait : Traits) {
    int& value = personality.*trait.value;
    value = std::clamp(10 * int(std::lround(value * mood / 10)), trait.least, 100);
  }
  return personality;
}

double Chance::normal(int index) const {
  const double radius = std::sqrt(-2 * std::log(1 - uniform(2 * index)));
  return radius * std::cos(2 * std::numbers::pi * uniform(2 * index + 1));
}

double Chance::drift(int step) const {
  constexpr int Stretch = 5;
  const double way = double(step % Stretch) / Stretch;
  const double next = way * way * (3 - 2 * way);
  const double last = 1 - next;
  const int stretch = step / Stretch;
  return (last * normal(stretch) + next * normal(stretch + 1)) / std::hypot(last, next);
}

}
