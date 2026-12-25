import QtQuick
import QtQuick.Controls.Basic

Flow {
    id: root

    required property var options
    property int value: 0
    signal picked(int value)

    spacing: 0
    Accessible.role: Accessible.Grouping

    Repeater {
        model: root.options

        AbstractButton {
            id: option

            required property var modelData
            readonly property bool chosen: root.value === modelData.value

            text: modelData.text
            height: Theme.controlHeight
            leftPadding: 12
            rightPadding: 12
            checkable: true
            checked: chosen
            focusPolicy: Qt.StrongFocus
            onClicked: root.picked(modelData.value)
            HoverHandler { cursorShape: Qt.PointingHandCursor }

            contentItem: Text {
                text: option.text
                color: option.chosen || option.hovered ? Theme.text : Theme.textMuted
                font.pixelSize: Theme.bodySize
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                color: option.chosen ? Theme.raised : "transparent"
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: option.visualFocus ? Theme.text : option.chosen ? Theme.ruby : Theme.edge
                }
            }
        }
    }
}
