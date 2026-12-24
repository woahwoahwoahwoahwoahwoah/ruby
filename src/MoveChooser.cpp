#include "MoveChooser.h"
#include "chess/fen.hpp"
#include "chess/notation.hpp"
#include "engine/evaluation.hpp"
#include "opening/book.hpp"
#include <algorithm>
#include <cmath>

namespace {
constexpr int LineLength = 6;
constexpr int OpeningMoves = 15;
constexpr double MateWorth = 10000;
constexpr double BookLoss = 60;
// A swing by more than this between the first look and the deeper search is the work of tactics.
constexpr double TacticalSwing = 100;
constexpr double LeastGain = 4;
// What counts as winning, in centipawns and in thousandths of a win. The latter are what engines that model people give,
// and a preference may cost only so many of them.
constexpr int Winning = 250;
constexpr int LikelyWin = 600;
constexpr int OutlookLoss = 80;

// What a line is like for the side that begins it.
struct Character {
    bool recaptures = false;
    bool castles = false;
    bool develops = false;
    // Moves a piece back. People overlook that more easily than anything else.
    bool retreats = false;
    bool sacrifices = false;
    // Checks, captures and sacrifices to reckon with. A plain exchange does not count, nor what can be taken for nothing
    // right away.
    int forcing = 0;
    // The value of the pieces both sides lose.
    int exchanged = 0;
    // The evaluation once the first exchanges are over, and how much better each style likes the end.
    int looks = 0;
    int solidity = 0;
    int aggression = 0;
};

std::optional<ruby::Position> positionOf(const Game& game)
{
    auto position = ruby::parse_fen(game.line.first().fen().toStdString());
    for (const chess::Move& move : game.moves) {
        const ruby::Move next = position ? ruby::parse_uci(*position, move.uci().toStdString()) : ruby::Move::none();
        if (!next)
            return {};
        position->make(next);
    }
    return position;
}

// In centipawns. For an engine that models people it follows from the likelihood instead: 30 less stand for a move
// that is played about a third as often.
double worth(const EngineLine& line)
{
    if (line.likelihood)
        return 25 * std::log(std::max(*line.likelihood, 1e-6));
    if (line.score.mate)
        return (line.score.value > 0 ? MateWorth : -MateWorth) - line.score.value;
    return line.score.value;
}

qsizetype indexOf(const QString& move, const QList<EngineLine>& lines)
{
    const auto found = std::find_if(lines.begin(), lines.end(), [&](const EngineLine& line) { return line.moves.first() == move; });
    return found == lines.end() ? -1 : found - lines.begin();
}

double limited(double value, double most)
{
    return std::clamp(value, -most, most);
}

// How well a line suits a style. What is safe is seldom active, so a balanced player wants the most of both together.
int appeal(const Character& character, Taste::Style style)
{
    switch (style) {
    case Taste::NoStyle: break;
    case Taste::Solid: return character.solidity;
    case Taste::Balanced: return character.solidity + character.aggression;
    case Taste::Aggressive: return character.aggression;
    }
    return 0;
}

Character characterOf(ruby::Position position, const QStringList& moves, ruby::PawnTable& pawns)
{
    const ruby::Color us = position.side_to_move();
    const auto judge = [&](ruby::Style style) {
        const int value = ruby::evaluate_handcrafted(position, pawns, {style, us});
        return position.side_to_move() == us ? value : -value;
    };

    Character result;
    int lost[2] = {};
    bool settled = false, open = false;
    for (qsizetype ply = 0; ply < std::min<qsizetype>(LineLength, moves.size()); ++ply) {
        const ruby::Move move = ruby::parse_uci(position, moves[ply].toStdString());
        if (!move)
            break;
        const bool capture = position.is_capture(move), sacrifice = !position.see_ge(move, 0);
        const bool takesBack = capture && position.state().captured != ruby::NoPiece && position.state().changes[0].to == move.to();
        if (ply == 0) {
            const ruby::PieceType piece = ruby::type_of(position.piece_on(move.from()));
            const ruby::Rank home = us == ruby::White ? ruby::Rank1 : ruby::Rank8;
            result.recaptures = takesBack && !sacrifice;
            result.castles = move.type() == ruby::MoveType::Castling;
            result.develops = (piece == ruby::Knight || piece == ruby::Bishop) && position.fullmove() <= OpeningMoves
                           && ruby::rank_of(move.from()) == home && ruby::rank_of(move.to()) != home;
            result.retreats = !capture && piece != ruby::Pawn && piece != ruby::King
                           && std::abs(ruby::rank_of(move.to()) - home) < std::abs(ruby::rank_of(move.from()) - home);
            result.sacrifices = sacrifice;
        } else if (!capture && !settled) {
            result.looks = judge(ruby::Style::Balanced);
            settled = true;
        }
        const bool exchange = capture && !takesBack && (ply > 0 || !position.see_ge(move, ruby::SeeValue[ruby::Pawn]));
        result.forcing += position.gives_check(move) + 2 * sacrifice + exchange - (takesBack && open);
        open = exchange;
        if (capture)
            lost[position.side_to_move() == us] += ruby::SeeValue[position.captured_type(move)];
        position.make(move);
    }
    const int plain = judge(ruby::Style::Balanced);
    if (!settled)
        result.looks = plain;
    result.exchanged = std::min(lost[0], lost[1]);
    result.solidity = judge(ruby::Style::Solid) - plain;
    result.aggression = judge(ruby::Style::Aggressive) - plain;
    return result;
}
}

struct MoveChooser::Knowledge {
    ruby::OpeningBook book;
    ruby::PawnTable pawns;
};

MoveChooser::MoveChooser(const QString& book) : m_knowledge(std::make_unique<Knowledge>())
{
    std::string error;
    m_knowledge->book.open(book.toLocal8Bit().toStdString(), error);
}

MoveChooser::~MoveChooser() = default;

QString MoveChooser::bookMove(const Game& game, int variety) const
{
    const auto position = positionOf(game);
    const ruby::Move move = position ? m_knowledge->book.choose(*position, variety) : ruby::Move::none();
    return move ? QString::fromStdString(ruby::to_uci(move)) : QString();
}

MoveChoice MoveChooser::choose(const Game& game, const EngineReport& report, const Taste& taste, const QString& bookMove) const
{
    MoveChoice choice{report.lines};
    QList<EngineLine>& lines = choice.lines;
    QList<double> worths;
    for (const EngineLine& line : lines)
        worths << worth(line);
    const auto recommend = [&](qsizetype index, MoveChoice::Reason reason) {
        lines.move(index, 0);
        worths.move(index, 0);
        choice.reason = reason;
    };

    if (!bookMove.isEmpty()) {
        const qsizetype known = indexOf(bookMove, lines);
        // A move the engine does not list is worth no more than the last one it does.
        if (lines.isEmpty() || worths.first() - (known < 0 ? worths.last() : worths[known]) <= BookLoss) {
            if (known < 0) {
                lines << EngineLine{.moves = {bookMove}};
                worths << 0;
            }
            recommend(known < 0 ? lines.size() - 1 : known, MoveChoice::FromBook);
            return choice;
        }
    }
    if (lines.isEmpty())
        return choice;

    const qsizetype own = indexOf(report.best, lines);
    if (own > 0) {
        recommend(own, MoveChoice::HeldBack);
    } else if (!report.glance.isEmpty()) {
        // Whoever sees tactics only as far as a first look goes by it wherever tactics decide what follows.
        const double least = worths.last(), unnoticed = worth(report.glance.last());
        for (qsizetype i = 0; i < lines.size(); ++i) {
            const qsizetype early = indexOf(lines[i].moves.first(), report.glance);
            const double look = early < 0 ? std::min(unnoticed, worths[i]) : worth(report.glance[early]);
            if (std::abs(worths[i] - look) > TacticalSwing)
                worths[i] = look;
        }
        for (const EngineLine& early : report.glance) {
            if (indexOf(early.moves.first(), report.lines) >= 0 || worth(early) - least <= TacticalSwing)
                continue;
            lines << early;
            worths << worth(early);
        }
        const qsizetype best = std::max_element(worths.begin(), worths.end()) - worths.begin();
        if (best > 0)
            recommend(best, MoveChoice::ShortSighted);
    }

    const EngineLine& top = lines.first();
    if (top.score.mate)
        return choice;
    const bool people = top.likelihood.has_value();
    const bool winning = taste.simpleWins && top.score.value >= (people ? LikelyWin : Winning);
    double margin = 0;
    if (taste.explainable)
        margin = 20 + std::min(std::abs(worths.first()) / 20, 20.);
    if (taste.style != Taste::NoStyle)
        margin = std::max(margin, 30.);
    if (winning)
        margin = std::max(margin, std::clamp(worths.first() / 6, 40., 150.));
    const auto position = margin > 0 ? positionOf(game) : std::nullopt;
    if (!position)
        return choice;

    const Character first = characterOf(*position, top.moves, m_knowledge->pawns);
    qsizetype preferred = 0;
    double most = LeastGain;
    MoveChoice::Reason reason = choice.reason;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        if (std::abs(worths[i] - worths.first()) > margin || (people && top.score.value - lines[i].score.value > OutlookLoss))
            continue;
        const Character other = characterOf(*position, lines[i].moves, m_knowledge->pawns);
        const double style = limited(appeal(other, taste.style) - appeal(first, taste.style), 30);
        double clarity = 0, safety = 0;
        if (taste.explainable)
            clarity = 12 * (other.recaptures - first.recaptures) + 10 * (other.castles - first.castles)
                    + 8 * (other.develops - first.develops) - 8 * (other.retreats - first.retreats)
                    - 12 * (other.sacrifices - first.sacrifices)
                    - 4 * limited(other.forcing - first.forcing, 5) + limited((other.looks - first.looks) / 4., 10);
        if (winning)
            safety = (other.exchanged - first.exchanged) / 25. - 25 * (other.sacrifices - first.sacrifices)
                   - 8 * limited(other.forcing - first.forcing, 6) + limited((other.solidity - first.solidity) / 2., 20);
        const double gain = clarity + safety + style - std::max(0., worths.first() - worths[i]);
        if (gain <= most)
            continue;
        most = gain;
        preferred = i;
        reason = safety >= clarity && safety >= style ? MoveChoice::SimplerWin
               : clarity >= style                     ? MoveChoice::Clearer
               : taste.style == Taste::Solid          ? MoveChoice::MoreSolid
               : taste.style == Taste::Balanced       ? MoveChoice::BetterBalanced
                                                      : MoveChoice::MoreAggressive;
    }
    if (preferred > 0)
        recommend(preferred, reason);
    return choice;
}
