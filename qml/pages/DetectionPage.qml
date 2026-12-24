import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes

Item {
    id: root

    Binding {
        target: Session
        property: "previewWidth"
        value: root.enabled && Theme.watched && Session.running ? 720 : 0
    }

    ColumnLayout {
        id: main
        anchors {
            left: parent.left; leftMargin: Theme.gutter
            right: side.left; rightMargin: Theme.gutter + 8
            top: parent.top; topMargin: Theme.gutter
            bottom: parent.bottom; bottomMargin: Theme.gutter
        }
        spacing: 0

        Item {
            id: viewport

            readonly property real ratio: Session.frameSize.width > 0 ? Session.frameSize.width / Session.frameSize.height : 16 / 9
            readonly property real fit: Math.min(width, height * ratio)

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 160
            Layout.maximumHeight: main.width / ratio

            Rectangle {
                width: viewport.fit
                height: viewport.fit / viewport.ratio
                color: Theme.charcoal
                border { width: Session.running ? 0 : 1; color: Theme.hairline }

                FrameView {
                    anchors.fill: parent
                    visible: Session.running
                    image: Session.preview
                }
                Repeater {
                    model: Session.running ? Session.boards.length : 0

                    Shape {
                        id: outline

                        required property int index
                        readonly property var points: Session.boards[index]?.outline ?? []
                        readonly property bool chosen: index === Session.currentBoard

                        anchors.fill: parent
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            strokeColor: outline.chosen ? Theme.rubyLit : Theme.text
                            strokeWidth: 2
                            fillColor: "transparent"
                            joinStyle: ShapePath.MiterJoin
                            PathPolyline {
                                path: outline.points.concat(outline.points.slice(0, 1))
                                             .map(p => Qt.point(p.x * outline.width, p.y * outline.height))
                            }
                        }
                    }
                }
                Words {
                    anchors.centerIn: parent
                    visible: !Session.running
                    role: Words.Muted
                    text: qsTr("The captured display is shown here while detection runs.")
                }
            }
        }

        Words {
            Layout.fillWidth: true
            Layout.topMargin: 8
            role: Words.Meta
            text: qsTr("Ruby looks past its own window and overlay, so a board behind them is still read.")
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 18
            Layout.bottomMargin: 6
            spacing: 0
            Words { Layout.fillWidth: true; Layout.preferredWidth: 3; role: Words.Section; text: qsTr("Detected boards") }
            Words { Layout.fillWidth: true; Layout.preferredWidth: 2; role: Words.Meta; text: qsTr("Position") }
            Words { Layout.fillWidth: true; Layout.preferredWidth: 2; role: Words.Meta; text: qsTr("Size") }
            Words { Layout.fillWidth: true; Layout.preferredWidth: 2; role: Words.Meta; text: qsTr("At the bottom") }
            Words { Layout.preferredWidth: 64; role: Words.Meta; text: qsTr("Match"); horizontalAlignment: Text.AlignRight }
        }
        Rule { Layout.fillWidth: true }

        ListView {
            id: table
            Layout.fillWidth: true
            Layout.preferredHeight: 3 * 34
            clip: true
            model: Session.boards.length
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: RubyScrollBar {}

            delegate: BoardRow {}

            Words {
                visible: table.count === 0
                y: 10
                role: Words.Muted
                text: Session.running ? qsTr("Nothing found on %1 yet.").arg(Session.source) : qsTr("Start detection to look for boards.")
            }
        }
    }

    component BoardRow: Rectangle {
        id: row

        required property int index
        readonly property var board: Session.boards[index] ?? null
        readonly property bool chosen: index === Session.currentBoard

        width: ListView.view.width
        height: 34
        color: chosen ? Theme.graphite : hover.hovered ? Theme.charcoal : "transparent"
        activeFocusOnTab: true
        border { width: activeFocus ? 1 : 0; color: Theme.textMuted }
        Accessible.role: Accessible.ListItem
        Accessible.name: board ? qsTr("Board %1").arg(board.id) : ""
        Keys.onSpacePressed: Session.currentBoard = index
        Keys.onReturnPressed: Session.currentBoard = index
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: Session.currentBoard = row.index }

        Rectangle { visible: row.chosen; width: 2; height: parent.height; color: Theme.ruby }
        RowLayout {
            anchors { fill: parent; leftMargin: 0 }
            spacing: 0
            Words { Layout.fillWidth: true; Layout.preferredWidth: 3; leftPadding: 12; text: row.board ? qsTr("Board %1").arg(row.board.id) : "" }
            Figure { Layout.fillWidth: true; Layout.preferredWidth: 2; text: row.board ? row.board.box.x + ", " + row.board.box.y : "" }
            Figure { Layout.fillWidth: true; Layout.preferredWidth: 2; text: row.board ? row.board.box.width + " × " + row.board.box.height : "" }
            Words {
                Layout.fillWidth: true
                Layout.preferredWidth: 2
                text: !row.board ? "" : row.board.whiteBelow ? (row.board.certain ? qsTr("White") : qsTr("White, assumed"))
                                                             : row.board.certain ? qsTr("Black") : qsTr("Black, assumed")
            }
            Figure { Layout.preferredWidth: 64; rightPadding: 8; text: row.board ? Theme.percent(row.board.match) : ""; horizontalAlignment: Text.AlignRight }
        }
    }

    ColumnLayout {
        id: side
        anchors { right: parent.right; rightMargin: Theme.gutter; top: parent.top; topMargin: Theme.gutter }
        width: 290
        spacing: 0

        DetectionSwitch {}

        Words { Layout.topMargin: 24; role: Words.Section; text: qsTr("Screen capture") }
        RubySelect {
            Layout.fillWidth: true
            Layout.topMargin: 10
            model: Session.displays
            currentIndex: Math.max(0, Session.displays.findIndex(d => d.value === Preferences.display))
            Accessible.name: qsTr("Display to capture")
            onActivated: Preferences.display = currentValue
        }
        Reading {
            Layout.fillWidth: true
            Layout.topMargin: 6
            label: qsTr("Updates per second")
            value: !Session.running ? "–" : Session.rate < 1 ? qsTr("0, screen is still") : qsTr("%1 of %2").arg(Math.round(Session.rate)).arg(Preferences.updateRate)
        }

        Words { Layout.topMargin: 24; role: Words.Section; text: qsTr("Board detection") }
        ConfidenceBar {
            Layout.fillWidth: true
            Layout.topMargin: 12
            label: qsTr("Board match")
            known: Session.hasBoard
            value: Session.match
            threshold: Preferences.matchThreshold
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 8
            Words { Layout.fillWidth: true; role: Words.Muted; text: qsTr("Accept a board from") }
            Figure { text: qsTr("%1%").arg(Math.round(Preferences.matchThreshold * 100)) }
        }
        RubySlider {
            Layout.fillWidth: true
            from: 0.7
            to: 0.95
            stepSize: 0.01
            value: Preferences.matchThreshold
            Accessible.name: qsTr("Accept a board from")
            onMoved: Preferences.matchThreshold = value
        }

        Words { Layout.topMargin: 22; role: Words.Section; text: qsTr("Time per step") }
        Reading {
            Layout.fillWidth: true
            Layout.topMargin: 2
            label: qsTr("Capture the boards")
            value: Session.captureMs > 0 ? qsTr("%1 ms").arg(Session.captureMs.toFixed(1)) : "–"
        }
        Reading {
            Layout.fillWidth: true
            label: qsTr("Search the whole display")
            value: Session.locateMs > 0 ? qsTr("%1 ms").arg(Session.locateMs.toFixed(1)) : "–"
        }
        Reading {
            Layout.fillWidth: true
            label: qsTr("Read changed squares")
            value: Session.readMs > 0 ? qsTr("%1 ms").arg(Session.readMs.toFixed(1)) : "–"
        }
    }
}
