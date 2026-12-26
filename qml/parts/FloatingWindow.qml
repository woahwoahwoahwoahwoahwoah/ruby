import QtCore
import QtQuick
import QtQuick.Controls.Basic

Window {
    id: root

    required property Window main
    required property string name
    property string subject
    property bool open: false
    default property alias content: list.data

    function bring() {
        if (!open) {
            settle()
            open = true
        }
        raise()
        requestActivate()
    }
    function reveal(item) {
        const top = item.mapToItem(list, 0, 0).y
        const most = Math.max(0, body.contentHeight - body.height)
        body.contentY = Math.min(most, Math.max(top + item.height + 60 - body.height, Math.min(body.contentY, top)))
    }
    function settle() {
        const wanted = place.known ? Qt.point(place.left, place.top)
                                   : Qt.point(main.x + (main.width - width) / 2, main.y + (main.height - height) / 2)
        const middle = wanted.x + width / 2
        const holds = screen => middle >= screen.virtualX && middle < screen.virtualX + screen.width
                             && wanted.y >= screen.virtualY && wanted.y < screen.virtualY + screen.height
        const room = Array.from(Application.screens).find(holds) ?? main.screen
        x = Math.max(room.virtualX, Math.min(wanted.x, room.virtualX + room.width - width))
        y = Math.max(room.virtualY, Math.min(wanted.y, room.virtualY + room.height - height))
    }

    width: 500
    height: 620
    minimumWidth: width
    maximumWidth: width
    minimumHeight: height
    maximumHeight: height
    visible: open && main.visible
    transientParent: main
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.NoDropShadowWindowHint | (Preferences.stayOnTop ? Qt.WindowStaysOnTopHint : 0)
    color: "transparent"
    contentItem.Keys.onEscapePressed: open = false
    onXChanged: if (open) remember.restart()
    onYChanged: if (open) remember.restart()
    onClosing: open = false

    Settings {
        id: place
        category: root.name
        property bool known: false
        property int left: 0
        property int top: 0
    }
    Timer {
        id: remember
        interval: 400
        onTriggered: {
            place.left = root.x
            place.top = root.y
            place.known = true
        }
    }

    Casing {
        anchors.fill: parent
        Accessible.role: Accessible.Dialog
        Accessible.name: root.title

        Item {
            id: header
            width: parent.width
            height: 60

            DragHandler {
                target: null
                onActiveChanged: if (active) root.startSystemMove()
            }
            Column {
                x: Theme.gutter
                anchors.verticalCenter: parent.verticalCenter
                spacing: 1
                Words { role: Words.Section; text: root.title }
                Words { role: Words.Meta; text: root.subject }
            }
            CaptionButton {
                anchors { right: parent.right; rightMargin: 1 }
                y: 1
                height: 36
                glyph: CaptionButton.Close
                name: qsTr("Close")
                onClicked: root.open = false
            }
            Rule { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 1; rightMargin: 1 } }
        }
        Flickable {
            id: body
            anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; margins: 1; bottomMargin: 12 }
            contentHeight: list.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.vertical: RubyScrollBar {}

            Column {
                id: list
                x: Theme.gutter - 1
                width: body.width - 2 * x
                topPadding: 12
                bottomPadding: 12
            }
        }
    }
}
