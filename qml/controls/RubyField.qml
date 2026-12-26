import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: root

    property string stored

    function show() {
        text = Qt.binding(() => stored)
    }

    text: stored
    implicitWidth: 220
    implicitHeight: Theme.controlHeight
    leftPadding: 10
    rightPadding: 10
    color: Theme.text
    placeholderTextColor: Theme.textFaint
    selectionColor: Theme.crimson
    selectedTextColor: Theme.text
    font.pixelSize: Theme.bodySize
    verticalAlignment: Text.AlignVCenter
    Keys.onEscapePressed: event => {
        event.accepted = text !== stored
        show()
    }

    background: Rectangle {
        color: root.hovered || root.activeFocus ? Theme.raised : Theme.graphite
        Behavior on color { ColorAnimation { duration: Theme.quick } }
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 1
            color: root.activeFocus ? Theme.rubyLit : Theme.edge
        }
    }
}
