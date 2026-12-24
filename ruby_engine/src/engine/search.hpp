#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "chess/position.hpp"
#include "endgame/syzygy.hpp"
#include "engine/evaluation.hpp"
#include "engine/strength.hpp"
#include "engine/time_manager.hpp"
#include "engine/transposition_table.hpp"
#include "neural/network.hpp"

namespace ruby {

struct SearchInfo {
  int depth = 0;
  int selDepth = 0;
  int multiPv = 1;
  Value score = 0;
  Bound bound = Bound::Exact;
  std::uint64_t nodes = 0;
  std::uint64_t tbHits = 0;
  std::int64_t timeMs = 0;
  int hashPermille = 0;
  const std::vector<Move>* pv = nullptr;
};

struct SearchResult {
  Move best = Move::none();
  Move ponder = Move::none();
  Value score = ValueDraw;
  int depth = 0;
  int selDepth = 0;
  std::uint64_t nodes = 0;
  std::uint64_t tbHits = 0;
  std::int64_t timeMs = 0;
  std::vector<Move> pv;
};

struct SearchSettings {
  int multiPv = 1;
  std::int64_t moveOverhead = 20;
  bool ponder = false;
  int tablebaseDepth = 1;
  int tablebasePieces = 7;
  bool tablebaseFiftyMoveRule = true;
  int rating = 0;  // The rating to play at, 0 for full strength.
  Style style = Style::Balanced;
  // Moves of each side up to which combinations are seen, 0 for no limit. Beyond them the search goes
  // on, but only follows quiet moves and exchanges under way.
  int tacticalVision = 0;
};

struct RootMove;
class Worker;

// Owns the shared table and one worker per thread. A search runs on the calling thread, which
// acts as the main worker, plus threads - 1 helpers that share only the transposition table.
class Search {
 public:
  using InfoHandler = std::function<void(const SearchInfo&)>;
  using CurrentMoveHandler = std::function<void(int depth, Move move, int number)>;

  explicit Search(std::size_t hashMegabytes = 16, int threads = 1);
  ~Search();
  Search(const Search&) = delete;
  Search& operator=(const Search&) = delete;

  // Blocks until the search finishes. Without a legal move the result has only a score.
  SearchResult run(const Position& pos, const SearchLimits& limits);

  // The two calls below may come from any thread while run() is active.
  void stop() { stop_.store(true, std::memory_order_relaxed); }
  void ponderhit();

  // Arms the stop and ponder flags; call before handing run() to another thread.
  void prepare(const SearchLimits& limits);

  // run() may return before all helpers have come to rest. This waits for them, as does every
  // function that changes what they share; settings must not be changed before.
  void wait();

  void clear();
  // Fixes the misjudgements that go with a rating, which otherwise differ from game to game.
  void seed(std::uint64_t value) { random_.seed(value); }
  // These two return false and change nothing when memory runs out.
  bool set_hash(std::size_t megabytes);
  bool set_threads(int count);
  int threads() const { return int(workers_.size()); }

  // Null selects the handcrafted evaluation. Starts with the built-in network, if there is one.
  void set_network(std::shared_ptr<const Network> network);
  const std::shared_ptr<const Network>& network() const { return network_; }
  Value static_evaluation(const Position& pos) const;

  // Endgame tables are optional. Returns the number of tables found in the directories.
  int open_tablebases(const std::string& directories);
  const syzygy::Tablebases& tablebases() const { return tablebases_; }

  SearchSettings settings;
  InfoHandler onInfo;
  CurrentMoveHandler onCurrentMove;

 private:
  friend class Worker;

  std::uint64_t total_nodes() const;
  std::uint64_t total_tb_hits() const;
  double take_best_move_changes();
  const Worker& best_worker() const;
  const RootMove& misjudge(const std::vector<RootMove>& roots);
  void rank_roots(const Position& pos, std::vector<RootMove>& roots);

  TranspositionTable table_;
  std::shared_ptr<const Network> network_ = Network::embedded();
  syzygy::Tablebases tablebases_;
  int probePieces_ = 0;
  bool rootInTables_ = false;
  std::vector<std::unique_ptr<Worker>> workers_;
  std::vector<std::thread> helpers_;
  std::atomic<bool> stop_{false};
  std::atomic<bool> pondering_{false};
  std::atomic<bool> stopOnPonderhit_{false};
  bool prepared_ = false;
  std::uint64_t reportedNodes_ = 0;
  SearchLimits limits_;
  Handicap handicap_;
  int lines_ = 1;
  Value styleOffset_ = 0;
  std::mt19937_64 random_{std::random_device{}()};
  TimeManager clock_;
  Value previousScore_ = ValueNone;
};

}  // namespace ruby
