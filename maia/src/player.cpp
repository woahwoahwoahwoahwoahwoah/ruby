#include "player.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace maia {

namespace {

// A line as far as it has been followed, and what the network expects of the position it has reached.
struct Branch {
  std::vector<Board> game;
  Judgement judgement;

  void play(const Move& move) {
    Board next = game.back();
    next.play(move);
    game.push_back(next);
    judgement = {};
  }

  // Whether the rules end the game here. The network is only asked about positions that are played on.
  bool decided() {
    const Board& board = game.back();
    const bool stuck = board.legal_moves().empty();
    if (stuck && board.in_check())
      judgement = {.loss = 1};
    else if (stuck || board.dead() || std::count(game.begin(), game.end(), board) >= 3)
      judgement = {.draw = 1};
    else
      return false;
    return true;
  }
};

}  // namespace

// Draws the move to play and puts it first. The replies arrive with the likeliest first.
void Player::pick(std::vector<Reply>& replies, const Settings& settings) {
  if (settings.temperature <= 0) return;
  std::vector<double> shares;
  for (const Reply& reply : replies)
    shares.push_back(std::pow(reply.probability / replies.front().probability, 1 / settings.temperature));
  const double sum = std::accumulate(shares.begin(), shares.end(), 0.0);
  double reached = shares.front() / sum;
  std::size_t kept = 1;
  while (kept < shares.size() && reached + shares[kept] / sum <= settings.topP) reached += shares[kept++] / sum;
  std::discrete_distribution<std::ptrdiff_t> choice(shares.begin(), shares.begin() + std::ptrdiff_t(kept));
  const auto chosen = replies.begin() + choice(random_);
  std::rotate(replies.begin(), chosen, chosen + 1);
}

std::optional<Move> Player::choose(Network& network, const std::vector<Board>& game, const Settings& settings,
                                   const Limits& limits, const Publish& publish) {
  if (game.back().legal_moves().empty()) return std::nullopt;

  const bool white = game.back().white_to_move();
  Report report;
  const auto exhausted = [&] {
    return (limits.nodes && report.nodes >= limits.nodes) || (limits.stopped && limits.stopped());
  };
  const auto ask = [&](const Branch& branch) {
    const bool ours = branch.game.back().white_to_move() == white;
    return Question{.line = {settings.history ? branch.game.begin() : branch.game.end() - 1, branch.game.end()},
                    .rating = ours ? settings.rating : settings.opponent,
                    .opponent = ours ? settings.opponent : settings.rating};
  };
  const auto judge = [&](std::vector<Branch>& branches) {
    std::vector<Branch*> open;
    std::vector<Question> questions;
    for (Branch& branch : branches) {
      if (branch.decided()) continue;
      questions.push_back(ask(branch));
      open.push_back(&branch);
    }
    std::vector<Judgement> judgements = network.judge(questions);
    for (std::size_t i = 0; i < open.size(); ++i) open[i]->judgement = std::move(judgements[i]);
    report.nodes += std::int64_t(questions.size());
  };

  std::vector<Reply> replies = network.judge(std::vector{ask({.game = game})}).front().replies;
  report.nodes = 1;
  pick(replies, settings);

  std::vector<Branch> branches(std::min(replies.size(), std::size_t(std::max(settings.lines, 1))), {.game = game});
  for (std::size_t i = 0; i < branches.size(); ++i) {
    branches[i].play(replies[i].move);
    report.candidates.push_back({.probability = replies[i].probability, .line = {replies[i].move}});
  }
  if (!exhausted()) judge(branches);
  for (std::size_t i = 0; i < branches.size(); ++i) {
    // These are the opponent's chances.
    const Judgement& after = branches[i].judgement;
    report.candidates[i].win = after.loss;
    report.candidates[i].draw = after.draw;
    report.candidates[i].loss = after.win;
  }

  // The lines go on with the moves people are likeliest to play, one half-move at a time.
  for (report.depth = 1;; ++report.depth) {
    publish(report);
    if (report.depth >= limits.depth || exhausted()) break;
    bool longer = false;
    for (std::size_t i = 0; i < branches.size(); ++i) {
      if (branches[i].judgement.replies.empty()) continue;
      const Move next = branches[i].judgement.replies.front().move;
      branches[i].play(next);
      report.candidates[i].line.push_back(next);
      longer = true;
    }
    if (!longer) break;
    if (report.depth + 1 < limits.depth) judge(branches);
  }
  return replies.front().move;
}

}  // namespace maia
