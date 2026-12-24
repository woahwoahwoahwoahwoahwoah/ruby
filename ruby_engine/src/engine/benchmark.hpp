#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace ruby {

struct BenchmarkResult {
  std::uint64_t nodes = 0;
  std::int64_t timeMs = 0;
  double averageDepth = 0;
  double averageSelDepth = 0;

  std::uint64_t nodes_per_second() const {
    return nodes * 1000 / std::uint64_t(timeMs > 0 ? timeMs : 1);
  }
};

std::span<const char* const> benchmark_positions();

// Searches every benchmark position to a fixed depth from an empty table. With one thread the
// node count is deterministic and identifies the search behaviour of a build.
BenchmarkResult run_benchmark(int depth, int threads = 1, std::size_t hashMegabytes = 16);
// Searches every position for a fixed time instead.
BenchmarkResult run_timed_benchmark(std::int64_t moveTimeMs, int threads, std::size_t hashMegabytes);

}  // namespace ruby
