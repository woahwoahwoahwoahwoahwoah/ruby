#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "chess/position.hpp"

namespace ruby::syzygy {

// Results for the side to move. Cursed wins and blessed losses are draws under the 50-move rule.
enum class Wdl : int { Loss = -2, BlessedLoss = -1, Draw = 0, CursedWin = 1, Win = 2 };

struct RootRanking {
  struct Entry {
    int rank;
    Value score;
  };
  std::vector<Entry> moves;
  // False when the distance tables were missing and only results could be compared.
  bool byDistance = false;
};

// Reads Syzygy endgame tables (.rtbw and .rtbz). Files are mapped into memory when first needed
// and probing is safe from several threads, each with its own position.
class Tablebases {
 public:
  Tablebases();
  ~Tablebases();
  Tablebases(const Tablebases&) = delete;
  Tablebases& operator=(const Tablebases&) = delete;

  // Searches directories separated by ';' on Windows and ':' elsewhere. Returns the number of
  // result tables found; an empty path simply closes everything.
  int open(const std::string& directories);

  int max_pieces() const { return maxPieces_; }
  bool covers(const Position& pos) const {
    return !pos.castling() && popcount(pos.occupied()) <= maxPieces_;
  }

  // Both are empty when a needed table is missing. The position is restored before returning.
  std::optional<Wdl> probe_wdl(Position& pos) const;
  // Plies to the next capture or pawn move under best play, signed for the side to move; values
  // beyond +-100 are draws under the 50-move rule. May be one ply off, as the format allows.
  std::optional<int> probe_dtz(Position& pos) const;

  // Ranks legal moves so that only equally good ones share the highest rank.
  std::optional<RootRanking> rank_moves(Position& pos, std::span<const Move> moves,
                                        bool fiftyMoveRule) const;

 private:
  class Library;
  std::unique_ptr<Library> library_;
  int maxPieces_ = 0;
};

}  // namespace ruby::syzygy
