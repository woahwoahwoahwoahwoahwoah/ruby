import QtQuick

SettingsGroup {
    id: root

    required property int engine
    required property EngineSettings settings

    readonly property bool stockfish: engine === Advisor.Stockfish
    readonly property bool maia: engine === Advisor.Maia
    readonly property bool atMaximum: settings.rating === 0 && (!stockfish || settings.skill === 20)

    title: qsTr("Prolonged Humanization")
    note: maia ? qsTr("Maia-3 already errs as people do. Ruby lets it be a slightly stronger or weaker person from move to move, and on average the rating stays the same.")
        : settings.floating
            ? qsTr("%1 Where Floating Depth / Elo sets a rating, that stays the same on average. Without a rating this makes the engine weaker.")
                  .arg(stockfish ? qsTr("The search of Stockfish stays as it is.") : qsTr("Built into Ruby Engine."))
        : !stockfish && atMaximum
            ? qsTr("Built into Ruby Engine. Form, attention and habits decide how exactly it compares moves. At maximum strength this makes it weaker.")
        : !stockfish
            ? qsTr("Built into Ruby Engine. Form, attention and habits decide how much it calculates and how exactly it compares. The rating stays the same.")
        : atMaximum
            ? qsTr("The search of Stockfish stays as it is. Ruby compares the moves it finds as roughly as a person would, which makes it weaker.")
            : qsTr("The search of Stockfish stays as it is. Ruby sets its strength anew for each position, and on average it stays the same.")

    RubyFilter {
        width: parent.width
        value: root.settings.humanization
        options: Personalities.degrees
        onPicked: value => root.settings.humanization = value
    }
    Words {
        width: parent.width
        topPadding: 9
        bottomPadding: 5
        role: Words.Meta
        text: Personalities.degree(root.settings.humanization).note
        wrapMode: Text.Wrap
    }
    MoreSettings {
        text: qsTr("Habits in detail")

        SliderGrid {
            entries: root.maia ? Personalities.habits.filter(habit => habit.key !== "thinkingTimeVariation") : Personalities.habits
            idle: root.stockfish && root.settings.rating > 0 && !root.settings.floating
                ? { thinkingTimeVariation: qsTr("At a rating Stockfish calculates to a fixed depth. This applies again at the maximum.") } : {}
            values: root.settings.humanization === Advisor.Humanness.Custom ? root.settings.values()
                                                                            : Advisor.habitsOf(root.settings.humanization)
            note: qsTr("Every degree above is a set of these. Changing one starts your own.")
            onMoved: (key, value) => root.settings.setHabit(key, value)
        }
    }
}
