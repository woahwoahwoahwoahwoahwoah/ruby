#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "chess/fen.hpp"
#include "chess/movegen.hpp"
#include "chess/notation.hpp"
#include "engine/engine.hpp"
#include "engine/lapses.hpp"
#include "positions.hpp"
#include "test.hpp"

using namespace ruby;

namespace {

constexpr int Games = 1000;
const char* const Quiet = "r2q1rk1/pp2bppp/2n1bn2/3p4/3P4/2NBBN2/PP3PPP/R2Q1RK1 w - - 0 12";
const char* const Sharp = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 14";
const char* const Ending = "8/pp3k2/2p2p2/3p2p1/3P2P1/2P2P2/PP3K2/8 w - - 0 32";

double share_of(const char* fen, const Lapses& wanted, Lapse::Kind kind, double weakness = 0) {
  const Position pos = test::position(fen);
  int count = 0;
  for (int game = 1; game <= Games; ++game)
    count += lapse_for(wanted, pos, {}, weakness, std::uint64_t(game)).kind() == kind;
  return double(count) / Games;
}

std::map<std::string, int> played(const char* fen, const Lapses& wanted, const std::map<std::string, double>& losses) {
  const Position pos = test::position(fen);
  std::vector<Move> moves;
  std::vector<double> values;
  for (const auto& [text, loss] : losses) {
    moves.push_back(parse_uci(pos, text));
    values.push_back(loss);
  }
  std::map<std::string, int> counts;
  for (int game = 1; game <= Games; ++game)
    ++counts[to_uci(moves[lapse_for(wanted, pos, {}, 0, std::uint64_t(game)).choose(pos, moves, values)])];
  return counts;
}

Lapses flowing_at(const char* fen, const Lapses& wanted, double weakness, const Flow& flow = {}, int game = 1) {
  return flowing(wanted, test::position(fen), flow, weakness, Chance(std::uint64_t(game)));
}

}

TEST(lapses_come_as_often_as_wanted) {
  CHECK_EQ(int(lapse_for({}, test::position(Quiet), {}, 0, 1).kind()), int(Lapse::None));
  for (const int chance : {0, 25, 50, 75, 100}) {
    const double found = share_of(Quiet, {.chance = chance, .inaccuracies = chance ? 0 : 1}, Lapse::Mistake);
    CHECK_IN(std::abs(found - chance / 100.0) < 0.045, std::to_string(chance) + ": " + std::to_string(found));
  }
  const Lapses mixed{.chance = 40, .inaccuracies = 50, .blunders = 25};
  CHECK(std::abs(share_of(Quiet, mixed, Lapse::Blunder) - 0.1) < 0.03);
  CHECK(std::abs(share_of(Quiet, mixed, Lapse::Mistake) - 0.3) < 0.045);
  CHECK(std::abs(share_of(Quiet, mixed, Lapse::Inaccuracy) - 0.3) < 0.045);
  CHECK_EQ(share_of("7k/8/8/8/8/8/6r1/K7 w - - 0 1", {.chance = 100}, Lapse::None), 1.0);

  const Position pos = test::position(Quiet);
  for (int game = 1; game <= Games; ++game) {
    const auto errs = [&](int chance) {
      return lapse_for({.chance = chance}, pos, {}, 0, std::uint64_t(game)).kind() == Lapse::Mistake;
    };
    CHECK(errs(20) == errs(20) && errs(20) <= errs(45) && errs(45) <= errs(90));
  }
}

TEST(lapses_keep_to_their_size) {
  const std::map<std::string, double> losses{{"f1e1", 0},  {"a1c1", 8},   {"h2h3", 35}, {"d1b3", 70},
                                             {"f3e5", 95}, {"d1c2", 190}, {"g2g4", 420}};
  const auto mild = played(Quiet, {.chance = 100, .least = 30, .most = 80, .protection = 0}, losses);
  CHECK_EQ(int(mild.size()), 2);
  CHECK(mild.count("h2h3") && mild.count("d1b3"));
  const auto harsh = played(Quiet, {.chance = 100, .least = 100, .most = 250, .protection = 0}, losses);
  CHECK(harsh.size() == 1 && harsh.count("d1c2"));
  const auto capped = played(Quiet, {.chance = 100, .least = 100, .most = 250, .limit = 90, .protection = 0}, losses);
  CHECK_IN(capped.size() == 1 && capped.count("d1b3"), "the closest milder one");
  const auto small = played(Quiet, {.inaccuracies = 100, .least = 60, .protection = 0}, losses);
  CHECK(small.size() == 1 && small.count("h2h3"));
  const auto blunder = played(Quiet, {.chance = 100, .blunders = 100, .limit = 500, .protection = 0}, losses);
  CHECK(blunder.size() == 1 && blunder.count("g2g4"));

  const std::map<std::string, double> mates{{"f1e1", 0}, {"h2h3", 9500}};
  CHECK_EQ(played(Quiet, {.chance = 100, .limit = 2000, .protection = 0}, mates)["h2h3"], 0);
  CHECK_EQ(played(Quiet, {.chance = 100, .blunders = 100, .limit = 0, .protection = 0}, mates)["h2h3"], Games);
  CHECK_EQ(played(Quiet, {.chance = 100, .limit = 0, .protection = 0}, mates)["h2h3"], 0);
}

TEST(lapses_respect_their_protection) {
  const std::map<std::string, double> hangs{{"f1e1", 0}, {"d1b3", 280}, {"d3h7", 300}, {"f3h4", 90}};
  const Lapses rough{.chance = 100, .least = 60, .most = 350, .limit = 400};
  const auto with = [&](int protection) {
    Lapses changed = rough;
    changed.protection = protection;
    return changed;
  };
  CHECK(played(Quiet, with(0), hangs)["d3h7"] > 0);
  CHECK_EQ(played(Quiet, with(1), hangs)["d3h7"], 0);
  CHECK(played(Quiet, with(1), hangs)["f3h4"] > 0);

  const char* const Attacked = "r1bqkbnr/1ppp1ppp/p1n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 0 4";
  const std::map<std::string, double> gives{{"b5a4", 0},   {"a2a4", 100}, {"b1c3", 100},
                                            {"e1g1", 100}, {"b5f1", 100}, {"b5c6", 100}};
  auto careless = played(Attacked, with(0), gives), careful = played(Attacked, with(1), gives);
  CHECK(careless["a2a4"] > 0 && careless["b1c3"] > 0 && careless["e1g1"] > 0);
  CHECK_IN(careful["b5f1"] + careful["b5c6"] == Games, "no piece is left to a pawn, even if it can be taken back");
  careful = played(Attacked, with(1), {{"d2d4", 0}, {"a2a4", 100}, {"b1c3", 100}, {"b5f1", 100}});
  CHECK_IN(careful["b5f1"] == Games, "not even if the best move gives it up");

  const char* const Back = "6k1/5p1p/6p1/8/8/1N6/r4PPP/6K1 w - - 0 30";
  const std::map<std::string, double> mated{{"h2h3", 0}, {"g1f1", 100}, {"b3d4", 120}};
  CHECK(played(Back, with(0), mated)["b3d4"] > 0);
  CHECK_EQ(played(Back, with(1), mated)["b3d4"], 0);
  CHECK_EQ(played(Back, with(1), mated)["g1f1"], Games);

  const std::map<std::string, double> only{{"f1e1", 0}, {"a1c1", 170}, {"h2h3", 200}};
  CHECK_EQ(played(Quiet, with(1), only)["f1e1"], 0);
  CHECK_EQ(played(Quiet, with(2), only)["f1e1"], Games);
  CHECK_EQ(share_of(Sharp, with(3), Lapse::None), 1.0);
  CHECK_EQ(share_of(Quiet, with(3), Lapse::None), 0.0);
}

TEST(fluid_lapses_follow_the_position) {
  const Lapses fluid{.least = 20, .most = 250, .protection = 1, .fluid = 60, .frequent = 60};
  const auto usual = [&](const char* fen, double weakness, const Lapses& wanted) {
    double sum = 0;
    for (int game = 1; game <= 200; ++game) sum += flowing_at(fen, wanted, weakness, {}, game).chance / 200.0;
    return sum;
  };
  CHECK(usual(Sharp, 0.7, fluid) > usual(Quiet, 0.7, fluid) && usual(Quiet, 0.7, fluid) > usual(test::SeedFens[0], 0.7, fluid));
  for (const char* fen : {Quiet, Sharp, Ending}) {
    CHECK_IN(usual(fen, 1, fluid) > 1.5 * usual(fen, 0.2, fluid), fen);
    CHECK_IN(flowing_at(fen, fluid, 1).most > flowing_at(fen, fluid, 0).most, fen);
  }
  Lapses guarded = fluid;
  guarded.protection = 3;
  CHECK(usual(Sharp, 0.7, guarded) < usual(Sharp, 0.7, fluid));
  Lapses bounded = fluid;
  bounded.fewest = 9;
  bounded.frequent = 11;
  Lapses steady = fluid;
  steady.adaptation = 0;
  steady.protection = 0;
  Lapses simple = fluid;
  simple.complexity = 0;
  CHECK(usual(Sharp, 0.7, simple) < usual(Sharp, 0.7, fluid));
  for (int game = 1; game <= 200; ++game) {
    for (const char* fen : {Quiet, Sharp, Ending}) {
      const Lapses now = flowing_at(fen, bounded, 0.5, {}, game);
      CHECK(now.chance >= 9 && now.chance <= 11 && now.blunders == 0);
      CHECK(now.least >= bounded.least && now.most <= bounded.most && now.least < now.most && now.limit == 250);
      CHECK_EQ(flowing_at(fen, steady, 0.5, {}, game).chance, flowing_at(Quiet, steady, 0.5).chance);
    }
  }

  Flow calm;
  Flow troubled;
  Position pos = test::position("r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5Q2/PPPP1PPP/RNB1K1NR w KQkq - 4 4");
  const Position before = pos;
  for (const char* text : {"f3f7", "e8e7", "f7e6"}) {
    const Move move = parse_uci(pos, text);
    if (!move) break;
    troubled.follow(pos, move);
    pos.make(move);
  }
  CHECK(troubled.heat > calm.heat && troubled.setback(Black) > 0 && troubled.setback(White) == 0);
  CHECK(flowing(fluid, before, troubled, 0.5, Chance(1)).chance >= flowing(fluid, before, calm, 0.5, Chance(1)).chance);

  const auto chance_at = [&](int move, int game) {
    return flowing_at(("r2q1rk1/pp2bppp/2n1bn2/3p4/3P4/2NBBN2/PP3PPP/R2Q1RK1 w - - 0 " + std::to_string(move)).c_str(),
                      fluid, 0.7, {}, game).chance;
  };
  double steps = 0;
  double spread = 0;
  for (int game = 1; game <= 100; ++game) {
    for (int move = 10; move < 40; ++move) steps += std::abs(chance_at(move + 1, game) - chance_at(move, game)) / 3000.0;
    spread += std::abs(chance_at(20, game) - chance_at(20, game + 100)) / 100.0;
  }
  CHECK_IN(steps < spread / 3, std::to_string(steps) + " a move, " + std::to_string(spread) + " between games");
}

TEST(the_engine_lapses_when_told_to) {
  using Options = std::vector<std::pair<std::string, std::string>>;
  const auto decide = [](const char* fen, const Options& options, int lines = 1) {
    Engine engine;
    std::string message;
    CHECK(engine.set_option("Hash", "4", message) && engine.set_option("Personality Seed", "5", message));
    CHECK(engine.set_option("MultiPV", std::to_string(lines), message));
    for (const auto& [name, value] : options) CHECK_IN(engine.set_option(name, value, message), name + ": " + message);
    MoveRequest request{.fen = fen};
    request.limits.depth = 8;
    return engine.decide(request);
  };
  const Options off{{"Least Mistake", "20"}, {"Mistake Protection", "3"}, {"Fluid Adaptation", "90"}};
  const Options on{{"Mistake Chance", "100"}, {"Least Mistake", "60"}, {"Greatest Mistake", "150"}, {"Maximum Loss", "300"}};
  int differ = 0;
  int count = 0;
  for (const char* fen : {Quiet, Ending, "r1bq1rk1/3nbppp/p2p1n2/1pp1p3/P2PP3/2P2N1P/1PBN1PP1/R1BQR1K1 b - - 1 21",
                          "4rrk1/pp1n3p/3q2pQ/2p1pb2/2PP4/2P3N1/P2B2PP/4RRK1 b - - 7 19"}) {
    const MoveDecision best = decide(fen, {});
    const MoveDecision same = decide(fen, off);
    CHECK_IN(best.move == same.move && best.nodes == same.nodes, fen);
    const MoveDecision mistaken = decide(fen, on);
    CHECK_IN(mistaken.move && mistaken.score <= best.score, fen);
    CHECK_IN(best.score - mistaken.score < 330, fen);
    differ += mistaken.move != best.move;
    ++count;
  }
  CHECK_IN(differ >= count - 1, std::to_string(differ));
  CHECK(decide("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 30", on).score > ValueMateInMaxPly);
}

TEST(a_lapse_never_replaces_a_worse_move) {
  Engine engine;
  std::string message;
  const auto set = [&](const char* name, int value) {
    CHECK_IN(engine.set_option(name, std::to_string(value), message), name);
  };
  std::map<int, Value> scores;
  engine.on_info([&scores](const SearchInfo& info) { scores[info.pv->front().raw()] = info.score; });
  set("Hash", 4);
  int kept = 0;
  int usual = 0;
  int lapsed = 0;
  for (const char* fen : {"r1bqkb1r/ppp2ppp/5n2/3pp3/1n6/1BN1P3/PPPP1PPP/R1BQK1NR b KQkq - 0 30",
                          "r1bq1rk1/3nbppp/p2p1n2/1pp1p3/P2PP3/2P2N1P/1PBN1PP1/R1BQR1K1 b - - 1 21", Quiet, Sharp}) {
    const auto play = [&](int seed) {
      engine.new_game();
      set("Personality Seed", seed);
      return engine.decide({.fen = fen}).move;
    };
    CHECK(engine.set_option("UCI_LimitStrength", "false", message));
    set("Mistake Chance", 0);
    set("MultiPV", 100);
    scores.clear();
    MoveRequest request{.fen = fen};
    request.limits.depth = 8;
    engine.decide(request);
    const std::map<int, Value> judged = scores;
    const auto loss = [&](Move move) {
      constexpr int Lost = 500;
      Value best = -ValueInfinite;
      for (const auto& [other, score] : judged) best = std::max(best, score);
      return std::min(best - judged.at(move.raw()), Lost);
    };
    set("MultiPV", 4);
    CHECK(engine.set_option("UCI_LimitStrength", "true", message));
    for (const int rating : {1000, 1800}) {
      set("UCI_Elo", rating);
      for (int seed = 1; seed <= 6; ++seed) {
        set("Mistake Chance", 0);
        const Move plain = play(seed);
        usual += loss(plain);
        set("Mistake Chance", 100);
        set("Maximum Loss", 1);
        kept += play(seed) == plain;
        set("Maximum Loss", 300);
        lapsed += loss(play(seed));
      }
    }
  }
  CHECK_EQ(kept, 48);
  CHECK_IN(lapsed > usual + 48 * 25, std::to_string(lapsed / 48) + " against " + std::to_string(usual / 48));
}

TEST(lapses_leave_the_other_moves_alone) {
  const auto play = [](int chance) {
    Engine engine;
    std::string message;
    for (const auto& [name, value] : std::map<std::string, std::string>{{"Hash", "16"}, {"MultiPV", "4"}, {"Personality Seed", "9"},
                                                                        {"UCI_LimitStrength", "true"}, {"UCI_Elo", "1700"},
                                                                        {"Mistake Chance", std::to_string(chance)}})
      CHECK_IN(engine.set_option(name, value, message), name);
    std::vector<MoveDecision> decisions;
    Position pos = test::position(Quiet);
    for (std::uint64_t ply = 0; ply < 60; ++ply) {
      const LegalMoves moves(pos);
      if (!moves.size()) break;
      if (moves.size() > 15) decisions.push_back(engine.decide({.fen = to_fen(pos)}));
      pos.make(moves[int(Chance(3).about(ply).bits() % std::uint64_t(moves.size()))]);
    }
    return decisions;
  };
  const std::vector<MoveDecision> usual = play(0);
  const std::vector<MoveDecision> lapsing = play(40);
  CHECK_EQ(usual.size(), lapsing.size());
  std::size_t lapses = 0;
  for (std::size_t i = 0; i < std::min(usual.size(), lapsing.size()); ++i) {
    constexpr std::uint64_t Wide = 25000;
    lapses += lapsing[i].nodes > Wide;
    CHECK_IN(lapsing[i].nodes > Wide || (lapsing[i].nodes == usual[i].nodes && lapsing[i].move == usual[i].move),
             std::to_string(i) + ": " + std::to_string(usual[i].nodes) + ", " + std::to_string(lapsing[i].nodes));
  }
  CHECK_IN(lapses > 5 && lapses + 5 < usual.size(), std::to_string(lapses) + " of " + std::to_string(usual.size()));
}

TEST(an_interrupted_search_lapses_within_its_limits) {
  Engine engine;
  std::string message;
  for (const auto& [name, value] : std::map<std::string, std::string>{{"Hash", "4"}, {"MultiPV", "60"}, {"Personality Seed", "5"},
                                                                      {"Mistake Chance", "100"}, {"Least Mistake", "20"}})
    CHECK_IN(engine.set_option(name, value, message), name);
  std::map<int, std::pair<Move, Value>> lines;
  engine.on_info([&lines](const SearchInfo& info) { lines[info.multiPv] = {info.pv->front(), info.score}; });
  int mates = 0;
  int lapses = 0;
  for (const char* fen : {"r5rk/5p1p/5R2/4B3/8/8/7P/7K w - - 0 40", "3r4/5pk1/p2pn1pp/2q1p2P/4PP2/5QP1/P1P2R2/5BK1 b - - 0 30",
                          "r1bqkb1r/ppp2ppp/5n2/3pp3/1n6/1BN1P3/PPPP1PPP/R1BQK1NR b KQkq - 0 30",
                          "2k5/3b4/2pQ4/3p4/3Pp3/2K1P3/2P1r3/8 w - - 0 30", Quiet, Sharp}) {
    for (std::uint64_t nodes = 1000; nodes < 40000; nodes += 1100) {
      engine.new_game();
      lines.clear();
      MoveRequest request{.fen = fen};
      request.limits.nodes = nodes;
      const Move played = engine.decide(request).move;
      mates += is_win(lines[1].second);
      if (played == lines[1].first) continue;
      ++lapses;
      Value best = -ValueInfinite;
      Value chosen = -ValueInfinite;
      for (const auto& [place, line] : lines) {
        best = std::max(best, line.second);
        if (line.first == played) chosen = line.second;
      }
      CHECK_IN(is_win(best) ? is_win(chosen) : best - chosen <= 151,
               std::string(fen) + " after " + std::to_string(nodes) + ": " + std::to_string(best) + ", " + std::to_string(chosen));
    }
  }
  CHECK_IN(mates > 20 && lapses > 40, std::to_string(mates) + " mates, " + std::to_string(lapses) + " lapses");
}
