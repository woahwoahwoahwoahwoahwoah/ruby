#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "chess/position.hpp"

namespace ruby {

// Middlegame and endgame values packed into one integer.
class Score {
 public:
  constexpr Score() = default;
  constexpr Score(int mg, int eg) : packed_(int(unsigned(eg) << 16) + mg) {}

  constexpr int mg() const { return std::int16_t(std::uint16_t(unsigned(packed_))); }
  constexpr int eg() const { return std::int16_t(std::uint16_t(unsigned(packed_ + 0x8000) >> 16)); }

  constexpr Score operator+(Score other) const { return from_packed(packed_ + other.packed_); }
  constexpr Score operator-(Score other) const { return from_packed(packed_ - other.packed_); }
  constexpr Score operator-() const { return from_packed(-packed_); }
  constexpr Score operator*(int factor) const { return from_packed(packed_ * factor); }
  constexpr Score& operator+=(Score other) { return *this = *this + other; }
  constexpr Score& operator-=(Score other) { return *this = *this - other; }

 private:
  static constexpr Score from_packed(int packed) {
    Score s;
    s.packed_ = packed;
    return s;
  }
  int packed_ = 0;
};

// clang-format off
#define RUBY_SCORE_WEIGHTS(X)  \
  X(material, [7])             \
  X(psqt, [7][64])             \
  X(bishopPair, [1])           \
  X(knightPawns, [9])          \
  X(rookPawns, [9])            \
  X(knightMobility, [9])       \
  X(bishopMobility, [14])      \
  X(rookMobility, [15])        \
  X(queenMobility, [28])       \
  X(pawnDoubled, [1])          \
  X(pawnIsolated, [2])         \
  X(pawnBackward, [2])         \
  X(pawnPhalanx, [8])          \
  X(pawnSupported, [8])        \
  X(pawnIslands, [1])          \
  X(pawnMajority, [1])         \
  X(pawnHoles, [1])            \
  X(passed, [8])               \
  X(candidate, [8])            \
  X(passedConnected, [8])      \
  X(passedBlocked, [8])        \
  X(passedSafeStop, [8])       \
  X(passedFreePath, [8])       \
  X(passedOwnKing, [8])        \
  X(passedEnemyKing, [8])      \
  X(passedRookBehind, [2])     \
  X(passedUnstoppable, [1])    \
  X(outpost, [2][2])           \
  X(reachableOutpost, [1])     \
  X(minorBehindPawn, [1])      \
  X(minorKingDistance, [2])    \
  X(bishopPawns, [1])          \
  X(bishopLongDiagonal, [1])   \
  X(bishopTrapped, [1])        \
  X(rookOpenFile, [2])         \
  X(rookSeventh, [1])          \
  X(rookTrapped, [1])          \
  X(rooksConnected, [1])       \
  X(queenExposed, [1])         \
  X(piecesDefended, [1])       \
  X(threatByMinor, [7])        \
  X(threatByRook, [7])         \
  X(threatByKing, [1])         \
  X(threatByPawn, [1])         \
  X(threatByPawnPush, [1])     \
  X(threatOnQueen, [1])        \
  X(hanging, [1])              \
  X(restricted, [1])           \
  X(space, [1])                \
  X(centreControl, [1])        \
  X(undeveloped, [1])          \
  X(kingShelter, [4][8])       \
  X(kingStorm, [4][8])         \
  X(kingStormBlocked, [8])     \
  X(kingOpenFile, [2])         \
  X(kingCastlingRights, [1])   \
  X(kingPawnDistance, [1])     \
  X(kingPawnlessFlank, [1])    \
  X(kingOpposition, [1])       \
  X(tempo, [1])

#define RUBY_DANGER_WEIGHTS(X) \
  X(attacker, [7])             \
  X(ringAttack, [1])           \
  X(weakRing, [1])             \
  X(safeCheck, [7])            \
  X(unsafeCheck, [1])          \
  X(pinned, [1])               \
  X(noQueen, [1])              \
  X(flankAttack, [1])          \
  X(flankDefence, [1])         \
  X(knightDefender, [1])       \
  X(openFile, [2])             \
  X(noCastling, [1])           \
  X(constant, [1])

#define RUBY_INITIATIVE_WEIGHTS(X) \
  X(passedPawns, [1])              \
  X(pawns, [1])                    \
  X(outflanking, [1])              \
  X(bothFlanks, [1])               \
  X(infiltration, [1])             \
  X(pureEndgame, [1])              \
  X(constant, [1])
// clang-format on

struct ScoreWeights {
#define RUBY_FIELD(name, dims) Score name dims;
  RUBY_SCORE_WEIGHTS(RUBY_FIELD)
#undef RUBY_FIELD
};
struct DangerWeights {
#define RUBY_FIELD(name, dims) int name dims;
  RUBY_DANGER_WEIGHTS(RUBY_FIELD)
#undef RUBY_FIELD
};
struct InitiativeWeights {
#define RUBY_FIELD(name, dims) int name dims;
  RUBY_INITIATIVE_WEIGHTS(RUBY_FIELD)
#undef RUBY_FIELD
};

inline constexpr int ScoreWeightCount = sizeof(ScoreWeights) / sizeof(Score);
inline constexpr int DangerWeightCount = sizeof(DangerWeights) / sizeof(int);
inline constexpr int InitiativeWeightCount = sizeof(InitiativeWeights) / sizeof(int);

inline constexpr int PhaseMax = 24;
inline constexpr int DangerMgDivisor = 4096;
inline constexpr int DangerEgDivisor = 16;

// Coefficient of every weight in one evaluation, as needed to fit the weights to game results.
struct EvalTrace {
  std::array<int, ScoreWeightCount> score{};
  std::array<std::array<int, DangerWeightCount>, ColorNb> danger{};
  std::array<int, InitiativeWeightCount> initiative{};
  int phase = 0;
  int scale[ColorNb] = {};
  bool specialised = false;
};

// The king terms are refreshed when a king moves or loses castling rights under the same pawns.
struct PawnEntry {
  Key key = ~Key(0);
  Bitboard passed[ColorNb] = {};
  Score score;
  Score kingPlacement[ColorNb];
  std::uint8_t kingSquare[ColorNb] = {NoSquare, NoSquare};
  std::uint8_t castling[ColorNb] = {};
};

class PawnTable {
 public:
  PawnTable() : entries_(Size) {}
  PawnEntry& operator[](Key key) { return entries_[std::size_t(key) & (Size - 1)]; }

 private:
  static constexpr std::size_t Size = 8192;
  std::vector<PawnEntry> entries_;
};

enum class Style : std::uint8_t { Solid, Balanced, Aggressive };

// The preferences of the player of one side. A balanced one follows the objective evaluation.
struct Taste {
  Style style = Style::Balanced;
  Color side = White;
};

// Handcrafted evaluation in centipawns from the side to move.
Value evaluate_handcrafted(const Position& pos, PawnTable& pawns, Taste taste = {});

// Same evaluation without caching, filling the trace.
Value evaluate_with_trace(const Position& pos, EvalTrace& trace);

int game_phase(const Position& pos);

}  // namespace ruby
