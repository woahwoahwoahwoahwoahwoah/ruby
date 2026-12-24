import QtQuick

ListView {
    id: root

    width: 300
    height: contentHeight
    spacing: 8
    interactive: false
    verticalLayoutDirection: ListView.BottomToTop
    model: ListModel { id: notices }

    add: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.steady }
        NumberAnimation { property: "x"; from: 18; to: 0; duration: Theme.steady; easing.type: Easing.OutCubic }
    }
    remove: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Theme.steady } }
    displaced: Transition { NumberAnimation { property: "y"; duration: Theme.steady; easing.type: Easing.OutCubic } }

    Connections {
        target: Session
        function onNotice(tone, title, detail) {
            if (!Preferences.notices && tone !== Session.Problem)
                return
            notices.insert(0, { tone: tone, title: title, detail: detail })
            if (notices.count > 3)
                notices.remove(3)
        }
    }

    delegate: Item {
        id: notice

        required property int index
        required property int tone
        required property string title
        required property string detail

        width: root.width
        height: words.implicitHeight + 22
        Accessible.role: Accessible.AlertMessage
        Accessible.name: title + " " + detail

        Facet {
            anchors.fill: parent
            topLeft: 10
            color: Theme.raised
            line: Theme.edge
        }
        Facet {
            x: 14
            y: 15
            width: 8
            height: 10
            topLeft: 2.5
            topRight: 2.5
            bottomLeft: 3
            bottomRight: 3
            color: Theme.toneColor(notice.tone)
        }
        Column {
            id: words
            x: 32
            y: 11
            width: parent.width - 46
            spacing: 2
            Words { width: parent.width; text: notice.title }
            Words {
                width: parent.width
                role: Words.Muted
                font.pixelSize: Theme.metaSize
                text: notice.detail
                visible: text !== ""
                wrapMode: Text.Wrap
            }
        }
        HoverHandler { id: hover }
        TapHandler { onTapped: notices.remove(notice.index) }
        Timer {
            running: !hover.hovered
            interval: notice.tone === Session.Problem ? 9000 : 3200
            onTriggered: notices.remove(notice.index)
        }
    }
}
