import QtQuick
import QtQuick.Controls.Basic

Switch {
    id: root

    padding: 0
    spacing: 0
    implicitWidth: 44
    implicitHeight: 24
    opacity: enabled ? 1 : 0.4
    contentItem: Item {}
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    indicator: Item {
        implicitWidth: 44
        implicitHeight: 20
        y: 2

        Facet {
            anchors.fill: parent
            topLeft: 6
            bottomRight: 6
            color: root.checked ? Theme.crimson : root.hovered ? Theme.raised : Theme.graphite
            line: root.visualFocus ? Theme.text : root.checked ? Theme.ruby : Theme.edge
            Behavior on color { ColorAnimation { duration: Theme.quick } }
        }

        Facet {
            x: 4 + root.visualPosition * 20
            y: 4
            width: 16
            height: 12
            topLeft: 4
            bottomRight: 4
            color: root.checked ? Theme.text : Theme.textMuted
            Behavior on x { NumberAnimation { duration: Theme.quick; easing.type: Easing.OutCubic } }
            Behavior on color { ColorAnimation { duration: Theme.quick } }
        }
    }
}
