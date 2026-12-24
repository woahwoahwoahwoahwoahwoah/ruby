import QtQuick
import QtQuick.Controls.Basic

// The engines side by side. The one at work is marked.
Row {
    id: root

    property int value: 0
    signal picked(int value)

    spacing: 10
    Accessible.role: Accessible.Grouping

    Repeater {
        id: tiles
        model: [
            { value: Advisor.RubyEngine, about: qsTr("Ruby's own engine. Calculates ahead and can be shaped the most.") },
            { value: Advisor.Stockfish, about: qsTr("The strongest of the three. Calculates ahead.") },
            { value: Advisor.Maia, about: qsTr("A neural network that plays the moves people would play.") }
        ]

        AbstractButton {
            id: tile

            required property var modelData
            readonly property bool chosen: root.value === modelData.value

            width: (root.width - (tiles.count - 1) * root.spacing) / tiles.count
            height: 84
            leftPadding: 16
            rightPadding: 12
            text: Advisor.traitsOf(modelData.value).name
            checkable: true
            checked: chosen
            focusPolicy: Qt.StrongFocus
            Accessible.description: modelData.about
            onClicked: root.picked(modelData.value)
            HoverHandler { cursorShape: Qt.PointingHandCursor }

            contentItem: Column {
                topPadding: 13
                spacing: 3
                Words {
                    width: parent.width
                    role: Words.Section
                    text: tile.text
                    color: tile.chosen || tile.hovered ? Theme.text : Theme.textMuted
                }
                Words { width: parent.width; role: Words.Meta; text: tile.modelData.about; wrapMode: Text.Wrap }
            }
            background: Facet {
                topLeft: Theme.cut
                bottomRight: Theme.cut
                color: tile.down ? Theme.pressed : tile.chosen || tile.hovered ? Theme.raised : Theme.graphite
                line: tile.visualFocus ? Theme.text : tile.chosen ? Theme.ruby : Theme.edge
                Behavior on color { ColorAnimation { duration: Theme.quick } }
            }
        }
    }
}
