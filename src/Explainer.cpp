#include "Explainer.h"
#include <QThread>

namespace {
constexpr int Renewal = 2000;
}

Explainer::Explainer(QObject* parent) : QObject(parent)
{
    m_pool.setMaxThreadCount(1);
    m_pool.setThreadPriority(QThread::LowestPriority);
}

Explainer::~Explainer()
{
    m_pool.clear();
    m_pool.waitForDone();
}

void Explainer::setDetail(std::optional<Explanation::Detail> detail)
{
    if (detail == m_detail)
        return;
    m_detail = detail;
    forget();
}

void Explainer::forget()
{
    ++m_position;
    m_next.reset();
    m_lines.clear();
    m_order.clear();
    m_told.clear();
}

void Explainer::explain(const Game& game, const QList<EngineLine>& lines, qsizetype count, bool finished)
{
    count = std::min(count, lines.size());
    if (!m_detail || count == 0 || (lines == m_lines && count <= m_order.size()))
        return;
    QStringList order;
    for (const EngineLine& line : lines.first(count))
        order << line.moves.first();
    if (!finished && order == m_order && m_since.elapsed() < Renewal)
        return;
    m_lines = lines;
    m_order = order;
    m_since.start();
    m_next = Request{game, lines, count};
    if (!m_working)
        work();
}

void Explainer::work()
{
    m_working = true;
    m_pool.start([this, request = *std::exchange(m_next, {}), detail = *m_detail, position = m_position] {
        QHash<QString, Explanation> told;
        for (qsizetype i = 0; i < request.count; ++i)
            told.insert(request.lines[i].moves.first(), ::explain(request.game, request.lines, i, detail));
        QMetaObject::invokeMethod(this, [this, position, told] { take(position, told); }, Qt::QueuedConnection);
    });
}

void Explainer::take(quint64 position, const QHash<QString, Explanation>& told)
{
    m_working = false;
    if (position == m_position && told != m_told) {
        m_told = told;
        emit explained();
    }
    if (m_next)
        work();
}
