import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes

Item {
    id: root

    required property var model
    property int currentIndex: 0
    readonly property int count: tabs.count
    readonly property Item currentTab: tabs.count > currentIndex ? tabs.itemAt(currentIndex) : null

    implicitWidth: row.width
    Accessible.role: Accessible.PageTabList

    Row {
        id: row
        height: parent.height

        Repeater {
            id: tabs
            model: root.model

            AbstractButton {
                id: tab

                required property string modelData
                required property int index
                readonly property bool current: root.currentIndex === index

                height: row.height
                leftPadding: 14
                rightPadding: 14
                text: modelData
                focusPolicy: Qt.TabFocus
                onClicked: root.currentIndex = index
                Accessible.role: Accessible.PageTab
                Accessible.name: text
                Accessible.selected: current
                Keys.onLeftPressed: tabs.itemAt(Math.max(0, index - 1)).forceActiveFocus(Qt.TabFocusReason)
                Keys.onRightPressed: tabs.itemAt(Math.min(tabs.count - 1, index + 1)).forceActiveFocus(Qt.TabFocusReason)

                contentItem: Text {
                    text: tab.text
                    color: tab.current ? Theme.text : tab.hovered ? "#D2CBCF" : Theme.textMuted
                    font.pixelSize: Theme.bodySize
                    font.underline: tab.visualFocus
                    verticalAlignment: Text.AlignVCenter
                    Behavior on color { ColorAnimation { duration: Theme.quick } }
                }
            }
        }
    }

    Shape {
        id: marker

        property real span: root.currentTab ? root.currentTab.width - 16 : 0

        x: root.currentTab ? root.currentTab.x + 8 : 0
        y: root.height - 4
        width: span
        height: 4
        preferredRendererType: Shape.CurveRenderer
        Behavior on x { NumberAnimation { duration: Theme.steady; easing.type: Easing.OutCubic } }
        Behavior on span { NumberAnimation { duration: Theme.steady; easing.type: Easing.OutCubic } }

        ShapePath {
            fillColor: Theme.ruby
            strokeWidth: -1
            startX: 4
            PathLine { x: marker.span - 4; y: 0 }
            PathLine { x: marker.span; y: 4 }
            PathLine { x: 0; y: 4 }
            PathLine { x: 4; y: 0 }
        }
        ShapePath {
            fillColor: Theme.rubyLit
            strokeWidth: -1
            startX: 4
            PathLine { x: marker.span * 0.45; y: 0 }
            PathLine { x: marker.span * 0.45 - 4; y: 4 }
            PathLine { x: 0; y: 4 }
            PathLine { x: 4; y: 0 }
        }
    }
}
