import QtQuick

SettingsGroup {
    id: root

    required property int engine
    required property string engineName
    required property EngineSettings settings

    readonly property bool changed: settings.profiles[settings.style] !== undefined

    title: qsTr("Playstyle")
    note: engine === Advisor.RubyEngine ? qsTr("Changes how Ruby Engine judges positions while it calculates.")
        : engine === Advisor.Maia ? qsTr("Maia-3 plays as people do. Ruby takes the one of their likely moves that fits best.")
                                  : qsTr("%1 has no styles of its own. Ruby takes the move that fits best among those nearly as good.").arg(engineName)

    RubyFilter {
        width: parent.width
        value: root.settings.style
        options: Personalities.styles
        onPicked: value => root.settings.style = value
    }
    Words {
        width: parent.width
        topPadding: 9
        bottomPadding: 5
        role: Words.Meta
        text: Personalities.style(root.settings.style).note
        wrapMode: Text.Wrap
    }
    MoreSettings {
        visible: root.settings.style !== Advisor.NoStyle
        text: root.changed ? qsTr("Personality, changed by you") : qsTr("Personality in detail")

        SliderGrid {
            entries: Personalities.traits
            values: Object.assign(Advisor.profileOf(root.settings.style), root.settings.profiles[root.settings.style])
            note: qsTr("At zero the engine's own view counts. Your changes stay with this style.")
            onMoved: (key, value) => root.settings.setTrait(key, value)
        }
        RubyButton {
            enabled: root.changed
            text: qsTr("Restore the profile")
            onClicked: root.settings.restoreProfile()
        }
    }
}
