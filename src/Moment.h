#pragma once
#include "GameTracker.h"
#include "Persona.h"
#include "engine/situation.hpp"

struct Moment {
    ruby::Situation situation;
    ruby::Condition condition;
    ruby::Chance chance = ruby::Chance(0);
};

std::optional<ruby::Position> positionOf(const Game& game);
Moment momentOf(const Game& game, const Persona& persona);
