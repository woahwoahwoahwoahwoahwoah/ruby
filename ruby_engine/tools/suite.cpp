#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "chess/fen.hpp"
#include "chess/notation.hpp"
#include "engine/search.hpp"
#include "protocols/uci.hpp"

using namespace ruby;

namespace {

struct Problem {
  std::string id;
  Position position;
  std::vector<Move> best;
  std::vector<Move> avoid;
};

std::string operand(const std::string& line, const std::string& code) {
  const std::size_t start = line.find(" " + code + " ");
  if (start == std::string::npos) return "";
  const std::size_t begin = start + code.size() + 2;
  return line.substr(begin, line.find(';', begin) - begin);
}

std::vector<Move> parse_moves(const Position& pos, const std::string& text, bool& valid) {
  std::vector<Move> moves;
  std::istringstream words(text);
  for (std::string word; words >> word;) {
    Move move = parse_san(pos, word);
    if (!move) move = parse_uci(pos, word);
    if (move)
      moves.push_back(move);
    else
      valid = false;
  }
  return moves;
}

std::vector<Problem> load(const std::string& path) {
  std::vector<Problem> problems;
  std::ifstream file(path);
  std::string line;
  while (std::getline(file, line)) {
    std::istringstream fields(line);
    std::string board, side, castling, ep;
    if (!(fields >> board >> side >> castling >> ep)) continue;
    const auto pos = parse_fen(board + " " + side + " " + castling + " " + ep);
    std::string id = operand(line, "id");
    std::erase(id, '"');
    bool valid = pos.has_value();
    Problem problem;
    if (pos) {
      problem.id = id.empty() ? "line " + std::to_string(problems.size() + 1) : id;
      problem.position = *pos;
      problem.best = parse_moves(*pos, operand(line, "bm"), valid);
      problem.avoid = parse_moves(*pos, operand(line, "am"), valid);
      valid &= !problem.best.empty() || !problem.avoid.empty();
    }
    if (valid)
      problems.push_back(std::move(problem));
    else
      std::fprintf(stderr, "skipped invalid entry: %s\n", line.c_str());
  }
  return problems;
}

bool is_solved(const Problem& problem, Move move) {
  const auto contains = [move](const std::vector<Move>& moves) {
    return std::find(moves.begin(), moves.end(), move) != moves.end();
  };
  return (problem.best.empty() || contains(problem.best)) && !contains(problem.avoid);
}

}  // namespace

int main(int argc, char** argv) {
  const std::string mode = argc > 3 ? argv[2] : "";
  const long long value = argc > 3 ? std::atoll(argv[3]) : 0;
  if (value <= 0 || (mode != "movetime" && mode != "nodes" && mode != "depth")) {
    std::printf("usage: ruby_suite <file.epd> <movetime|nodes|depth> <value> [parallel] [verbose]\n");
    return 2;
  }
  const std::vector<Problem> problems = load(argv[1]);
  if (problems.empty()) {
    std::fprintf(stderr, "no problems in %s\n", argv[1]);
    return 1;
  }
  const int parallel = argc > 4 ? std::max(1, std::atoi(argv[4])) : 1;
  const bool verbose = argc > 5;

  std::atomic<std::size_t> next{0};
  std::atomic<int> solved{0};
  std::atomic<std::uint64_t> nodes{0};
  std::mutex output;
  const auto solve = [&] {
    Search search(32, 1);
    search.settings.moveOverhead = 0;
    for (std::size_t i; (i = next++) < problems.size();) {
      const Problem& problem = problems[i];
      SearchLimits limits;
      if (mode == "movetime") limits.moveTime = value;
      if (mode == "nodes") limits.nodes = std::uint64_t(value);
      if (mode == "depth") limits.depth = int(value);
      search.clear();
      const SearchResult result = search.run(problem.position, limits);
      const bool correct = is_solved(problem, result.best);
      solved += correct;
      nodes += result.nodes;
      if (correct && !verbose) continue;
      const std::lock_guard lock(output);
      std::string expected;
      for (Move m : problem.best) expected += " " + to_san(problem.position, m);
      std::printf("%-7s %-20s played %-7s expected%-12s depth %2d  %s\n", correct ? "solved" : "missed",
                  problem.id.c_str(), to_san(problem.position, result.best).c_str(), expected.c_str(),
                  result.depth, format_score(result.score).c_str());
    }
  };
  std::vector<std::thread> pool;
  for (int i = 1; i < parallel; ++i) pool.emplace_back(solve);
  solve();
  for (std::thread& thread : pool) thread.join();
  std::printf("%s: %d of %zu solved, %llu nodes\n", argv[1], solved.load(), problems.size(),
              (unsigned long long)nodes.load());
  return 0;
}
