#include "MoveTiming.h"
#include "Engines.h"
#include "chess/movegen.hpp"
#include "chess/notation.hpp"
#include <algorithm>
#include <cmath>

namespace {
constexpr double Usual[] = {1, 2.5, 5, 9, 15};
constexpr double AverageRating = 1500;
constexpr double Blitz = 0.8;
constexpr double Spread = 0.6;
constexpr quint64 Pause = 100;
constexpr double LeastThought = 0.7;
constexpr double MoreIfHidden = 0.8;

double humanness(const ruby::Humanization& habits)
{
    return (habits.imperfection + habits.timeVariation + 100 - habits.consistency + habits.unevenness) / 400.;
}

double thinkingTime(EngineKind engine, const EngineSettings& settings, MoveTiming::Pace pace)
{
    const int rating = settings.rating > 0 ? settings.rating : traitsOf(engine).highestRating;
    return Usual[pace] * std::clamp(1 + (rating - AverageRating) / 5000, 0.8, 1.3)
         * (1 + 0.4 * humanness(settings.persona.habits)) * (engine == EngineKind::Maia ? Blitz : 1);
}

double limited(double seconds, const MoveTiming& timing)
{
    return std::clamp(std::round(10 * seconds) / 10, timing.least, std::max(timing.least, timing.most));
}

double calculationOf(EngineKind engine, const EngineSettings& settings, double measured)
{
    return measured > 0 ? measured : traitsOf(engine).evaluates && settings.rating == 0 ? settings.seconds : 0;
}

double delay(EngineKind engine, const EngineSettings& settings, double thought, const ruby::Chance& chance, double calculation)
{
    const MoveTiming& timing = settings.timing;
    const double variation = std::exp(Spread * humanness(settings.persona.habits) * chance.normal());
    if (!timing.automatic)
        return limited(timing.seconds * variation, timing);
    return limited(std::hypot(thinkingTime(engine, settings, timing.pace) * thought * variation,
                              calculationOf(engine, settings, calculation)), timing);
}

double thoughtFor(const Moment& moment)
{
    return 0.4 + 1.5 * moment.situation.demand();
}
}

double recommendedDelay(EngineKind engine, const EngineSettings& settings, double calculation)
{
    EngineSettings recommended = settings;
    recommended.timing = {};
    return usualDelay(engine, recommended, calculation);
}

double usualDelay(EngineKind engine, const EngineSettings& settings, double calculation)
{
    const MoveTiming& timing = settings.timing;
    if (!timing.automatic)
        return limited(timing.seconds, timing);
    return limited(std::hypot(thinkingTime(engine, settings, timing.pace), calculationOf(engine, settings, calculation)), timing);
}

double delayFor(EngineKind engine, const EngineSettings& settings, const Moment& moment, double calculation)
{
    return delay(engine, settings, thoughtFor(moment), moment.chance.about(Pause), calculation);
}

QHash<QString, double> delaysFor(EngineKind engine, const EngineSettings& settings, const Game& game, const Moment& moment,
                                 double calculation)
{
    const auto position = positionOf(game);
    if (!position)
        return {};
    std::vector<ruby::Move> moves;
    for (const ruby::ScoredMove& entry : ruby::LegalMoves(*position))
        moves.push_back(entry.move);
    ruby::PawnTable pawns;
    const std::vector<double> surprise = ruby::surprise_of(*position, moves, pawns);
    QHash<QString, double> delays;
    for (size_t i = 0; i < moves.size(); ++i)
        delays[QString::fromStdString(ruby::to_uci(moves[i]))]
            = delay(engine, settings, thoughtFor(moment) * (LeastThought + MoreIfHidden * surprise[i]),
                    moment.chance.about(Pause).about(moves[i].raw()), calculation);
    return delays;
}
