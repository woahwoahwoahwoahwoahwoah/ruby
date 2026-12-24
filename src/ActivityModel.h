#pragma once
#include <QAbstractListModel>
#include <QDateTime>
#include <QSortFilterProxyModel>
#include <QtQml/qqmlregistration.h>

class ActivityModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by Session")
public:
    enum Kind { Everything, Boards, Positions, System, Advice };
    Q_ENUM(Kind)
    enum Role { TimeRole = Qt::UserRole + 1, KindRole, TitleRole, DetailRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void record(Kind kind, const QString& title, const QString& detail);
    void clear();

private:
    struct Entry {
        QDateTime time;
        Kind kind;
        QString title;
        QString detail;
    };
    QList<Entry> m_entries;
};

class ActivityFilter : public QSortFilterProxyModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int kind READ kind WRITE setKind NOTIFY filterChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY filterChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    explicit ActivityFilter(QObject* parent = nullptr);

    int kind() const { return m_kind; }
    void setKind(int kind);
    QString query() const { return m_query; }
    void setQuery(const QString& query);
    int count() const { return rowCount(); }

    Q_INVOKABLE QString asText() const;

signals:
    void filterChanged();
    void countChanged();

protected:
    bool filterAcceptsRow(int row, const QModelIndex& parent) const override;

private:
    int m_kind = ActivityModel::Everything;
    QString m_query;
};
