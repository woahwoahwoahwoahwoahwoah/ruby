pragma Singleton
import QtQml

QtObject {
    id: root

    readonly property var styles: [
        { value: Advisor.NoStyle, text: qsTr("Off"), note: qsTr("The engine's own choice, left as it is.") },
        { value: Advisor.Balanced, text: qsTr("Balanced"),
          note: qsTr("A bit of everything: active pieces, a safe king, sound pawns.") },
        { value: Advisor.Aggressive, text: qsTr("Aggressive"),
          note: qsTr("Active pieces and the initiative, even at the price of an airy king.") },
        { value: Advisor.Solid, text: qsTr("Solid"),
          note: qsTr("Keeps the king safe and the pawns sound, and leaves the risks to others.") },
        { value: Advisor.Tactical, text: qsTr("Tactical"),
          note: qsTr("Pieces on the board, tension and threats. Many ways to go wrong, for both sides.") },
        { value: Advisor.Positional, text: qsTr("Positional"),
          note: qsTr("Sound pawns, good squares and patience. Collects small advantages that last.") },
        { value: Advisor.Defensive, text: qsTr("Defensive"),
          note: qsTr("Safety first. Takes the opponent's counterplay away before anything else.") },
        { value: Advisor.Creative, text: qsTr("Creative"),
          note: qsTr("Good moves that do not suggest themselves, and now and then a sacrifice.") },
        { value: Advisor.Universal, text: qsTr("Universal"),
          note: qsTr("Does what the position asks for: attacks where there is a target, waits where there is none.") },
        { value: Advisor.Endgame, text: qsTr("Endgame specialist"),
          note: qsTr("Exchanges pieces and makes passed pawns. Heads for endings that are easy to handle.") },
        { value: Advisor.Attacking, text: qsTr("Attacking"),
          note: qsTr("Everything at the king, and material for it if need be.") },
        { value: Advisor.Counterattacking, text: qsTr("Counterattacking"),
          note: qsTr("Stays safe, lets the opponent come and looks for the moment to strike back.") },
        { value: Advisor.Practical, text: qsTr("Practical"),
          note: qsTr("Sets problems: positions in which the opponent has few good answers.") }
    ]
    readonly property var traits: [
        { key: "kingAttack", text: qsTr("King attack"), least: -100, most: 100,
          note: qsTr("Danger to the opponent's king. Below zero it is left in peace.") },
        { key: "kingSafety", text: qsTr("King safety"), least: -100, most: 100,
          note: qsTr("Cover for the own king. Below zero it takes its chances.") },
        { key: "pieceActivity", text: qsTr("Piece activity"), least: -100, most: 100,
          note: qsTr("Freedom for the own pieces, space and threats.") },
        { key: "pawnStructure", text: qsTr("Pawn structure"), least: -100, most: 100,
          note: qsTr("Sound pawns, and weak ones for the opponent.") },
        { key: "prophylaxis", text: qsTr("Prophylaxis"), least: -100, most: 100,
          note: qsTr("Little freedom for the opponent's pieces. Below zero they may come.") },
        { key: "complexity", text: qsTr("Complexity"), least: -100, most: 100,
          note: qsTr("Pieces and tension on the board. Below zero exchanges are welcome.") },
        { key: "sacrifices", text: qsTr("Sacrifices"), least: -100, most: 100,
          note: qsTr("Material for an attack, and no quick draws. Below zero material is held on to.") },
        { key: "endgamePlay", text: qsTr("Endgame play"), least: -100, most: 100,
          note: qsTr("Passed pawns and favorable endings. Below zero they count for less.") },
        { key: "originality", text: qsTr("Originality"), least: 0, most: 100,
          note: qsTr("Good moves that do not suggest themselves.") },
        { key: "practicalPressure", text: qsTr("Practical pressure"), least: 0, most: 100,
          note: qsTr("Positions in which the opponent has few good answers.") },
        { key: "adaptability", text: qsTr("Adaptability"), least: 0, most: 100,
          note: qsTr("How far the position decides about all the others.") }
    ]
    readonly property var degrees: [
        { value: Advisor.Humanness.Off, text: qsTr("Off"), note: qsTr("Plays every position as well as it can at its strength.") },
        { value: Advisor.Humanness.Minimal, text: qsTr("Minimal"),
          note: qsTr("Hardly noticeable. Now and then another move that is about as good.") },
        { value: Advisor.Humanness.Subtle, text: qsTr("Subtle"),
          note: qsTr("A steady player, a little better on some moves than on others.") },
        { value: Advisor.Humanness.Natural, text: qsTr("Natural"),
          note: qsTr("A person on a normal day: at home in the opening, with better and worse phases and a rare inaccuracy.") },
        { value: Advisor.Humanness.Moderate, text: qsTr("Moderate"),
          note: qsTr("Clear ups and downs, less exact, and careful above all where it matters.") },
        { value: Advisor.Humanness.Strong, text: qsTr("Strong"),
          note: qsTr("Unsteady. Strength and style change from position to position, and inaccuracies are part of it.") },
        { value: Advisor.Humanness.Custom, text: qsTr("Custom"), note: qsTr("Your own mix of the habits below.") }
    ]
    readonly property var habits: [
        { key: "moveImperfection", text: qsTr("Move imperfection"), least: 0, most: 100,
          note: qsTr("How roughly moves are compared with one another. The best one is then not always found.") },
        { key: "thinkingTimeVariation", text: qsTr("Thinking time variation"), least: 0, most: 100,
          note: qsTr("More calculation for hard moves and less for easy ones. This is real calculation, not the countdown below.") },
        { key: "consistency", text: qsTr("Consistency"), least: 0, most: 100,
          note: qsTr("How steadily strength and style are kept up during a game.") },
        { key: "riskTolerance", text: qsTr("Risk tolerance"), least: 0, most: 100,
          note: qsTr("Below 50 clear positions are preferred, above it sharp and uncertain ones.") },
        { key: "mistakeFrequency", text: qsTr("Mistake frequency"), least: 0, most: 25, step: 1, unit: qsTr("%"),
          note: qsTr("On how many of a hundred moves something is overlooked.") },
        { key: "blunderPrevention", text: qsTr("Blunder prevention"), least: 0, most: 100,
          note: qsTr("How little a move may cost at the most. At 100 less than half a pawn, or more at a lower rating. At 0 anything goes.") },
        { key: "openingFamiliarity", text: qsTr("Opening familiarity"), least: 0, most: 100,
          note: qsTr("How much surer openings are played than the rest of the game.") },
        { key: "endgamePrecision", text: qsTr("Endgame precision"), least: 0, most: 100,
          note: qsTr("At 50 endgames are played as well as the rest, above it better and below it worse.") },
        { key: "tacticalAwareness", text: qsTr("Tactical awareness"), least: 0, most: 100,
          note: qsTr("How well decisive moments are noticed. The more, the less the other habits show in them.") },
        { key: "performanceVariation", text: qsTr("Performance variation"), least: 0, most: 100,
          note: qsTr("How much better some kinds of positions are played than others. Which ones changes with every match.") }
    ]

    function style(value) {
        return styles.find(style => style.value === value)
    }
    function degree(value) {
        return degrees.find(degree => degree.value === value)
    }
    function summary(settings, moods) {
        const parts = []
        if (settings.style !== Advisor.NoStyle)
            parts.push(style(settings.style).text.toLowerCase())
        if (settings.humanization !== Advisor.Humanness.Off)
            parts.push(qsTr("prolonged humanization (%1)").arg(degree(settings.humanization).text.toLowerCase()))
        if (moods.length > 0)
            parts.push(qsTr("%1 in this match").arg(moods.join(qsTr(" and "))))
        const text = parts.join(", ")
        return text.charAt(0).toUpperCase() + text.slice(1)
    }
}
