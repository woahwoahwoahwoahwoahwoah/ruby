#include "UciEngine.h"
#include <QFileInfo>
#include <qt_windows.h>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
constexpr int AnswerPatience = 30000;
constexpr int SearchPatience = 15000;
constexpr int StopPatience = 4000;
constexpr int QuitPatience = 2000;
constexpr int Unlimited = 24 * 60 * 60 * 1000;
constexpr int FirstReport = 90;
constexpr int NextReport = 220;
constexpr int LossesPerMinute = 3;
constexpr int AttemptsPerTask = 2;
constexpr qint64 LongestLine = 1 << 20;

void tieToThisProcess(qint64 process)
{
    static const HANDLE job = [] {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        const HANDLE created = CreateJobObjectW(nullptr, nullptr);
        SetInformationJobObject(created, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
        return created;
    }();
    if (const HANDLE handle = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(process))) {
        AssignProcessToJobObject(job, handle);
        CloseHandle(handle);
    }
}
}

std::optional<EngineLine> EngineLine::parse(const QString& text)
{
    const QStringList words = text.split(u' ', Qt::SkipEmptyParts);
    if (words.value(0) != u"info")
        return {};
    EngineLine line;
    bool scored = false, valid = true;
    for (qsizetype i = 1; valid && i + 1 < words.size(); ++i) {
        const QString& word = words[i];
        const auto number = [&] { return words.value(++i).toLongLong(&valid); };
        if (word == u"string") {
            return {};
        } else if (word == u"pv") {
            line.moves = words.sliced(i + 1);
            break;
        } else if (word == u"score") {
            const QString& unit = words[++i];
            line.score = {unit == u"mate", int(number())};
            scored = unit == u"cp" || (unit == u"mate" && line.score.value != 0);
        } else if (word == u"multipv") {
            line.rank = int(number());
        } else if (word == u"depth") {
            line.depth = int(number());
        } else if (word == u"seldepth") {
            line.reach = int(number());
        } else if (word == u"hashfull") {
            line.hashUse = int(number());
        } else if (word == u"nodes") {
            line.nodes = number();
        } else if (word == u"nps") {
            line.speed = number();
        } else if (word == u"time") {
            line.elapsed = number();
        } else if (word == u"policy") {
            line.likelihood = words[++i].toDouble(&valid);
        } else if (word == u"wdl") {
            auto& outlook = line.outlook.emplace();
            for (int& part : outlook)
                part = int(number());
        }
    }
    if (!valid || !scored || line.moves.isEmpty())
        return {};
    return line;
}

UciEngine::UciEngine(QObject* parent) : QObject(parent), m_watchdog(this), m_retry(this), m_publish(this)
{
    for (auto* timer : {&m_watchdog, &m_retry, &m_publish})
        timer->setSingleShot(true);
    connect(&m_watchdog, &QTimer::timeout, this, [this] { recover(tr("%1 stopped answering.").arg(m_program.name)); });
    connect(&m_retry, &QTimer::timeout, this, &UciEngine::launch);
    connect(&m_publish, &QTimer::timeout, this, &UciEngine::publish);
    m_clock.start();
}

UciEngine::~UciEngine()
{
    close();
}

void UciEngine::open(const EngineProgram& program)
{
    if (m_open)
        return;
    m_program = program;
    m_open = true;
    m_losses.clear();
    launch();
}

void UciEngine::close()
{
    m_open = false;
    m_task.reset();
    m_retry.stop();
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->disconnect(this);
        send(u"quit"_s);
        if (!m_process->waitForFinished(QuitPatience)) {
            m_process->kill();
            m_process->waitForFinished(QuitPatience);
        }
    }
    drop();
}

void UciEngine::analyze(const EngineTask& task)
{
    halt();
    m_task = task;
    m_report = {};
    m_attempts = 0;
    next();
}

void UciEngine::halt()
{
    m_task.reset();
    if (m_phase != Searching)
        return;
    m_publish.stop();
    send(u"stop"_s);
    enter(Stopping, StopPatience);
}

void UciEngine::launch()
{
    if (!QFileInfo::exists(m_program.file)) {
        m_open = false;
        emit failed(m_program.id, tr("%1 is missing.").arg(m_program.file));
        return;
    }
    m_process = new QProcess(this);
    m_process->setWorkingDirectory(QFileInfo(m_program.file).path());
    m_process->setStandardErrorFile(QProcess::nullDevice());
    m_process->setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments* arguments) { arguments->flags |= CREATE_NO_WINDOW; });
    connect(m_process, &QProcess::readyReadStandardOutput, this, &UciEngine::read);
    connect(m_process, &QProcess::finished, this,
            [this] { recover(tr("%1 stopped unexpectedly.").arg(m_program.name)); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            recover(tr("Windows could not start %1.").arg(m_program.name));
    });
    m_offered.clear();
    enter(Greeting, AnswerPatience);
    m_process->start(m_program.file, {});
    if (!m_process)
        return;
    tieToThisProcess(m_process->processId());
    send(u"uci"_s);
}

void UciEngine::drop()
{
    m_publish.stop();
    m_told.clear();
    enter(Closed);
    QProcess* process = std::exchange(m_process, nullptr);
    if (!process)
        return;
    process->disconnect(this);
    if (process->state() == QProcess::NotRunning) {
        process->deleteLater();
        return;
    }
    connect(process, &QProcess::finished, process, &QObject::deleteLater);
    process->kill();
}

void UciEngine::recover(const QString& reason)
{
    drop();
    const qint64 now = m_clock.elapsed();
    m_losses << now;
    m_losses.removeIf([now](qint64 time) { return now - time > 60000; });
    if (m_task && m_attempts >= AttemptsPerTask)
        emit reported({.task = std::exchange(m_task, std::nullopt)->id, .finished = true});
    if (m_losses.size() > LossesPerMinute) {
        m_open = false;
        emit failed(m_program.id, reason);
        return;
    }
    emit interrupted(m_program.id, reason);
    m_retry.start(250 * int(m_losses.size()));
}

void UciEngine::enter(Phase phase, int patience)
{
    m_phase = phase;
    if (patience > 0)
        m_watchdog.start(patience);
    else
        m_watchdog.stop();
}

void UciEngine::send(const QString& command)
{
    if (m_process)
        m_process->write(command.toUtf8() + '\n');
}

void UciEngine::read()
{
    while (m_process && m_process->canReadLine())
        handle(QString::fromUtf8(m_process->readLine()).trimmed());
    if (m_process && m_process->bytesAvailable() > LongestLine)
        recover(tr("%1 sent something that is not UCI.").arg(m_program.name));
}

void UciEngine::handle(const QString& line)
{
    if (line.startsWith(u"info string "))
        emit remarked(m_program.id, line.sliced(12));
    switch (m_phase) {
    case Greeting:
        if (line.startsWith(u"id name "))
            m_introduction = line.sliced(8);
        else if (line.startsWith(u"option name "))
            m_offered << line.sliced(12).section(u" type "_s, 0, 0);
        else if (line == u"uciok") {
            m_introduced = false;
            tell(m_task ? asked().options : m_program.options);
            prepare();
        }
        break;
    case Preparing:
        if (line != u"readyok")
            break;
        enter(Idle);
        if (!std::exchange(m_introduced, true))
            emit ready(m_program.id, m_introduction);
        next();
        break;
    case Searching:
        if (line.startsWith(u"bestmove")) {
            finish(line);
        } else if (const auto parsed = EngineLine::parse(line)) {
            if (parsed->rank == 1)
                m_block.clear();
            if (parsed->rank != m_block.size() + 1)
                break;
            m_block << *parsed;
            if (m_block.size() != asked().lines)
                break;
            const bool first = m_report.lines.isEmpty();
            m_report.lines = m_block;
            if (parsed->depth == asked().glance)
                m_report.glance = m_block;
            if (!m_publish.isActive())
                m_publish.start(first ? FirstReport : NextReport);
        }
        break;
    case Stopping:
        if (line.startsWith(u"bestmove")) {
            enter(Idle);
            next();
        }
        break;
    case Closed:
    case Idle:
        break;
    }
}

const EngineTask& UciEngine::asked() const
{
    return m_task->before && !m_report.before ? *m_task->before : *m_task;
}

bool UciEngine::tell(const EngineOptions& options)
{
    bool news = false;
    for (const auto& [name, value] : options) {
        if (!m_offered.contains(name) || m_told.value(name) == value)
            continue;
        m_told[name] = value;
        send(u"setoption name %1 value %2"_s.arg(name, value));
        news = true;
    }
    return news;
}

void UciEngine::prepare()
{
    send(u"isready"_s);
    enter(Preparing, AnswerPatience);
}

void UciEngine::next()
{
    if (m_phase != Idle || !m_task)
        return;
    const EngineTask& task = asked();
    if (std::exchange(m_knowsMore, false))
        send(u"ucinewgame"_s);
    if (tell(task.options + EngineOptions{{u"MultiPV"_s, QString::number(task.lines)}})) {
        prepare();
        return;
    }
    ++m_attempts;
    m_block.clear();
    m_report = {.task = m_task->id, .before = m_report.before};
    m_knowsMore = m_report.before != nullptr;
    const int time = task.seconds > 0 ? int(task.seconds * 1000) : Unlimited;
    send(u"position "_s + m_task->position);
    send(u"go movetime %1"_s.arg(time) + (task.depth > 0 ? u" depth %1"_s.arg(task.depth) : QString()));
    m_told.remove(u"Seed"_s);
    enter(Searching, time < Unlimited ? time + SearchPatience : 0);
}

void UciEngine::finish(const QString& line)
{
    m_publish.stop();
    m_report.best = line.section(u' ', 1, 1);
    m_report.finished = true;
    enter(Idle);
    if (m_task->before && !m_report.before) {
        m_report.before = std::make_shared<const EngineReport>(m_report);
        m_attempts = 0;
        next();
        return;
    }
    m_task.reset();
    emit reported(m_report);
}

void UciEngine::publish()
{
    emit reported(m_report);
}
