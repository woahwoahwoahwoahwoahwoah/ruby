import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes

// Rows that most people never need. They stay folded away until asked for.
Column {
    id: root

    property bool open: false
    default property alias rows: list.data

    width: parent ? parent.width : 0

    AbstractButton {
        id: handle
        height: 36
        text: root.open ? qsTr("Fewer settings") : qsTr("More settings")
        focusPolicy: Qt.StrongFocus
        onClicked: root.open = !root.open
        HoverHandler { cursorShape: Qt.PointingHandCursor }

        contentItem: Row {
            spacing: 9
            Shape {
                anchors.verticalCenter: parent.verticalCenter
                width: 9
                height: 5
                rotation: root.open ? 180 : 0
                preferredRendererType: Shape.CurveRenderer
                Behavior on rotation { NumberAnimation { duration: Theme.quick } }
                ShapePath {
                    fillColor: root.open ? Theme.rubyLit : Theme.textMuted
                    strokeWidth: -1
                    PathLine { x: 9; y: 0 }
                    PathLine { x: 6; y: 5 }
                    PathLine { x: 3; y: 5 }
                }
            }
            Words {
                anchors.verticalCenter: parent.verticalCenter
                text: handle.text
                color: handle.hovered || handle.visualFocus ? Theme.text : Theme.textMuted
                font.underline: handle.visualFocus
            }
        }
    }
    Item {
        width: parent.width
        height: root.open ? list.height : 0
        visible: height > 0
        clip: true
        Behavior on height { NumberAnimation { duration: Theme.steady; easing.type: Easing.OutCubic } }

        Column {
            id: list
            width: parent.width
        }
    }
}
