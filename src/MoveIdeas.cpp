#include "MoveIdeas.h"
#include "chess/notation.hpp"
#include <QCoreApplication>
#include <algorithm>

using namespace ruby;
using namespace Qt::StringLiterals;

namespace {
struct Words {
    Q_DECLARE_TR_FUNCTIONS(MoveIdeas)
};

QString counted(PieceType piece, int count)
{
    if (count == 1)
        return piece == Queen ? Words::tr("the queen") : Words::tr("a %1").arg(wordFor(piece));
    return (count == 2 ? Words::tr("two %1") : count == 3 ? Words::tr("three %1") : Words::tr("several %1")).arg(plural(piece));
}
}

QString wordFor(PieceType piece)
{
    switch (piece) {
    case Pawn: return Words::tr("pawn");
    case Knight: return Words::tr("knight");
    case Bishop: return Words::tr("bishop");
    case Rook: return Words::tr("rook");
    case Queen: return Words::tr("queen");
    case King: return Words::tr("king");
    default: return {};
    }
}

QString plural(PieceType piece)
{
    switch (piece) {
    case Pawn: return Words::tr("pawns");
    case Knight: return Words::tr("knights");
    case Bishop: return Words::tr("bishops");
    case Rook: return Words::tr("rooks");
    case Queen: return Words::tr("queens");
    default: return {};
    }
}

QString wordFor(Color side)
{
    return side == White ? Words::tr("White") : Words::tr("Black");
}

QString wordFor(Square square)
{
    return QString::fromStdString(to_string(square));
}

QString fileOf(Square square)
{
    return Words::tr("%1-file").arg(QChar(u'a' + file_of(square)));
}

QString pieceOn(const Position& position, Square square)
{
    return Words::tr("%1 on %2").arg(wordFor(type_of(position.piece_on(square))), wordFor(square));
}

QString namesOf(const Position& position, Bitboard squares)
{
    QStringList names;
    for (int type = King; type >= Pawn; --type)
        if (const int count = popcount(squares & position.pieces(PieceType(type))))
            names << (count == 1 ? Words::tr("the %1").arg(wordFor(PieceType(type))) : counted(PieceType(type), count));
    return listOf(names);
}

QString placesOf(const Position& position, Bitboard squares)
{
    QStringList places;
    for (int type = King; type >= Pawn; --type)
        for (Bitboard same = squares & position.pieces(PieceType(type)); same;)
            places << Words::tr("the %1").arg(pieceOn(position, pop_lsb(same)));
    return listOf(places);
}

QString notation(const Position& position, Move move)
{
    QString text = QString::fromStdString(to_san(position, move));
    while (text.endsWith(u'#') || text.endsWith(u'+'))
        text.chop(1);
    return text;
}

QString listOf(const QStringList& items)
{
    if (items.size() < 2)
        return items.value(0);
    return Words::tr("%1 and %2").arg(items.first(items.size() - 1).join(u", "_s), items.last());
}

QString spoilsOf(const PieceCounts& pieces)
{
    PieceCounts net = pieces;
    for (const auto [more, less] : {std::pair(Knight, Bishop), std::pair(Bishop, Knight)}) {
        const int swapped = std::clamp(-net[less], 0, std::max(net[more], 0));
        net[more] -= swapped;
        net[less] += swapped;
    }
    QStringList won, lost;
    const PieceType minor = net[Knight] < 0 ? Knight : Bishop;
    if (net[Rook] > 0 && net[minor] < 0) {
        --net[Rook];
        ++net[minor];
        won << Words::tr("the exchange");
    }
    for (int type = Queen; type >= Pawn; --type) {
        if (net[type] > 0)
            won << counted(PieceType(type), net[type]);
        else if (net[type] < 0)
            lost << counted(PieceType(type), -net[type]);
    }
    if (won.isEmpty())
        return Words::tr("material");
    return lost.isEmpty() ? listOf(won) : Words::tr("%1 for %2").arg(listOf(won), listOf(lost));
}
