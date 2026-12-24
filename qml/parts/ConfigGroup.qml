import QtCore
import QtQuick
import QtQuick.Dialogs

// Saves, loads and passes on the settings of one engine.
SettingsGroup {
    id: root

    required property int engine
    required property string engineName
    required property EngineSettings settings

    property var saved: []
    readonly property string name: field.text.trim()
    readonly property bool taken: saved.some(known => known.toLowerCase() === name.toLowerCase())

    function refresh() {
        saved = ConfigStore.saved(engine)
    }
    function use(values, name) {
        if (values === undefined)
            return
        Engines.apply(settings, values)
        field.text = name
    }
    function save() {
        if (ConfigStore.save(engine, name, settings.values()))
            list.show(name)
    }

    title: qsTr("Configurations")
    note: qsTr("All the settings on this page as a JSON file. It works for %1 only.").arg(engineName)
    onEngineChanged: {
        field.clear()
        refresh()
    }
    Component.onCompleted: refresh()

    Connections {
        target: ConfigStore
        function onSavedChanged() { root.refresh() }
    }

    SettingRow {
        label: qsTr("Save the current settings")
        note: root.name !== "" && !ConfigStore.allows(root.name) ? qsTr("A name cannot contain \\ / : * ? \" < > | or end in a dot.") : ""
        Row {
            spacing: 10
            RubyField {
                id: field
                width: 200
                maximumLength: 60
                placeholderText: qsTr("Name")
                Accessible.name: qsTr("Name of the configuration")
                onAccepted: if (saveButton.enabled) root.save()
            }
            RubyButton {
                id: saveButton
                width: 100
                enabled: ConfigStore.allows(root.name)
                text: root.taken ? qsTr("Overwrite") : qsTr("Save")
                onClicked: root.save()
            }
        }
    }
    SettingRow {
        visible: root.saved.length > 0
        label: qsTr("Saved configurations")
        Row {
            spacing: 10
            RubySelect {
                id: list

                property string chosen

                function show(name) {
                    chosen = name
                    currentIndex = Math.max(0, model.findIndex(entry => entry.value.toLowerCase() === name.toLowerCase()))
                }

                width: 200
                model: root.saved.map(name => ({ text: name, value: name }))
                Accessible.name: qsTr("Saved configurations")
                // A new list starts at its first entry.
                onModelChanged: show(chosen)
                onActivated: chosen = currentValue
            }
            RubyButton {
                width: 100
                text: qsTr("Load")
                onClicked: root.use(ConfigStore.load(root.engine, list.currentText), list.currentText)
                RubyToolTip { visible: parent.hovered; text: qsTr("Replaces the current settings of %1").arg(root.engineName) }
            }
            RubyButton {
                kind: RubyButton.Destructive
                text: qsTr("Remove")
                onClicked: ConfigStore.remove(root.engine, list.currentText)
            }
        }
    }
    SettingRow {
        label: qsTr("JSON file")
        note: qsTr("To keep a copy elsewhere, or to pass it on.")
        Row {
            spacing: 10
            RubyButton { width: 100; text: qsTr("Import"); onClicked: importer.open() }
            RubyButton { width: 100; text: qsTr("Export"); onClicked: exporter.offer() }
        }
    }

    FileDialog {
        id: importer
        title: qsTr("Import a configuration for %1").arg(root.engineName)
        nameFilters: [qsTr("Configurations (*.json)")]
        onAccepted: root.use(ConfigStore.importFrom(root.engine, selectedFile), ConfigStore.nameOf(selectedFile))
    }
    FileDialog {
        id: exporter

        function offer() {
            const name = saveButton.enabled ? root.name : root.engineName
            selectedFile = StandardPaths.writableLocation(StandardPaths.DocumentsLocation) + "/" + encodeURIComponent(name) + ".json"
            open()
        }

        title: qsTr("Export the configuration of %1").arg(root.engineName)
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [qsTr("Configurations (*.json)")]
        onAccepted: ConfigStore.exportTo(root.engine, selectedFile, root.settings.values())
    }
}
