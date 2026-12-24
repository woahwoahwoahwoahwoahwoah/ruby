pragma Singleton
import QtQuick

QtObject {
    readonly property color onyx: "#0B0A0C"
    readonly property color charcoal: "#121013"
    readonly property color graphite: "#191619"
    readonly property color raised: "#221E23"
    readonly property color pressed: "#2B262C"
    readonly property color hairline: "#272227"
    readonly property color edge: "#3D363D"

    readonly property color ruby: "#C81E3A"
    readonly property color rubyLit: "#DB3350"
    readonly property color rubyDeep: "#9C142C"
    readonly property color garnet: "#B5324A"
    readonly property color crimson: "#6E2431"

    readonly property color text: "#EEEAEC"
    readonly property color textMuted: "#A69DA4"
    readonly property color textFaint: "#857B83"

    readonly property color good: "#66AB80"
    readonly property color caution: "#D3A04D"
    readonly property color fault: "#EC7259"

    readonly property color whitePiece: "#6FBDF0"
    readonly property color blackPiece: "#EDA544"

    readonly property color squareLight: "#968C8F"
    readonly property color squareDark: "#5B5356"

    readonly property string figures: "Bahnschrift"
    readonly property string display: "Segoe UI Variable Display"

    readonly property int titleSize: 22
    readonly property int sectionSize: 15
    readonly property int bodySize: 13
    readonly property int metaSize: 12

    readonly property int gutter: 24
    readonly property int cut: 7
    readonly property int controlHeight: 32

    // An animation in any window makes all of them redraw, the overlays included, so none runs unseen.
    property bool watched: true
    readonly property bool still: Preferences.reduceMotion || !watched
    readonly property int quick: still ? 0 : 110
    readonly property int steady: still ? 0 : 200

    function toneColor(tone) {
        return tone === Session.Good ? good : tone === Session.Problem ? fault : textMuted
    }

    function confidenceColor(value) {
        return value >= Preferences.reviewBelow ? text : caution
    }

    function percent(value) {
        return qsTr("%1%").arg((Math.floor(value * 1000) / 10).toLocaleString(Qt.locale(), "f", 1))
    }
}
