import QtQuick
import QtQuick.Shapes

Window {
    id: root

    required property int index
    readonly property var board: Session.boards[index] ?? null
    readonly property rect box: board ? board.screenBox : Qt.rect(0, 0, 0, 0)
    readonly property int margin: 30
    readonly property real near: margin - 5
    readonly property real farX: width - near
    readonly property real farY: height - near
    readonly property real reach: Math.min(box.width, box.height) / 8
    readonly property bool advised: Preferences.advisor && Preferences.advisorOnBoard && Advisor.board === board?.id
    readonly property var moves: advised ? Advisor.moves : []
    readonly property bool roomAbove: box.y - margin >= Screen.virtualY
    readonly property var tags: [boardTag, adviceTag].filter(tag => tag.visible)

    transientParent: null
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowTransparentForInput
         | Qt.WindowDoesNotAcceptFocus | Qt.NoDropShadowWindowHint
    color: "transparent"
    title: qsTr("Ruby overlay")
    visible: board !== null && (Preferences.overlay || advised)
    x: box.x - margin
    y: box.y - margin
    width: Math.max(1, box.width + margin * 2)
    height: Math.max(1, box.height + margin * 2)
    opacity: Preferences.overlayOpacity

    FrameMask {
        window: root
        opening: root.moves.length > 0 || marks.visible ? Qt.rect(0, 0, 0, 0)
               : Qt.rect(root.margin - 2, root.margin - 2, root.box.width + 4, root.box.height + 4)
    }
    CaptureShield {
        window: root
        active: Preferences.streamerMode
        onRefusedChanged: if (refused) Session.notice(Session.Problem, qsTr("Streamer Mode is not working"),
                                                      qsTr("Windows did not accept it. The overlay shows up in captures."))
    }

    PieceMarks {
        id: marks
        x: root.margin
        y: root.margin
        width: root.box.width
        height: root.box.height
        visible: Preferences.overlay && Preferences.overlayPieces
        session: Session
        board: root.board?.id ?? 0
        plane: root.board?.plane ?? Qt.matrix4x4()
        ownOnly: Preferences.overlayHideOpponent
        whiteColor: Theme.whitePiece
        blackColor: Theme.blackPiece
        edgeColor: Qt.alpha(Theme.onyx, 0.65)
    }

    MoveArrows {
        x: root.margin
        y: root.margin
        width: root.box.width
        height: root.box.height
        plane: root.board?.plane ?? Qt.matrix4x4()
        moves: root.moves
        waited: Advisor.waited
    }

    Shape {
        visible: Preferences.overlay
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: Theme.ruby
            strokeWidth: 3
            fillColor: "transparent"
            joinStyle: ShapePath.MiterJoin
            PathSvg {
                path: {
                    const a = root.near, x = root.farX, y = root.farY, r = root.reach, c = 7
                    if (Preferences.overlayStyle === 1)
                        return `M${a + c} ${a}H${x - c}L${x} ${a + c}V${y - c}L${x - c} ${y}H${a + c}L${a} ${y - c}V${a + c}Z`
                    return `M${a} ${a + r}V${a + c}L${a + c} ${a}H${a + r}M${x - r} ${a}H${x - c}L${x} ${a + c}V${a + r}`
                         + `M${x} ${y - r}V${y - c}L${x - c} ${y}H${x - r}M${a + r} ${y}H${a + c}L${a} ${y - c}V${y - r}`
                }
            }
        }
    }

    Loader {
        active: root.advised && Preferences.explainMoves && Preferences.explainOnBoard
        sourceComponent: MoveReasons {
            board: root.board
            room: Qt.rect(root.Screen.virtualX, root.Screen.virtualY, root.Screen.width, Math.min(root.Screen.height, root.Screen.desktopAvailableHeight))
            above: root.tags.some(tag => tag.y === 0) ? root.margin + 4 : 12
            below: root.tags.some(tag => tag.y > 0) ? root.margin + 4 : 12
            moves: root.moves
        }
    }

    Item {
        id: boardTag
        visible: Preferences.overlay && Preferences.overlayTag && root.board !== null
        x: root.near + 8
        y: root.roomAbove ? 0 : root.height - height
        width: tag.implicitWidth + 18
        height: 19
        Facet {
            anchors.fill: parent
            topLeft: 5
            color: Theme.onyx
            line: Theme.crimson
        }
        Figure {
            id: tag
            anchors.centerIn: parent
            font.pixelSize: 12
            text: root.board ? qsTr("Board %1  %2").arg(root.board.id).arg(Theme.percent(root.board.match)) : ""
        }
    }

    Item {
        id: adviceTag

        readonly property bool fits: !boardTag.visible || boardTag.x + boardTag.width + 8 < x

        visible: root.advised && (fits || root.roomAbove)
        x: root.farX - 8 - width
        y: root.roomAbove && fits ? 0 : root.height - height
        width: Math.min(status.implicitWidth, root.box.width - 24) + 18
        height: 19
        Facet {
            anchors.fill: parent
            bottomRight: 5
            color: Theme.onyx
            line: Advisor.moves.length > 0 ? Theme.crimson : Theme.edge
        }
        Words {
            id: status
            anchors { left: parent.left; right: parent.right; margins: 9; verticalCenter: parent.verticalCenter }
            font.pixelSize: 12
            text: {
                switch (Advisor.state) {
                case Advisor.Unclear: case Advisor.Failed: case Advisor.Over:
                    return qsTr("%1: %2").arg(Advisor.headline).arg(Advisor.detail)
                case Advisor.AskSide: case Advisor.AskTurn:
                    return qsTr("%1 Choose in Ruby").arg(Advisor.headline)
                case Advisor.Waiting:
                    return qsTr("%1: %2 s").arg(Advisor.headline).arg(Math.ceil(Advisor.remaining))
                }
                return Advisor.headline
            }
        }
    }
}
