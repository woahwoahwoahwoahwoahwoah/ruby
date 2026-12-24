#include "Chess.h"
#include <QCoreApplication>
#include <QStringList>
#include <algorithm>
#include <cstdlib>
#include <utility>

using namespace Qt::StringLiterals;

namespace chess {
namespace {
constexpr int Straight[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
constexpr int Diagonal[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
constexpr int Leaps[8][2] = {{-2, -1}, {-2, 1}, {-1, -2}, {-1, 2}, {1, -2}, {1, 2}, {2, -1}, {2, 1}};
constexpr int WhiteKing = 60, BlackKing = 4;

char kindOf(char piece) { return char(piece | 0x20); }
char colored(char kind, bool white) { return white ? char(kind & ~0x20) : kind; }
bool onBoard(int row, int column) { return row >= 0 && row < 8 && column >= 0 && column < 8; }

struct Text {
    Q_DECLARE_TR_FUNCTIONS(chess)
};

int castlingLostAt(int square)
{
    switch (square) {
    case 0: return Position::BlackLong;
    case BlackKing: return Position::BlackShort | Position::BlackLong;
    case 7: return Position::BlackShort;
    case 56: return Position::WhiteLong;
    case WhiteKing: return Position::WhiteShort | Position::WhiteLong;
    case 63: return Position::WhiteShort;
    }
    return 0;
}

int squareFrom(QStringView name)
{
    if (name.size() != 2 || name[0] < u'a' || name[0] > u'h' || name[1] < u'1' || name[1] > u'8')
        return -1;
    return (u'8' - name[1].unicode()) * 8 + (name[0].unicode() - u'a');
}

template<class Visit>
void visitMoves(const Position& position, Visit visit)
{
    const auto& squares = position.squares;
    const bool white = position.whiteToMove;
    const auto free = [&](int square) { return squares[square] == '.'; };
    const auto enemy = [&](int square) { return !free(square) && isWhite(squares[square]) != white; };

    for (int from = 0; from < 64; ++from) {
        const char piece = squares[from];
        if (piece == '.' || isWhite(piece) != white)
            continue;
        const int row = from / 8, column = from % 8;
        const auto slide = [&](const int (&steps)[4][2], int reach) {
            for (const auto& [down, right] : steps)
                for (int n = 1; n <= reach && onBoard(row + down * n, column + right * n); ++n) {
                    const int to = (row + down * n) * 8 + column + right * n;
                    if (free(to) || enemy(to))
                        visit(Move{from, to});
                    if (!free(to))
                        break;
                }
        };
        switch (kindOf(piece)) {
        case 'p': {
            const int step = white ? -1 : 1;
            if (!onBoard(row + step, column))
                break;
            const auto advance = [&](int to) {
                if (to / 8 != (white ? 0 : 7))
                    visit(Move{from, to});
                else
                    for (const char kind : {'q', 'r', 'b', 'n'})
                        visit(Move{from, to, kind});
            };
            const int ahead = from + 8 * step;
            if (free(ahead)) {
                advance(ahead);
                if (row == (white ? 6 : 1) && free(ahead + 8 * step))
                    visit(Move{from, ahead + 8 * step});
            }
            for (const int side : {-1, 1})
                if (onBoard(row + step, column + side) && (enemy(ahead + side) || ahead + side == position.enPassant))
                    advance(ahead + side);
            break;
        }
        case 'n':
            for (const auto& [down, right] : Leaps) {
                const int to = (row + down) * 8 + column + right;
                if (onBoard(row + down, column + right) && (free(to) || enemy(to)))
                    visit(Move{from, to});
            }
            break;
        case 'b': slide(Diagonal, 7); break;
        case 'r': slide(Straight, 7); break;
        case 'q': slide(Straight, 7); slide(Diagonal, 7); break;
        case 'k': {
            slide(Straight, 1);
            slide(Diagonal, 1);
            const int home = white ? WhiteKing : BlackKing;
            const char rook = colored('r', white);
            if (from != home || position.attacked(home, !white))
                break;
            if ((position.castling & (white ? Position::WhiteShort : Position::BlackShort)) && squares[home + 3] == rook
                && free(home + 1) && free(home + 2) && !position.attacked(home + 1, !white))
                visit(Move{from, home + 2});
            if ((position.castling & (white ? Position::WhiteLong : Position::BlackLong)) && squares[home - 4] == rook
                && free(home - 1) && free(home - 2) && free(home - 3) && !position.attacked(home - 1, !white))
                visit(Move{from, home - 2});
            break;
        }
        }
    }
}
}

QString squareName(int square)
{
    return QChar(u'a' + square % 8) + QString::number(8 - square / 8);
}

QString placement(const Squares& squares)
{
    QString result;
    for (int row = 0; row < 8; ++row) {
        int empty = 0;
        for (int column = 0; column < 8; ++column) {
            const char piece = squares[row * 8 + column];
            if (piece == '.') {
                ++empty;
                continue;
            }
            if (empty)
                result += QString::number(std::exchange(empty, 0));
            result += QLatin1Char(piece);
        }
        if (empty)
            result += QString::number(empty);
        if (row < 7)
            result += u'/';
    }
    return result;
}

Squares oriented(const Squares& squares, bool whiteBelow)
{
    Squares result = squares;
    if (!whiteBelow)
        std::reverse(result.begin(), result.end());
    return result;
}

QString Move::uci() const
{
    QString result = squareName(from) + squareName(to);
    if (promotion)
        result += QLatin1Char(promotion);
    return result;
}

std::optional<Move> Move::fromUci(QStringView text)
{
    if (text.size() != 4 && text.size() != 5)
        return {};
    Move move{squareFrom(text.first(2)), squareFrom(text.sliced(2, 2))};
    if (move.from < 0 || move.to < 0)
        return {};
    if (text.size() == 5) {
        if (!u"qrbn"_s.contains(text[4]))
            return {};
        move.promotion = text[4].toLatin1();
    }
    return move;
}

Position Position::initial()
{
    return *fromFen(u"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"_s);
}

std::optional<Position> Position::fromFen(const QString& fen)
{
    const QStringList fields = fen.simplified().split(u' ');
    const QStringList rows = fields[0].split(u'/');
    if (fields.size() < 2 || rows.size() != 8 || (fields[1] != u"w" && fields[1] != u"b"))
        return {};
    Position position;
    position.squares.fill('.');
    for (int row = 0; row < 8; ++row) {
        int column = 0;
        for (const QChar symbol : rows[row]) {
            if (symbol >= u'1' && symbol <= u'8') {
                column += symbol.digitValue();
                continue;
            }
            if (column > 7 || !u"KQRBNPkqrbnp"_s.contains(symbol))
                return {};
            position.squares[row * 8 + column++] = symbol.toLatin1();
        }
        if (column != 8)
            return {};
    }
    position.whiteToMove = fields[1] == u"w";
    const QString castling = fields.value(2);
    const QString order = u"KQkq"_s;
    for (int i = 0; i < 4; ++i)
        if (castling.contains(order[i]))
            position.castling |= 1 << i;
    position.enPassant = squareFrom(fields.value(3));
    position.halfmoves = fields.value(4).toInt();
    position.fullmoves = std::max(1, fields.value(5).toInt());
    return position;
}

Position Position::fromSquares(const Squares& squares, bool whiteToMove)
{
    Position position;
    position.squares = squares;
    position.whiteToMove = whiteToMove;
    if (squares[WhiteKing] == 'K')
        position.castling |= (squares[63] == 'R' ? WhiteShort : 0) | (squares[56] == 'R' ? WhiteLong : 0);
    if (squares[BlackKing] == 'k')
        position.castling |= (squares[7] == 'r' ? BlackShort : 0) | (squares[0] == 'r' ? BlackLong : 0);
    return position;
}

QString Position::fen() const
{
    QString rights;
    for (int i = 0; i < 4; ++i)
        if (castling & 1 << i)
            rights += QLatin1Char("KQkq"[i]);
    return QStringList{placement(squares), whiteToMove ? u"w"_s : u"b"_s, rights.isEmpty() ? u"-"_s : rights,
                       enPassant < 0 ? u"-"_s : squareName(enPassant), QString::number(halfmoves),
                       QString::number(fullmoves)}.join(u' ');
}

QString Position::fault() const
{
    for (const bool white : {true, false}) {
        const auto count = [&](char kind) {
            return int(std::count(squares.begin(), squares.end(), colored(kind, white)));
        };
        if (count('k') == 0)
            return white ? Text::tr("White has no king.") : Text::tr("Black has no king.");
        if (count('k') > 1)
            return white ? Text::tr("White has more than one king.") : Text::tr("Black has more than one king.");
        const int pawns = count('p');
        const int promoted = std::max(0, count('n') - 2) + std::max(0, count('b') - 2) + std::max(0, count('r') - 2)
                           + std::max(0, count('q') - 1);
        if (pawns > 8 || promoted > 8 - pawns)
            return white ? Text::tr("White has too many pieces.") : Text::tr("Black has too many pieces.");
    }
    for (int column = 0; column < 8; ++column)
        if (kindOf(squares[column]) == 'p' || kindOf(squares[56 + column]) == 'p')
            return Text::tr("There is a pawn on the first or last rank.");
    if (inCheck(true) && inCheck(false))
        return Text::tr("Both kings are in check.");
    if (inCheck(!whiteToMove))
        return whiteToMove ? Text::tr("Black is in check, so it cannot be White's move.")
                           : Text::tr("White is in check, so it cannot be Black's move.");
    return {};
}

bool Position::attacked(int square, bool byWhite) const
{
    const int row = square / 8, column = square % 8;
    const auto holds = [&](int down, int right, char kind) {
        return onBoard(row + down, column + right)
            && squares[(row + down) * 8 + column + right] == colored(kind, byWhite);
    };
    const int behind = byWhite ? 1 : -1;
    if (holds(behind, -1, 'p') || holds(behind, 1, 'p'))
        return true;
    for (const auto& [down, right] : Leaps)
        if (holds(down, right, 'n'))
            return true;
    const auto seen = [&](const int (&steps)[4][2], char slider) {
        for (const auto& [down, right] : steps) {
            if (holds(down, right, 'k'))
                return true;
            for (int n = 1; onBoard(row + down * n, column + right * n); ++n) {
                if (holds(down * n, right * n, slider) || holds(down * n, right * n, 'q'))
                    return true;
                if (squares[(row + down * n) * 8 + column + right * n] != '.')
                    break;
            }
        }
        return false;
    };
    return seen(Straight, 'r') || seen(Diagonal, 'b');
}

bool Position::inCheck(bool white) const
{
    const auto king = std::find(squares.begin(), squares.end(), colored('k', white));
    return king != squares.end() && attacked(int(king - squares.begin()), !white);
}

QList<Move> Position::moves() const
{
    QList<Move> result;
    visitMoves(*this, [&](const Move& move) {
        if (!after(move).inCheck(whiteToMove))
            result << move;
    });
    return result;
}

Position Position::after(const Move& move) const
{
    Position next = *this;
    const char piece = squares[move.from], kind = kindOf(piece);
    const bool taking = squares[move.to] != '.';
    next.squares[move.from] = '.';
    next.squares[move.to] = move.promotion ? colored(move.promotion, whiteToMove) : piece;
    if (kind == 'p' && move.to == enPassant)
        next.squares[move.from / 8 * 8 + move.to % 8] = '.';
    if (kind == 'k' && std::abs(move.to - move.from) == 2) {
        const bool shortSide = move.to > move.from;
        const int corner = shortSide ? move.from + 3 : move.from - 4;
        next.squares[(move.from + move.to) / 2] = squares[corner];
        next.squares[corner] = '.';
    }
    next.castling &= ~(castlingLostAt(move.from) | castlingLostAt(move.to));
    next.enPassant = -1;
    if (kind == 'p' && std::abs(move.to - move.from) == 16) {
        const char rival = colored('p', !whiteToMove);
        if ((move.to % 8 > 0 && squares[move.to - 1] == rival) || (move.to % 8 < 7 && squares[move.to + 1] == rival))
            next.enPassant = (move.from + move.to) / 2;
    }
    next.halfmoves = kind == 'p' || taking ? 0 : halfmoves + 1;
    next.fullmoves = fullmoves + (whiteToMove ? 0 : 1);
    next.whiteToMove = !whiteToMove;
    return next;
}

QString Position::san(const Move& move) const
{
    const char piece = squares[move.from], kind = kindOf(piece);
    const bool taking = squares[move.to] != '.' || (kind == 'p' && move.to == enPassant);
    const QChar file(u'a' + move.from % 8);
    QString result;
    if (kind == 'k' && std::abs(move.to - move.from) == 2) {
        result = move.to > move.from ? u"O-O"_s : u"O-O-O"_s;
    } else {
        if (kind == 'p') {
            if (taking)
                result = file;
        } else {
            result = QLatin1Char(colored(kind, true));
            bool rivals = false, sameFile = false, sameRank = false;
            for (const Move& other : moves()) {
                if (other.to != move.to || other.from == move.from || squares[other.from] != piece)
                    continue;
                rivals = true;
                sameFile |= other.from % 8 == move.from % 8;
                sameRank |= other.from / 8 == move.from / 8;
            }
            if (rivals && (!sameFile || sameRank))
                result += file;
            if (rivals && sameFile)
                result += QString::number(8 - move.from / 8);
        }
        if (taking)
            result += u'x';
        result += squareName(move.to);
        if (move.promotion)
            result += u'=' + QString(QLatin1Char(colored(move.promotion, true)));
    }
    const Position next = after(move);
    if (next.inCheck(next.whiteToMove))
        result += next.moves().isEmpty() ? u'#' : u'+';
    return result;
}

}
