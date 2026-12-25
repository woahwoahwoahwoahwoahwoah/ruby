#include "Moment.h"
#include "chess/fen.hpp"
#include "chess/notation.hpp"

std::optional<ruby::Position> positionOf(const Game& game)
{
    auto position = ruby::parse_fen(game.line.first().fen().toStdString());
    for (const chess::Move& move : game.moves) {
        const ruby::Move next = position ? ruby::parse_uci(*position, move.uci().toStdString()) : ruby::Move::none();
        if (!next)
            return {};
        position->make(next);
    }
    return position;
}

Moment momentOf(const Game& game, const Persona& persona)
{
    Moment moment;
    const auto position = positionOf(game);
    if (!position)
        return moment;
    const ruby::Chance person(persona.seed);
    moment.situation = ruby::situation_of(*position);
    moment.condition = ruby::condition_of(persona.habits, moment.situation, position->fullmove(), person);
    moment.chance = person.about(position->key()).about(position->game_ply());
    return moment;
}
