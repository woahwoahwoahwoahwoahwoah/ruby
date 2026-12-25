#include <cstdlib>

#include "endgame/endgame.hpp"
#include "engine/eval_weights.hpp"
#include "engine/evaluation.hpp"
#include "positions.hpp"
#include "test.hpp"

using namespace ruby;
using test::visit_random_positions;

namespace {

Position with_colours_swapped(const Position& pos) {
  const PositionSetup setup = pos.to_setup();
  PositionSetup swapped = setup;
  for (int s = A1; s <= H8; ++s) {
    const Piece piece = setup.board[std::size_t(s)];
    swapped.board[std::size_t(flip_rank(Square(s)))] =
        piece == NoPiece ? NoPiece : make_piece(~color_of(piece), type_of(piece));
  }
  swapped.sideToMove = ~setup.sideToMove;
  swapped.castling = (setup.castling >> 2) | ((setup.castling & 3) << 2);
  swapped.epSquare = setup.epSquare == NoSquare ? NoSquare : flip_rank(setup.epSquare);
  return *Position::from_setup(swapped);
}

Value evaluate_fen(const char* fen) {
  PawnTable pawns;
  return evaluate_handcrafted(test::position(fen), pawns);
}

}

TEST(evaluation_treats_colours_alike) {
  PawnTable pawns;
  visit_random_positions(60, 120, [&pawns](const Position& pos) {
    const Position swapped = with_colours_swapped(pos);
    CHECK_EQ_IN(evaluate_handcrafted(pos, pawns), evaluate_handcrafted(swapped, pawns), to_fen(pos));
  });
}

TEST(tastes_see_what_they_are_named_after) {
  PawnTable pawns;
  visit_random_positions(30, 120, [&pawns](const Position& pos) {
    const Position swapped = with_colours_swapped(pos);
    for (std::size_t style = 1; style < StyleNames.size(); ++style) {
      const Personality personality = personality_of(Style(style));
      CHECK_EQ_IN(evaluate_handcrafted(pos, pawns, Taste(personality, White)),
                  evaluate_handcrafted(swapped, pawns, Taste(personality, Black)), to_fen(pos));
    }
  });

  const char* attack = "r1b2rk1/ppp1qppp/2n5/3pN3/3P3Q/3B4/PPP2PPP/R3R1K1 w - - 0 14";
  struct Case {
    int Personality::*trait;
    Color side;
    const char* fen;
  };
  for (const auto& [trait, side, fen] : std::initializer_list<Case>{
           {&Personality::attack, White, attack},
           {&Personality::activity, White, attack},
           {&Personality::safety, Black, attack},
           {&Personality::prevention, Black, attack},
           {&Personality::structure, White, "4k3/p1p2pp1/2p5/8/8/8/PPP2PPP/4K3 w - - 0 1"},
           {&Personality::complexity, White, "r1bqk2r/ppp2ppp/2np1n2/2b1p3/2BPP3/2N2N2/PPP2PPP/R1BQK2R w KQkq - 0 6"},
           {&Personality::sacrifices, White, "r1b2rk1/ppp1qppp/2n5/3pN3/3P3Q/3B4/PP3PPP/R3R1K1 w - - 0 14"},
           {&Personality::endgames, White, "8/p4k2/5p2/3P4/1P3P2/4K3/8/8 w - - 0 40"}}) {
    const Position pos = test::position(fen);
    const auto seen = [&](int amount) {
      Personality eyes;
      eyes.*trait = amount;
      return evaluate_handcrafted(pos, pawns, Taste(eyes, side));
    };
    CHECK_IN(seen(-100) < seen(0) && seen(0) < seen(100),
             std::to_string(seen(-100)) + " " + std::to_string(seen(0)) + " " + std::to_string(seen(100)) + " " + fen);
  }
}

TEST(evaluation_trace_rebuilds_the_score) {
  PawnTable pawns;
  const Score* weights = reinterpret_cast<const Score*>(&DefaultScoreWeights);
  const int* dangers = reinterpret_cast<const int*>(&DefaultDangerWeights);
  const int* initiatives = reinterpret_cast<const int*>(&DefaultInitiativeWeights);
  visit_random_positions(60, 120, [&](const Position& pos) {
    EvalTrace trace;
    const Value traced = evaluate_with_trace(pos, trace);
    CHECK_EQ_IN(traced, evaluate_handcrafted(pos, pawns), to_fen(pos));
    if (trace.specialised) return;

    int mg = 0;
    int eg = 0;
    for (std::size_t i = 0; i < trace.score.size(); ++i) {
      mg += weights[i].mg() * trace.score[i];
      eg += weights[i].eg() * trace.score[i];
    }
    for (Color c : {White, Black}) {
      int danger = 0;
      for (std::size_t i = 0; i < trace.danger[c].size(); ++i) danger += dangers[i] * trace.danger[c][i];
      if (danger <= 0) continue;
      const int sign = c == White ? -1 : 1;
      mg += sign * (danger * danger / DangerMgDivisor);
      eg += sign * (danger / DangerEgDivisor);
    }
    int initiative = 0;
    for (std::size_t i = 0; i < trace.initiative.size(); ++i)
      initiative += initiatives[i] * trace.initiative[i];
    eg += ((eg > 0) - (eg < 0)) * std::max(initiative, -std::abs(eg));
    const int scale = trace.scale[eg > 0 ? White : Black];
    const Value value =
        (mg * trace.phase + eg * (PhaseMax - trace.phase) * scale / endgame::NormalScale) / PhaseMax;
    CHECK_EQ_IN(pos.side_to_move() == White ? value : -value, traced, to_fen(pos));
  });
}

TEST(king_and_pawn_endings_are_exact) {
  using endgame::kpk_is_win;
  CHECK(kpk_is_win(E6, E5, E8, true));
  CHECK(kpk_is_win(E6, E5, E8, false));
  CHECK(!kpk_is_win(E5, E4, E7, true));
  CHECK(kpk_is_win(E5, E4, E7, false));
  CHECK(!kpk_is_win(B6, A5, A8, true));
  CHECK(!kpk_is_win(H5, H4, H8, true));
  CHECK(kpk_is_win(B7, A5, D7, true));
  CHECK(kpk_is_win(A1, G5, A4, true));
  CHECK_EQ(evaluate_fen("8/8/8/4k3/8/4K3/4P3/8 w - - 0 1") > 100,
           kpk_is_win(E3, E2, E5, true));
  CHECK_EQ(evaluate_fen("k7/8/KP6/8/8/8/8/8 w - - 0 1"), ValueDraw);
  CHECK(evaluate_fen("k7/8/KP6/8/8/8/8/8 b - - 0 1") < -1000);
}

TEST(elementary_mates_are_recognised) {
  CHECK(evaluate_fen("8/8/8/4k3/8/8/8/KQ6 w - - 0 1") > 800);
  CHECK(evaluate_fen("8/8/8/4k3/8/8/8/KR6 b - - 0 1") < -400);
  CHECK_EQ(evaluate_fen("8/8/8/4k3/8/8/8/KN6 w - - 0 1"), ValueDraw);
  CHECK(evaluate_fen("7k/8/8/8/8/3K4/3BN3/8 w - - 0 1") > evaluate_fen("k7/8/8/8/8/3K4/3BN3/8 w - - 0 1"));
}

TEST(dead_draws_are_scaled_down) {
  CHECK_EQ(endgame::scale(test::position("k7/8/8/8/P7/8/1B6/K7 w - - 0 1"), White), 0);
  CHECK(endgame::scale(test::position("k7/8/8/8/P7/8/2B5/K7 w - - 0 1"), White) > 0);
  CHECK(std::abs(evaluate_fen("4k3/4r3/8/8/8/8/3BR3/4K3 w - - 0 1")) < 200);
  const char* oppositeBishops = "4k3/3b4/2p5/8/8/2P5/3B4/4K3 w - - 0 1";
  const char* sameBishops = "4k3/4b3/2p5/8/8/2P5/3B4/4K3 w - - 0 1";
  CHECK(endgame::scale(test::position(oppositeBishops), White) < endgame::scale(test::position(sameBishops), White));
}
