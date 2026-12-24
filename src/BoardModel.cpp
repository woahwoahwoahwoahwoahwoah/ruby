#include "BoardModel.h"

int BoardModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 64;
}

QVariant BoardModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid())
        return {};
    const Cell& cell = m_cells[index.row()];
    switch (role) {
    case LabelRole: return cell.label == '.' ? QString() : QString(QLatin1Char(cell.label));
    case ConfidenceRole: return cell.confidence;
    case SquareRole: return squareName(index.row(), m_whiteBelow);
    case RecentRole: return cell.recent;
    }
    return {};
}

QHash<int, QByteArray> BoardModel::roleNames() const
{
    return {{LabelRole, "label"}, {ConfidenceRole, "confidence"}, {SquareRole, "square"}, {RecentRole, "recent"}};
}

QString BoardModel::squareName(int index, bool whiteBelow)
{
    const int file = whiteBelow ? index % 8 : 7 - index % 8;
    const int rank = whiteBelow ? 8 - index / 8 : index / 8 + 1;
    return QChar(u'a' + file) + QString::number(rank);
}

void BoardModel::update(const Cells& cells, bool whiteBelow)
{
    const bool flipped = whiteBelow != m_whiteBelow;
    m_whiteBelow = whiteBelow;
    for (int i = 0; i < 64; ++i) {
        if (!flipped && m_cells[i] == cells[i])
            continue;
        m_cells[i] = cells[i];
        emit dataChanged(index(i), index(i));
    }
}
