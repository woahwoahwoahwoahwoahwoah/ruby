import QtQuick

Item {
    id: root

    property bool showConfidence: false
    property bool showRecent: !showConfidence
    property string kind: ""
    property string message: ""
    property string hint: ""
    readonly property real side: Math.floor((Math.min(width, height) - gutter) / 8) * 8
    readonly property real cell: side / 8
    readonly property int gutter: 20
    readonly property bool whiteBelow: Session.hasBoard ? Session.boards[Session.currentBoard].whiteBelow : true

    Accessible.role: Accessible.Graphic
    Accessible.name: Session.hasBoard ? qsTr("Board position %1").arg(Session.placement) : message

    Item {
        id: board
        x: root.gutter
        width: root.side
        height: root.side

        Grid {
            columns: 8

            Repeater {
                model: Session.squares

                Rectangle {
                    id: square

                    required property int index
                    required property string label
                    required property real confidence
                    required property string square
                    required property bool recent
                    readonly property bool light: (index + Math.floor(index / 8)) % 2 === 0
                    readonly property bool doubtful: Session.hasBoard && confidence < Preferences.reviewBelow
                    readonly property bool dimmed: root.kind !== "" && label.toUpperCase() !== root.kind

                    width: root.cell
                    height: root.cell
                    color: !Session.hasBoard ? (light ? "#171417" : "#110F12")
                         : dimmed ? (light ? "#4B4548" : "#332E31")
                         : light ? Theme.squareLight : Theme.squareDark
                    Behavior on color { enabled: root.visible; ColorAnimation { duration: Theme.steady } }

                    Rectangle {
                        anchors.fill: parent
                        visible: opacity > 0
                        opacity: square.recent && root.showRecent ? 0.42 : 0
                        color: Theme.ruby
                        Behavior on opacity { enabled: root.visible; NumberAnimation { duration: Theme.steady } }
                    }
                    Image {
                        anchors.centerIn: parent
                        width: Math.round(root.cell * 0.9)
                        height: width
                        visible: square.label !== ""
                        opacity: square.dimmed ? 0.25 : 1
                        source: square.label === "" ? "" : "assets/pieces/" + (square.label === square.label.toUpperCase() ? "w" : "b")
                                                           + square.label.toUpperCase() + ".svg"
                        sourceSize: Qt.size(width, height)
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 1
                        visible: square.doubtful
                        color: "transparent"
                        border { width: 2; color: Theme.caution }
                    }
                    Rectangle {
                        visible: root.showConfidence && square.label !== "" && !square.dimmed
                        anchors { right: parent.right; bottom: parent.bottom }
                        width: score.implicitWidth + 6
                        height: 14
                        color: "#CC0B0A0C"
                        Figure {
                            id: score
                            anchors.centerIn: parent
                            text: Math.floor(square.confidence * 100)
                            color: Theme.confidenceColor(square.confidence)
                            font.pixelSize: 11
                        }
                    }
                }
            }
        }

        Column {
            anchors.centerIn: parent
            width: Math.min(parent.width - 48, 300)
            spacing: 6
            opacity: Session.hasBoard ? 0 : 1
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.steady } }

            Image {
                anchors.horizontalCenter: parent.horizontalCenter
                source: "assets/ruby.svg"
                sourceSize: Qt.size(72, 72)
            }
            Words {
                width: parent.width
                role: Words.Section
                text: root.message
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
            Words {
                width: parent.width
                role: Words.Muted
                text: root.hint
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
        }
    }

    Repeater {
        model: 8
        Figure {
            required property int index
            x: 0
            y: index * root.cell + (root.cell - height) / 2
            color: Theme.textFaint
            font.pixelSize: 12
            text: root.whiteBelow ? 8 - index : index + 1
        }
    }
    Repeater {
        model: 8
        Figure {
            required property int index
            x: root.gutter + index * root.cell + (root.cell - width) / 2
            y: root.side + 5
            color: Theme.textFaint
            font.pixelSize: 12
            text: "abcdefgh"[root.whiteBelow ? index : 7 - index]
        }
    }
}
