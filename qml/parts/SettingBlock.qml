import QtQuick

Column {
    id: root

    property string label
    property string value
    property string note
    default property alias control: slot.data

    width: parent ? parent.width : 0
    topPadding: 9
    bottomPadding: 9
    spacing: 3

    Item {
        width: parent.width
        height: name.height
        Words { id: name; anchors { left: parent.left; right: figure.left; rightMargin: 10 } text: root.label }
        Figure { id: figure; anchors { right: parent.right; baseline: name.baseline } text: root.value }
    }
    Item {
        id: slot
        readonly property int controlWidth: root.width
        width: parent.width
        height: childrenRect.height
    }
    Words {
        width: parent.width
        role: Words.Meta
        text: root.note
        visible: text !== ""
        wrapMode: Text.Wrap
    }
}
