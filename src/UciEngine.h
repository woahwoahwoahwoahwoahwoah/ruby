#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>
#include <array>
#include <optional>
#include <utility>

// UCI options and their values, in the order they are sent. An engine is not told about one it does not offer.
using EngineOptions = QList<std::pair<QString, QString>>;

// The id comes back with all that is said about the program, so that nothing said about one that has been
// replaced since is taken for news of its successor. The options are set as soon as it has started.
struct EngineProgram {
    quint64 id = 0;
    QString name;
    QString file;
    EngineOptions options;
};

struct EngineTask {
    quint64 id = 0;
    QString position;
    EngineOptions options;
    int lines = 1;
    int seconds = 0;
    int depth = 0;
    // The lines found at this depth are kept and come with every report. Zero keeps none.
    int glance = 0;
};

// Scores are given for the side to move.
struct EngineScore {
    bool mate = false;
    int value = 0;
};

struct EngineLine {
    int rank = 1;
    int depth = 0;
    int reach = 0;
    int hashUse = 0;
    qint64 nodes = 0;
    qint64 speed = 0;
    qint64 elapsed = 0;
    EngineScore score;
    // Said by engines that model people: how likely they are to play the move, and how likely the game then
    // ends in a win, a draw and a loss, in thousandths.
    std::optional<double> likelihood;
    std::optional<std::array<int, 3>> outlook;
    QStringList moves;

    // Reads a line that starts with "info". Anything without a score and a move is of no interest.
    static std::optional<EngineLine> parse(const QString& text);
};

struct EngineReport {
    quint64 task = 0;
    QList<EngineLine> lines;
    QList<EngineLine> glance;
    QString best;
    bool finished = false;
};

// Runs a UCI chess engine as a separate process, keeps it alive between searches and starts it again
// if it fails. Another one can be opened once it is closed. Lives on a thread of its own, so nothing here
// can hold up the interface.
class UciEngine : public QObject {
    Q_OBJECT
public:
    explicit UciEngine(QObject* parent = nullptr);
    ~UciEngine() override;

    void open(const EngineProgram& program);
    void close();
    void analyze(const EngineTask& task);
    void halt();

signals:
    void ready(quint64 program, const QString& introduction);
    void reported(const EngineReport& report);
    void remarked(quint64 program, const QString& remark);
    void interrupted(quint64 program, const QString& reason);
    void failed(quint64 program, const QString& reason);

private:
    enum Phase { Closed, Greeting, Preparing, Idle, Searching, Stopping };

    void launch();
    void drop();
    void recover(const QString& reason);
    void enter(Phase phase, int patience = 0);
    void send(const QString& command);
    void read();
    void handle(const QString& line);
    bool tell(const EngineOptions& options);
    void prepare();
    void next();
    void finish(const QString& line);
    void publish();

    EngineProgram m_program;
    QString m_introduction;
    QStringList m_offered;
    QProcess* m_process = nullptr;
    Phase m_phase = Closed;
    bool m_open = false;
    bool m_introduced = false;
    QHash<QString, QString> m_told;
    std::optional<EngineTask> m_task;
    int m_attempts = 0;
    QList<EngineLine> m_block;
    EngineReport m_report;
    QTimer m_watchdog;
    QTimer m_retry;
    QTimer m_publish;
    QElapsedTimer m_clock;
    QList<qint64> m_losses;
};
