import QtQuick

FloatingWindow {
    id: root

    readonly property EngineSettings settings: Engines.current
    readonly property int mode: settings.liveHumanization

    name: "InstantHumanizationWindow"
    title: qsTr("Instant Humanization")
    subject: Advisor.traitsOf(Preferences.advisorEngine).name

    RubyFilter {
        width: parent.width
        value: root.mode
        options: Effects.live
        onPicked: value => root.settings.liveHumanization = value
    }
    Words {
        width: parent.width
        topPadding: 8
        bottomPadding: 6
        role: Words.Meta
        text: Effects.entry(Effects.live, root.mode).note
        wrapMode: Text.Wrap
    }
    InstantControls { visible: root.mode === Advisor.Live.Instant; settings: root.settings }
    FluidControls { visible: root.mode === Advisor.Live.Fluid; settings: root.settings }
}
