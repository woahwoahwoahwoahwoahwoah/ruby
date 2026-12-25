import QtQuick

Item {
    id: root

    property string title
    property string note
    default property alias rows: list.data
    readonly property int headingWidth: Math.round(Math.max(190, Math.min(300, width * 0.22)))

    width: parent ? parent.width : 0
    height: Math.max(list.height, heading.height) + 36

    Rule { width: parent.width }

    Column {
        id: heading
        y: 18
        width: root.headingWidth
        spacing: 4
        Words { role: Words.Section; text: root.title }
        Words { width: parent.width - 16; role: Words.Meta; text: root.note; wrapMode: Text.Wrap }
    }
    Column {
        id: list
        x: root.headingWidth + Theme.gutter
        y: 12
        width: parent.width - x
    }
}
