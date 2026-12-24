#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <utility>

#include "chess/fen.hpp"
#include "chess/movegen.hpp"
#include "engine/benchmark.hpp"
#include "engine/evaluation.hpp"
#include "neural/evaluator.hpp"

using namespace ruby;

namespace {

double seconds_since(std::chrono::steady_clock::time_point start) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

void benchmark_perft() {
  std::printf("perft\n");
  for (auto [fen, depth] : {std::pair{benchmark_positions()[0], 6}, std::pair{benchmark_positions()[1], 5}}) {
    Position pos = *parse_fen(fen);
    const auto start = std::chrono::steady_clock::now();
    const std::uint64_t nodes = perft(pos, depth);
    const double seconds = seconds_since(start);
    std::printf("  depth %d  %12llu nodes  %6.2f s  %7.1f Mnps\n", depth, (unsigned long long)nodes,
                seconds, double(nodes) / seconds / 1e6);
  }
}

// Visits every position one move away from the benchmark set, so the board stays in cache as it
// does during a search.
template <typename Prepare, typename Visit>
double time_visits(int rounds, std::uint64_t& visits, long long& checksum, Prepare prepare, Visit visit) {
  double seconds = 0;
  for (const char* fen : benchmark_positions()) {
    Position pos = *parse_fen(fen);
    const LegalMoves moves(pos);
    prepare(pos);
    const auto start = std::chrono::steady_clock::now();
    for (int round = 0; round < rounds; ++round)
      for (const ScoredMove& entry : moves) {
        pos.make(entry.move);
        checksum += visit(pos);
        pos.unmake(entry.move);
      }
    seconds += seconds_since(start);
    visits += std::uint64_t(rounds) * std::uint64_t(moves.size());
  }
  return seconds;
}

void benchmark_evaluation() {
  constexpr int Rounds = 1500;
  std::printf("evaluation\n");
  const auto measure = [](auto prepare, auto visit) {
    std::uint64_t visits = 0;
    long long checksum = 0;
    const double seconds = time_visits(Rounds, visits, checksum, prepare, visit);
    return std::pair{seconds / double(visits) * 1e9, checksum};
  };
  const auto nothing = [](const Position&) {};
  const double moveCost = measure(nothing, [](const Position& pos) { return pos.rule50(); }).first;
  std::printf("  %-22s %6.0f ns\n", "make and unmake", moveCost);
  const auto report = [moveCost](const char* name, const std::pair<double, long long>& result) {
    const double cost = result.first - moveCost;
    std::printf("  %-22s %6.0f ns  %6.2f M/s  (checksum %lld)\n", name, cost, 1e3 / cost, result.second);
  };

  PawnTable pawns;
  report("handcrafted",
         measure(nothing, [&](const Position& pos) { return evaluate_handcrafted(pos, pawns); }));

  NetworkEvaluator network;
  network.set_network(Network::embedded());
  if (!network.network()) return;
  const auto evaluate_at = [&network](const Position& pos, int ply) {
    network.position_changed(ply);
    return network.evaluate(pos, ply);
  };
  report("network", measure([&](const Position& pos) { evaluate_at(pos, 0); },
                            [&](const Position& pos) { return evaluate_at(pos, 1); }));
}

void benchmark_search(std::int64_t moveTimeMs, int maxThreads) {
  std::printf("search, %lld ms per position\n", (long long)moveTimeMs);
  double single = 0;
  for (int threads = 1; threads <= maxThreads; threads *= 2) {
    const BenchmarkResult result = run_timed_benchmark(moveTimeMs, threads, 64);
    const double speed = double(result.nodes_per_second());
    if (threads == 1) single = speed;
    std::printf("  %d thread(s)  %8.0f knps  x%.2f  depth %.1f  seldepth %.1f\n", threads,
                speed / 1000, speed / single, result.averageDepth, result.averageSelDepth);
  }
}

}  // namespace

int main(int argc, char** argv) {
  const std::string mode = argc > 1 ? argv[1] : "all";
  const std::int64_t moveTime = argc > 2 ? std::atoll(argv[2]) : 500;
  const int maxThreads =
      argc > 3 ? std::atoi(argv[3]) : std::max(1, int(std::thread::hardware_concurrency()));
  const bool all = mode == "all";
  if ((!all && mode != "perft" && mode != "eval" && mode != "search") || moveTime <= 0 || maxThreads <= 0) {
    std::printf("usage: ruby_bench [all|perft|eval|search] [ms per position] [most threads]\n");
    return 2;
  }
  if (all || mode == "perft") benchmark_perft();
  if (all || mode == "eval") benchmark_evaluation();
  if (all || mode == "search") benchmark_search(moveTime, maxThreads);
  return 0;
}
