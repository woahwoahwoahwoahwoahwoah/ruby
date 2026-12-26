import QtQuick

SettingsGroup {
    id: root

    required property int engine
    required property EngineSettings settings
    readonly property int mode: settings.liveHumanization
    signal opened

    title: qsTr("Instant Humanization")
    note: engine === Advisor.Maia
            ? qsTr("Maia-3 errs as people do anyway. For a mistake on purpose Ruby takes a weaker move that people really play.")
        : engine === Advisor.Stockfish
            ? qsTr("The search of Stockfish stays as it is. For a mistake it names more moves, and Ruby takes a weaker one.")
            : qsTr("Built into Ruby Engine, which then plays one of its weaker moves.")

    RubyFilter {
        width: parent.width
        value: root.mode
        options: Effects.live
        onPicked: value => root.settings.liveHumanization = value
    }
    Words {
        width: parent.width
        topPadding: 9
        bottomPadding: 5
        role: Words.Meta
        text: root.mode === Advisor.Live.Instant ? Effects.instant(root.settings)
            : root.mode === Advisor.Live.Fluid ? Effects.fluid(Advisor.applied) || Effects.entry(Effects.fluidities, root.settings.fluidity).note
                                               : Effects.entry(Effects.live, root.mode).note
        wrapMode: Text.Wrap
    }
    Words {
        width: parent.width
        bottomPadding: 5
        role: Words.Meta
        text: qsTr("Prolonged Humanization goes on beside it. Where a mistake on purpose is due, the weaker of both moves is played.")
        visible: root.mode !== Advisor.Live.Off && root.settings.humanization !== Advisor.Humanness.Off
        wrapMode: Text.Wrap
    }
    RubyButton {
        visible: root.mode !== Advisor.Live.Off
        text: qsTr("Set up")
        onClicked: root.opened()
    }
}
