import QtQuick
import QtQuick.Shapes

Item {
    id: root

    default property alias content: inside.data

    Facet {
        anchors.fill: parent
        topLeft: 10
        bottomRight: 10
        color: Theme.charcoal
        line: Theme.edge
    }
    Item {
        id: inside
        anchors.fill: parent
    }
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.ruby
            strokeWidth: 2
            fillColor: "transparent"
            joinStyle: ShapePath.MiterJoin
            PathSvg {
                readonly property real right: root.width - 1
                readonly property real bottom: root.height - 1
                path: `M1 28V11L11 1H28M${right} ${bottom - 27}V${bottom - 10}L${right - 10} ${bottom}H${right - 27}`
            }
        }
    }
}
