#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "chess/position.hpp"
#include "neural/network.hpp"

namespace ruby {

// Evaluates the positions of one search thread, updating hidden-layer sums from the pieces that
// moved. Sums are brought up to date only when a position is evaluated.
class NetworkEvaluator {
 public:
  void set_network(std::shared_ptr<const Network> network);
  const Network* network() const { return network_.get(); }

  // Call whenever a different position is placed at the given distance from the root.
  void position_changed(int ply) { valid_[std::size_t(ply)] = {false, false}; }

  // Centipawns from the side to move. The states of the plies back to the root must be available.
  Value evaluate(const Position& pos, int ply);

 private:
  static constexpr int Plies = MaxPly + 8;

  // Remembers the last sums built for an orientation, so a rebuild only applies the differences.
  struct Snapshot {
    Bitboard pieces[ColorNb][PieceTypeNb] = {};
  };

  std::int16_t* sums(int ply, Color view) {
    return sums_.data() + std::size_t(2 * ply + view) * std::size_t(network_->hidden());
  }
  void update(const Position& pos, int ply, Color view);
  void rebuild(const Position& pos, int ply, Color view, int orientation);

  std::shared_ptr<const Network> network_;
  AlignedArray<std::int16_t> sums_;
  AlignedArray<std::int16_t> snapshotSums_;
  std::vector<Snapshot> snapshots_;
  std::array<std::array<bool, ColorNb>, Plies> valid_{};
};

}  // namespace ruby
