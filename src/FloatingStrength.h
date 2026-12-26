#pragma once
#include <QList>
#include <QString>
#include <QVariantList>
#include <limits>
#include <optional>

struct StrengthRange {
    static constexpr int LastMove = 500;
    static constexpr int EndOfGame = std::numeric_limits<int>::max();

    int first = 1;
    int last = EndOfGame;
    int value = 0;

    bool holds(int move) const { return move >= first && move <= last; }
    QString moves() const;
    bool operator==(const StrengthRange&) const = default;
};

struct FloatingStrength {
    enum Mode { Depth, Rating };

    bool on = false;
    Mode mode = Depth;
    QList<StrengthRange> ranges;

    std::optional<StrengthRange> at(int move) const;
    bool operator==(const FloatingStrength&) const = default;
};

struct StrengthRow {
    std::optional<StrengthRange> range;
    QString fault;
    QString note;
};

struct StrengthTable {
    QList<StrengthRow> rows;
    QString rest;
    QString next;

    QList<StrengthRange> ranges() const;
};

StrengthTable strengthTable(const QVariantList& rows, int least, int most);
