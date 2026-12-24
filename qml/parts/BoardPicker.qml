import QtQuick

RubyFilter {
    visible: Session.boards.length > 1
    value: Session.currentBoard
    options: Session.boards.map((board, index) => ({ text: qsTr("Board %1").arg(board.id), value: index }))
    onPicked: index => Session.currentBoard = index
}
