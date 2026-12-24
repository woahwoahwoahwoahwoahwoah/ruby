import QtQuick
import QtQuick.Controls.Basic

ToolTip {
    id: root

    delay: 500
    padding: 0
    leftPadding: 10
    rightPadding: 12
    topPadding: 6
    bottomPadding: 6
    contentItem: Text {
        text: root.text
        color: Theme.text
        font.pixelSize: Theme.metaSize
    }
    background: Facet {
        bottomRight: 5
        color: Theme.pressed
        line: Theme.edge
    }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.quick } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Theme.quick } }
}
