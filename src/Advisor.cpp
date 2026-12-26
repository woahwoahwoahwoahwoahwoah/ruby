#include "Advisor.h"
#include <QQmlEngine>
#include <QSettings>
#include <algorithm>
#include <bit>
#include <limits>

using namespace Qt::StringLiterals;
using chess::Move;
using chess::Position;

namespace {
constexpr qint64 FirstLook = 250;
constexpr qint64 SecondLook = 700;
constexpr qint64 PromotionLook = 6000;
constexpr qint64 HeldInHand = 10000;
constexpr qint64 MarkLook = 400;
constexpr qint64 SilentFor = 400;
constexpr int LookAgain = 50;
constexpr float SurePiece = 0.65f;
constexpr float SureEmpty = 0.5f;
constexpr int SquaresNamed = 4;
constexpr int UsefulDepth = 8;
constexpr int UsefulAfter = 350;
constexpr int LineLength = 8;
constexpr int Tick = 100;
constexpr auto MatchesKey = "matches"_L1;
static_assert(size_t(Advisor::Humanness::Custom) == ruby::HumannessNames.size());
static_assert(size_t(Advisor::Level::Custom) == Variation::Levels.size());

QString scoreText(const EngineScore& score, bool whiteToMove)
{
    const int value = whiteToMove ? score.value : -score.value;
    const QString sign = value > 0 ? u"+"_s : value < 0 ? u"\u2212"_s : QString();
    return sign + (score.mate ? u"M"_s + QString::number(std::abs(value)) : QString::number(std::abs(value) / 100., 'f', 2));
}
}

Advisor::Advisor(Session* session, QObject* parent)
    : QObject(parent), m_session(session), m_engine(new UciEngine), m_program{0, m_traits.name, m_traits.file, {}},
      m_chooser(QCoreApplication::applicationDirPath() + u"/engines/ruby.bin"_s)
{
    m_matchesBefore = m_match = QSettings().value(MatchesKey).toInt();
    m_clock.start();
    m_again.setSingleShot(true);
    m_tick.setInterval(Tick);
    connect(&m_again, &QTimer::timeout, this, &Advisor::observe);
    connect(&m_tick, &QTimer::timeout, this, &Advisor::tick);
    connect(session, &Session::observed, this, &Advisor::observe);
    connect(session, &Session::stateChanged, this, [this] {
        operate();
        observe();
    });

    connect(&m_explainer, &Explainer::explained, this, [this] {
        if (state() == Showing)
            present();
    });

    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { onEngine([](UciEngine* engine) { engine->close(); }); });

    m_engine->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_engine, &QObject::deleteLater);
    connect(m_engine, &UciEngine::reported, this, &Advisor::receive);
    connect(m_engine, &UciEngine::ready, this, [this](quint64 program) {
        if (program != m_program.id)
            return;
        m_ready = true;
        m_session->activity()->record(ActivityModel::System, tr("%1 is ready").arg(m_traits.name),
                                      m_traits.evaluates ? tr("Threads: %1, hash: %2 MB").arg(m_settings.threads).arg(m_settings.hash)
                                                         : m_model);
        observe();
    });
    connect(m_engine, &UciEngine::remarked, this, [this](quint64 program, const QString& remark) {
        if (program == m_program.id)
            hear(remark);
    });
    connect(m_engine, &UciEngine::interrupted, this, [this](quint64 program, const QString& reason) {
        if (program != m_program.id)
            return;
        m_ready = false;
        m_session->activity()->record(ActivityModel::System, reason, tr("Starting it again"));
        observe();
    });
    connect(m_engine, &UciEngine::failed, this, [this](quint64 program, const QString& reason) {
        if (program != m_program.id)
            return;
        m_ready = false;
        m_failure = reason;
        m_search = None;
        m_session->activity()->record(ActivityModel::System, tr("Advisor failed"), reason);
        emit m_session->notice(Session::Problem, tr("Advisor failed"), reason);
        observe();
    });
    m_thread.start();
}

Advisor::~Advisor()
{
    onEngine([](UciEngine* engine) { engine->close(); }, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}

Advisor* Advisor::create(QQmlEngine* qml, QJSEngine*)
{
    return new Advisor(qml->singletonInstance<Session*>("Ruby", "Session"));
}

template<class Work>
void Advisor::onEngine(Work work, Qt::ConnectionType type)
{
    QMetaObject::invokeMethod(m_engine, [engine = m_engine, work] { work(engine); }, type);
}

EngineKind Advisor::kindOf(int engine)
{
    return engine == Stockfish || engine == Maia ? EngineKind(engine) : EngineKind::Ruby;
}

QVariantMap Advisor::traitsOf(int engine)
{
    const EngineTraits traits = ::traitsOf(kindOf(engine));
    return {{"name", traits.name}, {"lowestRating", traits.lowestRating}, {"highestRating", traits.highestRating},
            {"leastDepth", traits.leastDepth}, {"greatestDepth", traits.greatestDepth},
            {"farthestVision", traits.farthestVision}, {"evaluates", traits.evaluates},
            {"license", traits.license}, {"source", traits.source}};
}

QVariantMap Advisor::profileOf(int style)
{
    const ruby::Personality personality = ruby::personality_of(ruby::Style(std::clamp<int>(style, NoStyle, Practical)));
    QVariantMap parts;
    for (const ruby::Trait& trait : ruby::Traits)
        parts[keyOf(trait.name)] = personality.*trait.value;
    return parts;
}

QVariantMap Advisor::habitsOf(int humanness)
{
    const int strongest = int(ruby::HumannessNames.size()) - 1;
    const ruby::Humanization habits = ruby::humanization_of(ruby::Humanness(std::clamp(humanness, 0, strongest)));
    QVariantMap parts;
    for (const ruby::Habit& habit : ruby::Habits)
        parts[keyOf(habit.name)] = habits.*habit.value;
    return parts;
}

QVariantMap Advisor::fluidOf(int fluidity)
{
    const ruby::Lapses fluid = ::fluidOf(::Fluidity(fluidity));
    return {{"fluidIntensity", fluid.fluid}, {"fluidAdaptation", fluid.adaptation}, {"fluidComplexity", fluid.complexity},
            {"fluidProtection", fluid.protection}, {"fluidMildest", fluid.least}, {"fluidGravest", fluid.most},
            {"fluidLeastChance", fluid.fewest}, {"fluidGreatestChance", fluid.frequent}};
}

QVariantMap Advisor::rangeOf(int severity)
{
    const auto [least, most] = ::rangeOf(::Severity(severity));
    return {{"leastMistake", least}, {"greatestMistake", most}};
}

QVariantMap Advisor::tableOf(int engine, int mode, const QVariantList& rows)
{
    const StrengthTable table = strengthTable(kindOf(engine), mode == int(Floating::Rating) ? FloatingStrength::Rating : FloatingStrength::Depth, rows);
    QVariantList told;
    for (const StrengthRow& row : table.rows)
        told << QVariantMap{{"moves", row.range ? row.range->moves() : QString()}, {"fault", row.fault}, {"note", row.note}};
    return {{"rows", told}, {"ranges", table.ranges().size()}, {"rest", table.rest}, {"next", table.next}};
}

void Advisor::setConfig(const QVariantMap& config)
{
    if (m_config == config)
        return;
    m_config = config;
    const bool enabled = config.value("enabled").toBool();
    const int wanted = config.value("several").toBool() ? std::clamp(config.value("candidates").toInt(), 1, 5) : 1;
    const EngineKind engine = kindOf(config.value("engine").toInt());
    std::optional<Explanation::Detail> detail;
    if (config.value("explain").toBool())
        detail = Explanation::Detail(std::clamp<int>(config.value("detail").toInt(), Explanation::Brief, Explanation::Detailed));
    EngineSettings settings = settingsOf(engine, config.value("play").toMap());
    if (engine != m_employed)
        employ(engine);
    if (settings.variety != m_settings.variety)
        m_bookMove.clear();
    const bool timed = m_settings.timing != settings.timing;
    const EngineSettings applied = settingsAt(engine, settings, m_position ? m_position->fullmoves : 1);
    m_applied.timing = settings.timing;
    if (enabled != m_enabled || wanted != m_wanted || applied != m_applied)
        m_search = None;
    m_enabled = enabled;
    m_wanted = wanted;
    m_settings = settings;
    m_applied = applied;
    const bool retell = detail != m_explainer.detail();
    m_explainer.setDetail(detail);
    emit configChanged();
    emit personaChanged();
    emit appliedChanged();
    emit ticked();
    operate();
    observe();
    if (!m_settings.timing.countdown) {
        showNow();
    } else if (timed && m_counting) {
        schedule();
        if (m_seen && (state() == Thinking || state() == Waiting || state() == Showing))
            advise();
    }
    if (retell && state() == Showing)
        present();
}

void Advisor::operate()
{
    if (!m_enabled) {
        onEngine([](UciEngine* engine) { engine->close(); });
        m_ready = false;
        m_session->forgetSides();
    } else if (m_session->running() && m_failure.isEmpty()) {
        Game start;
        start.line << Position::initial();
        const EngineSettings first = settingsAt(m_employed, m_settings, 1);
        const Persona persona = varied(first.persona, first.variation, int(m_employed), m_match);
        m_program.options = taskFor(m_employed, first, persona, momentOf(m_employed, first, persona, start), start, m_wanted).options;
        onEngine([program = m_program](UciEngine* engine) { engine->open(program); });
    }
}

void Advisor::employ(EngineKind engine)
{
    onEngine([](UciEngine* engine) { engine->close(); });
    leave();
    m_employed = engine;
    m_traits = ::traitsOf(engine);
    m_program = {++m_task, m_traits.name, m_traits.file, {}};
    m_failure.clear();
    m_ready = false;
    m_calculation = 0;
    m_model.clear();
    emit modelChanged();
}

void Advisor::hear(const QString& remark)
{
    if (m_employed != EngineKind::Maia)
        return;
    if (remark.startsWith(u"using ")) {
        const QString model = remark.section(u' ', 1, 1);
        m_model = remark.endsWith(u"GPU") ? tr("%1 on the graphics card").arg(model) : tr("%1 on the processor").arg(model);
        emit modelChanged();
    } else if (remark.startsWith(u"error ")) {
        m_trouble = remark.sliced(6);
        m_model.clear();
        emit modelChanged();
    } else {
        m_session->activity()->record(ActivityModel::System, m_traits.name, remark);
        emit m_session->notice(Session::Neutral, m_traits.name, remark);
    }
}

void Advisor::retry()
{
    m_failure.clear();
    m_search = None;
    operate();
    observe();
}

Advisor::Side Advisor::turn() const
{
    return state() < Thinking || !m_position ? Unknown : m_position->whiteToMove ? White : Black;
}

QString Advisor::fen() const
{
    return turn() == Unknown ? QString() : m_position->fen();
}

void Advisor::chooseSide(Side side)
{
    const Session::Focus seen = m_session->focus();
    if (!m_enabled || !seen.steady || side == Unknown || side == m_told.side)
        return;
    Sight sight = sightOf(seen);
    sight.whiteBelow = side == White;
    QString fault = doubts(seen);
    if (!fault.isEmpty() || m_tracker.begin(sight, fault) == GameTracker::Impossible)
        emit m_session->notice(Session::Neutral, tr("The side was not changed"), fault);
    observe();
}

void Advisor::chooseTurn(Side side)
{
    if (!m_seen || !m_tracker.game() || side == Unknown)
        return;
    if (!m_tracker.setTurn(side == White, true)) {
        Position other = m_tracker.game()->now();
        other.whiteToMove = side == White;
        emit m_session->notice(Session::Neutral, tr("That side cannot be to move"), other.fault());
    }
    observe();
}

bool Advisor::chooseMove(int number)
{
    if (!m_seen || !m_tracker.setMove(number))
        return false;
    observe();
    return true;
}

Sight Advisor::sightOf(const Session::Focus& seen)
{
    return {seen.reading.labels, seen.reading.ground, seen.fixedSide ? seen.fixedSide : seen.apparentSide};
}

qint64 Advisor::patience(const Session::Focus& seen) const
{
    if (GameTracker::isStart(seen.reading.labels))
        return 0;
    if (!m_tracker.game() || seen.board != m_board)
        return FirstLook;
    if (std::any_of(m_legal.begin(), m_legal.end(), [](const Move& move) { return move.promotion; })) {
        const chess::Squares known = chess::oriented(m_position->squares, m_whiteBelow);
        unsigned files = 0;
        for (int i = 0; i < 64; ++i)
            files |= (known[i] != seen.reading.labels[i]) << i % 8;
        if (std::popcount(files) <= 2)
            return PromotionLook;
    }
    return SecondLook;
}

void Advisor::observe()
{
    m_again.stop();
    const Session::Focus seen = m_session->focus();
    if (!m_enabled || !m_session->running() || !seen.board) {
        halt();
        lookAway();
        m_lostAt = -1;
        if (!m_enabled)
            say(Off, tr("Advisor is off"), tr("Turn it on to see the moves %1 recommends.").arg(m_traits.name));
        else if (!m_session->running())
            say(Idle, tr("Detection is off"), tr("Start detection and open a game to get advice from %1.").arg(m_traits.name));
        else
            say(NoBoard, tr("No board on screen"), tr("Advice from %1 appears as soon as a board is found.").arg(m_traits.name));
        return;
    }
    if (m_fixedSide != seen.fixedSide) {
        m_fixedSide = seen.fixedSide;
        m_tracker.reread();
        m_unexplained.reset();
    }

    const qint64 now = m_clock.elapsed();
    auto match = seen.present ? m_tracker.compare(seen.reading.labels) : GameTracker::Differs;
    if (match == GameTracker::Lifted || match == GameTracker::Held) {
        if (m_liftedAt < 0)
            m_liftedAt = now;
        if (seen.board != m_board || now - m_liftedAt >= HeldInHand)
            match = GameTracker::Differs;
    } else {
        m_liftedAt = -1;
    }
    if (match != GameTracker::Differs && ((m_seen && seen.board == m_board) || seen.steady)) {
        const auto marked = match == GameTracker::Same && seen.steady ? m_tracker.markedTurn(sightOf(seen)) : std::nullopt;
        if (!marked || (m_tracker.game()->turnKnown && *marked == m_tracker.game()->now().whiteToMove))
            m_markedAt = -1;
        else if (m_markedAt < 0)
            m_markedAt = now;
        else if (now - m_markedAt >= MarkLook && m_tracker.setTurn(*marked))
            m_markedAt = -1;
        adopt(seen);
        if (m_markedAt >= 0 || m_liftedAt >= 0)
            m_again.start(LookAgain);
        return;
    }

    lookAway();
    m_markedAt = -1;
    if (match == GameTracker::Lifted) {
        m_lostAt = -1;
    } else {
        if (m_lostAt < 0)
            m_lostAt = now;
        if (seen.steady && m_unexplained != seen.reading.labels) {
            if (m_tracker.follow(seen.reading.labels, seen.fixedSide)) {
                adopt(seen);
                return;
            }
            m_unexplained = seen.reading.labels;
        }
        if (seen.steady && now - m_lostAt >= patience(seen)) {
            begin(seen);
            return;
        }
    }
    if (now - std::max(m_lostAt, m_liftedAt) >= SilentFor || state() < Thinking)
        say(Reading, tr("Reading the position"), tr("Waiting for the board to hold still."));
    m_again.start(LookAgain);
}

void Advisor::lookAway()
{
    if (!std::exchange(m_seen, false))
        return;
    emit movesChanged();
}

QString Advisor::doubts(const Session::Focus& seen)
{
    QStringList squares;
    for (int i = 0; i < 64; ++i)
        if (seen.reading.confidence[i] < (seen.reading.labels[i] == '.' ? SureEmpty : SurePiece))
            squares << BoardModel::squareName(i, seen.shownSide);
    if (squares.size() > SquaresNamed)
        return tr("%n squares are hard to read.", nullptr, int(squares.size()));
    return squares.isEmpty() ? QString() : tr("Hard to read: %1.").arg(squares.join(u", "_s));
}

void Advisor::begin(const Session::Focus& seen)
{
    QString fault = doubts(seen);
    const auto start = fault.isEmpty() ? m_tracker.begin(sightOf(seen), fault) : GameTracker::Impossible;
    if (start == GameTracker::Begun) {
        adopt(seen);
        return;
    }
    halt();
    if (start == GameTracker::SideUnknown)
        say(AskSide, tr("Which side is at the bottom?"), tr("Too few pieces are left to show it."));
    else
        say(Unclear, tr("Position unclear"), fault);
}

void Advisor::adopt(const Session::Focus& seen)
{
    const Game& game = *m_tracker.game();
    const bool settled = m_seen && m_board == seen.board && state() >= Thinking;
    const bool moved = !game.turnKnown || m_position != game.now();
    if (moved)
        leave();
    meet(game.match);
    m_session->setSide(seen.board, game.whiteBelow);
    m_seen = true;
    m_lostAt = -1;
    m_board = seen.board;
    m_unexplained.reset();
    if (!game.turnKnown) {
        halt();
        say(AskTurn, tr("Whose move is it?"), tr("The board does not show it. The next move played will settle it as well."));
        return;
    }
    if (moved) {
        m_position = game.now();
        m_legal = m_position->moves();
        m_search = None;
        m_arrived = m_clock.elapsed();
        m_counting = m_settings.timing.countdown;
    } else if (settled && m_whiteBelow == game.whiteBelow && m_search != None) {
        return;
    }
    m_whiteBelow = game.whiteBelow;
    advise();
}

void Advisor::meet(int match)
{
    match += m_matchesBefore;
    if (match == m_match)
        return;
    m_match = match;
    m_strength.clear();
    if (QSettings settings; settings.value(MatchesKey).toInt() < match)
        settings.setValue(MatchesKey, match);
    m_search = None;
    emit personaChanged();
    if (m_settings.variation.amount > 0)
        m_session->activity()->record(ActivityModel::Advice, tr("%1 varies its personality").arg(m_traits.name),
                                      moods().isEmpty() ? tr("Close to the one set up") : moods().join(u", "_s));
}

QStringList Advisor::moods() const
{
    return moodsOf(m_settings.variation, int(m_employed), m_match);
}

void Advisor::leave()
{
    record();
    m_position.reset();
    m_legal.clear();
    m_bookMove.clear();
    m_report = {};
    m_choice = {};
    m_explainer.forget();
    m_moves.clear();
    m_delays.clear();
    m_statistics.clear();
    emit appliedChanged();
}

void Advisor::advise()
{
    const QString toMove = m_position->whiteToMove ? tr("White to move") : tr("Black to move");
    if (m_legal.isEmpty()) {
        halt();
        if (!m_position->inCheck(m_position->whiteToMove))
            say(Over, tr("Stalemate"), tr("The game is a draw."));
        else
            say(Over, tr("Checkmate"), m_position->whiteToMove ? tr("Black has won.") : tr("White has won."));
    } else if (!m_failure.isEmpty()) {
        say(Failed, tr("Advisor failed"), m_failure);
    } else {
        if (m_search == None)
            analyze();
        const QString progress = (m_search == Done ? tr("%1 has finished") : m_ready ? tr("%1 is analyzing") : tr("Starting %1"))
                                     .arg(m_traits.name);
        const bool found = !m_choice.lines.isEmpty();
        if (!found && m_search == Done && !m_trouble.isEmpty())
            say(Failed, tr("%1 cannot play").arg(m_traits.name), m_trouble);
        else if (!found && m_search == Done)
            say(Unclear, toMove, tr("%1 has no advice for this position.").arg(m_traits.name));
        else if (hidden())
            say(Waiting, toMove, tr("%1. Its move appears after the countdown.").arg(progress));
        else if (!found)
            say(Thinking, toMove, progress);
        else
            present();
    }
}

void Advisor::analyze()
{
    const Game& game = *m_tracker.game();
    m_applied = settingsAt(m_employed, m_settings, game.now().fullmoves);
    m_persona = varied(m_applied.persona, m_applied.variation, int(m_employed), m_match);
    m_moment = momentOf(m_employed, m_applied, m_persona, game);
    EngineTask task = taskFor(m_employed, m_applied, m_persona, m_moment, game, m_wanted);
    task.id = ++m_task;
    if (m_moment.lapse.kind() != ruby::Lapse::None)
        m_bookMove.clear();
    else if (m_bookMove.isEmpty() && m_applied.variety > 0 && m_traits.evaluates)
        m_bookMove = m_chooser.bookMove(game, m_applied.variety);
    if (const QString now = strength(); m_settings.floating.on && std::exchange(m_strength, now) != now)
        m_session->activity()->record(ActivityModel::Advice, tr("Strength of %1 set").arg(m_traits.name),
                                      tr("%1 from move %2").arg(now).arg(game.now().fullmoves));
    m_report = {};
    m_choice = m_chooser.choose(game, m_report, {}, {}, m_bookMove);
    m_recorded = false;
    m_trouble.clear();
    m_search = Running;
    m_asked = m_ready ? m_clock.elapsed() : -1;
    onEngine([task](UciEngine* engine) { engine->analyze(task); });
    schedule();
    emit appliedChanged();
}

void Advisor::schedule()
{
    if (!m_counting)
        return;
    m_delay = delayFor(m_employed, m_applied, m_moment, m_calculation);
    m_delays = hidden() ? QHash<QString, double>() : delaysFor(m_employed, m_applied, *m_tracker.game(), m_moment, m_calculation);
    m_tick.start();
    emit ticked();
}

void Advisor::tick()
{
    const double now = waited();
    const bool open = hidden()                 ? now < m_delay
                      : m_search == Running    ? now < m_settings.timing.most
                                               : std::ranges::any_of(m_moves, [now](const QVariant& move) { return now < move.toMap()["delay"].toDouble(); });
    if (open)
        emit ticked();
    else
        showNow();
}

double Advisor::waited() const
{
    return m_counting ? double(m_clock.elapsed() - m_arrived) / 1000 : std::numeric_limits<double>::infinity();
}

void Advisor::showNow()
{
    m_tick.stop();
    if (!std::exchange(m_counting, false))
        return;
    emit ticked();
    if (m_seen && state() == Waiting)
        advise();
}

void Advisor::halt()
{
    if (m_search != Running)
        return;
    m_search = None;
    onEngine([](UciEngine* engine) { engine->halt(); });
}

void Advisor::receive(const EngineReport& report)
{
    if (report.task != m_task || m_search != Running)
        return;
    if (report.finished) {
        m_search = Done;
        if (m_asked >= 0) {
            const double seconds = double(m_clock.elapsed() - m_asked) / 1000;
            m_calculation = m_calculation > 0 ? 0.7 * m_calculation + 0.3 * seconds : seconds;
            emit ticked();
        }
    } else if (holdsBack(m_employed, m_applied, m_persona, m_moment)) {
        return;
    }
    const auto legal = [this](const EngineLine& line) {
        const auto move = Move::fromUci(line.moves.first());
        return move && m_legal.contains(*move);
    };
    const auto sound = [&](const EngineReport& answer) { return !answer.lines.isEmpty() && std::ranges::all_of(answer.lines, legal); };
    const bool usable = sound(report) && (!report.before || sound(*report.before));
    if (usable && !report.finished && m_traits.evaluates) {
        const EngineLine& top = report.lines.first();
        const bool shallower = report.lines.size() == m_report.lines.size() && top.depth < m_report.lines.first().depth;
        if (shallower || (m_report.lines.isEmpty() && top.depth < UsefulDepth && top.elapsed < UsefulAfter))
            return;
    }
    if (usable) {
        m_report = report;
        m_choice = m_chooser.choose(*m_tracker.game(), report, tasteLeft(m_employed, m_applied, m_persona, m_moment),
                                    leewayLeft(m_employed, m_applied, m_persona, m_moment), m_bookMove);
        tally();
    }
    if (report.finished)
        emit appliedChanged();
    if (m_seen)
        advise();
}

void Advisor::record()
{
    if (m_moves.isEmpty() || m_choice.lines.isEmpty() || std::exchange(m_recorded, true))
        return;
    const QVariantMap first = m_moves.first().toMap();
    const EngineLine& line = m_choice.lines.first();
    const QString found = line.likelihood  ? tr("played by %1 of people").arg(scoreOf(line))
                        : line.depth > 0   ? tr("%1 at depth %2").arg(scoreOf(line)).arg(line.depth)
                                           : tr("from the opening book");
    m_session->activity()->record(ActivityModel::Advice, tr("Board %1: %2 recommended").arg(m_board).arg(first["san"].toString()),
                                  found + u"  "_s + first["line"].toString());
}

QString Advisor::scoreOf(const EngineLine& line) const
{
    if (line.likelihood)
        return *line.likelihood < 0.01 ? tr("<1%") : tr("%1%").arg(qRound(100 * *line.likelihood));
    return line.depth > 0 ? scoreText(line.score, m_position->whiteToMove) : tr("Book");
}

QString Advisor::strength() const
{
    if (m_employed == EngineKind::Maia) {
        const QString rating = tr("Elo %1").arg(m_applied.rating > 0 ? m_applied.rating : m_traits.highestRating);
        return m_applied.lookAhead == 0   ? rating
               : m_applied.lookAhead == 1 ? tr("%1, looking one half-move ahead").arg(rating)
                                          : tr("%1, looking %2 half-moves ahead").arg(rating).arg(m_applied.lookAhead);
    }
    if (m_applied.rating > 0)
        return tr("Elo %1").arg(m_applied.rating);
    const QString skill = m_employed == EngineKind::Stockfish && m_applied.skill < 20 ? tr("skill level %1").arg(m_applied.skill) : QString();
    if (m_applied.depth > 0)
        return tr("Depth %1").arg(m_applied.depth) + (skill.isEmpty() ? skill : u", "_s + skill);
    return skill.isEmpty() ? tr("Full strength") : skill.first(1).toUpper() + skill.sliced(1);
}

QVariantMap Advisor::applied() const
{
    const Game* game = m_position && state() >= Thinking && state() < Over ? m_tracker.game() : nullptr;
    QVariantMap told{{"strength", strength()}, {"move", game ? game->now().fullmoves : 0}, {"moveKnown", game && game->moveKnown}};
    if (!game)
        return told;
    if (const auto range = m_settings.floating.at(game->now().fullmoves))
        told["range"] = range->moves();
    if (m_search == Done && !m_report.lines.isEmpty()) {
        const EngineLine& top = m_report.lines.first();
        const bool looks = m_employed == EngineKind::Maia;
        if (const int reached = looks ? top.reach : top.depth; reached < (looks ? m_applied.lookAhead : m_applied.depth))
            told["reached"] = reached;
    }
    const ruby::Lapses& lapses = m_moment.lapses;
    if (!lapses.fluid)
        return told;
    static constexpr const char* Causes[][2] = {
        {QT_TR_NOOP("a complicated position"), QT_TR_NOOP("a simple position")}, {QT_TR_NOOP("the opening"), QT_TR_NOOP("the opening")},
        {QT_TR_NOOP("the endgame"), QT_TR_NOOP("the endgame")}, {QT_TR_NOOP("a king under pressure"), QT_TR_NOOP("safe kings")},
        {QT_TR_NOOP("a decided game"), QT_TR_NOOP("an open game")}, {QT_TR_NOOP("material just lost"), QT_TR_NOOP("material just won")},
        {QT_TR_NOOP("a forcing phase"), QT_TR_NOOP("a calm phase")}, {QT_TR_NOOP("a weaker spell"), QT_TR_NOOP("a stronger spell")},
        {QT_TR_NOOP("tactical protection"), QT_TR_NOOP("tactical protection")}};
    static_assert(std::size(Causes) == std::tuple_size_v<ruby::Influences>);
    constexpr double Noticeable = 0.15;
    QStringList more, fewer;
    for (size_t i = 0; i < std::size(Causes); ++i)
        if (const double by = m_moment.influences[i]; std::abs(by) >= Noticeable)
            (by > 0 ? more : fewer) << tr(Causes[i][by < 0]);
    told.insert({{"chance", lapses.chance}, {"inaccuracies", lapses.inaccuracies}, {"least", lapses.least}, {"most", lapses.most},
                 {"more", more}, {"fewer", fewer}});
    return told;
}

QString Advisor::reason() const
{
    const auto next = Move::fromUci(m_choice.lines.value(1).moves.value(0));
    const QString other = next ? m_position->san(*next) : QString();
    const bool limited = m_applied.rating > 0;
    const auto lapse = [&](const QString& what) {
        constexpr double Measurable = 5000;
        return what + u' ' + (m_choice.loss < Measurable ? tr("%1 is %2 pawns better.").arg(other).arg(m_choice.loss / 100, 0, 'f', 2)
                                                         : tr("%1 is far better.").arg(other));
    };
    switch (m_choice.reason) {
    case MoveChoice::EnginesBest: break;
    case MoveChoice::NoMistake: return tr("No mistake within the limits fits here.");
    case MoveChoice::Inaccuracy: return lapse(tr("An intentional inaccuracy."));
    case MoveChoice::Mistake: return lapse(tr("An intentional mistake."));
    case MoveChoice::Blunder: return lapse(tr("An intentional blunder."));
    case MoveChoice::HeldBack:
        return limited                                    ? tr("Chosen to play at %1.").arg(m_applied.rating)
               : m_persona.habits != ruby::Humanization{} ? tr("Chosen as a person might. The engine prefers %1.").arg(other)
                                                          : tr("Chosen for skill level %1.").arg(m_applied.skill);
    case MoveChoice::FromBook: return tr("From the opening book.");
    case MoveChoice::ShortSighted: return tr("Tactics beyond %n moves are overlooked.", nullptr, m_applied.vision);
    case MoveChoice::Inexact: return tr("Weighed roughly, as a person would. The engine prefers %1.").arg(other);
    case MoveChoice::Slip: return tr("An inaccuracy on purpose. The engine prefers %1.").arg(other);
    case MoveChoice::Spared: return tr("Blunder prevention kept %1 out.").arg(other);
    case MoveChoice::Clearer: return tr("Easier to understand than %1.").arg(other);
    case MoveChoice::SimplerWin: return tr("A simpler win than %1.").arg(other);
    case MoveChoice::InStyle: return tr("Fits the personality better than %1.").arg(other);
    }
    return {};
}

void Advisor::tally()
{
    m_statistics.clear();
    if (m_report.lines.isEmpty())
        return;
    const EngineLine& top = m_report.lines.first();
    const int reach = top.reach > 0 ? std::max(top.reach, top.depth) : 0;
    m_statistics = {{"depth", top.depth}, {"reach", reach}, {"elapsed", top.elapsed}, {"nodes", top.nodes},
                    {"speed", top.speed}, {"hashUse", top.hashUse}};
    if (const auto& outlook = m_choice.lines.first().outlook) {
        const auto [win, draw, loss] = *outlook;
        m_statistics.insert({{"whiteWins", m_position->whiteToMove ? win : loss}, {"draw", draw},
                             {"blackWins", m_position->whiteToMove ? loss : win}});
    }
    emit movesChanged();
}

void Advisor::present()
{
    const auto shown = [this](int square) {
        const int at = m_whiteBelow ? square : 63 - square;
        return QPoint(at % 8, at / 8);
    };
    m_explainer.explain(*m_tracker.game(), m_choice.lines, m_wanted, m_search == Done);
    QVariantList moves;
    for (qsizetype i = 0; i < std::min<qsizetype>(m_wanted, m_choice.lines.size()); ++i) {
        const EngineLine& line = m_choice.lines[i];
        const Explanation explanation = m_explainer.of(line.moves.first());
        QStringList played;
        Position at = *m_position;
        for (const QString& text : line.moves.first(std::min<qsizetype>(LineLength, line.moves.size()))) {
            const auto move = Move::fromUci(text);
            if (!move || !at.moves().contains(*move))
                break;
            played << at.san(*move);
            at = at.after(*move);
        }
        const Move first = *Move::fromUci(line.moves.first());
        moves << QVariantMap{{"rank", int(i + 1)},
                             {"san", played.takeFirst()},
                             {"line", played.join(u' ')},
                             {"score", scoreOf(line)},
                             {"explanation", explanation.text},
                             {"tactical", explanation.tactical},
                             {"delay", m_delays.value(line.moves.first())},
                             {"from", shown(first.from)},
                             {"to", shown(first.to)},
                             {"capture", m_position->squares[first.to] != '.'},
                             {"promotion", first.promotion ? QString(QLatin1Char(first.promotion)).toUpper() : QString()}};
    }
    m_moves = moves;
    if (m_search == Done)
        record();
    const QString why = reason();
    say(Showing, m_position->whiteToMove ? tr("White to move") : tr("Black to move"),
        (m_search == Running ? tr("%1 is analyzing") : tr("%1 has finished")).arg(m_traits.name) + (why.isEmpty() ? why : u". "_s + why));
    emit movesChanged();
}

void Advisor::say(State state, const QString& headline, const QString& detail)
{
    const Side side = state < AskTurn ? Unknown : m_tracker.game()->whiteBelow ? White : Black;
    const Told told{state, m_session->focus().board, headline, detail, m_position ? m_position->fen() : QString(), side};
    if (told == m_told)
        return;
    const bool wasShowing = std::exchange(m_told, told).state == Showing;
    emit changed();
    if (wasShowing && state != Showing)
        emit movesChanged();
}
