#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <thread>

#include "chess/movegen.hpp"
#include "chess/notation.hpp"
#include "protocols/uci.hpp"
#include "positions.hpp"
#include "test.hpp"

using namespace ruby;

namespace {

int count(const std::string& text, const std::string& part) {
  int found = 0;
  for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) ++found;
  return found;
}

bool contains(const std::string& text, const std::string& part) { return count(text, part) > 0; }

std::string run_session(const std::string& commands) {
  std::istringstream in(commands);
  std::ostringstream out;
  UciSession session(in, out);
  session.run();
  return out.str();
}

class LiveSession {
 public:
  LiveSession() : session_(in_, out_) {}
  ~LiveSession() { session_.execute("quit"); }
  void send(const std::string& line) { session_.execute(line); }
  std::string finish() {
    session_.execute("stop");
    return buffer_.text();
  }
  bool wait_for(const std::string& part, int milliseconds) const {
    for (int waited = 0; waited < milliseconds; waited += 5) {
      if (contains(buffer_.text(), part)) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return contains(buffer_.text(), part);
  }

 private:
  class SharedBuffer : public std::streambuf {
   public:
    std::string text() const {
      const std::lock_guard lock(mutex_);
      return text_;
    }

   protected:
    int_type overflow(int_type c) override {
      const std::lock_guard lock(mutex_);
      text_ += char(c);
      return c;
    }

   private:
    mutable std::mutex mutex_;
    std::string text_;
  };

  std::istringstream in_;
  SharedBuffer buffer_;
  std::ostream out_{&buffer_};
  UciSession session_;
};

struct BookRecord {
  Key key;
  std::uint16_t move;
  std::uint16_t weight;
};

struct TemporaryBook {
  explicit TemporaryBook(const std::vector<BookRecord>& records) {
    std::ofstream file(path, std::ios::binary);
    for (const BookRecord& record : records) {
      for (int shift = 56; shift >= 0; shift -= 8) file.put(char(record.key >> shift));
      for (std::uint16_t field : {record.move, record.weight}) {
        file.put(char(field >> 8));
        file.put(char(field & 0xFF));
      }
      for (int i = 0; i < 4; ++i) file.put(0);
    }
  }
  ~TemporaryBook() { std::remove(path); }
  const char* path = "test_book.bin";
};

}

TEST(uci_session_follows_the_protocol) {
  const std::string output = run_session(
      "uci\nisready\nucinewgame\nposition startpos moves e2e4 e7e5\ngo depth 6\nisready\nquit\n");
  CHECK(output.starts_with("id name Ruby"));
  for (const char* option : {"Hash type spin", "Threads type spin", "Ponder type check", "OwnBook type check",
                             "SyzygyPath type string", "Use NNUE type check", "EvalFile type string",
                             "Move Overhead type spin", "MultiPV type spin", "UCI_LimitStrength type check",
                             "UCI_Elo type spin", "Playing Style type combo", "King Attack type spin",
                             "Humanization type combo", "Mistake Frequency type spin", "Tactical Vision type spin"})
    CHECK_IN(contains(output, "option name " + std::string(option)), option);
  CHECK_EQ(count(output, "uciok"), 1);
  CHECK_EQ(count(output, "readyok"), 2);
  CHECK_EQ(count(output, "bestmove "), 1);

  std::istringstream lines(output.substr(output.find("uciok")));
  for (std::string line; std::getline(lines, line);)
    CHECK_IN(line == "uciok" || line == "readyok" || line.starts_with("info ") || line.starts_with("bestmove "),
             line);
}

TEST(uci_go_understands_every_limit) {
  const std::string start = "position fen r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3\n";
  for (const char* go : {"go depth 3", "go nodes 500", "go movetime 60", "go wtime 500 btime 500",
                         "go wtime 500 btime 500 winc 10 binc 10 movestogo 5", "go mate 1 depth 4",
                         "go searchmoves f1b5 depth 4", "go wtime -20 btime 100", "go"}) {
    const std::string output = run_session(start + go + "\n" + (std::string(go) == "go" ? "stop\n" : "") + "quit\n");
    CHECK_EQ_IN(count(output, "bestmove "), 1, go);
  }
  CHECK(contains(run_session(start + "go searchmoves f1b5 depth 4\nquit\n"), "bestmove f1b5"));
  CHECK(contains(run_session("position startpos\ngo perft 3\nquit\n"), "Nodes searched: 8902"));
}

TEST(uci_handles_finished_games_and_bad_input) {
  CHECK(contains(run_session("position fen 7k/5KQ1/8/8/8/8/8/8 b - - 0 1\ngo depth 5\nquit\n"), "mate 0"));
  CHECK(contains(run_session("position fen 7k/5K2/6Q1/8/8/8/8/8 b - - 0 1\ngo depth 5\nquit\n"),
                 "bestmove (none)"));
  const std::string rejected = run_session(
      "position fen nonsense\nposition startpos moves e2e5\nposition startpos moves e2e4\n"
      "setoption name Hash value -5\nsetoption name Hash value abc\nsetoption name Bogus value 1\n"
      "setoption name Ponder value maybe\nsetoption name Playing Style value wild\nfoo bar\n\ngo depth 2\nquit\n");
  CHECK_EQ(count(rejected, "position rejected"), 2);
  CHECK_EQ(count(rejected, "Hash must be between"), 2);
  CHECK(contains(rejected, "unknown option Bogus"));
  CHECK(contains(rejected, "Ponder must be true or false"));
  CHECK(contains(rejected, "Playing Style does not know wild"));
  CHECK_EQ(count(rejected, "bestmove "), 1);
}

TEST(uci_stop_and_ponder_behave) {
  LiveSession session;
  session.send("position startpos");
  session.send("go infinite");
  CHECK(session.wait_for("info depth 3", 3000));
  session.send("d");
  session.send("eval");
  CHECK(session.wait_for("Static evaluation", 0));
  CHECK(!session.wait_for("bestmove", 100));
  CHECK_EQ(count(session.finish(), "bestmove"), 1);

  session.send("position startpos moves e2e4");
  session.send("go ponder wtime 300 btime 300");
  CHECK(!session.wait_for("bestmove e7e5 bestmove", 1));
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
  session.send("isready");
  CHECK(session.wait_for("readyok", 500));
  const auto start = std::chrono::steady_clock::now();
  session.send("ponderhit");
  for (int i = 0; i < 200 && !session.wait_for("bestmove", 5); ++i) {
  }
  session.send("position startpos");
  const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  CHECK_IN(waited < 0.6, std::to_string(waited) + " s");
  CHECK_EQ(count(session.finish(), "bestmove"), 2);

  session.send("go ponder wtime 60000 btime 60000");
  CHECK_EQ(count(session.finish(), "bestmove"), 3);
}

TEST(uci_answers_for_finished_games_only_when_asked) {
  for (const char* go : {"go infinite", "go ponder wtime 1000 btime 1000"}) {
    LiveSession session;
    session.send("position fen 7k/5K2/6Q1/8/8/8/8/8 b - - 0 1");
    session.send(go);
    CHECK_IN(session.wait_for("info depth 0 score cp 0", 2000), go);
    CHECK_IN(!session.wait_for("bestmove", 50), go);
    CHECK_EQ_IN(count(session.finish(), "bestmove (none)"), 1, go);
  }
}

TEST(engine_reports_missing_files_and_carries_on) {
  Engine engine;
  std::string message;
  CHECK(!engine.set_option("EvalFile", "no_such_network.nnue", message));
  CHECK(!message.empty());
  CHECK(!engine.set_option("SyzygyPath", "no_such_directory", message));
  CHECK(engine.set_option("SyzygyPath", "<empty>", message));
  CHECK(engine.set_option("Book File", "no_such_book.bin", message));
  CHECK(!engine.set_option("OwnBook", "true", message));
  CHECK(engine.set_option("hash", "2", message));
  CHECK(engine.set_option("Threads", "2", message));
  MoveRequest request;
  request.limits.depth = 5;
  CHECK(engine.decide(request).move);
}

TEST(engine_decides_moves_for_a_host) {
  Engine engine;
  MoveRequest request;
  request.fen = "r5rk/5p1p/5R2/4B3/8/8/7P/7K w - - 0 1";
  request.limits.depth = 8;
  std::string error;
  MoveDecision decision = engine.decide(request, &error);
  CHECK_EQ(to_uci(decision.move), std::string("f6a6"));
  CHECK_EQ(decision.score, mate_in(5));
  CHECK(decision.nodes > 0 && decision.depth == 8 && decision.pv.size() == 5);

  request.allowedMoves = {"h2h3"};
  decision = engine.decide(request, &error);
  CHECK_EQ(to_uci(decision.move), std::string("h2h3"));

  request.allowedMoves = {"a1a8"};
  CHECK(!engine.decide(request, &error).move);
  CHECK(contains(error, "a1a8"));

  request = {.fen = "7k/5KQ1/8/8/8/8/8/8 b - - 0 1"};
  decision = engine.decide(request, &error);
  CHECK(!decision.move && decision.score == mated_in(0));
  request = {.fen = "8/8/8/8/8/8/8/8 w - - 0 1"};
  CHECK(!engine.decide(request, &error).move);
}

TEST(engine_plays_differently_with_every_trait_and_habit) {
  using Options = std::vector<std::pair<std::string, std::string>>;
  std::vector<std::string> fens;
  std::mt19937 random(3);
  test::visit_random_positions(6, 60, [&](const Position& pos) {
    if (random() % 8 == 0 && LegalMoves(pos).size() > 3) fens.push_back(to_fen(pos));
  });
  const auto play = [&](const Options& options) {
    Engine engine;
    std::string message;
    CHECK(engine.set_option("Hash", "2", message));
    CHECK(engine.set_option("Personality Seed", "11", message));
    for (const auto& [name, value] : options) CHECK_IN(engine.set_option(name, value, message), name + ": " + message);
    std::vector<std::string> answers;
    for (const std::string& fen : fens) {
      engine.new_game();
      MoveRequest request{.fen = fen};
      request.limits.nodes = 1500;
      const MoveDecision decision = engine.decide(request);
      answers.push_back(to_uci(decision.move) + " " + std::to_string(decision.nodes));
    }
    return answers;
  };
  const auto plain = play({});
  CHECK(play({}) == plain);
  for (const Trait& trait : Traits) CHECK_IN(play({{std::string(trait.name), "60"}}) != plain, trait.name);
  for (std::size_t style = 1; style < StyleNames.size(); ++style)
    CHECK_IN(play({{"Playing Style", std::string(StyleNames[style])}}) != plain, StyleNames[style]);

  const Options person{{"UCI_LimitStrength", "true"}, {"UCI_Elo", "1500"}, {"Humanization", "Strong"}};
  const auto usual = play(person);
  CHECK(play(person) == usual);
  for (const Habit& habit : Habits) {
    const auto by = [&](int change) {
      Options other = person;
      other.emplace_back(habit.name, std::to_string(change));
      return play(other);
    };
    CHECK_IN(by(-habit.most / 2) != usual || by(habit.most / 2) != usual, habit.name);
  }
}

TEST(book_keys_match_the_published_ones) {
  const std::pair<const char*, Key> samples[] = {
      {"", 0x463B96181691FC9CULL},
      {"e2e4", 0x823C9B50FD114196ULL},
      {"e2e4 d7d5", 0x0756B94461C50FB0ULL},
      {"e2e4 d7d5 e4e5", 0x662FAFB965DB29D4ULL},
      {"e2e4 d7d5 e4e5 f7f5", 0x22A48B5A8E47FF78ULL},
      {"e2e4 d7d5 e4e5 f7f5 e1e2", 0x652A607CA3F242C1ULL},
      {"e2e4 d7d5 e4e5 f7f5 e1e2 e8f7", 0x00FDD303C946BDD9ULL},
      {"a2a4 b7b5 h2h4 b5b4 c2c4", 0x3C8123EA7B067637ULL},
      {"a2a4 b7b5 h2h4 b5b4 c2c4 b4c3 a1a3", 0x5C3F9B829B279560ULL},
  };
  for (const auto& [moves, key] : samples) {
    Position pos;
    std::istringstream list(moves);
    for (std::string text; list >> text;) pos.make(parse_uci(pos, text));
    CHECK_IN(OpeningBook::key(pos) == key, moves);
  }
}

TEST(book_moves_are_legal_and_weighted) {
  Position start;
  Position castle = test::position("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
  const auto code = [](const Position& pos, const char* text) { return OpeningBook::encode(parse_uci(pos, text)); };
  std::vector<BookRecord> records{
      {OpeningBook::key(start), code(start, "e2e4"), 60}, {OpeningBook::key(start), code(start, "d2d4"), 30},
      {OpeningBook::key(start), code(start, "a2a3"), 0},  {OpeningBook::key(start), 0x0FFF, 500},
      {OpeningBook::key(castle), code(castle, "e1g1"), 1},
  };
  std::stable_sort(records.begin(), records.end(),
                   [](const BookRecord& a, const BookRecord& b) { return a.key < b.key; });
  const TemporaryBook file(records);

  OpeningBook book;
  std::string error;
  CHECK(book.open(file.path, error));
  CHECK_EQ(int(book.entry_count()), 5);
  const auto moves = book.moves(start);
  CHECK_EQ(int(moves.size()), 2);
  CHECK(!moves.empty() && to_uci(moves[0].move) == "e2e4");
  CHECK_EQ(to_uci(book.choose(castle, 0)), std::string("e1g1"));
  CHECK(!book.choose(test::position("4k3/8/8/8/8/8/8/4K3 w - - 0 1"), 100));

  book.seed(5);
  int chosen[3] = {};
  for (int i = 0; i < 3000; ++i) {
    CHECK_EQ(to_uci(book.choose(start, 0)), std::string("e2e4"));
    const std::string text = to_uci(book.choose(start, 100));
    ++chosen[text == "e2e4" ? 0 : text == "d2d4" ? 1 : 2];
  }
  CHECK_IN(chosen[0] > 1850 && chosen[0] < 2150, std::to_string(chosen[0]));
  CHECK_EQ(chosen[2], 0);
}
