#include "Engines.h"
#include <QCoreApplication>
#include <QThread>
#include <algorithm>
#include <cmath>
#include <qt_windows.h>

using namespace Qt::StringLiterals;
using ruby::Habits;
using ruby::Humanization;
using ruby::Personality;
using ruby::Traits;

namespace {
constexpr int FullSkill = 20;
constexpr int PickedFrom = 4;
constexpr int StockfishLowest = 1320;
constexpr int StockfishHighest = 3190;
constexpr int Alternatives = 5;
constexpr int WideChoice = 8;
constexpr int MaiaSeconds = 20;
constexpr int LongEnough = 10;
constexpr int OpeningPieces = 26;
constexpr int MistakeDepth = 10;
constexpr int MostReplies = 12;
constexpr int ShortLine = 3;
constexpr int Farthest = 6;

enum Subject { Errors, Slip, Effort, Skill };

QString programFile(const QString& path)
{
    return QCoreApplication::applicationDirPath() + u'/' + path;
}

QString truth(bool value)
{
    return value ? u"true"_s : u"false"_s;
}

int skillAt(int rating)
{
    constexpr double PerLine = 57;
    if (rating < StockfishLowest)
        return int(std::lround((rating - StockfishLowest) / PerLine));
    const double e = double(rating - StockfishLowest) / (StockfishHighest - StockfishLowest);
    return int(std::clamp(((37.2473 * e - 40.8525) * e + 22.2943) * e - 0.311438, 0., FullSkill - 1.));
}

int skillOf(const EngineSettings& settings)
{
    return settings.rating > 0 ? skillAt(settings.rating) : settings.skill;
}

double weaknessOf(EngineKind engine, const EngineSettings& settings)
{
    constexpr int PerLook = 200;
    int rating = settings.rating;
    if (engine == EngineKind::Maia)
        rating = (rating > 0 ? rating : traitsOf(engine).highestRating) + PerLook * settings.lookAhead;
    if (engine == EngineKind::Stockfish && rating == 0 && settings.skill < FullSkill)
        for (rating = StockfishLowest; skillAt(rating) < settings.skill;)
            rating += 10;
    return ruby::weakness_of(rating, settings.depth);
}

double carelessness(const Humanization& habits, const Moment& moment)
{
    return 1 - habits.awareness / 100. * moment.situation.tactical;
}

bool slips(const Moment& moment)
{
    return moment.chance.about(Slip).uniform() < moment.condition.slips;
}

double formShown(const Humanization& habits, const Moment& moment)
{
    const double form = moment.condition.form;
    return form < 0 ? form * carelessness(habits, moment) : form;
}

double freedom(const Humanization& habits, const Moment& moment)
{
    constexpr double RoughnessAlike = 50;
    return std::min(moment.condition.roughness * carelessness(habits, moment) / RoughnessAlike, 1.);
}

double restlessness(const Humanization& habits)
{
    const double unsteady = (100 - habits.consistency) / 100., uneven = habits.unevenness / 100.;
    return unsteady * unsteady + uneven * uneven;
}

void askRuby(EngineTask& task, const EngineSettings& settings, const Persona& persona, const Moment& moment)
{
    const auto name = [](std::string_view text) { return QString::fromLatin1(text.data(), qsizetype(text.size())); };
    for (const ruby::Trait& trait : Traits)
        task.options << std::pair(name(trait.name), QString::number(persona.personality.*trait.value));
    for (const ruby::Habit& habit : Habits)
        task.options << std::pair(name(habit.name), QString::number(persona.habits.*habit.value - Humanization().*habit.value));
    task.options << std::pair(u"Personality Seed"_s, QString::number(persona.seed & INT_MAX));
    task.options << std::pair(u"UCI_LimitStrength"_s, truth(settings.rating > 0));
    if (settings.rating > 0) {
        task.options << std::pair(u"UCI_Elo"_s, QString::number(settings.rating));
        task.lines = std::max(task.lines, PickedFrom);
    }
    task.options << std::pair(u"Tactical Vision"_s, QString::number(settings.vision));
    for (const ruby::LapseSetting& setting : ruby::LapseSettings)
        task.options << std::pair(name(setting.name), QString::number(settings.lapses.*setting.value));
    if (moment.lapse.kind() != ruby::Lapse::None)
        task.lines = std::max(task.lines, 2);
}

void askStockfish(EngineTask& task, const EngineSettings& settings, const Humanization& habits, const Moment& moment, int wanted)
{
    if (settings.vision > 0) {
        task.glance = 2 * settings.vision - 1;
        task.lines = std::max(task.lines, Alternatives);
    }
    if (moment.lapse.kind() != ruby::Lapse::None) {
        task.lines = std::max(task.lines, moment.lapse.candidates());
        task.options << std::pair(u"Skill Level"_s, QString::number(FullSkill)) << std::pair(u"UCI_LimitStrength"_s, truth(false));
        if (settings.rating > 0)
            task.depth = settings.depth > 0 ? std::min(settings.depth, MistakeDepth) : MistakeDepth;
        return;
    }
    if (settings.rating == 0) {
        const double zeal = std::clamp(1.25 * moment.situation.demand() + 0.15 * moment.chance.about(Effort).normal(), 0.1, 1.);
        task.seconds *= 1 - habits.timeVariation / 100. * (1 - zeal);
    }
    const int own = skillOf(settings);
    if (own == FullSkill) {
        task.options << std::pair(u"Skill Level"_s, QString::number(FullSkill)) << std::pair(u"UCI_LimitStrength"_s, truth(false));
        if (slips(moment))
            task.lines = std::max(task.lines, WideChoice);
        else if (ruby::roughness_at_best(moment.condition) > 0)
            task.lines = std::max(task.lines, Alternatives);
        return;
    }

    constexpr double FurtherMove = 0.45;
    constexpr double Mistake = 0.028;
    constexpr double Restlessness = 0.15;
    constexpr int SlipDepth = 3;
    constexpr double MostFurther = 4.5;
    const double alike = MostFurther * (1 - std::max(0, own) / double(FullSkill)) * freedom(habits, moment);
    const int further = int(alike + moment.chance.about(Errors).uniform());
    const int shown = std::max(0, wanted - PickedFrom - std::max(0, -own) - further);
    const double toll = Mistake * habits.mistakes + Restlessness * restlessness(habits);
    const double today = own + formShown(habits, moment) - slips(moment) * SlipDepth + toll + FurtherMove * (further + shown);
    const int skill = std::min(int(std::floor(today + moment.chance.about(Skill).uniform())), FullSkill - 1);
    task.lines = std::max(wanted, PickedFrom + std::max(0, -skill) + further);
    task.options << std::pair(u"Skill Level"_s, QString::number(std::max(0, skill)))
                 << std::pair(u"UCI_LimitStrength"_s, truth(settings.rating > 0 && skill == own));
    if (settings.rating > 0) {
        task.options << std::pair(u"UCI_Elo"_s, QString::number(std::max(settings.rating, StockfishLowest)));
        task.depth = std::min(settings.depth > 0 ? settings.depth : INT_MAX, 1 + std::max(0, skill));
    }
}

void askMaia(EngineTask& task, const EngineSettings& settings, const Persona& persona, const Moment& moment,
             const chess::Position& now)
{
    constexpr double Doubling = 200;
    constexpr int SlipDepth = 600;
    constexpr double Drawing = 350;
    constexpr double Restlessness = 180;
    constexpr double SlipFreedom = 0.8;
    const EngineTraits traits = traitsOf(EngineKind::Maia);
    const Humanization& habits = persona.habits;
    const int rating = settings.rating > 0 ? settings.rating : traits.highestRating;
    const double drawing = std::max(std::pow(habits.imperfection / 100., 3) - std::pow(settings.temperature, 3), 0.);
    const double toll = Drawing * drawing + Restlessness * std::pow(restlessness(habits), 2) + SlipDepth * habits.mistakes / 100.;
    const double price = 1 + std::max(rating - 1500, 0) / 800.;
    const double form = Doubling * formShown(habits, moment) + price * toll - slips(moment) * SlipDepth;
    const int today = std::clamp(rating + int(std::lround(form)), traits.lowestRating, traits.highestRating);
    const bool opening = 64 - std::count(now.squares.begin(), now.squares.end(), '.') >= OpeningPieces;
    const double temperature = std::max({settings.temperature, freedom(habits, moment), slips(moment) ? SlipFreedom : 0.,
                                         opening ? settings.variety / 100. : 0.});
    task.options = {{u"Model"_s, settings.model}, {u"Device"_s, settings.device},
                    {u"Threads"_s, QString::number(settings.threads)}, {u"SelfElo"_s, QString::number(today)},
                    {u"OppoElo"_s, QString::number(settings.opponent > 0 ? settings.opponent : rating)},
                    {u"Temperature"_s, QString::number(temperature, 'g', 3)}, {u"TopP"_s, QString::number(settings.topShare)},
                    {u"History"_s, truth(settings.history)},
                    {u"Seed"_s, QString::number(moment.chance.about(Errors).bits() >> 33)},
                    {u"Look Ahead"_s, QString::number(settings.lookAhead)}};
    task.seconds = MaiaSeconds;
    task.depth = 0;
    if (habits.guard > 0 && habits != Humanization{})
        task.lines = std::max(task.lines, 2);
    if (moment.lapse.kind() != ruby::Lapse::None) {
        task.lines = std::max(task.lines, std::min(moment.lapse.candidates(), MostReplies));
        task.depth = ShortLine;
    }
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
                .lowestRating = 600, .highestRating = 2600, .leastDepth = 0, .greatestDepth = Farthest, .evaluates = false,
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
    const auto take = [&values](std::string_view name, int& target, int least, int most) {
        if (const auto value = values.constFind(keyOf(name)); value != values.constEnd())
            target = std::clamp(value->toInt(), least, most);
    };
    EngineSettings result;
    if (const int rating = number("rating"); rating > 0)
        result.rating = std::clamp(rating, traits.lowestRating, traits.highestRating);

    result.style = ruby::Style(std::clamp(number("style"), 0, int(ruby::StyleNames.size()) - 1));
    Personality& personality = result.persona.personality;
    personality = ruby::personality_of(result.style);
    if (result.style != ruby::Style::None)
        for (const ruby::Trait& trait : Traits)
            take(trait.name, personality.*trait.value, trait.least, 100);
    const size_t humanness = size_t(std::max(0, number("humanization")));
    Humanization& habits = result.persona.habits;
    if (humanness < ruby::HumannessNames.size())
        habits = ruby::humanization_of(ruby::Humanness(humanness));
    else
        for (const ruby::Habit& habit : Habits)
            take(habit.name, habits.*habit.value, 0, habit.most);
    if (engine == EngineKind::Maia)
        habits.timeVariation = 0;

    const size_t level = size_t(std::max(0, number("variation")));
    result.variation.amount = level < Variation::Levels.size() ? Variation::Levels[level] : std::clamp(number("variationAmount"), 0, 100);
    take("variationEvery", result.variation.every, 0, 100);
    result.variation.seed = quint32(std::max(1, number("seed")));
    result.variation.since = number("since");

    MoveTiming& timing = result.timing;
    const auto seconds = [&values](const char* name, double usual) { return std::clamp(values.value(QLatin1StringView(name), usual).toDouble(), 0., 600.); };
    timing.countdown = values["countdown"].toBool();
    timing.display = number("countdownDisplay") == MoveTiming::Immediate ? MoveTiming::Immediate : MoveTiming::Delayed;
    timing.automatic = values.value(u"automaticDelay"_s, true).toBool();
    timing.pace = MoveTiming::Pace(std::clamp(values.value(u"pace"_s, MoveTiming::Natural).toInt(), int(MoveTiming::Instant), int(MoveTiming::Slow)));
    timing.seconds = seconds("delay", timing.seconds);
    timing.least = seconds("shortestDelay", timing.least);
    timing.most = seconds("longestDelay", timing.most);

    result.explainable = values["explainable"].toBool();
    result.simpleWins = values["simpleWins"].toBool();
    result.variety = std::clamp(number("variety"), 0, 100);
    result.vision = std::clamp(number("vision"), 0, traits.farthestVision);
    result.seconds = number("seconds");
    result.depth = number("depth");
    result.threads = number("threads") > 0 ? std::min(number("threads"), processors()) : usualThreads();
    result.hash = number("hash") > 0 ? number("hash") : usualHash();
    result.skill = std::clamp(number("skill"), 0, FullSkill);
    result.floating.on = values["floating"].toBool();
    if (result.floating.on) {
        result.floating.mode = number("floatingMode") == FloatingStrength::Rating ? FloatingStrength::Rating : FloatingStrength::Depth;
        const auto rows = values[result.floating.mode == FloatingStrength::Rating ? "ratingRanges" : "depthRanges"].toList();
        result.floating.ranges = strengthTable(engine, result.floating.mode, rows).ranges();
    }

    ruby::Lapses& lapses = result.lapses;
    if (number("liveHumanization") == int(LiveHumanization::Instant)) {
        const Severity severity = Severity(std::clamp(number("mistakeSeverity"), 0, int(Severity::Custom)));
        take("mistakeChance", lapses.chance, 0, 100);
        take("inaccuracyFrequency", lapses.inaccuracies, 0, 100);
        take("blunderChance", lapses.blunders, 0, 100);
        take("mistakeProtection", lapses.protection, 0, 3);
        take("maximumLoss", lapses.limit, 0, 2000);
        std::tie(lapses.least, lapses.most) = rangeOf(severity);
        if (severity == Severity::Custom) {
            take("leastMistake", lapses.least, 10, 1000);
            take("greatestMistake", lapses.most, lapses.least, 1000);
        }
    } else if (number("liveHumanization") == int(LiveHumanization::Fluid)) {
        const Fluidity fluidity = Fluidity(std::clamp(number("fluidity"), 0, int(Fluidity::Custom)));
        lapses = fluidOf(fluidity);
        if (fluidity == Fluidity::Custom) {
            take("fluidIntensity", lapses.fluid, 1, 100);
            take("fluidAdaptation", lapses.adaptation, 0, 100);
            take("fluidComplexity", lapses.complexity, 0, 100);
            take("fluidProtection", lapses.protection, 0, 3);
            take("fluidMildest", lapses.least, 10, 1000);
            take("fluidGravest", lapses.most, lapses.least, 1000);
            take("fluidLeastChance", lapses.fewest, 0, 100);
            take("fluidGreatestChance", lapses.frequent, lapses.fewest, 100);
        }
    }
    result.opponent = number("opponent");
    result.model = values["model"].toString();
    result.device = values["device"].toString();
    result.temperature = values["temperature"].toDouble();
    result.topShare = values["topShare"].toDouble();
    result.history = values["history"].toBool();
    return result;
}

StrengthTable strengthTable(EngineKind engine, FloatingStrength::Mode mode, const QVariantList& rows)
{
    const EngineTraits traits = traitsOf(engine);
    return mode == FloatingStrength::Rating ? strengthTable(rows, traits.lowestRating, traits.highestRating)
                                            : strengthTable(rows, traits.leastDepth, traits.greatestDepth);
}

std::pair<int, int> rangeOf(Severity severity)
{
    switch (severity) {
    case Severity::VerySubtle: return {15, 40};
    case Severity::Mild: return {30, 80};
    case Severity::Significant: return {100, 250};
    case Severity::Severe: return {200, 500};
    case Severity::Moderate:
    case Severity::Custom: break;
    }
    return {60, 150};
}

ruby::Lapses fluidOf(Fluidity fluidity)
{
    switch (fluidity) {
    case Fluidity::Light:
        return {.least = 15, .most = 120, .protection = 2, .fluid = 30, .adaptation = 50, .complexity = 50, .fewest = 0, .frequent = 20};
    case Fluidity::Pronounced:
        return {.least = 25, .most = 400, .protection = 1, .fluid = 85, .adaptation = 60, .complexity = 60, .fewest = 4, .frequent = 60};
    case Fluidity::Balanced:
    case Fluidity::Custom: break;
    }
    return {.least = 20, .most = 220, .protection = 1, .fluid = 55, .adaptation = 50, .complexity = 50, .fewest = 0, .frequent = 35};
}

EngineSettings settingsAt(EngineKind engine, EngineSettings settings, int move)
{
    const FloatingStrength floating = std::exchange(settings.floating, {});
    const auto range = floating.at(move);
    if (!range)
        return settings;
    if (engine == EngineKind::Maia && floating.mode == FloatingStrength::Depth) {
        settings.lookAhead = range->value;
        return settings;
    }
    const bool rated = floating.mode == FloatingStrength::Rating;
    settings.rating = rated ? range->value : 0;
    settings.depth = rated ? 0 : range->value;
    settings.skill = FullSkill;
    return settings;
}

Moment momentOf(EngineKind engine, const EngineSettings& settings, const Persona& persona, const Game& game)
{
    return momentOf(game, persona, settings.lapses, weaknessOf(engine, settings));
}

bool holdsBack(EngineKind engine, const EngineSettings& settings, const Persona& persona, const Moment& moment)
{
    return moment.lapse.kind() != ruby::Lapse::None
        || (engine != EngineKind::Maia && (settings.rating > 0 || persona.habits != Humanization{}));
}

Taste tasteLeft(EngineKind engine, const EngineSettings& settings, const Persona& persona, const Moment& moment)
{
    Taste taste{.explainable = settings.explainable, .simpleWins = settings.simpleWins};
    if (engine != EngineKind::Ruby)
        taste.personality = ruby::showing(ruby::inclined(persona.personality, persona.habits.risk), moment.condition.mood);
    return taste;
}

Leeway leewayLeft(EngineKind engine, const EngineSettings& settings, const Persona& persona, const Moment& moment)
{
    const Humanization& habits = persona.habits;
    Leeway leeway{.lapse = moment.lapse, .own = engine == EngineKind::Ruby};
    if (engine == EngineKind::Ruby || habits == Humanization{})
        return leeway;
    if (habits.guard > 0)
        leeway.most = 40 + (engine == EngineKind::Maia ? 3.2 : 3.6) * (100 - habits.guard);
    if (engine == EngineKind::Maia)
        return leeway;
    if (const int skill = skillOf(settings); skill < FullSkill) {
        leeway.most += 8 * (FullSkill - skill);
        return leeway;
    }
    leeway.error = ruby::roughness_at_best(moment.condition) * carelessness(habits, moment);
    leeway.slip = slips(moment);
    leeway.sense = habits.awareness / 100.;
    leeway.chance = moment.chance.about(Errors);
    return leeway;
}

EngineTask taskFor(EngineKind engine, const EngineSettings& settings, const Persona& persona, const Moment& moment,
                   const Game& game, int wanted)
{
    const qsizetype possible = game.now().moves().size();
    EngineTask task;
    task.position = u"fen "_s + game.line.first().fen();
    if (!game.moves.isEmpty())
        task.position += u" moves"_s;
    for (const chess::Move& move : game.moves)
        task.position += u' ' + move.uci();
    task.lines = tasteLeft(engine, settings, persona, moment).any() ? std::max(wanted, Alternatives) : wanted;
    task.depth = settings.depth;
    const bool open = settings.seconds <= 0 && settings.depth <= 0;
    task.seconds = open && holdsBack(engine, settings, persona, moment) ? LongEnough : settings.seconds;
    if (engine == EngineKind::Maia) {
        askMaia(task, settings, persona, moment, game.now());
    } else {
        task.options = {{u"Threads"_s, QString::number(settings.threads)}, {u"Hash"_s, QString::number(settings.hash)}};
        engine == EngineKind::Ruby ? askRuby(task, settings, persona, moment) : askStockfish(task, settings, persona.habits, moment, wanted);
    }
    task.lines = std::min(task.lines, int(possible));
    if (engine == EngineKind::Stockfish && moment.lapse.kind() != ruby::Lapse::None && skillOf(settings) < FullSkill) {
        Moment usual = moment;
        usual.lapse = {};
        EngineTask before = taskFor(engine, settings, persona, usual, game, wanted);
        before.seconds = task.seconds /= 2;
        task.before = std::make_shared<const EngineTask>(std::move(before));
    }
    return task;
}
