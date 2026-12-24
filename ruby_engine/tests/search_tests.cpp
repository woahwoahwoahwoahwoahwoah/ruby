#include <algorithm>
#include <atomic>
#include <chrono>
#include <random>
#include <set>
#include <thread>
#include <vector>

#include "chess/fen.hpp"
#include "chess/movegen.hpp"
#include "chess/notation.hpp"
#include "engine/search.hpp"
#include "positions.hpp"
#include "test.hpp"

using namespace ruby;

namespace {

SearchLimits depth_limit(int depth) {
  SearchLimits limits;
  limits.depth = depth;
  return limits;
}

SearchLimits node_limit(std::uint64_t nodes) {
  SearchLimits limits;
  limits.nodes = nodes;
  return limits;
}

// Plays both sides until the game ends and returns the number of plies, or -1 without a mate.
int plies_to_mate(Search& search, const std::string& fen, std::uint64_t nodes) {
  Position pos = test::position(fen);
  search.clear();
  for (int ply = 0; ply < 200; ++ply) {
    if (LegalMoves(pos).size() == 0) return pos.checkers() ? ply : -1;
    if (pos.is_draw_by_rule(0) || pos.rule50() >= 100) return -1;
    pos.make(search.run(pos, node_limit(nodes)).best);
  }
  return -1;
}

}  // namespace

TEST(search_finds_forced_mates) {
  struct Mate {
    const char* fen;
    const char* move;
    int plies;
    int depth;
  };
  const Mate mates[] = {
      {"6k1/5ppp/8/8/8/8/8/R6K w - - 0 1", "a1a8", 1, 4},
      {"r2qkb1r/pp2nppp/3p4/2pNN1B1/2BnP3/3P4/PPP2PPP/R2bK2R w KQkq - 1 1", "d5f6", 3, 8},
      {"r5rk/5p1p/5R2/4B3/8/8/7P/7K w - - 0 1", "f6a6", 5, 10},
  };
  Search search(8);
  for (const Mate& mate : mates) {
    search.clear();
    const SearchResult result = search.run(test::position(mate.fen), depth_limit(mate.depth));
    CHECK_EQ_IN(result.score, mate_in(mate.plies), mate.fen);
    CHECK_EQ_IN(to_uci(result.best), std::string(mate.move), mate.fen);
    CHECK_EQ_IN(int(result.pv.size()), mate.plies, mate.fen);
  }
  search.clear();
  const SearchResult lost = search.run(test::position("7k/8/5K2/6Q1/8/8/8/8 b - - 0 1"), depth_limit(8));
  CHECK_EQ(lost.score, mated_in(2));
}

TEST(search_is_reproducible) {
  const Position pos = test::position("r1bq1rk1/pp2bppp/2n1pn2/2pp4/3P1B2/2PBPN2/PP1N1PPP/R2QK2R w KQ - 4 8");
  Search first(4);
  Search second(4);
  const SearchResult a = first.run(pos, depth_limit(10));
  second.run(test::position("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"), depth_limit(8));
  second.clear();
  const SearchResult b = second.run(pos, depth_limit(10));
  CHECK_EQ(a.nodes, b.nodes);
  CHECK_EQ(a.score, b.score);
  CHECK(a.pv == b.pv);
}

TEST(search_respects_limits) {
  using namespace std::chrono;
  const Position pos = test::position("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
  Search search(4);
  for (std::uint64_t nodes : {5000, 60000}) {
    const SearchResult result = search.run(pos, node_limit(nodes));
    CHECK_IN(result.best && result.nodes <= nodes + 1, std::to_string(result.nodes));
  }
  CHECK_EQ(search.run(pos, depth_limit(6)).depth, 6);

  // Even the tightest limit leaves time for one iteration, which takes the free queen.
  const Position gift = test::position("rnb1kbnr/pppppppp/8/8/4q3/3P4/PPP1PPPP/RNBQKBNR w KQkq - 0 1");
  const SearchResult hurried = search.run(gift, node_limit(1));
  CHECK_EQ(to_uci(hurried.best), std::string("d3e4"));
  CHECK_IN(hurried.depth >= 1 && hurried.nodes < 2000, std::to_string(hurried.nodes));

  SearchLimits restricted = depth_limit(6);
  restricted.searchMoves = {parse_uci(pos, "a2a3"), parse_uci(pos, "e1g1")};
  const Move chosen = search.run(pos, restricted).best;
  CHECK(chosen == restricted.searchMoves[0] || chosen == restricted.searchMoves[1]);

  SearchLimits timed;
  timed.moveTime = 150;
  const auto start = timed.start = Clock::now();
  search.run(pos, timed);
  const auto spent = duration_cast<milliseconds>(Clock::now() - start).count();
  CHECK_IN(spent >= 100 && spent < 1500, std::to_string(spent) + " ms");

  SearchLimits endless;
  endless.infinite = true;
  search.prepare(endless);
  std::atomic<bool> finished{false};
  std::thread runner([&] {
    search.run(pos, endless);
    finished = true;
  });
  std::this_thread::sleep_for(milliseconds(100));
  CHECK(!finished);
  const auto stopped = Clock::now();
  search.stop();
  runner.join();
  const auto latency = duration_cast<milliseconds>(Clock::now() - stopped).count();
  CHECK_IN(latency < 1000, std::to_string(latency) + " ms");
}

TEST(search_understands_draws) {
  Search search(4);
  // The fifty-move counter running out, a lone minor piece, and a perpetual check a rook down.
  for (const char* fen : {"8/8/8/4k3/8/8/8/KQ6 w - - 99 80", "8/8/8/3k4/8/3K1N2/8/8 w - - 0 1",
                          "6k1/5p1p/8/8/8/2q5/r4PPP/3Q2K1 w - - 0 1"})
    CHECK_IN(std::abs(search.run(test::position(fen), depth_limit(12)).score) <= 1, fen);

  // The stronger side must not walk into a third repetition.
  Position pos = test::position("6k1/5ppp/8/8/8/8/5PPP/1Q4K1 w - - 10 40");
  for (const char* text : {"b1b7", "g8f8", "b7b1", "f8g8", "b1b7", "g8f8"}) pos.make(parse_uci(pos, text));
  search.clear();
  const SearchResult result = search.run(pos, depth_limit(8));
  CHECK(result.score > 500);
  CHECK(to_uci(result.best) != "b7b1");
}

TEST(search_reports_distinct_ordered_lines) {
  Search search(4);
  search.settings.multiPv = 4;
  std::vector<SearchInfo> last(5);
  std::vector<std::vector<Move>> lines(5);
  search.onInfo = [&](const SearchInfo& info) {
    last[std::size_t(info.multiPv)] = info;
    lines[std::size_t(info.multiPv)] = *info.pv;
  };
  const Position pos = test::position("r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3");
  const SearchResult result = search.run(pos, depth_limit(9));
  std::set<std::string> first;
  for (std::size_t i = 1; i <= 4; ++i) {
    CHECK_EQ(last[i].depth, 9);
    CHECK(!lines[i].empty());
    if (lines[i].empty()) return;
    first.insert(to_uci(lines[i][0]));
    if (i > 1) CHECK(last[i - 1].score >= last[i].score);
    Position copy = pos;
    for (Move m : lines[i]) {
      CHECK(copy.is_legal(m));
      copy.make(m);
    }
  }
  CHECK_EQ(int(first.size()), 4);
  CHECK(result.best == lines[1][0]);

  search.settings.multiPv = 200;
  const Position narrow = test::position("7k/8/8/8/8/8/6r1/K7 w - - 0 1");
  CHECK(search.run(narrow, depth_limit(5)).best);
}

TEST(search_reports_the_answer_last) {
  for (int threads : {1, 3}) {
    Search search(4, threads);
    SearchInfo last;
    std::vector<Move> line;
    search.onInfo = [&](const SearchInfo& info) {
      last = info;
      line = *info.pv;
    };
    test::visit_random_positions(6, 12, [&](const Position& pos) {
      if (LegalMoves(pos).size() == 0) return;
      // An odd number of nodes ends the search in the middle of an iteration.
      const SearchResult result = search.run(pos, node_limit(4321));
      CHECK_EQ_IN(to_uci(line.front()), to_uci(result.best), to_fen(pos));
      CHECK_IN(line == result.pv, to_fen(pos));
      CHECK_IN(last.nodes >= result.nodes, to_fen(pos));
    });
  }
}

TEST(search_threads_cooperate) {
  Search search(8, 4);
  const SearchResult mate =
      search.run(test::position("r5rk/5p1p/5R2/4B3/8/8/7P/7K w - - 0 1"), depth_limit(10));
  CHECK_EQ(mate.score, mate_in(5));

  std::mt19937 random(7);
  for (int round = 0; round < 60; ++round) {
    Position pos = test::position("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
    for (int ply = 0; ply < round; ++ply) {
      const LegalMoves moves(pos);
      if (!moves.size()) break;
      pos.make(moves[int(random() % unsigned(moves.size()))]);
    }
    if (LegalMoves(pos).size() == 0) continue;
    if (round % 20 == 10) search.set_threads(1 + round % 5);
    const SearchResult result = search.run(pos, node_limit(1 + random() % 4000));
    CHECK(pos.is_legal(result.best));
  }
}

TEST(search_converts_elementary_endings) {
  Search search(8);
  const char* const positions[] = {
      "8/8/8/3k4/8/8/8/KQ6 w - - 0 1",      "8/8/8/3k4/8/8/8/KR6 w - - 0 1",
      "8/8/8/3k4/8/8/8/KBB5 w - - 0 1",     "8/8/8/4k3/8/8/8/KBN5 w - - 0 1",
      "7k/8/8/8/8/8/8/KBN5 w - - 0 1",      "8/8/8/4k3/8/4K3/4P3/8 b - - 0 1",
  };
  for (const char* fen : positions) CHECK_IN(plies_to_mate(search, fen, 12000) > 0, fen);
}

TEST(search_plays_at_a_rating) {
  for (int rating = LowestRating; rating < HighestRating; rating += 50) {
    const Handicap lower = handicap_for(rating);
    const Handicap higher = handicap_for(rating + 50);
    CHECK_IN(lower.nodes < higher.nodes && lower.error > higher.error, std::to_string(rating));
  }

  const Position pos = test::position("r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3");
  const auto choices = [&pos](int rating) {
    Search search(4);
    search.settings.rating = rating;
    search.seed(5);
    std::vector<std::string> moves;
    for (int i = 0; i < 40; ++i) {
      search.clear();
      const SearchResult result = search.run(pos, {});
      CHECK(pos.is_legal(result.best));
      // A first look at every move is always finished.
      CHECK_IN(result.nodes < handicap_for(rating).nodes + 100, std::to_string(result.nodes));
      moves.push_back(to_uci(result.best));
    }
    return moves;
  };
  const std::vector<std::string> weak = choices(LowestRating);
  CHECK(std::set<std::string>(weak.begin(), weak.end()).size() > 2);
  CHECK(weak == choices(LowestRating));
}

TEST(search_overlooks_what_lies_beyond_its_vision) {
  // What is found with one limit must not be remembered with another.
  const Position pos = test::position("r5rk/5p1p/5R2/4B3/8/8/7P/7K w - - 0 1");
  Search search(8);
  CHECK_EQ(search.run(pos, depth_limit(10)).score, mate_in(5));
  search.settings.tacticalVision = 1;
  CHECK(search.run(pos, depth_limit(10)).score < ValueMateInMaxPly);
  search.settings.tacticalVision = 3;
  CHECK_EQ(search.run(pos, depth_limit(10)).score, mate_in(5));
}

TEST(hash_table_keeps_entries_intact) {
  TranspositionTable table(1);
  const auto entry_for = [](Key key) {
    TTEntry entry;
    entry.move = Move::none();
    entry.value = int(key % 30000) - 15000;
    entry.eval = int((key >> 20) % 2000) - 1000;
    entry.depth = int((key >> 40) % 60);
    entry.bound = Bound(1 + (key >> 50) % 3);
    entry.pv = (key >> 60) & 1;
    return entry;
  };
  const Key probe = 0x123456789ABCDEFULL;
  CHECK(!table.probe(probe).hit);
  const TTEntry sample = entry_for(probe);
  table.store(table.probe(probe).slot, probe, sample.move, sample.value, sample.eval, sample.depth,
              sample.bound, sample.pv);
  const auto found = table.probe(probe);
  CHECK(found.hit && found.entry.value == sample.value && found.entry.eval == sample.eval &&
        found.entry.depth == sample.depth && found.entry.bound == sample.bound && found.entry.pv == sample.pv);
  table.clear();
  CHECK(!table.probe(probe).hit);

  // Threads hammer a small set of clusters. A 16-bit check lets a few foreign entries through,
  // so only the rate is tested.
  std::atomic<int> hits{0};
  std::atomic<int> wrong{0};
  std::vector<std::thread> threads;
  for (int t = 0; t < 4; ++t)
    threads.emplace_back([&, t] {
      std::mt19937_64 random(std::uint64_t(t) + 1);
      std::mt19937_64 keys(99);
      std::vector<Key> pool(512);
      for (Key& key : pool) key = keys() >> 12 | keys() << 60;
      for (int i = 0; i < 400000; ++i) {
        const Key key = pool[random() % pool.size()];
        const TTEntry expected = entry_for(key);
        const auto result = table.probe(key);
        if (result.hit) {
          ++hits;
          wrong += result.entry.value != expected.value || result.entry.eval != expected.eval;
        }
        table.store(result.slot, key, expected.move, expected.value, expected.eval, expected.depth,
                    expected.bound, expected.pv);
      }
    });
  for (std::thread& thread : threads) thread.join();
  CHECK(hits > 100000);
  CHECK_IN(wrong < hits / 1000, std::to_string(wrong) + " of " + std::to_string(hits));
}

// A game at three minutes plus two seconds whose moves cost extra time outside the engine.
struct DelayedGame {
  TimeManager clock;
  SearchLimits limits;
  int ply = 0;

  DelayedGame() {
    limits.clock = true;
    limits.time[White] = 180000;
    limits.increment[White] = 2000;
  }

  // Returns what is left on the clock once the move has arrived.
  std::int64_t move(std::int64_t delay) {
    clock.start(limits, White, ply, 20, false);
    const std::int64_t spent = std::min(clock.maximum(), 3 * clock.optimum() / 2);
    clock.finish(spent);
    const std::int64_t left = limits.time[White] - spent - delay;
    limits.time[White] = left + limits.increment[White];
    limits.start += std::chrono::milliseconds(spent + delay + 3000);
    ply += 2;
    return left;
  }

  // Time planned for the next move relative to an engine that has seen no delays.
  double caution() const {
    TimeManager experienced = clock;
    TimeManager fresh;
    experienced.start(limits, White, ply, 20, false);
    fresh.start(limits, White, ply, 20, false);
    return double(experienced.optimum()) / double(fresh.optimum());
  }
};

TEST(clock_learns_delays_outside_the_engine) {
  for (std::int64_t delay : {0, 100, 400, 1200, 1800}) {
    DelayedGame slow;
    std::int64_t lowest = slow.limits.time[White];
    for (int i = 0; i < 120; ++i) lowest = std::min(lowest, slow.move(delay));
    CHECK_IN(lowest > delay, std::to_string(delay) + " ms per move, lowest clock " + std::to_string(lowest));
  }

  DelayedGame slowing;
  for (int i = 0; i < 10; ++i) slowing.move(5);
  CHECK(slowing.caution() == 1.0);
  for (int i = 0; i < 8; ++i) slowing.move(900);
  CHECK_IN(slowing.caution() < 0.9, std::to_string(slowing.caution()));

  // A single long interruption hardly matters a few moves later.
  DelayedGame interrupted;
  for (int i = 0; i < 10; ++i) interrupted.move(5);
  interrupted.move(40000);
  for (int i = 0; i < 5; ++i) interrupted.move(5);
  CHECK_IN(interrupted.caution() > 0.9, std::to_string(interrupted.caution()));

  // A new time control and a clock that lost more than the time that passed are no delays.
  DelayedGame odd;
  for (int i = 0; i < 5; ++i) odd.move(5);
  odd.limits.time[White] += 60000;
  CHECK(odd.caution() == 1.0);
  odd.move(5);
  odd.limits.time[White] -= 60000;
  odd.limits.start -= std::chrono::milliseconds(3000);
  CHECK(odd.caution() == 1.0);
}

TEST(clock_never_plans_beyond_the_remaining_time) {
  for (std::int64_t remaining : {1, 5, 40, 300, 2000, 60000, 7200000})
    for (std::int64_t increment : {0, 10, 1000, 30000})
      for (int movesToGo : {0, 1, 2, 40})
        for (int ply : {0, 60, 300}) {
          SearchLimits limits;
          limits.clock = true;
          limits.time[White] = limits.time[Black] = remaining;
          limits.increment[White] = limits.increment[Black] = increment;
          limits.movesToGo = movesToGo;
          TimeManager clock;
          clock.start(limits, White, ply, 20, false);
          const std::string context = std::to_string(remaining) + "+" + std::to_string(increment) + "/" +
                                      std::to_string(movesToGo) + " ply " + std::to_string(ply);
          CHECK_IN(clock.active() && clock.optimum() >= 1 && clock.optimum() <= clock.maximum(), context);
          CHECK_IN(clock.maximum() <= std::max<std::int64_t>(1, remaining * 82 / 100), context);
          RootSignals worst;
          worst.legalMoves = 40;
          worst.bestMoveChanges = 3;
          worst.scoreDrop = 200;
          worst.evalGap = 1000;
          worst.threatened = true;
          CHECK_IN(clock.target(worst) <= clock.maximum(), context);
          RootSignals calm;
          calm.legalMoves = 30;
          calm.stableIterations = 12;
          calm.bestMoveNodeShare = 0.95;
          CHECK_IN(clock.target(calm) <= clock.target(worst), context);
          RootSignals forced;
          forced.legalMoves = 1;
          CHECK_IN(clock.target(forced) <= clock.target(calm) || clock.optimum() == clock.maximum(), context);
        }
}
