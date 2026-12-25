#include <algorithm>
#include <numeric>
#include <set>
#include <vector>

#include "chess/movegen.hpp"
#include "engine/judgement.hpp"
#include "positions.hpp"
#include "test.hpp"

using namespace ruby;

namespace {

constexpr int Games = 500;
const char* const Quiet = "r2q1rk1/pp2bppp/2n1bn2/3p4/3P4/2NBBN2/PP3PPP/R2Q1RK1 w - - 0 12";
const char* const Sharp = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 14";
const char* const Ending = "8/5k2/3r1p2/1R4p1/6P1/5K2/5P2/8 w - - 4 41";

std::vector<int> played(const char* fen, const Humanization& habits, const std::vector<Value>& scores) {
  const Position pos = test::position(fen);
  const LegalMoves legal(pos);
  std::vector<Candidate> moves;
  for (std::size_t i = 0; i < scores.size(); ++i) moves.push_back({legal.begin()[i].move, scores[i]});
  std::vector<int> counts(scores.size());
  for (int game = 1; game <= Games; ++game)
    ++counts[Judgement(pos, 0, {}, habits, std::uint64_t(game)).choose(moves)];
  return counts;
}

}

TEST(people_err_seldom_and_within_bounds) {
  const std::vector<Value> scores{30, 22, 5, -30, -150, -160, -700, ValueNone};
  CHECK_EQ(played(Quiet, {}, scores)[0], Games);
  const auto careful = played(Quiet, {.imperfection = 20}, scores);
  const auto rough = played(Quiet, {.imperfection = 100, .guard = 30}, scores);
  CHECK(careful[0] > rough[0] && careful[0] < Games);
  CHECK(rough[0] > rough[2] && rough[1] > rough[3] && rough[2] > 0);
  CHECK_EQ(played(Quiet, {.imperfection = 100, .guard = 100}, scores)[4], 0);

  const auto slips = played(Quiet, {.mistakes = MostMistakes, .guard = 80, .awareness = 0}, scores);
  CHECK_IN(slips[0] > 0.7 * Games && slips[0] < 0.8 * Games, std::to_string(slips[0]));
  CHECK(slips[1] == 0 && slips[2] + slips[3] > 0);
  CHECK_EQ(slips[4] + slips[5] + slips[6] + slips[7], 0);

  CHECK_EQ(played(Quiet, {.imperfection = 100}, {mate_in(1), 800, 700})[0], Games);
}

TEST(people_pay_attention_where_it_counts) {
  const std::vector<Value> only{30, -40, -45};
  CHECK_EQ(played(Quiet, {.imperfection = 100, .guard = 0, .awareness = 100}, only)[0], Games);
  CHECK(played(Quiet, {.imperfection = 100, .guard = 0, .awareness = 0}, only)[0] < Games);
  const std::vector<Value> several{30, 20, 10};
  CHECK(played(Sharp, {.imperfection = 40, .awareness = 100}, several)[0] >
        played(Sharp, {.imperfection = 40, .awareness = 0}, several)[0] + Games / 10);

  const std::string start(StartFen);
  CHECK_EQ(played(start.c_str(), {.imperfection = 100, .familiarity = 100}, several)[0], Games);
  CHECK(played(start.c_str(), {.imperfection = 100}, several)[0] < Games);
  CHECK_EQ(played(Ending, {.imperfection = 100, .endgamePrecision = 100}, several)[0], Games);
  CHECK(played(Ending, {.endgamePrecision = 0}, several)[0] < Games);
  CHECK_EQ(played(Quiet, {.endgamePrecision = 0}, several)[0], Games);
}

TEST(people_have_good_and_bad_days) {
  const auto efforts = [](const Humanization& habits, std::uint64_t seed) {
    std::set<std::uint64_t> nodes;
    for (const char* fen : {Quiet, Sharp, Ending})
      nodes.insert(Judgement(test::position(fen), 1800, {}, habits, seed).nodes(4));
    return nodes;
  };
  CHECK_EQ(int(efforts({}, 1).size()), 1);
  for (const Humanization& habits :
       {Humanization{.timeVariation = 50}, Humanization{.consistency = 50}, Humanization{.unevenness = 50}}) {
    CHECK(efforts(habits, 1).size() > 1);
    CHECK(efforts(habits, 1) == efforts(habits, 1));
  }
  CHECK(efforts({.consistency = 50}, 1) != efforts({.consistency = 50}, 2));

  for (const Humanness degree : {Humanness::Minimal, Humanness::Natural, Humanness::Strong}) {
    double sum = 0;
    for (int game = 1; game <= Games; ++game) {
      const Chance person{std::uint64_t(game)};
      for (int move = 0; move < 50; ++move) {
        const Situation now{.opening = move < 10 ? 0.6 : 0, .endgame = std::max(0.0, (move - 20) / 30.0), .choices = 30};
        sum += condition_of(humanization_of(degree), now, move, person).form / 50;
      }
    }
    CHECK_IN(std::abs(sum / Games) < 0.1, std::to_string(sum / Games));
  }

  const Position sharp = test::position(Sharp);
  const Position forced = test::position("7k/8/8/8/8/8/6r1/K7 w - - 0 1");
  CHECK_EQ(Judgement(sharp, 0, {}, {.consistency = 50}, 1).share_of_time(), 1.0);
  CHECK(Judgement(forced, 0, {}, {.timeVariation = 100}, 1).share_of_time() <
        Judgement(sharp, 0, {}, {.timeVariation = 100}, 1).share_of_time() / 2);
  CHECK(Judgement(sharp, 0, {}, {.risk = 90}, 1).personality().complexity > 0);
  CHECK(Judgement(sharp, 0, {}, {.risk = 10}, 1).personality().complexity < 0);
}

TEST(ratings_make_up_for_style_and_habits) {
  const auto work = [](int rating, const Personality& personality, const Humanization& habits) {
    return Judgement(test::position(Quiet), rating, personality, habits, 1).nodes(4);
  };
  CHECK(work(1800, personality_of(Style::Attacking), {}) > work(1800, {}, {}));
  CHECK(work(1800, {}, {.mistakes = 10}) > work(1800, {}, {}));
  CHECK_EQ(int(work(0, personality_of(Style::Attacking), {.mistakes = 10})), 0);
}

TEST(universal_players_adapt) {
  const Personality universal = personality_of(Style::Universal);
  const auto in = [&](const char* fen) { return Judgement(test::position(fen), 0, universal, {}, 1).personality(); };
  CHECK(in(Ending).endgames > in(Quiet).endgames);
  CHECK(in("r4rk1/pp3ppp/8/8/8/8/PP3PPP/R2Q1RK1 w - - 0 20").complexity < 0);
  CHECK(in("r4rk1/pp3ppp/8/8/8/8/PP3PPP/R2Q1RK1 b - - 0 20").complexity > 0);
  CHECK(in("r1b2rk1/ppp1qppp/2n5/3pN3/3P3Q/3B4/PPP2PPP/R3R1K1 w - - 0 14").attack > 0);
  CHECK(Judgement(test::position(Quiet), 0, personality_of(Style::Solid), {}, 1).personality() ==
        personality_of(Style::Solid));
}
