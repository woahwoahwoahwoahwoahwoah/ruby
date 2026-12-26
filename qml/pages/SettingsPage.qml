import QtQuick
import QtQuick.Controls.Basic

Flickable {
    id: root

    signal engineRequested

    contentWidth: width
    contentHeight: groups.height + 2 * Theme.gutter
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    ScrollBar.vertical: RubyScrollBar {}

    Column {
        id: groups
        x: Theme.gutter
        y: Theme.gutter - 4
        width: root.width - 2 * Theme.gutter

        Item {
            width: parent.width
            height: 50
            Words { role: Words.Title; text: qsTr("Settings") }
            RubyButton {
                anchors.right: parent.right
                kind: RubyButton.Destructive
                text: qsTr("Restore defaults")
                onClicked: {
                    Preferences.restoreDefaults()
                    Engines.restoreAll()
                }
                RubyToolTip { visible: parent.hovered; text: qsTr("Resets everything, the settings of all engines included") }
            }
        }

        SettingsColumns {
            width: parent.width
            first: [
                SettingsGroup {
                    title: qsTr("General")
                    SettingRow {
                        label: qsTr("Start detection when Ruby opens")
                        RubySwitch { checked: Preferences.startOnLaunch; Accessible.name: parent.parent.label; onToggled: Preferences.startOnLaunch = checked }
                    }
                    SettingRow {
                        label: qsTr("Keep Ruby above other windows")
                        RubySwitch { checked: Preferences.stayOnTop; Accessible.name: parent.parent.label; onToggled: Preferences.stayOnTop = checked }
                    }
                    SettingRow {
                        label: qsTr("Hide to system tray")
                        note: qsTr("Closing or minimizing Ruby keeps it running next to the clock. Right-click its icon there to exit.")
                        RubySwitch { checked: Preferences.hideToTray; Accessible.name: parent.parent.label; onToggled: Preferences.hideToTray = checked }
                    }
                    SettingRow {
                        label: qsTr("Show notifications")
                        note: qsTr("Failures are always shown.")
                        RubySwitch { checked: Preferences.notices; Accessible.name: parent.parent.label; onToggled: Preferences.notices = checked }
                    }
                    SettingRow {
                        label: qsTr("Reduce motion")
                        RubySwitch { checked: Preferences.reduceMotion; Accessible.name: parent.parent.label; onToggled: Preferences.reduceMotion = checked }
                    }
                },

                SettingsGroup {
                    title: qsTr("Advisor")
                    note: Advisor.traitsOf(Preferences.advisorEngine).evaluates
                              ? qsTr("%1 analyzes the position on the board and Ruby shows the moves it recommends. Playing them is up to you.").arg(Advisor.engine)
                              : qsTr("%1 looks at the position on the board and Ruby shows the moves people are likely to play. Playing them is up to you.").arg(Advisor.engine)
                    SettingRow {
                        label: qsTr("Recommend moves")
                        RubySwitch { checked: Preferences.advisor; Accessible.name: parent.parent.label; onToggled: Preferences.advisor = checked }
                    }
                    SettingRow {
                        label: qsTr("Engine")
                        note: qsTr("What finds the moves. Ruby Engine is Ruby's own.")
                        enabled: Preferences.advisor
                        opacity: enabled ? 1 : 0.45
                        RubyFilter {
                            value: Preferences.advisorEngine
                            options: [Advisor.RubyEngine, Advisor.Stockfish, Advisor.Maia].map(engine => ({ text: Advisor.traitsOf(engine).name, value: engine }))
                            onPicked: value => Preferences.advisorEngine = value
                        }
                    }
                    SettingRow {
                        label: qsTr("How the engine plays")
                        note: qsTr("Strength, style, openings and more, for each engine on its own.")
                        RubyButton { text: qsTr("Engine settings"); onClicked: root.engineRequested() }
                    }
                    SettingRow {
                        label: qsTr("Show them on the board")
                        enabled: Preferences.advisor
                        RubySwitch { checked: Preferences.advisorOnBoard; Accessible.name: parent.parent.label; onToggled: Preferences.advisorOnBoard = checked }
                    }
                    SettingRow {
                        label: qsTr("Compare several moves")
                        note: qsTr("Shows the best moves side by side, each with its own evaluation or likelihood (MultiPV).")
                        enabled: Preferences.advisor
                        RubySwitch { checked: Preferences.advisorSeveral; Accessible.name: parent.parent.label; onToggled: Preferences.advisorSeveral = checked }
                    }
                    SettingRow {
                        label: qsTr("Number of moves")
                        enabled: Preferences.advisor && Preferences.advisorSeveral
                        opacity: enabled ? 1 : 0.45
                        value: Preferences.advisorMoves
                        RubySlider {
                            from: 1; to: 5; stepSize: 1
                            value: Preferences.advisorMoves
                            Accessible.name: parent.parent.label
                            onMoved: Preferences.advisorMoves = value
                        }
                    }
                },

                SettingsGroup {
                    title: qsTr("Move explanations")
                    note: qsTr("The reason for a move in plain English, taken from the board and the engine's analysis. The moves themselves stay the same.")
                    SettingRow {
                        label: qsTr("Explain the moves")
                        note: qsTr("If no reason can be established, a move gets no explanation.")
                        enabled: Preferences.advisor
                        opacity: enabled ? 1 : 0.45
                        RubySwitch { checked: Preferences.explainMoves; Accessible.name: parent.parent.label; onToggled: Preferences.explainMoves = checked }
                    }
                    SettingRow {
                        label: qsTr("Show explanations in the overlay")
                        note: qsTr("Below the board, or above or beside it if there is no room.")
                        enabled: Preferences.advisor && Preferences.explainMoves && Preferences.advisorOnBoard
                        opacity: enabled ? 1 : 0.45
                        RubySwitch { checked: Preferences.explainOnBoard; Accessible.name: parent.parent.label; onToggled: Preferences.explainOnBoard = checked }
                    }
                    SettingRow {
                        label: qsTr("Explanation detail")
                        note: [qsTr("The main reason in a few words."), qsTr("The main reasons with the squares and pieces involved."),
                               qsTr("Adds the background, the best reply and how the other moves compare.")][Preferences.explanationDetail]
                        enabled: Preferences.advisor && Preferences.explainMoves
                        opacity: enabled ? 1 : 0.45
                        RubyFilter {
                            value: Preferences.explanationDetail
                            options: [
                                { text: qsTr("Brief"), value: Advisor.Detail.Brief },
                                { text: qsTr("Standard"), value: Advisor.Detail.Standard },
                                { text: qsTr("Detailed"), value: Advisor.Detail.Detailed }
                            ]
                            onPicked: value => Preferences.explanationDetail = value
                        }
                    }
                }
            ]
            second: [
                SettingsGroup {
                    title: qsTr("Screen capture")
                    SettingRow {
                        label: qsTr("Display")
                        RubySelect {
                            width: Math.max(260, parent.controlWidth)
                            model: Session.displays
                            currentIndex: Math.max(0, Session.displays.findIndex(d => d.value === Preferences.display))
                            Accessible.name: parent.parent.label
                            onActivated: Preferences.display = currentValue
                        }
                    }
                    SettingRow {
                        label: qsTr("Update limit")
                        note: qsTr("Lower limits use less processor time.")
                        value: qsTr("%1 per second").arg(Preferences.updateRate)
                        RubySlider {
                            from: 5; to: 60; stepSize: 5
                            value: Preferences.updateRate
                            Accessible.name: parent.parent.label
                            onMoved: Preferences.updateRate = value
                        }
                    }
                },

                SettingsGroup {
                    title: qsTr("Detection")
                    SettingRow {
                        label: qsTr("Accept a board from")
                        note: qsTr("Raise this if Ruby reports boards that are not there.")
                        value: qsTr("%1%").arg(Math.round(Preferences.matchThreshold * 100))
                        RubySlider {
                            from: 0.7; to: 0.95; stepSize: 0.01
                            value: Preferences.matchThreshold
                            Accessible.name: parent.parent.label
                            onMoved: Preferences.matchThreshold = value
                        }
                    }
                    SettingRow {
                        label: qsTr("Flag squares below")
                        note: qsTr("Squares read with less confidence are outlined for checking.")
                        value: qsTr("%1%").arg(Math.round(Preferences.reviewBelow * 100))
                        RubySlider {
                            from: 0.75; to: 0.99; stepSize: 0.01
                            value: Preferences.reviewBelow
                            Accessible.name: parent.parent.label
                            onMoved: Preferences.reviewBelow = value
                        }
                    }
                    SettingRow {
                        label: qsTr("Side at the bottom")
                        RubyFilter {
                            value: Preferences.orientation
                            options: [
                                { text: qsTr("Detect"), value: Session.Automatic },
                                { text: qsTr("White"), value: Session.WhiteBelow },
                                { text: qsTr("Black"), value: Session.BlackBelow }
                            ]
                            onPicked: value => Preferences.orientation = value
                        }
                    }
                    SettingRow {
                        label: qsTr("Look for new boards every")
                        note: qsTr("Boards already found are followed on every update.")
                        value: qsTr("%1 s").arg((Preferences.rescanInterval / 1000).toFixed(1))
                        RubySlider {
                            from: 500; to: 5000; stepSize: 500
                            value: Preferences.rescanInterval
                            Accessible.name: parent.parent.label
                            onMoved: Preferences.rescanInterval = value
                        }
                    }
                },

                SettingsGroup {
                    title: qsTr("Performance")
                    SettingRow {
                        label: qsTr("Give other apps priority")
                        note: qsTr("Detection slows down when the processor is busy.")
                        RubySwitch { checked: Preferences.yieldToOthers; Accessible.name: parent.parent.label; onToggled: Preferences.yieldToOthers = checked }
                    }
                },

                SettingsGroup {
                    title: qsTr("Overlay")
                    note: qsTr("Marks detected boards on your display. Clicks pass through it.")
                    SettingRow {
                        label: qsTr("Show the overlay")
                        RubySwitch { checked: Preferences.overlay; Accessible.name: parent.parent.label; onToggled: Preferences.overlay = checked }
                    }
                    SettingRow {
                        label: qsTr("Outline")
                        enabled: Preferences.overlay
                        opacity: enabled ? 1 : 0.45
                        RubyFilter {
                            value: Preferences.overlayStyle
                            options: [{ text: qsTr("Corners"), value: 0 }, { text: qsTr("Full frame"), value: 1 }]
                            onPicked: value => Preferences.overlayStyle = value
                        }
                    }
                    SettingRow {
                        label: qsTr("Show board number and match")
                        enabled: Preferences.overlay
                        RubySwitch { checked: Preferences.overlayTag; Accessible.name: parent.parent.label; onToggled: Preferences.overlayTag = checked }
                    }
                    SettingRow {
                        label: qsTr("Mark the pieces")
                        note: qsTr("White's pieces are outlined in blue, Black's in amber.")
                        enabled: Preferences.overlay
                        RubySwitch { checked: Preferences.overlayPieces; Accessible.name: parent.parent.label; onToggled: Preferences.overlayPieces = checked }
                    }
                    SettingRow {
                        label: qsTr("Hide opponent's pieces")
                        note: qsTr("Marks your own pieces only. Yours are the ones at the bottom of the board.")
                        enabled: Preferences.overlay && Preferences.overlayPieces
                        RubySwitch { checked: Preferences.overlayHideOpponent; Accessible.name: parent.parent.label; onToggled: Preferences.overlayHideOpponent = checked }
                    }
                    SettingRow {
                        label: qsTr("Opacity")
                        enabled: Preferences.overlay
                        opacity: enabled ? 1 : 0.45
                        value: qsTr("%1%").arg(Math.round(Preferences.overlayOpacity * 100))
                        RubySlider {
                            from: 0.3; to: 1; stepSize: 0.05
                            value: Preferences.overlayOpacity
                            Accessible.name: parent.parent.label
                            onMoved: Preferences.overlayOpacity = value
                        }
                    }
                    SettingRow {
                        label: qsTr("Streamer Mode")
                        note: shield.supported ? qsTr("Keeps the overlay out of screenshots, recordings and screen sharing. Cameras, capture cards and mirrored displays still show it.")
                                               : qsTr("Needs Windows 10, version 2004 or later.")
                        enabled: shield.supported
                        RubySwitch { checked: Preferences.streamerMode; Accessible.name: parent.parent.label; onToggled: Preferences.streamerMode = checked }
                        CaptureShield { id: shield }
                    }
                }
            ]
        }
    }
}
