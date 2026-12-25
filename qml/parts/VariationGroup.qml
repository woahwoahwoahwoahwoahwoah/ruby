import QtQuick
import QtQuick.Controls.Basic

SettingsGroup {
    id: root

    required property EngineSettings settings

    readonly property bool active: settings.variation !== Advisor.Level.Off

    title: qsTr("Personality variation")
    note: qsTr("So that no two matches feel the same. The rating and all your settings stay as they are.")

    SettingRow {
        label: qsTr("Between matches")
        note: qsTr("Shifts the playstyle a little, or a neutral one if none is chosen.")
        RubyFilter {
            value: root.settings.variation
            options: [{ text: qsTr("Off"), value: Advisor.Level.Off }, { text: qsTr("Low"), value: Advisor.Level.Low },
                      { text: qsTr("Moderate"), value: Advisor.Level.Moderate }, { text: qsTr("High"), value: Advisor.Level.High },
                      { text: qsTr("Custom"), value: Advisor.Level.Custom }]
            onPicked: value => root.settings.variation = value
        }
    }
    SettingRow {
        visible: root.settings.variation === Advisor.Level.Custom
        label: qsTr("Amount")
        note: qsTr("Low is 30%, moderate 60%, high 100%.")
        value: qsTr("%1%").arg(root.settings.variationAmount)
        RubySlider {
            from: 5; to: 100; stepSize: 5
            value: root.settings.variationAmount
            Accessible.name: parent.parent.label
            onMoved: root.settings.variationAmount = value
        }
    }
    SettingRow {
        visible: root.active
        label: qsTr("Changes")
        RubySelect {
            model: [
                { text: qsTr("Every match"), value: 1 },
                { text: qsTr("Every 2 matches"), value: 2 },
                { text: qsTr("Every 3 matches"), value: 3 },
                { text: qsTr("Every 5 matches"), value: 5 },
                { text: qsTr("At random intervals"), value: 0 }
            ]
            currentIndex: model.findIndex(entry => entry.value === root.settings.variationEvery)
            Accessible.name: parent.parent.label
            onActivated: root.settings.variationEvery = currentValue
        }
    }
    SettingRow {
        visible: root.active
        label: qsTr("Seed")
        note: qsTr("The same number brings the same personalities in the same order.")
        Row {
            spacing: 10
            RubyField {
                function show() { text = Qt.binding(() => String(root.settings.seed)) }

                width: 110
                horizontalAlignment: Text.AlignHCenter
                validator: RegularExpressionValidator { regularExpression: /\d{0,6}/ }
                Accessible.name: qsTr("Seed")
                Component.onCompleted: show()
                onEditingFinished: {
                    const seed = parseInt(text)
                    if (seed > 0 && seed !== root.settings.seed)
                        root.settings.useSeed(seed)
                    show()
                }
            }
            RubyButton {
                width: 100
                text: qsTr("New")
                onClicked: root.settings.useSeed(root.settings.anySeed())
                RubyToolTip { visible: parent.hovered; text: qsTr("Draws another number and with it other personalities") }
            }
        }
    }
    SettingRow {
        visible: root.active
        label: qsTr("In this match")
        note: Advisor.moods.length > 0 ? qsTr("Compared with your settings.") : ""
        Words {
            role: Words.Muted
            text: Advisor.moods.length > 0 ? Advisor.moods.join(", ") : qsTr("Close to your settings")
        }
    }
}
