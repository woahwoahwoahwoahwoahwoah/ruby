import QtQuick

Window {
    id: root

    required property var board
    required property rect room
    required property real above
    required property real below
    property var moves: []
    readonly property int count: Preferences.advisorSeveral ? Preferences.advisorMoves : 1
    readonly property int least: 2 * padding + count * [22, 40, 76][Preferences.explanationDetail]
    readonly property int padding: 8
    readonly property var spot: {
        const box = board.screenBox, gap = 12, widest = 720, narrowest = 240
        const width = Math.min(Math.max(box.width, 320), widest, room.right - box.left)
        const top = room.top, bottom = room.bottom
        const under = { x: box.left, y: box.bottom + below, width: width, height: bottom - box.bottom - below, up: false }
        const over = { x: box.left, y: top, width: width, height: box.top - above - top, up: true }
        const right = { x: box.right + gap, y: box.top, width: Math.min(320, room.right - box.right - 2 * gap), height: box.height, up: false }
        const left = { x: 0, y: box.top, width: Math.min(320, box.left - room.left - 2 * gap), height: box.height, up: false }
        left.x = box.left - gap - left.width
        const free = spot => Session.boards.every(other => other.id === board.id || other.screenBox.right <= spot.x
            || other.screenBox.left >= spot.x + spot.width || other.screenBox.bottom <= spot.y || other.screenBox.top >= spot.y + spot.height)
        return [under, over, right, left].find(spot => spot.width >= narrowest && spot.height >= least && free(spot))
            ?? (under.height >= over.height ? under : over)
    }
    readonly property int fitting: {
        let left = height - 2 * padding + rows.spacing, count = 0
        while (count < list.count && left >= 0) {
            left -= list.itemAt(count)?.needed ?? 0
            count += left >= 0
        }
        return Math.max(1, count)
    }

    transientParent: null
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowTransparentForInput
         | Qt.WindowDoesNotAcceptFocus | Qt.NoDropShadowWindowHint
    color: "transparent"
    title: qsTr("Ruby explanations")
    visible: spot.height >= 2 * padding + 18 && moves.some(move => move.explanation !== "")
    width: Math.max(1, spot.width)
    height: Math.max(1, Math.min(spot.height, 640))
    x: spot.x
    y: spot.up ? spot.y + spot.height - height : spot.y
    opacity: Preferences.overlayOpacity

    CaptureShield { window: root; active: Preferences.streamerMode }

    Facet {
        width: parent.width
        height: Math.min(parent.height, rows.height + 2 * root.padding)
        y: root.spot.up ? parent.height - height : 0
        topLeft: 7
        bottomRight: 7
        color: Theme.onyx
        line: Theme.crimson

        Column {
            id: rows
            x: root.padding + 2
            y: root.padding
            width: parent.width - 2 * x
            spacing: 5

            Repeater {
                id: list
                model: 5

                Item {
                    id: row

                    required property int index
                    readonly property bool best: index === 0
                    readonly property var advice: root.moves[index] ?? null
                    readonly property bool narrow: width < 340
                    readonly property real needed: reason.reason === "" ? 0 : height + rows.spacing

                    visible: reason.reason !== "" && index < root.fitting
                    width: rows.width
                    height: Math.max(17, reason.y + reason.implicitHeight)

                    Facet {
                        width: 17
                        height: 17
                        topLeft: 4
                        bottomRight: 4
                        color: row.best ? Theme.ruby : Theme.crimson
                        line: row.best ? Theme.rubyLit : Theme.garnet
                        Figure {
                            anchors.centerIn: parent
                            text: row.index + 1
                            color: "#FFFFFF"
                            font { pixelSize: 12; weight: Font.DemiBold }
                        }
                    }
                    Words {
                        x: 25
                        width: 50
                        text: row.advice?.san ?? ""
                        color: "#FFFFFF"
                        font.weight: Font.DemiBold
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 10
                        elide: Text.ElideNone
                    }
                    Reason {
                        id: reason
                        x: row.narrow ? 25 : 80
                        y: row.narrow ? 19 : 0
                        width: parent.width - x
                        advice: row.advice
                        color: row.best ? Theme.text : Theme.textMuted
                        lineHeight: 1.1
                        elide: Text.ElideRight
                        maximumLineCount: row.best ? Math.max(1, Math.floor((root.height - 2 * root.padding - y) / 19)) : 20
                    }
                }
            }
        }
    }
}
