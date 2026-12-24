#include <algorithm>
#include <random>
#include <set>

#include "chess/bitboard.hpp"
#include "chess/fen.hpp"
#include "chess/movegen.hpp"
#include "chess/notation.hpp"
#include "positions.hpp"
#include "test.hpp"

using namespace ruby;
using test::visit_random_positions;

namespace {

struct PerftCase {
  const char* fen;
  int depth;
  std::uint64_t nodes;
};

constexpr PerftCase PerftCases[] = {
    {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609},
    {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603},
    {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 6, 11030083},
    {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 5, 15833292},
    {"r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1", 5, 15833292},
    {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487},
    {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594},
    {"3k4/3p4/8/K1P4r/8/8/8/8 b - - 0 1", 6, 1134888},
    {"8/b2p2k1/8/2P5/8/4K3/8/8 b - - 0 1", 6, 1015133},
    {"8/8/4k3/8/2p5/8/B2P2K1/8 w - - 0 1", 6, 1015133},
    {"8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 0 1", 6, 1440467},
    {"5k2/8/8/8/8/8/8/4K2R w K - 0 1", 6, 661072},
    {"3k4/8/8/8/8/8/8/R3K3 w Q - 0 1", 6, 803711},
    {"r3k2r/1b4bq/8/8/8/8/7B/R3K2R w KQkq - 0 1", 4, 1274206},
    {"r3k2r/8/3Q4/8/8/5q2/8/R3K2R b KQkq - 0 1", 4, 1720476},
    {"2K2r2/4P3/8/8/8/8/8/3k4 w - - 0 1", 6, 3821001},
    {"8/8/1P2K3/8/2n5/1q6/8/5k2 b - - 0 1", 5, 1004658},
    {"4k3/1P6/8/8/8/8/K7/8 w - - 0 1", 6, 217342},
    {"8/P1k5/K7/8/8/8/8/8 w - - 0 1", 6, 92683},
    {"K1k5/8/P7/8/8/8/8/8 w - - 0 1", 6, 2217},
    {"8/k1P5/8/1K6/8/8/8/8 w - - 0 1", 7, 567584},
    {"8/8/2k5/5q2/5n2/8/5K2/8 b - - 0 1", 4, 23527},
};

// Plain minimax over the cheapest capture on one square, ignoring pins.
int reference_exchange(const Position& pos, Square target, Bitboard occupied, Color side, int victim) {
  const Bitboard attackers = pos.attackers_to(target, occupied) & occupied;
  for (int pt = Pawn; pt <= King; ++pt) {
    const Bitboard own = attackers & pos.pieces(side, PieceType(pt));
    if (!own) continue;
    if (pt == King && (attackers & pos.pieces(~side))) return 0;
    const Bitboard after = occupied ^ lsb(own);
    return std::max(0, victim - reference_exchange(pos, target, after, ~side, SeeValue[pt]));
  }
  return 0;
}

}  // namespace

TEST(perft_matches_published_counts) {
  for (const PerftCase& test : PerftCases) {
    auto pos = parse_fen(test.fen);
    CHECK_IN(pos.has_value(), test.fen);
    if (!pos) continue;
    CHECK_EQ_IN(perft(*pos, test.depth), test.nodes, test.fen);
  }
}

TEST(sliding_attacks_match_ray_walks) {
  std::mt19937_64 random(7);
  const auto walk = [](Square s, Bitboard occupied, std::initializer_list<std::pair<int, int>> rays) {
    Bitboard result = 0;
    for (auto [df, dr] : rays)
      for (int f = file_of(s) + df, r = rank_of(s) + dr; f >= 0 && f < 8 && r >= 0 && r < 8; f += df, r += dr) {
        const Square to = make_square(File(f), Rank(r));
        result |= to;
        if (occupied & to) break;
      }
    return result;
  };
  for (int i = 0; i < 200000; ++i) {
    const Square s = Square(random() & 63);
    const Bitboard occupied = random() & random();
    CHECK(bishop_attacks(s, occupied) == walk(s, occupied, {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}}));
    CHECK(rook_attacks(s, occupied) == walk(s, occupied, {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}));
  }
}

TEST(incremental_state_stays_consistent) {
  visit_random_positions(300, 160, [](Position& pos) {
    CHECK_IN(pos.is_consistent(), to_fen(pos));
    const std::string before = to_fen(pos);
    const Key key = pos.key();
    for (const ScoredMove& entry : LegalMoves(pos)) {
      const bool check = pos.gives_check(entry.move);
      pos.make(entry.move, check);
      CHECK_IN(pos.is_consistent(), before + " " + to_uci(entry.move));
      const Square king = pos.king_square(~pos.side_to_move());
      CHECK_IN(!pos.is_attacked_by(pos.side_to_move(), king, pos.occupied()), before + " " + to_uci(entry.move));
      pos.unmake(entry.move);
    }
    CHECK_EQ(to_fen(pos), before);
    CHECK(pos.key() == key);
  });
}

TEST(move_subsets_partition_legal_moves) {
  visit_random_positions(200, 160, [](Position& pos) {
    std::set<int> all;
    std::set<int> parts;
    for (const ScoredMove& entry : LegalMoves(pos)) all.insert(entry.move.raw());
    int total = 0;
    for (const ScoredMove& entry : MoveList<MoveSet::Noisy>(pos)) {
      CHECK_IN(pos.is_noisy(entry.move), to_fen(pos) + " " + to_uci(entry.move));
      parts.insert(entry.move.raw());
      ++total;
    }
    for (const ScoredMove& entry : MoveList<MoveSet::Quiet>(pos)) {
      CHECK_IN(!pos.is_noisy(entry.move), to_fen(pos) + " " + to_uci(entry.move));
      parts.insert(entry.move.raw());
      ++total;
    }
    CHECK_IN(all == parts && total == int(all.size()), to_fen(pos));
  });
}

TEST(legality_check_agrees_with_generator) {
  visit_random_positions(12, 60, [](Position& pos) {
    std::set<int> legal;
    for (const ScoredMove& entry : LegalMoves(pos)) legal.insert(entry.move.raw());
    for (int raw = 0; raw < 65536; ++raw) {
      const Move m{std::uint16_t(raw)};
      if (pos.is_legal(m) != (legal.count(raw) > 0)) {
        CHECK_IN(false, to_fen(pos) + " raw " + std::to_string(raw));
        break;
      }
    }
  });
}

TEST(exchange_evaluation_matches_reference) {
  int compared = 0;
  visit_random_positions(300, 120, [&](Position& pos) {
    if (pos.blockers(White) | pos.blockers(Black)) return;
    for (const ScoredMove& entry : LegalMoves(pos)) {
      const Move m = entry.move;
      if (m.type() == MoveType::Castling) continue;
      const Color us = pos.side_to_move();
      Bitboard occupied = (pos.occupied() ^ m.from()) | m.to();
      if (m.type() == MoveType::EnPassant) occupied ^= m.to() - pawn_push(us);
      int mover = SeeValue[type_of(pos.piece_on(m.from()))];
      int gain = SeeValue[pos.captured_type(m)];
      if (m.type() == MoveType::Promotion) {
        mover = SeeValue[m.promoted_to()];
        gain += mover - SeeValue[Pawn];
      }
      const int exact = gain - reference_exchange(pos, m.to(), occupied, ~us, mover);
      const std::string context = to_fen(pos) + " " + to_uci(m) + " " + std::to_string(exact);
      CHECK_IN(pos.see_ge(m, exact), context);
      CHECK_IN(!pos.see_ge(m, exact + 1), context);
      ++compared;
    }
  });
  CHECK(compared > 10000);
}

TEST(exchange_evaluation_respects_pins) {
  const auto pinned = parse_fen("4r1k1/8/8/3p4/4P3/8/8/4K2B b - - 0 1");
  CHECK(pinned && !pinned->see_ge(parse_uci(*pinned, "e8e4"), 0));
  const auto recapture = parse_fen("4k3/4r3/8/8/8/4b3/3P4/4K3 b - - 0 1");
  CHECK(recapture && recapture->see_ge(parse_uci(*recapture, "e3d2"), 100 - SeeValue[Bishop]));
}

TEST(fen_round_trip_and_validation) {
  for (const PerftCase& test : PerftCases) {
    const auto pos = parse_fen(test.fen);
    CHECK_IN(pos && parse_fen(to_fen(*pos)) && parse_fen(to_fen(*pos))->key() == pos->key(), test.fen);
  }
  CHECK_EQ(to_fen(Position()), std::string(StartFen));
  for (const char* bad : {"", "8/8/8/8/8/8/8/8 w - - 0 1", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP w KQkq - 0 1",
                          "4k3/8/8/8/8/8/8/4K2P w - - 0 1", "4k3/8/8/8/8/8/4R3/4K3 w - - 0 1",
                          "4k3/9/8/8/8/8/8/4K3 w - - 0 1", "4k3/8/8/8/8/8/8/4K3 x - - 0 1",
                          "QQQQkQQQ/QQQQQQQQ/8/8/8/8/8/4K3 b - - 0 1"})
    CHECK_IN(!parse_fen(bad), bad);
  const auto dropped = parse_fen("4k3/8/8/8/8/8/8/4K3 w KQkq e6 0 1");
  CHECK(dropped && dropped->castling() == NoCastling && dropped->ep_square() == NoSquare);
}

TEST(notation_round_trip) {
  visit_random_positions(80, 100, [](Position& pos) {
    for (const ScoredMove& entry : LegalMoves(pos)) {
      CHECK_IN(parse_uci(pos, to_uci(entry.move)) == entry.move, to_fen(pos) + " " + to_uci(entry.move));
      CHECK_IN(parse_san(pos, to_san(pos, entry.move)) == entry.move, to_fen(pos) + " " + to_san(pos, entry.move));
    }
  });
}

TEST(draw_rules) {
  Position pos;
  for (int round = 0; round < 2; ++round)
    for (const char* text : {"g1f3", "g8f6", "f3g1", "f6g8"}) {
      if (round == 1 && std::string(text) == "f6g8") {
        CHECK(pos.has_upcoming_repetition(0));
        CHECK(!pos.is_draw_by_rule(0));
      }
      pos.make(parse_uci(pos, text));
    }
  CHECK(pos.is_draw_by_rule(0));

  auto fifty = test::position("4k3/8/8/8/8/8/4P3/4K2R w - - 99 80");
  CHECK(!fifty.is_draw_by_rule(0));
  fifty.make(parse_uci(fifty, "h1h2"));
  CHECK(fifty.is_draw_by_rule(0));

  auto mated = test::position("7k/8/6K1/8/8/8/8/R7 w - - 99 80");
  mated.make(parse_uci(mated, "a1a8"));
  CHECK(!mated.is_draw_by_rule(0));

  CHECK(parse_fen("4k3/8/8/8/8/8/8/3NK3 w - - 0 1")->has_insufficient_material());
  CHECK(parse_fen("4kb2/8/8/8/8/8/8/2B1K3 w - - 0 1")->has_insufficient_material());
  CHECK(!parse_fen("2b1k3/8/8/8/8/8/8/2B1K3 w - - 0 1")->has_insufficient_material());
  CHECK(!parse_fen("4k3/8/8/8/8/8/8/2NNK3 w - - 0 1")->has_insufficient_material());
  CHECK(!parse_fen("4k3/8/8/8/8/8/4P3/4K3 w - - 0 1")->has_insufficient_material());
}

TEST(upcoming_repetition_matches_search) {
  std::mt19937 random(99);
  int positives = 0;
  for (int game = 0; game < 400; ++game) {
    Position pos = test::position("4k3/r7/8/3n4/3N4/8/R7/4K3 w - - 0 1");
    for (int ply = 0; ply < 90; ++ply) {
      bool reachable = false;
      for (const ScoredMove& entry : LegalMoves(pos)) {
        pos.make(entry.move);
        const int distance = pos.state().repetition;
        reachable |= distance != 0;
        pos.unmake(entry.move);
      }
      const bool claimed = pos.has_upcoming_repetition(1000);
      if (claimed) {
        ++positives;
        CHECK_IN(reachable, to_fen(pos));
      } else {
        CHECK_IN(!reachable, to_fen(pos));
      }
      const LegalMoves moves(pos);
      if (!moves.size()) break;
      pos.make(moves[int(random() % unsigned(moves.size()))]);
      if (pos.has_insufficient_material()) break;
    }
  }
  CHECK(positives > 20);
}
