pragma Singleton
import QtQml

QtObject {
    id: root

    readonly property var live: [
        { value: Advisor.Live.Off, text: qsTr("Off"), note: qsTr("No mistakes on purpose. The settings are kept.") },
        { value: Advisor.Live.Instant, text: qsTr("Instant"),
          note: qsTr("Mistakes on purpose, as often and as big as you set them here. They come on top of the strength, so the engine plays weaker.") },
        { value: Advisor.Live.Fluid, text: qsTr("Fluid"),
          note: qsTr("Decides for every position anew how likely and how big a mistake is, from the board, the course of the game and the strength in force. The engine plays weaker.") }
    ]
    readonly property var severities: [
        { value: Advisor.Severity.VerySubtle, text: qsTr("Very subtle") },
        { value: Advisor.Severity.Mild, text: qsTr("Mild") },
        { value: Advisor.Severity.Moderate, text: qsTr("Moderate") },
        { value: Advisor.Severity.Significant, text: qsTr("Significant") },
        { value: Advisor.Severity.Severe, text: qsTr("Severe") },
        { value: Advisor.Severity.Custom, text: qsTr("Custom") }
    ]
    readonly property var fluidities: [
        { value: Advisor.Fluidity.Light, text: qsTr("Light"),
          note: qsTr("Few and small mistakes, and hardly any where it matters.") },
        { value: Advisor.Fluidity.Balanced, text: qsTr("Balanced"),
          note: qsTr("Mistakes where people make them: in complicated positions, after a setback, in a weaker spell.") },
        { value: Advisor.Fluidity.Pronounced, text: qsTr("Pronounced"),
          note: qsTr("Clear ups and downs, and big mistakes among them.") },
        { value: Advisor.Fluidity.Custom, text: qsTr("Custom"), note: qsTr("Your own limits. Within them it still adapts to every position.") }
    ]
    readonly property var protections: [
        { value: Advisor.Protection.Off, text: qsTr("Off"), note: qsTr("Any legal move can be the mistake, even one that hangs the queen.") },
        { value: Advisor.Protection.Basic, text: qsTr("Basic"), note: qsTr("No piece is left hanging and no mate in one is allowed. A pawn can still go.") },
        { value: Advisor.Protection.Strong, text: qsTr("Strong"), note: qsTr("Nothing is left hanging, and the only good move is always played.") },
        { value: Advisor.Protection.Full, text: qsTr("Full"), note: qsTr("As strong, and in tense positions there are no mistakes at all.") }
    ]

    function entry(entries, value) {
        return entries.find(entry => entry.value === value)
    }
    function pawns(centipawns, digits) {
        return (centipawns / 100).toLocaleString(Qt.locale(), "f", digits ?? (centipawns % 10 ? 2 : 1))
    }
    function band(least, most) {
        const digits = least % 10 || most % 10 ? 2 : 1
        return least < most ? qsTr("%1 to %2 pawns").arg(pawns(least, digits)).arg(pawns(most, digits)) : qsTr("%1 pawns").arg(pawns(most, digits))
    }
    function listed(parts) {
        return parts.length < 2 ? parts.join("") : qsTr("%1 and %2").arg(parts.slice(0, -1).join(", ")).arg(parts[parts.length - 1])
    }
    function sentence(text) {
        return text.charAt(0).toUpperCase() + text.slice(1)
    }

    function strength(applied) {
        if (applied.move === 0)
            return qsTr("%1 at the start of a game").arg(applied.strength)
        const where = applied.moveKnown ? qsTr("move %1").arg(applied.move) : qsTr("about move %1").arg(applied.move)
        const range = applied.range === undefined ? qsTr("no range") : qsTr("range %1").arg(applied.range)
        const text = qsTr("%1 at %2 (%3)").arg(applied.strength).arg(where).arg(range)
        return applied.reached === undefined ? text : qsTr("%1. This time it got to %2").arg(text).arg(applied.reached)
    }
    function range(settings) {
        const custom = settings.mistakeSeverity === Advisor.Severity.Custom
        const { leastMistake, greatestMistake } = custom ? settings : Advisor.rangeOf(settings.mistakeSeverity)
        const limit = settings.maximumLoss > 0 ? settings.maximumLoss : Infinity
        return { least: Math.min(leastMistake, limit), most: Math.min(greatestMistake, limit), cut: greatestMistake > limit }
    }
    function instant(settings) {
        const { least, most } = range(settings)
        const mistakes = settings.mistakeChance, blunders = mistakes * settings.blunderChance / 100
        const shown = count => count < 1 ? qsTr("less than 1") : Math.round(count)
        const parts = []
        if (mistakes > blunders)
            parts.push(qsTr("mistakes of %1 on %2").arg(band(least, most)).arg(shown(mistakes - blunders)))
        if (blunders > 0)
            parts.push(qsTr("blunders on %1").arg(shown(blunders)))
        if (settings.inaccuracyFrequency > 0 && mistakes < 100)
            parts.push(qsTr("inaccuracies on %1").arg(shown((100 - mistakes) * settings.inaccuracyFrequency / 100)))
        if (parts.length === 0)
            return qsTr("At 0% there are no mistakes on purpose.")
        const rest = qsTr("If no move fits, the mistake is milder or left out. Where the engine plays a worse move anyway, that one stays.")
        return qsTr("Planned on average out of 100 moves with a choice: %1. %2").arg(listed(parts)).arg(rest)
    }
    function fluid(applied) {
        if (applied.chance === undefined)
            return ""
        const causes = []
        if (applied.more.length > 0)
            causes.push(qsTr("raised by %1").arg(listed(applied.more)))
        if (applied.fewer.length > 0)
            causes.push(qsTr("lowered by %1").arg(listed(applied.fewer)))
        const now = qsTr("%1% chance of a mistake (%2), %3% of an inaccuracy").arg(applied.chance).arg(band(applied.least, applied.most))
                        .arg(applied.inaccuracies)
        return causes.length > 0 ? qsTr("%1. %2.").arg(now).arg(sentence(causes.join(", "))) : qsTr("%1.").arg(now)
    }
    function summary(settings, applied) {
        const parts = []
        if (settings.floating)
            parts.push(qsTr("%1.").arg(strength(applied)))
        if (settings.liveHumanization === Advisor.Live.Instant)
            parts.push(qsTr("Instant Humanization: %1% chance of a mistake.").arg(settings.mistakeChance))
        if (settings.liveHumanization === Advisor.Live.Fluid)
            parts.push(qsTr("Fluid Humanization: %1").arg(fluid(applied) || qsTr("%1.").arg(entry(fluidities, settings.fluidity).text.toLowerCase())))
        return parts.join("\n")
    }
}
