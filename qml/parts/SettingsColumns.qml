import QtQuick

Grid {
    id: root

    property alias first: firstColumn.data
    property alias second: secondColumn.data
    readonly property bool paired: width >= 1640
    readonly property real share: paired ? Math.floor((width - columnSpacing) / 2) : width

    columns: paired ? 2 : 1
    columnSpacing: 2 * Theme.gutter

    Column {
        id: firstColumn
        width: root.share
    }
    Column {
        id: secondColumn
        width: root.share
    }
}
