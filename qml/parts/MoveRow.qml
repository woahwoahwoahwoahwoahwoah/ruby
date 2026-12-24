import QtQuick

// One advised move with what the engine says for it and how it expects the game to go on.
Item {
    id: root

    required property int index
    readonly property var advice: Advisor.moves[index] ?? null
    readonly property bool best: index === 0

    implicitHeight: best ? 50 : 34
    Accessible.role: Accessible.ListItem
    Accessible.name: advice ? qsTr("%1: %2, %3").arg(index + 1).arg(advice.san).arg(advice.score) : ""

    Rectangle {
        anchors.fill: parent
        visible: root.best
        color: Theme.graphite
        Rectangle { width: 2; height: parent.height; color: root.advice ? Theme.ruby : Theme.edge }
    }
    Facet {
        id: gem
        x: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 18
        height: 18
        topLeft: 4
        bottomRight: 4
        color: !root.advice ? "transparent" : root.best ? Theme.ruby : Theme.crimson
        line: !root.advice ? Theme.edge : root.best ? Theme.rubyLit : Theme.garnet
        Figure {
            anchors.centerIn: parent
            text: root.index + 1
            color: root.advice ? "#FFFFFF" : Theme.textFaint
            font { pixelSize: 13; weight: Font.DemiBold }
        }
    }
    Words {
        id: san
        x: 42
        anchors.verticalCenter: parent.verticalCenter
        width: root.best ? 84 : 66
        role: root.best ? Words.Title : Words.Body
        text: root.advice?.san ?? "–"
        color: root.advice ? Theme.text : Theme.textFaint
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 12
        elide: Text.ElideNone
    }
    Words {
        anchors { left: san.right; leftMargin: 8; right: score.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
        role: Words.Muted
        text: root.advice?.line ?? ""
    }
    Figure {
        id: score
        anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
        text: root.advice?.score ?? ""
        font.pixelSize: root.best ? 20 : 14
    }
    Rule {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        visible: !root.best
    }
}
