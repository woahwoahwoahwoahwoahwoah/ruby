import QtQuick

Row {
    spacing: 8

    RubyButton {
        width: 140
        kind: Session.running ? RubyButton.Secondary : RubyButton.Primary
        text: Session.running ? qsTr("Stop detection") : qsTr("Start detection")
        onClicked: Session.running ? Session.stop() : Session.start()
        RubyToolTip { visible: parent.hovered; text: qsTr("F5") }
    }
    RubyButton {
        text: qsTr("Rescan")
        enabled: Session.running
        onClicked: Session.rescan()
        RubyToolTip { visible: parent.hovered; text: qsTr("Search the whole display again now") }
    }
}
