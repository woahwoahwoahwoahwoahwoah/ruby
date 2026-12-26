import QtQuick

Words {
    property var advice: null
    readonly property string reason: advice?.explanation ?? ""
    readonly property bool tactical: advice?.tactical ?? false

    visible: reason !== ""
    wrapMode: Text.Wrap
    textFormat: Text.StyledText
    text: reason === "" ? "" : "<font color=\"%1\">%2</font>&nbsp; %3".arg(tactical ? Theme.rubyLit : Theme.caution)
                                   .arg(tactical ? qsTr("Tactical") : qsTr("Positional")).arg(reason)
}
