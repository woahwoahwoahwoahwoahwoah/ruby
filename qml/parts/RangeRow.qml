import QtQuick

Item {
    id: root

    required property int index
    required property int count
    required property var entry
    required property var verdict
    required property bool applies
    required property string unit
    signal edited(var entry)
    signal shifted(int by)
    signal removed

    function begin() {
        moves.forceActiveFocus()
        moves.selectAll()
    }

    width: parent ? parent.width : 0
    height: fields.height + 8 + (about.visible ? about.height + 4 : 0)
    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Range %1 of %2").arg(index + 1).arg(count)

    Rectangle {
        visible: root.applies
        x: -10
        width: 2
        height: fields.height
        color: Theme.ruby
    }
    Row {
        id: fields
        spacing: 10

        RubyField {
            id: moves
            width: 136
            stored: root.entry.moves ?? ""
            placeholderText: qsTr("1-5")
            validator: RegularExpressionValidator { regularExpression: /[\d\W]{0,13}/ }
            Accessible.name: qsTr("Moves")
            onEditingFinished: {
                const typed = text.trim()
                show()
                if (typed !== stored)
                    root.edited({ moves: typed, value: root.entry.value })
            }
        }
        RubyField {
            width: 92
            stored: root.entry.value ?? ""
            horizontalAlignment: Text.AlignHCenter
            validator: RegularExpressionValidator { regularExpression: /\d{0,4}/ }
            Accessible.name: root.unit
            onEditingFinished: {
                const typed = text
                show()
                if (typed !== stored)
                    root.edited({ moves: root.entry.moves, value: typed === "" ? null : parseInt(typed) })
            }
        }
    }
    Row {
        anchors.right: parent.right
        height: fields.height

        component Action: CaptionButton {
            width: 32
            focusPolicy: Qt.TabFocus
        }

        Action {
            glyph: CaptionButton.Up
            name: qsTr("Move up")
            enabled: root.index > 0
            onClicked: root.shifted(-1)
        }
        Action {
            glyph: CaptionButton.Down
            name: qsTr("Move down")
            enabled: root.index < root.count - 1
            onClicked: root.shifted(1)
        }
        Action {
            glyph: CaptionButton.Close
            name: qsTr("Remove")
            onClicked: root.removed()
        }
    }
    Words {
        id: about
        y: fields.height + 4
        width: parent.width
        role: Words.Meta
        color: root.verdict.fault ? Theme.caution : Theme.textFaint
        text: root.verdict.fault || root.verdict.note || ""
        visible: text !== ""
        wrapMode: Text.Wrap
    }
}
