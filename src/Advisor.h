#pragma once
#include "Engines.h"
#include "Session.h"
#include <QThread>

class QJSEngine;
class QQmlEngine;

// Has the chosen chess engine work on the position of the current board and offers its best moves for display.
// Moves are only offered while the board is seen to hold the very position they were calculated for.
class Advisor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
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
    Q_PROPERTY(QVariantMap config READ config WRITE setConfig NOTIFY configChanged)
    Q_PROPERTY(int processors READ processors CONSTANT)
    Q_PROPERTY(int usualThreads READ usualThreads CONSTANT)
    Q_PROPERTY(int usualHash READ usualHash CONSTANT)
public:
    enum State { Off, Idle, NoBoard, Reading, Unclear, AskSide, AskTurn, Thinking, Showing, Over, Failed };
    Q_ENUM(State)
    enum Side { Unknown, White, Black };
    Q_ENUM(Side)
    enum Engine { RubyEngine = int(EngineKind::Ruby), Stockfish = int(EngineKind::Stockfish), Maia = int(EngineKind::Maia) };
    Q_ENUM(Engine)
    enum Style { NoStyle = Taste::NoStyle, Solid = Taste::Solid, Balanced = Taste::Balanced, Aggressive = Taste::Aggressive };
    Q_ENUM(Style)

    explicit Advisor(Session* session, QObject* parent = nullptr);
    ~Advisor() override;
    static Advisor* create(QQmlEngine* qml, QJSEngine* js);

    State state() const { return m_told.state; }
    QString headline() const { return m_told.headline; }
    QString detail() const { return m_told.detail; }
    int board() const { return m_told.board; }
    // The side at the bottom of the board, and the side to move.
    Side side() const { return m_told.side; }
    Side turn() const;
    QString fen() const;
    QString engine() const { return m_traits.name; }
    // The Maia-3 model that is loaded, and what it runs on. Empty for the other engines.
    QString model() const { return m_model; }
    QVariantList moves() const { return m_seen && state() == Showing ? m_moves : QVariantList(); }
    QVariantMap statistics() const { return state() == Showing ? m_statistics : QVariantMap(); }
    QVariantMap config() const { return m_config; }
    void setConfig(const QVariantMap& config);
    int processors() const { return ::processors(); }
    int usualThreads() const { return ::usualThreads(); }
    int usualHash() const { return ::usualHash(); }

    // What the settings can offer for an engine.
    Q_INVOKABLE static QVariantMap traitsOf(int engine);
    Q_INVOKABLE void chooseSide(Advisor::Side side);
    Q_INVOKABLE void chooseTurn(Advisor::Side side);
    Q_INVOKABLE void retry();

signals:
    void changed();
    void movesChanged();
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
    void advise();
    void analyze();
    void halt();
    void receive(const EngineReport& report);
    void hear(const QString& remark);
    void present();
    void record();
    QString scoreOf(const EngineLine& line) const;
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
    int m_wanted = 3;

    GameTracker m_tracker;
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

    Told m_told;
    QVariantList m_moves;
    QVariantMap m_statistics;
};
