#include "engine/judgement.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ruby {

namespace {

constexpr int UsualChoice = 4;
constexpr int WideChoice = 8;
constexpr double Scale = 400;
constexpr double MostCharm = 30;
constexpr double LeastSlip = 25;
constexpr int NodesToLapse = 3000;
constexpr double Never = -std::numeric_limits<double>::infinity();

double share(double value) { return std::clamp(value, 0.0, 1.0); }

double toll(const Personality& p) {
  const auto part = [](int value) { return value * value / 10000.0; };
  double daring = part(p.originality);
  double caution = part(p.safety) + part(p.prevention) + part(p.endgames) + part(p.adaptability);
  for (const int value : {p.attack, p.activity, p.complexity, p.sacrifices})
    (value > 0 ? daring : caution) += part(value);
  return 0.34 * daring + 0.12 * caution;
}
double toll(const Humanization& habits) {
  const double imperfection = habits.imperfection / 100.0;
  const double unsteady = (100 - habits.consistency) / 100.0;
  const double uneven = habits.unevenness / 100.0;
  return 0.65 * imperfection * imperfection + 1.7 * habits.mistakes / MostMistakes +
         0.25 * (unsteady * unsteady + uneven * uneven);
}

double price(int rating) { return 1 + std::max(rating - 2100, 0) / 600.0; }

double worth(Value score) {
  if (score == ValueNone) return Never;
  double result = Scale * std::tanh(score / Scale);
  if (std::abs(score) >= ValueMateInMaxPly)
    result += (score > 0 ? Scale : -Scale) / ((ValueMate - std::abs(score) + 1) / 2);
  return result;
}

double plain(Value score) {
  constexpr double Mate = 10000;
  constexpr double Known = 8000;
  constexpr double Delay = 10;
  if (score == ValueNone) return Never;
  if (!is_decisive(score)) return score;
  const Value size = std::abs(score);
  const double result = size >= ValueMateInMaxPly ? Mate - Delay * ((ValueMate - size + 1) / 2) : Known;
  return score > 0 ? result : -result;
}

}

Judgement::Judgement(const Position& pos, int rating, const Personality& personality, const Humanization& habits,
                     std::uint64_t seed, const Lapse& lapse)
    : position_(pos),
      habits_(habits),
      humane_(habits != Humanization{}),
      handicap_(rating ? handicap_for(rating) : Handicap{}),
      chance_(Chance(seed).about(pos.key()).about(std::uint64_t(pos.game_ply()))),
      personality_(inclined(personality, habits.risk)),
      limit_(humane_ && habits.guard ? 40 + 3.6 * (100 - habits.guard) + 2.5 * handicap_.error : -Never),
      effort_(price(rating) * (toll(personality_) + toll(habits))),
      lapse_(lapse) {
  if (humane_) {
    situation_ = situation_of(pos);
    condition_ = condition_of(habits, situation_, pos.fullmove(), Chance(seed));
    personality_ = showing(personality_, condition_.mood);
    slips_ = chance_.about(Slip).uniform() < condition_.slips;

    constexpr double UsualZeal = 0.68;
    const double zeal = share(1.25 * situation_.demand() + 0.15 * chance_.about(Effort).normal());
    const double varied = habits.timeVariation / 100.0;
    effort_ += 2.4 * varied * (zeal - UsualZeal);
    shareOfTime_ = 1 - varied * (1 - std::max(zeal, 0.1));
  }
  if (personality_.adaptability) {
    PawnTable pawns;
    personality_ = adapted(personality_, pos, pawns);
  }
}

int Judgement::choices() const {
  if (slips_) return WideChoice;
  return handicap_.nodes || roughness_at_best(condition_) > 0 ? UsualChoice : 1;
}

int Judgement::candidates() const { return std::max(choices(), lapse_.candidates()); }

double Judgement::reach() const {
  if (handicap_.nodes) return -Never;
  constexpr double FarthestError = 4;
  return slips_ ? limit_ : std::min(limit_, FarthestError * roughness_at_best(condition_));
}

std::uint64_t Judgement::nodes(int lines) const {
  const bool lapses = lapse_.kind() != Lapse::None;
  const double share = lapses ? 1 : double(lines) / UsualChoice;
  const auto usual = std::uint64_t(double(handicap_.nodes) * share * std::exp2(condition_.form + effort_));
  return usual && lapses ? std::max(usual, std::uint64_t(NodesToLapse) * lines) : usual;
}

std::vector<Value> Judgement::charms(const std::vector<Move>& moves) const {
  std::vector<double> liking(moves.size());
  if (personality_.originality) {
    PawnTable pawns;
    const std::vector<double> surprise = surprise_of(position_, moves, pawns);
    for (std::size_t i = 0; i < moves.size(); ++i) liking[i] += personality_.originality * surprise[i];
  }
  if (personality_.pressure) {
    for (std::size_t i = 0; i < moves.size(); ++i) {
      Position next = position_;
      next.make(moves[i]);
      liking[i] += personality_.pressure * difficulty_of(next);
    }
  }
  std::vector<Value> result;
  for (const double value : liking) result.push_back(Value(std::lround(MostCharm * value / 100)));
  return result;
}

std::optional<std::size_t> Judgement::lapse(const std::vector<Candidate>& moves, Move usual) const {
  std::vector<Move> all;
  std::vector<double> losses;
  double best = Never;
  for (const Candidate& candidate : moves) {
    all.push_back(candidate.move);
    losses.push_back(plain(candidate.score) - (is_decisive(candidate.score) ? 0 : candidate.charm));
    best = std::max(best, losses.back());
  }
  for (double& loss : losses) loss = best - loss;
  const std::size_t own =
      usual ? std::size_t(std::find(all.begin(), all.end(), usual) - all.begin()) : choose(moves);
  const std::size_t planned = lapse_.choose(position_, all, losses);
  if (losses[planned] > losses[own]) return planned;
  return usual ? std::optional(own) : std::nullopt;
}

std::size_t Judgement::choose(const std::vector<Candidate>& moves) const {
  const std::size_t count = std::min(moves.size(), std::size_t(choices()));
  std::vector<double> worths;
  double best = Never;
  double second = Never;
  for (std::size_t i = 0; i < count; ++i) {
    worths.push_back(worth(moves[i].score));
    second = std::max(second, std::min(best, worths[i]));
    best = std::max(best, worths[i]);
  }
  if (count < 2 || best == Never) return 0;

  constexpr double UsualError = 30;
  const double critical = std::max(situation_.tactical, share((best - second - 40) / 80));
  const double level = std::max(handicap_.error / UsualError, FinestComparison);
  const double roughness = handicap_.nodes ? level * condition_.roughness : roughness_at_best(condition_);
  const double error = std::hypot(handicap_.error * std::exp2(-condition_.form),
                                  roughness * (1 - habits_.awareness / 100.0 * critical));

  const Chance errors = chance_.about(Errors);
  std::size_t chosen = 0;
  double highest = Never;
  for (const bool slip : {slips_, false}) {
    for (std::size_t i = 0; i < count; ++i) {
      const double loss = best - worths[i];
      if (loss > limit_ || worths[i] == Never || (slip && loss < LeastSlip)) continue;
      const double looks =
          worths[i] + (slip ? std::max(error, LeastSlip) : error) * errors.about(moves[i].move.raw()).normal();
      if (looks <= highest) continue;
      highest = looks;
      chosen = i;
    }
    if (highest != Never) break;
  }
  return chosen;
}

Value score_behind(Value best, double by, int fall) {
  if (fall >= ValueMateInMaxPly || (fall && is_loss(best))) return -ValueInfinite;
  if (is_decisive(best)) return fall ? ValueMateInMaxPly - 1 : best - 1;
  const double wanted = (worth(best) - by) / Scale;
  const Value lowest = wanted > -1 ? Value(Scale * std::atanh(wanted)) - 1 : -ValueInfinite;
  return fall ? std::min(lowest, best - fall - 1) : lowest;
}

}
