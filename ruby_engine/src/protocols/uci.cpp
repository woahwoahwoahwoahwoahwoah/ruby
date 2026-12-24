#include "protocols/uci.hpp"

#include <istream>
#include <ostream>
#include <sstream>

#include "chess/movegen.hpp"
#include "chess/notation.hpp"
#include "engine/benchmark.hpp"

namespace ruby {

std::string format_score(Value score) {
  if (std::abs(score) >= ValueMateInMaxPly) {
    const int moves = score > 0 ? (ValueMate - score + 1) / 2 : -(ValueMate + score) / 2;
    return "mate " + std::to_string(moves);
  }
  return "cp " + std::to_string(score);
}

UciSession::UciSession(std::istream& in, std::ostream& out, std::filesystem::path home)
    : in_(in), out_(out), engine_(std::move(home)) {
  engine_.on_info([this](const SearchInfo& info) { report(info); });
  engine_.on_current_move([this](int depth, Move move, int number) {
    send("info depth " + std::to_string(depth) + " currmove " + to_uci(move) + " currmovenumber " +
         std::to_string(number));
  });
}

void UciSession::send(const std::string& text) {
  const std::lock_guard lock(outputMutex_);
  out_ << text << std::endl;
}

void UciSession::run() {
  std::string line;
  while (std::getline(in_, line))
    if (!execute(line)) return;
  engine_.stop();
  engine_.wait();
}

bool UciSession::execute(const std::string& line) {
  std::istringstream args(line);
  std::string command;
  args >> command;

  if (command == "uci") {
    identify();
  } else if (command == "isready") {
    send("readyok");
  } else if (command == "ucinewgame") {
    engine_.stop();
    engine_.new_game();
  } else if (command == "position") {
    engine_.stop();
    position(args);
  } else if (command == "go") {
    engine_.stop();
    go(args);
  } else if (command == "stop") {
    engine_.stop();
    engine_.wait();
  } else if (command == "ponderhit") {
    engine_.ponderhit();
  } else if (command == "setoption") {
    engine_.stop();
    set_option(args);
  } else if (command == "debug") {
    std::string state;
    debug_ = !(args >> state) || state == "on";
  } else if (command == "quit") {
    engine_.stop();
    engine_.wait();
    return false;
  } else if (command == "d") {
    send("Fen: " + to_fen(engine_.position()));
  } else if (command == "eval") {
    send("Static evaluation: " + format_score(engine_.static_evaluation()) + " (side to move)");
  } else if (command == "bench") {
    engine_.stop();
    engine_.wait();
    int depth = 12;
    args >> depth;
    const BenchmarkResult result = run_benchmark(depth);
    send("Nodes searched  : " + std::to_string(result.nodes) +
         "\nTime (ms)       : " + std::to_string(result.timeMs) +
         "\nNodes/second    : " + std::to_string(result.nodes_per_second()));
  } else if (!command.empty() && debug_) {
    send("info string unknown command " + command);
  }
  return true;
}

void UciSession::identify() {
  std::string text = "id name Ruby 1.0\nid author the Ruby developers";
  for (const EngineOption& option : engine_.options()) {
    text += "\noption name " + option.name + " type ";
    switch (option.type) {
      case EngineOption::Type::Check: text += "check default " + option.defaultValue; break;
      case EngineOption::Type::Spin:
        text += "spin default " + option.defaultValue + " min " + std::to_string(option.min) +
                " max " + std::to_string(option.max);
        break;
      case EngineOption::Type::Combo:
        text += "combo default " + option.defaultValue;
        for (const std::string& choice : option.choices) text += " var " + choice;
        break;
      case EngineOption::Type::String:
        text += "string default " + (option.defaultValue.empty() ? "<empty>" : option.defaultValue);
        break;
      case EngineOption::Type::Button: text += "button"; break;
    }
  }
  send(text + "\nuciok");
}

void UciSession::position(std::istream& args) {
  std::string token;
  std::string fen;
  args >> token;
  if (token == "startpos") {
    fen = StartFen;
    args >> token;
  } else if (token == "fen") {
    while (args >> token && token != "moves") fen += token + " ";
  } else {
    return;
  }
  std::vector<std::string> moves;
  while (args >> token) moves.push_back(token);

  std::string error;
  if (!engine_.set_position(fen, moves, &error)) send("info string position rejected: " + error);
}

void UciSession::go(std::istream& args) {
  engine_.wait();
  SearchLimits limits;
  std::string token;
  int perftDepth = 0;
  while (args >> token) {
    if (token == "wtime") {
      args >> limits.time[White];
      limits.clock = true;
    } else if (token == "btime") {
      args >> limits.time[Black];
      limits.clock = true;
    } else if (token == "winc") {
      args >> limits.increment[White];
    } else if (token == "binc") {
      args >> limits.increment[Black];
    } else if (token == "movestogo") {
      args >> limits.movesToGo;
    } else if (token == "depth") {
      args >> limits.depth;
    } else if (token == "nodes") {
      args >> limits.nodes;
    } else if (token == "movetime") {
      args >> limits.moveTime;
    } else if (token == "mate") {
      args >> limits.mate;
    } else if (token == "infinite") {
      limits.infinite = true;
    } else if (token == "ponder") {
      limits.ponder = true;
    } else if (token == "perft") {
      args >> perftDepth;
    } else if (token == "searchmoves") {
      while (args >> token)
        if (const Move move = parse_uci(engine_.position(), token)) limits.searchMoves.push_back(move);
    }
  }

  if (perftDepth > 0) {
    Position pos = engine_.position();
    std::uint64_t total = 0;
    for (const ScoredMove& entry : LegalMoves(pos)) {
      pos.make(entry.move);
      const std::uint64_t nodes = perft(pos, perftDepth - 1);
      pos.unmake(entry.move);
      total += nodes;
      send(to_uci(entry.move) + ": " + std::to_string(nodes));
    }
    send("Nodes searched: " + std::to_string(total));
    return;
  }

  engine_.go(limits, [this](const MoveDecision& decision) {
    if (decision.fromBook) send("info string book move");
    std::string text = "bestmove " + (decision.move ? to_uci(decision.move) : "(none)");
    if (decision.ponder) text += " ponder " + to_uci(decision.ponder);
    send(text);
  });
}

void UciSession::set_option(std::istream& args) {
  std::string token;
  std::string name;
  std::string value;
  args >> token;
  while (args >> token && token != "value") name += (name.empty() ? "" : " ") + token;
  std::getline(args >> std::ws, value);
  while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) value.pop_back();

  std::string message;
  const bool accepted = engine_.set_option(name, value, message);
  if (!message.empty()) send("info string " + message);
  if (accepted && debug_) send("info string " + name + " set to " + value);
}

void UciSession::report(const SearchInfo& info) {
  if (info.pv->empty()) {
    send("info depth 0 score " + format_score(info.score));
    return;
  }
  std::string text = "info depth " + std::to_string(info.depth) + " seldepth " +
                     std::to_string(info.selDepth) + " multipv " + std::to_string(info.multiPv) +
                     " score " + format_score(info.score);
  if (info.bound == Bound::Lower) text += " lowerbound";
  if (info.bound == Bound::Upper) text += " upperbound";
  const std::int64_t elapsed = std::max<std::int64_t>(1, info.timeMs);
  text += " nodes " + std::to_string(info.nodes) + " nps " +
          std::to_string(info.nodes * 1000 / std::uint64_t(elapsed)) + " hashfull " +
          std::to_string(info.hashPermille) + " tbhits " + std::to_string(info.tbHits) + " time " +
          std::to_string(info.timeMs) + " pv";
  for (Move move : *info.pv) text += " " + to_uci(move);
  send(text);
}

}  // namespace ruby
