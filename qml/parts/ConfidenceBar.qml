import QtQuick

Item {
    id: root

    property string label
    property real value: 0
    property real threshold: 0
    property bool known: true
    readonly property bool low: known && value < threshold

    implicitWidth: 260
    implicitHeight: 42
    Accessible.role: Accessible.ProgressBar
    Accessible.name: label

    Words {
        anchors.left: parent.left
        text: root.label
        role: Words.Muted
    }
    Figure {
        anchors { right: parent.right; baseline: parent.top; baselineOffset: 14 }
        text: root.known ? Theme.percent(root.value) : "–"
        color: root.low ? Theme.caution : root.known ? Theme.text : Theme.textFaint
        font.pixelSize: 18
    }
    Item {
        y: 27
        width: parent.width
        height: 5
        clip: true

        Facet {
            anchors.fill: parent
            bottomRight: 5
            color: Theme.raised
        }
        Facet {
            width: parent.width
            height: parent.height
            x: root.known ? -width * (1 - root.value) : -width
            bottomRight: 5
            color: root.low ? Theme.caution : Theme.ruby
            Behavior on x { enabled: root.visible; NumberAnimation { duration: Theme.steady; easing.type: Easing.OutCubic } }
        }
    }
    Rectangle {
        visible: root.threshold > 0
        x: Math.round(root.width * root.threshold)
        y: 25
        width: 1
        height: 9
        color: Theme.textMuted
    }
}
