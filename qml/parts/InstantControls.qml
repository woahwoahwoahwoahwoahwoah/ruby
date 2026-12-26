import QtQuick

Column {
    id: root

    required property EngineSettings settings
    readonly property bool custom: settings.mistakeSeverity === Advisor.Severity.Custom
    readonly property var range: Effects.range(settings)
    readonly property int gravest: Math.max(range.most, 200)

    width: parent ? parent.width : 0

    SettingBlock {
        label: qsTr("Mistake chance")
        value: qsTr("%1%").arg(root.settings.mistakeChance)
        note: qsTr("The chance on every move with a choice. A game can have more or fewer than that.")
        RubySlider {
            from: 0; to: 100; stepSize: 1
            value: root.settings.mistakeChance
            Accessible.name: qsTr("Mistake chance")
            onMoved: root.settings.mistakeChance = value
        }
    }
    SettingBlock {
        label: qsTr("Mistake severity")
        note: root.range.cut ? qsTr("The maximum evaluation loss below limits this to %1.").arg(Effects.band(root.range.least, root.range.most))
                             : qsTr("A mistake costs %1.").arg(Effects.band(root.range.least, root.range.most))
        RubyFilter {
            width: parent.width
            value: root.settings.mistakeSeverity
            options: Effects.severities
            onPicked: value => root.settings.setSeverity(value)
        }
    }
    SliderGrid {
        visible: root.custom
        entries: [
            { key: "leastMistake", text: qsTr("At least"), least: 10, most: 1000, step: 10, shown: Effects.pawns,
              note: qsTr("A mistake costs at least this many pawns, if there is a move like that.") },
            { key: "greatestMistake", text: qsTr("At most"), least: 10, most: 1000, step: 10, shown: Effects.pawns,
              note: qsTr("A mistake costs at most this many pawns.") }
        ]
        values: root.settings.values()
        note: qsTr("In pawns.")
        onMoved: (key, value) => root.settings.setLimit(key, value)
    }
    Words {
        width: parent.width
        topPadding: 6
        bottomPadding: 6
        role: Words.Muted
        text: Effects.instant(root.settings)
        wrapMode: Text.Wrap
    }

    MoreSettings {
        SettingBlock {
            label: qsTr("Inaccuracy frequency")
            value: qsTr("%1%").arg(root.settings.inaccuracyFrequency)
            note: qsTr("On how many of the other moves a slightly weaker one is played. It costs up to %1 pawns.").arg(Effects.pawns(root.range.least))
            RubySlider {
                from: 0; to: 100; stepSize: 5
                value: root.settings.inaccuracyFrequency
                Accessible.name: qsTr("Inaccuracy frequency")
                onMoved: root.settings.inaccuracyFrequency = value
            }
        }
        SettingBlock {
            readonly property bool possible: root.settings.maximumLoss === 0 || root.settings.maximumLoss > root.gravest
            label: qsTr("Blunder chance")
            value: qsTr("%1%").arg(root.settings.blunderChance)
            note: possible ? qsTr("How many of the mistakes are far worse. They cost more than %1 pawns, up to the maximum evaluation loss.").arg(Effects.pawns(root.gravest))
                           : qsTr("The maximum evaluation loss below leaves no room for blunders. They stay at %1 pawns.").arg(Effects.pawns(root.settings.maximumLoss))
            RubySlider {
                from: 0; to: 100; stepSize: 5
                value: root.settings.blunderChance
                Accessible.name: qsTr("Blunder chance")
                onMoved: root.settings.blunderChance = value
            }
        }
        SettingBlock {
            label: qsTr("Maximum evaluation loss")
            value: root.settings.maximumLoss > 0 ? qsTr("%1 pawns").arg(Effects.pawns(root.settings.maximumLoss)) : qsTr("No limit")
            note: qsTr("No mistake on purpose may cost more than this, whatever else is set.")
            RubySlider {
                readonly property var steps: [50, 100, 150, 200, 300, 400, 500, 700, 1000, 0]
                from: 0; to: steps.length - 1; stepSize: 1
                value: root.settings.maximumLoss > 0 ? steps.findIndex(step => step >= root.settings.maximumLoss) : to
                Accessible.name: qsTr("Maximum evaluation loss")
                onMoved: root.settings.maximumLoss = steps[value]
            }
        }
        SettingBlock {
            label: qsTr("Tactical mistake protection")
            note: Effects.entry(Effects.protections, root.settings.mistakeProtection).note
            RubyFilter {
                width: parent.width
                value: root.settings.mistakeProtection
                options: Effects.protections
                onPicked: value => root.settings.mistakeProtection = value
            }
        }
    }
}
