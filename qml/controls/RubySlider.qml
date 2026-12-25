import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes

Slider {
    id: root

    property real origin: from

    implicitWidth: parent?.controlWidth ?? 220
    implicitHeight: 24
    padding: 0
    snapMode: Slider.SnapAlways
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    background: Item {
        Rectangle {
            y: (root.height - height) / 2
            width: root.width
            height: 2
            color: Theme.edge
        }
        Rectangle {
            readonly property real start: root.origin > root.from
                ? root.handle.width / 2 + (root.origin - root.from) / (root.to - root.from) * (root.width - root.handle.width) : 0
            readonly property real end: root.handle.x + root.handle.width / 2
            x: Math.min(start, end)
            y: (root.height - height) / 2
            width: Math.abs(end - start)
            height: 2
            color: Theme.ruby
            Rectangle {
                visible: root.origin > root.from
                x: parent.start - parent.x - 1
                y: -3
                width: 2
                height: 8
                color: Theme.edge
            }
        }
    }

    handle: Shape {
        x: root.visualPosition * (root.width - width)
        y: (root.height - height) / 2
        width: 12
        height: 18
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: root.pressed ? Theme.rubyLit : root.hovered ? "#FFFFFF" : Theme.text
            strokeColor: root.visualFocus ? Theme.rubyLit : Theme.onyx
            strokeWidth: 2
            startX: 3; startY: 1
            PathLine { x: 9; y: 1 }
            PathLine { x: 11; y: 5 }
            PathLine { x: 11; y: 11 }
            PathLine { x: 8; y: 17 }
            PathLine { x: 4; y: 17 }
            PathLine { x: 1; y: 11 }
            PathLine { x: 1; y: 5 }
            PathLine { x: 3; y: 1 }
        }
    }
}
