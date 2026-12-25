import QtQuick

SettingsGroup {
    id: root

    required property string engineName
    required property EngineSettings settings

    readonly property bool recommended: settings.automaticDelay && settings.pace === Advisor.Pace.Natural
                                        && settings.shortestDelay === 1 && settings.longestDelay === 30

    function restore() {
        settings.automaticDelay = true
        settings.pace = Advisor.Pace.Natural
        settings.shortestDelay = 1
        settings.longestDelay = 30
    }
    function seconds(value) {
        return qsTr("%1 s").arg(value.toLocaleString(Qt.locale(), "f", value % 1 === 0 ? 0 : 1))
    }

    title: qsTr("Move timing")
    note: qsTr("Only for show. %1 starts at once, calculates as always and is told nothing of it.").arg(engineName)

    SettingRow {
        label: qsTr("Count down for each move")
        note: qsTr("Begins as soon as a position comes up.")
        RubySwitch {
            checked: root.settings.countdown
            Accessible.name: parent.parent.label
            onToggled: root.settings.countdown = checked
        }
    }
    Column {
        width: parent.width
        enabled: root.settings.countdown
        opacity: enabled ? 1 : 0.45

        SettingRow {
            label: qsTr("Display")
            note: root.settings.countdownDisplay === Advisor.Display.Immediate
                      ? qsTr("Moves are visible at once, each with a small countdown of its own beside it.")
                      : qsTr("Moves stay hidden until the countdown ends. You can skip it on the Advisor page at any time.")
            RubyFilter {
                value: root.settings.countdownDisplay
                options: [{ text: qsTr("Delayed"), value: Advisor.Display.Delayed }, { text: qsTr("Immediate"), value: Advisor.Display.Immediate }]
                onPicked: value => root.settings.countdownDisplay = value
            }
        }
        SettingRow {
            label: qsTr("Recommended move delay")
            note: qsTr("Suits %1 with its rating, its humanization and the time it really needs.").arg(root.engineName)
            value: root.seconds(Advisor.recommendedDelay)
            RubyButton {
                enabled: !root.recommended
                text: qsTr("Restore")
                onClicked: root.restore()
                RubyToolTip { visible: parent.hovered; text: qsTr("Automatic, at a natural pace, from 1 to 30 seconds") }
            }
        }
        SettingRow {
            label: qsTr("Length")
            note: root.settings.automaticDelay ? qsTr("Longer where there is more to think about, shorter where the move suggests itself.")
                : root.settings.humanization !== Advisor.Humanness.Off ? qsTr("About the same for every move. The humanization varies it a little.")
                                                                       : qsTr("The same for every move.")
            RubyFilter {
                value: root.settings.automaticDelay ? 1 : 0
                options: [{ text: qsTr("Automatic"), value: 1 }, { text: qsTr("Manual"), value: 0 }]
                onPicked: value => root.settings.automaticDelay = value === 1
            }
        }
        SettingRow {
            visible: root.settings.automaticDelay
            label: qsTr("Pace")
            note: qsTr("Now about %1 a move.").arg(root.seconds(Advisor.usualDelay))
            RubyFilter {
                value: root.settings.pace
                options: [{ text: qsTr("Instant"), value: Advisor.Pace.Instant }, { text: qsTr("Fast"), value: Advisor.Pace.Fast },
                          { text: qsTr("Natural"), value: Advisor.Pace.Natural }, { text: qsTr("Deliberate"), value: Advisor.Pace.Deliberate },
                          { text: qsTr("Slow"), value: Advisor.Pace.Slow }]
                onPicked: value => root.settings.pace = value
            }
        }
        SettingRow {
            visible: !root.settings.automaticDelay
            label: qsTr("Seconds")
            value: root.seconds(root.settings.delay)
            RubySlider {
                from: 1; to: 60; stepSize: 1
                value: root.settings.delay
                Accessible.name: parent.parent.label
                onMoved: {
                    root.settings.delay = value
                    root.settings.shortestDelay = Math.min(root.settings.shortestDelay, value)
                    root.settings.longestDelay = Math.max(root.settings.longestDelay, value)
                }
            }
        }
        MoreSettings {
            text: qsTr("Limits: %1 to %2").arg(root.seconds(root.settings.shortestDelay)).arg(root.seconds(root.settings.longestDelay))

            SettingRow {
                label: qsTr("Shortest delay")
                value: root.seconds(root.settings.shortestDelay)
                RubySlider {
                    from: 0; to: 60; stepSize: 1
                    value: root.settings.shortestDelay
                    Accessible.name: parent.parent.label
                    onMoved: {
                        root.settings.shortestDelay = value
                        root.settings.longestDelay = Math.max(1, value, root.settings.longestDelay)
                        root.settings.delay = Math.max(value, root.settings.delay)
                    }
                }
            }
            SettingRow {
                label: qsTr("Longest delay")
                value: root.seconds(root.settings.longestDelay)
                RubySlider {
                    from: 1; to: 60; stepSize: 1
                    value: root.settings.longestDelay
                    Accessible.name: parent.parent.label
                    onMoved: {
                        root.settings.longestDelay = value
                        root.settings.shortestDelay = Math.min(value, root.settings.shortestDelay)
                        root.settings.delay = Math.min(value, root.settings.delay)
                    }
                }
            }
        }
    }
}
