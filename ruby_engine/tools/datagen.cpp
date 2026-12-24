#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "chess/fen.hpp"
#include "chess/movegen.hpp"
#include "engine/search.hpp"
#include "training_data.hpp"

using namespace ruby;

namespace {

using Random = std::mt19937_64;

using NetworkPointer = std::shared_ptr<const Network>;

constexpr std::size_t HashMegabytes = 2;
constexpr int MaxOpeningScore = 250;
constexpr int WinScore = 1500;
constexpr int WinPlies = 5;
constexpr int DrawScore = 6;
constexpr int DrawPlies = 12;
constexpr int DrawStartPly = 80;
constexpr int MaxGamePlies = 500;
constexpr int MaxRecordedScore = 3000;
constexpr int SettlingPlies = 2;
constexpr int VariationPlies = 10;

bool random_opening(Position& pos, Random& random, int plies) {
  pos = Position();
  for (int i = 0; i < plies; ++i) {
    const LegalMoves moves(pos);
    if (!moves.size()) return false;
    pos.make(moves[int(random() % std::uint64_t(moves.size()))]);
  }
  return LegalMoves(pos).size() > 0 && !pos.is_draw_by_rule(0);
}

struct Counters {
  std::atomic<std::uint64_t> positions{0};
  std::atomic<std::uint64_t> games{0};
  std::atomic<std::uint64_t> results[3]{};
};

bool is_instructive(const Position& pos, const SearchResult& result) {
  return !pos.checkers() && !pos.is_noisy(result.best) && std::abs(result.score) <= MaxRecordedScore;
}

int play_game(Search& search, Random& random, std::uint64_t softNodes, std::vector<TrainingRecord>& records) {
  Position pos;
  SearchLimits limits;
  limits.softNodes = softNodes;
  limits.nodes = softNodes * 10;
  while (true) {
    if (!random_opening(pos, random, 8 + int(random() % 2))) continue;
    search.clear();
    if (std::abs(search.run(pos, limits).score) <= MaxOpeningScore) break;
  }

  int winning = 0;
  int drawing = 0;
  for (int ply = 0; ply < MaxGamePlies; ++ply) {
    if (LegalMoves(pos).size() == 0)
      return !pos.checkers() ? 1 : pos.side_to_move() == White ? 0 : 2;
    if (pos.is_draw_by_rule(0)) return 1;

    const SearchResult result = search.run(pos, limits);
    const int score = pos.side_to_move() == White ? result.score : -result.score;

    winning = std::abs(score) < WinScore ? 0 : score > 0 ? std::max(1, winning + 1) : std::min(-1, winning - 1);
    if (winning >= WinPlies) return 2;
    if (winning <= -WinPlies) return 0;
    drawing = std::abs(score) <= DrawScore && ply >= DrawStartPly ? drawing + 1 : 0;
    if (drawing >= DrawPlies) return 1;

    if (is_instructive(pos, result)) records.push_back(TrainingRecord::pack(pos, score));
    pos.make(result.best);
    pos.trim_history();
  }
  return 1;
}

int generate_games(const std::string& path, std::uint64_t target, int threads, std::uint64_t softNodes,
                   std::uint64_t seed, const NetworkPointer& network) {
  std::FILE* file = std::fopen(path.c_str(), "ab");
  if (!file) {
    std::fprintf(stderr, "cannot open %s\n", path.c_str());
    return 1;
  }
  Counters counters;
  std::mutex output;
  const auto start = std::chrono::steady_clock::now();
  auto lastReport = start;
  const auto work = [&](int index) {
    Random random(seed * 1000003 + std::uint64_t(index));
    Search search(HashMegabytes, 1);
    search.set_network(network);
    std::vector<TrainingRecord> records;
    while (counters.positions < target) {
      records.clear();
      const int result = play_game(search, random, softNodes, records);
      for (TrainingRecord& record : records) record.result = std::uint8_t(result);
      const std::lock_guard lock(output);
      std::fwrite(records.data(), sizeof(TrainingRecord), records.size(), file);
      counters.positions += records.size();
      ++counters.games;
      ++counters.results[result];
      const auto now = std::chrono::steady_clock::now();
      if (now - lastReport < std::chrono::seconds(30) && counters.positions < target) continue;
      lastReport = now;
      std::fflush(file);
      const double seconds = std::chrono::duration<double>(now - start).count();
      std::printf("%llu positions, %llu games, %.0f/s, white %.1f%% draw %.1f%% black %.1f%%\n",
                  (unsigned long long)counters.positions, (unsigned long long)counters.games,
                  double(counters.positions) / seconds, 100.0 * double(counters.results[2]) / double(counters.games),
                  100.0 * double(counters.results[1]) / double(counters.games),
                  100.0 * double(counters.results[0]) / double(counters.games));
      std::fflush(stdout);
    }
  };
  std::vector<std::thread> pool;
  for (int i = 1; i < threads; ++i) pool.emplace_back(work, i);
  work(0);
  for (std::thread& thread : pool) thread.join();
  std::fclose(file);
  return 0;
}

// Labels far more positions than full games could: recorded games are left with a random move and
// continued for a few plies, scored by tiny searches and without a game result. Recording waits
// until the consequences of the random move are settled; before that, scores favour the side to move.
int generate_variations(const std::string& source, const std::string& path, std::uint64_t target, int threads,
                        std::uint64_t softNodes, std::uint64_t seed, const NetworkPointer& network) {
  const std::uint64_t available = record_count(source);
  std::FILE* file = std::fopen(path.c_str(), "ab");
  if (!available || !file) {
    std::fprintf(stderr, "cannot open %s\n", available ? path.c_str() : source.c_str());
    if (file) std::fclose(file);
    return 1;
  }
  std::atomic<std::uint64_t> written{0};
  std::mutex output;
  const auto start = std::chrono::steady_clock::now();
  auto lastReport = start;
  const auto work = [&](int index) {
    Random random(seed * 1000003 + std::uint64_t(index));
    Search search(HashMegabytes, 1);
    search.set_network(network);
    SearchLimits limits;
    limits.softNodes = softNodes;
    limits.nodes = softNodes * 20 + 1000;
    std::ifstream games(source, std::ios::binary);
    std::vector<TrainingRecord> records;
    while (written < target) {
      records.clear();
      while (records.size() < 4096) {
        TrainingRecord record;
        games.seekg(std::streamoff(random() % available * sizeof(TrainingRecord)));
        games.read(reinterpret_cast<char*>(&record), sizeof(record));
        Position pos = record.unpack();
        const LegalMoves deviations(pos);
        pos.make(deviations[int(random() % std::uint64_t(deviations.size()))]);
        for (int ply = 0; ply < SettlingPlies + VariationPlies; ++ply) {
          if (!LegalMoves(pos).size() || pos.is_draw_by_rule(0)) break;
          const SearchResult result = search.run(pos, limits);
          if (ply >= SettlingPlies && is_instructive(pos, result)) {
            const int score = pos.side_to_move() == White ? result.score : -result.score;
            records.push_back(TrainingRecord::pack(pos, score));
            records.back().result = TrainingRecord::UnknownResult;
          }
          pos.make(result.best);
          pos.trim_history();
        }
      }
      const std::lock_guard lock(output);
      std::fwrite(records.data(), sizeof(TrainingRecord), records.size(), file);
      written += records.size();
      const auto now = std::chrono::steady_clock::now();
      if (now - lastReport < std::chrono::seconds(30) && written < target) continue;
      lastReport = now;
      std::printf("%llu positions, %.0f/s\n", (unsigned long long)written,
                  double(written) / std::chrono::duration<double>(now - start).count());
      std::fflush(stdout);
    }
  };
  std::vector<std::thread> pool;
  for (int i = 1; i < threads; ++i) pool.emplace_back(work, i);
  work(0);
  for (std::thread& thread : pool) thread.join();
  std::fclose(file);
  return 0;
}

// Builds balanced, varied openings by sampling among moves the engine considers close to best.
int generate_openings(const std::string& path, std::size_t target, int threads, std::uint64_t seed,
                      const NetworkPointer& network) {
  std::FILE* file = std::fopen(path.c_str(), "wb");
  if (!file) {
    std::fprintf(stderr, "cannot open %s\n", path.c_str());
    return 1;
  }
  std::set<Key> seen;
  std::mutex output;
  const auto work = [&](int index) {
    Random random(seed * 1000003 + std::uint64_t(index));
    Search search(HashMegabytes, 1);
    search.set_network(network);
    SearchLimits quick;
    quick.softNodes = 1500;
    quick.nodes = 8000;
    SearchLimits careful;
    careful.softNodes = 60000;
    careful.nodes = 200000;
    while (true) {
      {
        const std::lock_guard lock(output);
        if (seen.size() >= target) return;
      }
      Position pos;
      search.clear();
      const int plies = 8 + 2 * int(random() % 2);
      bool sound = true;
      for (int ply = 0; ply < plies && sound; ++ply) {
        std::vector<std::pair<int, Move>> scored;
        for (const ScoredMove& entry : LegalMoves(pos)) {
          SearchLimits single = quick;
          single.softNodes = 250;
          single.searchMoves = {entry.move};
          scored.emplace_back(search.run(pos, single).score, entry.move);
        }
        sound = !scored.empty();
        if (!sound) break;
        const int best = std::max_element(scored.begin(), scored.end(), [](auto& a, auto& b) {
                           return a.first < b.first;
                         })->first;
        std::erase_if(scored, [best](const auto& entry) { return entry.first < best - 45; });
        pos.make(scored[std::size_t(random() % scored.size())].second);
        pos.trim_history();
      }
      if (!sound || LegalMoves(pos).size() == 0 || pos.checkers()) continue;
      search.clear();
      if (std::abs(search.run(pos, careful).score) > 60) continue;
      const std::lock_guard lock(output);
      if (seen.size() >= target || !seen.insert(pos.key()).second) continue;
      std::fprintf(file, "%s\n", to_fen(pos).c_str());
      if (seen.size() % 50 == 0) std::printf("%zu openings\n", seen.size()), std::fflush(stdout);
    }
  };
  std::vector<std::thread> pool;
  for (int i = 1; i < threads; ++i) pool.emplace_back(work, i);
  work(0);
  for (std::thread& thread : pool) thread.join();
  std::fclose(file);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> arguments(argv + 1, argv + argc);
  const std::string mode = arguments.empty() ? "" : arguments.front();
  const std::size_t files = mode == "variations" ? 2 : 1;
  if (arguments.size() < files + 3 || (mode != "selfplay" && mode != "variations" && mode != "openings")) {
    std::printf(
        "usage: ruby_datagen selfplay <out.bin> <positions> <threads> [nodes=400] [seed] [network]\n"
        "       ruby_datagen variations <games.bin> <out.bin> <positions> <threads> [nodes] [seed] [network]\n"
        "       ruby_datagen openings <out.epd> <count> <threads> [unused] [seed] [network]\n"
        "The network is a file name, or 'handcrafted'; the built-in one is used by default.\n");
    return 2;
  }
  const auto number = [&arguments](std::size_t index, std::uint64_t fallback) {
    return index < arguments.size() ? std::strtoull(arguments[index].c_str(), nullptr, 10) : fallback;
  };
  const std::string& output = arguments[files];
  const std::uint64_t count = number(files + 1, 0);
  const int threads = std::max(1, int(number(files + 2, 1)));
  const std::uint64_t nodes = number(files + 3, 400);
  const std::uint64_t seed = number(files + 4, std::random_device{}());
  NetworkPointer network = Network::embedded();
  if (arguments.size() > files + 5) {
    std::string error;
    const std::string& name = arguments[files + 5];
    network = name == "handcrafted" ? nullptr : Network::load(name, error);
    if (!error.empty()) {
      std::fprintf(stderr, "%s: %s\n", name.c_str(), error.c_str());
      return 1;
    }
  }
  if (mode == "openings") return generate_openings(output, std::size_t(count), threads, seed, network);
  if (mode == "variations")
    return generate_variations(arguments[1], output, count, threads, nodes, seed, network);
  return generate_games(output, count, threads, nodes, seed, network);
}
