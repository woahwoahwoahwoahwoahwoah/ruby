import QtQuick
import QtQuick.Shapes

// The shape is wrapped because a Shape takes its drawing for its natural size, which a control's size depends on.
Item {
    id: root

    property real topLeft: 0
    property real topRight: 0
    property real bottomRight: 0
    property real bottomLeft: 0
    property color color: "transparent"
    property color line: "transparent"
    readonly property real inset: line.a > 0 ? 0.5 : 0

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: root.color
            strokeColor: root.line
            strokeWidth: root.line.a > 0 ? 1 : -1
            startX: root.inset + root.topLeft
            startY: root.inset
            PathLine { x: root.width - root.inset - root.topRight; y: root.inset }
            PathLine { x: root.width - root.inset; y: root.inset + root.topRight }
            PathLine { x: root.width - root.inset; y: root.height - root.inset - root.bottomRight }
            PathLine { x: root.width - root.inset - root.bottomRight; y: root.height - root.inset }
            PathLine { x: root.inset + root.bottomLeft; y: root.height - root.inset }
            PathLine { x: root.inset; y: root.height - root.inset - root.bottomLeft }
            PathLine { x: root.inset; y: root.inset + root.topLeft }
            PathLine { x: root.inset + root.topLeft; y: root.inset }
        }
    }
}
