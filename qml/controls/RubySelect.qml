import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes

ComboBox {
    id: root

    implicitWidth: parent?.controlWidth ?? 220
    implicitHeight: Theme.controlHeight
    textRole: "text"
    valueRole: "value"
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    contentItem: Text {
        leftPadding: 10
        rightPadding: 28
        text: root.displayText
        color: Theme.text
        font.pixelSize: Theme.bodySize
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Shape {
        x: root.width - 20
        y: (root.height - 5) / 2
        width: 9
        height: 5
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: root.popup.visible ? Theme.rubyLit : Theme.textMuted
            strokeWidth: -1
            PathLine { x: 9; y: 0 }
            PathLine { x: 6; y: 5 }
            PathLine { x: 3; y: 5 }
        }
    }

    background: Rectangle {
        color: root.down || root.hovered ? Theme.raised : Theme.graphite
        Behavior on color { ColorAnimation { duration: Theme.quick } }
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 1
            color: root.visualFocus || root.popup.visible ? Theme.rubyLit : Theme.edge
        }
    }

    delegate: ItemDelegate {
        id: option

        required property int index
        required property var modelData
        readonly property bool chosen: root.currentIndex === index

        width: ListView.view.width
        height: 30
        highlighted: root.highlightedIndex === index
        contentItem: Text {
            leftPadding: 4
            text: option.modelData.text
            color: option.chosen || option.highlighted ? Theme.text : Theme.textMuted
            font.pixelSize: Theme.bodySize
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            color: option.highlighted ? Theme.pressed : "transparent"
            Rectangle {
                visible: option.chosen
                width: 2
                height: parent.height
                color: Theme.ruby
            }
        }
    }

    popup: Popup {
        y: root.height + 3
        width: root.width
        padding: 5
        implicitHeight: contentItem.implicitHeight + 10
        contentItem: ListView {
            clip: true
            implicitHeight: Math.min(contentHeight, 240)
            model: root.popup.visible ? root.delegateModel : null
            currentIndex: root.highlightedIndex
        }
        background: Facet {
            bottomRight: Theme.cut + 3
            color: Theme.raised
            line: Theme.edge
        }
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.quick } }
        exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Theme.quick } }
    }
}
