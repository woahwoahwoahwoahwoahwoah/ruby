#pragma once
#include "GameTracker.h"
#include "UciEngine.h"

struct Explanation {
    enum Detail { Brief, Standard, Detailed };

    QString text;
    bool tactical = false;

    bool operator==(const Explanation&) const = default;
};

Explanation explain(const Game& game, const QList<EngineLine>& lines, qsizetype index, Explanation::Detail detail);
