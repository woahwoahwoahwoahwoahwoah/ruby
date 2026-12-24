#include "ActivityModel.h"

namespace {
constexpr int Capacity = 1000;
}

int ActivityModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

QVariant ActivityModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid())
        return {};
    const Entry& entry = m_entries[index.row()];
    switch (role) {
    case TimeRole: return entry.time.toString("HH:mm:ss");
    case KindRole: return entry.kind;
    case TitleRole: return entry.title;
    case DetailRole: return entry.detail;
    }
    return {};
}

QHash<int, QByteArray> ActivityModel::roleNames() const
{
    return {{TimeRole, "time"}, {KindRole, "kind"}, {TitleRole, "title"}, {DetailRole, "detail"}};
}

void ActivityModel::record(Kind kind, const QString& title, const QString& detail)
{
    if (m_entries.size() == Capacity) {
        beginRemoveRows({}, Capacity - 1, Capacity - 1);
        m_entries.removeLast();
        endRemoveRows();
    }
    beginInsertRows({}, 0, 0);
    m_entries.prepend({QDateTime::currentDateTime(), kind, title, detail});
    endInsertRows();
}

void ActivityModel::clear()
{
    beginResetModel();
    m_entries.clear();
    endResetModel();
}

ActivityFilter::ActivityFilter(QObject* parent) : QSortFilterProxyModel(parent)
{
    connect(this, &QAbstractItemModel::rowsInserted, this, &ActivityFilter::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &ActivityFilter::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &ActivityFilter::countChanged);
}

void ActivityFilter::setKind(int kind)
{
    if (m_kind == kind)
        return;
    m_kind = kind;
    invalidateFilter();
    emit filterChanged();
}

void ActivityFilter::setQuery(const QString& query)
{
    if (m_query == query)
        return;
    m_query = query;
    invalidateFilter();
    emit filterChanged();
}

QString ActivityFilter::asText() const
{
    QStringList lines;
    for (int row = 0; row < rowCount(); ++row) {
        const auto at = index(row, 0);
        lines << QStringList{at.data(ActivityModel::TimeRole).toString(), at.data(ActivityModel::TitleRole).toString(),
                             at.data(ActivityModel::DetailRole).toString()}.join(u'\t');
    }
    return lines.join(u'\n');
}

bool ActivityFilter::filterAcceptsRow(int row, const QModelIndex& parent) const
{
    const auto at = sourceModel()->index(row, 0, parent);
    if (m_kind != ActivityModel::Everything && at.data(ActivityModel::KindRole).toInt() != m_kind)
        return false;
    return m_query.isEmpty() || at.data(ActivityModel::TitleRole).toString().contains(m_query, Qt::CaseInsensitive)
        || at.data(ActivityModel::DetailRole).toString().contains(m_query, Qt::CaseInsensitive);
}
