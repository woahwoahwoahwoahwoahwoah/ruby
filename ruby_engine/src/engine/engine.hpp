#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "chess/fen.hpp"
#include "engine/search.hpp"
#include "opening/book.hpp"

namespace ruby {

struct MoveRequest {
  std::string fen = std::string(StartFen);
  std::vector<std::string> moves{};
  SearchLimits limits{};
  std::vector<std::string> allowedMoves{};
};

struct MoveDecision {
  Move move = Move::none();
  Move ponder = Move::none();
  Value score = ValueDraw;
  int depth = 0;
  int selDepth = 0;
  std::uint64_t nodes = 0;
  std::uint64_t nodesPerSecond = 0;
  std::uint64_t tbHits = 0;
  std::int64_t timeMs = 0;
  bool fromBook = false;
  std::vector<Move> pv;
};

struct EngineOption {
  enum class Type { Check, Spin, Combo, String, Button };

  std::string name;
  Type type = Type::String;
  std::string defaultValue;
  int min = 0;
  int max = 0;
  std::function<bool(const std::string& value, std::string& message)> apply;
  std::vector<std::string> choices{};
};

class Engine {
 public:
  using InfoHandler = Search::InfoHandler;
  using DecisionHandler = std::function<void(const MoveDecision&)>;

  explicit Engine(std::filesystem::path home = {});
  ~Engine();
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  MoveDecision decide(const MoveRequest& request, std::string* error = nullptr);

  bool set_position(std::string_view fen, const std::vector<std::string>& moves,
                    std::string* error = nullptr);
  const Position& position() const { return position_; }
  void new_game();
  void go(const SearchLimits& limits, DecisionHandler onDecision);
  void stop();
  void ponderhit();
  void wait();

  const std::vector<EngineOption>& options() const { return options_; }
  bool set_option(std::string_view name, const std::string& value, std::string& message);

  void on_info(InfoHandler handler) { search_.onInfo = std::move(handler); }
  void on_current_move(Search::CurrentMoveHandler handler) {
    search_.onCurrentMove = std::move(handler);
  }

  Value static_evaluation() const;

 private:
  static constexpr int DefaultHash = 64;

  void register_options();
  std::string locate(const std::string& file) const;
  bool load_network(const std::string& path, std::string& message);
  bool open_book(std::string& message);
  bool open_tablebases(const std::string& path, std::string& message);
  MoveDecision choose(const SearchLimits& limits);

  std::filesystem::path home_;
  Search search_{DefaultHash};
  std::shared_ptr<const Network> network_ = Network::embedded();
  bool useNetwork_ = true;
  OpeningBook book_;
  std::string bookPath_ = "ruby.bin";
  bool useBook_ = false;
  int bookDepth_ = 12;
  int bookVariety_ = 50;
  bool limitStrength_ = false;
  int rating_ = 1500;
  Style style_ = Style::None;
  TraitChanges traitChanges_{};
  Humanness humanness_ = Humanness::Off;
  HabitChanges habitChanges_{};
  Position position_;
  Flow flow_;
  std::vector<EngineOption> options_;
  std::thread worker_;
};

}
