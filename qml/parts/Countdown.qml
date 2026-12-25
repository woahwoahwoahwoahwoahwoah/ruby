import QtQuick

Item {
    id: root

    readonly property int seconds: Math.ceil(Advisor.remaining)

    implicitHeight: 50
    Accessible.role: Accessible.ProgressBar
    Accessible.name: qsTr("%1 s until the move is shown").arg(seconds)

    Rectangle {
        anchors.fill: parent
        color: Theme.graphite
    }
    Rectangle {
        width: 2
        height: parent.height
        color: Theme.ruby
    }
    Figure {
        id: figure
        x: 16
        anchors.verticalCenter: parent.verticalCenter
        text: qsTr("%1 s").arg(root.seconds)
        font.pixelSize: 20
    }
    Words {
        anchors { left: figure.right; leftMargin: 12; right: skip.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
        role: Words.Muted
        text: qsTr("until the move is shown")
    }
    RubyButton {
        id: skip
        anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
        kind: RubyButton.Quiet
        text: qsTr("Show now")
        onClicked: Advisor.showNow()
    }
    Rectangle {
        anchors.bottom: parent.bottom
        width: Advisor.delay > 0 ? parent.width * Math.min(1, Advisor.remaining / Advisor.delay) : 0
        height: 2
        color: Theme.ruby
        Behavior on width { NumberAnimation { duration: Theme.quick } }
    }
}
