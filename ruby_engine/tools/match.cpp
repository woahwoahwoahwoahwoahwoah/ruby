#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "chess/fen.hpp"
#include "chess/movegen.hpp"
#include "chess/notation.hpp"
#include "uci_client.hpp"

using namespace ruby;

namespace {

using std::chrono::milliseconds;
using SteadyClock = std::chrono::steady_clock;

// What one engine gets for its moves. Fields left at zero do not limit it.
struct Limits {
  std::uint64_t nodes = 0;
  int depth = 0;
  std::int64_t moveTime = 0;
  std::int64_t baseTime = 0;
  std::int64_t increment = 0;
  int movesPerSession = 0;
};

struct Competitor {
  std::string name;
  std::string command;
  std::vector<std::pair<std::string, std::string>> options;
  Limits limits;
};

struct Settings {
  std::array<Competitor, 2> sides;
  std::vector<std::string> openings;
  std::string pgnPath;
  int games = 100;
  int concurrency = 1;
  int reportEvery = 20;
  std::int64_t timeMargin = 20;
  // Time a move takes to reach the board while the clock of its player runs.
  std::int64_t delay = 0;
  bool adjudicate = true;
  bool sprt = false;
  double elo0 = 0;
  double elo1 = 5;
};

struct SideTotals {
  std::uint64_t depth = 0;
  std::uint64_t moves = 0;
  std::uint64_t nodes = 0;
  std::int64_t timeMs = 0;
  int timeLosses = 0;
  int failures = 0;
};

struct GameResult {
  // Points of the first competitor doubled: 0, 1 or 2.
  int points = 1;
  std::string reason;
  std::string pgnMoves;
  bool aborted = false;
};

double expected_score(double elo) { return 1.0 / (1.0 + std::pow(10.0, -elo / 400.0)); }

double elo_from_score(double score) {
  score = std::clamp(score, 1e-6, 1.0 - 1e-6);
  return 0.0 - 400.0 * std::log10(1.0 / score - 1.0);
}

// Statistics over game pairs that share an opening with colours reversed.
struct Tally {
  std::array<int, 5> pairs{};
  std::array<int, 3> games{};

  int pair_count() const { return pairs[0] + pairs[1] + pairs[2] + pairs[3] + pairs[4]; }
  int game_count() const { return games[0] + games[1] + games[2]; }

  double mean() const {
    double sum = 0;
    for (int i = 0; i < 5; ++i) sum += pairs[std::size_t(i)] * i / 4.0;
    return pair_count() ? sum / pair_count() : 0.5;
  }
  double variance() const {
    const double average = mean();
    double sum = 0;
    for (int i = 0; i < 5; ++i) sum += pairs[std::size_t(i)] * std::pow(i / 4.0 - average, 2);
    return pair_count() ? sum / pair_count() : 0;
  }
  double log_likelihood_ratio(double elo0, double elo1) const {
    const double spread = variance();
    if (pair_count() < 2 || spread <= 0) return 0;
    const double s0 = expected_score(elo0);
    const double s1 = expected_score(elo1);
    return pair_count() * (s1 - s0) * (2 * mean() - s0 - s1) / (2 * spread);
  }
};

constexpr double SprtBound = 2.944;

class Match {
 public:
  explicit Match(Settings settings) : settings_(std::move(settings)) {}

  int run() {
    if (!settings_.pgnPath.empty()) pgn_.open(settings_.pgnPath, std::ios::app);
    std::vector<std::thread> pool;
    for (int i = 0; i < settings_.concurrency; ++i) pool.emplace_back([this] { play_pairs(); });
    for (std::thread& thread : pool) thread.join();
    summarise(true);
    return broken_ ? 1 : 0;
  }

 private:
  using Clients = std::array<std::unique_ptr<UciClient>, 2>;

  std::unique_ptr<UciClient> launch(const Competitor& side) {
    auto client = std::make_unique<UciClient>(side.command);
    if (!client->initialise()) return nullptr;
    for (const auto& [name, value] : side.options) client->set_option(name, value);
    return client->ready() ? std::move(client) : nullptr;
  }

  void play_pairs() {
    Clients clients;
    while (!finished_) {
      const int pair = nextPair_++;
      if (pair * 2 >= settings_.games) return;
      const std::string& opening = settings_.openings[std::size_t(pair) % settings_.openings.size()];
      int points = 0;
      for (int game = 0; game < 2; ++game) {
        for (int i = 0; i < 2; ++i) {
          auto& client = clients[std::size_t(i)];
          if (client && client->new_game()) continue;
          client = launch(settings_.sides[std::size_t(i)]);
          if (client && client->new_game()) continue;
          const std::lock_guard lock(mutex_);
          std::fprintf(stderr, "cannot start %s\n", settings_.sides[std::size_t(i)].command.c_str());
          broken_ = finished_ = true;
          return;
        }
        const int white = game;
        const GameResult result = play_game(clients, opening, white);
        points += result.points;
        const std::lock_guard lock(mutex_);
        ++tally_.games[std::size_t(result.points)];
        ++reasons_[result.reason];
        write_pgn(opening, white, result);
      }
      const std::lock_guard lock(mutex_);
      ++tally_.pairs[std::size_t(points)];
      if (settings_.sprt) {
        const double llr = tally_.log_likelihood_ratio(settings_.elo0, settings_.elo1);
        if (std::abs(llr) >= SprtBound) finished_ = true;
      }
      if (tally_.pair_count() * 2 % settings_.reportEvery == 0) summarise(false);
    }
  }

  GameResult play_game(Clients& clients, const std::string& opening, int white) {
    GameResult result;
    Position pos = *parse_fen(opening);
    const std::string prefix = "position fen " + opening;
    std::string moves;
    const auto& [first, second] = settings_.sides;
    std::array<std::int64_t, 2> clock{first.limits.baseTime, second.limits.baseTime};
    std::array<int, 2> movesLeft{first.limits.movesPerSession, second.limits.movesPerSession};
    int resignRun = 0;
    int drawRun = 0;
    int lastSign = 0;

    for (int ply = 0; ply < 800; ++ply) {
      if (const auto outcome = finished_by_rule(pos)) {
        const auto [loser, reason] = *outcome;
        result.reason = reason;
        if (loser != ColorNb) result.points = (loser == White) == (white == 0) ? 0 : 2;
        return result;
      }

      const int side = (pos.side_to_move() == White) == (white == 0) ? 0 : 1;
      const Limits& limits = settings_.sides[std::size_t(side)].limits;
      UciClient& client = *clients[std::size_t(side)];
      SideTotals& totals = totals_[std::size_t(side)];
      client.send(prefix + (moves.empty() ? "" : " moves" + moves));
      const auto began = SteadyClock::now();
      client.send(go_command(pos.side_to_move(), side, clock, movesLeft));
      // Without a clock, a busy computer may hold up an engine for minutes.
      const auto patience = milliseconds(limits.baseTime ? clock[std::size_t(side)] + 10000 : 1200000);
      const auto reply = client.wait_for_move(patience);
      if (settings_.delay) std::this_thread::sleep_for(milliseconds(settings_.delay));
      const std::int64_t used =
          std::chrono::duration_cast<milliseconds>(SteadyClock::now() - began).count();

      const Move move = reply ? parse_uci(pos, reply->best) : Move::none();
      if (!move) {
        clients[std::size_t(side)].reset();
        const std::lock_guard lock(mutex_);
        ++totals.failures;
        result.points = side == 0 ? 0 : 2;
        result.reason = reply ? "illegal move " + reply->best : "no answer";
        std::fprintf(stderr, "%s: %s in %s\n", settings_.sides[std::size_t(side)].name.c_str(),
                     result.reason.c_str(), to_fen(pos).c_str());
        return result;
      }
      {
        const std::lock_guard lock(mutex_);
        totals.depth += std::uint64_t(reply->depth);
        totals.nodes += reply->nodes;
        totals.timeMs += used;
        ++totals.moves;
      }
      if (limits.baseTime) {
        std::int64_t& left = clock[std::size_t(side)];
        left -= used;
        if (left < -settings_.timeMargin) {
          const std::lock_guard lock(mutex_);
          ++totals.timeLosses;
          result.points = side == 0 ? 0 : 2;
          result.reason = "time forfeit";
          return result;
        }
        left = std::max<std::int64_t>(left, 1) + limits.increment;
        if (limits.movesPerSession && --movesLeft[std::size_t(side)] == 0) {
          left += limits.baseTime;
          movesLeft[std::size_t(side)] = limits.movesPerSession;
        }
      }

      if (ply % 2 == 0) result.pgnMoves += std::to_string(1 + ply / 2) + ". ";
      result.pgnMoves += to_san(pos, move) + " ";
      moves += " " + to_uci(move);
      pos.make(move);
      pos.trim_history();

      if (!settings_.adjudicate) continue;
      const int sign = std::abs(reply->score) < 700 ? 0 : (reply->score > 0) == (side == 0) ? 1 : -1;
      resignRun = sign && sign == lastSign ? resignRun + 1 : sign != 0;
      lastSign = sign;
      drawRun = ply >= 60 && std::abs(reply->score) <= 8 ? drawRun + 1 : 0;
      if (resignRun >= 8) {
        result.points = sign > 0 ? 2 : 0;
        result.reason = "adjudicated win";
        return result;
      }
      if (drawRun >= 16) {
        result.reason = "adjudicated draw";
        return result;
      }
    }
    result.reason = "move limit";
    return result;
  }

  static std::optional<std::pair<Color, std::string>> finished_by_rule(const Position& pos) {
    if (LegalMoves(pos).size() == 0)
      return pos.checkers() ? std::pair{pos.side_to_move(), std::string("checkmate")}
                            : std::pair{Color(ColorNb), std::string("stalemate")};
    if (pos.has_insufficient_material()) return std::pair{Color(ColorNb), std::string("material")};
    if (pos.rule50() >= 100) return std::pair{Color(ColorNb), std::string("fifty moves")};
    if (pos.is_draw_by_rule(0)) return std::pair{Color(ColorNb), std::string("repetition")};
    return std::nullopt;
  }

  std::string go_command(Color stm, int side, const std::array<std::int64_t, 2>& clock,
                         const std::array<int, 2>& movesLeft) const {
    const Limits& limits = settings_.sides[std::size_t(side)].limits;
    std::string text = "go";
    if (limits.nodes) text += " nodes " + std::to_string(limits.nodes);
    if (limits.depth) text += " depth " + std::to_string(limits.depth);
    if (limits.moveTime) text += " movetime " + std::to_string(limits.moveTime);
    if (!limits.baseTime) return text;
    for (Color c : {White, Black}) {
      const std::size_t owner = std::size_t(c == stm ? side : 1 - side);
      const Limits& clocked = settings_.sides[owner].limits;
      if (!clocked.baseTime) continue;
      const std::string prefix = c == White ? " w" : " b";
      text += prefix + "time " + std::to_string(clock[owner]) + prefix + "inc " + std::to_string(clocked.increment);
    }
    if (limits.movesPerSession)
      text += " movestogo " + std::to_string(movesLeft[std::size_t(side)]);
    return text;
  }

  void write_pgn(const std::string& opening, int white, const GameResult& result) {
    if (!pgn_) return;
    const char* score = result.points == 1 ? "1/2-1/2" : (result.points == 2) == (white == 0) ? "1-0" : "0-1";
    pgn_ << "[Event \"Engine match\"]\n[White \"" << settings_.sides[std::size_t(white)].name
         << "\"]\n[Black \"" << settings_.sides[std::size_t(1 - white)].name << "\"]\n[Result \"" << score
         << "\"]\n[SetUp \"1\"]\n[FEN \"" << opening << "\"]\n[Termination \"" << result.reason
         << "\"]\n\n" << result.pgnMoves << score << "\n\n" << std::flush;
  }

  void summarise(bool final) {
    const auto& [losses, draws, wins] = tally_.games;
    const int games = tally_.game_count();
    if (!games) return;
    const double score = (wins + draws / 2.0) / games;
    const double pairs = std::max(1, tally_.pair_count());
    const double error = 1.96 * std::sqrt(tally_.variance() / pairs);
    const double mean = tally_.mean();
    std::printf("%s vs %s: +%d =%d -%d, %.1f%% of %d games, Elo %+.1f [%+.1f, %+.1f]",
                settings_.sides[0].name.c_str(), settings_.sides[1].name.c_str(), wins, draws, losses,
                100 * score, games, elo_from_score(mean), elo_from_score(mean - error),
                elo_from_score(mean + error));
    if (settings_.sprt)
      std::printf(", LLR %.2f of +-%.2f for [%g, %g]",
                  tally_.log_likelihood_ratio(settings_.elo0, settings_.elo1), SprtBound,
                  settings_.elo0, settings_.elo1);
    std::printf("\n");
    if (final) {
      std::printf("pairs (points 0, 0.5, 1, 1.5, 2): %d %d %d %d %d\n", tally_.pairs[0],
                  tally_.pairs[1], tally_.pairs[2], tally_.pairs[3], tally_.pairs[4]);
      for (std::size_t i = 0; i < 2; ++i) {
        const SideTotals& t = totals_[i];
        const double moves = double(std::max<std::uint64_t>(1, t.moves));
        std::printf("%-16s depth %.1f, %.0f nodes per move, %.0f ms per move, %.0f knps, %d time losses, %d failures\n",
                    settings_.sides[i].name.c_str(), double(t.depth) / moves, double(t.nodes) / moves,
                    double(t.timeMs) / moves, double(t.nodes) / double(std::max<std::int64_t>(1, t.timeMs)),
                    t.timeLosses, t.failures);
      }
      for (const auto& [reason, count] : reasons_) std::printf("  %s: %d\n", reason.c_str(), count);
    }
    std::fflush(stdout);
  }

  const Settings settings_;
  std::mutex mutex_;
  std::atomic<int> nextPair_{0};
  std::atomic<bool> finished_{false};
  std::atomic<bool> broken_{false};
  Tally tally_;
  std::array<SideTotals, 2> totals_;
  std::map<std::string, int> reasons_;
  std::ofstream pgn_;
};

constexpr const char* Usage =
    "usage: ruby_match <engine A> <engine B> [key=value ...]\n"
    "  games=100 concurrency=1 openings=file.epd seed=1 pgn=file.pgn report=20\n"
    "  tc=[moves/]seconds+increment | nodes=N | depth=N | movetime=ms\n"
    "  sprt=elo0,elo1 adjudicate=1 margin=20 delay=0\n"
    "  name=text option=Name:Value\n"
    "Limits, names and options apply to both engines, or to one with A or B appended: nodesB=N\n";

std::optional<Settings> parse_arguments(int argc, char** argv) {
  if (argc < 3) return std::nullopt;
  Settings s;
  s.sides[0] = {"A", argv[1], {}, {}};
  s.sides[1] = {"B", argv[2], {}, {}};
  std::string openings;
  unsigned seed = 1;
  for (int i = 3; i < argc; ++i) {
    const std::string argument = argv[i];
    const std::size_t split = argument.find('=');
    if (split == std::string::npos || split == 0) return std::nullopt;
    std::string key = argument.substr(0, split);
    const std::string value = argument.substr(split + 1);
    std::span<Competitor> sides(s.sides);
    if (key.back() == 'A' || key.back() == 'B') {
      sides = sides.subspan(key.back() == 'B', 1);
      key.pop_back();
    }
    if (key == "games") s.games = std::stoi(value);
    else if (key == "concurrency") s.concurrency = std::max(1, std::stoi(value));
    else if (key == "openings") openings = value;
    else if (key == "seed") seed = unsigned(std::stoul(value));
    else if (key == "pgn") s.pgnPath = value;
    else if (key == "report") s.reportEvery = std::max(2, std::stoi(value));
    else if (key == "margin") s.timeMargin = std::stoll(value);
    else if (key == "delay") s.delay = std::stoll(value);
    else if (key == "adjudicate") s.adjudicate = value != "0";
    else if (key == "sprt") {
      s.sprt = true;
      if (std::sscanf(value.c_str(), "%lf,%lf", &s.elo0, &s.elo1) != 2) return std::nullopt;
    } else if (key == "name") {
      for (Competitor& side : sides) side.name = value;
    } else if (key == "option") {
      const std::size_t colon = value.find(':');
      const std::string setting = colon == std::string::npos ? "" : value.substr(colon + 1);
      for (Competitor& side : sides) side.options.emplace_back(value.substr(0, colon), setting);
    } else if (key == "nodes") {
      for (Competitor& side : sides) side.limits.nodes = std::stoull(value);
    } else if (key == "depth") {
      for (Competitor& side : sides) side.limits.depth = std::stoi(value);
    } else if (key == "movetime") {
      for (Competitor& side : sides) side.limits.moveTime = std::stoll(value);
    } else if (key == "tc") {
      std::string clock = value;
      int moves = 0;
      if (const std::size_t slash = clock.find('/'); slash != std::string::npos) {
        moves = std::stoi(clock.substr(0, slash));
        clock = clock.substr(slash + 1);
      }
      double base = 0;
      double increment = 0;
      if (std::sscanf(clock.c_str(), "%lf+%lf", &base, &increment) < 1) return std::nullopt;
      for (Competitor& side : sides) {
        side.limits.movesPerSession = moves;
        side.limits.baseTime = std::int64_t(base * 1000);
        side.limits.increment = std::int64_t(increment * 1000);
      }
    } else {
      return std::nullopt;
    }
  }
  for (const Competitor& side : s.sides) {
    const Limits& limits = side.limits;
    if (!limits.nodes && !limits.depth && !limits.moveTime && !limits.baseTime) return std::nullopt;
  }

  if (openings.empty()) {
    s.openings.emplace_back(StartFen);
  } else {
    std::ifstream file(openings);
    for (std::string line; std::getline(file, line);)
      if (const auto pos = parse_fen(line)) s.openings.push_back(to_fen(*pos));
    if (s.openings.empty()) {
      std::fprintf(stderr, "no positions in %s\n", openings.c_str());
      return std::nullopt;
    }
    std::mt19937 random(seed);
    std::shuffle(s.openings.begin(), s.openings.end(), random);
  }
  return s;
}

}  // namespace

int main(int argc, char** argv) {
  auto settings = parse_arguments(argc, argv);
  if (!settings) {
    std::fputs(Usage, stderr);
    return 2;
  }
  return Match(std::move(*settings)).run();
}
