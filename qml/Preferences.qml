pragma Singleton
import QtCore

Settings {
    property bool startOnLaunch: false
    property bool stayOnTop: false
    property bool notices: true
    property bool reduceMotion: false

    property string display: ""
    property int updateRate: 60

    property real matchThreshold: 0.7
    property real reviewBelow: 0.9
    property int orientation: 0
    property int rescanInterval: 1000

    property bool yieldToOthers: false

    property bool overlay: false
    property int overlayStyle: 0
    property bool overlayTag: true
    property real overlayOpacity: 0.9

    property int windowWidth: 1080
    property int windowHeight: 660

    property bool advisor: true
    property bool advisorOnBoard: true
    property bool advisorSeveral: true
    property int advisorMoves: 3
    property int advisorSeconds: 10
    property int advisorDepth: 0
    property int advisorThreads: 0
    property int advisorHash: 0
    property int advisorSkill: 20

    property bool overlayPieces: true
    property bool overlayHideOpponent: false
    property bool streamerMode: false
    property bool hideToTray: true

    property int advisorEngine: 0

    property bool explainMoves: false
    property bool explainOnBoard: true
    property int explanationDetail: 1

    function restoreDefaults() {
        startOnLaunch = false
        stayOnTop = false
        notices = true
        reduceMotion = false
        display = ""
        updateRate = 60
        matchThreshold = 0.7
        reviewBelow = 0.9
        orientation = 0
        rescanInterval = 1000
        yieldToOthers = false
        advisorEngine = 0
        advisor = true
        advisorOnBoard = true
        advisorSeveral = true
        advisorMoves = 3
        explainMoves = false
        explainOnBoard = true
        explanationDetail = 1
        overlay = false
        overlayStyle = 0
        overlayTag = true
        overlayOpacity = 0.9
        overlayPieces = true
        overlayHideOpponent = false
        streamerMode = false
        hideToTray = true
    }
}
