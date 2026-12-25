#pragma once
#include <QList>
#include <QString>
#include <array>
#include <optional>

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
    static Position fromSquares(const Squares& squares, bool whiteToMove);

    QString fen() const;
    QString fault() const;
    bool attacked(int square, bool byWhite) const;
    bool inCheck(bool white) const;
    QList<Move> moves() const;
    Position after(const Move& move) const;
    QString san(const Move& move) const;
};

QString squareName(int square);
QString placement(const Squares& squares);
Squares oriented(const Squares& squares, bool whiteBelow);

}
