import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes

AbstractButton {
    id: root

    enum Glyph { Minimize, Maximize, Restore, Close, Up, Down }

    required property int glyph
    required property string name
    property bool lit: false
    readonly property bool active: hovered || lit || visualFocus

    width: 44
    height: parent.height
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.NoFocus
    Accessible.name: name

    background: Rectangle {
        color: !root.active ? "transparent" : root.glyph === CaptionButton.Close
             ? (root.down ? Theme.rubyDeep : Theme.ruby) : (root.down ? Theme.pressed : Theme.raised)
        Behavior on color { ColorAnimation { duration: Theme.quick } }
    }

    contentItem: Item {
        Shape {
            anchors.centerIn: parent
            width: 10
            height: 10
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: root.active ? Theme.text : Theme.textMuted
                strokeWidth: 1.1
                fillColor: "transparent"
                PathSvg {
                    path: ["M0 5.5H10", "M0.5 0.5H7L9.5 3V9.5H0.5Z", "M0.5 2.5H5.5L7.5 4.5V9.5H0.5ZM2.5 0.5H7L9.5 3V7.5",
                           "M0.5 0.5L9.5 9.5M9.5 0.5L0.5 9.5", "M1 7L5 3L9 7", "M1 3L5 7L9 3"][root.glyph]
                }
            }
        }
    }
}
