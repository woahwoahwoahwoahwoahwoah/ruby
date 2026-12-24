#pragma once
#include <QAbstractListModel>
#include <QtQml/qqmlregistration.h>
#include <array>

class BoardModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
public:
    enum Role { LabelRole = Qt::UserRole + 1, ConfidenceRole, SquareRole, RecentRole };

    struct Cell {
        char label = '.';
        float confidence = 0;
        bool recent = false;

        bool operator==(const Cell&) const = default;
    };
    using Cells = std::array<Cell, 64>;

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void update(const Cells& cells, bool whiteBelow);
    static QString squareName(int index, bool whiteBelow);

private:
    Cells m_cells{};
    bool m_whiteBelow = true;
};
