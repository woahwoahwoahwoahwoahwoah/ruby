import QtQuick
import QtQml

Window {
    id: window

    width: Preferences.windowWidth
    height: Preferences.windowHeight
    minimumWidth: 900
    minimumHeight: 580
    visible: true
    title: "Ruby"
    color: Theme.onyx
    flags: Qt.Window | Qt.FramelessWindowHint

    onWidthChanged: saveSize.restart()
    onHeightChanged: saveSize.restart()
    onClosing: Qt.quit()

    Component.onCompleted: {
        if (Preferences.startOnLaunch)
            Session.start()
    }

    Timer {
        id: saveSize
        interval: 400
        onTriggered: {
            if (chrome.maximized || window.visibility === Window.Minimized)
                return
            Preferences.windowWidth = window.width
            Preferences.windowHeight = window.height
        }
    }

    WindowChrome {
        id: chrome
        window: window
        caption: titleBar
        controls: titleBar.controls
        maximizeButton: titleBar.maximizeButton
        borderColor: Theme.edge
        stayOnTop: Preferences.stayOnTop
        hides: Preferences.hideToTray && tray.present
    }
    TrayIcon {
        id: tray
        wanted: Preferences.hideToTray
        onClicked: chrome.open()
        onMenuRequested: (icon, room) => trayMenu.popup(icon, room)
    }
    TrayMenu {
        id: trayMenu
        onOpenChosen: chrome.open()
        onExitChosen: Qt.quit()
    }

    Binding {
        target: Theme
        property: "watched"
        value: window.visible && window.visibility !== Window.Minimized
    }
    Binding {
        target: Session
        property: "config"
        value: ({
            display: Preferences.display,
            updateRate: Preferences.updateRate,
            matchThreshold: Preferences.matchThreshold,
            reviewBelow: Preferences.reviewBelow,
            orientation: Preferences.orientation,
            rescanInterval: Preferences.rescanInterval,
            yieldToOthers: Preferences.yieldToOthers
        })
    }
    Binding {
        target: Advisor
        property: "config"
        value: ({
            enabled: Preferences.advisor,
            engine: Preferences.advisorEngine,
            several: Preferences.advisorSeveral,
            candidates: Preferences.advisorMoves,
            explain: Preferences.explainMoves,
            detail: Preferences.explanationDetail,
            play: Engines.current.orders()
        })
    }

    TitleBar {
        id: titleBar
        anchors { left: parent.left; right: parent.right; top: parent.top }
        chrome: chrome
        onCloseRequested: chrome.close()
    }

    Item {
        id: stage

        readonly property int current: titleBar.currentIndex

        anchors { left: parent.left; right: parent.right; top: titleBar.bottom; bottom: parent.bottom }
        clip: true

        Repeater {
            model: [overview, advisor, engine, detection, pieces, activity, settings]

            Loader {
                id: page

                required property var modelData
                required property int index
                readonly property bool shown: index === stage.current
                property real shift: shown ? 0 : (index < stage.current ? -1 : 1)

                width: stage.width
                height: stage.height
                x: shift * 14
                opacity: 1 - Math.abs(shift)
                visible: opacity > 0
                enabled: shown
                sourceComponent: modelData
                active: shown || status === Loader.Ready

                Behavior on shift {
                    NumberAnimation { duration: page.shown ? Theme.steady : Theme.quick; easing.type: Easing.OutCubic }
                }
            }
        }
    }

    Component { id: overview; OverviewPage { onActivityRequested: titleBar.currentIndex = 5 } }
    Component { id: advisor; AdvisorPage {} }
    Component { id: engine; EnginePage { onStrengthOpened: strengthWindow.bring(); onInstantOpened: instantWindow.bring() } }
    Component { id: detection; DetectionPage {} }
    Component { id: pieces; PiecesPage {} }
    Component { id: activity; ActivityPage {} }
    Component { id: settings; SettingsPage { onEngineRequested: titleBar.currentIndex = 2 } }

    component Panel: Loader {
        function bring() {
            active = true
            item.bring()
        }
        active: false
    }
    Panel { id: strengthWindow; sourceComponent: FloatingStrengthWindow { main: window } }
    Panel { id: instantWindow; sourceComponent: InstantWindow { main: window } }

    Notices {
        anchors { right: parent.right; bottom: parent.bottom; margins: 16 }
    }

    Instantiator {
        model: Preferences.overlay || (Preferences.advisor && Preferences.advisorOnBoard) ? Session.boards.length : 0
        delegate: BoardOverlay {}
    }

    Shortcut { sequence: "Ctrl+Tab"; onActivated: titleBar.step(1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; onActivated: titleBar.step(-1) }
    Shortcut { sequence: "F5"; onActivated: Session.running ? Session.stop() : Session.start() }
    Instantiator {
        model: 7
        delegate: Shortcut {
            required property int index
            sequence: "Ctrl+" + (index + 1)
            onActivated: titleBar.currentIndex = index
        }
    }
}
