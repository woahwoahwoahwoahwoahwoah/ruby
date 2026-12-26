#include "engine/engine.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <limits>

#include "chess/notation.hpp"

namespace ruby {

namespace {

bool same_name(std::string_view a, std::string_view b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) {
    return std::tolower(x) == std::tolower(y);
  });
}

}

Engine::Engine(std::filesystem::path home) : home_(std::move(home)) { register_options(); }

Engine::~Engine() {
  stop();
  wait();
}

void Engine::register_options() {
  using Type = EngineOption::Type;
  const auto spin = [this](std::string name, int value, int min, int max, auto apply) {
    options_.push_back({std::move(name), Type::Spin, std::to_string(value), min, max,
                        [apply](const std::string& text, std::string& message) {
                          return apply(std::stoi(text), message);
                        }});
  };
  const auto check = [this](std::string name, bool value, auto apply) {
    options_.push_back({std::move(name), Type::Check, value ? "true" : "false", 0, 0,
                        [apply](const std::string& text, std::string& message) {
                          return apply(text == "true", message);
                        }});
  };
  const auto choice = [this](std::string name, int value, std::vector<std::string> choices, auto apply) {
    options_.push_back({std::move(name), Type::Combo, choices[std::size_t(value)], 0, 0,
                        [apply, choices](const std::string& text, std::string& message) {
                          const auto found = std::find(choices.begin(), choices.end(), text);
                          return apply(int(found - choices.begin()), message);
                        },
                        choices});
  };
  const auto text = [this](std::string name, std::string value, auto apply) {
    options_.push_back({std::move(name), Type::String, std::move(value), 0, 0, apply});
  };

  spin("Hash", DefaultHash, 1, 65536, [this](int value, std::string& message) {
    if (search_.set_hash(std::size_t(value))) return true;
    message = "not enough memory for a " + std::to_string(value) + " MB hash table";
    return false;
  });
  spin("Threads", 1, 1, 256, [this](int value, std::string& message) {
    if (search_.set_threads(value)) return true;
    message = "not enough memory for " + std::to_string(value) + " threads";
    return false;
  });
  spin("MultiPV", 1, 1, 218, [this](int value, std::string&) {
    search_.settings.multiPv = value;
    return true;
  });
  spin("Move Overhead", int(search_.settings.moveOverhead), 0, 5000, [this](int value, std::string&) {
    search_.settings.moveOverhead = value;
    return true;
  });
  check("Ponder", false, [this](bool value, std::string&) {
    search_.settings.ponder = value;
    return true;
  });
  check("Use NNUE", network_ != nullptr, [this](bool value, std::string& message) {
    if (value && !network_) message = "no network is loaded, using the handcrafted evaluation";
    useNetwork_ = value;
    search_.set_network(value ? network_ : nullptr);
    search_.clear();
    return true;
  });
  text("EvalFile", "<embedded>", [this](const std::string& path, std::string& message) {
    return load_network(path, message);
  });
  check("OwnBook", useBook_, [this](bool value, std::string& message) {
    useBook_ = value;
    return !value || open_book(message);
  });
  text("Book File", bookPath_, [this](const std::string& path, std::string& message) {
    bookPath_ = path;
    return !useBook_ || open_book(message);
  });
  spin("Book Depth", bookDepth_, 1, 100, [this](int value, std::string&) {
    bookDepth_ = value;
    return true;
  });
  spin("Book Variety", bookVariety_, 0, 100, [this](int value, std::string&) {
    bookVariety_ = value;
    return true;
  });
  const auto limit_strength = [this] { search_.settings.rating = limitStrength_ ? rating_ : 0; };
  check("UCI_LimitStrength", limitStrength_, [this, limit_strength](bool value, std::string&) {
    limitStrength_ = value;
    limit_strength();
    return true;
  });
  spin("UCI_Elo", rating_, LowestRating, HighestRating, [this, limit_strength](int value, std::string&) {
    rating_ = value;
    limit_strength();
    return true;
  });

  const auto characterise = [this] {
    search_.settings.personality = adjusted(personality_of(style_), traitChanges_);
    search_.settings.humanization = adjusted(humanization_of(humanness_), habitChanges_);
    return true;
  };
  choice("Playing Style", int(style_), {StyleNames.begin(), StyleNames.end()},
         [this, characterise](int value, std::string&) {
           style_ = Style(value);
           return characterise();
         });
  for (std::size_t i = 0; i < Traits.size(); ++i)
    spin(std::string(Traits[i].name), 0, -200, 200, [this, characterise, i](int value, std::string&) {
      traitChanges_[i] = value;
      return characterise();
    });
  choice("Humanization", int(humanness_), {HumannessNames.begin(), HumannessNames.end()},
         [this, characterise](int value, std::string&) {
           humanness_ = Humanness(value);
           return characterise();
         });
  for (std::size_t i = 0; i < Habits.size(); ++i)
    spin(std::string(Habits[i].name), 0, -Habits[i].most, Habits[i].most,
         [this, characterise, i](int value, std::string&) {
           habitChanges_[i] = value;
           return characterise();
         });
  spin("Personality Seed", 0, 0, std::numeric_limits<int>::max(), [this](int value, std::string&) {
    search_.seed(std::uint64_t(value));
    return true;
  });
  for (const LapseSetting& setting : LapseSettings)
    spin(std::string(setting.name), search_.settings.lapses.*setting.value, setting.least, setting.most,
         [this, setting](int value, std::string&) {
           search_.settings.lapses.*setting.value = value;
           return true;
         });

  spin("Tactical Vision", search_.settings.tacticalVision, 0, 50, [this](int value, std::string&) {
    search_.settings.tacticalVision = value;
    return true;
  });
  text("SyzygyPath", "<empty>", [this](const std::string& path, std::string& message) {
    return open_tablebases(path, message);
  });
  spin("SyzygyProbeDepth", search_.settings.tablebaseDepth, 1, 100, [this](int value, std::string&) {
    search_.settings.tablebaseDepth = value;
    return true;
  });
  spin("SyzygyProbeLimit", search_.settings.tablebasePieces, 0, 7, [this](int value, std::string&) {
    search_.settings.tablebasePieces = value;
    return true;
  });
  check("Syzygy50MoveRule", search_.settings.tablebaseFiftyMoveRule, [this](bool value, std::string&) {
    search_.settings.tablebaseFiftyMoveRule = value;
    search_.clear();
    return true;
  });
  options_.push_back({"Clear Hash", Type::Button, "", 0, 0, [this](const std::string&, std::string&) {
                        search_.clear();
                        return true;
                      }});
}

std::string Engine::locate(const std::string& file) const {
  std::error_code ignored;
  if (home_.empty() || std::filesystem::exists(file, ignored)) return file;
  const std::filesystem::path beside = home_ / file;
  return std::filesystem::exists(beside, ignored) ? beside.string() : file;
}

bool Engine::load_network(const std::string& path, std::string& message) {
  std::shared_ptr<const Network> network = Network::embedded();
  if (!path.empty() && path != "<embedded>") network = Network::load(locate(path), message);
  if (!network) {
    message = "network not changed: " + (message.empty() ? "none is built in" : message);
    return false;
  }
  network_ = std::move(network);
  message = "network loaded: " + std::to_string(network_->hidden()) + " hidden units";
  if (!network_->shape().description.empty()) message += ", " + network_->shape().description;
  if (useNetwork_) search_.set_network(network_);
  search_.clear();
  return true;
}

bool Engine::open_book(std::string& message) {
  if (!book_.open(locate(bookPath_), message)) return false;
  message = "book " + bookPath_ + " with " + std::to_string(book_.entry_count()) + " entries";
  return true;
}

bool Engine::open_tablebases(const std::string& path, std::string& message) {
  const bool wanted = !path.empty() && path != "<empty>";
  const int found = search_.open_tablebases(wanted ? path : "");
  search_.clear();
  if (!wanted) return true;
  message = found ? std::to_string(found) + " tablebases with up to " +
                        std::to_string(search_.tablebases().max_pieces()) + " pieces"
                  : "no tablebases found in " + path;
  return found > 0;
}

bool Engine::set_option(std::string_view name, const std::string& value, std::string& message) {
  wait();
  const auto option = std::find_if(options_.begin(), options_.end(), [&](const EngineOption& entry) {
    return same_name(entry.name, name);
  });
  if (option == options_.end()) {
    message = "unknown option " + std::string(name);
    return false;
  }
  if (option->type == EngineOption::Type::Spin) {
    int number = 0;
    const auto [end, code] = std::from_chars(value.data(), value.data() + value.size(), number);
    if (code != std::errc() || end != value.data() + value.size() || number < option->min ||
        number > option->max) {
      message = option->name + " must be between " + std::to_string(option->min) + " and " +
                std::to_string(option->max);
      return false;
    }
  }
  if (option->type == EngineOption::Type::Check && value != "true" && value != "false") {
    message = option->name + " must be true or false";
    return false;
  }
  if (option->type == EngineOption::Type::Combo) {
    const auto chosen = std::find_if(option->choices.begin(), option->choices.end(),
                                     [&](const std::string& entry) { return same_name(entry, value); });
    if (chosen != option->choices.end()) return option->apply(*chosen, message);
    message = option->name + " does not know " + value;
    return false;
  }
  return option->apply(value, message);
}

bool Engine::set_position(std::string_view fen, const std::vector<std::string>& moves,
                          std::string* error) {
  wait();
  auto parsed = parse_fen(fen, error);
  if (!parsed) return false;
  Flow flow;
  for (const std::string& text : moves) {
    const Move move = parse_uci(*parsed, text);
    if (!move) {
      if (error) *error = "illegal move " + text;
      return false;
    }
    flow.follow(*parsed, move);
    parsed->make(move);
    parsed->trim_history();
  }
  position_ = *parsed;
  flow_ = flow;
  return true;
}

void Engine::new_game() {
  wait();
  search_.clear();
}

MoveDecision Engine::choose(const SearchLimits& limits) {
  MoveDecision decision;
  const Lapse lapse = search_.lapse(position_, limits, flow_);
  const bool mayUseBook = useBook_ && lapse.kind() == Lapse::None && !limits.infinite && !limits.ponder &&
                          limits.searchMoves.empty() && position_.fullmove() <= bookDepth_;
  if (mayUseBook) decision.move = book_.choose(position_, bookVariety_);
  if (decision.move) {
    decision.fromBook = true;
    decision.pv = {decision.move};
    return decision;
  }
  const SearchResult result = search_.run(position_, limits, lapse);
  decision.move = result.best;
  decision.ponder = result.ponder;
  decision.score = result.score;
  decision.depth = result.depth;
  decision.selDepth = result.selDepth;
  decision.nodes = result.nodes;
  decision.nodesPerSecond =
      result.nodes * 1000 / std::uint64_t(std::max<std::int64_t>(1, result.timeMs));
  decision.tbHits = result.tbHits;
  decision.timeMs = result.timeMs;
  decision.pv = result.pv;
  return decision;
}

MoveDecision Engine::decide(const MoveRequest& request, std::string* error) {
  if (!set_position(request.fen, request.moves, error)) return {};
  SearchLimits limits = request.limits;
  limits.start = Clock::now();
  for (const std::string& text : request.allowedMoves) {
    const Move move = parse_uci(position_, text);
    if (!move) {
      if (error) *error = "illegal move restriction " + text;
      return {};
    }
    limits.searchMoves.push_back(move);
  }
  search_.prepare(limits);
  return choose(limits);
}

void Engine::go(const SearchLimits& limits, DecisionHandler onDecision) {
  wait();
  search_.prepare(limits);
  worker_ = std::thread([this, limits, handler = std::move(onDecision)] { handler(choose(limits)); });
}

void Engine::stop() { search_.stop(); }

void Engine::ponderhit() { search_.ponderhit(); }

void Engine::wait() {
  if (worker_.joinable()) worker_.join();
  search_.wait();
}

Value Engine::static_evaluation() const { return search_.static_evaluation(position_); }

}
