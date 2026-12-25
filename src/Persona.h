#pragma once
#include "engine/personality.hpp"
#include <QStringList>
#include <array>

struct Persona {
    ruby::Personality personality;
    ruby::Humanization habits;
    quint32 seed = 1;

    bool operator==(const Persona&) const = default;
};

struct Variation {
    static constexpr std::array Levels = {0, 30, 60, 100};

    int amount = 0;
    int every = 1;
    quint32 seed = 1;
    int since = 0;

    bool operator==(const Variation&) const = default;
};

QString keyOf(std::string_view name);

Persona varied(Persona asSetUp, const Variation& variation, int engine, int match);
QStringList moodsOf(const Variation& variation, int engine, int match);
