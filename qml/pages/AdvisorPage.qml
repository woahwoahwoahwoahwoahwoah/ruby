import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: root

    readonly property real boardSide: Math.min(height - 2 * Theme.gutter, width - 330 - 3 * Theme.gutter)
    readonly property int wanted: Preferences.advisorSeveral ? Preferences.advisorMoves : 1
    readonly property var facts: Advisor.statistics
    readonly property bool known: facts.depth !== undefined
    readonly property bool foretells: Preferences.advisorEngine === Advisor.Maia
    readonly property bool startable: Advisor.state === Advisor.Off || Advisor.state === Advisor.Idle || Advisor.state === Advisor.Failed
    readonly property bool asking: Advisor.state === Advisor.AskSide || Advisor.state === Advisor.AskTurn
    readonly property bool waiting: Advisor.state === Advisor.Waiting

    function brief(count) {
        const steps = [[1e9, qsTr("%1 B")], [1e6, qsTr("%1 M")], [1e3, qsTr("%1 k")]]
        for (const [size, text] of steps)
            if (count >= size)
                return text.arg((count / size).toLocaleString(Qt.locale(), "f", count / size < 100 ? 1 : 0))
        return count
    }

    BoardView {
        id: board
        x: Theme.gutter - 4
        y: Theme.gutter
        width: root.boardSide
        height: root.boardSide
        showRecent: false
        message: Advisor.headline
        hint: Advisor.detail
    }
    MoveArrows {
        x: board.x + board.gutter
        y: board.y
        width: board.side
        height: board.side
        plane: Qt.matrix4x4(board.cell, 0, 0, 0, 0, board.cell, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)
        moves: root.visible ? Advisor.moves : []
        waited: Advisor.waited
    }

    component Fact: Column {
        id: fact

        property string label
        property string value

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: 2
        Words { role: Words.Meta; text: fact.label }
        Figure { text: root.known ? fact.value : "–"; color: root.known ? Theme.text : Theme.textFaint }
    }

    ColumnLayout {
        anchors {
            left: board.right; leftMargin: Theme.gutter + 8
            right: parent.right; rightMargin: Theme.gutter
            top: parent.top; topMargin: Theme.gutter - 4
            bottom: parent.bottom; bottomMargin: Theme.gutter
        }
        spacing: 0

        Words { Layout.fillWidth: true; role: Words.Title; text: Advisor.headline }
        Words {
            Layout.fillWidth: true
            Layout.topMargin: 3
            role: Words.Muted
            text: Advisor.detail
            wrapMode: Text.Wrap
        }
        RubyButton {
            Layout.topMargin: 12
            visible: root.startable
            kind: RubyButton.Primary
            text: Advisor.state === Advisor.Off ? qsTr("Turn on advisor")
                : Advisor.state === Advisor.Idle ? qsTr("Start detection") : qsTr("Try again")
            onClicked: Advisor.state === Advisor.Off ? Preferences.advisor = true
                     : Advisor.state === Advisor.Idle ? Session.start() : Advisor.retry()
        }
        Row {
            Layout.topMargin: 12
            visible: root.asking
            spacing: 8
            Repeater {
                model: [{ text: qsTr("White"), value: Advisor.White }, { text: qsTr("Black"), value: Advisor.Black }]
                RubyButton {
                    required property var modelData
                    text: modelData.text
                    onClicked: Advisor.state === Advisor.AskSide ? Advisor.chooseSide(modelData.value) : Advisor.chooseTurn(modelData.value)
                }
            }
        }
        BoardPicker { Layout.topMargin: 12 }

        Flickable {
            id: results
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 16
            contentHeight: found.height
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            clip: interactive
            ScrollBar.vertical: RubyScrollBar {}

            Column {
                id: found
                width: results.width
                spacing: 14

                Column {
                    width: parent.width
                    Countdown { width: parent.width; visible: root.waiting }
                    Repeater {
                        model: root.wanted
                        MoveRow { width: parent.width; visible: !root.waiting || !best }
                    }
                }
                RowLayout {
                    width: parent.width
                    visible: !root.startable && !root.asking && root.foretells
                    spacing: 8
                    Fact { label: qsTr("White wins"); value: Theme.percent((root.facts.whiteWins ?? 0) / 1000) }
                    Fact { label: qsTr("Draw"); value: Theme.percent((root.facts.draw ?? 0) / 1000) }
                    Fact { label: qsTr("Black wins"); value: Theme.percent((root.facts.blackWins ?? 0) / 1000) }
                }
                RowLayout {
                    width: parent.width
                    visible: !root.startable && !root.asking && !root.foretells
                    spacing: 8
                    Fact { label: qsTr("Depth"); value: root.facts.reach ? qsTr("%1 of %2").arg(root.facts.depth).arg(root.facts.reach) : root.facts.depth ?? "" }
                    Fact { label: qsTr("Calculated"); value: qsTr("%1 s").arg(((root.facts.elapsed ?? 0) / 1000).toLocaleString(Qt.locale(), "f", 1)) }
                    Fact { label: qsTr("Positions"); value: root.brief(root.facts.nodes ?? 0) }
                    Fact { label: qsTr("Per second"); value: root.brief(root.facts.speed ?? 0) }
                }
                Words {
                    width: parent.width
                    role: Words.Meta
                    text: [Personalities.summary(Engines.current, Advisor.moods), Effects.summary(Engines.current, Advisor.applied)]
                              .filter(part => part !== "").join("\n")
                    visible: text !== "" && !root.startable
                    wrapMode: Text.Wrap
                }
            }
        }

        SettingRow {
            Layout.fillWidth: true
            enabled: Preferences.orientation === Session.Automatic && (Advisor.side !== Advisor.Unknown || Advisor.state === Advisor.AskSide)
            opacity: enabled ? 1 : 0.45
            label: qsTr("At the bottom")
            RubyFilter {
                value: Advisor.side
                options: [{ text: qsTr("White"), value: Advisor.White }, { text: qsTr("Black"), value: Advisor.Black }]
                onPicked: value => Advisor.chooseSide(value)
            }
        }
        SettingRow {
            Layout.fillWidth: true
            enabled: Advisor.turn !== Advisor.Unknown || Advisor.state === Advisor.AskTurn
            opacity: enabled ? 1 : 0.45
            label: qsTr("To move")
            RubyFilter {
                value: Advisor.turn
                options: [{ text: qsTr("White"), value: Advisor.White }, { text: qsTr("Black"), value: Advisor.Black }]
                onPicked: value => Advisor.chooseTurn(value)
            }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Moves shown")
            RubyFilter {
                value: root.wanted
                options: [1, 2, 3, 4, 5].map(count => ({ text: String(count), value: count }))
                onPicked: value => {
                    Preferences.advisorSeveral = value > 1
                    if (value > 1)
                        Preferences.advisorMoves = value
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 10
            RubyButton {
                text: qsTr("Copy FEN")
                enabled: Advisor.fen !== ""
                onClicked: Session.copy(Advisor.fen, qsTr("FEN"))
                RubyToolTip { visible: parent.hovered; text: qsTr("Copy the position with side to move and castling rights") }
            }
            Item { Layout.fillWidth: true }
            Words { role: Words.Muted; text: qsTr("Show on the board") }
            RubySwitch {
                Layout.leftMargin: 6
                checked: Preferences.advisorOnBoard
                Accessible.name: qsTr("Show on the board")
                onToggled: Preferences.advisorOnBoard = checked
            }
        }
    }
}
