import QtQuick
import QtQuick.Controls.Basic

ScrollBar {
    id: root

    padding: 3
    minimumSize: 0.08
    visible: size < 1
    contentItem: Rectangle {
        implicitWidth: 3
        implicitHeight: 3
        color: root.pressed ? Theme.ruby : root.hovered ? Theme.textFaint : Theme.edge
        Behavior on color { ColorAnimation { duration: Theme.quick } }
    }
}
