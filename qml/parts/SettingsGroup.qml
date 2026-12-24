import QtQuick

Item {
    id: root

    property string title
    property string note
    default property alias rows: list.data

    width: parent ? parent.width : 0
    height: Math.max(list.height, heading.height) + 36

    Rule { width: parent.width }

    Column {
        id: heading
        y: 18
        width: 190
        spacing: 4
        Words { role: Words.Section; text: root.title }
        Words { width: parent.width - 16; role: Words.Meta; text: root.note; wrapMode: Text.Wrap }
    }
    Column {
        id: list
        x: 214
        y: 12
        width: parent.width - x
    }
}
