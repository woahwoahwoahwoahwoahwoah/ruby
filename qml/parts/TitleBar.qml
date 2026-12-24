import QtQuick

Item {
    id: root

    required property WindowChrome chrome
    property alias currentIndex: tabs.currentIndex
    readonly property Item maximizeButton: maximize
    readonly property list<Item> controls: [tabs, minimize, close]
    signal closeRequested

    function step(by) {
        currentIndex = (currentIndex + by + tabs.count) % tabs.count
    }

    height: 48

    Rectangle {
        anchors.fill: parent
        color: Theme.charcoal
    }

    Row {
        id: brand
        x: Theme.gutter
        height: parent.height
        spacing: 9
        Accessible.role: Accessible.StaticText
        Accessible.name: "Ruby"

        Image {
            anchors.verticalCenter: parent.verticalCenter
            source: "assets/ruby-small.svg"
            sourceSize: Qt.size(22, 22)
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Ruby"
            color: Theme.text
            font.family: Theme.display
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }
    }

    Rule {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
    }

    TabStrip {
        id: tabs
        anchors { left: brand.right; leftMargin: 28; top: parent.top; bottom: parent.bottom }
        model: [qsTr("Overview"), qsTr("Advisor"), qsTr("Engine"), qsTr("Detection"), qsTr("Pieces"), qsTr("Activity"), qsTr("Settings")]
    }

    StatusMark {
        anchors { right: buttons.left; rightMargin: 18; verticalCenter: parent.verticalCenter }
        opacity: tabs.currentIndex === 0 ? 0 : 1
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.steady } }
    }

    Row {
        id: buttons
        anchors { right: parent.right; top: parent.top }
        height: parent.height - 1

        CaptionButton {
            id: minimize
            glyph: CaptionButton.Minimize
            name: qsTr("Minimize")
            onClicked: root.chrome.minimize()
        }
        CaptionButton {
            id: maximize
            glyph: root.chrome.maximized ? CaptionButton.Restore : CaptionButton.Maximize
            name: root.chrome.maximized ? qsTr("Restore") : qsTr("Maximize")
            lit: root.chrome.maximizeHovered
            onClicked: root.chrome.toggleMaximized()
        }
        CaptionButton {
            id: close
            glyph: CaptionButton.Close
            name: qsTr("Close")
            onClicked: root.closeRequested()
        }
    }
}
