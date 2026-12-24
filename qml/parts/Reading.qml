import QtQuick

Item {
    id: root

    property string label
    property string value
    property color tone: Theme.text

    implicitWidth: 260
    implicitHeight: 34

    Words {
        anchors { left: parent.left; right: figure.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
        role: Words.Muted
        text: root.label
    }
    Figure {
        id: figure
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        text: root.value
        color: root.tone
    }
    Rule {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
    }
}
