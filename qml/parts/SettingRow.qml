import QtQuick

Item {
    id: root

    property string label
    property string note
    property string value
    default property alias control: slot.data
    readonly property int controlWidth: Math.round(Math.max(220, Math.min(440, width * 0.34)))

    width: parent ? parent.width : 0
    implicitHeight: Math.max(42, words.height + 14)

    Column {
        id: words
        anchors { left: parent.left; right: figure.left; rightMargin: 20; verticalCenter: parent.verticalCenter }
        spacing: 1
        Words { width: parent.width; text: root.label }
        Words {
            width: parent.width
            role: Words.Meta
            text: root.note
            visible: text !== ""
            wrapMode: Text.Wrap
        }
    }
    Figure {
        id: figure
        anchors { right: slot.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
        text: root.value
    }
    Item {
        id: slot
        readonly property int controlWidth: root.controlWidth
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: childrenRect.width
        height: childrenRect.height
    }
}
