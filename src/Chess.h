#pragma once
#include <QList>
#include <QString>
#include <array>
#include <optional>

// The rules of chess and its notations. Squares are counted in FEN order: a8 is 0, h8 is 7, h1 is 63.
namespace chess {

using Squares = std::array<char, 64>;

inline bool isWhite(char piece) { return piece >= 'A' && piece <= 'Z'; }

struct Move {
    int from = -1;
    int to = -1;
    char promotion = 0;

    bool operator==(const Move&) const = default;
    QString uci() const;
    static std::optional<Move> fromUci(QStringView text);
};

struct Position {
    enum Castling { WhiteShort = 1, WhiteLong = 2, BlackShort = 4, BlackLong = 8 };

    Squares squares{};
    bool whiteToMove = true;
    int castling = 0;
    int enPassant = -1;
    int halfmoves = 0;
    int fullmoves = 1;

    bool operator==(const Position&) const = default;

    static Position initial();
    static std::optional<Position> fromFen(const QString& fen);
    // Kings and rooks still at home are taken to be free to castle, since a picture cannot say.
    static Position fromSquares(const Squares& squares, bool whiteToMove);

    QString fen() const;
    // Why this cannot occur in a game. Empty when it can.
    QString fault() const;
    bool attacked(int square, bool byWhite) const;
    bool inCheck(bool white) const;
    QList<Move> moves() const;
    Position after(const Move& move) const;
    QString san(const Move& move) const;
};

QString squareName(int square);
QString placement(const Squares& squares);
// Between the order a board is displayed in and FEN order. The same call converts either way.
Squares oriented(const Squares& squares, bool whiteBelow);

}
