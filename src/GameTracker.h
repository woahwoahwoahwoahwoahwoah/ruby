#pragma once
#include "Chess.h"
#include <QColor>
#include <QCoreApplication>

struct Sight {
    chess::Squares labels{};
    std::array<QRgb, 64> ground{};
    std::optional<bool> whiteBelow;
};

struct Game {
    int match = 0;
    QList<chess::Position> line;
    QList<chess::Move> moves;
    bool whiteBelow = true;
    bool turnKnown = false;
    bool turnChosen = false;

    const chess::Position& now() const { return line.last(); }
};

class GameTracker {
    Q_DECLARE_TR_FUNCTIONS(GameTracker)
public:
    enum Match { Differs, Lifted, Held, Same };
    enum Start { Begun, SideUnknown, Impossible };

    const Game* game() const { return m_games.isEmpty() ? nullptr : &m_games.first(); }
    Match compare(const chess::Squares& labels) const;
    bool follow(const chess::Squares& labels, std::optional<bool> side = {});
    Start begin(const Sight& sight, QString& fault);
    static bool isStart(const chess::Squares& labels);
    std::optional<bool> markedTurn(const Sight& sight) const;
    bool setTurn(bool white, bool byHand = false);
    void reread();

private:
    QList<Game> m_games;
    int m_matches = 0;
    int m_reread = 0;
};
