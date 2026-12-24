#pragma once
#include "Chess.h"
#include <QColor>
#include <QCoreApplication>

// A board as it was read, in the order it is displayed.
struct Sight {
    chess::Squares labels{};
    std::array<QRgb, 64> ground{};
    std::optional<bool> whiteBelow;
};

struct Game {
    QList<chess::Position> line;
    QList<chess::Move> moves;
    bool whiteBelow = true;
    bool turnKnown = false;
    bool turnChosen = false;

    const chess::Position& now() const { return line.last(); }
};

// Turns the pictures of a board into a game: whose move it is, castling rights, en passant and the moves
// played. A picture shows none of these, so they are followed from one position to the next.
class GameTracker {
    Q_DECLARE_TR_FUNCTIONS(GameTracker)
public:
    // Held: a piece of the side to move at the bottom of the board is missing, most likely in the user's hand.
    // Lifted: any other single piece is missing.
    enum Match { Differs, Lifted, Held, Same };
    enum Start { Begun, SideUnknown, Impossible };

    const Game* game() const { return m_games.isEmpty() ? nullptr : &m_games.first(); }
    Match compare(const chess::Squares& labels) const;
    // Explains what is seen by legal moves from a known game. side limits which way up it may be read.
    bool follow(const chess::Squares& labels, std::optional<bool> side = {});
    // Starts a game from what is seen. fault tells why if no such position is possible.
    Start begin(const Sight& sight, QString& fault);
    static bool isStart(const chess::Squares& labels);
    // Whether White is to move according to the last move marked on the board. Unknown without a mark, and
    // once the user has chosen by hand.
    std::optional<bool> markedTurn(const Sight& sight) const;
    bool setTurn(bool white, bool byHand = false);

private:
    QList<Game> m_games;
};
