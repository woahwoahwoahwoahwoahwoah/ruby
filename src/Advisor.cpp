#include "Advisor.h"
#include <QQmlEngine>
#include <algorithm>
#include <bit>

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
    m_clock.start();
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &Advisor::observe);
    connect(session, &Session::observed, this, &Advisor::observe);
    connect(session, &Session::stateChanged, this, [this] {
        operate();
        observe();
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
            {"farthestVision", traits.farthestVision}, {"evaluates", traits.evaluates},
            {"license", traits.license}, {"source", traits.source}};
}

void Advisor::setConfig(const QVariantMap& config)
{
    if (m_config == config)
        return;
    m_config = config;
    m_enabled = config.value("enabled").toBool();
    m_wanted = config.value("several").toBool() ? std::clamp(config.value("candidates").toInt(), 1, 5) : 1;
    const EngineKind engine = kindOf(config.value("engine").toInt());
    const int variety = std::exchange(m_settings, settingsOf(engine, config.value("play").toMap())).variety;
    if (engine != m_employed)
        employ(engine);
    if (variety != m_settings.variety)
        m_bookMove.clear();
    m_search = None;
    emit configChanged();
    operate();
    observe();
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
        m_program.options = taskFor(m_employed, m_settings, start, m_wanted).options;
        onEngine([program = m_program](UciEngine* engine) { engine->open(program); });
    }
}

// Puts another engine to work. What the last one had found is dropped, since neither its evaluations nor
// its depths compare with those of the next.
void Advisor::employ(EngineKind engine)
{
    onEngine([](UciEngine* engine) { engine->close(); });
    leave();
    m_employed = engine;
    m_traits = ::traitsOf(engine);
    m_program = {++m_task, m_traits.name, m_traits.file, {}};
    m_failure.clear();
    m_ready = false;
    m_model.clear();
    emit modelChanged();
}

// Maia-3 says which model it has loaded, and what keeps it from doing as it was told.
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

Sight Advisor::sightOf(const Session::Focus& seen)
{
    return {seen.reading.labels, seen.reading.ground, seen.fixedSide ? seen.fixedSide : seen.apparentSide};
}

// A picture that no legal move explains may only be passing: a piece in motion, a menu, another window.
qint64 Advisor::patience(const Session::Focus& seen) const
{
    if (GameTracker::isStart(seen.reading.labels))
        return 0;
    if (!m_tracker.game() || seen.board != m_board)
        return FirstLook;
    // While a promotion is being decided, most sites lay the choice over one file.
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
        m_tracker = {};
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

// Nothing may be shown from here on until the board is seen to hold the position again.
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

// The board shows the position the tracker is at.
void Advisor::adopt(const Session::Focus& seen)
{
    const Game& game = *m_tracker.game();
    const bool settled = m_seen && m_board == seen.board && state() >= Thinking;
    const bool moved = !game.turnKnown || m_position != game.now();
    if (moved)
        leave();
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
    } else if (settled && m_whiteBelow == game.whiteBelow && m_search != None) {
        return;
    }
    m_whiteBelow = game.whiteBelow;
    advise();
}

void Advisor::leave()
{
    if (m_search != Done)
        record();
    m_position.reset();
    m_legal.clear();
    m_bookMove.clear();
    m_report = {};
    m_choice = {};
    m_moves.clear();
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
        if (!m_choice.lines.isEmpty())
            present();
        else if (m_search == Done && !m_trouble.isEmpty())
            say(Failed, tr("%1 cannot play").arg(m_traits.name), m_trouble);
        else if (m_search == Done)
            say(Unclear, toMove, tr("%1 has no advice for this position.").arg(m_traits.name));
        else
            say(Thinking, toMove, (m_ready ? tr("%1 is analyzing") : tr("Starting %1")).arg(m_traits.name));
    }
}

void Advisor::analyze()
{
    const Game& game = *m_tracker.game();
    EngineTask task = taskFor(m_employed, m_settings, game, m_wanted);
    task.id = ++m_task;
    if (m_bookMove.isEmpty() && m_settings.variety > 0 && m_traits.evaluates)
        m_bookMove = m_chooser.bookMove(game, m_settings.variety);
    m_report = {};
    m_choice = m_chooser.choose(game, m_report, {}, m_bookMove);
    m_trouble.clear();
    m_search = Running;
    onEngine([task](UciEngine* engine) { engine->analyze(task); });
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
    if (report.finished)
        m_search = Done;
    else if (holdsBack(m_employed, m_settings))
        return;
    const auto legal = [this](const EngineLine& line) {
        const auto move = Move::fromUci(line.moves.first());
        return move && m_legal.contains(*move);
    };
    const bool usable = !report.lines.isEmpty() && std::all_of(report.lines.begin(), report.lines.end(), legal);
    if (usable && !report.finished && m_traits.evaluates) {
        const EngineLine& top = report.lines.first();
        const bool shallower = report.lines.size() == m_report.lines.size() && top.depth < m_report.lines.first().depth;
        if (shallower || (m_report.lines.isEmpty() && top.depth < UsefulDepth && top.elapsed < UsefulAfter))
            return;
    }
    if (usable) {
        m_report = report;
        m_choice = m_chooser.choose(*m_tracker.game(), report, tasteLeft(m_employed, m_settings), m_bookMove);
    }
    if (m_seen)
        advise();
    if (report.finished)
        record();
}

void Advisor::record()
{
    if (m_moves.isEmpty())
        return;
    const QVariantMap first = m_moves.first().toMap();
    const EngineLine& line = m_choice.lines.first();
    const QString found = line.likelihood  ? tr("played by %1 of people").arg(scoreOf(line))
                        : line.depth > 0   ? tr("%1 at depth %2").arg(scoreOf(line)).arg(line.depth)
                                           : tr("from the opening book");
    m_session->activity()->record(ActivityModel::Advice, tr("Board %1: %2 recommended").arg(m_board).arg(first["san"].toString()),
                                  found + u"  "_s + first["line"].toString());
}

// The evaluation from White's side, or how likely people are to play the move.
QString Advisor::scoreOf(const EngineLine& line) const
{
    if (line.likelihood)
        return *line.likelihood < 0.01 ? tr("<1%") : tr("%1%").arg(qRound(100 * *line.likelihood));
    return line.depth > 0 ? scoreText(line.score, m_position->whiteToMove) : tr("Book");
}

// Why the recommended move is not simply the engine's first choice.
QString Advisor::reason() const
{
    const auto san = [this](qsizetype index) {
        const auto move = Move::fromUci(m_choice.lines.value(index).moves.value(0));
        return move ? m_position->san(*move) : QString();
    };
    switch (m_choice.reason) {
    case MoveChoice::EnginesBest: break;
    case MoveChoice::HeldBack:
        return m_settings.rating > 0 ? tr("Chosen to play at %1.").arg(m_settings.rating)
                                     : tr("Chosen for skill level %1.").arg(m_settings.skill);
    case MoveChoice::FromBook: return tr("From the opening book.");
    case MoveChoice::ShortSighted: return tr("Tactics beyond %n moves are overlooked.", nullptr, m_settings.vision);
    case MoveChoice::Clearer: return tr("Easier to understand than %1.").arg(san(1));
    case MoveChoice::SimplerWin: return tr("A simpler win than %1.").arg(san(1));
    case MoveChoice::MoreSolid: return tr("More solid than %1.").arg(san(1));
    case MoveChoice::BetterBalanced: return tr("Better balanced than %1.").arg(san(1));
    case MoveChoice::MoreAggressive: return tr("More aggressive than %1.").arg(san(1));
    }
    return {};
}

void Advisor::present()
{
    const auto shown = [this](int square) {
        const int at = m_whiteBelow ? square : 63 - square;
        return QPoint(at % 8, at / 8);
    };
    QVariantList moves;
    for (qsizetype i = 0; i < std::min<qsizetype>(m_wanted, m_choice.lines.size()); ++i) {
        const EngineLine& line = m_choice.lines[i];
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
                             {"from", shown(first.from)},
                             {"to", shown(first.to)},
                             {"capture", m_position->squares[first.to] != '.'},
                             {"promotion", first.promotion ? QString(QLatin1Char(first.promotion)).toUpper() : QString()}};
    }
    m_moves = moves;
    m_statistics = {{"running", m_search == Running}};
    if (!m_report.lines.isEmpty()) {
        const EngineLine& top = m_report.lines.first();
        m_statistics.insert({{"depth", top.depth}, {"reach", top.reach}, {"elapsed", top.elapsed}, {"nodes", top.nodes},
                             {"speed", top.speed}, {"hashUse", top.hashUse}});
    }
    if (const auto& outlook = m_choice.lines.first().outlook) {
        const auto [win, draw, loss] = *outlook;
        m_statistics.insert({{"whiteWins", m_position->whiteToMove ? win : loss}, {"draw", draw},
                             {"blackWins", m_position->whiteToMove ? loss : win}});
    }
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
