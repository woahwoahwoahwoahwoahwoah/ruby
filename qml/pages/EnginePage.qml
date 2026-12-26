import QtQuick
import QtQuick.Controls.Basic

Flickable {
    id: root

    readonly property int engine: Preferences.advisorEngine
    readonly property bool stockfish: engine === Advisor.Stockfish
    readonly property bool maia: engine === Advisor.Maia
    readonly property var traits: Advisor.traitsOf(engine)
    readonly property EngineSettings play: Engines.current
    readonly property bool rated: play.rating > 0
    readonly property string reach: play.floating ? qsTr("For all moves that Floating Depth / Elo leaves open.") : ""
    signal strengthOpened
    signal instantOpened

    contentWidth: width
    contentHeight: groups.height + 2 * Theme.gutter
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    ScrollBar.vertical: RubyScrollBar {}

    component Toggle: RubySwitch {
        Accessible.name: parent.parent.label
    }
    component Amount: RubySlider {
        Accessible.name: parent.parent.label
    }

    Column {
        id: groups
        x: Theme.gutter
        y: Theme.gutter - 4
        width: root.width - 2 * Theme.gutter

        Item {
            width: parent.width
            height: 50
            Words { role: Words.Title; text: qsTr("Engine") }
            RubyButton {
                anchors.right: parent.right
                kind: RubyButton.Destructive
                text: qsTr("Restore defaults")
                onClicked: Engines.restoreDefaults(root.play)
                RubyToolTip { visible: parent.hovered; text: qsTr("Resets the settings of %1 only").arg(root.traits.name) }
            }
        }
        EnginePicker {
            width: parent.width
            value: root.engine
            onPicked: value => Preferences.advisorEngine = value
        }
        Words {
            width: parent.width
            topPadding: 8
            bottomPadding: 18
            role: Words.Meta
            text: qsTr("Each engine keeps settings of its own.")
        }

        SettingsColumns {
            width: parent.width
            first: [
                ConfigGroup {
                    engine: root.engine
                    engineName: root.traits.name
                    settings: root.play
                },

                SettingsGroup {
                    title: qsTr("Playing strength")
                    note: root.maia ? qsTr("Lichess blitz ratings. Maia-3 has learned how people of each rating play.")
                        : root.stockfish ? qsTr("Stockfish's own rating scale. Below the maximum it calculates less and picks weaker moves now and then.")
                                         : qsTr("Measured in games against Stockfish's levels. Below the maximum the engine calculates less and misjudges moves now and then.")
                    SettingRow {
                        label: qsTr("Play like")
                        note: root.reach
                        RubyFilter {
                            value: root.play.rating
                            options: [1200, 1800, 2500, 3000].filter(rating => rating <= root.traits.highestRating)
                                         .map(rating => ({ text: String(rating), value: rating })).concat({ text: qsTr("Maximum"), value: 0 })
                            onPicked: value => root.play.rating = value
                        }
                    }
                    SettingRow {
                        label: qsTr("Exact rating")
                        note: qsTr("From %1 to %2").arg(root.traits.lowestRating).arg(root.traits.highestRating)
                        Row {
                            spacing: 14
                            RubyField {
                                width: 76
                                stored: root.rated ? String(root.play.rating) : ""
                                placeholderText: qsTr("Maximum")
                                horizontalAlignment: Text.AlignHCenter
                                leftPadding: 4
                                rightPadding: 4
                                validator: RegularExpressionValidator { regularExpression: /\d{0,4}/ }
                                Accessible.name: qsTr("Exact rating")
                                onEditingFinished: {
                                    const rating = parseInt(text)
                                    if (rating > 0)
                                        root.play.rating = Math.max(root.traits.lowestRating, Math.min(root.traits.highestRating, rating))
                                    show()
                                }
                            }
                            RubySlider {
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.parent.controlWidth
                                stepSize: 50
                                from: root.traits.lowestRating
                                to: Math.floor(root.traits.highestRating / stepSize) * stepSize + (root.traits.evaluates ? stepSize : 0)
                                value: root.rated ? Math.max(from, Math.min(to, root.play.rating)) : to
                                Accessible.name: qsTr("Exact rating")
                                onMoved: root.play.rating = value < to ? value : 0
                            }
                        }
                    }
                    SettingRow {
                        visible: root.stockfish
                        label: qsTr("Skill level")
                        note: root.rated ? qsTr("The rating above takes its place. It applies again at the maximum.")
                                         : qsTr("Stockfish's own setting. Below 20 it recommends weaker moves on purpose.")
                        enabled: !root.rated
                        opacity: enabled ? 1 : 0.45
                        value: root.play.skill < 20 ? root.play.skill : qsTr("20, full strength")
                        Amount {
                            from: 0; to: 20; stepSize: 1
                            value: root.play.skill
                            onMoved: root.play.skill = value
                        }
                    }
                    SettingRow {
                        label: qsTr("Floating Depth / Elo")
                        note: root.play.floating ? qsTr("%1.").arg(Effects.strength(Advisor.applied)) : qsTr("Another strength for each part of a game.")
                        Row {
                            spacing: 14
                            RubySwitch {
                                anchors.verticalCenter: parent.verticalCenter
                                checked: root.play.floating
                                Accessible.name: qsTr("Floating Depth / Elo")
                                onToggled: {
                                    root.play.floating = checked
                                    if (checked)
                                        root.strengthOpened()
                                }
                            }
                            RubyButton { text: qsTr("Set up"); onClicked: root.strengthOpened() }
                        }
                    }
                },

                StyleGroup {
                    engine: root.engine
                    engineName: root.traits.name
                    settings: root.play
                },
                HumanizationGroup {
                    engine: root.engine
                    settings: root.play
                },
                InstantGroup {
                    engine: root.engine
                    settings: root.play
                    onOpened: root.instantOpened()
                },
                VariationGroup { settings: root.play }
            ]
            second: [
                TimingGroup {
                    engineName: root.traits.name
                    settings: root.play
                },

                SettingsGroup {
                    title: qsTr("Openings")
                    SettingRow {
                        label: qsTr("Vary the opening")
                        note: root.maia ? qsTr("Maia-3 then plays openings as often as people do instead of always the most popular one.")
                                        : qsTr("Takes moves from Ruby's opening book, not always the same ones.")
                        Toggle { checked: root.play.varied; onToggled: root.play.varied = checked }
                    }
                    SettingRow {
                        label: qsTr("Variety")
                        note: root.maia ? qsTr("At 100% as varied as people play.") : qsTr("A little keeps to the main lines, 100% uses all the book knows.")
                        enabled: root.play.varied
                        opacity: enabled ? 1 : 0.45
                        value: qsTr("%1%").arg(root.play.variety)
                        Amount {
                            from: 10; to: 100; stepSize: 10
                            value: root.play.variety
                            onMoved: root.play.variety = value
                        }
                    }
                },

                SettingsGroup {
                    title: qsTr("Choosing moves")
                    note: qsTr("These only decide between moves that are nearly as good. A clearly better move is always preferred.")
                    SettingRow {
                        label: qsTr("Explainable moves")
                        note: qsTr("Prefers natural moves: developing, castling, taking back.")
                        Toggle { checked: root.play.explainable; onToggled: root.play.explainable = checked }
                    }
                    SettingRow {
                        label: qsTr("Prefer simple wins")
                        note: qsTr("When clearly ahead, trades and safe moves come before complicated ones.")
                        Toggle { checked: root.play.simpleWins; onToggled: root.play.simpleWins = checked }
                    }
                },

                SettingsGroup {
                    visible: !root.maia
                    title: qsTr("Calculation")
                    SettingRow {
                        label: qsTr("Tactical vision")
                        note: root.stockfish && root.rated ? qsTr("How many moves ahead captures, checks and sacrifices are noticed. A low rating already sees only a few.")
                                                           : qsTr("How many moves ahead captures, checks and sacrifices are noticed. The search itself goes on as deep as before.")
                        value: root.play.vision > 0 ? qsTr("%n moves", "", root.play.vision) : qsTr("No limit")
                        Amount {
                            from: 1; to: root.traits.farthestVision + 1; stepSize: 1
                            value: root.play.vision > 0 ? Math.min(to, root.play.vision) : to
                            onMoved: root.play.vision = value < to ? value : 0
                        }
                    }
                    SettingRow {
                        label: qsTr("Time per position")
                        note: qsTr("%1 then rests until the position changes.").arg(root.traits.name)
                        value: root.play.seconds > 0 ? qsTr("%1 s").arg(root.play.seconds) : qsTr("No limit")
                        Amount {
                            readonly property var steps: [1, 2, 3, 5, 10, 15, 20, 30, 60, 0]
                            from: 0; to: steps.length - 1; stepSize: 1
                            value: steps.indexOf(root.play.seconds)
                            onMoved: root.play.seconds = steps[value]
                        }
                    }
                    SettingRow {
                        label: qsTr("Depth limit")
                        note: root.reach
                        value: root.play.depth > 0 ? root.play.depth : qsTr("None")
                        Amount {
                            from: 0; to: 40; stepSize: 1
                            value: root.play.depth
                            onMoved: root.play.depth = value
                        }
                    }
                    SettingRow {
                        label: qsTr("Processor threads")
                        note: qsTr("More threads search faster but slow down detection and other apps.")
                        value: root.play.threads > 0 ? qsTr("%1 of %2").arg(root.play.threads).arg(Advisor.processors)
                                                     : qsTr("Automatic, %1").arg(Advisor.usualThreads)
                        Amount {
                            from: 0; to: Advisor.processors; stepSize: 1
                            value: root.play.threads
                            onMoved: root.play.threads = value
                        }
                    }
                    SettingRow {
                        label: qsTr("Memory for positions")
                        note: qsTr("The hash table, where %1 keeps positions it has already looked at.").arg(root.traits.name)
                        value: root.play.hash > 0 ? qsTr("%1 MB").arg(root.play.hash) : qsTr("Automatic, %1 MB").arg(Advisor.usualHash)
                        Amount {
                            readonly property var steps: [0, 16, 32, 64, 128, 256, 512, 1024]
                            from: 0; to: steps.length - 1; stepSize: 1
                            value: steps.indexOf(root.play.hash)
                            onMoved: root.play.hash = steps[value]
                        }
                    }
                },

                SettingsGroup {
                    visible: root.maia
                    title: qsTr("Maia-3 model")
                    note: qsTr("Maia-3 answers from one look at the board, so there is no time or tactical vision to set. In place of a depth, Floating Depth / Elo can let it look ahead.")
                    SettingRow {
                        label: qsTr("Model")
                        note: Advisor.model !== "" ? qsTr("In use: %1").arg(Advisor.model) : qsTr("Not loaded")
                        RubySelect {
                            width: Math.max(260, parent.controlWidth)
                            model: [
                                { text: qsTr("5M, the quickest"), value: "5M" },
                                { text: qsTr("23M, recommended"), value: "23M" },
                                { text: qsTr("79M, closest to people"), value: "79M" }
                            ]
                            currentIndex: model.findIndex(entry => entry.value === root.play.model)
                            Accessible.name: parent.parent.label
                            onActivated: root.play.model = currentValue
                        }
                    }
                    SettingRow {
                        label: qsTr("Opponent's rating")
                        note: qsTr("People play differently against stronger and weaker opponents, and so does Maia-3.")
                        value: root.play.opponent > 0 ? root.play.opponent : qsTr("Same as its own")
                        Amount {
                            from: 550; to: 2600; stepSize: 50
                            value: root.play.opponent > 0 ? root.play.opponent : from
                            onMoved: root.play.opponent = value > from ? value : 0
                        }
                    }
                    MoreSettings {
                        SettingRow {
                            label: qsTr("Randomness")
                            note: qsTr("The temperature. At 0 the likeliest move is always played, at 1 every move as often as people play it.")
                            value: root.play.temperature.toFixed(1)
                            Amount {
                                from: 0; to: 1.5; stepSize: 0.1
                                value: root.play.temperature
                                onMoved: root.play.temperature = Math.round(value * 10) / 10
                            }
                        }
                        SettingRow {
                            readonly property bool applies: root.play.temperature > 0 || root.play.varied
                            label: qsTr("Leave out unlikely moves")
                            note: applies ? qsTr("Draws only from the likeliest moves that together reach this share (top-p).")
                                          : qsTr("Has no effect while no moves are drawn. Raise the randomness or vary the opening first.")
                            enabled: applies
                            opacity: enabled ? 1 : 0.45
                            value: root.play.topShare < 1 ? qsTr("%1%").arg(Math.round(root.play.topShare * 100)) : qsTr("All moves")
                            Amount {
                                from: 0.5; to: 1; stepSize: 0.05
                                value: root.play.topShare
                                onMoved: root.play.topShare = Math.round(value * 100) / 100
                            }
                        }
                        SettingRow {
                            label: qsTr("Look at the last moves")
                            note: qsTr("Maia-3 predicts people better when it sees how the position came about.")
                            Toggle { checked: root.play.history; onToggled: root.play.history = checked }
                        }
                        SettingRow {
                            label: qsTr("Calculate on")
                            note: qsTr("Automatic uses a graphics card with memory of its own, otherwise the processor.")
                            RubyFilter {
                                readonly property var names: ["Auto", "CPU", "GPU"]
                                value: names.indexOf(root.play.device)
                                options: [{ text: qsTr("Automatic"), value: 0 }, { text: qsTr("Processor"), value: 1 }, { text: qsTr("Graphics"), value: 2 }]
                                onPicked: value => root.play.device = names[value]
                            }
                        }
                        SettingRow {
                            label: qsTr("Processor threads")
                            value: root.play.threads > 0 ? qsTr("%1 of %2").arg(root.play.threads).arg(Advisor.processors)
                                                         : qsTr("Automatic, %1").arg(Advisor.usualThreads)
                            Amount {
                                from: 0; to: Advisor.processors; stepSize: 1
                                value: root.play.threads
                                onMoved: root.play.threads = value
                            }
                        }
                    }
                },

                SettingsGroup {
                    visible: root.traits.source.toString() !== ""
                    title: qsTr("About %1").arg(root.traits.name)
                    SettingRow {
                        label: root.maia ? qsTr("Models by the University of Toronto") : qsTr("A free program by the Stockfish developers")
                        note: root.maia ? qsTr("The published models of the CSSLab, unchanged. They and the program that plays with them are under the GNU Affero General Public License, version 3.")
                                        : qsTr("Included unchanged under the GNU General Public License, version 3.")
                        Row {
                            spacing: 16
                            RubyButton { kind: RubyButton.Quiet; text: qsTr("License"); onClicked: Qt.openUrlExternally(root.traits.license) }
                            RubyButton { kind: RubyButton.Quiet; text: qsTr("Source code"); onClicked: Qt.openUrlExternally(root.traits.source) }
                        }
                    }
                }
            ]
        }
    }
}
