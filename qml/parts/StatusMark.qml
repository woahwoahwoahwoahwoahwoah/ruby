import QtQuick

Row {
    id: root

    readonly property color tone: Session.state === Session.Reading ? Theme.good
                                : Session.state === Session.Failed ? Theme.fault
                                : Session.state === Session.Stopped ? Theme.textFaint : Theme.caution

    spacing: 8

    Facet {
        anchors.verticalCenter: parent.verticalCenter
        width: 8
        height: 10
        topLeft: 2.5
        topRight: 2.5
        bottomLeft: 3
        bottomRight: 3
        color: root.tone
        Behavior on color { ColorAnimation { duration: Theme.steady } }
    }
    Words {
        anchors.verticalCenter: parent.verticalCenter
        role: Words.Muted
        text: {
            switch (Session.state) {
            case Session.Starting: return qsTr("Starting")
            case Session.Searching: return qsTr("Searching")
            case Session.Reading: return qsTr("Reading")
            case Session.Failed: return qsTr("Failed")
            }
            return qsTr("Stopped")
        }
    }
}
