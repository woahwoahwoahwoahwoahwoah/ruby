#pragma once
#include "GameTracker.h"
#include "Persona.h"
#include "engine/lapses.hpp"

struct Moment {
    ruby::Situation situation;
    ruby::Condition condition;
    ruby::Chance chance = ruby::Chance(0);
    ruby::Lapses lapses;
    ruby::Influences influences{};
    ruby::Lapse lapse;
};

std::optional<ruby::Position> positionOf(const Game& game, ruby::Flow* flow = nullptr);
Moment momentOf(const Game& game, const Persona& persona, const ruby::Lapses& lapses = {}, double weakness = 0);
