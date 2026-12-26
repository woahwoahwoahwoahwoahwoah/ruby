#include "GameTracker.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

using chess::Move;
using chess::Position;
using chess::Squares;
using chess::isWhite;
using chess::oriented;

namespace {
constexpr int GamesKept = 4;
constexpr int MovesReplaced = 4;
constexpr int PawnSteps = 2;
constexpr int MenLost = 2;
constexpr int MovesOfAMatch = 2;

int differences(const Squares& a, const Squares& b)
{
    int count = 0;
    for (int i = 0; i < 64; ++i)
        count += a[i] != b[i];
    return count;
}

bool findMoves(const Position& from, const Squares& goal, int count, QList<Move>& path)
{
    const int open = differences(from.squares, goal);
    if (count == 0)
        return open == 0;
    if (open > 4 * count)
        return false;
    for (const Move& move : from.moves()) {
        if (from.squares[move.from] == goal[move.from] && from.squares[move.to] == goal[move.to])
            continue;
        path << move;
        if (findMoves(from.after(move), goal, count - 1, path))
            return true;
        path.removeLast();
    }
    return false;
}

bool continueFrom(Game& game, qsizetype index, const Squares& seen, int count)
{
    QList<Move> path;
    if (!findMoves(game.line[index], seen, count, path))
        return false;
    game.line.resize(index + 1);
    game.moves.resize(index);
    for (const Move& move : path) {
        game.moves << move;
        game.line << game.now().after(move);
    }
    return true;
}

bool restartWithTurn(Game& game, bool white, const Squares& seen)
{
    Game other = game;
    Position start = game.now();
    if (start.whiteToMove != white)
        start.enPassant = -1;
    start.whiteToMove = white;
    other.line = {start};
    other.moves.clear();
    other.turnKnown = true;
    if (!start.fault().isEmpty() || !continueFrom(other, 0, seen, 1))
        return false;
    game = other;
    return true;
}

bool explain(Game& game, const Squares& seen)
{
    if (game.now().squares == seen)
        return true;
    if (!game.turnKnown)
        return restartWithTurn(game, true, seen) || restartWithTurn(game, false, seen);

    const qsizetype last = game.moves.size();
    const auto takenBack = [&](qsizetype from, qsizetype to) {
        for (qsizetype i = from; i >= std::max<qsizetype>(0, to); --i)
            if (continueFrom(game, i, seen, 0))
                return true;
        return false;
    };
    if (continueFrom(game, last, seen, 1) || takenBack(last - 1, last - 2) || continueFrom(game, last, seen, 2)
        || takenBack(last - 3, 0) || continueFrom(game, last, seen, 3))
        return true;
    for (qsizetype i = last - 1; i >= std::max<qsizetype>(0, last - MovesReplaced); --i)
        for (int count = 1; count <= 2; ++count)
            if (continueFrom(game, i, seen, count))
                return true;
    return restartWithTurn(game, !game.now().whiteToMove, seen);
}

bool laterOn(const Squares& before, const Squares& now)
{
    for (const bool white : {true, false}) {
        const auto men = [white](const Squares& squares) {
            return std::count_if(squares.begin(), squares.end(), [white](char c) { return c != '.' && isWhite(c) == white; });
        };
        const auto lost = men(before) - men(now);
        if (lost < 0 || lost > MenLost)
            return false;
        const char pawn = white ? 'P' : 'p';
        for (int to = 0; to < 64; ++to) {
            bool explained = now[to] != pawn;
            for (int from = 0; from < 64 && !explained; ++from) {
                const int steps = white ? from / 8 - to / 8 : to / 8 - from / 8;
                explained = before[from] == pawn && steps >= 0 && steps <= PawnSteps && std::abs(from % 8 - to % 8) <= steps;
            }
            if (!explained)
                return false;
        }
    }
    return true;
}

Squares menOf(Squares squares)
{
    std::ranges::sort(squares);
    return squares;
}

QList<int> tinted(const std::array<QRgb, 64>& ground)
{
    QList<int> result;
    for (const int shade : {0, 1}) {
        std::array<int, 32> squares;
        for (int i = 0, n = 0; i < 64; ++i)
            if ((i + i / 8) % 2 == shade)
                squares[n++] = i;
        const auto middle = [&](auto value) {
            std::array<int, 32> values;
            std::transform(squares.begin(), squares.end(), values.begin(), value);
            std::nth_element(values.begin(), values.begin() + 16, values.end());
            return values[16];
        };
        const int red = middle([&](int i) { return qRed(ground[i]); });
        const int green = middle([&](int i) { return qGreen(ground[i]); });
        const int blue = middle([&](int i) { return qBlue(ground[i]); });
        const auto distance = [&](int i) {
            return std::max({std::abs(qRed(ground[i]) - red), std::abs(qGreen(ground[i]) - green),
                             std::abs(qBlue(ground[i]) - blue)});
        };
        const int limit = std::max(18, 4 * middle(distance));
        for (const int i : squares)
            if (distance(i) > limit)
                result << i;
    }
    return result;
}

bool couldHaveMoved(const Squares& squares, int from, int to)
{
    const char piece = squares[to];
    const bool white = isWhite(piece);
    const char pawn = white ? 'P' : 'p';
    if ((piece | 0x20) == 'k' && from % 8 == 4 && from / 8 == to / 8 && std::abs(from - to) == 2)
        return true;
    for (const char mover : {piece, pawn}) {
        if (mover != piece && to / 8 != (white ? 0 : 7))
            continue;
        for (const char taken : {'.', white ? 'n' : 'N'}) {
            Position before;
            before.squares = squares;
            before.squares[from] = mover;
            before.squares[to] = taken;
            before.whiteToMove = white;
            const auto moves = before.moves();
            if (std::any_of(moves.begin(), moves.end(), [&](const Move& m) { return m.from == from && m.to == to; }))
                return true;
        }
    }
    return false;
}

std::optional<Move> tintedMove(const Squares& squares, std::array<QRgb, 64> ground, bool whiteBelow)
{
    if (!whiteBelow)
        std::reverse(ground.begin(), ground.end());
    const QList<int> marks = tinted(ground);
    if (marks.size() < 2 || marks.size() > 4)
        return {};
    std::optional<Move> found;
    for (const int from : marks) {
        if (squares[from] != '.')
            continue;
        for (int to : marks) {
            if (squares[to] == '.' && from % 8 == 4 && from / 8 == to / 8 && (to % 8 == 0 || to % 8 == 7))
                to = to % 8 ? to - 1 : to + 2;
            if (squares[to] == '.' || !couldHaveMoved(squares, from, to))
                continue;
            if (found && isWhite(squares[found->to]) != isWhite(squares[to]))
                return {};
            found = Move{from, to};
        }
    }
    return found;
}
}

int likelyMove(const Squares& squares)
{
    const Squares home = Position::initial().squares;
    int steps = 0, men = 0;
    for (int i = 0; i < 64; ++i) {
        const char piece = squares[i];
        const int advanced = piece == 'P' ? 6 - i / 8 : i / 8 - 1;
        men += piece != '.';
        if (piece == 'P' || piece == 'p')
            steps += advanced > 0 ? std::max(1, advanced - 1) : 0;
        else
            steps += piece != '.' && home[i] != piece;
    }
    const int lost = 32 - men;
    return std::max(1, int(std::lround(0.66 * steps + 0.88 * lost + 0.036 * lost * lost - 0.45)));
}

GameTracker::Match GameTracker::compare(const Squares& labels) const
{
    if (m_games.isEmpty())
        return Differs;
    const Game& game = m_games.first();
    const Squares& known = game.now().squares;
    const Squares seen = oriented(labels, game.whiteBelow);
    char missing = '.';
    for (int i = 0; i < 64; ++i)
        if (seen[i] != known[i] && (seen[i] != '.' || std::exchange(missing, known[i]) != '.'))
            return Differs;
    if (missing == '.')
        return Same;
    const bool toMove = !game.turnKnown || isWhite(missing) == game.now().whiteToMove;
    return toMove && isWhite(missing) == game.whiteBelow ? Held : Lifted;
}

bool GameTracker::follow(const Squares& labels, std::optional<bool> side)
{
    for (qsizetype i = 0; i < m_games.size(); ++i) {
        for (const bool below : {m_games[i].whiteBelow, !m_games[i].whiteBelow}) {
            Game game = m_games[i];
            const qsizetype played = game.moves.size();
            if ((side && *side != below) || !explain(game, oriented(labels, below)))
                continue;
            if (isStart(labels) && played >= MovesOfAMatch)
                game.match = ++m_matches;
            game.whiteBelow = below;
            m_games.removeAt(i);
            m_games.prepend(game);
            return true;
        }
    }
    return false;
}

GameTracker::Start GameTracker::begin(const Sight& sight, QString& fault)
{
    const Position initial = Position::initial();
    QList<Game> games, marked, later;
    for (const bool below : {true, false}) {
        if (sight.whiteBelow.value_or(below) != below)
            continue;
        const Squares squares = oriented(sight.labels, below);
        Game game;
        game.whiteBelow = below;
        if (squares == initial.squares) {
            game.line = {initial};
            game.turnKnown = true;
            games = {game};
            break;
        }
        Position position = Position::fromSquares(squares, true);
        position.fullmoves = likelyMove(squares);
        game.moveKnown = false;
        if (position.inCheck(false))
            position.whiteToMove = false;
        fault = position.fault();
        if (!fault.isEmpty())
            continue;
        game.turnKnown = position.inCheck(true) || position.inCheck(false);

        const auto last = tintedMove(squares, sight.ground, below);
        if (last) {
            const bool white = !isWhite(squares[last->to]);
            if (!game.turnKnown)
                position.whiteToMove = white;
            game.turnKnown = true;
            if (position.whiteToMove == white) {
                Position before = position;
                before.whiteToMove = !white;
                std::swap(before.squares[last->from], before.squares[last->to]);
                position.enPassant = before.after(*last).enPassant;
            }
        }
        game.line = {position};
        games << game;
        if (last)
            marked << game;
        if (std::any_of(m_games.begin(), m_games.end(), [&](const Game& known) {
                return known.whiteBelow == below && laterOn(known.now().squares, squares);
            }))
            later << game;
    }
    if (games.isEmpty())
        return Impossible;
    if (games.size() > 1 && marked.size() == 1)
        games = marked;
    if (games.size() > 1 && later.size() == 1)
        games = later;
    if (games.size() > 1)
        return SideUnknown;

    Game& game = games.first();
    const auto same = [&](const Game& known) { return oriented(sight.labels, known.whiteBelow) == known.now().squares; };
    const auto known = std::find_if(m_games.begin(), m_games.end(), [&](const Game& other) {
        return same(other) || laterOn(other.now().squares, game.now().squares);
    });
    const bool goesOn = known != m_games.end();
    const std::optional<Game> reread = std::exchange(m_reread, {});
    const std::optional<Game> before = goesOn ? std::optional(*known) : isStart(sight.labels) ? std::nullopt : reread;
    game.match = before ? before->match : ++m_matches;
    if (before && !game.moveKnown && (goesOn || menOf(before->now().squares) == menOf(game.now().squares))) {
        const int missed = goesOn ? likelyMove(game.now().squares) - likelyMove(before->now().squares) : 0;
        game.line.first().fullmoves = before->now().fullmoves + std::max(0, missed);
        game.moveKnown = before->moveKnown && (!goesOn || same(*before));
    }
    m_games.removeIf(same);
    m_games.prepend(game);
    if (m_games.size() > GamesKept)
        m_games.removeLast();
    return Begun;
}

void GameTracker::reread()
{
    m_reread = m_games.isEmpty() ? std::nullopt : std::optional(m_games.first());
    m_games.clear();
}

bool GameTracker::isStart(const Squares& labels)
{
    const Squares start = Position::initial().squares;
    return labels == start || oriented(labels, false) == start;
}

std::optional<bool> GameTracker::markedTurn(const Sight& sight) const
{
    if (m_games.isEmpty() || m_games.first().turnChosen)
        return {};
    const Game& game = m_games.first();
    const Position& now = game.now();
    const auto last = tintedMove(now.squares, sight.ground, game.whiteBelow);
    if (!last || now.inCheck(true) || now.inCheck(false))
        return {};
    return !isWhite(now.squares[last->to]);
}

bool GameTracker::setTurn(bool white, bool byHand)
{
    if (m_games.isEmpty())
        return false;
    Game& game = m_games.first();
    if (game.turnKnown && game.now().whiteToMove == white) {
        game.turnChosen |= byHand;
        return true;
    }
    Position position = game.now();
    position.whiteToMove = white;
    position.enPassant = -1;
    if (!position.fault().isEmpty())
        return false;
    game.line = {position};
    game.moves.clear();
    game.turnKnown = true;
    game.turnChosen = byHand;
    return true;
}

bool GameTracker::setMove(int number)
{
    if (m_games.isEmpty())
        return false;
    Game& game = m_games.first();
    const int change = number - game.now().fullmoves;
    if (game.line.first().fullmoves + change < 1)
        return false;
    for (Position& position : game.line)
        position.fullmoves += change;
    game.moveKnown = true;
    return true;
}
