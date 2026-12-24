import QtQuick
import QtQuick.Layouts

Item {
    id: root

    property string pinned: ""
    property string hovered: ""

    readonly property real boardSide: Math.min(height - 2 * Theme.gutter, width - 360 - 3 * Theme.gutter)
    readonly property int whiteCount: Session.census.reduce((sum, row) => sum + row.white, 0)
    readonly property int blackCount: Session.census.reduce((sum, row) => sum + row.black, 0)

    BoardView {
        id: board
        x: Theme.gutter - 4
        y: Theme.gutter
        width: root.boardSide
        height: root.boardSide
        showConfidence: true
        kind: Session.hasBoard ? (root.hovered || root.pinned) : ""
        message: qsTr("No pieces to show")
        hint: Session.running ? qsTr("Pieces appear here once a board is found.") : qsTr("Start detection to read the pieces on a board.")
    }

    ColumnLayout {
        anchors {
            left: board.right; leftMargin: Theme.gutter + 8
            right: parent.right; rightMargin: Theme.gutter
            top: parent.top; topMargin: Theme.gutter - 4
        }
        spacing: 0

        Words {
            Layout.fillWidth: true
            role: Words.Title
            text: Session.pieceCount === 1 ? qsTr("1 piece recognized") : qsTr("%1 pieces recognized").arg(Session.pieceCount)
        }
        Words {
            Layout.fillWidth: true
            Layout.topMargin: 3
            role: Words.Muted
            text: qsTr("%1 of 64 squares occupied").arg(Session.pieceCount)
        }
        BoardPicker { Layout.topMargin: 14 }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 20
            Layout.bottomMargin: 6
            spacing: 0
            Words { Layout.fillWidth: true; role: Words.Meta; text: qsTr("Piece") }
            Words { Layout.preferredWidth: 60; role: Words.Meta; text: qsTr("White"); horizontalAlignment: Text.AlignRight }
            Words { Layout.preferredWidth: 60; role: Words.Meta; text: qsTr("Black"); horizontalAlignment: Text.AlignRight }
            Words { Layout.preferredWidth: 92; rightPadding: 8; role: Words.Meta; text: qsTr("Confidence"); horizontalAlignment: Text.AlignRight }
        }
        Rule { Layout.fillWidth: true }

        Repeater {
            model: 6

            Rectangle {
                id: row

                required property int index
                readonly property var entry: Session.census[index] ?? ({ kind: "", name: "", white: 0, black: 0, confidence: 0 })
                readonly property bool present: entry.white + entry.black > 0

                Layout.fillWidth: true
                implicitHeight: 38
                color: root.pinned === entry.kind ? Theme.graphite : hover.hovered ? Theme.charcoal : "transparent"
                activeFocusOnTab: true
                border { width: activeFocus ? 1 : 0; color: Theme.textMuted }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("%1, %2 white, %3 black").arg(entry.name).arg(entry.white).arg(entry.black)
                Keys.onSpacePressed: toggle()
                Keys.onReturnPressed: toggle()
                onActiveFocusChanged: if (!activeFocus && root.pinned === entry.kind) root.pinned = ""

                function toggle() {
                    forceActiveFocus(Qt.MouseFocusReason)
                    root.pinned = root.pinned === entry.kind ? "" : entry.kind
                }

                HoverHandler {
                    id: hover
                    cursorShape: Qt.PointingHandCursor
                    onHoveredChanged: {
                        if (hovered)
                            root.hovered = row.entry.kind
                        else if (root.hovered === row.entry.kind)
                            root.hovered = ""
                    }
                }
                TapHandler { onTapped: row.toggle() }

                Rectangle { visible: root.pinned === row.entry.kind; width: 2; height: parent.height; color: Theme.ruby }
                RowLayout {
                    anchors.fill: parent
                    spacing: 0
                    Image {
                        Layout.leftMargin: 8
                        source: row.entry.kind ? "assets/pieces/w" + row.entry.kind + ".svg" : ""
                        sourceSize: Qt.size(26, 26)
                        opacity: row.present ? 1 : 0.35
                    }
                    Words { Layout.fillWidth: true; Layout.leftMargin: 8; text: row.entry.name; color: row.present ? Theme.text : Theme.textFaint }
                    Figure { Layout.preferredWidth: 60; text: row.entry.white; horizontalAlignment: Text.AlignRight; color: row.entry.white ? Theme.text : Theme.textFaint }
                    Figure { Layout.preferredWidth: 60; text: row.entry.black; horizontalAlignment: Text.AlignRight; color: row.entry.black ? Theme.text : Theme.textFaint }
                    Figure {
                        Layout.preferredWidth: 92
                        rightPadding: 8
                        text: row.present ? Theme.percent(row.entry.confidence) : "–"
                        horizontalAlignment: Text.AlignRight
                        color: row.present ? Theme.confidenceColor(row.entry.confidence) : Theme.textFaint
                    }
                }
                Rule { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            spacing: 0
            Words { Layout.fillWidth: true; Layout.leftMargin: 8; font.weight: Font.DemiBold; text: qsTr("Total") }
            Figure { Layout.preferredWidth: 60; text: root.whiteCount; horizontalAlignment: Text.AlignRight }
            Figure { Layout.preferredWidth: 60; text: root.blackCount; horizontalAlignment: Text.AlignRight }
            Figure {
                Layout.preferredWidth: 92
                rightPadding: 8
                text: Session.pieceCount ? Theme.percent(Session.pieceConfidence) : "–"
                horizontalAlignment: Text.AlignRight
            }
        }

        Words { Layout.topMargin: 18; role: Words.Section; text: qsTr("Squares to check") }
        Words {
            Layout.fillWidth: true
            Layout.topMargin: 6
            role: Words.Muted
            wrapMode: Text.Wrap
            maximumLineCount: 3
            color: Session.uncertain.length ? Theme.caution : Theme.textMuted
            text: !Session.hasBoard ? qsTr("Squares read with low confidence are listed here.")
                : Session.uncertain.length ? Session.uncertain.join(", ")
                : qsTr("Every square was read at %1% or better.").arg(Math.round(Preferences.reviewBelow * 100))
        }
    }
}
