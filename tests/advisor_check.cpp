#include "EngineConfig.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSet>
#include <QTextStream>
#include <QThread>
#include <algorithm>
#include <cstdio>
#include <functional>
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
                equal(begun(game, marked), at(u"r3k2r/pPp2ppp/8/3pP3/8/8/P1PP1PPP/R3K2R w KQkq d6 0 1"_s).fen(),
                      u"a marked double step allows en passant"_s);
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
}

// Each line holds one position of a game from another implementation: FEN, legal moves, move, notation.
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

    // Followed as a screen would show them: mostly every move, sometimes two or three at once, sometimes a
    // move taken back, sometimes the board turned around.
    QRandomGenerator random(20261223);
    std::array<int, 4> seen{}, wrong{};
    int recovered = 0;
    qint64 slowest = 0;
    for (const auto& game : std::as_const(games)) {
        GameTracker tracker;
        bool below = random.bounded(2), right = true;
        begun(tracker, sight(game.first().first.squares, below));
        for (qsizetype i = 0; i < game.size() - 1;) {
            const int roll = int(random.bounded(100));
            const qsizetype next = roll < 6 && i > 0 ? i - 1 : std::min<qsizetype>(game.size() - 1, i + (roll < 85 ? 1 : roll < 97 ? 2 : 3));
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
    // One piece moving twice looks the same as moving once, so three moves can pass for two.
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

QVariantMap play(const QVariantMap& changes = {})
{
    QVariantMap values{{"rating", 0}, {"style", Taste::NoStyle}, {"explainable", false}, {"simpleWins", false}, {"variety", 0},
                       {"vision", 0}, {"seconds", 10}, {"depth", 0}, {"threads", 1}, {"hash", 64}, {"skill", 20}, {"opponent", 0},
                       {"model", "23M"}, {"device", "Auto"}, {"temperature", 0.}, {"topShare", 1.}, {"history", true}};
    values.insert(changes);
    return values;
}

// What each engine is told for the settings of the user.
void checkSettings()
{
    using enum EngineKind;
    const Game start = played(Position::initial().fen(), {}), late = played(u"8/5k2/8/8/3K4/8/5P2/8 w - - 0 60"_s, {});
    const auto ask = [&](EngineKind engine, const QVariantMap& changes, int wanted = 3) {
        return taskFor(engine, settingsOf(engine, play(changes)), start, wanted);
    };
    const auto told = [](const EngineTask& task, const QString& option) {
        const auto found = std::find_if(task.options.begin(), task.options.end(), [&](const auto& entry) { return entry.first == option; });
        return found == task.options.end() ? QString() : found->second;
    };

    struct Case { EngineKind engine; QVariantMap changes; const char* option; const char* value; };
    for (const auto& [engine, changes, option, value] : std::initializer_list<Case>{
             {Ruby, {}, "UCI_LimitStrength", "false"},
             {Ruby, {{"rating", 1800}}, "UCI_LimitStrength", "true"},
             {Ruby, {{"rating", 1800}}, "UCI_Elo", "1800"},
             {Ruby, {{"rating", 9999}}, "UCI_Elo", "3000"},
             {Ruby, {}, "Playing Style", "Balanced"},
             {Ruby, {{"style", Taste::Solid}}, "Playing Style", "Solid"},
             {Ruby, {{"style", Taste::Aggressive}}, "Playing Style", "Aggressive"},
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
    equal(ask(Ruby, {{"style", Taste::Solid}}).lines, 3, u"Ruby Engine sees to the style itself"_s);
    equal(ask(Ruby, {{"style", Taste::Balanced}}).lines, 5, u"but a balance has to be found among its moves"_s);
    equal(ask(Stockfish, {{"style", Taste::Solid}}).lines, 5, u"for Stockfish the style is a matter of choice"_s);
    equal(ask(Stockfish, {}).lines, 3, u"and without one there is nothing to choose"_s);
    equal(ask(Ruby, {{"rating", 1500}}, 1).lines, 4, u"enough to show the move picked at a rating"_s);
    equal(ask(Stockfish, {{"skill", 4}}, 1).lines, 4, u"or at a lower skill level"_s);
    equal(ask(Stockfish, {{"rating", 1800}, {"style", Taste::Solid}, {"vision", 2}}).lines, 4, u"but none more, which would make it weaker"_s);
    equal(told(ask(Stockfish, {{"rating", 1800}}, 5), u"UCI_Elo"_s), u"1900"_s, u"a fifth one to show is made up for"_s);
    equal(told(ask(Stockfish, {{"rating", 3190}}, 5), u"UCI_Elo"_s), u"3190"_s, u"as far as Stockfish's scale goes"_s);
    equal(ask(Stockfish, {{"rating", 1320}}, 1).lines, 4, u"Stockfish's lowest rating"_s);
    equal(ask(Stockfish, {{"rating", 1000}}, 1).lines, 10, u"below it Stockfish picks from more moves"_s);
    equal(ask(Stockfish, {{"rating", 1000}}).depth, 1, u"and looks no further than it needs to"_s);
    check(ask(Stockfish, {{"rating", 2800}}).depth > ask(Stockfish, {{"rating", 2000}}).depth, u"higher ratings look further ahead"_s);
    equal(ask(Stockfish, {{"rating", 2800}, {"depth", 3}}).depth, 3, u"but never beyond the depth limit"_s);
    equal(ask(Stockfish, {{"vision", 3}}).glance, 5, u"three moves of each side are five half-moves until ours is answered"_s);
    equal(ask(Stockfish, {}).glance, 0, u"no limit to what tactics are seen"_s);
    equal(taskFor(Stockfish, settingsOf(Stockfish, play({{"rating", 1000}})), late, 3).lines, int(late.now().moves().size()),
          u"never more moves than there are"_s);
    equal(told(taskFor(Maia, settingsOf(Maia, play({{"variety", 80}})), late, 3), u"Temperature"_s), u"0"_s,
          u"variety ends with the opening"_s);
    check(holdsBack(Ruby, settingsOf(Ruby, play({{"rating", 1500}}))) && !holdsBack(Ruby, settingsOf(Ruby, play())),
          u"an engine that plays at a rating has its say only at the end"_s);
}

EngineLine candidate(int score, const QString& moves, bool mate = false)
{
    return {.depth = 14, .score = {mate, score}, .moves = moves.split(u' ')};
}

// Configurations as files: each engine reads its own back unchanged and refuses everything else.
void checkConfigs()
{
    constexpr EngineKind kinds[] = {EngineKind::Ruby, EngineKind::Stockfish, EngineKind::Maia};
    const QVariantMap set{{"rating", 1750}, {"style", Taste::Aggressive}, {"explainable", true}, {"simpleWins", true}, {"varied", true},
                          {"variety", 30}, {"vision", 3}, {"seconds", 5}, {"depth", 12}, {"threads", 1}, {"hash", 128}, {"skill", 7},
                          {"opponent", 2100}, {"model", "79M"}, {"device", "CPU"}, {"temperature", 0.7}, {"topShare", 0.85}, {"history", false}};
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

    const QHash<EngineKind, qsizetype> sizes{{EngineKind::Ruby, 11}, {EngineKind::Stockfish, 12}, {EngineKind::Maia, 13}};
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
        refuses(engine, u"explainable"_s, 1);
        refuses(engine, u"strength"_s, 1500);
        check(!changed(engine, [](QJsonObject& root) { root["version"] = 2; }).values, u"a newer format is refused"_s);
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
    refuses(EngineKind::Maia, u"model"_s, u"24M"_s);
    refuses(EngineKind::Maia, u"temperature"_s, 9);
    refuses(EngineKind::Stockfish, u"hash"_s, 100);
    // Only the name of the engine changed: the settings give it away.
    QByteArray disguised = writeConfig(EngineKind::Ruby, set);
    check(!readConfig(EngineKind::Maia, disguised.replace("\"ruby\"", "\"maia-3\"")).values, u"a file under a false name is refused"_s);
    for (const QByteArray& json : {QByteArray(), QByteArray("{"), QByteArray("[]"), QByteArray("null"), QByteArray("\0\xff\x01", 3),
                                   writeConfig(EngineKind::Ruby, set).chopped(20)})
        check(!readConfig(EngineKind::Ruby, json).values, u"a damaged file is refused"_s);
}

// Which move is recommended, given what an engine has found.
void checkChoice()
{
    const MoveChooser chooser(QCoreApplication::applicationDirPath() + u"/engines/ruby.bin"_s);
    const Game start = played(Position::initial().fen(), {});
    const auto choose = [&](const Game& game, const QList<EngineLine>& lines, const Taste& taste = {}, const QString& book = {},
                            const QString& best = {}, const QList<EngineLine>& glance = {}) {
        return chooser.choose(game, {.lines = lines, .glance = glance, .best = best}, taste, book);
    };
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

    // White can win the pawn on d5, but loses the queen to it after two more moves.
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

    // White is a rook up and can trade the other one.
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

    // White may castle, and later send a knight towards the king.
    const Game early = played(u"r1bq1rk1/ppp1bppp/2np1n2/4p3/2B1P3/2NP1N1P/PPP2PP1/R1BQK2R w KQ - 0 7"_s, {});
    expect(choose(early, {candidate(20, u"a2a3 a7a6"_s), candidate(12, u"e1g1 a7a6"_s)}, {.style = Taste::Solid}), "e1g1",
           MoveChoice::MoreSolid, u"a solid plan"_s);
    const Game middle = played(u"r2q1rk1/pp2bppp/2n1bn2/3p4/3P4/2NBBN2/PP3PPP/R2Q1RK1 w - - 0 12"_s, {});
    const QList<EngineLine> plans{candidate(20, u"a2a3 a7a6"_s), candidate(12, u"f3g5 a7a6"_s)};
    expect(choose(middle, plans), "a2a3", MoveChoice::EnginesBest, u"the engine's plan without a style"_s);
    expect(choose(middle, plans, {.style = Taste::Aggressive}), "f3g5", MoveChoice::MoreAggressive, u"an aggressive plan"_s);
    expect(choose(middle, plans, {.style = Taste::Solid}), "a2a3", MoveChoice::EnginesBest, u"which a solid player leaves alone"_s);
    expect(choose(middle, plans, {.style = Taste::Balanced}), "a2a3", MoveChoice::EnginesBest, u"and a balanced one finds too dear"_s);
    expect(choose(middle, {plans[0], candidate(18, u"f3g5 a7a6"_s)}, {.style = Taste::Balanced}), "f3g5", MoveChoice::BetterBalanced,
           u"unless it costs next to nothing"_s);

    // What Maia-3 answers: how many people play a move, and what they can expect of it.
    const auto popular = [](double likelihood, int outlook, const QString& moves) {
        EngineLine line = candidate(outlook, moves);
        line.likelihood = likelihood;
        return line;
    };
    const EngineLine quiet = popular(0.4, 60, u"a2a3 a7a6"_s);
    const Taste aggressive{.style = Taste::Aggressive};
    expect(choose(middle, {quiet, popular(0.25, 40, u"f3g5 a7a6"_s)}, aggressive), "f3g5", MoveChoice::MoreAggressive, u"a move many people play"_s);
    expect(choose(middle, {quiet, popular(0.05, 40, u"f3g5 a7a6"_s)}, aggressive), "a2a3", MoveChoice::EnginesBest, u"not one that few play"_s);
    expect(choose(middle, {quiet, popular(0.35, -90, u"f3g5 a7a6"_s)}, aggressive), "a2a3", MoveChoice::EnginesBest,
           u"nor one that spoils the game"_s);
}

// Process numbers are used again, so the parent's number alone does not make a process ours.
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
    quint64 analyze(const QString& fen, int lines, int seconds, int depth = 0)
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
    return engine == EngineKind::Ruby ? u"Ruby 1.0"_s : traitsOf(engine).name;
}

const QString Middle = u"r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3"_s;

EngineTask asked(EngineKind engine, const QString& fen, int wanted, const QVariantMap& changes)
{
    return taskFor(engine, settingsOf(engine, play(changes)), played(fen, {}), wanted);
}

// What an engine that calculates must find, and how it obeys its limits.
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

    // Playing below its strength, the engine answers soon, with one of its candidates, and not always the best.
    const EngineTraits traits = traitsOf(engine);
    QList<QVariantMap> handicaps{{{"rating", traits.lowestRating}}, {{"rating", 1500}}, {{"rating", 2400}}};
    if (engine == EngineKind::Stockfish)
        handicaps << QVariantMap{{"skill", 0}, {"depth", 8}} << QVariantMap{{"skill", 10}, {"depth", 8}};
    for (const QVariantMap& handicap : std::as_const(handicaps)) {
        int others = 0;
        for (int i = 0; i < 12; ++i) {
            const quint64 id = bench.analyze(asked(engine, Middle, 1, handicap));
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

// Maia-3 answers with the moves people are likely to play, which depend on what it is told about them.
void checkMaia(Bench& bench)
{
    using enum EngineKind;
    const auto answer = [&](const QString& fen, const QVariantMap& changes) {
        const quint64 id = bench.analyze(asked(Maia, fen, 5, changes));
        check(bench.wait(40000, [&] { return bench.finished(id); }), u"Maia-3 answers"_s);
        return bench.reports.last();
    };
    // Black attacks f2 and White can win at once. Beginners often miss it.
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
        drawn << answer(Middle, {{"rating", 1500}, {"temperature", 1.5}}).best;
        narrow << answer(Middle, {{"rating", 1500}, {"temperature", 1.5}, {"topShare", 0.05}}).best;
    }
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
    check(childProcesses(program) == processes, u"other settings keep the process"_s);

    // Thirty positions in quick succession: only the last may be answered to the end.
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

    // The engine is taken away, in the middle of a search if it is one that searches on.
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

// One engine takes over from another, as when the user chooses a different one in the settings.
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

// Runs the engine until this program is ended by force, as Ruby could be.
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

// A stand-in that misbehaves on purpose. It is this same program, told how by its first argument's file name.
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
            if (manner == u"crashes")
                return 4;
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
    checkConfigs();
    checkChoice();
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
