pragma Singleton
import QtQml

// The settings of every engine, each kept under a name of its own.
QtObject {
    id: root

    // Maia-3 is about people, so it starts at the level of an average one.
    readonly property int usualMaia: 1500
    readonly property EngineSettings ruby: EngineSettings { category: "RubyEngine" }
    readonly property EngineSettings stockfish: EngineSettings { category: "Stockfish" }
    readonly property EngineSettings maia: EngineSettings { category: "Maia"; rating: root.usualMaia }
    readonly property EngineSettings current: Preferences.advisorEngine === Advisor.Stockfish ? stockfish
                                            : Preferences.advisorEngine === Advisor.Maia ? maia : ruby

    function apply(settings, values) {
        settings.apply(settings === maia ? usualMaia : 0, values)
    }
    function restoreDefaults(settings) {
        apply(settings, {})
    }
    function restoreAll() {
        for (const settings of [ruby, stockfish, maia])
            restoreDefaults(settings)
    }
}
