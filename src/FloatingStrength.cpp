#include "FloatingStrength.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <QVariantMap>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
QString tr(const char* text)
{
    return QCoreApplication::translate("FloatingStrength", text);
}

std::optional<StrengthRange> rangeFrom(const QString& text, QString& fault)
{
    static const QRegularExpression form(uR"(^\s*(\d{1,9})\s*(?:(\+)|[-\x{2010}-\x{2015}]\s*(\d{1,9})\s*)?$)"_s);
    const auto parts = form.match(text);
    if (!parts.hasMatch()) {
        fault = tr("Enter one move like 6, a range like 1-5, or 21+ for the rest of the game.");
        return {};
    }
    StrengthRange range{.first = parts.captured(1).toInt()};
    if (parts.captured(2).isEmpty())
        range.last = parts.captured(3).isEmpty() ? range.first : parts.captured(3).toInt();
    if (range.first < 1 || range.first > StrengthRange::LastMove
        || (range.last != StrengthRange::EndOfGame && range.last > StrengthRange::LastMove))
        fault = tr("Moves are counted from 1 to %1.").arg(StrengthRange::LastMove);
    else if (range.last < range.first)
        fault = tr("The range ends before it begins.");
    else
        return range;
    return {};
}

QList<StrengthRange> without(const QList<StrengthRange>& whole, const StrengthRange& taken)
{
    QList<StrengthRange> rest;
    for (const StrengthRange& part : whole) {
        if (part.last < taken.first || part.first > taken.last) {
            rest << part;
            continue;
        }
        if (part.first < taken.first)
            rest << StrengthRange{part.first, taken.first - 1, part.value};
        if (part.last > taken.last)
            rest << StrengthRange{taken.last + 1, part.last, part.value};
    }
    return rest;
}

QString listed(const QList<StrengthRange>& ranges)
{
    QStringList parts;
    for (const StrengthRange& range : ranges)
        parts << range.moves();
    if (parts.size() < 2)
        return parts.join(QString());
    const QString last = parts.takeLast();
    return tr("%1 and %2").arg(parts.join(u", "_s), last);
}

QString nextOf(const QList<StrengthRange>& open, const QList<StrengthRange>& set)
{
    constexpr int UsualLength = 5;
    const StrengthRange last = set.isEmpty() ? StrengthRange{.last = 0} : set.last();
    const int length = last.last == StrengthRange::EndOfGame || set.isEmpty() ? UsualLength : last.last - last.first + 1;
    auto gap = std::ranges::find_if(open, [&](const StrengthRange& part) { return part.last > last.last; });
    const int first = gap != open.end() ? std::max(gap->first, last.last + 1) : open.isEmpty() ? 0 : open.first().first;
    if (gap == open.end())
        gap = open.begin();
    if (first < 1 || first > StrengthRange::LastMove)
        return {};
    return StrengthRange{first, std::min({gap->last, first + length - 1, StrengthRange::LastMove})}.moves();
}
}

QString StrengthRange::moves() const
{
    if (last == EndOfGame)
        return QString::number(first) + u'+';
    return first == last ? QString::number(first) : u"%1-%2"_s.arg(first).arg(last);
}

std::optional<StrengthRange> FloatingStrength::at(int move) const
{
    const auto found = std::ranges::find_if(ranges, [move](const StrengthRange& range) { return range.holds(move); });
    return on && found != ranges.end() ? std::optional(*found) : std::nullopt;
}

QList<StrengthRange> StrengthTable::ranges() const
{
    QList<StrengthRange> valid;
    for (const StrengthRow& row : rows)
        if (row.range)
            valid << *row.range;
    return valid;
}

StrengthTable strengthTable(const QVariantList& rows, int least, int most)
{
    StrengthTable table;
    QList<StrengthRange> open{StrengthRange()};
    for (const QVariant& entry : rows) {
        const QVariantMap values = entry.toMap();
        StrengthRow row;
        std::optional<StrengthRange> range = rangeFrom(values[u"moves"_s].toString(), row.fault);
        if (range) {
            bool number = false;
            range->value = values[u"value"_s].toInt(&number);
            if (!number || range->value < least || range->value > most)
                row.fault = tr("Enter a whole number from %1 to %2.").arg(least).arg(most);
        }
        if (row.fault.isEmpty()) {
            QList<StrengthRange> applied{*range};
            for (const StrengthRange& earlier : table.ranges())
                applied = without(applied, earlier);
            if (applied.isEmpty())
                row.note = tr("Never applies, because rows above cover these moves.");
            else if (applied.size() > 1 || applied.first() != *range)
                row.note = tr("Rows above come first. Left for this one: %1.").arg(listed(applied));
            open = without(open, *range);
            row.range = range;
        }
        table.rows << row;
    }
    if (open.size() == 1 && open.first() == StrengthRange())
        table.rest = tr("No range is set, so every move has the normal strength.");
    else if (!open.isEmpty())
        table.rest = tr("All other moves have the normal strength: %1.").arg(listed(open));
    table.next = nextOf(open, table.ranges());
    return table;
}
