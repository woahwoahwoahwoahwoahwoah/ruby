#pragma once
#include "Engines.h"
#include "Explainer.h"
#include "Session.h"
#include <QThread>

class QJSEngine;
class QQmlEngine;

class Advisor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(QString headline READ headline NOTIFY changed)
    Q_PROPERTY(QString detail READ detail NOTIFY changed)
    Q_PROPERTY(int board READ board NOTIFY changed)
    Q_PROPERTY(Side side READ side NOTIFY changed)
    Q_PROPERTY(Side turn READ turn NOTIFY changed)
    Q_PROPERTY(QString fen READ fen NOTIFY changed)
    Q_PROPERTY(QString engine READ engine NOTIFY configChanged)
    Q_PROPERTY(QString model READ model NOTIFY modelChanged)
    Q_PROPERTY(QVariantList moves READ moves NOTIFY movesChanged)
    Q_PROPERTY(QVariantMap statistics READ statistics NOTIFY movesChanged)
    Q_PROPERTY(double delay READ delay NOTIFY ticked)
    Q_PROPERTY(double remaining READ remaining NOTIFY ticked)
    Q_PROPERTY(double waited READ waited NOTIFY ticked)
    Q_PROPERTY(double recommendedDelay READ recommendedDelay NOTIFY ticked)
    Q_PROPERTY(double usualDelay READ usualDelay NOTIFY ticked)
    Q_PROPERTY(QStringList moods READ moods NOTIFY personaChanged)
    Q_PROPERTY(QVariantMap applied READ applied NOTIFY appliedChanged)
    Q_PROPERTY(QVariantMap config READ config WRITE setConfig NOTIFY configChanged)
    Q_PROPERTY(int processors READ processors CONSTANT)
    Q_PROPERTY(int usualThreads READ usualThreads CONSTANT)
    Q_PROPERTY(int usualHash READ usualHash CONSTANT)
public:
    enum State { Off, Idle, NoBoard, Reading, Unclear, AskSide, AskTurn, Thinking, Waiting, Showing, Over, Failed };
    Q_ENUM(State)
    enum Side { Unknown, White, Black };
    Q_ENUM(Side)
    enum Engine { RubyEngine = int(EngineKind::Ruby), Stockfish = int(EngineKind::Stockfish), Maia = int(EngineKind::Maia) };
    Q_ENUM(Engine)
    enum Style {
        NoStyle = int(ruby::Style::None), Solid = int(ruby::Style::Solid), Balanced = int(ruby::Style::Balanced),
        Aggressive = int(ruby::Style::Aggressive), Tactical = int(ruby::Style::Tactical),
        Positional = int(ruby::Style::Positional), Defensive = int(ruby::Style::Defensive),
        Creative = int(ruby::Style::Creative), Universal = int(ruby::Style::Universal), Endgame = int(ruby::Style::Endgame),
        Attacking = int(ruby::Style::Attacking), Counterattacking = int(ruby::Style::Counterattacking),
        Practical = int(ruby::Style::Practical)
    };
    Q_ENUM(Style)
    enum class Humanness { Off, Minimal, Subtle, Natural, Moderate, Strong, Custom };
    Q_ENUM(Humanness)
    enum class Level { Off, Low, Moderate, High, Custom };
    Q_ENUM(Level)
    enum class Pace {
        Instant = MoveTiming::Instant, Fast = MoveTiming::Fast, Natural = MoveTiming::Natural, Deliberate = MoveTiming::Deliberate,
        Slow = MoveTiming::Slow
    };
    Q_ENUM(Pace)
    enum class Display { Delayed = MoveTiming::Delayed, Immediate = MoveTiming::Immediate };
    Q_ENUM(Display)
    enum class Detail { Brief = Explanation::Brief, Standard = Explanation::Standard, Detailed = Explanation::Detailed };
    Q_ENUM(Detail)
    enum class Floating { Depth = FloatingStrength::Depth, Rating = FloatingStrength::Rating };
    Q_ENUM(Floating)
    enum class Live { Off = int(LiveHumanization::Off), Instant = int(LiveHumanization::Instant), Fluid = int(LiveHumanization::Fluid) };
    Q_ENUM(Live)
    enum class Severity {
        VerySubtle = int(::Severity::VerySubtle), Mild = int(::Severity::Mild), Moderate = int(::Severity::Moderate),
        Significant = int(::Severity::Significant), Severe = int(::Severity::Severe), Custom = int(::Severity::Custom)
    };
    Q_ENUM(Severity)
    enum class Fluidity {
        Light = int(::Fluidity::Light), Balanced = int(::Fluidity::Balanced), Pronounced = int(::Fluidity::Pronounced),
        Custom = int(::Fluidity::Custom)
    };
    Q_ENUM(Fluidity)
    enum class Protection { Off, Basic, Strong, Full };
    Q_ENUM(Protection)

    explicit Advisor(Session* session, QObject* parent = nullptr);
    ~Advisor() override;
    static Advisor* create(QQmlEngine* qml, QJSEngine* js);

    State state() const { return m_told.state; }
    QString headline() const { return m_told.headline; }
    QString detail() const { return m_told.detail; }
    int board() const { return m_told.board; }
    Side side() const { return m_told.side; }
    Side turn() const;
    QString fen() const;
    QString engine() const { return m_traits.name; }
    QString model() const { return m_model; }
    QVariantList moves() const { return m_seen && state() == Showing ? m_moves : QVariantList(); }
    QVariantMap statistics() const { return state() == Waiting || state() == Showing ? m_statistics : QVariantMap(); }
    double delay() const { return m_delay; }
    double remaining() const { return std::max(0., m_delay - waited()); }
    double waited() const;
    double recommendedDelay() const { return ::recommendedDelay(m_employed, m_applied, m_calculation); }
    double usualDelay() const { return ::usualDelay(m_employed, m_applied, m_calculation); }
    Q_INVOKABLE int match() const { return state() >= AskTurn && state() < Over ? m_match : m_match + 1; }
    QStringList moods() const;
    QVariantMap applied() const;
    QVariantMap config() const { return m_config; }
    void setConfig(const QVariantMap& config);
    int processors() const { return ::processors(); }
    int usualThreads() const { return ::usualThreads(); }
    int usualHash() const { return ::usualHash(); }

    Q_INVOKABLE static QVariantMap traitsOf(int engine);
    Q_INVOKABLE static QVariantMap profileOf(int style);
    Q_INVOKABLE static QVariantMap habitsOf(int humanness);
    Q_INVOKABLE static QVariantMap fluidOf(int fluidity);
    Q_INVOKABLE static QVariantMap rangeOf(int severity);
    Q_INVOKABLE static QVariantMap tableOf(int engine, int mode, const QVariantList& rows);
    Q_INVOKABLE void chooseSide(Advisor::Side side);
    Q_INVOKABLE void chooseTurn(Advisor::Side side);
    Q_INVOKABLE bool chooseMove(int number);
    Q_INVOKABLE void retry();
    Q_INVOKABLE void showNow();

signals:
    void changed();
    void movesChanged();
    void ticked();
    void personaChanged();
    void appliedChanged();
    void configChanged();
    void modelChanged();

private:
    enum Search { None, Running, Done };
    struct Told {
        State state = Off;
        int board = 0;
        QString headline;
        QString detail;
        QString position;
        Side side = Unknown;

        bool operator==(const Told&) const = default;
    };

    void observe();
    void begin(const Session::Focus& seen);
    void adopt(const Session::Focus& seen);
    void leave();
    void meet(int match);
    void advise();
    void analyze();
    void schedule();
    void tick();
    bool hidden() const { return m_counting && m_settings.timing.display == MoveTiming::Delayed; }
    void halt();
    void receive(const EngineReport& report);
    void hear(const QString& remark);
    void tally();
    void present();
    void record();
    QString scoreOf(const EngineLine& line) const;
    QString strength() const;
    QString reason() const;
    void lookAway();
    void say(State state, const QString& headline, const QString& detail);
    static EngineKind kindOf(int engine);
    void operate();
    void employ(EngineKind engine);
    qint64 patience(const Session::Focus& seen) const;
    static Sight sightOf(const Session::Focus& seen);
    static QString doubts(const Session::Focus& seen);
    template<class Work>
    void onEngine(Work work, Qt::ConnectionType type = Qt::QueuedConnection);

    Session* m_session;
    QThread m_thread;
    UciEngine* m_engine;
    EngineKind m_employed = EngineKind::Ruby;
    EngineTraits m_traits = ::traitsOf(m_employed);
    EngineProgram m_program;
    QString m_model;
    QString m_failure;
    QString m_trouble;
    bool m_ready = false;

    QVariantMap m_config;
    bool m_enabled = false;
    EngineSettings m_settings;
    EngineSettings m_applied;
    QString m_strength;
    int m_wanted = 3;

    GameTracker m_tracker;
    int m_matchesBefore = 0;
    int m_match = 0;
    Persona m_persona;
    Moment m_moment;
    std::optional<bool> m_fixedSide;
    int m_board = 0;
    QElapsedTimer m_clock;
    QTimer m_again;
    bool m_seen = false;
    qint64 m_lostAt = -1;
    qint64 m_liftedAt = -1;
    qint64 m_markedAt = -1;
    std::optional<chess::Squares> m_unexplained;

    std::optional<chess::Position> m_position;
    QList<chess::Move> m_legal;
    bool m_whiteBelow = true;
    quint64 m_task = 0;
    Search m_search = None;
    MoveChooser m_chooser;
    QString m_bookMove;
    EngineReport m_report;
    MoveChoice m_choice;
    Explainer m_explainer;
    bool m_recorded = false;

    QTimer m_tick;
    qint64 m_arrived = 0;
    double m_delay = 0;
    QHash<QString, double> m_delays;
    bool m_counting = false;
    qint64 m_asked = -1;
    double m_calculation = 0;

    Told m_told;
    QVariantList m_moves;
    QVariantMap m_statistics;
};
