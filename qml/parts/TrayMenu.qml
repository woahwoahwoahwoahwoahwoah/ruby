import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes

// Opens beside Ruby's icon in the notification area and closes as soon as something else is used.
Window {
    id: root

    signal openChosen
    signal exitChosen

    function popup(icon, room) {
        const above = icon.y - height - 8
        const top = above >= room.y ? above : icon.y + icon.height + 8
        x = Math.max(room.x + 8, Math.min(icon.x + (icon.width - width) / 2, room.x + room.width - width - 8))
        y = Math.max(room.y + 8, Math.min(top, room.y + room.height - height - 8))
        panel.forceActiveFocus()
        show()
        raise()
        requestActivate()
    }

    function hideUnlessActive() {
        if (!active)
            hide()
    }

    width: 184
    height: 130
    transientParent: null
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
    color: "transparent"
    title: qsTr("Ruby menu")
    onActiveChanged: Qt.callLater(hideUnlessActive)

    component Entry: AbstractButton {
        id: entry

        property string glyph
        readonly property bool lit: hovered || visualFocus

        width: parent.width
        height: 34
        Accessible.role: Accessible.MenuItem
        Accessible.name: text
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()
        onClicked: root.hide()

        background: Rectangle {
            color: entry.down ? Theme.pressed : entry.lit ? Theme.raised : "transparent"
            Rectangle {
                visible: entry.lit
                width: 2
                height: parent.height
                color: Theme.ruby
            }
        }
        contentItem: Item {
            Shape {
                x: 15
                anchors.verticalCenter: parent.verticalCenter
                width: 10
                height: 10
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: entry.lit ? Theme.rubyLit : Theme.textFaint
                    strokeWidth: 1.1
                    fillColor: "transparent"
                    PathSvg { path: entry.glyph }
                }
            }
            Words {
                x: 38
                anchors.verticalCenter: parent.verticalCenter
                text: entry.text
                color: entry.lit ? Theme.text : Theme.textMuted
            }
        }
    }

    Item {
        id: panel
        anchors.fill: parent
        focus: true
        Accessible.role: Accessible.PopupMenu
        Accessible.name: root.title
        Keys.onEscapePressed: root.hide()
        Keys.onDownPressed: (activeFocus || leave.activeFocus ? open : leave).forceActiveFocus(Qt.TabFocusReason)
        Keys.onUpPressed: (activeFocus || open.activeFocus ? leave : open).forceActiveFocus(Qt.TabFocusReason)

        Facet {
            anchors.fill: parent
            topLeft: 10
            bottomRight: 10
            color: Theme.charcoal
            line: Theme.edge
        }

        Item {
            width: parent.width
            height: 46
            Image {
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                source: "assets/ruby-small.svg"
                sourceSize: Qt.size(16, 16)
            }
            Text {
                x: 38
                anchors.verticalCenter: parent.verticalCenter
                text: "Ruby"
                color: Theme.text
                font { family: Theme.display; pixelSize: 14; weight: Font.DemiBold }
            }
            StatusMark { anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } }
            Rule { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 12; rightMargin: 12 } }
        }

        Column {
            x: 1
            y: 52
            width: parent.width - 2
            Entry {
                id: open
                text: qsTr("Open Ruby")
                glyph: "M0.5 0.5H7L9.5 3V9.5H0.5Z"
                onClicked: root.openChosen()
            }
            Entry {
                id: leave
                text: qsTr("Exit")
                glyph: "M0.5 0.5L9.5 9.5M9.5 0.5L0.5 9.5"
                onClicked: root.exitChosen()
            }
        }

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Theme.ruby
                strokeWidth: 2
                fillColor: "transparent"
                joinStyle: ShapePath.MiterJoin
                PathSvg {
                    readonly property real right: root.width - 1
                    readonly property real bottom: root.height - 1
                    path: `M1 28V11L11 1H28M${right} ${bottom - 27}V${bottom - 10}L${right - 10} ${bottom}H${right - 27}`
                }
            }
        }
    }
}
