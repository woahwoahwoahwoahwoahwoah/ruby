import QtQuick

FloatingWindow {
    id: root

    readonly property int engine: Preferences.advisorEngine
    readonly property bool maia: engine === Advisor.Maia
    readonly property var traits: Advisor.traitsOf(engine)
    readonly property EngineSettings settings: Engines.current
    readonly property bool rated: settings.floatingMode === Advisor.Floating.Rating
    readonly property string key: rated ? "ratingRanges" : "depthRanges"
    readonly property var rows: settings[key]
    readonly property var table: Advisor.tableOf(engine, settings.floatingMode, rows)
    readonly property var applied: Advisor.applied
    readonly property string unit: rated ? qsTr("Elo") : maia ? qsTr("Half-moves") : qsTr("Depth")
    readonly property int inForce: applied.range === undefined ? -1 : table.rows.findIndex(row => row.moves === applied.range)

    function change(rows) {
        settings[key] = rows
    }
    function edit(index, entry) {
        change(rows.map((row, i) => i === index ? entry : row))
    }
    function shift(index, by) {
        const all = Array.from(rows)
        all.splice(index + by, 0, all.splice(index, 1)[0])
        change(all)
    }
    function remove(index) {
        change(rows.filter((row, i) => i !== index))
    }
    function add() {
        const usual = rated ? settings.rating || 2000 : maia ? 1 : settings.depth || 14
        change(rows.concat({ moves: table.next, value: rows[rows.length - 1]?.value ?? usual }))
        const row = list.itemAt(rows.length - 1)
        reveal(row)
        row.begin()
    }

    name: "FloatingStrengthWindow"
    title: qsTr("Floating Depth / Elo")
    subject: traits.name

    Item {
        width: parent.width
        height: 40
        Words { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Change the strength during a game") }
        RubySwitch {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            checked: root.settings.floating
            Accessible.name: qsTr("Change the strength during a game")
            onToggled: root.settings.floating = checked
        }
    }
    Words {
        width: parent.width
        bottomPadding: 12
        role: Words.Meta
        color: root.settings.floating ? Theme.textMuted : Theme.textFaint
        text: root.settings.floating ? qsTr("%1.").arg(Effects.strength(root.applied))
                                     : qsTr("Off. Every move has the normal strength (%1).").arg(root.applied.strength)
        wrapMode: Text.Wrap
    }

    RubyFilter {
        width: parent.width
        value: root.settings.floatingMode
        options: [{ text: root.maia ? qsTr("Looking ahead") : qsTr("Depth"), value: Advisor.Floating.Depth },
                  { text: qsTr("Elo"), value: Advisor.Floating.Rating }]
        onPicked: value => root.settings.floatingMode = value
    }
    Words {
        width: parent.width
        topPadding: 8
        bottomPadding: 14
        role: Words.Meta
        text: root.rated && root.maia ? qsTr("The rating whose players Maia-3 imitates, from %1 to %2.").arg(root.traits.lowestRating).arg(root.traits.highestRating)
            : root.rated ? qsTr("A target rating from %1 to %2, reached as with the rating on the Engine page. The depth is then left to the engine.")
                               .arg(root.traits.lowestRating).arg(root.traits.highestRating)
            : root.maia ? qsTr("Maia-3 has no search depth. Instead it can look up to %1 half-moves ahead along the moves people of its rating would play, and choose what turns out best. A single one already makes it clearly stronger. 0 is Maia-3 as it is.")
                              .arg(root.traits.greatestDepth)
                        : qsTr("How many half-moves deep %1 searches, from %2 to %3, without any other limit on its strength. The time per position still ends a search that takes too long.")
                              .arg(root.traits.name).arg(root.traits.leastDepth).arg(root.traits.greatestDepth)
        wrapMode: Text.Wrap
    }

    Item {
        visible: root.rows.length > 0
        width: parent.width
        height: 22
        Words { role: Words.Meta; text: qsTr("Moves") }
        Words { x: 146; width: 92; role: Words.Meta; text: root.unit; horizontalAlignment: Text.AlignHCenter }
    }
    Repeater {
        id: list
        model: root.rows.length

        RangeRow {
            count: root.rows.length
            entry: root.rows[index] ?? {}
            verdict: root.table.rows[index] ?? {}
            applies: root.inForce === index
            unit: root.unit
            onEdited: entry => root.edit(index, entry)
            onShifted: by => root.shift(index, by)
            onRemoved: root.remove(index)
        }
    }
    Words {
        width: parent.width
        topPadding: 6
        bottomPadding: 10
        role: Words.Meta
        text: root.table.rest
        visible: text !== ""
        wrapMode: Text.Wrap
    }
    RubyButton { text: qsTr("Add range"); onClicked: root.add() }

    SettingBlock {
        visible: root.applied.move > 0
        label: qsTr("Move now being played")
        note: root.applied.moveKnown ? qsTr("Counted from the moves that Ruby has seen.")
                                     : qsTr("An estimate from the pieces, because Ruby did not see the game begin. Enter the right number if it is off.")
        RubyField {
            width: 92
            stored: root.applied.move
            horizontalAlignment: Text.AlignHCenter
            validator: RegularExpressionValidator { regularExpression: /\d{0,3}/ }
            Accessible.name: qsTr("Move now being played")
            onEditingFinished: {
                const number = parseInt(text)
                if (number > 0 && number !== root.applied.move)
                    Advisor.chooseMove(number)
                show()
            }
        }
    }
}
