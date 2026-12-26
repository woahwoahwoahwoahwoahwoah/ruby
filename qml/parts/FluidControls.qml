import QtQuick

Column {
    id: root

    required property EngineSettings settings
    readonly property bool custom: settings.fluidity === Advisor.Fluidity.Custom
    readonly property var values: custom ? settings.values() : Advisor.fluidOf(settings.fluidity)
    readonly property string now: Effects.fluid(Advisor.applied)

    width: parent ? parent.width : 0

    SettingBlock {
        label: qsTr("Degree")
        note: Effects.entry(Effects.fluidities, root.settings.fluidity).note
        RubyFilter {
            width: parent.width
            value: root.settings.fluidity
            options: Effects.fluidities
            onPicked: value => root.settings.fluidity = value
        }
    }
    SettingBlock {
        label: qsTr("Overall intensity")
        value: qsTr("%1%").arg(root.values.fluidIntensity)
        note: qsTr("How much may go wrong overall. The lower the strength in force, the more it is.")
        RubySlider {
            from: 5; to: 100; stepSize: 5
            value: root.values.fluidIntensity
            Accessible.name: qsTr("Overall intensity")
            onMoved: root.settings.setFluid("fluidIntensity", value)
        }
    }
    Words {
        width: parent.width
        topPadding: 6
        bottomPadding: 6
        role: Words.Muted
        text: root.now !== "" ? qsTr("On this move: %1").arg(root.now)
                              : qsTr("During a game this shows how it judges the position at hand.")
        wrapMode: Text.Wrap
    }

    MoreSettings {
        SliderGrid {
            entries: [
                { key: "fluidAdaptation", text: qsTr("Adaptation sensitivity"), least: 0, most: 100, unit: qsTr("%"),
                  note: qsTr("How strongly the phase, the kings, the material and the course of the game count. At 0 almost every move is treated alike.") },
                { key: "fluidComplexity", text: qsTr("Complexity sensitivity"), least: 0, most: 100, unit: qsTr("%"),
                  note: qsTr("How much more goes wrong in complicated positions than in simple ones.") },
                { key: "fluidMildest", text: qsTr("Mildest mistake"), least: 10, most: 1000, step: 10, shown: Effects.pawns,
                  note: qsTr("In pawns. No planned mistake is meant to cost less.") },
                { key: "fluidGravest", text: qsTr("Gravest mistake"), least: 10, most: 1000, step: 10, shown: Effects.pawns,
                  note: qsTr("In pawns. No mistake on purpose costs more.") },
                { key: "fluidLeastChance", text: qsTr("Lowest chance"), least: 0, most: 100, step: 1, unit: qsTr("%"),
                  note: qsTr("The chance of a mistake never falls below this, however simple the position.") },
                { key: "fluidGreatestChance", text: qsTr("Highest chance"), least: 0, most: 100, step: 1, unit: qsTr("%"),
                  note: qsTr("The chance of a mistake never rises above this, however complicated the position.") }
            ]
            values: root.values
            note: qsTr("Every degree above is a set of these. Changing one starts your own.")
            onMoved: (key, value) => root.settings.setFluid(key, value)
        }
        SettingBlock {
            label: qsTr("Tactical protection")
            note: Effects.entry(Effects.protections, root.values.fluidProtection).note
            RubyFilter {
                width: parent.width
                value: root.values.fluidProtection
                options: Effects.protections
                onPicked: value => root.settings.setFluid("fluidProtection", value)
            }
        }
    }
}
