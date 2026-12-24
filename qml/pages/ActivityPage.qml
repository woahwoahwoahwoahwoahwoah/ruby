import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: root

    ActivityFilter {
        id: entries
        sourceModel: Session.activity
        query: search.text
    }

    ColumnLayout {
        anchors { fill: parent; margins: Theme.gutter }
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            RubyFilter {
                value: entries.kind
                options: [
                    { text: qsTr("Everything"), value: ActivityModel.Everything },
                    { text: qsTr("Boards"), value: ActivityModel.Boards },
                    { text: qsTr("Positions"), value: ActivityModel.Positions },
                    { text: qsTr("Advice"), value: ActivityModel.Advice },
                    { text: qsTr("System"), value: ActivityModel.System }
                ]
                onPicked: value => entries.kind = value
            }
            RubyField {
                id: search
                Layout.fillWidth: true
                Layout.maximumWidth: 260
                placeholderText: qsTr("Find in activity")
                Accessible.name: placeholderText
            }
            Item { Layout.fillWidth: true }
            RubyButton {
                text: qsTr("Copy")
                enabled: entries.count > 0
                onClicked: Session.copy(entries.asText(), qsTr("Activity"))
                RubyToolTip { visible: parent.hovered; text: qsTr("Copy the entries shown below") }
            }
            RubyButton {
                kind: RubyButton.Destructive
                text: qsTr("Clear")
                enabled: Session.activity && list.count + entries.count > 0
                onClicked: Session.clearActivity()
                RubyToolTip { visible: parent.hovered; text: qsTr("Remove every entry from this session") }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 20
            Layout.rightMargin: 12
            Layout.bottomMargin: 6
            spacing: 0
            Words { Layout.preferredWidth: 90; role: Words.Meta; text: qsTr("Time") }
            Words { Layout.fillWidth: true; Layout.preferredWidth: 2; role: Words.Meta; text: qsTr("Event") }
            Words { Layout.fillWidth: true; Layout.preferredWidth: 3; role: Words.Meta; text: qsTr("Detail") }
        }
        Rule { Layout.fillWidth: true }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: entries
            reuseItems: true
            activeFocusOnTab: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: RubyScrollBar {}

            delegate: Item {
                id: entry

                required property string time
                required property int kind
                required property string title
                required property string detail

                width: ListView.view.width
                height: 34

                RowLayout {
                    anchors { fill: parent; rightMargin: 12 }
                    spacing: 0
                    Figure { Layout.preferredWidth: 90; text: entry.time; color: Theme.textFaint }
                    Words {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 2
                        rightPadding: 16
                        text: entry.title
                        color: entry.kind === ActivityModel.System ? Theme.textMuted : Theme.text
                    }
                    Words {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 3
                        text: entry.detail
                        role: Words.Muted
                        font.family: entry.kind === ActivityModel.System ? Application.font.family : Theme.figures
                    }
                }
                Rule { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
            }

            Column {
                visible: list.count === 0
                y: 28
                width: parent.width
                spacing: 4
                Words {
                    role: Words.Section
                    text: search.text || entries.kind ? qsTr("No matching entries") : qsTr("No activity yet")
                }
                Words {
                    role: Words.Muted
                    text: search.text || entries.kind ? qsTr("Try another filter or a different search.")
                                                      : qsTr("Boards, position changes and detection events are listed here as they happen.")
                }
            }
        }
    }
}
