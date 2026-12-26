#include "player.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <utility>

namespace maia {

namespace {

struct Branch {
  std::vector<Board> game;
  Judgement judgement;
  double probability = 1;
  double reached = 1;
  std::vector<Branch> next;

  void play(const Move& move) {
    Board after = game.back();
    after.play(move);
    game.push_back(after);
    judgement = {};
  }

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

  double expected() const { return judgement.win + judgement.draw / 2; }

  Branch after(const Reply& reply) const {
    Branch branch{.game = game, .probability = reply.probability, .reached = reached * reply.probability};
    branch.play(reply.move);
    return branch;
  }

  void grow() {
    constexpr std::size_t Width = 3;
    constexpr double Enough = 0.8;
    constexpr double Rare = 0.02;
    double known = 0;
    for (const Reply& reply : judgement.replies) {
      const bool rare = next.empty() ? reached < Rare / 4 : known >= Enough || reached * reply.probability < Rare;
      if (rare || next.size() == Width) break;
      next.push_back(after(reply));
      known += reply.probability;
    }
  }
};

struct Choice {
  Reply reply;
  double weight = 0;
  Branch branch;
};

class Thinking {
 public:
  Thinking(Network& network, const Settings& settings, const Limits& limits, bool white)
      : network_(network), settings_(settings), limits_(limits), white_(white) {}

  std::int64_t nodes() const { return nodes_; }

  bool exhausted() const {
    return (limits_.nodes && nodes_ >= limits_.nodes) || (limits_.stopped && limits_.stopped());
  }

  Judgement judge(const Branch& branch) {
    ++nodes_;
    return network_.judge(std::vector{ask(branch)}).front();
  }

  bool judge(const std::vector<Branch*>& branches) {
    constexpr std::size_t Together = 4;
    std::vector<Branch*> open;
    std::copy_if(branches.begin(), branches.end(), std::back_inserter(open),
                 [](Branch* branch) { return branch->judgement.replies.empty() && !branch->decided(); });
    for (std::size_t first = 0; first < open.size(); first += Together) {
      if (exhausted()) return false;
      const std::size_t last = std::min(first + Together, open.size());
      std::vector<Question> questions;
      for (std::size_t i = first; i < last; ++i) questions.push_back(ask(*open[i]));
      std::vector<Judgement> judgements = network_.judge(questions);
      for (std::size_t i = first; i < last; ++i) open[i]->judgement = std::move(judgements[i - first]);
      nodes_ += std::int64_t(questions.size());
    }
    return true;
  }

  int look_ahead(const Branch& root, std::vector<Choice>& choices) {
    constexpr std::size_t Considered = 5;
    constexpr double Familiar = 0.95;
    constexpr double Trust = 0.02;
    std::vector<Branch*> level;
    double known = 0;
    for (Choice& choice : choices) {
      if (level.size() == Considered || (level.size() >= 2 && known >= Familiar)) break;
      choice.branch = root.after(choice.reply);
      level.push_back(&choice.branch);
      known += choice.reply.probability;
    }
    const std::vector<Branch*> considered = level;
    if (!judge(level)) return 0;
    int depth = 1;
    for (; depth < settings_.lookAhead; ++depth) {
      const std::vector<Branch*> parents = std::exchange(level, {});
      for (Branch* parent : parents) {
        parent->grow();
        for (Branch& branch : parent->next) level.push_back(&branch);
      }
      if (judge(level)) continue;
      for (Branch* parent : parents) parent->next.clear();
      break;
    }

    std::vector<double> prospects;
    for (Branch* branch : considered) {
      settle(*branch);
      prospects.push_back(1 - branch->expected());
    }
    const auto [worst, best] = std::minmax_element(prospects.begin(), prospects.end());
    for (std::size_t i = 0; i < choices.size(); ++i)
      choices[i].weight *= std::exp(((i < prospects.size() ? prospects[i] : *worst) - *best) / Trust);
    std::stable_sort(choices.begin(), choices.end(), [](const Choice& a, const Choice& b) { return a.weight > b.weight; });
    return depth;
  }

 private:
  bool ours(const Branch& branch) const { return branch.game.back().white_to_move() == white_; }

  Question ask(const Branch& branch) const {
    const bool own = ours(branch);
    return {.line = {settings_.history ? branch.game.begin() : branch.game.end() - 1, branch.game.end()},
            .rating = own ? settings_.rating : settings_.opponent,
            .opponent = own ? settings_.opponent : settings_.rating};
  }

  void settle(Branch& branch) const {
    if (branch.next.empty()) return;
    for (Branch& reply : branch.next) settle(reply);
    const auto best = std::min_element(branch.next.begin(), branch.next.end(),
                                       [](const Branch& a, const Branch& b) { return a.expected() < b.expected(); });
    double win = 0;
    double loss = 0;
    double known = 0;
    for (auto reply = branch.next.begin(); reply != branch.next.end(); ++reply) {
      if (ours(branch) && reply != best) continue;
      win += reply->probability * reply->judgement.loss;
      loss += reply->probability * reply->judgement.win;
      known += reply->probability;
    }
    branch.judgement.win = win / known;
    branch.judgement.loss = loss / known;
    branch.judgement.draw = 1 - branch.judgement.win - branch.judgement.loss;
  }

  Network& network_;
  const Settings& settings_;
  const Limits& limits_;
  const bool white_;
  std::int64_t nodes_ = 0;
};

}

std::size_t Player::pick(const std::vector<double>& weights, const Settings& settings) {
  if (settings.temperature <= 0) return 0;
  std::vector<double> shares;
  for (const double weight : weights) shares.push_back(std::pow(weight / weights.front(), 1 / settings.temperature));
  const double sum = std::accumulate(shares.begin(), shares.end(), 0.0);
  double reached = shares.front() / sum;
  std::size_t kept = 1;
  while (kept < shares.size() && reached + shares[kept] / sum <= settings.topP) reached += shares[kept++] / sum;
  std::discrete_distribution<std::size_t> choice(shares.begin(), shares.begin() + std::ptrdiff_t(kept));
  return choice(random_);
}

std::optional<Move> Player::choose(Network& network, const std::vector<Board>& game, const Settings& settings,
                                   const Limits& limits, const Publish& publish) {
  if (game.back().legal_moves().empty()) return std::nullopt;

  Thinking thinking(network, settings, limits, game.back().white_to_move());
  const Branch root{.game = game};
  const Judgement now = thinking.judge(root);
  std::vector<Choice> choices;
  for (const Reply& reply : now.replies) choices.push_back({reply, reply.probability});

  Report report;
  if (settings.lookAhead > 0) report.lookAhead = thinking.look_ahead(root, choices);
  std::vector<double> weights;
  for (const Choice& choice : choices) weights.push_back(choice.weight);
  const auto chosen = choices.begin() + std::ptrdiff_t(pick(weights, settings));
  std::rotate(choices.begin(), chosen, chosen + 1);
  choices.erase(choices.begin() + std::min(std::ptrdiff_t(choices.size()), std::ptrdiff_t(std::max(settings.lines, 1))),
                choices.end());

  std::vector<Branch*> branches;
  for (Choice& choice : choices) {
    if (choice.branch.game.empty()) choice.branch = root.after(choice.reply);
    branches.push_back(&choice.branch);
  }
  thinking.judge(branches);
  for (const Choice& choice : choices) {
    const Judgement& after = choice.branch.judgement;
    report.candidates.push_back({.probability = choice.reply.probability,
                                 .win = after.loss,
                                 .draw = after.draw,
                                 .loss = after.win,
                                 .line = {choice.reply.move}});
  }

  for (report.depth = 1;; ++report.depth) {
    report.nodes = thinking.nodes();
    publish(report);
    if (report.depth >= limits.depth || thinking.exhausted()) break;
    bool longer = false;
    for (std::size_t i = 0; i < branches.size(); ++i) {
      if (branches[i]->judgement.replies.empty()) continue;
      const Move next = branches[i]->judgement.replies.front().move;
      branches[i]->play(next);
      report.candidates[i].line.push_back(next);
      longer = true;
    }
    if (!longer) break;
    if (report.depth + 1 < limits.depth) thinking.judge(branches);
  }
  return choices.front().reply.move;
}

}
