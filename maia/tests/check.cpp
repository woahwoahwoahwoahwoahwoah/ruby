#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#include "board.hpp"
#include "network.hpp"
#include "player.hpp"

namespace {

int failures = 0;

void check(bool passed, const std::string& what) {
  if (passed) return;
  ++failures;
  std::cout << "FAILED " << what << '\n';
}

std::uint64_t count_moves(const maia::Board& board, int depth) {
  const std::vector<maia::Move> moves = board.legal_moves();
  if (depth == 1) return moves.size();
  std::uint64_t count = 0;
  for (const maia::Move& move : moves) {
    maia::Board next = board;
    next.play(move);
    count += count_moves(next, depth - 1);
  }
  return count;
}

void check_rules() {
  const struct {
    const char* fen;
    int depth;
    std::uint64_t count;
  } cases[] = {
      {maia::Board::Start, 4, 197281},
      {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 3, 97862},
      {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
      {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333},
      {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487},
      {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 3, 89890},
  };
  for (const auto& test : cases) {
    const auto board = maia::Board::from_fen(test.fen);
    check(board && count_moves(*board, test.depth) == test.count, std::string("move count of ") + test.fen);
  }
  for (const char* fen : {"", "8/8/8/8/8/8/8/8 w - - 0 1", "k7/8/8/8/8/8/8/K6 w - - 0 1", "4k3/8/8/8/8/8/8/4K2r b - - 0 1"})
    check(!maia::Board::from_fen(fen), std::string("refusal of \"") + fen + '"');
}

void check_answers(maia::Network& network, const std::string& file) {
  std::ifstream in(file);
  std::vector<maia::Board> line;
  maia::Question question;
  double expected[3]{};
  double worst = 0;
  int count = 0;
  for (std::string text; std::getline(in, text);) {
    std::istringstream words(text);
    std::string word, fen;
    words >> word;
    if (word == "position") {
      words >> word;
      for (int i = 0; word == "fen" && i < 6; ++i) {
        std::string field;
        words >> field;
        fen += field + ' ';
      }
      line = {*maia::Board::from_fen(fen.empty() ? maia::Board::Start : fen)};
      words >> word;
      while (words >> word) {
        maia::Board next = line.back();
        next.play(*next.find_move(word));
        line.push_back(next);
      }
    } else if (word == "rating") {
      int history = 0;
      words >> question.rating >> question.opponent >> word >> history >> word >> expected[0] >> expected[1] >> expected[2];
      question.line = history ? line : std::vector<maia::Board>{line.back()};
    } else {
      std::map<std::string, double> probabilities;
      while (words >> word) probabilities[word.substr(0, word.find(':'))] = std::stod(word.substr(word.find(':') + 1));
      const maia::Judgement judgement = network.judge({&question, 1}).front();
      check(judgement.replies.size() == probabilities.size(), "number of moves in " + file);
      for (const maia::Reply& reply : judgement.replies)
        worst = std::max(worst, std::abs(reply.probability - probabilities[maia::to_string(reply.move)]));
      worst = std::max({worst, std::abs(judgement.win - expected[0]), std::abs(judgement.draw - expected[1]),
                        std::abs(judgement.loss - expected[2])});
      ++count;
    }
  }
  std::cout << file << ": " << count << " answers, largest difference " << worst << '\n';
  check(count > 0 && worst < 1e-4, "answers in " + file);
}

void check_look_ahead(maia::Network& network, const std::string& model) {
  const auto trap = maia::Board::from_fen("rn1qkbnr/ppp2ppp/3p4/4p3/2B1P1b1/2N2N2/PPPP1PPP/R1BQK2R w KQkq - 0 5");
  const auto expect = [&](int wanted, std::int64_t nodes, const std::string& move, int reached) {
    maia::Report last;
    const auto chosen = maia::Player().choose(
        network, {*trap}, {.rating = 2000, .opponent = 2000, .lookAhead = wanted, .lines = 3}, {.depth = 1, .nodes = nodes},
        [&](const maia::Report& report) { last = report; });
    check(chosen && maia::to_string(*chosen) == move && last.lookAhead == reached && last.candidates.size() == 3 &&
              last.candidates.front().line.front() == *chosen,
          move + " when looking ahead " + std::to_string(wanted) + " with " + model);
  };
  expect(0, 0, "h2h3", 0);
  expect(1, 0, "f3e5", 1);
  expect(2, 0, "f3e5", 2);
  expect(2, 1, "h2h3", 0);
  expect(3, 6, "f3e5", 1);
}

}

int main(int argc, char** argv) {
  check_rules();
  for (int i = 2; i < argc; ++i) {
    const std::filesystem::path answers = argv[i];
    const std::filesystem::path model = std::filesystem::path(argv[1]) / (answers.stem().string() + ".pt");
    try {
      maia::Network processor(model, 2);
      check_answers(processor, answers.string());
      check_look_ahead(processor, model.stem().string());
      if (const auto card = maia::Network::graphics_card(true)) {
        maia::Network graphics(model, 2, card);
        check_answers(graphics, answers.string());
      }
    } catch (const std::exception& error) {
      check(false, answers.string() + ": " + error.what());
    }
  }
  std::cout << (failures ? "failures: " + std::to_string(failures) : "all checks passed") << '\n';
  return failures ? 1 : 0;
}
