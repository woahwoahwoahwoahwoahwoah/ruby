#pragma once
#include "UciEngine.h"
#include "chess/movegen.hpp"
#include "chess/position.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <vector>

struct Capture {
    ruby::Move move;
    int gain = 0;

    bool mates() const;
};

struct Pin {
    ruby::Square by;
    ruby::Square pinned;
    ruby::Square behind;

    bool operator==(const Pin&) const = default;
};

using PieceCounts = std::array<int, ruby::PieceTypeNb>;

struct Prize {
    int value = 0;
    PieceCounts pieces{};
    ruby::Square square = ruby::NoSquare;
    int moves = 1;
    bool forced = false;
};

struct Harvest {
    int least = 0;
    ruby::Bitboard targets = 0;
};

struct Strike {
    ruby::Move move = ruby::Move::none();
    ruby::Bitboard targets = 0;
    int gain = 0;
};

class Exchanges {
public:
    static constexpr int None = -10000;
    static constexpr int Mate = 5000;

    int gainOf(ruby::Position& position, ruby::Move move, int least = None);
    std::vector<Capture> winning(ruby::Position& position);
    int bestOn(ruby::Position& position, ruby::Square square);
    bool winsOn(ruby::Position& position, ruby::Square square);
    bool isAnswered(ruby::Position& position, const Capture& capture);
    Strike strikeOf(ruby::Position& position, ruby::Move only = ruby::Move::none());
    int outcome(ruby::Position& position);
    Harvest harvestOf(ruby::Position& position);
    bool exhausted() const;

private:
    int best(ruby::Position& position, int least, int most, int depth);

    int m_positions = 0;
    ruby::Move m_defence = ruby::Move::none();
};

struct MoveStudy {
    MoveStudy(const ruby::Position& position, const std::vector<ruby::Move>& moves, std::optional<EngineScore> score, int depth);

    ruby::Position before;
    ruby::Position after;
    std::vector<ruby::Move> line;
    std::vector<ruby::Position> path;
    std::optional<EngineScore> score;
    int depth;

    ruby::Move move;
    ruby::Color us;
    ruby::Color them;
    ruby::Square from;
    ruby::Square to;
    ruby::PieceType piece;
    ruby::PieceType placed;
    ruby::PieceType taken;
    int gained;
    ruby::Square victim;
    bool check;
    PieceCounts lost;
    int owed;

    std::vector<Capture> chances;
    std::vector<Capture> threats;
    std::vector<Capture> dangers;
    std::vector<Capture> nuisances;
    std::vector<Capture> risks;
    ruby::Bitboard loose = 0;
    int exposure = Exchanges::None;
    bool takesBack = false;
    ruby::Move matesNext = ruby::Move::none();
    ruby::Move matedNext = ruby::Move::none();
    ruby::Move matedNow = ruby::Move::none();
    Strike threatened;
    Strike prevented;
    Strike allowed;
    std::vector<Pin> pins;
    std::vector<Pin> burdens;
    Harvest harvest;
    std::vector<int> balance;
    std::vector<bool> quiet;
    std::optional<Prize> prize;
    ruby::Square runner = ruby::NoSquare;
    ruby::Square repaid = ruby::NoSquare;
    bool compensated = false;
    bool rivalled = false;
    bool reliable = true;

    int lead() const;
    bool evens() const;
    bool pays() const;
    const Capture* risk(ruby::Square square) const;
    const Capture* threat(ruby::Square square) const;
    bool isNew(const Capture& threat) const;
    bool keeps(int worth) const;
    int offered() const { return exposure - gained + owed; }
    bool sound() const { return offered() < ruby::SeeValue[ruby::Pawn] || (score && safe()); }
    bool trades() const;
    bool safe() const;
    bool stays() const;
    bool survives(ruby::Square square) const;
    ruby::Bitboard reach() const;
    PieceCounts piecesWon(const ruby::Position& now) const;

    template<class T>
    void dismiss(T&& isHarmless)
    {
        const auto rest = std::stable_partition(dangers.begin(), dangers.end(), [&](const Capture& danger) { return !isHarmless(danger); });
        nuisances.insert(nuisances.end(), rest, dangers.end());
        dangers.erase(rest, dangers.end());
    }

private:
    bool isLeftAlone() const;
    bool isIgnored(const Capture& threat, Exchanges& exchanges) const;
    bool isIgnored(const Strike& strike, Exchanges& exchanges) const;
    bool isAverted(const Strike& strike) const;
    bool isGift(size_t ply, ruby::Square square) const;
    ruby::Square originOf(size_t ply, ruby::Square square) const;
    ruby::Square runnerInLine() const;
    ruby::Square repaidInLine() const;
    std::optional<Prize> prizeOnBoard(Exchanges& exchanges) const;
    std::optional<Prize> prizeInLine() const;
    bool hasCompensation(const Prize& won) const;
};

int valueOf(const ruby::Position& position, ruby::Move move);
int materialOf(const ruby::Position& position, ruby::Color side);
ruby::Position passed(ruby::Position position);
ruby::Square capturedOn(const ruby::Position& position, ruby::Move move);
ruby::Move matingMove(ruby::Position& position);
std::vector<Pin> pinsOf(const ruby::Position& position, ruby::Color side);
ruby::Bitboard attacksFrom(const ruby::Position& position, ruby::Square square);
ruby::Bitboard guardsOf(const ruby::Position& position, ruby::Square square, ruby::Color side);
ruby::Bitboard preyOf(const ruby::Position& position, ruby::Square square);
bool isPassed(const ruby::Position& position, ruby::Color side, ruby::Square square);
