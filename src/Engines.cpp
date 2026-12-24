#include "Engines.h"
#include <QCoreApplication>
#include <QThread>
#include <algorithm>
#include <cmath>
#include <qt_windows.h>

using namespace Qt::StringLiterals;

namespace {
constexpr int FullSkill = 20;
// Below their full strength Ruby Engine and Stockfish pick their move from their best four, so four are needed to
// show the one they pick.
constexpr int PickedFrom = 4;
constexpr int StockfishLowest = 1320;
constexpr int StockfishHighest = 3190;
// Preferences need moves to choose from.
constexpr int Alternatives = 5;
constexpr int MaiaSeconds = 20;
constexpr int OpeningPieces = 26;

QString programFile(const QString& path)
{
    return QCoreApplication::applicationDirPath() + u'/' + path;
}

QString truth(bool value)
{
    return value ? u"true"_s : u"false"_s;
}

// The depth at which Stockfish picks its move when it plays at a rating. Searching on would change nothing.
int pickingDepth(int rating)
{
    const double e = double(rating - StockfishLowest) / (StockfishHighest - StockfishLowest);
    return 1 + int(std::clamp(((37.2473 * e - 40.8525) * e + 22.2943) * e - 0.311438, 0., 19.));
}

// Ratings below Stockfish's own range are reached by letting it pick from more moves. In matches each of them
// made it weaker by about the same amount.
int pickingLines(int rating)
{
    constexpr double PerLine = 57;
    return PickedFrom + int(std::lround(std::max(0, StockfishLowest - rating) / PerLine));
}

void askRuby(EngineTask& task, const EngineSettings& settings)
{
    constexpr const char* Styles[] = {"Balanced", "Solid", "Balanced", "Aggressive"};
    task.options << std::pair(u"UCI_LimitStrength"_s, truth(settings.rating > 0));
    if (settings.rating > 0) {
        task.options << std::pair(u"UCI_Elo"_s, QString::number(settings.rating));
        task.lines = std::max(task.lines, PickedFrom);
    }
    task.options << std::pair(u"Playing Style"_s, QString::fromLatin1(Styles[settings.taste.style]))
                 << std::pair(u"Tactical Vision"_s, QString::number(settings.vision));
}

void askStockfish(EngineTask& task, const EngineSettings& settings, int wanted)
{
    // In matches at ratings from 1320 to 2400 a fifth move to pick from cost about this much.
    constexpr int FurtherMove = 100;
    task.options << std::pair(u"Skill Level"_s, QString::number(settings.skill))
                 << std::pair(u"UCI_LimitStrength"_s, truth(settings.rating > 0));
    if (settings.vision > 0) {
        task.glance = 2 * settings.vision - 1;
        task.lines = std::max(task.lines, Alternatives);
    }
    // It picks from every move it lists, and the more there are the weaker it plays. So preferences get none to
    // themselves here, and a higher rating makes up for those that are only to be shown.
    if (settings.rating > 0) {
        const int picked = pickingLines(settings.rating);
        task.lines = std::max(wanted, picked);
        const int rating = std::clamp(settings.rating + FurtherMove * (task.lines - picked), StockfishLowest, StockfishHighest);
        task.options << std::pair(u"UCI_Elo"_s, QString::number(rating));
        task.depth = std::min(settings.depth > 0 ? settings.depth : INT_MAX, pickingDepth(rating));
    } else if (settings.skill < FullSkill) {
        task.lines = std::max(wanted, PickedFrom);
    }
}

void askMaia(EngineTask& task, const EngineSettings& settings, const chess::Position& now)
{
    const int rating = settings.rating > 0 ? settings.rating : traitsOf(EngineKind::Maia).highestRating;
    // Its variety is that of the people it learned from: openings come up as often as they are played.
    const bool opening = 64 - std::count(now.squares.begin(), now.squares.end(), '.') >= OpeningPieces;
    const double temperature = opening ? std::max(settings.temperature, settings.variety / 100.) : settings.temperature;
    task.options = {{u"Model"_s, settings.model}, {u"Device"_s, settings.device},
                    {u"Threads"_s, QString::number(settings.threads)}, {u"SelfElo"_s, QString::number(rating)},
                    {u"OppoElo"_s, QString::number(settings.opponent > 0 ? settings.opponent : rating)},
                    {u"Temperature"_s, QString::number(temperature)}, {u"TopP"_s, QString::number(settings.topShare)},
                    {u"History"_s, truth(settings.history)}};
    task.seconds = MaiaSeconds;
    task.depth = 0;
}
}

EngineTraits traitsOf(EngineKind engine)
{
    switch (engine) {
    case EngineKind::Stockfish:
        return {.name = u"Stockfish 19"_s, .file = programFile(u"engines/stockfish-windows-x86-64-universal.exe"_s),
                .lowestRating = 1000, .highestRating = StockfishHighest, .farthestVision = 8,
                .license = QUrl::fromLocalFile(programFile(u"licenses/Stockfish.txt"_s)),
                .source = QUrl(u"https://github.com/official-stockfish/Stockfish/releases/tag/sf_19"_s)};
    case EngineKind::Maia:
        return {.name = u"Maia-3"_s, .file = programFile(u"engines/maia.exe"_s),
                .lowestRating = 600, .highestRating = 2600, .evaluates = false,
                .license = QUrl::fromLocalFile(programFile(u"licenses/Maia-3.txt"_s)),
                .source = QUrl(u"https://github.com/CSSLab/maia3"_s)};
    case EngineKind::Ruby:
        break;
    }
    return {.name = QCoreApplication::translate("Engines", "Ruby Engine"), .file = programFile(u"engines/ruby.exe"_s),
            .lowestRating = 1000, .highestRating = 3000, .farthestVision = 8};
}

int processors()
{
    return std::max(1, QThread::idealThreadCount());
}

// Half of the processors, so that detection, the interface and the chess program itself stay quick.
int usualThreads()
{
    return std::clamp(processors() / 2, 1, 8);
}

int usualHash()
{
    MEMORYSTATUSEX memory{sizeof(memory)};
    GlobalMemoryStatusEx(&memory);
    const int share = int(memory.ullTotalPhys / (1024 * 1024) / 16);
    return std::clamp(std::min(32 * usualThreads(), share), 16, 512);
}

EngineSettings settingsOf(EngineKind engine, const QVariantMap& values)
{
    const EngineTraits traits = traitsOf(engine);
    const auto number = [&](const char* name) { return values.value(QLatin1StringView(name)).toInt(); };
    EngineSettings result;
    if (const int rating = number("rating"); rating > 0)
        result.rating = std::clamp(rating, traits.lowestRating, traits.highestRating);
    result.taste = {Taste::Style(std::clamp(number("style"), int(Taste::NoStyle), int(Taste::Aggressive))),
                    values["explainable"].toBool(), values["simpleWins"].toBool()};
    result.variety = std::clamp(number("variety"), 0, 100);
    result.vision = std::clamp(number("vision"), 0, traits.farthestVision);
    result.seconds = number("seconds");
    result.depth = number("depth");
    result.threads = number("threads") > 0 ? std::min(number("threads"), processors()) : usualThreads();
    result.hash = number("hash") > 0 ? number("hash") : usualHash();
    result.skill = std::clamp(number("skill"), 0, FullSkill);
    result.opponent = number("opponent");
    result.model = values["model"].toString();
    result.device = values["device"].toString();
    result.temperature = values["temperature"].toDouble();
    result.topShare = values["topShare"].toDouble();
    result.history = values["history"].toBool();
    return result;
}

bool holdsBack(EngineKind engine, const EngineSettings& settings)
{
    return engine != EngineKind::Maia && settings.rating > 0;
}

Taste tasteLeft(EngineKind engine, const EngineSettings& settings)
{
    Taste taste = settings.taste;
    if (engine == EngineKind::Ruby && taste.style != Taste::Balanced)
        taste.style = Taste::NoStyle;
    return taste;
}

EngineTask taskFor(EngineKind engine, const EngineSettings& settings, const Game& game, int wanted)
{
    const qsizetype possible = game.now().moves().size();
    EngineTask task;
    task.position = u"fen "_s + game.line.first().fen();
    if (!game.moves.isEmpty())
        task.position += u" moves"_s;
    for (const chess::Move& move : game.moves)
        task.position += u' ' + move.uci();
    task.lines = tasteLeft(engine, settings).any() ? std::max(wanted, Alternatives) : wanted;
    task.seconds = settings.seconds;
    task.depth = settings.depth;
    if (engine == EngineKind::Maia) {
        askMaia(task, settings, game.now());
    } else {
        task.options = {{u"Threads"_s, QString::number(settings.threads)}, {u"Hash"_s, QString::number(settings.hash)}};
        engine == EngineKind::Ruby ? askRuby(task, settings) : askStockfish(task, settings, wanted);
    }
    task.lines = std::min(task.lines, int(possible));
    return task;
}
