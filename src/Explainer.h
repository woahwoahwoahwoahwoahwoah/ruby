#pragma once
#include "Explanation.h"
#include <QElapsedTimer>
#include <QThreadPool>

class Explainer : public QObject {
    Q_OBJECT
public:
    explicit Explainer(QObject* parent = nullptr);
    ~Explainer() override;

    std::optional<Explanation::Detail> detail() const { return m_detail; }
    void setDetail(std::optional<Explanation::Detail> detail);
    void explain(const Game& game, const QList<EngineLine>& lines, qsizetype count, bool finished);
    void forget();
    Explanation of(const QString& move) const { return m_told.value(move); }

signals:
    void explained();

private:
    struct Request {
        Game game;
        QList<EngineLine> lines;
        qsizetype count = 0;
    };

    void work();
    void take(quint64 position, const QHash<QString, Explanation>& told);

    QThreadPool m_pool;
    std::optional<Explanation::Detail> m_detail;
    std::optional<Request> m_next;
    QList<EngineLine> m_lines;
    QStringList m_order;
    QHash<QString, Explanation> m_told;
    QElapsedTimer m_since;
    quint64 m_position = 0;
    bool m_working = false;
};
