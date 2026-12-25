#pragma once
#include <QHash>
#include <QString>

enum class EngineKind;
struct EngineSettings;
struct Game;
struct Moment;

struct MoveTiming {
    enum Pace { Instant, Fast, Natural, Deliberate, Slow };
    enum Display { Delayed, Immediate };

    bool countdown = false;
    Display display = Delayed;
    bool automatic = true;
    Pace pace = Natural;
    double seconds = 5;
    double least = 1;
    double most = 30;

    bool operator==(const MoveTiming&) const = default;
};

double recommendedDelay(EngineKind engine, const EngineSettings& settings, double calculation = 0);
double usualDelay(EngineKind engine, const EngineSettings& settings, double calculation = 0);
double delayFor(EngineKind engine, const EngineSettings& settings, const Moment& moment, double calculation = 0);
QHash<QString, double> delaysFor(EngineKind engine, const EngineSettings& settings, const Game& game, const Moment& moment,
                                 double calculation = 0);
