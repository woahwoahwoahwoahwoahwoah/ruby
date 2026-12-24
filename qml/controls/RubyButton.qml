import QtQuick
import QtQuick.Controls.Basic

Button {
    id: root

    enum Kind { Primary, Secondary, Destructive, Quiet }

    property int kind: RubyButton.Secondary
    readonly property color face: {
        switch (kind) {
        case RubyButton.Primary: return down ? Theme.rubyDeep : hovered ? Theme.rubyLit : Theme.ruby
        case RubyButton.Destructive: return down ? "#3A1A17" : hovered ? "#2C1614" : "transparent"
        case RubyButton.Quiet: return "transparent"
        }
        return down ? Theme.pressed : hovered ? Theme.raised : Theme.graphite
    }

    implicitHeight: kind === RubyButton.Quiet ? 24 : Theme.controlHeight
    leftPadding: kind === RubyButton.Quiet ? 0 : 16
    rightPadding: leftPadding
    topPadding: 0
    bottomPadding: 0
    opacity: enabled ? 1 : 0.4
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    contentItem: Text {
        text: root.text
        color: root.kind === RubyButton.Primary ? "#FFFFFF"
             : root.kind === RubyButton.Destructive ? Theme.fault
             : root.kind === RubyButton.Quiet && !root.hovered && !root.visualFocus ? Theme.textMuted : Theme.text
        font.pixelSize: Theme.bodySize
        font.weight: root.kind === RubyButton.Primary ? Font.DemiBold : Font.Normal
        font.underline: root.kind === RubyButton.Quiet && root.visualFocus
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        transform: Translate {
            y: root.down ? 1 : 0
            Behavior on y { NumberAnimation { duration: Theme.quick / 2 } }
        }
    }

    background: Facet {
        visible: root.kind !== RubyButton.Quiet
        topLeft: root.kind === RubyButton.Primary ? Theme.cut : 0
        bottomRight: Theme.cut
        color: root.face
        line: root.visualFocus ? Theme.text
            : root.kind === RubyButton.Primary ? "transparent"
            : root.kind === RubyButton.Destructive ? "#5E302A" : Theme.edge
        Behavior on color { ColorAnimation { duration: Theme.quick } }
    }
}
