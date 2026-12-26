#include "engine/situation.hpp"

#include <algorithm>
#include <cmath>

#include "chess/movegen.hpp"

namespace ruby {

namespace {

constexpr int PawnWorth = 100;

double share(double value) { return std::clamp(value, 0.0, 1.0); }

int winning_captures(const Position& pos) {
  int count = 0;
  Bitboard targets = 0;
  for (const ScoredMove& entry : MoveList<MoveSet::Noisy>(pos)) {
    if ((targets & entry.move.to()) || !pos.see_ge(entry.move, PawnWorth)) continue;
    targets |= entry.move.to();
    ++count;
  }
  return count;
}

}

double Situation::demand() const {
  if (choices < 2) return 0;
  const double width = share((choices - 5) / 35.0);
  return share(0.15 + 0.45 * tactical + 0.4 * width - 0.3 * opening);
}

Situation situation_of(const Position& pos) {
  constexpr Bitboard MinorHomes = square_bb(B1) | square_bb(C1) | square_bb(F1) | square_bb(G1);
  const int phase = game_phase(pos);
  const Bitboard whitePawns = pos.pieces(White, Pawn);
  const Bitboard blackPawns = pos.pieces(Black, Pawn);
  const Bitboard atHome = (pos.pieces(White, Knight, Bishop) & MinorHomes) |
                          (pos.pieces(Black, Knight, Bishop) & (MinorHomes << 56));

  Situation result;
  result.opening = share((popcount(atHome) - 1) / 5.0) * share((phase - 12) / 8.0);
  result.endgame = share((14 - phase) / 10.0);
  if (const int all = popcount(whitePawns | blackPawns))
    result.closed = share(3.0 * popcount(whitePawns << 8 & blackPawns) / all);

  const LegalMoves moves(pos);
  result.choices = moves.size();
  int checks = 0;
  for (const ScoredMove& entry : moves) checks += pos.gives_check(entry.move) && pos.see_ge(entry.move, 0);
  double tension = 0.35 * winning_captures(pos) + 0.1 * std::min(checks, 3);
  if (pos.checkers()) {
    tension += 0.3;
  } else {
    Position waiting = pos;
    waiting.make_null();
    tension += 0.35 * winning_captures(waiting);
  }
  result.tactical = share(tension);

  const int stage = result.endgame > 0.5 ? 2 : result.opening > 0.5 ? 0 : 1;
  result.kind = 4 * stage + 2 * (result.closed > 0.5) + (pos.pieces(Queen) != 0);
  return result;
}

void Flow::follow(const Position& before, Move move) {
  constexpr double Fading = 0.85;
  constexpr double Forgetting = 0.93;
  const Color mover = before.side_to_move();
  const bool forcing = before.is_capture(move) || before.gives_check(move);
  heat = Fading * heat + (1 - Fading) * forcing;
  for (double& loss : lost) loss *= Forgetting;
  if (before.is_capture(move)) lost[~mover] += SeeValue[before.captured_type(move)];
}

double Flow::setback(Color side) const { return share((lost[side] - lost[~side] - 60) / 250); }

Condition condition_of(const Humanization& habits, const Situation& situation, int move, const Chance& person) {
  enum Subject { Form, Skills, Mood };
  constexpr double Openings = 0.1;
  constexpr double Endgames = 0.2;
  const double familiarity = habits.familiarity / 100.0;
  const double precision = (habits.endgamePrecision - 50) / 50.0;
  const double known = familiarity * situation.opening;
  const double practice = precision * situation.endgame;
  const double balance = familiarity * Openings + precision * Endgames;
  const double unsteady = (100 - habits.consistency) / 100.0;
  const double ups = unsteady * person.about(Form).drift(move) +
                     habits.unevenness / 100.0 * person.about(Skills).normal(situation.kind);

  Condition result;
  result.form = (1 - known) * ups + 1.5 * (known + practice - balance);
  result.roughness = 0.5 * std::exp2(-result.form) *
                     (habits.imperfection * (1 - known) * (1 - std::max(practice, 0.0)) + 60 * std::max(-practice, 0.0));
  result.mood = 1 + 0.6 * unsteady * person.about(Mood).drift(move);
  result.slips = habits.mistakes / 100.0 * std::exp2(-result.form) * (1 - habits.awareness / 100.0 * situation.tactical);
  return result;
}

double roughness_at_best(const Condition& condition) {
  constexpr double BadForm = 10;
  return FinestComparison * condition.roughness + BadForm * (std::exp2(std::max(-condition.form, 0.0)) - 1);
}

Personality adapted(Personality p, const Position& pos, PawnTable& pawns) {
  if (!p.adaptability) return p;
  const Color us = pos.side_to_move();
  const Value plain = evaluate_handcrafted(pos, pawns);
  const auto seen_with = [&](const Personality& eyes) {
    return double(evaluate_handcrafted(pos, pawns, Taste(eyes, us)) - plain);
  };
  const double chance = share(seen_with({.attack = 100}) / 80);
  const double danger = share(seen_with({.safety = -100}) / 80);
  const double ahead = share((plain - 80) / 250.0);
  const double behind = share((-plain - 60) / 250.0);
  const Situation now = situation_of(pos);

  const auto shift = [&p](int& value, double by) {
    constexpr int Step = 20;
    value = std::clamp(value + Step * int(std::lround(by * p.adaptability / 100 / Step)), -100, 100);
  };
  shift(p.attack, 50 * chance + 20 * behind - 30 * now.endgame);
  shift(p.safety, 50 * danger - 20 * behind);
  shift(p.activity, 20 * (1 - now.closed) + 20 * behind);
  shift(p.structure, 40 * now.closed + 20 * now.endgame);
  shift(p.prevention, 40 * ahead);
  shift(p.complexity, 50 * behind - 50 * ahead);
  shift(p.sacrifices, 30 * behind + 20 * chance - 30 * ahead);
  shift(p.endgames, 50 * now.endgame + 30 * ahead);
  return p;
}

std::vector<double> surprise_of(const Position& pos, const std::vector<Move>& moves, PawnTable& pawns) {
  Position work = pos;
  const auto look = [&](Move m) {
    const int loss = pos.see_ge(m, 0) ? 0 : 200;
    work.make(m);
    const int value = -evaluate_handcrafted(work, pawns) - loss;
    work.unmake(m);
    return value;
  };
  std::vector<int> all;
  for (const ScoredMove& entry : LegalMoves(pos)) all.push_back(look(entry.move));

  std::vector<double> result;
  for (const Move m : moves) {
    const int own = look(m);
    const auto better = std::count_if(all.begin(), all.end(), [own](int other) { return other > own; });
    result.push_back(share(2.0 * double(better) / double(all.size())));
  }
  return result;
}

double difficulty_of(const Position& pos) {
  constexpr double Plenty = 10;
  const LegalMoves replies(pos);
  Position work = pos;
  const Square last = pos.state().captured != NoPiece ? pos.state().changes[0].to : NoSquare;
  int good = 0;
  for (const ScoredMove& entry : replies) {
    const Move reply = entry.move;
    if (pos.is_capture(reply) && pos.see_ge(reply, PawnWorth)) {
      if (reply.to() == last) return 0;
      ++good;
      continue;
    }
    if (!pos.see_ge(reply, 0)) continue;
    work.make(reply);
    good += winning_captures(work) == 0;
    work.unmake(reply);
  }
  return good ? share(1 - good / Plenty) * share((replies.size() - good) / Plenty) : 0;
}

}
