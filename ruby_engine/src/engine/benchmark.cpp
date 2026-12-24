#include "engine/benchmark.hpp"

#include <chrono>

#include "chess/fen.hpp"
#include "engine/search.hpp"

namespace ruby {

namespace {

constexpr const char* Positions[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 10",
    "r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N2N2/PP2BPPP/R1BQ1RK1 w - - 0 9",
    "r1bqkb1r/pppp1ppp/2n2n2/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4",
    "rnbqk2r/pp2ppbp/3p1np1/8/3NP3/2N1B3/PPP2PPP/R2QKB1R w KQkq - 1 7",
    "r2q1rk1/1b2bppp/p1n1pn2/1p6/3P4/P1NB1N2/1P2QPPP/R1BR2K1 b - - 3 14",
    "2rq1rk1/pb1n1ppN/4p3/1pb5/3P1Pn1/P1N5/1PQ1B1PP/R1B2RK1 b - - 0 16",
    "r1bq1r1k/b1p1npp1/p2p3p/1p6/3PP3/1B2NN2/PP3PPP/R2Q1RK1 w - - 1 16",
    "3r1rk1/p5pp/bpp1pp2/8/q1PP1P2/b3P3/P2NQRPP/1R2B1K1 b - - 6 22",
    "r1q2rk1/2p1bppp/2Pp4/p6b/Q1PNp3/4B3/PP1R1PPP/2K4R w - - 2 18",
    "4k2r/1pb2ppp/1p2p3/1R1p4/3P4/2r1PN2/P4PPP/1R4K1 b - - 3 22",
    "3q2k1/pb3p1p/4pbp1/2r5/PpN2N2/1P2P2P/5PP1/Q2R2K1 b - - 4 26",
    "6k1/6p1/6Pp/ppp5/3pn2P/1P3K2/1PP2P2/3N4 b - - 0 1",
    "3b4/5kp1/1p1p1p1p/pP1PpP1P/P1P1P3/3KN3/8/8 w - - 0 1",
    "8/6pk/1p6/8/PP3p1p/5P2/4KP1q/3Q4 w - - 0 1",
    "7k/3p2pp/4q3/8/4Q3/5Kp1/P6b/8 w - - 0 1",
    "8/2p5/8/2kPKp1p/2p4P/2P5/3P4/8 w - - 0 1",
    "8/8/8/8/5kp1/P7/8/1K1N4 w - - 0 1",
    "8/8/1P6/5pr1/8/4R3/7k/2K5 w - - 0 1",
    "8/3p4/p1bk3p/Pp6/1Kp1PpPp/2P2P1P/2P5/5B2 b - - 0 1",
    "5k2/7R/4P2p/5K2/p1r2P1p/8/8/8 b - - 0 1",
    "r2qk2r/ppp1b1pp/2n1p3/3pP1n1/3P2b1/2PB1NN1/PP4PP/R1BQK2R w KQkq - 5 13",
    "1r1qr1k1/2pb1ppp/p1p2n2/3pN3/3P4/1PN1P3/P1Q2PPP/2R2RK1 w - - 4 18",
    "2r2rk1/1bqnbppp/p2pp3/1p4P1/3BPP2/2NB4/PPPQ3P/2KR3R b - - 0 17",
};

template <typename Configure>
BenchmarkResult measure(int threads, std::size_t hashMegabytes, Configure configure) {
  Search search(hashMegabytes, threads);
  search.settings.moveOverhead = 0;
  BenchmarkResult result;
  Clock::duration spent{};
  for (const char* fen : Positions) {
    search.clear();
    SearchLimits limits;
    configure(limits);
    const Clock::time_point start = Clock::now();
    const SearchResult found = search.run(*parse_fen(fen), limits);
    spent += Clock::now() - start;
    result.nodes += found.nodes;
    result.averageDepth += found.depth;
    result.averageSelDepth += found.selDepth;
  }
  result.timeMs = std::chrono::duration_cast<std::chrono::milliseconds>(spent).count();
  result.averageDepth /= double(std::size(Positions));
  result.averageSelDepth /= double(std::size(Positions));
  return result;
}

}  // namespace

std::span<const char* const> benchmark_positions() { return Positions; }

BenchmarkResult run_benchmark(int depth, int threads, std::size_t hashMegabytes) {
  return measure(threads, hashMegabytes, [depth](SearchLimits& limits) { limits.depth = depth; });
}

BenchmarkResult run_timed_benchmark(std::int64_t moveTimeMs, int threads, std::size_t hashMegabytes) {
  return measure(threads, hashMegabytes,
                 [moveTimeMs](SearchLimits& limits) { limits.moveTime = moveTimeMs; });
}

}  // namespace ruby
