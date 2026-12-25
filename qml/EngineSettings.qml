import QtCore

Settings {
    id: root

    property int rating: 0
    property int style: Advisor.NoStyle
    property bool explainable: false
    property bool simpleWins: false
    property bool varied: false
    property int variety: 50
    property int vision: 0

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

    property var profiles: ({})

    property int humanization: Advisor.Humanness.Off
    property int moveImperfection: 35
    property int thinkingTimeVariation: 45
    property int consistency: 75
    property int riskTolerance: 50
    property int mistakeFrequency: 3
    property int blunderPrevention: 80
    property int openingFamiliarity: 60
    property int endgamePrecision: 50
    property int tacticalAwareness: 70
    property int performanceVariation: 35

    property int variation: Advisor.Level.Off
    property int variationAmount: 50
    property int variationEvery: 1
    property int seed: anySeed()
    property int since: 0

    property bool countdown: false
    property bool automaticDelay: true
    property int pace: Advisor.Pace.Natural
    property int delay: 5
    property int shortestDelay: 1
    property int longestDelay: 30
    property int countdownDisplay: Advisor.Display.Delayed

    function anySeed() {
        return 1 + Math.floor(Math.random() * 99999)
    }
    function values() {
        return {
            rating: rating, style: style, explainable: explainable, simpleWins: simpleWins, varied: varied, variety: variety,
            vision: vision, seconds: seconds, depth: depth, threads: threads, hash: hash, skill: skill, opponent: opponent,
            model: model, device: device, temperature: temperature, topShare: topShare, history: history,
            profiles: profiles, humanization: humanization, moveImperfection: moveImperfection,
            thinkingTimeVariation: thinkingTimeVariation, consistency: consistency, riskTolerance: riskTolerance,
            mistakeFrequency: mistakeFrequency, blunderPrevention: blunderPrevention, openingFamiliarity: openingFamiliarity,
            endgamePrecision: endgamePrecision, tacticalAwareness: tacticalAwareness, performanceVariation: performanceVariation,
            variation: variation, variationAmount: variationAmount, variationEvery: variationEvery, seed: seed,
            countdown: countdown, automaticDelay: automaticDelay, pace: pace, delay: delay, shortestDelay: shortestDelay,
            longestDelay: longestDelay, countdownDisplay: countdownDisplay
        }
    }
    function orders() {
        return Object.assign(values(), profiles[style], { variety: varied ? variety : 0, since: since })
    }
    function apply(usualRating, values) {
        const all = Object.assign({
            rating: usualRating, style: Advisor.NoStyle, explainable: false, simpleWins: false, varied: false, variety: 50,
            vision: 0, seconds: 10, depth: 0, threads: 0, hash: 0, skill: 20, opponent: 0,
            model: "23M", device: "Auto", temperature: 0, topShare: 1, history: true,
            profiles: {}, humanization: Advisor.Humanness.Off,
            variation: Advisor.Level.Off, variationAmount: 50, variationEvery: 1, seed: anySeed(), since: Advisor.match(),
            countdown: false, automaticDelay: true, pace: Advisor.Pace.Natural, delay: 5, shortestDelay: 1, longestDelay: 30,
            countdownDisplay: Advisor.Display.Delayed
        }, Advisor.habitsOf(Advisor.Humanness.Natural), values)
        for (const name in all)
            root[name] = all[name]
    }

    function setTrait(trait, value) {
        const changes = Object.assign({}, profiles[style], { [trait]: value })
        if (value === Advisor.profileOf(style)[trait])
            delete changes[trait]
        const all = Object.assign({}, profiles, { [style]: changes })
        if (Object.keys(changes).length === 0)
            delete all[style]
        profiles = all
    }
    function restoreProfile() {
        const all = Object.assign({}, profiles)
        delete all[style]
        profiles = all
    }
    function setHabit(habit, value) {
        const habits = humanization === Advisor.Humanness.Custom ? {} : Advisor.habitsOf(humanization)
        for (const name in habits)
            root[name] = habits[name]
        humanization = Advisor.Humanness.Custom
        root[habit] = value
    }
    function useSeed(number) {
        since = Advisor.match()
        seed = number
    }
}
