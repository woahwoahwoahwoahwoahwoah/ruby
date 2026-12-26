#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "chess/position.hpp"
#include "endgame/syzygy.hpp"
#include "engine/evaluation.hpp"
#include "engine/judgement.hpp"
#include "engine/lapses.hpp"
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
  int rating = 0;
  Personality personality;
  Humanization humanization;
  Lapses lapses;
  int tacticalVision = 0;
};

struct RootMove;
class Worker;

class Search {
 public:
  using InfoHandler = std::function<void(const SearchInfo&)>;
  using CurrentMoveHandler = std::function<void(int depth, Move move, int number)>;

  explicit Search(std::size_t hashMegabytes = 16, int threads = 1);
  ~Search();
  Search(const Search&) = delete;
  Search& operator=(const Search&) = delete;

  Lapse lapse(const Position& pos, const SearchLimits& limits, const Flow& flow) const;
  SearchResult run(const Position& pos, const SearchLimits& limits, const Lapse& lapse = {});

  void stop() { halt_.store(Halt::Stopped, std::memory_order_relaxed); }
  void ponderhit();

  void prepare(const SearchLimits& limits);

  void wait();

  void clear();
  void seed(std::uint64_t value);
  bool set_hash(std::size_t megabytes);
  bool set_threads(int count);
  int threads() const { return int(workers_.size()); }

  void set_network(std::shared_ptr<const Network> network);
  const std::shared_ptr<const Network>& network() const { return network_; }
  Value static_evaluation(const Position& pos) const;

  int open_tablebases(const std::string& directories);
  const syzygy::Tablebases& tablebases() const { return tablebases_; }

  SearchSettings settings;
  InfoHandler onInfo;
  CurrentMoveHandler onCurrentMove;

 private:
  friend class Worker;

  enum class Halt { None, Finished, Stopped };

  bool halted() const { return halt_.load(std::memory_order_relaxed) != Halt::None; }
  void turn(Halt from, Halt to) { halt_.compare_exchange_strong(from, to, std::memory_order_relaxed); }
  void finish() { turn(Halt::None, Halt::Finished); }

  struct Memory;

  void aim(const Judgement& judgement, const SearchLimits& limits);
  Move usual_move(const Position& pos, const SearchLimits& limits, const std::vector<RootMove>& roots);
  void swap_memory();

  std::uint64_t total_nodes() const;
  std::uint64_t total_tb_hits() const;
  double take_best_move_changes();
  Worker& best_worker();
  void rank_roots(const Position& pos, std::vector<RootMove>& roots);

  TranspositionTable table_;
  std::unique_ptr<Memory> apart_;
  std::shared_ptr<const Network> network_ = Network::embedded();
  syzygy::Tablebases tablebases_;
  int probePieces_ = 0;
  bool rootInTables_ = false;
  std::vector<std::unique_ptr<Worker>> workers_;
  std::vector<std::thread> helpers_;
  std::atomic<Halt> halt_{Halt::None};
  std::atomic<bool> pondering_{false};
  std::atomic<bool> stopOnPonderhit_{false};
  bool prepared_ = false;
  std::uint64_t reportedNodes_ = 0;
  SearchLimits limits_;
  int lines_ = 1;
  double reach_ = 0;
  int fall_ = 0;
  Taste taste_;
  Value drawCost_ = 0;
  Key tasteKey_ = 0;
  Value tasteOffset_ = 0;
  std::uint64_t seed_ = 0;
  bool seedFixed_ = false;
  TimeManager clock_;
  Value previousScore_ = ValueNone;
};

}
