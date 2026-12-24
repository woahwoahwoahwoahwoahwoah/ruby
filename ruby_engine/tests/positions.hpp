#pragma once

#include <iterator>
#include <random>
#include <stdexcept>
#include <string>

#include "chess/fen.hpp"
#include "chess/movegen.hpp"

namespace ruby::test {

inline constexpr const char* SeedFens[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "4k3/pppppppp/8/8/8/8/PPPPPPPP/4K3 w - - 0 1",
};

inline Position position(const std::string& fen) {
  std::string error;
  auto parsed = parse_fen(fen, &error);
  if (!parsed) throw std::invalid_argument(fen + ": " + error);
  return *std::move(parsed);
}

// Calls visit for every position of reproducible games made of random legal moves.
template <typename Visit>
void visit_random_positions(int games, int plies, Visit visit) {
  std::mt19937 random(20260101);
  for (int game = 0; game < games; ++game) {
    Position pos = position(SeedFens[game % std::size(SeedFens)]);
    for (int ply = 0; ply < plies; ++ply) {
      visit(pos);
      const LegalMoves moves(pos);
      if (!moves.size()) break;
      pos.make(moves[int(random() % unsigned(moves.size()))]);
    }
  }
}

}  // namespace ruby::test
