#include "engine/lapses.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "chess/movegen.hpp"

namespace ruby {

namespace {

constexpr int LeastLoss = 10;
constexpr int LeastBlunder = 200;
constexpr double NoLimit = std::numeric_limits<double>::infinity();

enum Protection { Unprotected, Basic, Strong, Full };
enum Subject { Occurrence = 200, Smallness, Attention, Selection, Phase, Gravity };

double share(double value) { return std::clamp(value, 0.0, 1.0); }

int exposed(const Position& pos, Move move) {
  constexpr int Greatest = 1024;
  Position next = pos;
  next.make(move);
  int lost = 0;
  for (const ScoredMove& entry : MoveList<MoveSet::Noisy>(next)) {
    if (!next.is_legal(entry.move)) continue;
    for (int more = Greatest; more > 0; more /= 2)
      if (next.see_ge(entry.move, lost + more)) lost += more;
  }
  return lost - (pos.is_capture(move) ? SeeValue[pos.captured_type(move)] : 0);
}

bool allows_mate(const Position& pos, Move move) {
  Position next = pos;
  next.make(move);
  for (const ScoredMove& entry : LegalMoves(next)) {
    if (!next.gives_check(entry.move)) continue;
    Position end = next;
    end.make(entry.move);
    if (LegalMoves(end).size() == 0) return true;
  }
  return false;
}

}

double weakness_of(int rating, int depth) {
  constexpr double Strongest = 2800;
  constexpr double Deepest = 20;
  if (rating > 0) return share((Strongest - rating) / 1800);
  return depth > 0 ? share((Deepest - depth) / Deepest) : 0;
}

Lapses flowing(const Lapses& wanted, const Position& pos, const Flow& flow, double weakness, const Chance& person,
               Influences* influences) {
  constexpr double UsualComplexity = 0.4;
  constexpr double UsualHeat = 0.3;
  const Color us = pos.side_to_move();
  const Situation now = situation_of(pos);
  PawnTable pawns;
  const Value plain = evaluate_handcrafted(pos, pawns);
  const double danger = share((evaluate_handcrafted(pos, pawns, Taste({.safety = -100}, us)) - plain) / 80.0);
  const double complicated =
      wanted.complexity / 50.0 * (0.55 * now.tactical + 0.45 * share((now.choices - 5) / 35.0) - UsualComplexity);
  const int stage = pos.fullmove() / 2;
  const double form = person.about(Phase).drift(stage);

  Influences by{};
  const auto count = [&by](Influence influence, double value) { by[std::size_t(influence)] = value; };
  count(Influence::Complexity, complicated * (1.2 + 1.2 * weakness));
  count(Influence::Opening, -0.9 * now.opening);
  count(Influence::Endgame, 0.6 * now.endgame * (weakness - 0.3));
  count(Influence::King, 0.7 * danger);
  count(Influence::Decided, 0.4 * share((std::abs(plain) - 250) / 400.0));
  count(Influence::Setback, 0.9 * flow.setback(us));
  count(Influence::Action, 0.8 * (flow.heat - UsualHeat));
  count(Influence::Form, 0.45 * form);
  const double adaptation = wanted.adaptation / 50.0;
  double exponent = 0;
  for (double& value : by) exponent += value *= adaptation;
  count(Influence::Safeguard, -0.5 * wanted.protection * now.tactical);
  exponent += by[std::size_t(Influence::Safeguard)];
  if (influences) *influences = by;

  Lapses result = wanted;
  const double usual = wanted.fluid * (0.08 + 0.22 * weakness);
  result.chance = std::clamp(int(std::lround(usual * std::exp2(exponent))), wanted.fewest,
                             std::max(wanted.fewest, wanted.frequent));
  result.inaccuracies = int(std::lround(
      std::min(1.6 * usual * std::exp2(0.45 * adaptation * form) * (1 - 0.7 * now.tactical), 60.0)));
  result.blunders = 0;

  const double wave = person.about(Gravity).drift(stage);
  const double gravity = share(0.5 + adaptation * (0.5 * (weakness - 0.5) + 0.35 * complicated +
                                                   0.3 * flow.setback(us) + 0.12 * wave - 0.15 * now.opening));
  constexpr double Breadth = 1.6;
  const double middle = wanted.least * std::pow(double(wanted.most) / wanted.least, gravity);
  result.least = std::max(wanted.least, int(middle / Breadth));
  result.most = std::min(wanted.most, int(middle * Breadth));
  result.limit = wanted.most;
  return result;
}

Lapse::Lapse(const Lapses& now, const Position& pos, const Chance& chance)
    : protection_(now.protection), attention_(now.fluid ? now.adaptation / 100.0 : 0), chance_(chance) {
  const double drawn = 100 * chance.about(Occurrence).uniform();
  if (drawn < now.chance)
    kind_ = drawn < now.chance * now.blunders / 100.0 ? Blunder : Mistake;
  else if (100 * chance.about(Smallness).uniform() < now.inaccuracies)
    kind_ = Inaccuracy;
  if (kind_ == None || LegalMoves(pos).size() < 2 || (protection_ == Full && situation_of(pos).tactical >= 0.35)) {
    kind_ = None;
    return;
  }
  const int limit = now.limit > 0 ? now.limit : std::numeric_limits<int>::max();
  least_ = kind_ == Inaccuracy ? LeastLoss : kind_ == Mistake ? now.least : std::max(now.most, LeastBlunder);
  most_ = std::min(limit, kind_ == Inaccuracy ? now.least : kind_ == Mistake ? std::max(now.least, now.most) : limit);
  least_ = std::min(least_, most_);
}

int Lapse::candidates() const { return kind_ == None ? 1 : std::clamp(10 + least_ / 6, 10, 40); }

bool Lapse::allowed(const Position& pos, Move move, int hanging) const {
  if (protection_ == Unprotected) return true;
  const int tolerated = protection_ == Basic ? 190 : 90;
  return hanging < tolerated && !allows_mate(pos, move);
}

std::size_t Lapse::choose(const Position& pos, const std::vector<Move>& moves, const std::vector<double>& losses,
                          const std::vector<double>& likelihoods) const {
  if (kind_ == None || moves.size() < 2) return 0;
  const std::size_t best = std::size_t(std::min_element(losses.begin(), losses.end()) - losses.begin());
  double gap = NoLimit;
  for (std::size_t i = 0; i < losses.size(); ++i)
    if (i != best) gap = std::min(gap, losses[i]);
  constexpr double Critical = 150;
  if (protection_ >= Strong && gap >= Critical) return best;

  PawnTable pawns;
  const std::vector<double> surprise = surprise_of(pos, moves, pawns);
  const double obvious = share(gap / 100) * share(1 - 2 * surprise[best]);
  if (chance_.about(Attention).uniform() < attention_ * obvious) return best;

  std::vector<int> hanging(moves.size());
  int anyway = 0;
  if (protection_ != Unprotected) {
    std::transform(moves.begin(), moves.end(), hanging.begin(), [&pos](Move move) { return exposed(pos, move); });
    anyway = std::max(*std::min_element(hanging.begin(), hanging.end()), 0);
  }
  std::size_t chosen = best;
  std::size_t milder = best;
  double highest = -NoLimit;
  for (std::size_t i = 0; i < moves.size(); ++i) {
    if (i == best || losses[i] < LeastLoss || losses[i] > most_) continue;
    if (losses[i] < least_ && losses[i] <= losses[milder]) continue;
    if (!allowed(pos, moves[i], hanging[i] - anyway)) continue;
    if (losses[i] < least_) {
      milder = i;
      continue;
    }
    constexpr double Naturalness = 3;
    const double appeal = likelihoods.empty() ? -Naturalness * surprise[i] : std::log(std::max(likelihoods[i], 1e-9));
    const double drawn = appeal - std::log(-std::log(chance_.about(Selection).about(moves[i].raw()).uniform()));
    if (drawn <= highest) continue;
    highest = drawn;
    chosen = i;
  }
  return chosen != best ? chosen : milder;
}

Lapse lapse_for(const Lapses& wanted, const Position& pos, const Flow& flow, double weakness, std::uint64_t seed) {
  if (!wanted.any()) return {};
  const Chance person(seed);
  return Lapse(wanted.fluid ? flowing(wanted, pos, flow, weakness, person) : wanted, pos,
               person.about(pos.key()).about(std::uint64_t(pos.game_ply())));
}

}
