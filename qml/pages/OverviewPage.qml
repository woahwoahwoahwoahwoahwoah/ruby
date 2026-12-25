import QtQuick
import QtQuick.Layouts

Item {
    id: root

    signal activityRequested

    readonly property real boardSide: Math.min(height - 2 * Theme.gutter, width - 330 - 3 * Theme.gutter)

    BoardView {
        id: board
        x: Theme.gutter - 4
        y: Theme.gutter
        width: root.boardSide
        height: root.boardSide
        message: Session.state === Session.Failed ? qsTr("Detection could not run")
               : Session.running ? qsTr("No board on screen yet") : qsTr("Detection is off")
        hint: Session.state === Session.Failed ? Session.failure
            : Session.running ? qsTr("Open a game or a diagram on %1. It appears here as soon as it is found.").arg(Session.source)
                              : qsTr("Start detection and Ruby will mirror any chessboard it sees on your display.")
    }

    ColumnLayout {
        anchors {
            left: board.right; leftMargin: Theme.gutter + 8
            right: parent.right; rightMargin: Theme.gutter
            top: parent.top; topMargin: Theme.gutter - 4
            bottom: parent.bottom; bottomMargin: Theme.gutter
        }
        spacing: 0

        Words {
            Layout.fillWidth: true
            role: Words.Title
            text: {
                switch (Session.state) {
                case Session.Starting: return qsTr("Starting detection")
                case Session.Searching: return qsTr("Looking for a board")
                case Session.Reading: return Session.boards.length === 1 ? qsTr("Reading 1 board")
                                                                         : qsTr("Reading %1 boards").arg(Session.boards.length)
                case Session.Failed: return qsTr("Detection failed")
                }
                return qsTr("Ready to start")
            }
        }
        Words {
            Layout.fillWidth: true
            Layout.topMargin: 3
            role: Words.Muted
            text: Session.running ? qsTr("Capturing %1, %2 × %3").arg(Session.source).arg(Session.frameSize.width).arg(Session.frameSize.height)
                                  : qsTr("%1 selected, not capturing").arg(Session.source)
        }
        DetectionSwitch { Layout.topMargin: 16 }

        BoardPicker { Layout.topMargin: 16 }

        ConfidenceBar {
            Layout.fillWidth: true
            Layout.topMargin: 22
            label: qsTr("Board match")
            known: Session.hasBoard
            value: Session.match
            threshold: Preferences.matchThreshold
        }
        ConfidenceBar {
            Layout.fillWidth: true
            Layout.topMargin: 6
            label: qsTr("Piece confidence")
            known: Session.pieceCount > 0
            value: Session.pieceConfidence
            threshold: Preferences.reviewBelow
        }

        Reading {
            Layout.fillWidth: true
            Layout.topMargin: 4
            label: qsTr("Boards detected")
            value: Session.boards.length
        }
        Reading {
            Layout.fillWidth: true
            label: qsTr("Pieces recognized")
            value: Session.pieceCount
        }
        Reading {
            Layout.fillWidth: true
            label: qsTr("Updates per second")
            value: !Session.running ? "–" : Session.rate < 1 ? qsTr("0, screen is still") : Math.round(Session.rate)
        }
        Reading {
            readonly property var best: Advisor.moves[0] ?? null
            Layout.fillWidth: true
            visible: Preferences.advisor
            label: qsTr("Recommended move")
            value: best ? best.san + "   " + best.score
                 : Advisor.state === Advisor.Waiting ? qsTr("in %1 s").arg(Math.ceil(Advisor.remaining)) : "–"
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 18
            Words { Layout.fillWidth: true; role: Words.Section; text: qsTr("Latest activity") }
            RubyButton {
                kind: RubyButton.Quiet
                text: qsTr("View all")
                onClicked: root.activityRequested()
            }
        }
        ListView {
            id: latest
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 4
            interactive: false
            clip: true
            model: Session.activity

            delegate: Item {
                id: entry

                required property string time
                required property string title

                width: ListView.view.width
                height: 24
                visible: y + height <= latest.height + latest.contentY

                Figure {
                    anchors.verticalCenter: parent.verticalCenter
                    text: entry.time
                    color: Theme.textFaint
                    font.pixelSize: 12
                }
                Words {
                    anchors { left: parent.left; leftMargin: 68; right: parent.right; verticalCenter: parent.verticalCenter }
                    text: entry.title
                    color: Theme.textMuted
                }
            }
            Words {
                visible: latest.count === 0
                role: Words.Meta
                text: qsTr("Nothing has happened yet.")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 10
            RubyButton {
                text: qsTr("Copy position")
                enabled: Session.hasBoard
                onClicked: Session.copy(Session.placement, qsTr("Position"))
                RubyToolTip { visible: parent.hovered; text: qsTr("Copy the piece placement in FEN notation") }
            }
            Item { Layout.fillWidth: true }
            Words { role: Words.Muted; text: qsTr("Overlay") }
            RubySwitch {
                Layout.leftMargin: 6
                checked: Preferences.overlay
                Accessible.name: qsTr("Overlay")
                onToggled: Preferences.overlay = checked
            }
        }
    }
}
