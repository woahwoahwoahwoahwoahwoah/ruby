#include "MoveChooser.h"
#include "Moment.h"
#include "chess/notation.hpp"
#include "opening/book.hpp"
#include <algorithm>
#include <cmath>

namespace {
constexpr int LineLength = 6;
constexpr int OpeningMoves = 15;
constexpr double MateWorth = 10000;
constexpr double BookLoss = 60;
constexpr double TacticalSwing = 100;
constexpr double LeastGain = 4;
constexpr int Winning = 250;
constexpr int LikelyWin = 600;
constexpr int OutlookChange = 80;
constexpr double StyleMargin = 30;
constexpr double MostCharm = 20;
constexpr double LeastSlip = 25;
constexpr double LeastLapse = 10;
constexpr double Rounding = 5;

struct Character {
    bool recaptures = false;
    bool castles = false;
    bool develops = false;
    bool retreats = false;
    bool sacrifices = false;
    int forcing = 0;
    int exchanged = 0;
    int looks = 0;
    int safety = 0;
    int appeal = 0;
};

double worth(const EngineLine& line)
{
    if (line.likelihood)
        return 25 * std::log(std::max(*line.likelihood, 1e-6));
    if (line.score.mate)
        return (line.score.value > 0 ? MateWorth : -MateWorth) - line.score.value;
    return line.score.value;
}

double centipawns(const EngineLine& line)
{
    constexpr double Delay = 10;
    constexpr double Steepness = 0.00368208;
    constexpr double Certain = 0.998;
    if (line.score.mate)
        return (line.score.value > 0 ? MateWorth : -MateWorth) - Delay * line.score.value;
    if (!line.likelihood)
        return line.score.value;
    return 2 * std::atanh(std::clamp(line.score.value / 1000., -Certain, Certain)) / Steepness;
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

Character characterOf(ruby::Position position, const EngineLine& line, const ruby::Personality& personality,
                      ruby::PawnTable& pawns)
{
    const QStringList& moves = line.moves;
    const ruby::Color us = position.side_to_move();
    const auto judge = [&](const ruby::Personality& eyes) {
        const int value = ruby::evaluate_handcrafted(position, pawns, ruby::Taste(eyes, us));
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
            result.looks = judge({});
            result.appeal = judge(personality) - result.looks;
            settled = true;
        }
        const bool exchange = capture && !takesBack && (ply > 0 || !position.see_ge(move, ruby::SeeValue[ruby::Pawn]));
        result.forcing += position.gives_check(move) + 2 * sacrifice + exchange - (takesBack && open);
        open = exchange;
        if (capture)
            lost[position.side_to_move() == us] += ruby::SeeValue[position.captured_type(move)];
        position.make(move);
    }
    const int plain = judge({});
    if (!settled)
        result.looks = plain;
    result.exchanged = std::min(lost[0], lost[1]);
    result.safety = judge(ruby::personality_of(ruby::Style::Solid)) - plain;
    if (!settled || !line.likelihood)
        result.appeal = judge(personality) - plain;
    return result;
}

QList<double> charmsOf(const ruby::Position& position, const QList<EngineLine>& lines, const ruby::Personality& personality,
                       ruby::PawnTable& pawns)
{
    std::vector<ruby::Move> moves;
    for (const EngineLine& line : lines)
        moves.push_back(ruby::parse_uci(position, line.moves.first().toStdString()));
    QList<double> charms(lines.size(), 0);
    if (std::ranges::any_of(moves, [](ruby::Move move) { return !move; }))
        return charms;
    if (personality.originality > 0) {
        const std::vector<double> surprise = ruby::surprise_of(position, moves, pawns);
        for (qsizetype i = 0; i < charms.size(); ++i)
            charms[i] += MostCharm * personality.originality / 100 * surprise[size_t(i)];
    }
    if (personality.pressure > 0) {
        for (qsizetype i = 0; i < charms.size(); ++i) {
            ruby::Position next = position;
            next.make(moves[size_t(i)]);
            charms[i] += MostCharm * personality.pressure / 100 * ruby::difficulty_of(next);
        }
    }
    return charms;
}

double felt(double worth)
{
    constexpr double Scale = 400;
    const double toMate = MateWorth - std::abs(worth);
    return Scale * std::tanh(worth / Scale) + (toMate < 1000 ? std::copysign(Scale / std::max(toMate, 1.), worth) : 0);
}

double misjudgement(const EngineLine& line, const ruby::Chance& chance)
{
    quint64 name = 0;
    for (const QChar letter : line.moves.first())
        name = name << 8 | letter.unicode();
    return chance.about(name).normal();
}

void err(MoveChoice& choice, QList<double>& worths, const Leeway& leeway)
{
    QList<double> looks;
    for (const double worth : worths)
        looks << felt(worth);
    const double best = *std::ranges::max_element(looks);
    double second = -std::numeric_limits<double>::infinity();
    for (qsizetype i = 0; i < looks.size(); ++i)
        if (looks[i] < best)
            second = std::max(second, looks[i]);
    const double error = leeway.error * (1 - leeway.sense * std::clamp((best - second - 40) / 80, 0., 1.));

    qsizetype chosen = 0;
    double highest = -std::numeric_limits<double>::infinity();
    for (qsizetype i = 0; i < looks.size(); ++i) {
        const double loss = best - looks[i];
        if ((i > 0 && loss > leeway.most) || (leeway.slip && loss < LeastSlip))
            continue;
        const double look = looks[i] + std::max(error, leeway.slip ? LeastSlip : 0) * misjudgement(choice.lines[i], leeway.chance);
        if (look <= highest)
            continue;
        highest = look;
        chosen = i;
    }
    if (chosen == 0)
        return;
    const bool slip = leeway.slip && best - looks[chosen] >= LeastSlip;
    choice.lines.move(chosen, 0);
    worths.move(chosen, 0);
    choice.reason = slip ? MoveChoice::Slip : MoveChoice::Inexact;
}

void spare(MoveChoice& choice, QList<double>& worths, const Leeway& leeway)
{
    const double least = felt(*std::ranges::max_element(worths)) - leeway.most;
    if (felt(worths.first()) >= least)
        return;
    qsizetype chosen = 0;
    for (qsizetype i = 1; i < worths.size(); ++i)
        if (felt(worths[i]) >= least && (chosen == 0 || worths[i] < worths[chosen]))
            chosen = i;
    choice.lines.move(chosen, 0);
    worths.move(chosen, 0);
    choice.reason = MoveChoice::Spared;
}

void stayAmong(MoveChoice& choice, QList<double>& worths, const Leeway& leeway)
{
    const qsizetype usual = std::ranges::max_element(worths) - worths.begin();
    const int cost = choice.lines[usual].score.value - choice.lines.first().score.value;
    if (std::abs(cost) <= leeway.most)
        return;
    choice.lines.move(usual, 0);
    worths.move(usual, 0);
    choice.reason = cost > 0 ? MoveChoice::Spared : MoveChoice::EnginesBest;
}

std::vector<double> lossesOf(const QList<EngineLine>& lines)
{
    std::vector<double> losses;
    for (const EngineLine& line : lines)
        losses.push_back(centipawns(line));
    const double best = *std::ranges::max_element(losses);
    for (double& loss : losses)
        loss = best - loss;
    return losses;
}

qsizetype mistakeAmong(const QList<EngineLine>& lines, const std::vector<double>& losses, const Game& game, const ruby::Lapse& planned)
{
    const auto position = positionOf(game);
    std::vector<ruby::Move> moves;
    std::vector<double> likelihoods;
    for (const EngineLine& line : lines) {
        moves.push_back(position ? ruby::parse_uci(*position, line.moves.first().toStdString()) : ruby::Move::none());
        if (!moves.back())
            return -1;
        if (line.likelihood)
            likelihoods.push_back(*line.likelihood);
    }
    return qsizetype(planned.choose(*position, moves, losses, likelihoods));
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

MoveChoice MoveChooser::choose(const Game& game, const EngineReport& report, const Taste& taste, const Leeway& leeway,
                               const QString& bookMove) const
{
    const ruby::Lapse& planned = leeway.lapse;
    MoveChoice choice = usual(game, report.before ? *report.before : report, taste, leeway, bookMove);
    if (planned.kind() == ruby::Lapse::None || report.lines.isEmpty() || choice.lines.isEmpty())
        return choice;

    const std::vector<double> losses = lossesOf(report.lines);
    const qsizetype own = indexOf(choice.lines.first().moves.first(), report.lines);
    const qsizetype mistake = leeway.own ? indexOf(report.best, report.lines) : mistakeAmong(report.lines, losses, game, planned);
    if (own < 0 || mistake < 0)
        return choice;
    const qsizetype chosen = losses[size_t(mistake)] > losses[size_t(own)] ? mistake : own;
    const double loss = losses[size_t(chosen)];
    if (loss < LeastLapse && choice.reason == MoveChoice::EnginesBest)
        choice.reason = MoveChoice::NoMistake;
    if (loss < LeastLapse || loss > planned.most() + Rounding)
        return choice;

    choice = {.lines = report.lines,
              .reason = planned.kind() == ruby::Lapse::Blunder   ? MoveChoice::Blunder
                      : planned.kind() == ruby::Lapse::Mistake ? MoveChoice::Mistake
                                                               : MoveChoice::Inaccuracy,
              .loss = loss};
    const qsizetype best = std::ranges::min_element(losses) - losses.begin();
    choice.lines.move(best, 0);
    choice.lines.move(chosen < best ? chosen + 1 : chosen, 0);
    return choice;
}

MoveChoice MoveChooser::usual(const Game& game, const EngineReport& report, const Taste& taste, const Leeway& leeway,
                              const QString& bookMove) const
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

    const bool people = lines.first().likelihood.has_value();
    if (people)
        stayAmong(choice, worths, leeway);
    else if (leeway.error > 0 || leeway.slip)
        err(choice, worths, leeway);
    else
        spare(choice, worths, leeway);
    if (lines.first().score.mate || choice.reason == MoveChoice::Slip)
        return choice;

    const EngineLine& top = lines.first();
    const bool winning = taste.simpleWins && top.score.value >= (people ? LikelyWin : Winning);
    const auto position = taste.any() ? positionOf(game) : std::nullopt;
    if (!position)
        return choice;
    const ruby::Personality personality = ruby::adapted(taste.personality, *position, m_knowledge->pawns);
    const bool styled = personality != ruby::Personality{};
    double margin = 0;
    if (taste.explainable)
        margin = 20 + std::min(std::abs(worths.first()) / 20, 20.);
    if (styled)
        margin = std::max(margin, StyleMargin);
    if (winning)
        margin = std::max(margin, std::clamp(worths.first() / 6, 40., 150.));

    const QList<double> charms = charmsOf(*position, lines, personality, m_knowledge->pawns);
    const Character first = characterOf(*position, top, personality, m_knowledge->pawns);
    qsizetype preferred = 0;
    double most = LeastGain;
    MoveChoice::Reason reason = choice.reason;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        if (std::abs(worths[i] - worths.first()) > margin || (people && std::abs(top.score.value - lines[i].score.value) > OutlookChange))
            continue;
        const Character other = characterOf(*position, lines[i], personality, m_knowledge->pawns);
        const double style = limited(other.appeal - first.appeal + charms[i] - charms.first(), StyleMargin);
        double clarity = 0, safety = 0;
        if (taste.explainable)
            clarity = 12 * (other.recaptures - first.recaptures) + 10 * (other.castles - first.castles)
                    + 8 * (other.develops - first.develops) - 8 * (other.retreats - first.retreats)
                    - 12 * (other.sacrifices - first.sacrifices)
                    - 4 * limited(other.forcing - first.forcing, 5) + limited((other.looks - first.looks) / 4., 10);
        if (winning)
            safety = (other.exchanged - first.exchanged) / 25. - 25 * (other.sacrifices - first.sacrifices)
                   - 8 * limited(other.forcing - first.forcing, 6) + limited((other.safety - first.safety) / 2., 20);
        const double gain = clarity + safety + style - std::abs(worths.first() - worths[i]);
        if (gain <= most)
            continue;
        most = gain;
        preferred = i;
        reason = safety >= clarity && safety >= style ? MoveChoice::SimplerWin
               : clarity >= style                     ? MoveChoice::Clearer
                                                      : MoveChoice::InStyle;
    }
    if (preferred > 0)
        recommend(preferred, reason);
    return choice;
}
