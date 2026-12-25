#include "engine/evaluation.hpp"

#include <algorithm>

#include "endgame/endgame.hpp"
#include "engine/eval_weights.hpp"

namespace ruby {

namespace {

constexpr Bitboard QueenSide = FileABB | FileABB << 1 | FileABB << 2 | FileABB << 3;
constexpr Bitboard KingSide = ~QueenSide;
constexpr Bitboard CentralFiles = FileABB << 2 | FileABB << 3 | FileABB << 4 | FileABB << 5;
constexpr Bitboard Centre = (FileABB << 3 | FileABB << 4) & (Rank4BB | Rank5BB);

constexpr const ScoreWeights& W = DefaultScoreWeights;
constexpr const DangerWeights& D = DefaultDangerWeights;
constexpr const InitiativeWeights& I = DefaultInitiativeWeights;

constexpr Score percent(Score score, int share) {
  return Score(score.mg() * share / 100, score.eg() * share / 100);
}

constexpr Bitboard king_flank(File f) {
  if (f <= FileC) return QueenSide;
  if (f >= FileF) return KingSide;
  return CentralFiles;
}

constexpr int file_mask(Bitboard b) {
  b |= b >> 32;
  b |= b >> 16;
  b |= b >> 8;
  return int(b & 0xFF);
}

template <bool Tracing, bool Styled = false>
class Evaluation {
 public:
  Evaluation(const Position& pos, PawnTable* table, EvalTrace* trace, const Taste& taste = {})
      : pos_(pos), table_(table), trace_(trace), taste_(taste), occupied_(pos.occupied()) {}

  Value run() {
    if (const auto known = endgame::evaluate(pos_)) {
      if constexpr (Tracing) trace_->specialised = true;
      return *known;
    }

    prepare<White>();
    prepare<Black>();
    PawnEntry local;
    PawnEntry& pawns = pawn_entry(local);

    Score score = pawns.score;
    score += pieces<White, Knight>() - pieces<Black, Knight>();
    score += pieces<White, Bishop>() - pieces<Black, Bishop>();
    score += pieces<White, Rook>() - pieces<Black, Rook>();
    score += pieces<White, Queen>() - pieces<Black, Queen>();
    score += imbalance<White>() - imbalance<Black>();
    score += king<White>(pawns) - king<Black>(pawns);
    const Score threatsOf[ColorNb] = {threats<White>(), threats<Black>()};
    score += threatsOf[White] - threatsOf[Black];
    const Score advance = passed_pawns<White>(pawns) - passed_pawns<Black>(pawns);
    score += advance;
    const Score controlOf[ColorNb] = {control<White>(), control<Black>()};
    score += controlOf[White] - controlOf[Black];
    if constexpr (Styled)
      for (const Color c : {White, Black}) activity_[c] += threatsOf[c] + controlOf[c];
    if (pos_.side_to_move() == White)
      score += term<White>(W.tempo[0]);
    else
      score -= term<Black>(W.tempo[0]);

    const int phase = game_phase(pos_);
    if constexpr (Styled) score += preference(pawns, advance, score.eg(), phase);
    int eg = score.eg();
    eg += initiative(eg, pawns);
    const int scale = endgame::scale(pos_, eg > 0 ? White : Black);
    if constexpr (Tracing) {
      trace_->phase = phase;
      trace_->scale[White] = endgame::scale(pos_, White);
      trace_->scale[Black] = endgame::scale(pos_, Black);
    }
    const Value value =
        (score.mg() * phase + eg * (PhaseMax - phase) * scale / endgame::NormalScale) / PhaseMax;
    return pos_.side_to_move() == White ? value : -value;
  }

 private:
  template <Color Us>
  Score term(const Score& weight, int count = 1) {
    if constexpr (Tracing)
      trace_->score[std::size_t(&weight - reinterpret_cast<const Score*>(&W))] +=
          Us == White ? count : -count;
    return weight * count;
  }

  Score preference(const PawnEntry& pawns, Score advance, int ending, int phase) const {
    const Taste& t = taste_;
    const Color us = t.side;
    const int sign = us == White ? 1 : -1;
    const Score own = percent(threatened_[~us], t.attack) - percent(threatened_[us], t.safety) +
                      percent(pawns.kingPlacement[us], t.safety) + percent(activity_[us], t.activity) -
                      percent(activity_[~us], t.prevention);
    const Score shared = percent(pawns.structure, t.structure) + percent(advance, t.passed);
    const int levers = popcount(attacks_[us][Pawn] & pos_.pieces(~us, Pawn));
    int flat = t.tension * (phase + levers) / 10;
    const int ahead = std::clamp(worth(us) - worth(~us), -4, 4);
    if (t.gambit < 0) {
      flat -= t.gambit * ahead;
    } else if (ahead < 0) {
      constexpr int Enough = 60;
      const int lead = std::max((activity_[us] - activity_[~us]).mg(), 0);
      flat -= t.gambit * ahead * std::clamp(threatened_[~us].mg() + lead, 0, Enough) / Enough;
    }
    const int favourable = std::max(sign * ending, 0) * t.ending / 100;
    return shared + (own + Score(flat, flat + favourable)) * sign;
  }

  int worth(Color c) const {
    return pos_.count(c, Pawn) + 3 * (pos_.count(c, Knight) + pos_.count(c, Bishop)) + 5 * pos_.count(c, Rook) +
           9 * pos_.count(c, Queen);
  }

  template <Color Us>
  int danger(const int& weight, int count) {
    if constexpr (Tracing)
      trace_->danger[Us][std::size_t(&weight - reinterpret_cast<const int*>(&D))] += count;
    return weight * count;
  }

  int initiative_term(const int& weight, int count) {
    if constexpr (Tracing)
      trace_->initiative[std::size_t(&weight - reinterpret_cast<const int*>(&I))] += count;
    return weight * count;
  }

  template <Color Us>
  void prepare() {
    constexpr Color Them = ~Us;
    constexpr Bitboard LowRanks = Us == White ? Rank2BB | Rank3BB : Rank7BB | Rank6BB;
    const Bitboard pawns = pos_.pieces(Us, Pawn);
    const Bitboard blocked = pawns & (shift_up(Them, occupied_) | LowRanks);
    const Bitboard enemyPawnAttacks = pawn_attacks_bb<Them>(pos_.pieces(Them, Pawn));
    const Square king = pos_.king_square(Us);

    king_[Us] = king;
    attacks_[Us][King] = king_attacks(king);
    attacks_[Us][Pawn] = pawn_attacks_bb<Us>(pawns);
    attacks_[Us][NoPieceType] = attacks_[Us][King] | attacks_[Us][Pawn];
    const Bitboard bothSides = Us == White ? shift<NorthEast>(pawns) & shift<NorthWest>(pawns)
                                           : shift<SouthEast>(pawns) & shift<SouthWest>(pawns);
    twice_[Us] = bothSides | (attacks_[Us][King] & attacks_[Us][Pawn]);
    mobilityArea_[Us] =
        ~(blocked | pos_.pieces(Us, Queen, King) | pos_.blockers(Us) | enemyPawnAttacks);

    const Square centre = make_square(File(std::clamp<int>(file_of(king), FileB, FileG)),
                                      Rank(std::clamp<int>(rank_of(king), Rank2, Rank7)));
    ring_[Us] = king_attacks(centre) | centre;
  }

  PawnEntry& pawn_entry(PawnEntry& local) {
    PawnEntry& entry = Tracing ? local : (*table_)[pos_.pawn_key()];
    if (!Tracing && entry.key == pos_.pawn_key()) return entry;
    entry.key = pos_.pawn_key();
    entry.kingSquare[White] = entry.kingSquare[Black] = NoSquare;
    entry.score = entry.structure = Score();
    pawn_structure<White>(entry);
    pawn_structure<Black>(entry);
    return entry;
  }

  template <Color Us>
  void pawn_structure(PawnEntry& entry) {
    constexpr Color Them = ~Us;
    constexpr Direction Up = pawn_push(Us);
    constexpr Bitboard HoleZone =
        CentralFiles & (Us == White ? Rank3BB | Rank4BB : Rank6BB | Rank5BB);
    const Bitboard own = pos_.pieces(Us, Pawn);
    const Bitboard enemy = pos_.pieces(Them, Pawn);

    Score score;
    Score health;
    Bitboard passed = 0;
    Bitboard span = 0;
    Bitboard left = own;
    while (left) {
      const Square s = pop_lsb(left);
      const Rank rank = relative_rank(Us, s);
      const Bitboard neighbours = own & adjacent_files(file_bb(s));
      const Bitboard phalanx = neighbours & rank_bb(s);
      const Bitboard supporters = neighbours & rank_bb(s - Up);
      const Bitboard stoppers = enemy & passed_pawn_span(Us, s);
      const Bitboard levers = enemy & pawn_attacks(Us, s);
      const Bitboard pushLevers = enemy & pawn_attacks(Us, s + Up);
      const bool opposed = (enemy & forward_file(Us, s)) != 0;
      const bool doubled = (own & forward_file(Us, s)) != 0;

      score += term<Us>(W.material[Pawn]);
      score += term<Us>(W.psqt[Pawn][relative_square(Us, s)]);
      span |= pawn_attack_span(Us, s);

      if (supporters) health += term<Us>(W.pawnSupported[rank], popcount(supporters));
      if (phalanx) health += term<Us>(W.pawnPhalanx[rank]);
      if (!neighbours)
        health += term<Us>(W.pawnIsolated[!opposed]);
      else if (!(neighbours & ~forward_ranks(Us, s)) && (pushLevers || (enemy & (s + Up))))
        health += term<Us>(W.pawnBackward[!opposed]);
      if (doubled && !supporters) health += term<Us>(W.pawnDoubled[0]);

      if (doubled) continue;
      if (!stoppers) {
        passed |= s;
        score += term<Us>(W.passed[rank]);
      } else if (!(stoppers & ~(levers | pushLevers)) &&
                 popcount(phalanx | supporters) >= popcount(levers | pushLevers)) {
        score += term<Us>(W.candidate[rank]);
      }
    }
    entry.passed[Us] = passed;

    const int files = file_mask(own);
    health += term<Us>(W.pawnIslands[0], popcount(Bitboard(files & ~(files << 1))));
    health += term<Us>(W.pawnHoles[0], popcount(HoleZone & ~span));
    for (Bitboard wing : {QueenSide, KingSide})
      if (popcount(own & wing) > popcount(enemy & wing) && !(passed & wing))
        score += term<Us>(W.pawnMajority[0]);
    score += health;
    entry.score += Us == White ? score : -score;
    entry.structure += Us == White ? health : -health;
  }

  template <Color Us, PieceType Pt>
  Score pieces() {
    constexpr Color Them = ~Us;
    constexpr Bitboard OutpostRanks =
        Us == White ? Rank4BB | Rank5BB | Rank6BB : Rank5BB | Rank4BB | Rank3BB;
    const Bitboard ownPawns = pos_.pieces(Us, Pawn);
    const Bitboard enemyPawns = pos_.pieces(Them, Pawn);

    Score score;
    Bitboard left = pos_.pieces(Us, Pt);
    while (left) {
      const Square s = pop_lsb(left);
      Bitboard attacks;
      if constexpr (Pt == Bishop)
        attacks = bishop_attacks(s, occupied_ ^ pos_.pieces(Queen));
      else if constexpr (Pt == Rook)
        attacks = rook_attacks(s, occupied_ ^ pos_.pieces(Queen) ^ pos_.pieces(Us, Rook));
      else
        attacks = attacks_bb(Pt, s, occupied_);
      if (pos_.blockers(Us) & s) attacks &= line_bb(king_[Us], s);

      twice_[Us] |= attacks_[Us][NoPieceType] & attacks;
      attacks_[Us][Pt] |= attacks;
      attacks_[Us][NoPieceType] |= attacks;

      if (attacks & ring_[Them]) {
        ++attackers_[Us][Pt];
        ++attackers_[Us][NoPieceType];
        ringAttacks_[Us] += popcount(attacks & attacks_[Them][King]);
      }

      const int mobility = popcount(attacks & mobilityArea_[Us]);
      score += term<Us>(W.material[Pt]);
      score += term<Us>(W.psqt[Pt][relative_square(Us, s)]);
      Score freedom;
      if constexpr (Pt == Knight) freedom = term<Us>(W.knightMobility[mobility]);
      if constexpr (Pt == Bishop) freedom = term<Us>(W.bishopMobility[mobility]);
      if constexpr (Pt == Rook) freedom = term<Us>(W.rookMobility[mobility]);
      if constexpr (Pt == Queen) freedom = term<Us>(W.queenMobility[mobility]);
      score += freedom;
      if constexpr (Styled) activity_[Us] += freedom;

      if constexpr (Pt == Knight || Pt == Bishop) {
        const Bitboard outposts = OutpostRanks & ~pawn_front_attacks<Them>(enemyPawns);
        if (outposts & s)
          score += term<Us>(W.outpost[Pt == Bishop][(attacks_[Us][Pawn] & s) != 0]);
        else if (Pt == Knight && (attacks & outposts & attacks_[Us][Pawn] & ~pos_.pieces(Us)))
          score += term<Us>(W.reachableOutpost[0]);
        if (shift_up(Us, square_bb(s)) & pos_.pieces(Pawn)) score += term<Us>(W.minorBehindPawn[0]);
        score += term<Us>(W.minorKingDistance[Pt == Bishop], distance(s, king_[Us]));
      }

      if constexpr (Pt == Bishop) {
        const Bitboard colour = (LightSquares & s) ? LightSquares : DarkSquares;
        const Bitboard blocked = ownPawns & shift_up(Them, occupied_) & CentralFiles;
        score += term<Us>(W.bishopPawns[0], popcount(ownPawns & colour) * (1 + popcount(blocked)));
        if (more_than_one(bishop_attacks(s, pos_.pieces(Pawn)) & Centre))
          score += term<Us>(W.bishopLongDiagonal[0]);
        const Square relative = relative_square(Us, s);
        if (relative == A7 || relative == H7) {
          const Square jailer = relative_square(Us, relative == A7 ? B6 : G6);
          if (enemyPawns & jailer) score += term<Us>(W.bishopTrapped[0]);
        }
      }

      if constexpr (Pt == Rook) {
        const Bitboard file = file_bb(s);
        if (!(ownPawns & file)) {
          score += term<Us>(W.rookOpenFile[!(enemyPawns & file)]);
        } else if (mobility <= 3) {
          const File kingFile = file_of(king_[Us]);
          if ((kingFile < FileE) == (file_of(s) < kingFile) &&
              relative_rank(Us, king_[Us]) == Rank1)
            score += term<Us>(W.rookTrapped[0], 1 + !(pos_.castling() & own_castling(Us)));
        }
        if (relative_rank(Us, s) == Rank7 &&
            ((enemyPawns & rank_bb(s)) || relative_rank(Us, king_[Them]) == Rank8))
          score += term<Us>(W.rookSeventh[0]);
        if (rook_attacks(s, occupied_) & pos_.pieces(Us, Rook))
          score += term<Us>(W.rooksConnected[0]);
      }

      if constexpr (Pt == Queen) {
        const Bitboard snipers =
            (empty_board_attacks(Rook, s) & pos_.pieces(Them, Rook)) |
            (empty_board_attacks(Bishop, s) & pos_.pieces(Them, Bishop));
        for (Bitboard b = snipers; b;) {
          const Bitboard between = between_bb(s, pop_lsb(b)) & occupied_;
          if (between && !more_than_one(between)) {
            score += term<Us>(W.queenExposed[0]);
            break;
          }
        }
      }
    }
    return score;
  }

  template <Color C>
  static Bitboard pawn_front_attacks(Bitboard pawns) {
    Bitboard fill = pawns;
    if constexpr (C == White) {
      fill |= fill << 8;
      fill |= fill << 16;
      fill |= fill << 32;
    } else {
      fill |= fill >> 8;
      fill |= fill >> 16;
      fill |= fill >> 32;
    }
    return pawn_attacks_bb<C>(fill);
  }

  static constexpr int own_castling(Color c) {
    return c == White ? WhiteKingside | WhiteQueenside : BlackKingside | BlackQueenside;
  }

  template <Color Us>
  Score imbalance() {
    const int pawns = pos_.count(Us, Pawn);
    Score score;
    score += term<Us>(W.knightPawns[pawns], pos_.count(Us, Knight));
    score += term<Us>(W.rookPawns[pawns], pos_.count(Us, Rook));
    const Bitboard bishops = pos_.pieces(Us, Bishop);
    if ((bishops & LightSquares) && (bishops & DarkSquares)) score += term<Us>(W.bishopPair[0]);
    return score;
  }

  struct ShelterFile {
    int edge, ownRank, enemyRank;
    bool blocked() const { return ownRank && enemyRank == ownRank + 1; }
  };
  using Shelter = std::array<ShelterFile, 3>;

  template <Color Us>
  Shelter shelter_at(Square king) const {
    const Bitboard ahead = ~forward_ranks(~Us, king);
    const Bitboard own = pos_.pieces(Us, Pawn) & ahead;
    const Bitboard enemy = pos_.pieces(~Us, Pawn) & ahead;
    const int centre = std::clamp<int>(file_of(king), FileB, FileG);
    const auto closest = [](Bitboard b) -> int {
      return b ? relative_rank(Us, Us == White ? lsb(b) : msb(b)) : Rank1;
    };
    Shelter shelter;
    for (int i = 0; i < 3; ++i) {
      const int file = centre - 1 + i;
      const Bitboard mask = file_bb(File(file));
      shelter[std::size_t(i)] = {std::min(file, 7 - file), closest(own & mask), closest(enemy & mask)};
    }
    return shelter;
  }

  static int shelter_worth(const Shelter& shelter) {
    int worth = 0;
    for (const ShelterFile& f : shelter)
      worth += W.kingShelter[f.edge][f.ownRank].mg() +
               (f.blocked() ? W.kingStormBlocked[f.enemyRank] : W.kingStorm[f.edge][f.enemyRank]).mg();
    return worth;
  }

  template <Color Us>
  Score king_placement() {
    constexpr int KingsideRight = Us == White ? WhiteKingside : BlackKingside;
    constexpr int QueensideRight = Us == White ? WhiteQueenside : BlackQueenside;
    const Square king = king_[Us];
    const Bitboard file = file_bb(king);
    const Bitboard pawns = pos_.pieces(Pawn);
    Score score = term<Us>(W.psqt[King][relative_square(Us, king)]);

    Shelter shelter = shelter_at<Us>(king);
    for (auto [right, target] : {std::pair{KingsideRight, G1}, std::pair{QueensideRight, C1}}) {
      if (!pos_.can_castle(right)) continue;
      const Shelter castled = shelter_at<Us>(relative_square(Us, target));
      if (shelter_worth(castled) > shelter_worth(shelter)) shelter = castled;
      score += term<Us>(W.kingCastlingRights[0]);
    }
    for (const ShelterFile& f : shelter) {
      score += term<Us>(W.kingShelter[f.edge][f.ownRank]);
      score += f.blocked() ? term<Us>(W.kingStormBlocked[f.enemyRank])
                           : term<Us>(W.kingStorm[f.edge][f.enemyRank]);
    }

    if (!(pos_.pieces(Us, Pawn) & file))
      score += term<Us>(W.kingOpenFile[!(pos_.pieces(~Us, Pawn) & file)]);
    if (!(pawns & king_flank(file_of(king)))) score += term<Us>(W.kingPawnlessFlank[0]);
    if (pawns) {
      int nearest = 0;
      for (Bitboard near = square_bb(king); !(near & pawns); ++nearest) {
        near |= shift<East>(near) | shift<West>(near);
        near |= shift<North>(near) | shift<South>(near);
      }
      score += term<Us>(W.kingPawnDistance[0], nearest);
    }
    return score;
  }

  template <Color Us>
  Score king(PawnEntry& pawns) {
    constexpr Color Them = ~Us;
    const Square king = king_[Us];
    const std::uint8_t rights = std::uint8_t(pos_.castling() & own_castling(Us));
    if (pawns.kingSquare[Us] != king || pawns.castling[Us] != rights) {
      pawns.kingSquare[Us] = std::uint8_t(king);
      pawns.castling[Us] = rights;
      pawns.kingPlacement[Us] = king_placement<Us>();
    }

    Score score = pawns.kingPlacement[Us];
    if (pos_.side_to_move() == Them && !pos_.has_non_pawn_material(White) &&
        !pos_.has_non_pawn_material(Black) && has_opposition(king, king_[Them]))
      score += term<Us>(W.kingOpposition[0]);

    const int danger = king_danger<Us>();
    Score threat;
    if (danger > 0) threat = Score(danger * danger / DangerMgDivisor, danger / DangerEgDivisor);
    if constexpr (Styled) threatened_[Us] = threat + Score(std::clamp(danger, -400, 800) / 10, 0);
    return score - threat;
  }

  static bool has_opposition(Square a, Square b) {
    const int files = std::abs(file_of(a) - file_of(b));
    const int ranks = std::abs(rank_of(a) - rank_of(b));
    return files % 2 == 0 && ranks % 2 == 0 && (files == 0 || ranks == 0 || files == ranks);
  }

  template <Color Us>
  int king_danger() {
    constexpr Color Them = ~Us;
    constexpr Bitboard Camp = Us == White ? ~(Rank6BB | Rank7BB | Rank8BB) : ~(Rank1BB | Rank2BB | Rank3BB);
    const Square king = king_[Us];
    const Bitboard ownQueens = pos_.pieces(Us, Queen);
    const Bitboard own = attacks_[Us][NoPieceType];
    const Bitboard enemy = attacks_[Them][NoPieceType];

    const Bitboard weak =
        enemy & ~twice_[Us] & (~own | attacks_[Us][King] | attacks_[Us][Queen]);
    const Bitboard safe = ~pos_.pieces(Them) & (~own | (weak & twice_[Them]));
    const Bitboard straight = rook_attacks(king, occupied_ ^ ownQueens);
    const Bitboard diagonal = bishop_attacks(king, occupied_ ^ ownQueens);

    const Bitboard rookChecks = straight & attacks_[Them][Rook];
    const Bitboard queenChecks = (straight | diagonal) & attacks_[Them][Queen] & ~attacks_[Us][Queen];
    const Bitboard bishopChecks = diagonal & attacks_[Them][Bishop];
    const Bitboard knightChecks = knight_attacks(king) & attacks_[Them][Knight];

    int danger = 0;
    Bitboard unsafe = 0;
    const auto checks = [&](PieceType pt, Bitboard squares, Bitboard safeSquares) {
      if (const Bitboard good = squares & safeSquares)
        danger += this->template danger<Us>(D.safeCheck[pt], 2 + more_than_one(good));
      else
        unsafe |= squares;
    };
    checks(Rook, rookChecks, safe);
    checks(Queen, queenChecks, safe & ~(rookChecks & safe));
    checks(Bishop, bishopChecks, safe & ~(queenChecks & safe));
    checks(Knight, knightChecks, safe);

    const Bitboard flank = king_flank(file_of(king)) & Camp;
    const int flankAttack = popcount(enemy & flank) + popcount(enemy & flank & twice_[Them]);
    const int flankDefence = popcount(own & flank);
    const int attackers = attackers_[Them][NoPieceType];

    for (PieceType pt : {Knight, Bishop, Rook, Queen})
      danger += this->template danger<Us>(D.attacker[pt], attackers * attackers_[Them][pt]);
    danger += this->template danger<Us>(D.ringAttack[0], ringAttacks_[Them]);
    danger += this->template danger<Us>(D.weakRing[0], popcount(ring_[Us] & weak));
    danger += this->template danger<Us>(D.unsafeCheck[0], popcount(unsafe));
    danger += this->template danger<Us>(D.pinned[0], popcount(pos_.blockers(Us)));
    danger += this->template danger<Us>(D.noQueen[0], !pos_.pieces(Them, Queen));
    danger += this->template danger<Us>(D.flankAttack[0], flankAttack);
    danger += this->template danger<Us>(D.flankDefence[0], flankDefence);
    danger += this->template danger<Us>(D.knightDefender[0],
                                        (attacks_[Us][Knight] & attacks_[Us][King]) != 0);

    const int centre = std::clamp<int>(file_of(king), FileB, FileG);
    int semiOpen = 0;
    int open = 0;
    for (int file = centre - 1; file <= centre + 1; ++file) {
      const Bitboard mask = file_bb(File(file));
      if (pos_.pieces(Us, Pawn) & mask) continue;
      ++((pos_.pieces(Them, Pawn) & mask) ? semiOpen : open);
    }
    danger += this->template danger<Us>(D.openFile[0], semiOpen);
    danger += this->template danger<Us>(D.openFile[1], open);
    danger += this->template danger<Us>(
        D.noCastling[0], !(pos_.castling() & own_castling(Us)) &&
                             (file_bb(king) & CentralFiles) != 0);
    danger += this->template danger<Us>(D.constant[0], 1);
    return danger;
  }

  template <Color Us>
  Score threats() {
    constexpr Color Them = ~Us;
    constexpr Bitboard ThirdRank = Us == White ? Rank3BB : Rank6BB;
    const Bitboard enemyPieces = pos_.pieces(Them) & ~pos_.pieces(Them, Pawn);
    const Bitboard own = attacks_[Us][NoPieceType];
    const Bitboard enemy = attacks_[Them][NoPieceType];
    const Bitboard guarded = attacks_[Them][Pawn] | (twice_[Them] & ~twice_[Us]);
    const Bitboard weak = pos_.pieces(Them) & ~guarded & own;
    const Bitboard targets = weak | (enemyPieces & guarded);
    Score score;

    Bitboard b = targets & (attacks_[Us][Knight] | attacks_[Us][Bishop]) & ~pos_.pieces(Them, King);
    while (b) score += term<Us>(W.threatByMinor[type_of(pos_.piece_on(pop_lsb(b)))]);
    b = weak & attacks_[Us][Rook] & ~pos_.pieces(Them, King);
    while (b) score += term<Us>(W.threatByRook[type_of(pos_.piece_on(pop_lsb(b)))]);
    if (weak & attacks_[Us][King]) score += term<Us>(W.threatByKing[0]);
    score += term<Us>(W.hanging[0], popcount(weak & (~enemy | (enemyPieces & twice_[Us]))));
    score += term<Us>(W.restricted[0], popcount(enemy & ~guarded & own));

    const Bitboard safe = ~enemy | own;
    b = pawn_attacks_bb<Us>(pos_.pieces(Us, Pawn) & safe) & enemyPieces;
    score += term<Us>(W.threatByPawn[0], popcount(b));
    b = shift_up(Us, pos_.pieces(Us, Pawn)) & ~occupied_;
    b |= shift_up(Us, b & ThirdRank) & ~occupied_;
    b &= ~attacks_[Them][Pawn] & safe;
    score += term<Us>(W.threatByPawnPush[0], popcount(pawn_attacks_bb<Us>(b) & enemyPieces));

    if (pos_.count(Them, Queen) == 1) {
      const Square queen = lsb(pos_.pieces(Them, Queen));
      const Bitboard landing = mobilityArea_[Us] & ~guarded;
      b = attacks_[Us][Knight] & knight_attacks(queen) & landing;
      b |= ((attacks_[Us][Bishop] & bishop_attacks(queen, occupied_)) |
            (attacks_[Us][Rook] & rook_attacks(queen, occupied_))) &
           landing & twice_[Us];
      score += term<Us>(W.threatOnQueen[0], popcount(b));
    }
    return score;
  }

  template <Color Us>
  Score passed_pawns(const PawnEntry& pawns) {
    constexpr Color Them = ~Us;
    constexpr Direction Up = pawn_push(Us);
    const Bitboard enemy = attacks_[Them][NoPieceType];
    const bool pawnEnding = !pos_.has_non_pawn_material(Them);
    Score score;
    Bitboard left = pawns.passed[Us];
    while (left) {
      const Square s = pop_lsb(left);
      const Square stop = s + Up;
      const Rank rank = relative_rank(Us, s);
      const Bitboard path = forward_file(Us, s);

      score += term<Us>(W.passedOwnKing[rank], distance(king_[Us], stop));
      score += term<Us>(W.passedEnemyKing[rank], distance(king_[Them], stop));
      if (occupied_ & stop) {
        score += term<Us>(W.passedBlocked[rank]);
      } else {
        if (!(enemy & stop)) score += term<Us>(W.passedSafeStop[rank]);
        if (!(path & (enemy | occupied_))) score += term<Us>(W.passedFreePath[rank]);
      }

      const Bitboard beside = adjacent_files(file_bb(s)) & pawns.passed[Us];
      const Bitboard nearRanks = rank_bb(s) | shift<North>(rank_bb(s)) | shift<South>(rank_bb(s));
      if (beside & nearRanks) score += term<Us>(W.passedConnected[rank]);

      const Bitboard behind = forward_file(Them, s) & rook_attacks(s, occupied_) & pos_.pieces(Rook);
      if (behind & pos_.pieces(Us)) score += term<Us>(W.passedRookBehind[0]);
      if (behind & pos_.pieces(Them)) score += term<Us>(W.passedRookBehind[1]);

      if (pawnEnding && !(path & occupied_)) {
        const Square promotion = relative_square(Us, make_square(file_of(s), Rank8));
        const int moves = std::min(5, 7 - rank) + (pos_.side_to_move() == Them);
        if (distance(king_[Them], promotion) > moves) score += term<Us>(W.passedUnstoppable[0]);
      }
    }
    return score;
  }

  template <Color Us>
  Score control() {
    constexpr Color Them = ~Us;
    constexpr Bitboard SpaceZone =
        CentralFiles & (Us == White ? Rank2BB | Rank3BB | Rank4BB : Rank7BB | Rank6BB | Rank5BB);
    constexpr Bitboard KnightHomes = square_bb(relative_square(Us, B1)) | square_bb(relative_square(Us, G1));
    constexpr Bitboard BishopHomes = square_bb(relative_square(Us, C1)) | square_bb(relative_square(Us, F1));
    const Bitboard pawns = pos_.pieces(Us, Pawn);
    Score score;

    const Bitboard safe = SpaceZone & ~pawns & ~attacks_[Them][Pawn];
    Bitboard behind = pawns | shift_up(Them, pawns);
    behind |= shift_up(Them, shift_up(Them, behind));
    const int room = popcount(safe) + popcount(behind & safe & ~attacks_[Them][NoPieceType]);
    const int force = popcount(pos_.pieces(Us) & ~pawns) - 1;
    score += term<Us>(W.space[0], room * std::max(0, force - 2));

    score += term<Us>(W.centreControl[0], popcount(attacks_[Us][NoPieceType] & Centre) + popcount(pawns & Centre));
    score += term<Us>(W.undeveloped[0], popcount((pos_.pieces(Us, Knight) & KnightHomes) | (pos_.pieces(Us, Bishop) & BishopHomes)));
    score += term<Us>(W.piecesDefended[0], popcount((pos_.pieces(Us, Knight, Bishop) | pos_.pieces(Us, Rook)) & attacks_[Us][NoPieceType]));
    return score;
  }

  int initiative(int eg, const PawnEntry& pawns) {
    const int files = std::abs(file_of(king_[White]) - file_of(king_[Black]));
    const int ranks = std::abs(rank_of(king_[White]) - rank_of(king_[Black]));
    const Bitboard allPawns = pos_.pieces(Pawn);
    const bool infiltrated = rank_of(king_[White]) > Rank4 || rank_of(king_[Black]) < Rank5;
    int value = 0;
    value += initiative_term(I.passedPawns[0], popcount(pawns.passed[White] | pawns.passed[Black]));
    value += initiative_term(I.pawns[0], popcount(allPawns));
    value += initiative_term(I.outflanking[0], files - ranks);
    value += initiative_term(I.bothFlanks[0], (allPawns & QueenSide) && (allPawns & KingSide));
    value += initiative_term(I.infiltration[0], infiltrated);
    value += initiative_term(I.pureEndgame[0], !pos_.has_non_pawn_material(White) &&
                                                   !pos_.has_non_pawn_material(Black));
    value += initiative_term(I.constant[0], 1);
    const int sign = (eg > 0) - (eg < 0);
    return sign * std::max(value, -std::abs(eg));
  }

  const Position& pos_;
  PawnTable* table_;
  EvalTrace* trace_;
  const Taste& taste_;
  const Bitboard occupied_;
  Square king_[ColorNb];
  Bitboard attacks_[ColorNb][PieceTypeNb] = {};
  Bitboard twice_[ColorNb] = {};
  Bitboard mobilityArea_[ColorNb] = {};
  Bitboard ring_[ColorNb] = {};
  int attackers_[ColorNb][PieceTypeNb] = {};
  int ringAttacks_[ColorNb] = {};
  Score threatened_[ColorNb];
  Score activity_[ColorNb];
};

}

int game_phase(const Position& pos) {
  const int phase = popcount(pos.pieces(Knight, Bishop)) + 2 * popcount(pos.pieces(Rook)) +
                    4 * popcount(pos.pieces(Queen));
  return std::min(phase, PhaseMax);
}

Taste::Taste(const Personality& p, Color c)
    : side(c),
      attack(p.attack),
      safety(p.safety),
      activity(p.activity / 2),
      prevention(p.prevention / 2),
      structure(p.structure),
      passed(p.endgames * 4 / 5),
      ending(p.endgames / 3),
      tension(p.complexity * 3 / 5),
      gambit(p.sacrifices / 2) {
  any = attack || safety || activity || prevention || structure || passed || ending || tension || gambit;
}

Value evaluate_handcrafted(const Position& pos, PawnTable& pawns, const Taste& taste) {
  if (!taste.any) return Evaluation<false>(pos, &pawns, nullptr).run();
  return Evaluation<false, true>(pos, &pawns, nullptr, taste).run();
}

Value evaluate_with_trace(const Position& pos, EvalTrace& trace) {
  return Evaluation<true>(pos, nullptr, &trace).run();
}

}
