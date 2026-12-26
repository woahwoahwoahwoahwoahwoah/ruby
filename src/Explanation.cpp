#include "Explanation.h"
#include "Moment.h"
#include "MoveIdeas.h"
#include "chess/notation.hpp"
#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {
constexpr int UsefulDepth = 8;
constexpr double ClearlyWeaker = 0.1;
constexpr int FarWeaker = 500;
constexpr int LeastSecond = 280;
constexpr int LeastForBest = 440;
constexpr int LeastReply = 350;
constexpr int Decisive = 900;

struct Words {
    Q_DECLARE_TR_FUNCTIONS(Explanation)
};

QString sentence(QString phrase)
{
    if (phrase.startsWith(u"is "))
        return Words::tr("This %1.").arg(phrase);
    phrase[0] = phrase[0].toUpper();
    return phrase + u'.';
}

QString moves(int count)
{
    return count == 1 ? Words::tr("one move") : Words::tr("%1 moves").arg(count);
}

bool isSearched(const EngineLine& line)
{
    return !line.likelihood && line.depth >= UsefulDepth;
}

double chanceOf(const EngineScore& score)
{
    return score.mate ? score.value > 0 ? 1 : 0 : 1 / (1 + std::pow(10, -score.value / 400.));
}

int rankOf(const EngineScore& score)
{
    constexpr int Mate = 100000;
    return score.mate ? (score.value > 0 ? Mate : -Mate) - score.value : score.value;
}

const EngineLine* bestOther(const QList<EngineLine>& lines, qsizetype index)
{
    const EngineLine* best = nullptr;
    for (qsizetype i = 0; i < lines.size(); ++i)
        if (i != index && isSearched(lines[i]) && (!best || rankOf(lines[i].score) > rankOf(best->score)))
            best = &lines[i];
    return best;
}

std::vector<ruby::Move> movesOf(ruby::Position position, const QStringList& names)
{
    std::vector<ruby::Move> moves;
    for (const QString& name : names) {
        const ruby::Move move = ruby::parse_uci(position, name.toStdString());
        if (!move)
            break;
        position.make(move);
        moves.push_back(move);
    }
    return moves;
}

template<class T>
bool isHarmless(const MoveStudy& study, const QList<EngineLine>& lines, T&& remains)
{
    return std::ranges::any_of(lines, [&](const EngineLine& line) {
        const std::vector<ruby::Move> moves = movesOf(study.before, line.moves.first(std::min<qsizetype>(2, line.moves.size())));
        if (!isSearched(line) || line.score.mate || moves.size() < 2 || moves.front() == study.move)
            return false;
        ruby::Position then = study.before;
        then.make(moves.front());
        return !then.checkers() && !then.is_capture(moves.back()) && !then.gives_check(moves.back()) && remains(then, moves.back());
    });
}

std::vector<Idea> ideasOf(const MoveStudy& study)
{
    if (!study.reliable)
        return {};
    std::vector<Idea> ideas = tacticalIdeas(study);
    std::ranges::move(strategicIdeas(study), std::back_inserter(ideas));
    std::ranges::stable_sort(ideas, std::greater(), &Idea::weight);
    return ideas;
}

QString capture(const MoveStudy& study, bool brief)
{
    if (study.takesBack)
        return Words::tr("takes back the %1").arg(brief ? wordFor(study.taken) : pieceOn(study.before, study.victim));
    if (!study.trades())
        return Words::tr("takes the %1").arg(brief ? wordFor(study.taken) : pieceOn(study.before, study.victim));
    if (study.taken == study.placed)
        return Words::tr("trades %1").arg(plural(study.taken));
    return Words::tr("trades the %1 for the %2").arg(wordFor(study.placed), brief ? wordFor(study.taken) : pieceOn(study.before, study.victim));
}

QString comparison(const MoveStudy& study, const EngineLine& line, const EngineLine* other, bool figures)
{
    if (!study.score || !other)
        return {};
    const QString name = notation(study.before, ruby::parse_uci(study.before, other->moves.first().toStdString()));
    const double lead = chanceOf(line.score) - chanceOf(other->score);
    const int gap = std::abs(line.score.value - other->score.value);
    const QString pawns = QString::number(gap / 100., 'f', 1);
    const bool far = gap >= FarWeaker;
    if (lead <= -ClearlyWeaker) {
        if (other->score.mate)
            return (other->score.value == 1 ? Words::tr("But %1 is checkmate.") : Words::tr("But %1 forces checkmate.")).arg(name);
        if (far)
            return Words::tr("But %1 is far stronger.").arg(name);
        return figures ? Words::tr("But %1 is clearly stronger, by about %2 pawns.").arg(name, pawns) : Words::tr("But %1 is clearly stronger.").arg(name);
    }
    if (lead < ClearlyWeaker || !figures || line.score.mate)
        return {};
    if (other->score.mate)
        return Words::tr("The next best move, %1, runs into a forced checkmate.").arg(name);
    return far ? Words::tr("The next best move, %1, is far weaker.").arg(name) : Words::tr("The next best move, %1, is about %2 pawns weaker.").arg(name, pawns);
}

QString warning(const MoveStudy& study)
{
    if (study.score)
        return {};
    if (study.matedNow)
        return Words::tr("But it allows mate with %1.").arg(notation(study.after, study.matedNow));
    for (const Capture& risk : study.risks) {
        const ruby::Square square = risk.move.to();
        if (risk.gain - study.gained + study.owed < ruby::SeeValue[ruby::Pawn])
            continue;
        return study.taken && square == study.to ? Words::tr("But %1 can then take on %2 and come out ahead.").arg(wordFor(study.them), wordFor(square))
                                                 : Words::tr("But %1 can then win the %2.").arg(wordFor(study.them), pieceOn(study.after, square));
    }
    if (!study.allowed.move)
        return {};
    const bool several = ruby::more_than_one(study.allowed.targets);
    return (several ? Words::tr("But it allows %1, which attacks %2 at the same time.") : Words::tr("But it allows %1, which wins %2."))
        .arg(notation(study.after, study.allowed.move), namesOf(study.after, study.allowed.targets));
}

QString answer(const MoveStudy& study, ruby::Position position)
{
    if (!study.score || study.score->mate || study.line.size() < 2)
        return {};
    position.make(study.move);
    const MoveStudy reply(position, {study.line.begin() + 1, study.line.end()}, EngineScore{false, -study.score->value}, study.depth - 1);
    const std::vector<Idea> ideas = ideasOf(reply);
    if (ideas.empty() || ideas.front().weight < LeastReply)
        return {};
    return Words::tr("%1's best reply is %2, which %3.").arg(wordFor(study.them), notation(study.path[1], reply.move), ideas.front().brief);
}

QString surrender(const EngineLine& line, const EngineLine* other, const ruby::Position& position)
{
    if (other && !(other->score.mate && other->score.value < 0))
        return Words::tr("This allows checkmate in %1, which %2 avoids.")
            .arg(moves(-line.score.value), notation(position, ruby::parse_uci(position, other->moves.first().toStdString())));
    return other && other->score.value < line.score.value ? Words::tr("This allows checkmate in %1.").arg(moves(-line.score.value))
                                                          : Words::tr("Checkmate can no longer be stopped. This move holds out as long as possible.");
}
}

Explanation explain(const Game& game, const QList<EngineLine>& lines, qsizetype index, Explanation::Detail detail)
{
    const EngineLine& line = lines[index];
    const EngineLine* const other = bestOther(lines, index);
    const bool searched = isSearched(line);
    const auto position = positionOf(game);
    const std::vector<ruby::Move> moves = position ? movesOf(*position, searched ? line.moves : line.moves.first(1)) : std::vector<ruby::Move>();
    if (moves.empty())
        return {};
    if (searched && line.score.mate && line.score.value < 0)
        return {surrender(line, other, *position), true};
    MoveStudy study(*position, moves, searched ? std::optional(line.score) : std::nullopt, line.depth);
    Exchanges exchanges;
    study.dismiss([&](const Capture& danger) {
        return isHarmless(study, lines, [&](ruby::Position& then, ruby::Move) { return exchanges.winsOn(then, danger.move.to()); });
    });
    const ruby::Move rival = other ? ruby::parse_uci(study.before, other->moves.first().toStdString()) : ruby::Move::none();
    study.rivalled = searched && other && chanceOf(line.score) - chanceOf(other->score) < ClearlyWeaker;
    if (rival && study.threatened.move == rival)
        study.threatened = {};
    const ruby::Move strike = study.prevented.move;
    if (strike && isHarmless(study, lines, [&](ruby::Position& then, ruby::Move reply) { return reply != strike && exchanges.strikeOf(then, strike).move; }))
        study.prevented = {};
    const std::vector<Idea> ideas = ideasOf(study);
    if (ideas.empty())
        return {};
    const bool best = searched && other && chanceOf(line.score) - chanceOf(other->score) >= ClearlyWeaker;
    if (best && !ideas.front().tactical && ideas.front().weight < LeastForBest)
        return {};

    const Idea& main = ideas.front();
    const bool brief = detail == Explanation::Brief;
    const bool complete = !study.taken || (main.about & study.victim) || main.weight >= Decisive;
    QString reason = brief ? main.brief : main.full;
    if (!complete)
        reason = Words::tr("%1 and %2").arg(capture(study, brief), reason);
    QStringList text{sentence(reason)};
    if (detail == Explanation::Detailed)
        text << main.detail;
    const ruby::Bitboard told = main.about | (study.taken ? ruby::square_bb(study.victim) : 0);
    const auto second = std::find_if(ideas.begin() + 1, ideas.end(), [&](const Idea& idea) { return idea.weight >= LeastSecond && !(idea.about & told); });
    if (!brief && second != ideas.end() && main.weight < Decisive) {
        text << Words::tr("It also %1.").arg(second->full);
        if (detail == Explanation::Detailed)
            text << second->detail;
    }
    if (detail == Explanation::Detailed)
        text << answer(study, *position);
    text << warning(study) << comparison(study, line, other, detail == Explanation::Detailed);
    text.removeAll(QString());
    return {text.join(u' '), main.tactical};
}
