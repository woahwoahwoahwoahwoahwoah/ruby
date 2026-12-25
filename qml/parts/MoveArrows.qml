import QtQuick
import QtQuick.Shapes

Item {
    id: root

    property matrix4x4 plane
    property var moves: []
    property real waited: Infinity
    property real overhang: 26
    readonly property real cell: {
        const a = at(0, 0), b = at(8, 0), c = at(8, 8), d = at(0, 8)
        const side = (p, q) => Math.hypot(p.x - q.x, p.y - q.y) / 8
        return Math.min(side(a, b), side(b, c), side(c, d), side(d, a))
    }
    readonly property bool roomy: cell >= 44
    readonly property int chipHeight: roomy ? Math.round(Math.max(15, Math.min(20, cell * 0.24))) : 13
    readonly property int countdownWidth: Math.round(chipHeight * 1.5) + 2
    readonly property real border: Math.max(1.25, Math.min(2.5, cell * 0.03))

    readonly property var layers: {
        const layers = []
        moves.forEach((move, place) => {
            const x = move.to.x - move.from.x, y = move.to.y - move.from.y
            const above = moves.findIndex((other, rank) => {
                const u = other.to.x - other.from.x, v = other.to.y - other.from.y
                return rank < place && other.from.x === move.from.x && other.from.y === move.from.y
                    && u * y === v * x && u * x + v * y > x * x + y * y
            })
            layers.push(above < 0 ? 5 - place : layers[above] + 0.5)
        })
        return layers
    }
    readonly property var chips: {
        const chips = []
        for (const move of moves) {
            const middle = at(move.to.x + 0.5, move.to.y + 0.5)
            const away = at(move.from.x + 0.5, move.from.y + 0.5).y < middle.y - 1 ? 1 : -1
            const height = chipHeight, half = cell / 2
            const label = (move.promotion ? "=" + move.promotion + " " : "") + move.score
            const reach = roomy ? height * (1 + 0.4 * label.length) + 9 : height
            const tail = move.delay > 0 ? countdownWidth : 0
            const last = tail > 0 ? width + overhang - reach / 2 - tail : Infinity
            const home = Math.min(middle.x, last)
            const apart = (c, x) => x < c.x ? c.x - x >= (c.reach + reach) / 2 + tail : x - c.x >= (c.reach + reach) / 2 + c.tail
            const steps = move.promotion ? [half] : move.capture ? [half, -half, half + height, -half - height, half - height]
                                                                 : [half, half - height, half - 2 * height, half - 3 * height, -half]
            const spots = steps.map(step => Qt.point(home, middle.y + away * step))
            if (move.promotion)
                for (const c of chips)
                    for (const x of [c.x + (c.reach + reach) / 2 + c.tail + 2, c.x - (c.reach + reach) / 2 - tail - 2])
                        spots.push(Qt.point(x, spots[0].y))
            const spot = spots.find(p => p.y >= -height / 2 && p.y <= root.height + height / 2
                                      && (p.x === home || (p.x >= reach / 2 && p.x <= Math.min(width - reach / 2, last)))
                                      && chips.every(c => Math.abs(c.y - p.y) >= height || apart(c, p.x))) ?? spots[0]
            chips.push({ x: spot.x, y: spot.y, reach: reach, tail: tail, label: label, delay: move.delay })
        }
        return chips
    }

    function at(x, y) {
        const p = plane.times(Qt.vector4d(x, y, 0, 1))
        return Qt.point(p.x / p.w, p.y / p.w)
    }

    Accessible.ignored: true

    Repeater {
        model: 5

        Item {
            id: move

            required property int index
            readonly property bool best: index === 0
            readonly property var advice: root.moves[index] ?? null
            readonly property color tone: best ? Theme.rubyLit : Theme.garnet
            readonly property var sketch: advice ? draw(advice) : null

            function draw(advice) {
                const from = Qt.point(advice.from.x + 0.5, advice.from.y + 0.5)
                const to = Qt.point(advice.to.x + 0.5, advice.to.y + 0.5)
                const length = Math.hypot(to.x - from.x, to.y - from.y)
                const ux = (to.x - from.x) / length, uy = (to.y - from.y) / length
                const at = (along, across) => root.at(from.x + ux * along - uy * across, from.y + uy * along + ux * across)
                const size = best ? 1 : 0.86
                const shaft = Math.max(0.038 * size, 1.5 / root.cell)
                const wing = Math.max(0.12 * size, 4.2 / root.cell)
                const head = Math.max(0.28 * size, 9 / root.cell)
                const start = 0.36
                const tip = length - (advice.capture ? 0.36 : 0.08)
                const neck = Math.max(start, tip - head * 0.8)
                const side = way => [at(start, way * shaft), at(neck, way * shaft), at(tip - head, way * wing), at(tip, 0)]
                return {
                    outline: side(-1).concat(side(1).slice(0, 3).reverse(), [at(start, -shaft)]),
                    corners: corners(advice.from).concat(corners(advice.to))
                }
            }

            function corners(square) {
                const near = 0.045, far = 1 - near, reach = best ? 0.22 : 0.15
                const at = (x, y) => root.at(square.x + x, square.y + y)
                return [
                    [at(near, near + reach), at(near, near), at(near + reach, near)],
                    [at(far - reach, near), at(far, near), at(far, near + reach)],
                    [at(far, far - reach), at(far, far), at(far - reach, far)],
                    [at(near + reach, far), at(near, far), at(near, far - reach)]
                ]
            }

            anchors.fill: parent
            z: root.layers[index] ?? 0
            visible: advice !== null

            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    fillColor: "transparent"
                    strokeColor: move.tone
                    strokeWidth: root.border
                    joinStyle: ShapePath.MiterJoin
                    PathMultiline { paths: move.sketch?.corners ?? [] }
                }
                ShapePath {
                    fillColor: "#000000"
                    strokeColor: move.tone
                    strokeWidth: root.border
                    joinStyle: ShapePath.MiterJoin
                    miterLimit: 6
                    PathPolyline { path: move.sketch?.outline ?? [] }
                }
            }
        }
    }

    Repeater {
        model: 5

        Item {
            id: chip

            required property int index
            readonly property bool best: index === 0
            readonly property var spot: root.chips[index] ?? null
            readonly property color tone: best ? Theme.rubyLit : Theme.garnet
            readonly property real body: rank.width + (root.roomy ? score.implicitWidth + 9 : 0)
            readonly property real remaining: Math.max(0, (spot?.delay ?? 0) - root.waited)

            z: 10 - index
            visible: spot !== null
            width: body + (remaining > 0 ? root.countdownWidth : 0)
            height: root.chipHeight
            x: Math.round((spot?.x ?? 0) - body / 2)
            y: Math.round((spot?.y ?? 0) - height / 2)

            Facet {
                anchors.fill: parent
                topLeft: 4
                bottomRight: 4
                color: Theme.onyx
                line: chip.tone
            }
            Facet {
                id: rank
                width: chip.height
                height: parent.height
                topLeft: 4
                bottomRight: root.roomy || chip.remaining > 0 ? 0 : 4
                color: chip.best ? Theme.ruby : Theme.crimson
                line: chip.tone
                Figure {
                    anchors.centerIn: parent
                    text: chip.index + 1
                    color: "#FFFFFF"
                    font { pixelSize: Math.round(chip.height * 0.74); weight: Font.DemiBold }
                }
            }
            Figure {
                id: score
                visible: root.roomy
                x: rank.width + 4
                anchors.verticalCenter: parent.verticalCenter
                text: chip.spot?.label ?? ""
                color: "#FFFFFF"
                font { pixelSize: Math.round(chip.height * 0.72); weight: chip.best ? Font.DemiBold : Font.Normal }
            }
            Item {
                visible: chip.remaining > 0
                x: chip.body
                width: root.countdownWidth
                height: parent.height
                Rectangle {
                    y: 3
                    width: 1
                    height: parent.height - 6
                    color: Theme.crimson
                }
                Figure {
                    anchors.centerIn: parent
                    text: qsTr("%1s").arg(Math.ceil(chip.remaining))
                    color: Theme.textMuted
                    font.pixelSize: Math.max(9, Math.round(chip.height * 0.6))
                }
                Rectangle {
                    x: 1
                    y: parent.height - 2
                    width: chip.remaining > 0 ? Math.ceil((parent.width - 6) * chip.remaining / chip.spot.delay) : 0
                    height: 1
                    color: chip.tone
                }
            }
        }
    }
}
