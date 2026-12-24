import QtCore

// What the user has set for one engine. Not every engine knows every setting.
Settings {
    id: root

    // To play at. Zero for all the engine can do.
    property int rating: 0
    property int style: Advisor.NoStyle
    property bool explainable: false
    property bool simpleWins: false
    property bool varied: false
    property int variety: 50
    // Moves up to which tactics are seen, zero for no limit.
    property int vision: 0

    // The engines once shared these. Each starts from what was set then.
    property int seconds: Preferences.advisorSeconds
    property int depth: Preferences.advisorDepth
    property int threads: Preferences.advisorThreads
    property int hash: Preferences.advisorHash
    property int skill: Preferences.advisorSkill

    property int opponent: 0
    property string model: "23M"
    property string device: "Auto"
    property real temperature: 0
    property real topShare: 1
    property bool history: true

    function values() {
        return {
            rating: rating, style: style, explainable: explainable, simpleWins: simpleWins, varied: varied, variety: variety,
            vision: vision, seconds: seconds, depth: depth, threads: threads, hash: hash, skill: skill, opponent: opponent,
            model: model, device: device, temperature: temperature, topShare: topShare, history: history
        }
    }
    // What the advisor is told.
    function orders() {
        return Object.assign(values(), { variety: varied ? variety : 0 })
    }
    // Takes these values, and the defaults for all that is not among them.
    function apply(usualRating, values) {
        const all = Object.assign({
            rating: usualRating, style: Advisor.NoStyle, explainable: false, simpleWins: false, varied: false, variety: 50,
            vision: 0, seconds: 10, depth: 0, threads: 0, hash: 0, skill: 20, opponent: 0,
            model: "23M", device: "Auto", temperature: 0, topShare: 1, history: true
        }, values)
        for (const name in all)
            root[name] = all[name]
    }
}
