#pragma once
#include "GameTracker.h"
#include "UciEngine.h"
#include "engine/lapses.hpp"
#include <limits>
#include <memory>

struct Taste {
    ruby::Personality personality;
    bool explainable = false;
    bool simpleWins = false;

    bool any() const { return personality != ruby::Personality{} || explainable || simpleWins; }
};

struct Leeway {
    double error = 0;
    bool slip = false;
    double sense = 1;
    double most = std::numeric_limits<double>::infinity();
    ruby::Chance chance = ruby::Chance(0);
    ruby::Lapse lapse;
    bool own = false;
};

struct MoveChoice {
    enum Reason {
        EnginesBest, HeldBack, FromBook, ShortSighted, Inexact, Slip, Spared, Clearer, SimplerWin, InStyle,
        NoMistake, Inaccuracy, Mistake, Blunder
    };

    QList<EngineLine> lines;
    Reason reason = EnginesBest;
    double loss = 0;
};

class MoveChooser {
public:
    explicit MoveChooser(const QString& book);
    ~MoveChooser();

    QString bookMove(const Game& game, int variety) const;
    MoveChoice choose(const Game& game, const EngineReport& report, const Taste& taste, const Leeway& leeway,
                      const QString& bookMove) const;

private:
    struct Knowledge;

    MoveChoice usual(const Game& game, const EngineReport& report, const Taste& taste, const Leeway& leeway,
                     const QString& bookMove) const;

    std::unique_ptr<Knowledge> m_knowledge;
};
