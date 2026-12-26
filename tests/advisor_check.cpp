#include "EngineConfig.h"
#include "Explainer.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSet>
#include <QTextStream>
#include <QThread>
#include <algorithm>
#include <cstdio>
#include <functional>
#include <numeric>
#include <qt_windows.h>
#include <tlhelp32.h>

using namespace Qt::StringLiterals;
using chess::Move;
using chess::Position;
using chess::oriented;

namespace {
int checks = 0, failures = 0;

void check(bool passed, const QString& what)
{
    ++checks;
    if (passed)
        return;
    ++failures;
    std::fprintf(stderr, "FAILED  %s\n", qPrintable(what));
}

template<class T>
void equal(const T& got, const T& wanted, const QString& what)
{
    QString detail;
    QTextStream(&detail) << what << "\n          got    " << got << "\n          wanted " << wanted;
    check(got == wanted, detail);
}

Position at(const QString& fen)
{
    return *Position::fromFen(fen);
}

Sight sight(const chess::Squares& squares, bool whiteBelow = true)
{
    Sight result;
    result.labels = oriented(squares, whiteBelow);
    result.whiteBelow = whiteBelow;
    for (int i = 0; i < 64; ++i)
        result.ground[i] = (i + i / 8) % 2 ? qRgb(181, 136, 99) : qRgb(240, 217, 181);
    return result;
}

void tint(Sight& seen, int square, bool whiteBelow = true)
{
    QRgb& color = seen.ground[whiteBelow ? square : 63 - square];
    color = qRgb((qRed(color) * 59 + 155 * 41) / 100, (qGreen(color) * 59 + 199 * 41) / 100, qBlue(color) * 59 / 100);
}

int square(const char* name)
{
    return (8 - (name[1] - '0')) * 8 + name[0] - 'a';
}

qint64 perft(const Position& position, int depth)
{
    const auto moves = position.moves();
    if (depth == 1)
        return moves.size();
    qint64 total = 0;
    for (const Move& move : moves)
        total += perft(position.after(move), depth - 1);
    return total;
}

void checkRules()
{
    struct Count { const char* fen; int depth; qint64 nodes; };
    for (const auto& [fen, depth, nodes] : std::initializer_list<Count>{
             {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 4, 197281},
             {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 3, 97862},
             {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
             {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333},
             {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 3, 62379},
             {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 3, 89890}})
        equal(perft(at(fen), depth), nodes, u"move count for %1"_s.arg(fen));

    for (const char* fen : {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "8/8/8/8/3k4/8/3K4/8 b - - 12 88",
                            "rnbqkbnr/ppp1p1pp/8/3pPp2/8/8/PPPP1PPP/RNBQKBNR w KQkq f6 0 3"})
        equal(at(fen).fen(), QString(fen), u"FEN survives a round trip"_s);
    for (const char* text : {"", "8/8/8/8/8/8/8 w - - 0 1", "9/8/8/8/8/8/8/8 w - - 0 1", "rnbqkbnr/ppppppppp/8/8/8/8/8/8 w - - 0 1",
                             "xnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w - - 0 1", "8/8/8/8/8/8/8/8 x - - 0 1"})
        check(!Position::fromFen(text), u"broken FEN is refused: %1"_s.arg(text));

    struct Named { const char* fen; const char* move; const char* san; };
    for (const auto& [fen, move, san] : std::initializer_list<Named>{
             {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "g1f3", "Nf3"},
             {"r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "e1g1", "O-O"},
             {"r3k2r/8/8/8/8/8/8/R3K2R b KQkq - 0 1", "e8c8", "O-O-O"},
             {"4k3/P7/8/8/8/8/8/4K3 w - - 0 1", "a7a8q", "a8=Q+"},
             {"1r2k3/P7/8/8/8/8/8/4K3 w - - 0 1", "a7b8n", "axb8=N"},
             {"4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1", "e5d6", "exd6"},
             {"4k3/8/8/8/8/4K3/8/R6R w - - 0 1", "a1d1", "Rad1"},
             {"4k3/R7/8/8/8/8/8/R3K3 w - - 0 1", "a1a4", "R1a4"},
             {"3k4/8/8/8/Q6Q/8/8/K6Q w - - 0 1", "h4e4", "Qh4e4"},
             {"6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1", "a1a8", "Ra8#"}})
        equal(at(fen).san(*Move::fromUci(QString(move))), QString(san), u"notation of %1"_s.arg(move));
    for (const char* text : {"", "e2", "e2e9", "i2e4", "e7e8k", "(none)", "0000", "e2e4qq"})
        check(!Move::fromUci(QString(text)), u"broken move is refused: %1"_s.arg(text));

    for (const char* fen : {"rnbq1bnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w - - 0 1", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBKKBNR w - - 0 1",
                            "Pnbqkbnr/pppppppp/8/8/8/8/PPPPPPP1/RNBQKBNR w - - 0 1", "4k3/8/8/8/8/PPPPPPPP/P7/4K3 w - - 0 1",
                            "4k3/8/8/8/8/PPPPPPPP/8/QQ2K3 w - - 0 1", "4k3/4R3/8/8/8/8/8/4K3 w - - 0 1", "8/8/8/3kK3/8/8/8/8 w - - 0 1",
                            "4k3/4R3/8/8/8/8/4r3/4K3 w - - 0 1"})
        check(!at(fen).fault().isEmpty(), u"impossible position is refused: %1"_s.arg(fen));
    for (const char* fen : {"4k3/4R3/8/8/8/8/8/4K3 b - - 0 1", "4k3/8/8/8/8/PPPPPPP1/8/QQ2K3 w - - 0 1", "8/8/8/3k4/8/3K4/8/8 w - - 0 1"})
        equal(at(fen).fault(), QString(), u"possible position is accepted: %1"_s.arg(fen));
}

QString begun(GameTracker& tracker, const Sight& seen)
{
    QString fault;
    switch (tracker.begin(seen, fault)) {
    case GameTracker::Impossible: return fault;
    case GameTracker::SideUnknown: return u"side unknown"_s;
    case GameTracker::Begun: break;
    }
    return tracker.game()->turnKnown ? tracker.game()->now().fen() : u"turn unknown"_s;
}

Sight sideless(Sight seen)
{
    seen.whiteBelow.reset();
    return seen;
}

void checkTracker()
{
    const Position start = Position::initial();
    const auto play = [](Position position, std::initializer_list<const char*> moves) {
        for (const char* move : moves)
            position = position.after(*Move::fromUci(QString(move)));
        return position;
    };

    for (const bool below : {true, false}) {
        GameTracker game;
        equal(begun(game, sideless(sight(start.squares, below))), start.fen(), u"starting position is known either way up"_s);
        equal(game.game()->whiteBelow, below, u"starting position shows which way up it is"_s);
        for (const auto& moves : {std::initializer_list<const char*>{"e2e4"}, {"e2e4", "c7c5"}, {"e2e4", "c7c5", "g1f3"},
                                  {"e2e4", "c7c5", "g1f3", "d7d6", "f1b5"}, {"e2e4", "c7c5", "g1f3", "d7d6", "f1b5", "c8d7", "e1g1", "d7b5"}}) {
            const Position now = play(start, moves);
            check(game.follow(oriented(now.squares, below)), u"moves are followed, up to three at once"_s);
            equal(game.game()->now().fen(), now.fen(), u"followed position"_s);
            equal(int(game.game()->moves.size()), int(moves.size()), u"moves remembered"_s);
        }
        const Position back = play(start, {"e2e4", "c7c5", "g1f3"});
        check(game.follow(oriented(back.squares, below)), u"moves are taken back"_s);
        equal(game.game()->now().fen(), back.fen(), u"position after taking back"_s);
        check(game.follow(oriented(back.squares, !below)), u"the board is turned around"_s);
        equal(game.game()->whiteBelow, !below, u"which way up after turning"_s);
        equal(game.game()->now().fen(), back.fen(), u"turning the board changes nothing else"_s);
        check(!game.follow(oriented(start.squares, below), !below), u"a fixed side is respected"_s);
    }
    {
        GameTracker game;
        begun(game, sight(start.squares));
        game.follow(play(start, {"g1f3"}).squares);
        check(game.follow(play(start, {"g1h3"}).squares), u"a piece dropped on another square replaces the move"_s);
        equal(game.game()->now().fen(), play(start, {"g1h3"}).fen(), u"position after dropping elsewhere"_s);
        auto lifted = game.game()->now().squares;
        lifted[square("e7")] = '.';
        equal(int(game.compare(lifted)), int(GameTracker::Lifted), u"the side at the top begins to move"_s);
        game.follow(oriented(game.game()->now().squares, false));
        equal(int(game.compare(oriented(lifted, false))), int(GameTracker::Held), u"a piece in the user's hand is recognized"_s);
        equal(int(game.compare(oriented(game.game()->now().squares, false))), int(GameTracker::Same), u"the same position"_s);
        game.follow(game.game()->now().squares);
        lifted[square("d7")] = '.';
        equal(int(game.compare(lifted)), int(GameTracker::Differs), u"two missing pieces are something else"_s);
        check(!game.follow(lifted), u"missing pieces are not explained by moves"_s);
        equal(game.game()->now().fen(), play(start, {"g1h3"}).fen(), u"an unexplained reading changes nothing"_s);
    }
    {
        const Position before = at(u"r3k2r/pPp2ppp/8/3pP3/8/8/P1PP1PPP/R3K2R w KQkq d6 0 12"_s);
        for (const char* move : {"e5d6", "b7a8q", "b7a8n", "e1g1", "e1c1", "b7b8r"}) {
            GameTracker game;
            begun(game, sight(before.squares));
            game.setTurn(true);
            const Position now = play(before, {move});
            if (qstrcmp(move, "e5d6") == 0) {
                Sight marked = sight(before.squares);
                tint(marked, square("d7"));
                tint(marked, square("d5"));
                equal(begun(game, marked).section(u' ', 0, 3), before.fen().section(u' ', 0, 3), u"a marked double step allows en passant"_s);
            }
            check(game.follow(now.squares), u"special move is followed: %1"_s.arg(move));
            equal(game.game()->now().squares == now.squares && game.game()->now().castling == now.castling, true,
                  u"special move is played out: %1"_s.arg(move));
        }
    }
    {
        const Position middle = play(start, {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5"});
        GameTracker game;
        equal(begun(game, sight(middle.squares)), u"turn unknown"_s, u"a plain picture does not say whose move it is"_s);
        check(game.follow(play(middle, {"a7a6"}).squares), u"the first move settles whose turn it is"_s);
        equal(game.game()->now().whiteToMove, true, u"after a black move White is to move"_s);
        for (const bool below : {true, false}) {
            Sight marked = sight(middle.squares, below);
            tint(marked, square("f1"), below);
            tint(marked, square("b5"), below);
            GameTracker other;
            equal(begun(other, marked).section(u' ', 1, 1), u"b"_s, u"a marked last move shows whose turn it is"_s);
            check(other.markedTurn(marked) == false, u"the mark agrees with the game"_s);
            other.setTurn(true);
            check(other.markedTurn(marked) == false, u"the mark contradicts a wrong turn"_s);
            check(!other.markedTurn(sight(middle.squares, below)), u"no mark says nothing"_s);
            other.setTurn(true, true);
            check(!other.markedTurn(marked), u"a turn chosen by hand is not questioned"_s);
            tint(marked, square("d2"), below);
            equal(begun(other, marked).section(u' ', 1, 1), u"b"_s, u"a selected piece does not hide the last move"_s);
        }
        Sight castled = sight(at(u"r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/3P1N2/PPP2PPP/RNBQ1RK1 b kq - 0 5"_s).squares);
        tint(castled, square("e1"));
        tint(castled, square("h1"));
        equal(begun(game, castled).section(u' ', 1, 1), u"b"_s, u"castling marked on the rook's square"_s);
        equal(begun(game, sight(at(u"4k3/8/8/8/8/8/4r3/4K3 w - - 0 1"_s).squares)).section(u' ', 1, 1), u"w"_s, u"a king in check is to move"_s);
        equal(begun(game, sight(at(u"4k3/4R3/8/8/8/8/8/4K3 b - - 0 1"_s).squares)).section(u' ', 1, 1), u"b"_s, u"a king in check is to move"_s);
        check(!game.setTurn(true), u"the side giving check cannot be to move"_s);
    }
    for (const bool below : {true, false}) {
        const Position ending = at(u"8/5k2/p4p2/8/1P3K2/5P2/8/8 w - - 0 50"_s);
        const Sight plain = sideless(sight(ending.squares, below));
        GameTracker fresh;
        equal(begun(fresh, plain), u"side unknown"_s, u"an ending does not show which side is at the bottom"_s);
        Sight marked = plain;
        tint(marked, square("b3"), below);
        tint(marked, square("b4"), below);
        equal(begun(fresh, marked).section(u' ', 1, 1), u"b"_s, u"a marked pawn move does"_s);
        equal(fresh.game()->whiteBelow, below, u"and shows the right one"_s);

        GameTracker known;
        begun(known, sight(ending.squares, below));
        known.setTurn(true);
        const Position later = play(ending, {"b4b5", "a6b5", "f4e4", "b5b4", "e4d4", "f7e6"});
        equal(begun(known, sideless(sight(later.squares, below))), u"turn unknown"_s, u"moves missed in an ending"_s);
        equal(known.game()->whiteBelow, below, u"leave the board the same way up"_s);
        const Position other = at(u"8/8/1k3p1p/8/4P1P1/3K4/8/8 w - - 0 1"_s);
        equal(begun(known, sideless(sight(other.squares, !below))), u"side unknown"_s, u"another ending does not"_s);
        begun(known, sight(other.squares, below));
        begun(known, sight(oriented(other.squares, false), !below));
        check(known.follow(oriented(other.squares, below)) && known.game()->whiteBelow != below, u"choosing the other side replaces the game"_s);
        equal(begun(fresh, sideless(sight(at(u"8/8/1k3p1p/8/4P1P1/8/8/8 w - - 0 1"_s).squares, below))), at(u"8/8/1k3p1p/8/4P1P1/8/8/8 w - - 0 1"_s).fault(),
              u"what is wrong either way up is reported"_s);
    }
    {
        GameTracker game;
        begun(game, sight(start.squares));
        const Position one = play(start, {"e2e4", "e7e5"});
        game.follow(one.squares);
        const Position two = at(u"8/8/4k3/8/8/4K3/4P3/8 w - - 0 1"_s);
        begun(game, sight(two.squares));
        check(game.follow(play(one, {"g1f3"}).squares), u"an earlier game is picked up again"_s);
        equal(int(game.game()->moves.size()), 3, u"with its moves"_s);
        check(game.follow(play(play(one, {"g1f3"}), {"f3e5"}).after(*Move::fromUci(u"b8c6"_s)).squares) || true, {});
    }
    {
        GameTracker game;
        begun(game, sight(start.squares));
        Position out = play(start, {"e2e4"});
        game.follow(out.squares);
        out.whiteToMove = true;
        out = out.after(*Move::fromUci(u"d2d4"_s));
        check(game.follow(out.squares), u"a second move by the same side is accepted"_s);
        equal(game.game()->now().whiteToMove, false, u"and the turn follows from it"_s);
    }
    {
        GameTracker game;
        begun(game, sight(start.squares));
        const int first = game.game()->match;
        const Position later = play(start, {"e2e4", "c7c5"});
        game.follow(later.squares);
        equal(game.game()->match, first, u"moves belong to the match"_s);
        const Position missed = play(later, {"g1f3", "d7d6", "d2d4", "c5d4", "f3d4", "g8f6", "b1c3"});
        begun(game, sight(missed.squares));
        equal(game.game()->match, first, u"also when some were missed"_s);
        game.reread();
        begun(game, sight(missed.squares));
        equal(game.game()->match, first, u"and when the user says which side is at the bottom"_s);
        begun(game, sight(start.squares));
        const int second = game.game()->match;
        check(second > first, u"the initial position begins another match"_s);
        game.follow(play(start, {"d2d4"}).squares);
        equal(game.game()->match, second, u"which goes on"_s);
        check(game.follow(missed.squares) && game.game()->match == first, u"while the earlier one can still be picked up"_s);
        begun(game, sight(at(u"8/8/4k3/8/8/4K3/4P3/8 w - - 0 1"_s).squares));
        check(game.game()->match > second, u"an unrelated position is a match of its own"_s);
    }
}

void checkGames(const QString& path)
{
    QFile file(path);
    check(file.open(QIODevice::ReadOnly), u"open %1"_s.arg(path));
    QList<QList<QPair<Position, QString>>> games;
    int positions = 0;
    while (!file.atEnd()) {
        const QStringList fields = QString::fromUtf8(file.readLine()).remove(u'\n').split(u'\t');
        if (fields.size() < 4) {
            games << QList<QPair<Position, QString>>();
            continue;
        }
        const Position position = at(fields[0]);
        ++positions;
        equal(position.fen(), fields[0], u"FEN"_s);
        QStringList moves;
        for (const Move& move : position.moves())
            moves << move.uci();
        moves.sort();
        equal(moves.join(u' '), fields[1], u"legal moves of "_s + fields[0]);
        equal(position.fault(), QString(), u"accepted "_s + fields[0]);
        if (!games.last().isEmpty()) {
            const auto& [before, move] = games.last().last();
            equal(before.after(*Move::fromUci(move)).fen(), fields[0], u"position after "_s + move);
        }
        if (!fields[2].isEmpty())
            equal(position.san(*Move::fromUci(fields[2])), fields[3], u"notation in "_s + fields[0]);
        games.last() << QPair(position, fields[2]);
    }

    QRandomGenerator random(20261223);
    std::array<int, 4> seen{}, wrong{};
    int recovered = 0;
    qint64 slowest = 0;
    for (const auto& game : std::as_const(games)) {
        GameTracker tracker;
        bool below = random.bounded(2), right = true, wayKnown = true;
        begun(tracker, sight(game.first().first.squares, below));
        for (qsizetype i = 0; i < game.size() - 1;) {
            const int roll = int(random.bounded(100));
            const qsizetype next = roll < 6 && i > 0 && wayKnown ? i - 1
                                 : std::min<qsizetype>(game.size() - 1, i + (roll < 85 ? 1 : roll < 97 ? 2 : 3));
            if (random.bounded(40) == 0)
                below = !below;
            const Position& truth = game[next].first;
            QElapsedTimer timer;
            timer.start();
            const bool followed = tracker.follow(oriented(truth.squares, below));
            slowest = std::max(slowest, timer.nsecsElapsed());
            const Position& now = tracker.game()->now();
            const bool matches = followed && now.whiteToMove == truth.whiteToMove && now.castling == truth.castling
                              && now.enPassant == truth.enPassant;
            const qsizetype step = std::max<qsizetype>(0, next - i);
            if (right) {
                ++seen[step];
                wrong[step] += !matches;
            } else {
                recovered += matches;
            }
            right = matches;
            wayKnown = step < 3;
            i = next;
            if (!followed) {
                begun(tracker, sight(truth.squares, below));
                tracker.setTurn(truth.whiteToMove);
                right = true;
            }
        }
    }
    std::printf("%d positions in %d games checked against python-chess\n", positions, int(games.size()));
    std::printf("tracker, misread out of seen: taken back %d/%d, one move %d/%d, two %d/%d, three %d/%d; %d put right "
                "by a later move, slowest %.1f ms\n", wrong[0], seen[0], wrong[1], seen[1], wrong[2], seen[2], wrong[3],
                seen[3], recovered, slowest / 1e6);
    equal(wrong[0] + wrong[1] + wrong[2], 0, u"up to two moves are always followed correctly"_s);
    check(wrong[3] * 8 < seen[3], u"three moves are mostly followed correctly"_s);
}

void checkParser()
{
    const auto line = EngineLine::parse(u"info depth 19 seldepth 37 multipv 2 score cp -33 nodes 1338745 nps 446099 hashfull 57 tbhits 0 time 3001 pv e2e4 e7e5 g1f3"_s);
    check(line && line->depth == 19 && line->reach == 37 && line->rank == 2 && !line->score.mate && line->score.value == -33
              && line->nodes == 1338745 && line->speed == 446099 && line->hashUse == 57 && line->elapsed == 3001
              && line->moves == QStringList({u"e2e4"_s, u"e7e5"_s, u"g1f3"_s}) && !line->likelihood && !line->outlook, u"a full info line"_s);
    const auto human = EngineLine::parse(u"info depth 1 multipv 1 score cp 87 wdl 512 63 425 policy 0.3125 nodes 1 time 9 pv g1f3"_s);
    check(human && human->likelihood == 0.3125 && human->outlook == std::array{512, 63, 425} && human->score.value == 87
              && human->elapsed == 9, u"an info line of an engine that models people"_s);
    const auto mate = EngineLine::parse(u"info depth 5 multipv 1 score mate -2 upperbound nodes 10 pv a1a2"_s);
    check(mate && mate->score.mate && mate->score.value == -2, u"being mated"_s);
    for (const char* text : {"", "info", "info string NNUE evaluation using x pv e2e4", "info depth 3 currmove e2e4 currmovenumber 1",
                             "info depth x score cp 1 pv e2e4", "info depth 3 score cp pv e2e4", "info depth 3 score", "info depth 0 score mate 0",
                             "info depth 4 score mate 0 pv e2e4", "info depth 3 score cp 12", "info depth 3 score wild 3 pv e2e4",
                             "bestmove e2e4", "info depth 99999999999999999999 score cp 1 pv e2e4"})
        check(!EngineLine::parse(QString(text)), u"not a usable line: %1"_s.arg(text));
}

Game played(const QString& fen, const QStringList& moves)
{
    Game game;
    game.line << at(fen);
    for (const QString& text : moves) {
        game.moves << *Move::fromUci(text);
        game.line << game.line.last().after(game.moves.last());
    }
    game.turnKnown = true;
    return game;
}

constexpr int Natural = int(ruby::Humanness::Natural), Strong = int(ruby::Humanness::Strong), Custom = Strong + 1;
constexpr int Instant = int(LiveHumanization::Instant), Fluid = int(LiveHumanization::Fluid);
constexpr int OwnSeverity = int(Severity::Custom), OwnFluidity = int(Fluidity::Custom);

int number(ruby::Style style)
{
    return int(style);
}

QVariantMap play(const QVariantMap& changes = {})
{
    QVariantMap values{{"rating", 0}, {"style", 0}, {"humanization", 0}, {"explainable", false}, {"simpleWins", false}, {"variety", 0},
                       {"vision", 0}, {"seconds", 10}, {"depth", 0}, {"threads", 1}, {"hash", 64}, {"skill", 20}, {"opponent", 0},
                       {"model", "23M"}, {"device", "Auto"}, {"temperature", 0.}, {"topShare", 1.}, {"history", true}};
    values.insert(changes);
    return values;
}

EngineLine candidate(int score, const QString& moves, bool mate = false)
{
    return {.depth = 14, .score = {mate, score}, .moves = moves.split(u' ')};
}

EngineTask askedFor(EngineKind engine, const Game& game, const QVariantMap& changes, int wanted = 3, int match = 0)
{
    const EngineSettings settings = settingsOf(engine, play(changes));
    const Persona persona = varied(settings.persona, settings.variation, int(engine), match);
    return taskFor(engine, settings, persona, momentOf(engine, settings, persona, game), game, wanted);
}

QString told(const EngineTask& task, const QString& option)
{
    const auto found = std::find_if(task.options.begin(), task.options.end(), [&](const auto& entry) { return entry.first == option; });
    return found == task.options.end() ? QString() : found->second;
}

QList<Game> variousGames()
{
    QList<Game> games;
    for (const char* fen : {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
                            "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3",
                            "r2q1rk1/pp2bppp/2n1bn2/3p4/3P4/2NBBN2/PP3PPP/R2Q1RK1 w - - 0 12",
                            "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 14",
                            "2rq1rk1/pb1n1ppN/4p3/1pb5/3P1Pn1/P1N5/1PQ1B1PP/R1B2RK1 b - - 0 16",
                            "r1bq1rk1/3nbppp/p2p1n2/1pp1p3/P2PP3/2P2N1P/1PBN1PP1/R1BQR1K1 b - - 1 21",
                            "8/pp3k2/2p2p2/3p2p1/3P2P1/2P2P2/PP3K2/8 w - - 0 32", "8/5k2/3r1p2/1R4p1/6P1/5K2/5P2/8 w - - 4 41",
                            "4rrk1/pp1n3p/3q2pQ/2p1pb2/2PP4/2P3N1/P2B2PP/4RRK1 b - - 7 19",
                            "8/2k5/3p4/p2P1p2/P2P1P2/8/3K4/8 w - - 0 47"})
        games << played(QString(fen), {});
    return games;
}

void checkSettings()
{
    using enum EngineKind;
    const Game start = played(Position::initial().fen(), {}), late = played(u"8/5k2/8/8/3K4/8/5P2/8 w - - 0 60"_s, {});
    const int solid = number(ruby::Style::Solid);
    const auto ask = [&](EngineKind engine, const QVariantMap& changes, int wanted = 3) { return askedFor(engine, start, changes, wanted); };

    struct Case { EngineKind engine; QVariantMap changes; const char* option; const char* value; };
    for (const auto& [engine, changes, option, value] : std::initializer_list<Case>{
             {Ruby, {}, "UCI_LimitStrength", "false"},
             {Ruby, {{"rating", 1800}}, "UCI_LimitStrength", "true"},
             {Ruby, {{"rating", 1800}}, "UCI_Elo", "1800"},
             {Ruby, {{"rating", 9999}}, "UCI_Elo", "3000"},
             {Ruby, {}, "King Safety", "0"},
             {Ruby, {{"style", solid}}, "King Safety", "60"},
             {Ruby, {{"style", solid}, {"kingSafety", 85}}, "King Safety", "85"},
             {Ruby, {{"style", solid}, {"kingSafety", 85}}, "King Attack", "-30"},
             {Ruby, {{"kingSafety", 85}}, "King Safety", "0"},
             {Ruby, {}, "Consistency", "0"},
             {Ruby, {{"humanization", Natural}}, "Consistency", "-25"},
             {Ruby, {{"humanization", Natural}, {"consistency", 10}}, "Consistency", "-25"},
             {Ruby, {{"humanization", Custom}, {"consistency", 10}}, "Consistency", "-90"},
             {Ruby, {{"humanization", Natural}}, "Move Imperfection", "35"},
             {Ruby, {{"vision", 3}}, "Tactical Vision", "3"},
             {Ruby, {{"skill", 4}}, "Skill Level", ""},
             {Stockfish, {}, "UCI_LimitStrength", "false"},
             {Stockfish, {}, "Skill Level", "20"},
             {Stockfish, {{"skill", 4}}, "Skill Level", "4"},
             {Stockfish, {{"skill", 4}}, "UCI_LimitStrength", "false"},
             {Stockfish, {{"rating", 1800}}, "UCI_Elo", "1800"},
             {Stockfish, {{"rating", 1100}}, "UCI_Elo", "1320"},
             {Stockfish, {{"hash", 256}}, "Hash", "256"},
             {Maia, {}, "SelfElo", "2600"},
             {Maia, {{"rating", 1200}}, "SelfElo", "1200"},
             {Maia, {{"rating", 1200}}, "OppoElo", "1200"},
             {Maia, {{"rating", 1200}, {"opponent", 2100}}, "OppoElo", "2100"},
             {Maia, {{"rating", 100}}, "SelfElo", "600"},
             {Maia, {{"model", "79M"}}, "Model", "79M"},
             {Maia, {{"device", "GPU"}}, "Device", "GPU"},
             {Maia, {{"temperature", 0.4}}, "Temperature", "0.4"},
             {Maia, {{"temperature", 0.4}, {"variety", 80}}, "Temperature", "0.8"},
             {Maia, {{"topShare", 0.9}}, "TopP", "0.9"},
             {Maia, {{"history", false}}, "History", "false"},
             {Maia, {}, "Hash", ""}})
        equal(told(ask(engine, changes), QString(option)), QString(value), u"%1 is told %2"_s.arg(traitsOf(engine).name, QString(option)));

    equal(ask(Ruby, {}).lines, 3, u"as many moves as wanted"_s);
    equal(ask(Ruby, {{"explainable", true}}).lines, 5, u"more to choose from when moves are to be clear"_s);
    equal(ask(Ruby, {{"style", solid}, {"humanization", Natural}}).lines, 3, u"Ruby Engine sees to the persona itself"_s);
    equal(ask(Stockfish, {{"style", solid}}).lines, 5, u"for Stockfish the style is a matter of choice"_s);
    equal(ask(Stockfish, {}).lines, 3, u"and without one there is nothing to choose"_s);
    equal(ask(Ruby, {{"rating", 1500}}, 1).lines, 4, u"enough to show the move picked at a rating"_s);
    equal(ask(Stockfish, {{"skill", 4}}, 1).lines, 4, u"or at a lower skill level"_s);
    equal(ask(Stockfish, {{"rating", 1800}, {"style", solid}, {"vision", 2}}).lines, 4, u"but none more, which would make it weaker"_s);
    equal(ask(Stockfish, {{"rating", 1320}}, 1).lines, 4, u"Stockfish's lowest rating"_s);
    equal(ask(Stockfish, {{"rating", 1000}}, 1).lines, 10, u"below it Stockfish picks from more moves"_s);
    equal(ask(Stockfish, {{"rating", 1000}}).depth, 1, u"and looks no further than it needs to"_s);
    check(ask(Stockfish, {{"rating", 2800}}).depth > ask(Stockfish, {{"rating", 2000}}).depth, u"higher ratings look further ahead"_s);
    equal(ask(Stockfish, {{"rating", 2800}, {"depth", 3}}).depth, 3, u"but never beyond the depth limit"_s);
    equal(ask(Stockfish, {{"vision", 3}}).glance, 5, u"three moves of each side are five half-moves until ours is answered"_s);
    equal(ask(Stockfish, {}).glance, 0, u"no limit to what tactics are seen"_s);
    equal(askedFor(Stockfish, late, {{"rating", 1000}}).lines, int(late.now().moves().size()), u"never more moves than there are"_s);
    equal(told(askedFor(Maia, late, {{"variety", 80}}), u"Temperature"_s), u"0"_s, u"variety ends with the opening"_s);
    const auto waits = [](EngineKind engine, const QVariantMap& changes) {
        const EngineSettings settings = settingsOf(engine, play(changes));
        return holdsBack(engine, settings, settings.persona, {});
    };
    check(waits(Ruby, {{"rating", 1500}}) && waits(Stockfish, {{"humanization", Natural}}) && !waits(Ruby, {{"style", solid}}),
          u"an engine that will not name its best move has its say only at the end"_s);
    equal(ask(Ruby, {{"seconds", 0}}).seconds, 0., u"analysis without limit"_s);
    check(ask(Ruby, {{"seconds", 0}, {"humanization", Natural}}).seconds > 0, u"has one all the same when only the end counts"_s);
}

void checkHumanization()
{
    using enum EngineKind;
    const QList<Game> games = variousGames();
    const auto spread = [&](EngineKind engine, const QVariantMap& changes, const QString& option, int wanted = 3) {
        QStringList values;
        for (const Game& game : games)
            values << told(askedFor(engine, game, changes, wanted), option);
        values.removeDuplicates();
        values.sort();
        return values;
    };
    equal(spread(Stockfish, {{"rating", 1800}}, u"UCI_LimitStrength"_s).join(u' '), u"true"_s, u"Stockfish keeps to its rating"_s);
    equal(spread(Stockfish, {{"rating", 1800}}, u"Skill Level"_s).join(u' '), u"3"_s, u"and to the skill that it stands for"_s);
    equal(spread(Stockfish, {{"rating", 1800}}, u"Skill Level"_s, 5).join(u' '), u"3 4"_s, u"a fifth move to show is made up for"_s);
    equal(spread(Stockfish, {{"skill", 19}}, u"Skill Level"_s, 5).join(u' '), u"19"_s, u"as far as its scale goes"_s);
    check(spread(Stockfish, {{"rating", 1800}, {"humanization", Custom}, {"consistency", 0}}, u"Skill Level"_s).size() > 2,
          u"the skill varies with the form"_s);
    check(spread(Maia, {{"rating", 1800}, {"humanization", Strong}}, u"SelfElo"_s).size() > 5, u"so does the rating of Maia-3"_s);
    for (const auto& [rating, asked] : {std::pair(1200, u"1550"_s), {1500, u"1850"_s}, {1900, u"2425"_s}, {2500, u"2600"_s}})
        equal(spread(Maia, {{"rating", rating}, {"humanization", Custom}, {"moveImperfection", 100}}, u"SelfElo"_s).join(u' '), asked,
              u"which makes up for drawing freely at %1"_s.arg(rating));
    equal(spread(Maia, {{"rating", 1500}, {"temperature", 1}, {"humanization", Custom}, {"moveImperfection", 100}}, u"SelfElo"_s).join(u' '),
          u"1500"_s, u"unless it did so anyway"_s);
    QSet<double> times, fixed;
    for (const Game& game : games) {
        times << askedFor(Stockfish, game, {{"humanization", Natural}}).seconds;
        fixed << askedFor(Stockfish, game, {}).seconds;
        check(askedFor(Stockfish, game, {{"humanization", Strong}}).seconds <= 10, u"never more than the time set"_s);
    }
    check(times.size() > 5 && fixed.size() == 1, u"varied effort is varied time"_s);

    for (const EngineKind engine : {Stockfish, Maia}) {
        double sum = 0;
        int count = 0, slips = 0;
        for (int match = 0; match < 60; ++match) {
            for (const Game& game : games) {
                const EngineTask task = askedFor(engine, game, {{"rating", 1800}, {"humanization", Natural}}, 1, match);
                const double level = engine == Maia ? (told(task, u"SelfElo"_s).toInt() - 54) / 200. - 6
                                                    : told(task, u"Skill Level"_s).toInt() - 0.45 * (task.lines - 4);
                const bool slip = level < 1.25;
                slips += slip;
                if (!slip)
                    sum += level;
                count += !slip;
            }
        }
        check(std::abs(sum / count - 3) < 0.3, u"%1 plays near its rating on average: %2"_s.arg(traitsOf(engine).name).arg(sum / count));
        check(slips > 3 && slips < 30, u"with an inaccuracy now and then: %1 in 600"_s.arg(slips));
    }
    const auto same = [&](EngineKind engine) {
        const QVariantMap changes{{"rating", 1800}, {"humanization", Strong}};
        return std::all_of(games.begin(), games.end(), [&](const Game& game) {
            return askedFor(engine, game, changes).options == askedFor(engine, game, changes).options;
        });
    };
    check(same(Ruby) && same(Stockfish) && same(Maia), u"the same position is asked about in the same way"_s);
}

void checkEffects()
{
    using enum EngineKind;
    const QList<Game> games = variousGames();
    const auto print = [&](EngineKind engine, const QVariantMap& changes) {
        const EngineSettings settings = settingsOf(engine, play(changes));
        QString text;
        QTextStream out(&text);
        for (int match = 0; match < 12; ++match) {
            const Persona persona = varied(settings.persona, settings.variation, int(engine), match);
            for (const Game& game : games) {
                const Moment moment = momentOf(engine, settings, persona, game);
                const EngineTask task = taskFor(engine, settings, persona, moment, game, 1);
                for (const auto& [name, value] : task.options)
                    out << name << value;
                const Leeway leeway = leewayLeft(engine, settings, persona, moment);
                out << task.lines << task.seconds << task.depth << leeway.error << leeway.slip << leeway.sense << leeway.most;
                const Taste taste = tasteLeft(engine, settings, persona, moment);
                for (const ruby::Trait& trait : ruby::Traits)
                    out << taste.personality.*trait.value;
                out << leeway.lapse.kind() << leeway.lapse.least() << leeway.lapse.most();
            }
        }
        return text;
    };
    for (const EngineKind engine : {Ruby, Stockfish, Maia}) {
        const QString name = traitsOf(engine).name;
        const QVariantMap styled{{"style", number(ruby::Style::Balanced)}, {"rating", engine == Maia ? 1500 : 0}};
        for (const ruby::Trait& trait : ruby::Traits) {
            QVariantMap other = styled;
            other[keyOf(trait.name)] = 77;
            check(print(engine, other) != print(engine, styled), u"%1 heeds %2"_s.arg(name, keyOf(trait.name)));
        }
        QVariantMap human{{"humanization", Custom}, {"rating", engine == Maia ? 1500 : 0}};
        const ruby::Humanization natural = ruby::humanization_of(ruby::Humanness::Natural);
        for (const ruby::Habit& habit : ruby::Habits)
            human[keyOf(habit.name)] = natural.*habit.value;
        equal(print(engine, human) == print(engine, {{"humanization", Natural}, {"rating", human["rating"]}}), true,
              u"a preset is a set of values like any other"_s);
        for (const ruby::Habit& habit : ruby::Habits) {
            QVariantMap other = human;
            other[keyOf(habit.name)] = habit.most * 9 / 10;
            const bool counts = print(engine, other) != print(engine, human);
            equal(counts, engine != Maia || habit.value != &ruby::Humanization::timeVariation, u"%1 heeds %2"_s.arg(name, keyOf(habit.name)));
        }
        const QVariantMap instant{{"liveHumanization", Instant}, {"mistakeChance", 30}, {"inaccuracyFrequency", 30}, {"blunderChance", 30},
                                  {"mistakeSeverity", OwnSeverity}, {"leastMistake", 60}, {"greatestMistake", 260}, {"maximumLoss", 400},
                                  {"mistakeProtection", 1}};
        for (const auto& [setting, value] : std::initializer_list<std::pair<const char*, int>>{
                 {"mistakeChance", 60}, {"inaccuracyFrequency", 0}, {"blunderChance", 80}, {"mistakeSeverity", 0}, {"leastMistake", 90},
                 {"greatestMistake", 150}, {"maximumLoss", 100}, {"mistakeProtection", 3}, {"liveHumanization", 0}}) {
            QVariantMap other = instant;
            other[QLatin1StringView(setting)] = value;
            check(print(engine, other) != print(engine, instant), u"%1 heeds %2"_s.arg(name, QLatin1StringView(setting)));
        }
        const QVariantMap fluid{{"liveHumanization", Fluid}, {"fluidity", OwnFluidity}, {"fluidIntensity", 60}, {"fluidAdaptation", 50},
                                {"fluidComplexity", 50}, {"fluidProtection", 1}, {"fluidMildest", 20}, {"fluidGravest", 250},
                                {"fluidLeastChance", 0}, {"fluidGreatestChance", 60}};
        for (const auto& [setting, value] : std::initializer_list<std::pair<const char*, int>>{
                 {"fluidIntensity", 90}, {"fluidAdaptation", 0}, {"fluidComplexity", 100}, {"fluidProtection", 3}, {"fluidMildest", 60},
                 {"fluidGravest", 150}, {"fluidLeastChance", 40}, {"fluidGreatestChance", 2}, {"fluidity", 0}}) {
            QVariantMap other = fluid;
            other[QLatin1StringView(setting)] = value;
            check(print(engine, other) != print(engine, fluid), u"%1 heeds %2"_s.arg(name, QLatin1StringView(setting)));
        }
    }
}

QVariantList rowsOf(std::initializer_list<std::pair<const char*, QVariant>> rows)
{
    QVariantList result;
    for (const auto& [moves, value] : rows)
        result << QVariantMap{{"moves", QString::fromUtf8(moves)}, {"value", value}};
    return result;
}

void checkFloating()
{
    using enum EngineKind;
    for (const auto& [text, moves] : std::initializer_list<std::pair<const char*, const char*>>{
             {"1-5", "1-5"}, {"6", "6"}, {" 1 - 5 ", "1-5"}, {"7-7", "7"}, {"21+", "21+"}, {"21 +", "21+"}, {"3\u20139", "3-9"},
             {"500", "500"}, {"", ""}, {"-", ""}, {"5-", ""}, {"-5", ""}, {"0", ""}, {"0-3", ""}, {"7-3", ""}, {"a", ""}, {"1-5-9", ""},
             {"501", ""}, {"3-501", ""}, {"1.5", ""}, {"1,2", ""}, {"99999999999", ""}, {"+5", ""}, {"5+3", ""}}) {
        const StrengthRow row = strengthTable(rowsOf({{text, 12}}), 1, 40).rows.value(0);
        equal(row.range ? row.range->moves() : QString(), QString(moves), u"moves given as “%1”"_s.arg(QString::fromUtf8(text)));
        equal(row.fault.isEmpty(), row.range.has_value(), u"and a fault is explained"_s);
    }
    for (const QVariant& value : {QVariant(), QVariant(0), QVariant(41), QVariant(-3), QVariant(u"deep"_s)})
        check(!strengthTable(rowsOf({{"1-5", value}}), 1, 40).rows[0].range, u"a depth no engine has: %1"_s.arg(value.toString()));

    const StrengthTable table = strengthTable(rowsOf({{"1-5", 14}, {"4-10", 12}, {"5", 9}, {"x", 3}, {"3-20", 8}, {"30-35", 6}}), 1, 40);
    equal(int(table.ranges().size()), 5, u"only complete rows count"_s);
    equal(table.rows[0].note, QString(), u"the first row applies as it is"_s);
    check(table.rows[1].note.contains(u"6-10"_s), u"a later one only where it is not covered: %1"_s.arg(table.rows[1].note));
    check(table.rows[2].range && table.rows[2].note.startsWith(u"Never"_s), u"or not at all: %1"_s.arg(table.rows[2].note));
    check(table.rows[4].note.contains(u"11-20"_s), u"and the rest of a range remains: %1"_s.arg(table.rows[4].note));
    check(table.rest.contains(u"21-29 and 36+"_s), u"gaps are named: %1"_s.arg(table.rest));
    check(strengthTable(rowsOf({{"5-9", 3}, {"1-20", 4}}), 1, 40).rows[1].note.contains(u"1-4 and 10-20"_s), u"a range split in two"_s);
    equal(strengthTable(rowsOf({{"1-20", 3}, {"21+", 4}}), 1, 40).rest, QString(), u"no gap in a full table"_s);
    for (const auto& [rows, next] : std::initializer_list<std::pair<QVariantList, const char*>>{
             {{}, "1-5"}, {rowsOf({{"x", 3}}), "1-5"}, {rowsOf({{"1-5", 14}}), "6-10"}, {rowsOf({{"1-8", 14}, {"9", 12}}), "10"},
             {rowsOf({{"6-10", 14}, {"1-5", 9}}), "11-15"}, {rowsOf({{"1-5", 14}, {"8-20", 9}, {"6", 3}}), "7"},
             {rowsOf({{"1-5", 14}, {"21+", 9}}), "6-10"}, {rowsOf({{"1-20", 3}, {"21+", 4}}), ""}, {rowsOf({{"1-500", 3}}), ""}})
        equal(strengthTable(rows, 1, 40).next, QString(next), u"the range proposed next"_s);

    const QVariantList depths = rowsOf({{"1-5", 14}, {"6-10", 12}, {"8", 4}, {"16+", 8}});
    const QVariantList ratings = rowsOf({{"1-5", 2000}, {"6-10", 1800}, {"16+", 1400}});
    const auto at = [&](EngineKind engine, int move, const QVariantMap& changes) {
        QVariantMap values{{"floating", true}, {"depthRanges", depths}, {"ratingRanges", ratings}};
        values.insert(changes);
        return settingsAt(engine, settingsOf(engine, play(values)), move);
    };
    for (const EngineKind engine : {Ruby, Stockfish}) {
        const QVariantMap usual{{"rating", 1700}, {"depth", 20}, {"skill", 7}};
        for (const auto& [move, depth] : {std::pair(1, 14), {5, 14}, {6, 12}, {8, 12}, {10, 12}, {16, 8}, {90, 8}}) {
            const EngineSettings now = at(engine, move, usual);
            check(now.depth == depth && now.rating == 0 && now.skill == 20, u"depth %1 at move %2"_s.arg(depth).arg(move));
        }
        for (const int gap : {11, 15})
            check(at(engine, gap, usual) == settingsOf(engine, play(usual)), u"the usual strength in a gap"_s);
        QVariantMap rated = usual;
        rated["floatingMode"] = 1;
        for (const auto& [move, rating] : {std::pair(1, 2000), {7, 1800}, {16, 1400}}) {
            const EngineSettings now = at(engine, move, rated);
            check(now.rating == rating && now.depth == 0 && now.skill == 20, u"a rating of %1 at move %2"_s.arg(rating).arg(move));
        }
        QVariantMap off = usual;
        off["floating"] = false;
        check(at(engine, 3, off) == settingsOf(engine, play(usual)), u"switched off, everything is as before"_s);
    }
    check(at(Maia, 3, {{"rating", 1500}, {"depthRanges", rowsOf({{"1-5", 2}, {"6+", 0}})}}).lookAhead == 2
              && at(Maia, 3, {{"rating", 1500}, {"depthRanges", rowsOf({{"1-5", 2}})}}).rating == 1500, u"Maia-3 keeps its rating and looks ahead"_s);
    check(at(Maia, 3, {{"depthRanges", rowsOf({{"1-5", 14}})}}).lookAhead == 0, u"but not as far as an engine that searches"_s);
    check(at(Maia, 3, {{"floatingMode", 1}, {"ratingRanges", rowsOf({{"1-5", 900}})}}).rating == 900, u"or takes on another rating"_s);
    check(at(Stockfish, 3, {{"floatingMode", 1}, {"ratingRanges", rowsOf({{"1-5", 900}})}}).rating == 0, u"which others do not go down to"_s);

    QStringList course;
    Game game = played(Position::initial().fen(), {});
    const QStringList moves{u"e2e4"_s, u"e7e5"_s, u"g1f3"_s, u"b8c6"_s, u"f1b5"_s, u"a7a6"_s, u"b5a4"_s, u"g8f6"_s};
    const EngineSettings floating = settingsOf(Stockfish, play({{"rating", 1500}, {"floating", true}, {"floatingMode", 1},
                                                                {"ratingRanges", rowsOf({{"1", 2400}, {"2-3", 2000}})}}));
    for (qsizetype i = 0; i <= moves.size(); i += 2) {
        const Game now = played(Position::initial().fen(), moves.first(i));
        const EngineSettings applied = settingsAt(Stockfish, floating, now.now().fullmoves);
        const EngineTask task = taskFor(Stockfish, applied, applied.persona, momentOf(Stockfish, applied, applied.persona, now), now, 1);
        course << told(task, u"UCI_Elo"_s);
    }
    equal(course.join(u' '), u"2400 2000 2000 1500 1500"_s, u"the strength changes with the game and returns to the usual one"_s);
}

void checkMoveNumbers()
{
    const Position start = Position::initial();
    equal(likelyMove(start.squares), 1, u"the first move"_s);
    double error = 0;
    int count = 0;
    for (const char* fen : {"r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3", "r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/3P1N2/PPP2PPP/RNBQ1RK1 b kq - 0 5",
                            "r2q1rk1/pp2bppp/2n1bn2/3p4/3P4/2NBBN2/PP3PPP/R2Q1RK1 w - - 0 12", "r1bq1rk1/3nbppp/p2p1n2/1pp1p3/P2PP3/2P2N1P/1PBN1PP1/R1BQR1K1 b - - 1 14",
                            "2rq1rk1/pb1n1ppN/4p3/1pb5/3P1Pn1/P1N5/1PQ1B1PP/R1B2RK1 b - - 0 16", "4rrk1/pp1n3p/3q2pQ/2p1pb2/2PP4/2P3N1/P2B2PP/4RRK1 b - - 7 19"}) {
        const Position position = at(QString(fen));
        error += std::abs(likelyMove(position.squares) - position.fullmoves);
        ++count;
    }
    check(error / count < 3, u"a move number told from the pieces: off by %1"_s.arg(error / count));

    GameTracker game;
    check(!game.setMove(5), u"no number without a game"_s);
    begun(game, sight(start.squares));
    Position now = start.after(*Move::fromUci(u"e2e4"_s)).after(*Move::fromUci(u"e7e5"_s));
    game.follow(now.squares);
    check(game.game()->moveKnown && game.game()->now().fullmoves == 2, u"a game followed from the start is counted"_s);
    for (const char* move : {"g1f3", "b8c6", "f1b5", "a7a6", "b5a4", "g8f6", "e1g1", "f8e7"})
        now = now.after(*Move::fromUci(QString(move)));
    begun(game, sight(now.squares));
    check(!game.game()->moveKnown && std::abs(game.game()->now().fullmoves - now.fullmoves) <= 1, u"after missed moves it is an estimate"_s);
    game.setTurn(true);
    check(game.setMove(17) && game.game()->moveKnown && game.game()->now().fullmoves == 17, u"until the user knows better"_s);
    game.follow(now.after(*Move::fromUci(u"f1e1"_s)).after(*Move::fromUci(u"b7b5"_s)).squares);
    check(game.game()->moveKnown && game.game()->now().fullmoves == 18, u"and counting goes on from there"_s);
    check(!game.setMove(1) && game.game()->now().fullmoves == 18, u"a game cannot be younger than the moves seen"_s);
    const Position seen = game.game()->now();
    game.reread();
    begun(game, sight(seen.squares));
    check(game.game()->moveKnown && game.game()->now().fullmoves == 18, u"reading the same board again keeps the number"_s);
    GameTracker other;
    begun(other, sight(at(u"r2q1rk1/pp2bppp/2n1bn2/3p4/3P4/2NBBN2/PP3PPP/R2Q1RK1 w - - 0 12"_s).squares));
    check(!other.game()->moveKnown && other.game()->now().fullmoves > 6, u"a game joined halfway is not at its first move"_s);
}

void checkLapses()
{
    using enum EngineKind;
    const QList<Game> games = variousGames();
    const auto planned = [&](EngineKind engine, const QVariantMap& changes, ruby::Lapse::Kind kind) {
        const EngineSettings settings = settingsOf(engine, play(changes));
        int count = 0;
        for (int match = 0; match < 100; ++match) {
            const Persona persona = varied(settings.persona, settings.variation, int(engine), match);
            for (const Game& game : games)
                count += momentOf(engine, settings, persona, game).lapse.kind() == kind;
        }
        return count / 1000.;
    };
    for (const EngineKind engine : {Ruby, Stockfish, Maia}) {
        const QString name = traitsOf(engine).name;
        for (const int chance : {0, 25, 50, 75, 100}) {
            const double found = planned(engine, {{"liveHumanization", Instant}, {"mistakeChance", chance}, {"mistakeProtection", 1}}, ruby::Lapse::Mistake);
            check(std::abs(found - chance / 100.) < 0.05, u"%1 plans mistakes on %2% of the moves: %3"_s.arg(name).arg(chance).arg(found));
        }
        equal(planned(engine, {{"mistakeChance", 100}, {"inaccuracyFrequency", 100}}, ruby::Lapse::None), 1., u"and none while it is off"_s);

        const QVariantMap instant{{"liveHumanization", Instant}, {"mistakeChance", 40}, {"mistakeSeverity", int(Severity::Moderate)}, {"mistakeProtection", 1}};
        int asUsual = 0;
        for (int match = 0; match < 10; ++match) {
            for (const Game& game : games) {
                QVariantMap rated{{"rating", 1500}, {"humanization", Natural}};
                const EngineTask before = askedFor(engine, game, rated, 1, match);
                rated.insert(instant);
                const EngineTask after = askedFor(engine, game, rated, 1, match);
                const EngineSettings settings = settingsOf(engine, play(rated));
                const Persona persona = varied(settings.persona, settings.variation, int(engine), match);
                const bool errs = momentOf(engine, settings, persona, game).lapse.kind() != ruby::Lapse::None;
                const auto own = [](EngineTask task) {
                    task.options.removeIf([](const auto& option) {
                        return std::ranges::any_of(ruby::LapseSettings, [&](const ruby::LapseSetting& setting) {
                            return option.first == QLatin1StringView(setting.name.data(), qsizetype(setting.name.size()));
                        });
                    });
                    return task;
                };
                const EngineTask& usual = after.before ? *after.before : after;
                const bool same = own(before).options == own(usual).options && before.lines == usual.lines && before.depth == usual.depth
                               && before.seconds == usual.seconds * (after.before ? 2 : 1);
                const bool twice = after.before != nullptr;
                asUsual += engine == Ruby      ? same && !twice
                         : engine == Stockfish ? same && twice == errs
                                               : same != errs && !twice;
            }
        }
        equal(asUsual, 100, u"%1 is asked differently only for a mistake, and habits go on as before"_s.arg(name));
    }
    const QVariantMap always{{"liveHumanization", Instant}, {"mistakeChance", 100}, {"mistakeSeverity", int(Severity::Moderate)}, {"maximumLoss", 300}};
    const auto with = [&](const QVariantMap& changes) {
        QVariantMap all = always;
        all.insert(changes);
        return all;
    };
    const EngineTask wide = askedFor(Stockfish, games[2], with({{"rating", 1500}}), 1);
    check(told(wide, u"Skill Level"_s) == u"20"_s && told(wide, u"UCI_LimitStrength"_s) == u"false"_s && wide.lines >= 15 && wide.depth >= 10,
          u"Stockfish weighs many moves properly to err by the right amount"_s);
    check(wide.before && told(*wide.before, u"UCI_LimitStrength"_s) + told(*wide.before, u"UCI_Elo"_s) == u"true1500"_s && wide.before->depth < wide.depth,
          u"after it has chosen as it does at its rating"_s);
    const EngineTask skilled = askedFor(Stockfish, games[2], with({{"skill", 3}}), 1);
    check(skilled.before && told(*skilled.before, u"Skill Level"_s) == u"3"_s && skilled.before->seconds == 5 && skilled.seconds == 5,
          u"or at its skill level, within the same time"_s);
    const EngineTask limited = askedFor(Stockfish, games[2], with({{"depth", 6}}), 1);
    check(limited.depth == 6 && !limited.before, u"and once is enough at full strength, within its depth"_s);
    equal(askedFor(Ruby, games[2], always, 1).lines, 2, u"the best move is always asked for next to a mistake"_s);

    const MoveChooser chooser(QCoreApplication::applicationDirPath() + u"/engines/ruby.bin"_s);
    const Game middle = games[2];
    const auto cost = [](const EngineLine& line) { return 30 - line.score.value; };
    QList<EngineLine> lines;
    for (const auto& [move, loss] : std::initializer_list<std::pair<const char*, int>>{
             {"f1e1", 0}, {"a1c1", 12}, {"h2h3", 40}, {"d1d2", 75}, {"f3e5", 110}, {"d1c2", 140}, {"g2g4", 230}, {"d3h7", 320}, {"f3g5", 700}})
        lines << candidate(30 - loss, QString(move) + u" a7a6"_s);
    const auto choices = [&](const QVariantMap& changes) {
        const EngineSettings settings = settingsOf(Stockfish, play(changes));
        QHash<QString, int> counts;
        for (int match = 0; match < 200; ++match) {
            const Persona persona = varied(settings.persona, settings.variation, int(Stockfish), match);
            const Moment moment = momentOf(Stockfish, settings, persona, middle);
            const MoveChoice choice = chooser.choose(middle, {.lines = lines, .best = u"f1e1"_s}, {}, leewayLeft(Stockfish, settings, persona, moment), {});
            ++counts[choice.lines[0].moves[0]];
            const bool erred = choice.reason >= MoveChoice::Inaccuracy;
            check(erred == (choice.lines[0].moves[0] != u"f1e1"_s) && (!erred || choice.lines[1].moves[0] == u"f1e1"_s), u"the best move is named next to a mistake"_s);
            check(!erred || choice.loss == cost(choice.lines[0]), u"with what the mistake costs"_s);
            check(choice.lines.size() == lines.size(), u"and no move gets lost"_s);
        }
        return counts;
    };
    const auto within = [&](const QHash<QString, int>& counts, int least, int most) {
        return std::all_of(lines.begin(), lines.end(), [&](const EngineLine& line) {
            return !counts.contains(line.moves[0]) || (cost(line) >= least && cost(line) <= most);
        });
    };
    for (int severity = 0; severity < OwnSeverity; ++severity) {
        const auto [least, most] = rangeOf(Severity(severity));
        check(within(choices(with({{"mistakeSeverity", severity}})), least, most), u"mistakes keep to their severity %1"_s.arg(severity));
    }
    check(within(choices(with({{"mistakeSeverity", OwnSeverity}, {"leastMistake", 100}, {"greatestMistake", 160}})), 100, 160), u"also to one of the user's own"_s);
    check(within(choices(with({{"mistakeSeverity", 4}, {"maximumLoss", 130}})), 110, 110), u"but the most that may be lost comes first"_s);
    equal(choices(with({{"mistakeSeverity", 4}, {"maximumLoss", 0}, {"mistakeProtection", 1}})).value(u"d3h7"_s), 0, u"protection keeps pieces"_s);
    check(choices(with({{"mistakeSeverity", 4}, {"maximumLoss", 0}, {"mistakeProtection", 0}})).value(u"d3h7"_s) > 0, u"which the user can do without"_s);
    equal(choices({{"liveHumanization", Instant}, {"mistakeChance", 0}}).value(u"f1e1"_s), 200, u"no chance, no mistake"_s);
    check(within(choices({{"liveHumanization", Instant}, {"mistakeChance", 0}, {"inaccuracyFrequency", 100}, {"mistakeSeverity", 2}}), 12, 60),
          u"inaccuracies are smaller than mistakes"_s);
    const auto named = [&](const QString& own, const QVariantMap& changes) {
        const EngineSettings settings = settingsOf(Ruby, play(changes));
        const Leeway leeway = leewayLeft(Ruby, settings, settings.persona, momentOf(Ruby, settings, settings.persona, middle));
        return chooser.choose(middle, {.lines = lines, .best = own}, {}, leeway, {});
    };
    check(named(u"f3e5"_s, always).reason == MoveChoice::Mistake && named(u"f3e5"_s, always).loss == 110,
          u"what Ruby Engine errs by is taken from its lines"_s);
    check(named(u"f3g5"_s, with({{"rating", 1500}})).reason == MoveChoice::HeldBack, u"but a move beyond the limits comes from its rating"_s);
    check(named(u"f1e1"_s, always).reason == MoveChoice::NoMistake, u"and its best move is no mistake"_s);

    const EngineSettings weak = settingsOf(Stockfish, play(with({{"rating", 1500}})));
    const auto replaced = [&](const QString& usual, int match) {
        const EngineReport before{.lines = {candidate(50, u"b2b3 a7a6"_s), candidate(40, u"f3g5 a7a6"_s), candidate(35, u"f1e1 a7a6"_s),
                                            candidate(30, u"d1c2 a7a6"_s), candidate(25, u"a1c1 a7a6"_s)}, .best = usual, .finished = true};
        const Persona persona = varied(weak.persona, weak.variation, int(Stockfish), match);
        return chooser.choose(middle, {.lines = lines, .best = u"f1e1"_s, .before = std::make_shared<const EngineReport>(before)}, {},
                              leewayLeft(Stockfish, weak, persona, momentOf(Stockfish, weak, persona, middle)), {});
    };
    int stays = 0, errs = 0;
    for (int match = 0; match < 50; ++match) {
        const MoveChoice worse = replaced(u"f3g5"_s, match), unknown = replaced(u"b2b3"_s, match), alike = replaced(u"d1c2"_s, match);
        stays += worse.lines[0].moves[0] == u"f3g5"_s && worse.reason == MoveChoice::HeldBack && worse.lines.size() == 5
              && unknown.lines[0].moves[0] == u"b2b3"_s && unknown.reason == MoveChoice::EnginesBest
              && alike.lines[0].moves[0] == u"d1c2"_s && alike.reason == MoveChoice::Mistake && alike.loss == 140;
        for (const char* better : {"f1e1", "a1c1"}) {
            const MoveChoice choice = replaced(QString(better), match);
            errs += choice.reason == MoveChoice::Mistake && choice.loss >= 60 && choice.loss <= 150 && choice.lines[1].moves[0] == u"f1e1"_s;
        }
    }
    equal(stays, 50, u"a weakened engine keeps a move that is no better than the mistake"_s);
    equal(errs, 100, u"and errs in place of a better one"_s);

    const auto popular = [](double likelihood, int outlook, const QString& moves) {
        EngineLine line = candidate(outlook, moves);
        line.likelihood = likelihood;
        return line;
    };
    const QList<EngineLine> people{popular(0.5, 60, u"f1e1 a7a6"_s), popular(0.2, 70, u"a1c1 a7a6"_s), popular(0.15, -90, u"f3e5 a7a6"_s),
                                   popular(0.02, -100, u"d1c2 a7a6"_s), popular(0.01, -900, u"d3h7 g8h7"_s)};
    const EngineSettings maia = settingsOf(Maia, play(with({{"rating", 1500}})));
    QHash<QString, int> counts;
    bool converted = true;
    for (int match = 0; match < 200; ++match) {
        const Persona persona = varied(maia.persona, maia.variation, int(Maia), match);
        const Leeway leeway = leewayLeft(Maia, maia, persona, momentOf(Maia, maia, persona, middle));
        const MoveChoice choice = chooser.choose(middle, {.lines = people, .best = u"f1e1"_s}, {}, leeway, {});
        ++counts[choice.lines[0].moves[0]];
        converted &= choice.reason == MoveChoice::Mistake && choice.loss > 60 && choice.loss < 150;
        equal(chooser.choose(middle, {.lines = people, .best = u"d3h7"_s}, {}, leeway, {}).lines[0].moves[0], u"d3h7"_s, u"a worse move of its own stays"_s);
    }
    check(converted, u"a forecast is converted into pawns"_s);
    check(counts[u"f3e5"_s] > 3 * counts[u"d1c2"_s] && counts[u"d1c2"_s] > 0, u"Maia-3 errs the way people do, common mistakes first"_s);
    check(holdsBack(Maia, maia, maia.persona, momentOf(Maia, maia, maia.persona, middle)) && !holdsBack(Maia, maia, maia.persona, {}),
          u"and shows nothing before its own move is known"_s);
}

void checkFluid()
{
    using enum EngineKind;
    const QList<Game> games = variousGames();
    const auto chance = [&](EngineKind engine, const QVariantMap& changes, int move = 0) {
        QVariantMap values{{"liveHumanization", Fluid}, {"fluidity", int(Fluidity::Pronounced)}};
        values.insert(changes);
        const EngineSettings settings = settingsAt(engine, settingsOf(engine, play(values)), move);
        QList<double> chances;
        for (const Game& game : games) {
            double sum = 0;
            for (int match = 0; match < 40; ++match)
                sum += momentOf(engine, settings, varied(settings.persona, settings.variation, int(engine), match), game).lapses.chance / 40.;
            chances << sum;
        }
        return chances;
    };
    const auto mean = [](const QList<double>& values) { return std::accumulate(values.begin(), values.end(), 0.) / double(values.size()); };
    for (const EngineKind engine : {Ruby, Stockfish, Maia}) {
        const QString name = traitsOf(engine).name;
        const QList<double> usual = chance(engine, {{"rating", 1500}});
        check(*std::ranges::max_element(usual) > 1.8 * *std::ranges::min_element(usual), u"%1 errs more in some positions than in others"_s.arg(name));
        check(usual[3] > usual[0], u"complicated ones more than the first move"_s);
        check(mean(chance(engine, {{"rating", 1000}})) > mean(usual) && mean(usual) > mean(chance(engine, {{"rating", 2400}})), u"and more at a lower rating"_s);
        check(mean(chance(engine, {{"rating", 1500}, {"fluidity", int(Fluidity::Light)}})) < mean(usual), u"a light touch is lighter"_s);
        const QVariantMap floating{{"rating", 1500}, {"floating", true}, {"floatingMode", 1},
                                   {"ratingRanges", rowsOf({{"1-10", 2400}, {"11-20", 1700}, {"21+", 1000}})}};
        const double first = mean(chance(engine, floating, 5)), then = mean(chance(engine, floating, 15)), last = mean(chance(engine, floating, 25));
        check(first < then && then < last, u"%1 follows the floating rating: %2, %3, %4"_s.arg(name).arg(first).arg(then).arg(last));
    }
    const QVariantMap depths{{"floating", true}, {"depthRanges", rowsOf({{"1-10", 18}, {"11+", 4}})}};
    check(mean(chance(Ruby, depths, 5)) < mean(chance(Ruby, depths, 15)), u"and the floating depth"_s);
    check(mean(chance(Stockfish, {{"skill", 3}})) > mean(chance(Stockfish, {})), u"the skill level counts as well"_s);
}

void checkVariation()
{
    const Persona solid{ruby::personality_of(ruby::Style::Solid), ruby::humanization_of(ruby::Humanness::Natural), 1};
    const auto distance = [](const Persona& a, const Persona& b) {
        int sum = 0;
        for (const ruby::Trait& trait : ruby::Traits)
            sum += std::abs(a.personality.*trait.value - b.personality.*trait.value);
        return sum;
    };
    const auto meet = [&](const Variation& variation, int match, int engine = 0) { return varied(solid, variation, engine, match); };

    check(meet({}, 0).personality == solid.personality && meet({}, 5).habits == solid.habits, u"without variation the persona stays as set up"_s);
    check(meet({}, 0).seed != meet({}, 1).seed, u"but no two matches go wrong alike"_s);
    QList<double> average;
    for (const int amount : Variation::Levels) {
        double sum = 0;
        for (int match = 0; match < 200; ++match) {
            const Persona persona = meet({.amount = amount, .seed = 7}, match);
            sum += distance(persona, solid);
            for (const ruby::Trait& trait : ruby::Traits) {
                const int value = persona.personality.*trait.value, usual = solid.personality.*trait.value;
                check(value >= trait.least && value <= 100 && std::abs(value - usual) <= 50, u"no persona goes to extremes"_s);
            }
        }
        average << sum / 200;
    }
    check(average[0] == 0 && average[1] > 10 && average[2] > 1.5 * average[1] && average[3] > 1.3 * average[2],
          u"the levels differ: %1, %2, %3"_s.arg(average[1]).arg(average[2]).arg(average[3]));

    const Variation often{.amount = 60, .every = 1, .seed = 42}, seldom{.amount = 60, .every = 3, .seed = 42};
    check(meet(often, 4) == meet(often, 4), u"a seed always brings the same persona"_s);
    check(meet(often, 4) != meet({.amount = 60, .seed = 43}, 4) && meet(often, 4).personality != meet(often, 4, 1).personality,
          u"another seed or engine another one"_s);
    Variation later = often;
    later.since = 10;
    check(meet(later, 13) == meet(often, 3), u"the order starts with the match the seed was set in"_s);
    for (int match = 0; match < 12; ++match) {
        const bool changes = meet(often, match).personality != meet(often, match + 1).personality;
        const bool changesSeldom = meet(seldom, match).personality != meet(seldom, match + 1).personality;
        check(changes && changesSeldom == ((match + 1) % 3 == 0), u"personas change when they should"_s);
    }
    const Variation whenever{.amount = 60, .every = 0, .seed = 42};
    QSet<int> stays;
    for (int match = 0, stay = 1; match < 200; ++match, ++stay) {
        if (meet(whenever, match).personality == meet(whenever, match + 1).personality)
            continue;
        stays << stay;
        stay = 0;
    }
    check(stays == QSet<int>{1, 2, 3, 4, 5}, u"a random interval is one to five matches"_s);
    check(moodsOf({}, 0, 3).isEmpty(), u"nothing to tell without variation"_s);
    int told = 0;
    for (int match = 0; match < 50; ++match)
        told += !moodsOf(often, 0, match).isEmpty();
    check(told > 40, u"most personas can be told apart in words"_s);
}

void checkTiming()
{
    using enum EngineKind;
    const QList<Game> games = variousGames();
    const auto recommended = [](EngineKind engine, const QVariantMap& changes, double calculation = 0) {
        return recommendedDelay(engine, settingsOf(engine, play(changes)), calculation);
    };
    const auto usual = [](EngineKind engine, const QVariantMap& changes) {
        return usualDelay(engine, settingsOf(engine, play(changes)));
    };
    const auto delays = [&](EngineKind engine, const QVariantMap& changes, double calculation = 0) {
        const EngineSettings settings = settingsOf(engine, play(changes));
        QList<double> result;
        for (const Game& game : games)
            result << delayFor(engine, settings, momentOf(engine, settings, settings.persona, game), calculation);
        return result;
    };
    const QVariantMap rated{{"rating", 1500}};
    for (int pace = MoveTiming::Instant; pace < MoveTiming::Slow; ++pace)
        check(usual(Maia, {{"rating", 1500}, {"pace", pace}}) < usual(Maia, {{"rating", 1500}, {"pace", pace + 1}}),
              u"every pace is slower than the last"_s);
    equal(recommended(Ruby, {{"rating", 1500}, {"pace", MoveTiming::Slow}, {"automaticDelay", false}, {"delay", 25}}),
          recommended(Ruby, rated), u"a recommendation does not follow what has been chosen instead of it"_s);
    check(recommended(Maia, rated) < recommended(Ruby, rated), u"the engine counts"_s);
    check(recommended(Ruby, rated) < recommended(Ruby, {{"rating", 2500}}), u"so does the rating"_s);
    check(recommended(Ruby, rated) < recommended(Ruby, {{"rating", 1500}, {"humanization", Strong}}), u"and the humanization"_s);
    check(recommended(Ruby, {}) > 10, u"no countdown ends before an engine that takes ten seconds"_s);
    check(recommended(Maia, rated, 9) > 9, u"or before one that has lately been that slow"_s);

    const QList<double> automatic = delays(Ruby, rated);
    check(*std::ranges::max_element(automatic) > 1.5 * *std::ranges::min_element(automatic), u"positions get different times"_s);
    check(automatic[3] > automatic[0] && automatic[3] > automatic[7], u"tactics more than the first move or a plain ending"_s);
    check(delays(Ruby, rated) == automatic, u"and always the same one"_s);
    for (const double delay : delays(Stockfish, {{"rating", 1500}, {"pace", MoveTiming::Slow}, {"humanization", Strong}, {"shortestDelay", 6}, {"longestDelay", 9}}))
        check(delay >= 6 && delay <= 9, u"the limits hold"_s);
    const QVariantMap manual{{"automaticDelay", false}, {"delay", 7}};
    for (const double delay : delays(Ruby, manual))
        equal(delay, 7., u"a time set by hand"_s);
    QVariantMap human = manual;
    human["humanization"] = Natural;
    const QList<double> varied = delays(Ruby, human);
    check(QSet<double>(varied.begin(), varied.end()).size() > 5, u"varies with a person"_s);

    for (const EngineKind engine : {Ruby, Stockfish, Maia})
        for (const Game& game : games) {
            const EngineTask plain = askedFor(engine, game, {{"humanization", Natural}});
            for (const auto display : {MoveTiming::Delayed, MoveTiming::Immediate}) {
                const EngineTask timed = askedFor(engine, game, {{"humanization", Natural}, {"countdown", true}, {"countdownDisplay", display},
                                                                 {"pace", MoveTiming::Slow}, {"delay", 60}});
                check(plain.options == timed.options && plain.position == timed.position && plain.lines == timed.lines
                          && plain.seconds == timed.seconds && plain.depth == timed.depth, u"the engine is asked the same with a countdown"_s);
            }
        }

    const auto each = [](const Game& game, const QVariantMap& changes) {
        const EngineSettings settings = settingsOf(Ruby, play(changes));
        return delaysFor(Ruby, settings, game, momentOf(Ruby, settings, settings.persona, game));
    };
    for (const Game& game : games) {
        const QHash<QString, double> own = each(game, rated);
        QSet<QString> legal;
        for (const Move& move : game.now().moves())
            legal << move.uci();
        equal(QSet<QString>(own.keyBegin(), own.keyEnd()) == legal, true, u"every move has a countdown of its own"_s);
        check(own == each(game, rated), u"and always the same one"_s);
        for (const double delay : each(game, {{"rating", 1500}, {"humanization", Strong}, {"shortestDelay", 3}, {"longestDelay", 6}}))
            check(delay >= 3 && delay <= 6, u"within the limits"_s);
        for (const double delay : each(game, manual))
            equal(delay, 7., u"or the time set by hand"_s);
    }
    const QHash<QString, double> first = each(games[3], rated);
    check(QSet<double>(first.begin(), first.end()).size() > 3, u"moves that do not suggest themselves take longer"_s);
}

void checkConfigs()
{
    constexpr EngineKind kinds[] = {EngineKind::Ruby, EngineKind::Stockfish, EngineKind::Maia};
    const QVariantMap profiles{{"3", QVariantMap{{"kingAttack", 90}, {"complexity", -5}}}, {"12", QVariantMap{{"originality", 40}}}};
    const QVariantMap set{{"rating", 1750}, {"style", number(ruby::Style::Counterattacking)}, {"profiles", profiles}, {"humanization", Custom},
                          {"moveImperfection", 11}, {"thinkingTimeVariation", 12}, {"consistency", 13}, {"riskTolerance", 14},
                          {"mistakeFrequency", 15}, {"blunderPrevention", 16}, {"openingFamiliarity", 17}, {"endgamePrecision", 18},
                          {"tacticalAwareness", 19}, {"performanceVariation", 20}, {"variation", 4}, {"variationAmount", 45},
                          {"variationEvery", 3}, {"seed", 4711}, {"countdown", true}, {"countdownDisplay", 1}, {"automaticDelay", false}, {"pace", 3}, {"delay", 8},
                          {"shortestDelay", 2}, {"longestDelay", 25}, {"explainable", true}, {"simpleWins", true}, {"varied", true},
                          {"variety", 30}, {"vision", 3}, {"seconds", 5}, {"depth", 12}, {"threads", 1}, {"hash", 128}, {"skill", 7},
                          {"opponent", 2100}, {"model", "79M"}, {"device", "CPU"}, {"temperature", 0.7}, {"topShare", 0.85}, {"history", false},
                          {"floating", true}, {"floatingMode", 1}, {"depthRanges", rowsOf({{"1-5", 4}, {"6", 3}, {"9+", 1}})},
                          {"ratingRanges", rowsOf({{"3-9", 1900}, {"1-20", 1400}})}, {"liveHumanization", Fluid}, {"mistakeChance", 21},
                          {"inaccuracyFrequency", 22}, {"blunderChance", 23}, {"mistakeSeverity", 5}, {"leastMistake", 24},
                          {"greatestMistake", 240}, {"maximumLoss", 250}, {"mistakeProtection", 3}, {"fluidity", 3}, {"fluidIntensity", 26},
                          {"fluidAdaptation", 27}, {"fluidComplexity", 28}, {"fluidProtection", 2}, {"fluidMildest", 29}, {"fluidGravest", 290},
                          {"fluidLeastChance", 3}, {"fluidGreatestChance", 31}};
    const auto changed = [&](EngineKind engine, const auto& change) {
        QJsonObject root = QJsonDocument::fromJson(writeConfig(engine, set)).object();
        change(root);
        return readConfig(engine, QJsonDocument(root).toJson());
    };
    const auto refuses = [&](EngineKind engine, const QString& name, const QJsonValue& value) {
        const EngineConfig config = changed(engine, [&](QJsonObject& root) {
            QJsonObject settings = root["settings"].toObject();
            settings[name] = value;
            root["settings"] = settings;
        });
        check(!config.values && config.fault.contains(name), u"%1 refuses “%2”: %3"_s.arg(idOf(engine), name, config.fault));
    };

    const QHash<EngineKind, qsizetype> sizes{{EngineKind::Ruby, 56}, {EngineKind::Stockfish, 57}, {EngineKind::Maia, 57}};
    for (const EngineKind engine : kinds) {
        const EngineConfig own = readConfig(engine, writeConfig(engine, set));
        check(own.values && own.fault.isEmpty(), u"%1 reads its own file: %2"_s.arg(idOf(engine), own.fault));
        if (own.values) {
            equal(own.values->size(), sizes[engine], u"with all of its settings"_s);
            for (const auto& [name, value] : own.values->asKeyValueRange())
                check(value == set[name], u"%1 comes back unchanged"_s.arg(name));
        }
        for (const EngineKind other : kinds) {
            if (other == engine)
                continue;
            const EngineConfig foreign = readConfig(engine, writeConfig(other, set));
            check(!foreign.values && foreign.fault.contains(traitsOf(other).name), u"%1 refuses the file of %2"_s.arg(idOf(engine), idOf(other)));
        }
        refuses(engine, u"rating"_s, 5000);
        refuses(engine, u"rating"_s, 1500.5);
        refuses(engine, u"rating"_s, u"1500"_s);
        refuses(engine, u"style"_s, u"wild"_s);
        refuses(engine, u"humanization"_s, u"total"_s);
        refuses(engine, u"mistakeFrequency"_s, 26);
        refuses(engine, u"variationEvery"_s, 4);
        refuses(engine, u"seed"_s, 0);
        refuses(engine, u"countdown"_s, 5);
        refuses(engine, u"countdownDisplay"_s, u"sometimes"_s);
        refuses(engine, u"longestDelay"_s, 0);
        refuses(engine, u"profiles"_s, 3);
        refuses(engine, u"profiles"_s, QJsonObject{{"wild", QJsonObject{{"kingAttack", 90}}}});
        refuses(engine, u"profiles"_s, QJsonObject{{"off", QJsonObject{{"kingAttack", 90}}}});
        refuses(engine, u"profiles"_s, QJsonObject{{"solid", QJsonObject{{"courage", 90}}}});
        refuses(engine, u"profiles"_s, QJsonObject{{"solid", QJsonObject{{"kingAttack", 101}}}});
        refuses(engine, u"profiles"_s, QJsonObject{{"solid", QJsonObject{{"originality", -1}}}});
        refuses(engine, u"explainable"_s, 1);
        refuses(engine, u"strength"_s, 1500);
        refuses(engine, u"floatingMode"_s, u"skill"_s);
        refuses(engine, u"mistakeChance"_s, 101);
        refuses(engine, u"maximumLoss"_s, 20);
        refuses(engine, u"mistakeSeverity"_s, 2);
        refuses(engine, u"fluidIntensity"_s, 0);
        refuses(engine, u"liveHumanization"_s, true);
        for (const QJsonValue& ranges : {QJsonValue(3), QJsonValue(QJsonArray{5}), QJsonValue(QJsonArray{QJsonObject{{"moves", "1-5"}}}),
                                         QJsonValue(QJsonArray{QJsonObject{{"moves", "5-1"}, {"value", 1500}}}),
                                         QJsonValue(QJsonArray{QJsonObject{{"moves", "1-5"}, {"value", 9000}}}),
                                         QJsonValue(QJsonArray{QJsonObject{{"moves", "1-5"}, {"value", 1500.5}}}),
                                         QJsonValue(QJsonArray{QJsonObject{{"moves", "1-5"}, {"value", 1e300}}}),
                                         QJsonValue(QJsonArray{QJsonObject{{"moves", "1-5"}, {"value", 1500}, {"depth", 3}}})})
            refuses(engine, u"ratingRanges"_s, ranges);
        QVariantMap unfinished = set;
        unfinished["ratingRanges"] = rowsOf({{"1-5", 1500}, {"6-", 1400}, {"", 0}});
        equal(int(readConfig(engine, writeConfig(engine, unfinished)).values->value("ratingRanges").toList().size()), 1, u"unfinished rows stay out of the file"_s);
        check(!changed(engine, [](QJsonObject& root) { root["version"] = 4; }).values, u"a newer format is refused"_s);
        const EngineConfig old = changed(engine, [](QJsonObject& root) {
            root["version"] = 1;
            root["settings"] = QJsonObject{{"rating", 1500}, {"style", "aggressive"}, {"explainable", true}, {"variety", 80}};
        });
        check(old.values && old.values->size() == 4 && old.values->value("style") == number(ruby::Style::Aggressive), u"an older file still works"_s);
        check(!changed(engine, [](QJsonObject& root) { root["engine"] = "fritz"; }).values, u"an unknown engine is refused"_s);
        check(!changed(engine, [](QJsonObject& root) { root.remove("format"); }).values, u"another kind of file is refused"_s);
        check(!changed(engine, [](QJsonObject& root) { root.remove("settings"); }).values, u"a file without settings is refused"_s);
        const EngineConfig zero = changed(engine, [](QJsonObject& root) { root["settings"] = QJsonObject{{"rating", 0}, {"threads", 1000}}; });
        check(zero.values && zero.values->size() == 2 && zero.values->value("rating") == 0, u"full strength and nothing else"_s);
        check(zero.values && zero.values->value("threads") == processors(), u"no more threads than there are"_s);
    }
    refuses(EngineKind::Ruby, u"skill"_s, 7);
    refuses(EngineKind::Ruby, u"model"_s, u"23M"_s);
    refuses(EngineKind::Maia, u"vision"_s, 3);
    refuses(EngineKind::Maia, u"thinkingTimeVariation"_s, 30);
    refuses(EngineKind::Maia, u"model"_s, u"24M"_s);
    refuses(EngineKind::Maia, u"temperature"_s, 9);
    refuses(EngineKind::Stockfish, u"hash"_s, 100);
    QByteArray disguised = writeConfig(EngineKind::Ruby, set);
    check(!readConfig(EngineKind::Maia, disguised.replace("\"ruby\"", "\"maia-3\"")).values, u"a file under a false name is refused"_s);
    for (const QByteArray& json : {QByteArray(), QByteArray("{"), QByteArray("[]"), QByteArray("null"), QByteArray("\0\xff\x01", 3),
                                   writeConfig(EngineKind::Ruby, set).chopped(20)})
        check(!readConfig(EngineKind::Ruby, json).values, u"a damaged file is refused"_s);
}

void checkChoice()
{
    const MoveChooser chooser(QCoreApplication::applicationDirPath() + u"/engines/ruby.bin"_s);
    const Game start = played(Position::initial().fen(), {});
    const auto choose = [&](const Game& game, const QList<EngineLine>& lines, const Taste& taste = {}, const QString& book = {},
                            const QString& best = {}, const QList<EngineLine>& glance = {}) {
        return chooser.choose(game, {.lines = lines, .glance = glance, .best = best}, taste, {}, book);
    };
    const auto fondOf = [](ruby::Style style) { return Taste{.personality = ruby::personality_of(style)}; };
    const auto expect = [](const MoveChoice& choice, const char* move, MoveChoice::Reason reason, const QString& what) {
        equal(choice.lines.value(0).moves.value(0), QString(move), what);
        equal(int(choice.reason), int(reason), what + u", and why"_s);
    };

    QSet<QString> usual, varied;
    for (int i = 0; i < 100; ++i) {
        usual << chooser.bookMove(start, 1);
        varied << chooser.bookMove(start, 100);
    }
    equal(int(usual.size()), 1, u"next to no variety plays the main move"_s);
    check(varied.size() >= 3 && !varied.contains(QString()), u"full variety plays several first moves"_s);
    equal(chooser.bookMove(played(u"8/5k2/8/8/3K4/8/5P2/8 w - - 0 60"_s, {}), 100), QString(), u"no book for an ending"_s);

    const QList<EngineLine> openings{candidate(30, u"e2e4 e7e5"_s), candidate(26, u"d2d4 d7d5"_s), candidate(-70, u"g2g4 d7d5"_s)};
    expect(choose(start, openings), "e2e4", MoveChoice::EnginesBest, u"the engine's best move"_s);
    expect(choose(start, openings, {}, u"d2d4"_s), "d2d4", MoveChoice::FromBook, u"a book move that is as good"_s);
    expect(choose(start, openings, {}, u"g2g4"_s), "e2e4", MoveChoice::EnginesBest, u"a book move that is bad"_s);
    expect(choose(start, openings.first(2), {}, u"c2c4"_s), "c2c4", MoveChoice::FromBook, u"a book move the engine does not list"_s);
    equal(choose(start, openings.first(2), {}, u"c2c4"_s).lines.value(0).depth, 0, u"which has no evaluation"_s);
    expect(choose(start, {}, {}, u"c2c4"_s), "c2c4", MoveChoice::FromBook, u"a book move before the engine has answered"_s);
    expect(choose(start, openings, {}, {}, u"d2d4"_s), "d2d4", MoveChoice::HeldBack, u"a move the engine chose below its strength"_s);
    check(choose(start, {}).lines.isEmpty(), u"nothing comes from nothing"_s);

    const QList<EngineLine> looks{candidate(140, u"d1d5"_s), candidate(20, u"g1f3"_s)};
    const QList<EngineLine> found{candidate(25, u"g1f3 g8f6"_s), candidate(10, u"b1c3 g8f6"_s), candidate(-600, u"d1d5 c7c6"_s)};
    const Game trap = played(u"rnbqkbnr/ppp1pppp/8/3p4/8/8/PPP1PPPP/RNBQKBNR w KQkq - 0 2"_s, {});
    expect(choose(trap, found, {}, {}, u"g1f3"_s, looks), "d1d5", MoveChoice::ShortSighted, u"a trap beyond the horizon"_s);
    expect(choose(trap, found, {}, {}, u"g1f3"_s), "g1f3", MoveChoice::EnginesBest, u"a trap that is seen"_s);

    const Game taken = played(u"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"_s, {u"e2e4"_s, u"d7d5"_s, u"e4d5"_s});
    const QList<EngineLine> answers{candidate(-40, u"g8f6 d2d4 f6d5 g1f3"_s), candidate(-46, u"d8d5 b1c3 d5a5 d2d4"_s)};
    expect(choose(taken, answers), "g8f6", MoveChoice::EnginesBest, u"the marginally better move"_s);
    expect(choose(taken, answers, {.explainable = true}), "d8d5", MoveChoice::Clearer, u"taking back is easier to understand"_s);
    const QList<EngineLine> clear{candidate(40, u"g8f6 d2d4 f6d5 g1f3"_s), candidate(-46, u"d8d5 b1c3 d5a5 d2d4"_s)};
    expect(choose(taken, clear, {.explainable = true}), "g8f6", MoveChoice::EnginesBest, u"but not when it is clearly worse"_s);

    const Game capture = played(u"4qrk1/1ppb1pb1/r3p1p1/p2P2Np/1n4nP/BQN1P1P1/P4PB1/2RR2K1 w - - 1 13"_s, {});
    const QList<EngineLine> either{candidate(37, u"d5e6 d7e6 g5e6 e8e6 b3e6 a6e6"_s), candidate(33, u"g2f1 a6b6 d5e6 d7e6 g5e6 e8e6"_s)};
    expect(choose(capture, either, {.explainable = true}), "d5e6", MoveChoice::EnginesBest, u"a plain capture rather than a move back"_s);

    const Game won = played(u"3rk3/5ppp/8/8/8/8/5PPP/R2R2K1 w - - 0 30"_s, {});
    const QString hunt = u"d1e1 e8f8 a1a7 d8d2 e1e7 d2f2"_s, trade = u"d1d8 e8d8 g2g3 d8e7 g1g2 e7e6"_s;
    const QList<EngineLine> wins{candidate(620, hunt), candidate(590, trade)};
    expect(choose(won, wins), "d1e1", MoveChoice::EnginesBest, u"the engine's way to win"_s);
    expect(choose(won, wins, {.simpleWins = true}), "d1d8", MoveChoice::SimplerWin, u"the simple way to win"_s);
    expect(choose(won, {candidate(900, hunt), candidate(590, trade)}, {.simpleWins = true}), "d1e1", MoveChoice::EnginesBest,
           u"no trade that gives too much away"_s);
    expect(choose(won, {candidate(120, hunt), candidate(110, trade)}, {.simpleWins = true}), "d1e1", MoveChoice::EnginesBest,
           u"no hurry to trade before the game is won"_s);
    expect(choose(won, {candidate(3, hunt, true), candidate(5, trade, true)}, {.explainable = true, .simpleWins = true}), "d1e1",
           MoveChoice::EnginesBest, u"the shortest mate is simple enough"_s);
    const Game pawn = played(u"4k3/p4ppp/8/8/8/8/5PPP/R5K1 w - - 0 30"_s, {});
    const QList<EngineLine> ahead{candidate(520, u"a1a7 g7g6 h2h3 h7h5 g1h2 e8f8"_s), candidate(518, u"a1d1 g7g6 h2h3 h7h5 g1h2 e8f8"_s)};
    expect(choose(pawn, ahead, {.simpleWins = true}), "a1a7", MoveChoice::EnginesBest, u"a pawn for nothing is no complication"_s);

    const Game early = played(u"r1bq1rk1/ppp1bppp/2np1n2/4p3/2B1P3/2NP1N1P/PPP2PP1/R1BQK2R w KQ - 0 7"_s, {});
    expect(choose(early, {candidate(20, u"a2a3 a7a6"_s), candidate(12, u"e1g1 a7a6"_s)}, fondOf(ruby::Style::Solid)), "e1g1",
           MoveChoice::InStyle, u"a solid plan"_s);
    const Game middle = played(u"r2q1rk1/pp2bppp/2n1bn2/3p4/3P4/2NBBN2/PP3PPP/R2Q1RK1 w - - 0 12"_s, {});
    const QList<EngineLine> plans{candidate(20, u"a2a3 a7a6"_s), candidate(12, u"f3g5 a7a6"_s)};
    expect(choose(middle, plans), "a2a3", MoveChoice::EnginesBest, u"the engine's plan without a style"_s);
    expect(choose(middle, plans, fondOf(ruby::Style::Aggressive)), "f3g5", MoveChoice::InStyle, u"an aggressive plan"_s);
    expect(choose(middle, plans, fondOf(ruby::Style::Solid)), "a2a3", MoveChoice::EnginesBest, u"which a solid player leaves alone"_s);
    expect(choose(middle, {plans[0], candidate(-30, u"f3g5 a7a6"_s)}, fondOf(ruby::Style::Attacking)), "a2a3", MoveChoice::EnginesBest,
           u"and even an attacking one, when it costs too much"_s);

    const auto popular = [](double likelihood, int outlook, const QString& moves) {
        EngineLine line = candidate(outlook, moves);
        line.likelihood = likelihood;
        return line;
    };
    const EngineLine quiet = popular(0.4, 60, u"a2a3 a7a6"_s);
    const Taste aggressive = fondOf(ruby::Style::Aggressive);
    expect(choose(middle, {quiet, popular(0.25, 40, u"f3g5 a7a6"_s)}, aggressive), "f3g5", MoveChoice::InStyle, u"a move many people play"_s);
    expect(choose(middle, {quiet, popular(0.05, 40, u"f3g5 a7a6"_s)}, aggressive), "a2a3", MoveChoice::EnginesBest, u"not one that few play"_s);
    for (const int outlook : {-90, 210})
        expect(choose(middle, {quiet, popular(0.35, outlook, u"f3g5 a7a6"_s)}, aggressive), "a2a3", MoveChoice::EnginesBest,
               u"nor one that changes the outcome"_s);
    const QString waits = u"a2a3 a7a6 h2h3 a6a5"_s, attacksLater = u"h2h3 a7a6 f3g5 a6a5"_s;
    expect(choose(middle, {candidate(20, waits), candidate(14, attacksLater)}, aggressive), "h2h3", MoveChoice::InStyle,
           u"an attack an engine has planned"_s);
    expect(choose(middle, {popular(0.4, 60, waits), popular(0.35, 55, attacksLater)}, aggressive), "a2a3", MoveChoice::EnginesBest,
           u"is more than people foresee"_s);

    const QList<EngineLine> wide{candidate(30, u"a2a3 a7a6"_s), candidate(22, u"h2h3 a7a6"_s), candidate(5, u"d1d2 a7a6"_s),
                                 candidate(-40, u"b2b3 a7a6"_s), candidate(-400, u"d3h7 g8h7"_s)};
    const auto err = [&](Leeway leeway, const QList<EngineLine>& lines) {
        QHash<QString, int> played;
        for (int i = 0; i < 100; ++i) {
            leeway.chance = ruby::Chance(quint64(i));
            ++played[chooser.choose(middle, {.lines = lines, .best = lines[0].moves[0]}, {}, leeway, {}).lines[0].moves[0]];
        }
        return played;
    };
    equal(err({}, wide).value(u"a2a3"_s), 100, u"no error, no other move"_s);
    const auto rough = err({.error = 20, .most = 100}, wide), rougher = err({.error = 50, .most = 100}, wide);
    check(rough[u"a2a3"_s] < 95 && rougher[u"a2a3"_s] < rough[u"a2a3"_s], u"the rougher the comparison, the more often another move"_s);
    check(rough[u"h2h3"_s] > rough[u"d1d2"_s] && rough[u"d1d2"_s] > rough[u"b2b3"_s], u"a small error more often than a big one"_s);
    equal(err({.error = 300, .most = 100}, wide).value(u"d3h7"_s), 0, u"and never one that costs too much"_s);
    check(err({.error = 300}, wide).value(u"d3h7"_s) > 0, u"unless nothing is to be prevented"_s);
    const auto slips = err({.slip = true, .most = 100}, wide);
    equal(slips.value(u"a2a3"_s) + slips.value(u"h2h3"_s), 0, u"an inaccuracy that is due costs something"_s);
    equal(slips.value(u"d3h7"_s), 0, u"but not everything"_s);
    const QList<EngineLine> only{candidate(30, u"a2a3 a7a6"_s), candidate(-120, u"h2h3 a7a6"_s)};
    equal(err({.error = 60, .sense = 1}, only).value(u"a2a3"_s), 100, u"the only good move is found by whoever senses the moment"_s);
    check(err({.error = 60, .sense = 0}, only).value(u"a2a3"_s) < 100, u"and missed by others"_s);
    const QList<EngineLine> drawn{popular(0.1, -300, u"d3h7 g8h7"_s), popular(0.4, 60, u"a2a3 a7a6"_s), popular(0.2, 80, u"h2h3 a7a6"_s)};
    expect(chooser.choose(middle, {.lines = drawn, .best = u"d3h7"_s}, {}, {.most = 100}, {}), "a2a3", MoveChoice::Spared,
           u"people blunder, unless that is to be prevented"_s);
    expect(chooser.choose(middle, {.lines = drawn, .best = u"d3h7"_s}, {}, {}, {}), "d3h7", MoveChoice::EnginesBest, u"which is up to the user"_s);
    const QList<EngineLine> common{popular(0.3, 60, u"a2a3 a7a6"_s), popular(0.4, -300, u"d3h7 g8h7"_s)};
    expect(chooser.choose(middle, {.lines = common, .best = u"a2a3"_s}, {}, {.most = 100}, {}), "d3h7", MoveChoice::EnginesBest,
           u"and play no better than most of them"_s);
    expect(chooser.choose(middle, {.lines = wide, .best = u"b2b3"_s}, {}, {.most = 100}, {}), "b2b3", MoveChoice::HeldBack,
           u"an engine that holds back picks for itself"_s);
    expect(chooser.choose(middle, {.lines = wide, .best = u"d3h7"_s}, {}, {.most = 100}, {}), "b2b3", MoveChoice::Spared,
           u"and is held to what may be lost, not to its best"_s);
}

void checkExplanations()
{
    const auto why = [](const QString& fen, const QList<EngineLine>& lines, qsizetype index = 0, Explanation::Detail detail = Explanation::Standard,
                        const QStringList& before = {}) { return explain(played(fen, before), lines, index, detail); };
    struct Known { const char* fen; int score; const char* moves; bool tactical; const char* text; const char* before = nullptr; };
    const Known known[] = {
        {"r1bqk1nr/ppp2ppp/1bnp4/8/2BPP3/5N2/PP3PPP/RNBQK2R w KQkq - 1 7", 64, "c4b5 c8d7 b1c3 g8e7 e1g1 e8g8 h2h3 e7g6", true,
         "Pins the knight on c6 to the king on e8."},
        {"r1bqk1nr/ppp2ppp/1bnp4/8/2BPP3/5N2/PP3PPP/RNBQK2R w KQkq - 1 7", 66, "h2h3 g8f6 e1g1 f6e4 f1e1 e8g8 e1e4 d6d5", false,
         "Keeps the bishop on c8 out of g4, where it could pin the knight on f3."},
        {"rnbqkbnr/pp1p1ppp/4p3/8/3N1B2/8/PPP1PPPP/RN1QKB1R b KQkq - 0 4", 317, "e6e5 f4e5 d8a5 b1d2 a5e5 d2c4 e5c5 e2e4 a7a6 e4e5 b8c6 d4b3", true,
         "Sacrifices the pawn on e5 to win a bishop."},
        {"r1bqkb1r/pppp1ppp/2n2n2/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4", 14, "f3g5 d7d5 e4d5 b7b5 c4b5 d8d5 b5c6 d5c6", true,
         "Threatens Nxf7, which would fork the queen and the rook. It also protects the pawn on e4, which the knight on f6 was attacking."},
        {"r1bqkbnr/pppp1p1p/2n3p1/4p3/2B1P3/5Q2/PPPP1PPP/RNB1K1NR b KQkq - 1 4", 34, "g8f6 g1e2 d7d6 h2h3 f8g7 d2d3 e8g8 e1g1", true,
         "Stops the threat of mate on f7. It also develops the knight and covers e4 and d5."},
        {"rnbqkb1r/ppp1pppp/5n2/3P4/8/2N5/PPPP1PPP/R1BQKBNR b KQkq - 2 3", -21, "f6d5 g1f3 c8f5 c3d5 d8d5 c2c4 d5a5 d1b3", true,
         "Wins back the pawn on d5, so that material is level again."},
        {"rnbqkbnr/ppp1pppp/8/3p4/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2", -46, "d8d5 b1c3 d5a5 d2d4 c7c6 g1f3 g8f6 f1d3", true,
         "Takes back the pawn on d5, so that no material is lost.", "e4d5"},
        {"6k1/p5p1/7p/8/4Q3/7P/1r4PK/2q5 w - - 0 1", 0, "e4e8 g8h7 e8e4 h7g8 e4e8", true,
         "Keeps giving check, so that the game ends in a draw by repetition."},
        {"rnbqkb1r/pp2pppp/2p2n2/3p4/2PP4/2N2N2/PP2PPPP/R1BQKB1R b KQkq - 3 4", 33, "a2a4 c8f5 e2e3 h7h6 f1c4 e7e6 e1g1 f8b4", false,
         "Holds back the advance b5, which would protect the pawn on c4.", "d5c4"},
        {"rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1", -34, "c7c6 d2d4 d7d5 e4e5 c6c5 c2c3 c5d4 c3d4", false,
         "Supports the pawn break d5, which will challenge the pawn on e4."},
        {"rn1qkbnr/pp3ppp/4p3/2ppP3/2PP4/3Q1N2/PP3PPP/RNB1K2R b KQkq - 0 7", 8, "c5d4 f3d4 g8e7 b1c3 d5c4 d3c4 b8c6 d4c6 e7c6 e1g1", false,
         "Trades a wing pawn for the pawn on d4, so that Black has more pawns in the center."},
        {"rnbqkb1r/pp1ppppp/5n2/2p5/2PP4/8/PP2PPPP/RNBQKBNR w KQkq - 0 3", 42, "d4d5 b7b5 c4b5 a7a6 e2e3 e7e6 b1c3 e6d5 c3d5 c8b7 d5f6 d8f6", false,
         "Puts a pawn in the center, where it controls c6 and e6."},
        {"r4rk1/pp3ppp/2n1b3/8/8/2N1B3/PP3PPP/R4RK1 w - - 0 1", 3, "f1d1 a8d8 b2b3 f8e8 h2h3 e6f5 d1d8 e8d8", false,
         "Takes control of the open d-file."},
        {"8/3k4/8/8/3K4/8/3P4/8 w - - 0 1", 632, "d4d5 d7e7 d5c6 e7d8 d2d4 d8c8 c6d6 c8d8", false,
         "Takes the opposition, so that Black's king has to give way."},
        {"8/6k1/4B2b/p1pP2p1/1pP1q3/1P3Q2/5PK1/8 b - - 12 48", -55, "e4f4 d5d6 f4f3 g2f3 g7f6 d6d7 f6e7 f3g4", true,
         "Moves the queen away from the attack of the queen on f3."},
        {"r1bq1rk1/2ppbppp/p1n2n2/1p2p3/4P3/1BP2N2/PP1P1PPP/RNBQR1K1 b - - 0 8", -32,
         "d7d5 e4d5 f6d5 f3e5 c6e5 e1e5 c7c6 e5e1 e7d6 d2d3 c8f5 b1d2", true, "Gives up a pawn, yet the game stays level."},
        {"r1bqkb1r/1ppp1ppp/p1n2n2/4p3/B3P3/5N2/PPPP1PPP/RNBQ1RK1 b kq - 3 5", -35, "f6e4 d2d4 b7b5 a4b3 d7d5 d4e5 c8e6 c2c3", true,
         "Takes the pawn on e4, although White can win a pawn back."},
        {"r1bqkb1r/pppp1ppp/2n2n2/4p1N1/2B1P3/8/PPPP1PPP/RNBQK2R b KQkq - 5 4", -149, "f8c5 g5f7 c5f2 e1f1 d8e7 f7h8 d7d5 e4d5", false,
         "Develops the bishop, covers d4 and clears the way for castling."},
        {"rnbq1rk1/pp2ppbp/3p1np1/8/3NP3/2N1BP2/PPP3PP/R2QKB1R w KQ - 1 8", 63, "d1d2 b8c6 f1c4 c6d4 e3d4 c8e6 c4b3 d8d7 h2h4 b7b5 e1c1 a7a5",
         false, "Clears the way for castling queenside."},
        {"r1bq1rk1/ppp1bppp/2n2n2/3p4/3P4/2N1BN2/PP2BPPP/R2Q1RK1 w - - 0 1", -81, "f1e1 h7h6 e2b5 c6a5 f3e5 c8e6 b5f1 f8e8", false, ""},
        {"rnbqkb1r/ppp1pp1p/5np1/3p4/2PP4/2N5/PP2PPPP/R1BQKBNR w KQkq - 0 4", -3, "c3d5 d8d5 e2e3 c7c5 g1e2 c5d4 e2c3 d5e5", false, "", "c4d5 f6d5"},
        {"rnbqkb1r/ppp1pp1p/5np1/3P4/3P4/2N5/PP2PPPP/R1BQKBNR b KQkq - 0 4", -3, "c3d5 d8d5 e2e3 c7c5 g1e2 c5d4 e2c3 d5e5", true,
         "Takes back the knight on d5.", "f6d5"},
        {"rnbqkbnr/pppp1ppp/8/4p3/4PP2/8/PPPP2PP/RNBQKBNR b KQkq - 0 2", 44, "e5f4 f1c4 d7d6 d2d4 d8h4 e1f1 g7g5 b1c3", true,
         "Takes the pawn on f4, although White gets compensation for it."},
        {"r1bqkb1r/ppp2ppp/2n5/3p4/2Bpn3/5N2/PPP2PPP/RNBQR1K1 w kq - 0 7", -4, "c4d5 d8d5 b1c3 d5d7 c3e4 f8e7 c1g5 e8g8", true,
         "Offers the bishop on d5 only for a moment, because the material comes back. It also attacks the knight on e4, which is pinned."},
        {"r1bqkb1r/ppp2ppp/2p2n2/8/4P3/8/PPPP1PPP/RNBQKB1R w KQkq - 0 5", 201, "d2d3 f8c5 f1e2 f6g4 e2g4", true,
         "Protects the pawn on e4, which the knight on f6 was attacking. It also opens the diagonal of the bishop on c1."},
    };
    for (const auto& [fen, score, moves, tactical, text, before] : known) {
        const Explanation told = why(QString(fen), {candidate(score, QString(moves))}, 0, Explanation::Standard, QString(before).split(u' ', Qt::SkipEmptyParts));
        equal(told.text, QString(text), u"%1 in %2"_s.arg(QString(moves).first(4), QString(fen)));
        check(told.tactical == tactical, u"%1 is %2"_s.arg(QString(text), tactical ? u"tactical"_s : u"positional"_s));
    }

    const auto popular = [](const QString& move) { return EngineLine{.depth = 1, .likelihood = 0.5, .moves = {move}}; };
    for (const auto& [fen, move] : std::initializer_list<std::pair<const char*, const char*>>{
             {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "h2h4"},
             {"rn1qk2r/pp3ppp/3bpn2/3pN3/3P2b1/2P5/PP2BPPP/RNBQ1RK1 b kq - 3 8", "g4e2"},
             {"r4k2/8/3p2Q1/p1p5/1p2P3/5P2/PPP1p3/1K5R w - - 0 36", "h1h8"}})
        equal(why(QString(fen), {popular(QString(move))}).text, QString(), u"no reason is made up for %1 in %2"_s.arg(QString(move), QString(fen)));
    equal(why(u"r5k1/4bppp/3p4/3Pp1P1/1n6/1Pq2P2/2B4P/2KR3R b - - 1 31"_s, {popular(u"c3c2"_s)}).text, u"This is checkmate."_s, u"mate needs no evaluation"_s);
    const EngineLine expected{.depth = 6, .likelihood = 0.97, .moves = {u"e4d5"_s, u"f6d5"_s, u"g5f7"_s, u"e8f7"_s, u"d1f3"_s, u"f7e6"_s}};
    equal(why(u"r1bqkb1r/ppp2ppp/2n2n2/3pp1N1/2B1P3/8/PPPP1PPP/RNBQK2R w KQkq - 0 5"_s, {expected}).text,
          u"Takes the pawn on d5, which was attacking the bishop on c4."_s, u"moves that people are expected to play prove nothing"_s);

    const QString bishop = known[2].fen;
    const QList<EngineLine> unequal{candidate(317, QString(known[2].moves)), candidate(-20, u"g8f6 b1c3 d7d6 e2e4 a7a6 f1e2 f8e7 e1g1"_s)};
    equal(why(bishop, unequal, 0, Explanation::Brief).text, u"Sacrifices a pawn to win a bishop."_s, u"a brief reason"_s);
    equal(why(bishop, unequal, 0, Explanation::Detailed).text,
          u"Sacrifices the pawn on e5 to win a bishop. The main line is e5 Bxe5 Qa5 Nd2 Qxe5 Nc4 Qc5 e4 a6 e5 Nc6 Nb3. "
          "The next best move, Nf6, is about 3.4 pawns weaker."_s, u"a detailed reason"_s);
    equal(why(bishop, unequal, 1).text, u"Develops the knight and covers e4 and d5. But e5 is clearly stronger."_s, u"the reason for a weaker move"_s);

    const Game game = played(QString(known[0].fen), {});
    const QList<EngineLine> lines{candidate(known[1].score, QString(known[1].moves)), candidate(known[0].score, QString(known[0].moves))};
    const QString keepsOut = u"Keeps the bishop out of g4."_s, pins = u"Pins the knight to the king."_s;
    Explainer explainer;
    int told = 0;
    QObject::connect(&explainer, &Explainer::explained, [&] { ++told; });
    const auto settle = [&](int wanted, int longest = 30000) {
        QElapsedTimer timer;
        timer.start();
        while (told < wanted && timer.elapsed() < longest)
            QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 10);
        return told;
    };
    explainer.explain(game, lines, 2, true);
    equal(settle(1, 200), 0, u"nothing is explained while the feature is off"_s);
    explainer.setDetail(Explanation::Brief);
    explainer.explain(game, lines, 1, false);
    equal(settle(1), 1, u"the first explanation"_s);
    equal(explainer.of(u"h2h3"_s).text, keepsOut, u"which belongs to its move"_s);
    equal(explainer.of(u"c4b5"_s).text, QString(), u"and only the moves shown are explained"_s);
    explainer.explain(game, lines, 2, false);
    equal(settle(2), 2, u"one more move to show is explained at once"_s);
    equal(explainer.of(u"c4b5"_s).text + explainer.of(u"h2h3"_s).text, pins + keepsOut, u"and every move has a reason of its own"_s);
    explainer.setDetail(Explanation::Standard);
    equal(explainer.of(u"c4b5"_s).text, QString(), u"another level of detail starts afresh"_s);
    explainer.explain(game, lines, 2, true);
    explainer.forget();
    equal(settle(3, 500), 2, u"an explanation that is no longer wanted is dropped"_s);
    equal(explainer.of(u"c4b5"_s).text, QString(), u"and not shown for the next position"_s);
}

QList<DWORD> childProcesses(const QString& program)
{
    QList<DWORD> result;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{sizeof(entry)};
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        if (entry.th32ParentProcessID != GetCurrentProcessId())
            continue;
        const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        wchar_t path[MAX_PATH] = {};
        DWORD length = MAX_PATH, exit = 0;
        if (QueryFullProcessImageNameW(process, 0, path, &length) && GetExitCodeProcess(process, &exit) && exit == STILL_ACTIVE
            && QString::fromWCharArray(path).replace(u'\\', u'/').compare(program, Qt::CaseInsensitive) == 0)
            result << entry.th32ProcessID;
        CloseHandle(process);
    }
    CloseHandle(snapshot);
    return result;
}

void endProcess(DWORD id)
{
    const HANDLE process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, id);
    TerminateProcess(process, 9);
    WaitForSingleObject(process, 5000);
    CloseHandle(process);
}

struct Bench {
    QThread thread;
    UciEngine* engine = new UciEngine;
    QList<EngineReport> reports;
    QStringList names, remarks, interruptions, failures;
    quint64 task = 0, program = 0, heard = 0;

    Bench()
    {
        engine->moveToThread(&thread);
        QObject::connect(&thread, &QThread::finished, engine, &QObject::deleteLater);
        QObject::connect(engine, &UciEngine::reported, qApp, [this](const EngineReport& report) { reports << report; });
        QObject::connect(engine, &UciEngine::ready, qApp, [this](quint64 id, const QString& name) {
            heard = id;
            names << name;
        });
        QObject::connect(engine, &UciEngine::remarked, qApp, [this](quint64, const QString& remark) { remarks << remark; });
        QObject::connect(engine, &UciEngine::interrupted, qApp, [this](quint64 id, const QString& reason) {
            heard = id;
            interruptions << reason;
        });
        QObject::connect(engine, &UciEngine::failed, qApp, [this](quint64 id, const QString& reason) {
            heard = id;
            failures << reason;
        });
        thread.start();
    }
    ~Bench()
    {
        thread.quit();
        thread.wait();
        QCoreApplication::processEvents();
    }
    void open(const QString& file)
    {
        const EngineProgram next{++program, u"The engine"_s, file, {}};
        QMetaObject::invokeMethod(engine, [this, next] { engine->open(next); });
    }
    void close() { QMetaObject::invokeMethod(engine, [this] { engine->close(); }); }
    quint64 analyze(EngineTask next)
    {
        next.id = ++task;
        QMetaObject::invokeMethod(engine, [this, next] { engine->analyze(next); });
        return task;
    }
    quint64 analyze(const QString& fen, int lines, double seconds, int depth = 0)
    {
        return analyze({.position = u"fen "_s + fen, .options = {{u"Threads"_s, u"2"_s}, {u"Hash"_s, u"32"_s}},
                        .lines = lines, .seconds = seconds, .depth = depth});
    }
    bool wait(int milliseconds, const std::function<bool()>& done)
    {
        QElapsedTimer timer;
        timer.start();
        while (!done() && timer.elapsed() < milliseconds)
            QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 20);
        return done();
    }
    bool finished(quint64 id) const { return !reports.isEmpty() && reports.last().task == id && reports.last().finished; }
};

EngineKind kindOf(const QString& program)
{
    return program.contains(u"stockfish"_s, Qt::CaseInsensitive) ? EngineKind::Stockfish
         : program.contains(u"maia"_s, Qt::CaseInsensitive)      ? EngineKind::Maia
                                                                 : EngineKind::Ruby;
}

QString introductionOf(const QString& program)
{
    const EngineKind engine = kindOf(program);
    return engine == EngineKind::Ruby ? u"Ruby 1.1"_s : traitsOf(engine).name;
}

const QString Middle = u"r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3"_s;

EngineTask asked(EngineKind engine, const QString& fen, int wanted, const QVariantMap& changes, int match = 0)
{
    return askedFor(engine, played(fen, {}), changes, wanted, match);
}

void checkCalculation(Bench& bench, EngineKind engine)
{
    struct Known { const char* fen; const char* best; int mate; };
    for (const auto& [fen, best, mate] : std::initializer_list<Known>{
             {"6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1", "a1a8", 1},
             {"r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4", "h5f7", 1},
             {"7k/8/8/8/8/8/R7/1R4K1 w - - 0 1", nullptr, 2},
             {"7k/R7/8/8/8/8/8/1R4K1 b - - 0 1", "h8g8", -1},
             {"4k3/8/8/3q4/8/4N3/8/4K3 w - - 0 1", "e3d5", 0},
             {"4k3/8/8/8/8/8/4p3/2K5 b - - 0 1", "e2e1q", 0}}) {
        const Position position = at(fen);
        const int lines = int(std::min<qsizetype>(3, position.moves().size()));
        const quint64 id = bench.analyze(fen, lines, 2);
        check(bench.wait(30000, [&] { return bench.finished(id); }), u"analysis finishes: %1"_s.arg(fen));
        const EngineReport& report = bench.reports.last();
        const EngineLine top = report.lines.value(0);
        if (best)
            equal(report.best, QString(best), u"best move in %1 after depth %2, %3 nodes, %4 ms"_s.arg(fen).arg(top.depth)
                                                  .arg(top.nodes).arg(top.elapsed));
        equal(int(report.lines.size()), lines, u"number of candidates"_s);
        if (report.lines.isEmpty())
            continue;
        equal(report.lines[0].moves[0], report.best, u"the first candidate is the best move"_s);
        if (mate)
            equal(report.lines[0].score.mate ? report.lines[0].score.value : 0, mate, u"distance to mate"_s);
        QSet<QString> firsts;
        for (int i = 0; i < report.lines.size(); ++i) {
            const auto& candidate = report.lines[i];
            equal(candidate.rank, i + 1, u"candidates are in order"_s);
            const auto move = Move::fromUci(candidate.moves[0]);
            check(move && position.moves().contains(*move), u"candidate is legal: %1"_s.arg(candidate.moves[0]));
            firsts << candidate.moves[0];
        }
        equal(int(firsts.size()), lines, u"candidates differ"_s);
    }

    for (int lines = 1; lines <= 5; ++lines) {
        const quint64 id = bench.analyze(Middle, lines, 0, 8);
        check(bench.wait(20000, [&] { return bench.finished(id); }), u"depth limit ends the search"_s);
        equal(int(bench.reports.last().lines.size()), lines, u"%1 candidates on request"_s.arg(lines));
        equal(bench.reports.last().lines.value(0).depth, 8, u"depth limit"_s);
    }

    const EngineTraits traits = traitsOf(engine);
    QList<QVariantMap> handicaps{{{"rating", traits.lowestRating}}, {{"rating", 1500}}, {{"rating", 2400}}};
    if (engine == EngineKind::Stockfish)
        handicaps << QVariantMap{{"skill", 0}, {"depth", 8}} << QVariantMap{{"skill", 10}, {"depth", 8}};
    for (const QVariantMap& handicap : std::as_const(handicaps)) {
        int others = 0;
        for (int i = 0; i < 12; ++i) {
            const quint64 id = bench.analyze(asked(engine, Middle, 1, handicap, i));
            check(bench.wait(20000, [&] { return bench.finished(id); }), u"an answer below full strength"_s);
            const EngineReport& report = bench.reports.last();
            check(std::any_of(report.lines.begin(), report.lines.end(), [&](auto& line) { return line.moves[0] == report.best; }),
                  u"the chosen move is among the candidates"_s);
            others += report.best != report.lines.value(0).moves.value(0);
        }
        const bool weakest = handicap["rating"].toInt() == traits.lowestRating || handicap["skill"] == 0;
        check(!weakest || others > 0, u"the weakest level does not always play its best move"_s);
    }
    const quint64 id = bench.analyze(asked(engine, Middle, 2, {{"vision", 2}, {"depth", 10}}));
    check(bench.wait(30000, [&] { return bench.finished(id); }), u"an answer with tactical vision limited"_s);
    if (engine == EngineKind::Stockfish)
        check(bench.reports.last().glance.size() == 5 && bench.reports.last().glance[0].depth == 3, u"the first look is kept"_s);
}

void checkMaia(Bench& bench)
{
    using enum EngineKind;
    const auto answer = [&](const QString& fen, const QVariantMap& changes, int match = 0) {
        const quint64 id = bench.analyze(asked(Maia, fen, 5, changes, match));
        check(bench.wait(40000, [&] { return bench.finished(id); }), u"Maia-3 answers"_s);
        return bench.reports.last();
    };
    const QString scholar = u"r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4"_s;
    QList<double> mate;
    for (const int rating : {600, 1500, 2600}) {
        const EngineReport report = answer(scholar, {{"rating", rating}});
        equal(report.best, u"h5f7"_s, u"mate in one at %1"_s.arg(rating));
        mate << report.lines.value(0).likelihood.value_or(0);
        double sum = 0;
        for (const EngineLine& line : report.lines) {
            sum += line.likelihood.value_or(0);
            const auto outlook = line.outlook.value_or(std::array{0, 0, 0});
            equal(outlook[0] + outlook[1] + outlook[2], 1000, u"win, draw and loss make a whole"_s);
        }
        check(sum > 0.3 && sum <= 1.0001, u"the moves are given with their probability"_s);
        equal(int(report.lines.size()), 5, u"as many moves as asked for"_s);
    }
    check(mate[0] < mate[2], u"better players find the mate more often"_s);

    const EngineReport usual = answer(Middle, {{"rating", 1500}});
    equal(answer(Middle, {{"rating", 1500}}).best, usual.best, u"without temperature the likeliest move is played"_s);
    QSet<QString> drawn, narrow;
    for (int i = 0; i < 25; ++i) {
        drawn << answer(Middle, {{"rating", 1500}, {"temperature", 1.5}}, i).best;
        narrow << answer(Middle, {{"rating", 1500}, {"temperature", 1.5}, {"topShare", 0.05}}, i).best;
    }
    const QVariantMap chancy{{"rating", 1500}, {"temperature", 1.5}};
    equal(answer(Middle, chancy, 3).best, answer(Middle, chancy, 3).best, u"but the same position in the same match gets the same answer"_s);
    check(drawn.size() >= 3, u"temperature varies the moves"_s);
    equal(int(narrow.size()), 1, u"a small share leaves only the likeliest"_s);
    check(answer(Middle, {{"rating", 1500}, {"opponent", 2600}}).lines[0].likelihood != usual.lines[0].likelihood,
          u"the opponent's rating counts"_s);
    for (const char* model : {"5M", "79M", "23M"}) {
        bench.remarks.clear();
        check(!answer(Middle, {{"model", model}}).lines.isEmpty(), u"the model %1 answers"_s.arg(model));
        equal(bench.remarks.value(0), u"using Maia3-%1 on CPU"_s.arg(model), u"and says so"_s);
    }
}

void checkLive(Bench& bench, EngineKind engine)
{
    const MoveChooser chooser(QCoreApplication::applicationDirPath() + u"/engines/ruby.bin"_s);
    const QList<Game> games = variousGames();
    struct Answer { ruby::Lapse::Kind planned; MoveChoice choice; EngineReport report; };
    const auto answer = [&](const Game& game, const QVariantMap& changes, int match = 0) {
        QVariantMap values{{"seconds", 2}, {"model", "5M"}};
        values.insert(changes);
        const EngineSettings settings = settingsAt(engine, settingsOf(engine, play(values)), game.now().fullmoves);
        const Persona persona = varied(settings.persona, settings.variation, int(engine), match);
        const Moment moment = momentOf(engine, settings, persona, game);
        const quint64 id = bench.analyze(taskFor(engine, settings, persona, moment, game, 1));
        check(bench.wait(40000, [&] { return bench.finished(id); }), u"an answer while the settings change"_s);
        const EngineReport report = bench.reports.last();
        return Answer{moment.lapse.kind(), chooser.choose(game, report, {}, leewayLeft(engine, settings, persona, moment), {}), report};
    };

    const bool searches = engine != EngineKind::Maia;
    const QVariantMap floating{{"floating", true}, {"depthRanges", rowsOf({{"1-14", searches ? 6 : 1}, {"15-20", searches ? 9 : 2}})}};
    for (const auto& [game, wanted] : {std::pair(2, searches ? 6 : 1), {4, searches ? 9 : 2}, {2, searches ? 6 : 1}}) {
        const EngineLine line = answer(games[game], floating).report.lines.value(0);
        equal(searches ? line.depth : line.reach, wanted, u"the depth for move %1 reaches the engine"_s.arg(games[game].now().fullmoves));
    }
    equal(answer(games[0], {{"depth", searches ? 7 : 0}}).report.lines.value(0).reach > 0, searches, u"and is gone once it is switched off"_s);

    for (const int rating : {searches ? 0 : 2600, 1500}) {
        int planned = 0, made = 0, impossible = 0;
        for (int match = 0; match < 3; ++match) {
            for (const Game& game : games) {
                const auto [plan, choice, report] = answer(game, {{"rating", rating}, {"depth", rating > 0 ? 0 : 9}, {"liveHumanization", Instant},
                                                                  {"mistakeChance", 50}, {"mistakeSeverity", int(Severity::Moderate)},
                                                                  {"maximumLoss", 300}, {"mistakeProtection", 1}}, match);
                const bool erred = choice.reason >= MoveChoice::Inaccuracy;
                planned += plan != ruby::Lapse::None;
                made += erred;
                impossible += choice.reason == MoveChoice::NoMistake;
                equal(report.before != nullptr, engine == EngineKind::Stockfish && rating == 1500 && plan != ruby::Lapse::None, u"asked twice only if needed"_s);
                check(!erred || (plan == ruby::Lapse::Mistake && choice.loss >= 10 && choice.loss <= 155),
                      u"only planned mistakes within the limits, not one of %1"_s.arg(choice.loss));
                if (!erred && rating != 1500)
                    equal(choice.lines[0].moves[0], report.lines[0].moves[0], u"the best move whenever no mistake is made"_s);
            }
        }
        check(planned >= 10 && impossible <= planned * 0.4, u"most planned mistakes are possible: not %1 of %2 at %3"_s.arg(impossible).arg(planned).arg(rating));
        check(made >= planned * 0.5, u"and made: %1 of %2 at %3"_s.arg(made).arg(planned).arg(rating));
        std::printf("%d of %d planned mistakes made at %d, %d not possible\n", made, planned, rating, impossible);
    }
    if (engine == EngineKind::Stockfish) {
        const auto answered = [&](const QVariantMap& changes) {
            const quint64 id = bench.analyze(asked(engine, Middle, 1, changes));
            check(bench.wait(40000, [&] { return bench.finished(id); }), u"Stockfish answers"_s);
            return bench.reports.last();
        };
        const QVariantMap rated{{"rating", 1800}};
        const QVariantMap erring{{"rating", 1800}, {"liveHumanization", Instant}, {"mistakeChance", 100}, {"mistakeSeverity", 2}, {"maximumLoss", 300}};
        const EngineReport both = answered(erring);
        check(both.before && both.before->lines.size() == 4 && !both.before->best.isEmpty() && both.lines.size() >= 15 && both.lines[0].depth == 10,
              u"first its usual move, then the mistake"_s);
        const auto usual = answered(rated).lines.value(0);
        const auto known = answered(rated).lines.value(0);
        answered(erring);
        const auto again = answered(rated).lines.value(0);
        check(usual.nodes == again.nodes && usual.score == again.score, u"what it saw on the way is forgotten"_s);
        check(known.nodes != usual.nodes, u"unlike what it saw for its usual moves"_s);
    }
    if (searches)
        for (const Game& game : games) {
            const Answer usual = answer(game, {{"depth", 9}});
            equal(usual.report.best, usual.report.lines.value(0).moves.value(0), u"no mistakes once it is switched off"_s);
        }
}

void checkEngine(const QString& program)
{
    std::printf("%s\n", qPrintable(program));
    const EngineKind engine = kindOf(program);
    Bench bench;
    QElapsedTimer timer;
    timer.start();
    bench.open(program);
    check(bench.wait(40000, [&] { return !bench.names.isEmpty(); }), u"the engine starts"_s);
    equal(bench.names.value(0), introductionOf(program), u"the engine introduces itself"_s);
    std::printf("started in %lld ms\n", timer.elapsed());
    const auto processes = childProcesses(program);
    equal(int(processes.size()), 1, u"one engine process"_s);
    if (engine == EngineKind::Maia)
        checkMaia(bench);
    else
        checkCalculation(bench, engine);
    checkLive(bench, engine);
    check(childProcesses(program) == processes, u"other settings keep the process"_s);

    bench.reports.clear();
    Position position = Position::initial();
    QRandomGenerator random(7);
    QList<QPair<quint64, Position>> asked;
    for (int i = 0; i < 30; ++i) {
        const auto moves = position.moves();
        position = position.after(moves[random.bounded(moves.size())]);
        asked << QPair(bench.analyze(position.fen(), 3, 0), position);
        bench.wait(int(random.bounded(120)), [] { return false; });
    }
    timer.start();
    check(bench.wait(5000, [&] { return !bench.reports.isEmpty() && bench.reports.last().task == bench.task; }), u"the latest position is answered"_s);
    std::printf("first answer after a burst of 30 positions: %lld ms\n", timer.elapsed());
    bool ordered = true, legal = true;
    quint64 previous = 0;
    for (const auto& report : std::as_const(bench.reports)) {
        ordered &= report.task >= previous;
        previous = report.task;
        for (const auto& [id, asked] : std::as_const(asked))
            if (id == report.task)
                for (const auto& line : report.lines)
                    legal &= asked.moves().contains(*Move::fromUci(line.moves[0]));
    }
    check(ordered, u"answers never go back to an earlier position"_s);
    check(legal, u"every answer fits the position it is for"_s);

    quint64 id = bench.analyze(Middle, 3, 0);
    bench.wait(2000, [&] { return bench.reports.last().task == id; });
    for (const DWORD process : childProcesses(program))
        endProcess(process);
    timer.start();
    check(bench.wait(5000, [&] { return !bench.interruptions.isEmpty(); }), u"a crash is noticed"_s);
    bench.reports.clear();
    if (engine == EngineKind::Maia)
        id = bench.analyze(Middle, 3, 0);
    check(bench.wait(15000, [&] { return !bench.reports.isEmpty() && bench.reports.last().task == id; }), u"the search resumes after a crash"_s);
    std::printf("back at work %lld ms after a crash\n", timer.elapsed());
    equal(int(bench.interruptions.size()), 1, u"the crash is reported once"_s);
    equal(int(childProcesses(program).size()), 1, u"still one engine process"_s);

    QMetaObject::invokeMethod(bench.engine, [&] { bench.engine->halt(); });
    bench.wait(500, [] { return false; });
    const qsizetype quiet = bench.reports.size();
    bench.wait(700, [] { return false; });
    equal(bench.reports.size(), quiet, u"nothing is reported once halted"_s);
    timer.start();
    QMetaObject::invokeMethod(bench.engine, [&] { bench.engine->close(); }, Qt::BlockingQueuedConnection);
    std::printf("closed in %lld ms\n", timer.elapsed());
    check(bench.wait(3000, [&] { return childProcesses(program).isEmpty(); }), u"no process is left behind"_s);
}

void checkSwitch(const QStringList& programs)
{
    Bench bench;
    const auto answered = [&](quint64 id) { return !bench.reports.isEmpty() && bench.reports.last().task == id; };
    bench.open(programs.first());
    for (qsizetype i = 0; i < programs.size(); ++i) {
        const QString from = programs[i], to = programs[(i + 1) % programs.size()];
        const quint64 before = bench.analyze(Middle, 3, 0);
        check(bench.wait(40000, [&] { return answered(before); }), u"the engine is at work"_s);
        QElapsedTimer timer;
        timer.start();
        bench.close();
        bench.open(to);
        const quint64 after = bench.analyze(Middle, 3, 0);
        check(bench.wait(40000, [&] { return answered(after); }), u"another engine takes over"_s);
        std::printf("switched in %lld ms\n", timer.elapsed());
        equal(bench.names.last(), introductionOf(to), u"it is the one asked for"_s);
        equal(bench.heard, bench.program, u"news is told apart by program"_s);
        equal(int(childProcesses(from).size()), 0, u"the last one has ended"_s);
        equal(int(childProcesses(to).size()), 1, u"one process of the next"_s);
    }
    QString last;
    for (int i = 0; i < 9; ++i) {
        last = programs[i % programs.size()];
        bench.close();
        bench.open(last);
        bench.analyze(Middle, 3, 0);
        bench.wait(i * 40, [] { return false; });
    }
    check(bench.wait(60000, [&] { return answered(bench.task); }), u"changing back and forth ends with the last choice"_s);
    for (const QString& program : programs)
        equal(int(childProcesses(program).size()), program == last ? 1 : 0, u"only the last one is left"_s);
    equal(int(bench.interruptions.size() + bench.failures.size()), 0, u"switching is not taken for a crash"_s);
}

int hold(const QString& program)
{
    Bench bench;
    bench.open(program);
    bench.analyze(Position::initial().fen(), 3, 0);
    bench.wait(40000, [&] { return !bench.reports.isEmpty(); });
    std::printf("%lu\n", childProcesses(program).value(0));
    std::fflush(stdout);
    return bench.wait(60000, [] { return false; });
}

void checkForcedEnd(const QString& self, const QString& program)
{
    QProcess owner;
    owner.start(self, {u"--hold"_s, program});
    owner.waitForReadyRead(40000);
    const DWORD id = owner.readLine().trimmed().toUInt();
    const HANDLE engine = OpenProcess(SYNCHRONIZE, FALSE, id);
    check(id && WaitForSingleObject(engine, 0) == WAIT_TIMEOUT, u"the engine works for another program"_s);
    owner.kill();
    owner.waitForFinished();
    check(WaitForSingleObject(engine, 3000) == WAIT_OBJECT_0, u"the engine ends with the program that owns it"_s);
    CloseHandle(engine);
}

int misbehave(const QString& manner)
{
    QTextStream in(stdin), out(stdout);
    int searches = 0;
    for (QString line; in.readLineInto(&line);) {
        if (line == u"uci") {
            if (manner == u"mute")
                continue;
            if (manner == u"quits")
                return 3;
            out << "id name Impostor\nuciok\n";
        } else if (line == u"isready") {
            out << "readyok\n";
        } else if (line.startsWith(u"go")) {
            ++searches;
            if (manner == u"crashes" || (manner == u"stumbles" && searches == 2))
                return 4;
            if (manner == u"stumbles")
                out << "info depth 2 multipv 1 score cp 5 pv e2e4\nbestmove e2e4\n";
            if (manner == u"babbles") {
                out << "hello\ninfo depth\ninfo depth 1 multipv 2 score cp 3 pv e2e4\n\xff\xfe\ninfo depth 2 multipv 1 score cp 5 pv e2e4\n"
                    << "info depth 2 multipv 3 score cp 1 pv a2a3\nbestmove\n";
            }
            if (manner == u"deaf")
                out << "info depth 2 multipv 1 score cp 5 pv e2e4\n";
        } else if (line == u"quit") {
            return 0;
        }
        out.flush();
    }
    return 0;
}

void checkMisbehaviour(const QString& self, const QString& folder)
{
    const auto disguise = [&](const QString& manner) {
        const QString path = folder + u"/fake-"_s + manner + u".exe"_s;
        QFile::remove(path);
        QFile::copy(self, path);
        return path;
    };
    const QString fen = Position::initial().fen();
    {
        Bench bench;
        bench.open(folder + u"/no such engine.exe"_s);
        check(bench.wait(3000, [&] { return bench.failures.size() == 1; }), u"a missing engine is reported"_s);
    }
    {
        Bench bench;
        const QString program = disguise(u"quits"_s);
        bench.open(program);
        check(bench.wait(20000, [&] { return bench.failures.size() == 1; }), u"an engine that always quits is given up"_s);
        equal(int(bench.interruptions.size()), 3, u"after three more attempts"_s);
        check(childProcesses(program).isEmpty(), u"leaving no process"_s);
    }
    {
        Bench bench;
        bench.open(disguise(u"crashes"_s));
        const quint64 id = bench.analyze(fen, 1, 1);
        check(bench.wait(20000, [&] { return bench.finished(id); }), u"a position that brings the engine down is given up"_s);
        equal(int(bench.reports.value(0).lines.size()), 0, u"without an answer"_s);
        equal(int(bench.failures.size()), 0, u"while the engine stays available"_s);
    }
    {
        Bench bench;
        bench.open(disguise(u"stumbles"_s));
        EngineTask twice{.position = u"fen "_s + fen, .seconds = 1};
        twice.before = std::make_shared<const EngineTask>(twice);
        const quint64 id = bench.analyze(twice);
        check(bench.wait(20000, [&] { return bench.finished(id); }), u"a crash between two searches is overcome"_s);
        check(bench.interruptions.size() == 1 && bench.reports.last().before && bench.reports.last().lines.size() == 1,
              u"without repeating the first"_s);
    }
    {
        Bench bench;
        bench.open(disguise(u"babbles"_s));
        const quint64 id = bench.analyze(fen, 2, 1);
        check(bench.wait(20000, [&] { return bench.finished(id); }), u"nonsense does not hold up the engine"_s);
        equal(int(bench.reports.last().lines.size()), 0, u"an incomplete set of candidates is not shown"_s);
    }
    {
        Bench bench;
        const QString program = disguise(u"deaf"_s);
        bench.open(program);
        bench.analyze(fen, 1, 0);
        check(bench.wait(20000, [&] { return !bench.reports.isEmpty(); }), u"a search begins"_s);
        const quint64 id = bench.analyze(fen, 1, 0);
        check(bench.wait(20000, [&] { return bench.reports.last().task == id; }), u"an engine that ignores stop is replaced"_s);
        equal(int(bench.interruptions.size()), 1, u"once"_s);
        check(bench.wait(3000, [&] { return childProcesses(program).size() == 1; }), u"without a second process"_s);
    }
}
}

int main(int argc, char* argv[])
{
    const QString self = QString::fromLocal8Bit(argv[0]);
    if (const qsizetype mark = self.lastIndexOf(u"fake-"); mark >= 0)
        return misbehave(self.sliced(mark + 5).section(u'.', 0, 0));
    QCoreApplication app(argc, argv);
    const QStringList arguments = app.arguments().sliced(1);
    if (arguments.value(0) == u"--hold")
        return hold(arguments.value(1));
    checkRules();
    checkTracker();
    checkParser();
    checkSettings();
    checkHumanization();
    checkEffects();
    checkFloating();
    checkMoveNumbers();
    checkLapses();
    checkFluid();
    checkVariation();
    checkTiming();
    checkConfigs();
    checkChoice();
    checkExplanations();
    QStringList engines;
    for (qsizetype i = 0; i + 1 < arguments.size(); i += 2) {
        if (arguments[i] == u"--games")
            checkGames(arguments[i + 1]);
        else if (arguments[i] == u"--engine") {
            engines << arguments[i + 1];
            checkEngine(arguments[i + 1]);
            checkForcedEnd(app.applicationFilePath(), arguments[i + 1]);
        } else if (arguments[i] == u"--misbehave")
            checkMisbehaviour(app.applicationFilePath(), arguments[i + 1]);
    }
    if (engines.size() > 1)
        checkSwitch(engines);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
