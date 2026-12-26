#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>
#include <array>
#include <memory>
#include <optional>
#include <utility>

using EngineOptions = QList<std::pair<QString, QString>>;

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
    double seconds = 0;
    int depth = 0;
    int glance = 0;
    std::shared_ptr<const EngineTask> before;
};

struct EngineScore {
    bool mate = false;
    int value = 0;

    bool operator==(const EngineScore&) const = default;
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
    std::optional<double> likelihood;
    std::optional<std::array<int, 3>> outlook;
    QStringList moves;

    static std::optional<EngineLine> parse(const QString& text);
    bool operator==(const EngineLine&) const = default;
};

struct EngineReport {
    quint64 task = 0;
    QList<EngineLine> lines;
    QList<EngineLine> glance;
    QString best;
    bool finished = false;
    std::shared_ptr<const EngineReport> before;
};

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
    const EngineTask& asked() const;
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
    bool m_knowsMore = false;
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
