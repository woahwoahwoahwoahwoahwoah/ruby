#pragma once

#include <cstdint>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "chess/position.hpp"

namespace ruby {

struct BookMove {
  Move move;
  int weight;
};

// Opening book in the Polyglot format, read from disk on demand.
class OpeningBook {
 public:
  bool open(const std::string& path, std::string& error);
  void close();
  bool is_open() const { return entries_ > 0; }
  std::uint64_t entry_count() const { return entries_; }

  // Legal moves with a positive weight, heaviest first.
  std::vector<BookMove> moves(const Position& pos);

  // Variety 0 always plays the heaviest move, 100 plays in proportion to the weights, and values
  // between favour heavier moves accordingly. Returns Move::none() when the book has no move.
  Move choose(const Position& pos, int variety);
  void seed(std::uint64_t value) { random_.seed(value); }

  static Key key(const Position& pos);
  static std::uint16_t encode(Move m);

 private:
  struct Record {
    Key key;
    std::uint16_t move;
    std::uint16_t weight;
  };
  Record read(std::uint64_t index);

  std::ifstream file_;
  std::uint64_t entries_ = 0;
  std::mt19937_64 random_{std::random_device{}()};
};

}  // namespace ruby
