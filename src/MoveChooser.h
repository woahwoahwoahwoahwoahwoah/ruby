#pragma once
#include "GameTracker.h"
#include "UciEngine.h"
#include <memory>

// What the user prefers among moves that are about equally good.
struct Taste {
    enum Style { NoStyle, Solid, Balanced, Aggressive };

    Style style = NoStyle;
    bool explainable = false;
    bool simpleWins = false;

    bool any() const { return style != NoStyle || explainable || simpleWins; }
};

// The moves of an engine with the recommended one first, and what put it there.
struct MoveChoice {
    // HeldBack: the engine itself passed over its best move to play at the strength asked for.
    enum Reason { EnginesBest, HeldBack, FromBook, ShortSighted, Clearer, SimplerWin, MoreSolid, BetterBalanced, MoreAggressive };

    QList<EngineLine> lines;
    Reason reason = EnginesBest;
};

// Settles which of an engine's moves is recommended. The engine's own choice stands unless the opening book
// or the user's preferences speak for another one that is nearly as good. Positions are judged with the rules
// and the evaluation of Ruby Engine, whichever engine has calculated.
class MoveChooser {
public:
    explicit MoveChooser(const QString& book);
    ~MoveChooser();

    // Draws a move from the opening book: with little variety mostly the main one, with much any that is
    // played. Empty when the book does not know the position.
    QString bookMove(const Game& game, int variety) const;
    MoveChoice choose(const Game& game, const EngineReport& report, const Taste& taste, const QString& bookMove) const;

private:
    struct Knowledge;
    std::unique_ptr<Knowledge> m_knowledge;
};
