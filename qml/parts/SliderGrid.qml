import QtQuick

Column {
    id: root

    required property var entries
    required property var values
    property var idle: ({})
    property string note
    signal moved(string key, int value)

    property Item used: null

    width: parent ? parent.width : 0

    Grid {
        id: grid
        width: parent.width
        columns: Math.max(2, Math.floor((width + columnSpacing) / 340))
        columnSpacing: 30

        Repeater {
            model: root.entries

            Item {
                id: cell

                required property var modelData
                readonly property bool active: root.idle[modelData.key] === undefined
                readonly property string about: root.idle[modelData.key] ?? modelData.note
                readonly property bool inUse: pointer.hovered || slider.visualFocus

                width: Math.floor((grid.width - (grid.columns - 1) * grid.columnSpacing) / grid.columns)
                height: 48
                onInUseChanged: {
                    if (inUse)
                        root.used = cell
                    else if (root.used === cell)
                        root.used = null
                }

                HoverHandler { id: pointer }
                Words {
                    id: label
                    y: 5
                    anchors { left: parent.left; right: figure.left; rightMargin: 10 }
                    text: cell.modelData.text
                    color: cell.active ? Theme.text : Theme.textFaint
                }
                Figure {
                    id: figure
                    anchors { right: parent.right; baseline: label.baseline }
                    color: cell.active ? Theme.text : Theme.textFaint
                    text: {
                        const value = Math.round(slider.value)
                        if (cell.modelData.shown)
                            return cell.modelData.shown(value)
                        const sign = cell.modelData.least < 0 && value > 0 ? "+" : value < 0 ? "\u2212" : ""
                        return sign + Math.abs(value) + (cell.modelData.unit ?? "")
                    }
                }
                RubySlider {
                    id: slider
                    y: 23
                    width: parent.width
                    enabled: cell.active
                    opacity: enabled ? 1 : 0.4
                    from: cell.modelData.least
                    to: cell.modelData.most
                    stepSize: cell.modelData.step ?? 5
                    origin: Math.max(from, 0)
                    value: root.values[cell.modelData.key]
                    Accessible.name: cell.modelData.text
                    Accessible.description: cell.about
                    onMoved: root.moved(cell.modelData.key, value)
                }
            }
        }
    }
    Words {
        width: parent.width
        height: 38
        topPadding: 6
        role: Words.Meta
        color: root.used ? Theme.textMuted : Theme.textFaint
        text: root.used?.about ?? root.note
        wrapMode: Text.Wrap
    }
}
