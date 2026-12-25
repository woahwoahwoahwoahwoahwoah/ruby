#pragma once
#include "Moment.h"
#include "MoveChooser.h"
#include "MoveTiming.h"
#include <QUrl>
#include <QVariantMap>

enum class EngineKind { Ruby, Stockfish, Maia };

struct EngineSettings {
    int rating = 0;
    ruby::Style style = ruby::Style::None;
    Persona persona;
    Variation variation;
    MoveTiming timing;
    bool explainable = false;
    bool simpleWins = false;
    int variety = 0;
    int vision = 0;

    int seconds = 10;
    int depth = 0;
    int threads = 1;
    int hash = 16;

    int skill = 20;

    int opponent = 0;
    QString model;
    QString device;
    double temperature = 0;
    double topShare = 1;
    bool history = true;

    bool operator==(const EngineSettings&) const = default;
};

struct EngineTraits {
    QString name;
    QString file;
    int lowestRating = 0;
    int highestRating = 0;
    int farthestVision = 0;
    bool evaluates = true;
    QUrl license;
    QUrl source;
};

int processors();
int usualThreads();
int usualHash();

EngineTraits traitsOf(EngineKind engine);
EngineSettings settingsOf(EngineKind engine, const QVariantMap& values);

bool holdsBack(EngineKind engine, const EngineSettings& settings, const Persona& persona);
Taste tasteLeft(EngineKind engine, const EngineSettings& settings, const Persona& persona, const Moment& moment);
Leeway leewayLeft(EngineKind engine, const EngineSettings& settings, const Persona& persona, const Moment& moment);
EngineTask taskFor(EngineKind engine, const EngineSettings& settings, const Persona& persona, const Moment& moment,
                   const Game& game, int wanted);
