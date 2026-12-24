import QtQuick

Text {
    enum Role { Body, Title, Section, Muted, Meta }

    property int role: Words.Body

    color: role === Words.Muted ? Theme.textMuted : role === Words.Meta ? Theme.textFaint : Theme.text
    elide: wrapMode === Text.NoWrap ? Text.ElideRight : Text.ElideNone
    lineHeight: wrapMode === Text.NoWrap ? 1 : 1.25
    font.family: role === Words.Title ? Theme.display : Application.font.family
    font.pixelSize: role === Words.Title ? Theme.titleSize : role === Words.Section ? Theme.sectionSize
                  : role === Words.Meta ? Theme.metaSize : Theme.bodySize
    font.weight: role === Words.Title || role === Words.Section ? Font.DemiBold : Font.Normal
}
