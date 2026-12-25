#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "chess/position.hpp"

namespace ruby::syzygy {

enum class Wdl : int { Loss = -2, BlessedLoss = -1, Draw = 0, CursedWin = 1, Win = 2 };

struct RootRanking {
  struct Entry {
    int rank;
    Value score;
  };
  std::vector<Entry> moves;
  bool byDistance = false;
};

class Tablebases {
 public:
  Tablebases();
  ~Tablebases();
  Tablebases(const Tablebases&) = delete;
  Tablebases& operator=(const Tablebases&) = delete;

  int open(const std::string& directories);

  int max_pieces() const { return maxPieces_; }
  bool covers(const Position& pos) const {
    return !pos.castling() && popcount(pos.occupied()) <= maxPieces_;
  }

  std::optional<Wdl> probe_wdl(Position& pos) const;
  std::optional<int> probe_dtz(Position& pos) const;

  std::optional<RootRanking> rank_moves(Position& pos, std::span<const Move> moves,
                                        bool fiftyMoveRule) const;

 private:
  class Library;
  std::unique_ptr<Library> library_;
  int maxPieces_ = 0;
};

}
