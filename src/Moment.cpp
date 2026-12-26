#include "Moment.h"
#include "chess/fen.hpp"
#include "chess/notation.hpp"

std::optional<ruby::Position> positionOf(const Game& game, ruby::Flow* flow)
{
    auto position = ruby::parse_fen(game.line.first().fen().toStdString());
    for (const chess::Move& move : game.moves) {
        const ruby::Move next = position ? ruby::parse_uci(*position, move.uci().toStdString()) : ruby::Move::none();
        if (!next)
            return {};
        if (flow)
            flow->follow(*position, next);
        position->make(next);
    }
    return position;
}

Moment momentOf(const Game& game, const Persona& persona, const ruby::Lapses& lapses, double weakness)
{
    Moment moment;
    ruby::Flow flow;
    const auto position = positionOf(game, &flow);
    if (!position)
        return moment;
    const ruby::Chance person(persona.seed);
    moment.situation = ruby::situation_of(*position);
    moment.condition = ruby::condition_of(persona.habits, moment.situation, position->fullmove(), person);
    moment.chance = person.about(position->key()).about(position->game_ply());
    if (lapses.any()) {
        moment.lapses = lapses.fluid ? ruby::flowing(lapses, *position, flow, weakness, person, &moment.influences) : lapses;
        moment.lapse = ruby::Lapse(moment.lapses, *position, moment.chance);
    }
    return moment;
}
