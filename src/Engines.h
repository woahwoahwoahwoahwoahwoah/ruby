#pragma once
#include "MoveChooser.h"
#include <QUrl>
#include <QVariantMap>

// The chess engines Ruby works with. Saved as numbers. The first is the one a new installation starts with.
enum class EngineKind { Ruby, Stockfish, Maia };

// How the user has set up an engine. Each has settings of its own, and some that no other knows.
struct EngineSettings {
    int rating = 0;   // To play at. Zero for all the engine can do.
    Taste taste;
    int variety = 0;  // Of the opening moves, in percent.
    int vision = 0;   // Moves up to which tactics are seen. Zero for no limit.

    int seconds = 10;
    int depth = 0;
    int threads = 1;
    int hash = 16;

    int skill = 20;   // Stockfish

    int opponent = 0; // Maia-3. The opponent's rating, zero for the same as its own.
    QString model;
    QString device;
    double temperature = 0;
    double topShare = 1;
    bool history = true;
};

struct EngineTraits {
    QString name;
    QString file;
    int lowestRating = 0;
    int highestRating = 0;
    // How far tactical vision can be set. Zero for an engine that does not look ahead.
    int farthestVision = 0;
    // Whether it calculates and evaluates positions. The others tell what people are likely to play.
    bool evaluates = true;
    QUrl license;
    QUrl source;
};

int processors();
int usualThreads();
int usualHash();

EngineTraits traitsOf(EngineKind engine);
EngineSettings settingsOf(EngineKind engine, const QVariantMap& values);

// Whether the engine names its move only once it has finished, since it will not be the best it knows.
bool holdsBack(EngineKind engine, const EngineSettings& settings);
// The preferences the engine does not see to itself.
Taste tasteLeft(EngineKind engine, const EngineSettings& settings);
// What to ask the engine so that it plays the position as set up. At least the wanted number of moves comes back.
EngineTask taskFor(EngineKind engine, const EngineSettings& settings, const Game& game, int wanted);
