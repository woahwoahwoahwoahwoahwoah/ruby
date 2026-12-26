#include "MoveIdeas.h"
#include "engine/evaluation.hpp"
#include <QCoreApplication>
#include <algorithm>

using namespace ruby;

namespace {
constexpr int PawnWorth = SeeValue[Pawn];
constexpr int Hopeless = 3 * PawnWorth;
constexpr Bitboard Center = square_bb(D4) | square_bb(E4) | square_bb(D5) | square_bb(E5);
constexpr Bitboard MiddleFiles = file_bb(FileD) | file_bb(FileE);
constexpr Bitboard EdgeFiles = file_bb(FileA) | file_bb(FileH);

Bitboard passedPawns(const Position& position, Color side)
{
    Bitboard passed = 0;
    for (Bitboard pawns = position.pieces(side, Pawn); pawns;) {
        const Square pawn = pop_lsb(pawns);
        if (isPassed(position, side, pawn))
            passed |= pawn;
    }
    return passed;
}

bool isIsolated(const Position& position, Color side, Square square)
{
    return !(adjacent_files(file_bb(square)) & position.pieces(side, Pawn));
}

bool isBackward(const Position& position, Color side, Square square)
{
    const Bitboard helpers = adjacent_files(file_bb(square)) & ~forward_ranks(side, square) & position.pieces(side, Pawn);
    return !helpers && (pawn_attacks(side, square + pawn_push(side)) & position.pieces(~side, Pawn));
}

bool isOutpost(const Position& position, Color side, Square square)
{
    const Rank rank = relative_rank(side, square);
    return rank >= Rank4 && rank <= Rank6 && !(pawn_attack_span(side, square) & position.pieces(~side, Pawn))
        && (pawn_attacks(~side, square) & position.pieces(side, Pawn)) && position.count(~side, Pawn) >= 4 && game_phase(position) >= 6;
}

Bitboard pawnGuard(const Position& position, Color side)
{
    Bitboard guarded = 0;
    for (Bitboard pawns = position.pieces(side, Pawn); pawns;)
        guarded |= pawn_attacks(side, pop_lsb(pawns));
    return guarded;
}

int roomOf(const Position& position, Square square)
{
    const Color side = color_of(position.piece_on(square));
    return popcount(attacksFrom(position, square) & ~position.pieces(side) & ~pawnGuard(position, ~side));
}

bool hasFiles(const Position& position)
{
    return popcount(position.pieces(Pawn)) >= 6;
}

int centerDistance(Square square)
{
    return std::min({distance(square, D4), distance(square, E4), distance(square, D5), distance(square, E5)});
}

class Strategy {
    Q_DECLARE_TR_FUNCTIONS(Strategy)

public:
    explicit Strategy(const MoveStudy& study) : m(study) {}

    std::vector<Idea> ideas();

private:
    void castle();
    void prepareCastling();
    void develop();
    void claimCenter();
    void gainCenter();
    void prepareFianchetto();
    void openLines();
    void useFile();
    void invade();
    void settle();
    void head();
    void advancePassed();
    void stopPassed();
    void damagePawns();
    void challenge();
    void prepareBreak();
    void denySquares();
    void denyAdvance();
    void openEscape();
    void preventCastling();
    void keepBishops();
    void gainTime();
    void simplify();
    void activateKing();
    void connectRooks();
    void pressPawn();
    void aimAtKing();
    void improve();

    void add(int weight, Bitboard about, const QString& brief, const QString& full, const QString& detail = {});
    QString there(Square square) const { return pieceOn(m.after, square); }
    QString theirs() const { return tr("%1's").arg(wordFor(m.them)); }
    QString squaresOf(Bitboard squares) const;
    bool makesPossible(Move step) const;
    Bitboard castlingPath() const;
    static QString castlingOn(Bitboard path);

    const MoveStudy& m;
    std::vector<Idea> m_ideas;
};

std::vector<Idea> Strategy::ideas()
{
    if (!m.sound() || (m.check && LegalMoves(m.after).size() == 0))
        return {};
    castle();
    prepareCastling();
    develop();
    claimCenter();
    gainCenter();
    prepareFianchetto();
    openLines();
    useFile();
    invade();
    settle();
    head();
    advancePassed();
    stopPassed();
    damagePawns();
    challenge();
    prepareBreak();
    denySquares();
    denyAdvance();
    openEscape();
    preventCastling();
    keepBishops();
    gainTime();
    simplify();
    activateKing();
    connectRooks();
    pressPawn();
    aimAtKing();
    if (m_ideas.empty())
        improve();
    return m_ideas;
}

void Strategy::add(int weight, Bitboard about, const QString& brief, const QString& full, const QString& detail)
{
    m_ideas.push_back({.weight = weight, .tactical = false, .brief = brief, .full = full, .detail = detail, .about = about});
}

QString Strategy::squaresOf(Bitboard squares) const
{
    QStringList names;
    while (squares)
        names << wordFor(pop_lsb(squares));
    return listOf(names);
}

void Strategy::castle()
{
    if (m.move.type() != MoveType::Castling)
        return;
    const Square rook = m.to > m.from ? Square(m.to - 1) : Square(m.to + 1);
    const Bitboard front = king_attacks(m.to) & forward_ranks(m.us, m.to);
    const bool sheltered = popcount((front | shift_up(m.us, front)) & m.after.pieces(m.us, Pawn)) >= 2;
    const Bitboard file = file_bb(rook);
    const bool open = !(file & m.after.pieces(Pawn)), halfOpen = !(file & m.after.pieces(m.us, Pawn));
    const QString goal = open       ? tr("the open %1").arg(fileOf(rook))
                         : halfOpen ? tr("the half-open %1").arg(fileOf(rook))
                                    : tr("the center");
    const QString exposed = file_bb(m.from) & m.after.pieces(m.us, Pawn)
                                ? QString()
                                : tr("The king leaves the %1, where no pawn of its own protects it.").arg(fileOf(m.from));
    if (sheltered)
        add(480, 0, tr("brings the king to safety"), tr("brings the king to safety behind its pawns and the rook closer to %1").arg(goal), exposed);
    else
        add(400, 0, tr("brings the rook into play"), tr("brings the rook closer to %1").arg(goal), exposed);
}

Bitboard Strategy::castlingPath() const
{
    const Square king = m.before.king_square(m.us);
    for (const bool kingside : {true, false}) {
        const int right = m.us == White ? (kingside ? WhiteKingside : WhiteQueenside) : (kingside ? BlackKingside : BlackQueenside);
        const Bitboard path = between_bb(king, relative_square(m.us, kingside ? H1 : A1));
        if (m.before.can_castle(right) && (path & m.before.occupied()) == square_bb(m.from) && !(path & m.to))
            return path;
    }
    return 0;
}

QString Strategy::castlingOn(Bitboard path)
{
    return path & file_bb(FileD) ? tr("clears the way for castling queenside") : tr("clears the way for castling");
}

void Strategy::prepareCastling()
{
    const Bitboard path = castlingPath();
    const bool follows = std::ranges::any_of(m.line, [&](Move next) { return next.type() == MoveType::Castling && (path & next.to()); });
    if (follows && m.placed == Queen && !m.taken && m.stays())
        add(380, 0, castlingOn(path), castlingOn(path));
}

void Strategy::develop()
{
    const Bitboard homes = m.piece == Knight ? square_bb(B1) | G1 : m.piece == Bishop ? square_bb(C1) | F1 : 0;
    if (!(homes & relative_square(m.us, m.from)) || relative_rank(m.us, m.to) == Rank1 || m.before.fullmove() > 20)
        return;
    const QString piece = wordFor(m.piece);
    const Bitboard central = m.reach() & Center;
    QStringList merits{tr("develops the %1").arg(piece)};
    if (central)
        merits << tr("covers %1").arg(squaresOf(central));
    if (const Bitboard path = castlingPath())
        merits << castlingOn(path);
    add(370 + 10 * popcount(central) + 20 * (int(merits.size()) - 1), 0,
        central ? tr("develops the %1 toward the center").arg(piece) : tr("develops the %1").arg(piece), listOf(merits));
}

void Strategy::claimCenter()
{
    if (m.piece != Pawn || m.taken || game_phase(m.before) < 20 || m.before.fullmove() > 15)
        return;
    const Bitboard covered = pawn_attacks(m.us, m.to), central = covered & Center;
    const Rank rank = relative_rank(m.us, m.to);
    if ((Center & m.to) && rank >= Rank4) {
        add(410, covered, tr("claims space in the center"), tr("puts a pawn in the center, where it controls %1").arg(squaresOf(covered)));
    } else if (central && rank >= Rank4) {
        add(380, covered, tr("fights for the center"), tr("fights for the center by controlling %1").arg(squaresOf(central)));
    } else if (const Bitboard own = central & m.after.pieces(m.us, Pawn)) {
        add(330, own, tr("supports the pawn on %1").arg(wordFor(lsb(own))), tr("supports the pawn on %1").arg(wordFor(lsb(own))));
    }
}

void Strategy::gainCenter()
{
    if (!m.score || m.piece != Pawn || m.taken != Pawn || (MiddleFiles & m.from) || !(MiddleFiles & m.victim) || m.line.size() < 2)
        return;
    const auto majority = [&](const Position& position) {
        const Bitboard pawns = position.pieces(Pawn) & MiddleFiles;
        return popcount(pawns & position.pieces(m.us)) - popcount(pawns & position.pieces(m.them));
    };
    if (m.line[1].to() != m.to || type_of(m.after.piece_on(m.line[1].from())) == Pawn || majority(m.before) > 0 || majority(m.path[2]) < 1)
        return;
    add(420, square_bb(m.victim), tr("trades a wing pawn for a center pawn"),
        tr("trades a wing pawn for the pawn on %1, so that %2 has more pawns in the center").arg(wordFor(m.victim), wordFor(m.us)));
}

void Strategy::prepareFianchetto()
{
    const Square bishop = relative_square(m.us, file_of(m.from) == FileB ? C1 : F1);
    const bool opens = m.piece == Pawn && ((square_bb(B2) | G2) & relative_square(m.us, m.from)) && m.to == m.from + pawn_push(m.us);
    if (!opens || m.before.piece_on(bishop) != make_piece(m.us, Bishop))
        return;
    const QString where = wordFor(m.from);
    if (std::ranges::find(m.line, Move(bishop, m.from)) != m.line.end())
        add(375, square_bb(m.from), tr("prepares to develop the bishop to %1").arg(where),
            tr("prepares to develop the bishop to %1, on the long diagonal").arg(where));
    else if (!m.score)
        add(330, square_bb(m.from), tr("makes room for the bishop on %1").arg(where),
            tr("makes room for the bishop on %1, on the long diagonal").arg(where));
}

void Strategy::openLines()
{
    if (m.move.type() == MoveType::Castling)
        return;
    QStringList names;
    Bitboard about = 0;
    PieceType freed = NoPieceType;
    for (const PieceType type : {Bishop, Rook, Queen}) {
        for (Bitboard sliders = m.before.pieces(m.us, type) & ~square_bb(m.from); sliders;) {
            const Square slider = pop_lsb(sliders);
            const Bitboard then = attacksFrom(m.before, slider), now = attacksFrom(m.after, slider);
            const bool falls = m.risk(slider) || (m.line.size() > 1 && m.line[1].to() == slider);
            if (!(then & m.from) || falls || popcount(now & ~then & ~m.after.pieces(m.us)) < 3)
                continue;
            names << tr("the %1").arg(there(slider));
            about |= slider;
            freed = type;
        }
    }
    if (names.isEmpty())
        return;
    const Square one = lsb(about);
    const bool alongFile = freed == Rook && file_of(one) == file_of(m.from);
    const QString full = names.size() > 1 ? tr("opens lines for %1").arg(listOf(names))
                         : freed == Bishop ? tr("opens the diagonal of the %1").arg(there(one))
                         : alongFile       ? tr("opens the %1 for the %2").arg(fileOf(one), there(one))
                                           : tr("opens a line for the %1").arg(there(one));
    add(340 + 15 * int(names.size()), about, names.size() > 1 ? tr("opens lines for other pieces") : tr("opens a line for the %1").arg(wordFor(freed)), full);
}

void Strategy::useFile()
{
    if ((m.placed != Rook && m.placed != Queen) || file_of(m.from) == file_of(m.to) || m.taken)
        return;
    const Bitboard file = file_bb(m.to), own = file & m.after.pieces(m.us, Pawn), enemy = file & m.after.pieces(m.them, Pawn);
    const QString name = fileOf(m.to);
    if (m.placed == Rook) {
        const Bitboard ahead = forward_file(m.us, m.to);
        for (Bitboard passed = passedPawns(m.after, m.us) & ahead; passed;) {
            const Square pawn = pop_lsb(passed);
            add(450, square_bb(pawn), tr("supports the passed pawn from behind"),
                tr("puts the rook behind the passed pawn on %1, where it supports every step").arg(wordFor(pawn)));
            return;
        }
        for (Bitboard passed = passedPawns(m.after, m.them) & ~ahead & file; passed;) {
            const Square pawn = pop_lsb(passed);
            if (!(forward_file(m.them, pawn) & m.to)) {
                add(450, square_bb(pawn), tr("gets behind the passed pawn"),
                    tr("puts the rook behind the passed pawn on %1 to hold it back").arg(wordFor(pawn)));
                return;
            }
        }
    }
    if (own || !hasFiles(m.after))
        return;
    const bool holds = m.stays() || (m.safe() && file_of(m.line[2].to()) == file_of(m.to));
    const Bitboard partners = m.reach() & file & m.after.pieces(m.us, Rook, Queen);
    const Bitboard sight = m.reach() | (partners ? attacksFrom(m.after, lsb(partners)) : 0);
    const bool commands = holds && popcount(sight & file & ~m.after.occupied()) >= 3;
    if (partners && commands) {
        const bool rooks = m.placed == Rook && (partners & m.after.pieces(Rook));
        add(430, file, rooks ? tr("doubles the rooks on the %1").arg(name) : tr("lines up rook and queen on the %1").arg(name),
            (rooks ? tr("doubles the rooks on the %1") : tr("lines up rook and queen on the %1"))
                .arg(enemy ? tr("half-open %1").arg(name) : tr("open %1").arg(name)));
        return;
    }
    if (m.placed != Rook)
        return;
    if (!enemy) {
        const Bitboard rivals = file & m.after.pieces(m.them, Rook, Queen);
        if (const Bitboard rival = rivals & m.reach())
            add(410, file, tr("contests the open %1").arg(name), tr("contests the open %1 with the %2").arg(name, there(lsb(rival))));
        else if (!rivals && commands)
            add(430, file, tr("takes the open %1").arg(name), tr("takes control of the open %1").arg(name));
    } else if (const Bitboard target = m.reach() & enemy; target && holds) {
        add(400, target, tr("presses along the half-open %1").arg(name),
            tr("puts pressure on the pawn on %1 along the half-open %2").arg(wordFor(lsb(target)), name));
    }
}

void Strategy::invade()
{
    if (m.placed != Rook || relative_rank(m.us, m.to) != Rank7 || relative_rank(m.us, m.from) == Rank7 || !m.stays())
        return;
    const Bitboard pawns = m.reach() & rank_bb(m.to) & m.after.pieces(m.them, Pawn);
    const bool confines = relative_rank(m.us, m.after.king_square(m.them)) == Rank8;
    if (!pawns && !confines)
        return;
    const QString use = !pawns ? tr("keeps the king on the back rank")
                        : more_than_one(pawns) ? tr("attacks the pawns on %1").arg(squaresOf(pawns))
                                               : tr("attacks the pawn on %1").arg(squaresOf(pawns));
    add(465, pawns, tr("invades with the rook"), tr("invades on %1, where the rook %2").arg(wordFor(m.to), use));
}

void Strategy::settle()
{
    if ((m.placed != Knight && m.placed != Bishop) || !isOutpost(m.after, m.us, m.to) || !m.stays() || m.check)
        return;
    const QString piece = wordFor(m.placed);
    add(m.placed == Knight ? 455 : 360, square_bb(m.to), tr("puts the %1 on an outpost").arg(piece),
        tr("puts the %1 on %2, where no pawn can drive it away").arg(piece, wordFor(m.to)));
}

void Strategy::head()
{
    if (!m.score || m.taken || m.check || (m.piece != Knight && m.piece != Bishop && m.piece != Rook))
        return;
    if (m.line.size() < 3 || m.line[2].from() != m.to || m.path[2].is_capture(m.line[2]) || m.line[2].to() == m.from || !m.quiet[3])
        return;
    const Square goal = m.line[2].to();
    const Position& then = m.path[3];
    const QString piece = wordFor(m.piece);
    if (m.piece != Rook && isOutpost(then, m.us, goal))
        add(m.piece == Knight ? 440 : 350, square_bb(goal), tr("heads for an outpost on %1").arg(wordFor(goal)),
            tr("brings the %1 on its way to %2, where no pawn can drive it away").arg(piece, wordFor(goal)));
    else if (m.piece == Rook && hasFiles(then) && file_of(goal) != file_of(m.from) && file_of(goal) != file_of(m.to) && !(file_bb(goal) & then.pieces(Pawn)))
        add(400, file_bb(goal), tr("heads for the open %1").arg(fileOf(goal)), tr("brings the rook on its way to the open %1").arg(fileOf(goal)));
}

void Strategy::advancePassed()
{
    const Bitboard now = passedPawns(m.after, m.us);
    const Bitboard then = passedPawns(m.before, m.us);
    const bool moved = m.piece == Pawn && (now & m.to);
    if (moved && (then & m.from)) {
        const int steps = int(Rank8) - int(relative_rank(m.us, m.to));
        if (steps > 3)
            return;
        const QString left = steps == 1 ? tr("one step") : steps == 2 ? tr("two steps") : tr("three steps");
        add(500 - 20 * steps, square_bb(m.to), tr("advances the passed pawn"), tr("brings the passed pawn within %1 of promotion").arg(left));
        return;
    }
    for (Bitboard created = moved ? square_bb(m.to) : now & ~then; created;) {
        const Square pawn = pop_lsb(created);
        if (m.risk(pawn) || !m.survives(pawn) || (!moved && !(passed_pawn_span(m.us, pawn) & m.before.pieces(m.them, Pawn))))
            continue;
        add(470, square_bb(pawn), tr("creates a passed pawn"), tr("creates a passed pawn on %1, which no other pawn can stop").arg(wordFor(pawn)));
        return;
    }
}

void Strategy::stopPassed()
{
    if (m.check || m.before.checkers())
        return;
    Exchanges exchanges;
    const auto advances = [&](const Position& position, Move step) {
        if (!LegalMoves(position).contains(step))
            return false;
        Position next = position;
        next.make(step);
        return !exchanges.winsOn(next, step.to());
    };
    const Position waiting = passed(m.before);
    for (Bitboard pawns = passedPawns(m.before, m.them) & m.after.pieces(m.them, Pawn); pawns;) {
        const Square pawn = pop_lsb(pawns), stop = pawn + pawn_push(m.them);
        const bool last = relative_rank(m.them, stop) == Rank8;
        const Move step = last ? Move::promotion(pawn, stop, Queen) : Move(pawn, stop);
        const bool runs = std::ranges::any_of(m.line, [&](Move next) { return next.from() == pawn; });
        if (relative_rank(m.them, pawn) < Rank4 || runs || !advances(waiting, step) || advances(m.after, step))
            continue;
        const QString where = wordFor(pawn);
        if (last)
            add(700, square_bb(pawn), tr("stops the pawn from promoting"), tr("stops the pawn on %1 from promoting").arg(where));
        else if (m.to == stop)
            add(460, square_bb(pawn), tr("blocks the passed pawn"), tr("blocks the passed pawn on %1").arg(where));
        else
            add(450, square_bb(pawn), tr("holds back the passed pawn"), tr("keeps the passed pawn on %1 from advancing").arg(where));
        return;
    }
}

void Strategy::damagePawns()
{
    if (!m.taken || !m.score || m.line.size() < 2 || m.line[1].to() != m.to)
        return;
    const Position& then = m.path[2];
    const Position& last = m.path.back();
    const auto doubled = [&](const Position& position, File file) { return more_than_one(position.pieces(m.them, Pawn) & file_bb(file)); };
    const Square king = m.before.king_square(m.them), recapturer = m.line[1].from();
    const auto shelters = [&](Bitboard files) { return bool(files & then.pieces(m.them, Pawn)); };
    const Bitboard gap = file_bb(recapturer);
    const bool splits = !shelters(gap) && shelters(shift<West>(gap)) && shelters(shift<East>(gap));
    const bool castled = relative_rank(m.them, king) == Rank1 && file_of(king) != FileD && file_of(king) != FileE;
    if (type_of(m.after.piece_on(recapturer)) == Pawn && castled && splits && (king_attacks(king) & recapturer)) {
        add(450, square_bb(king), tr("breaks up the pawns around the king"),
            tr("breaks up the pawns in front of %1 king").arg(theirs()));
        return;
    }
    for (File file = FileA; file <= FileH; ++file) {
        if (doubled(m.before, file) || !doubled(then, file) || !doubled(last, file))
            continue;
        const QString name = fileOf(make_square(file, Rank1));
        add(425, file_bb(file), tr("damages %1 pawns").arg(theirs()), tr("leaves %1 with doubled pawns on the %2").arg(wordFor(m.them), name));
        return;
    }
}

void Strategy::challenge()
{
    if (m.piece != Pawn || m.taken)
        return;
    const Bitboard enemies = m.after.pieces(m.them, Pawn), targets = pawn_attacks(m.us, m.to) & enemies;
    if (!targets)
        return;
    if (more_than_one(targets)) {
        add(425, targets, tr("challenges two pawns at once"), tr("challenges the pawns on %1 at once").arg(squaresOf(targets)));
        return;
    }
    const Square target = lsb(targets);
    const Bitboard supported = pawn_attacks(m.them, target) & enemies;
    const Bitboard file = file_bb(m.to);
    const Bitboard rooks = file & m.after.pieces(m.us, Rook);
    const bool opens = rooks && !(file & m.after.pieces(m.us, Pawn) & ~square_bb(m.to));
    if (supported)
        add(430, targets | supported, tr("undermines the pawn on %1").arg(wordFor(lsb(supported))),
            tr("undermines the pawn on %1 by attacking its support on %2").arg(wordFor(lsb(supported)), wordFor(target)));
    else
        add(415, targets, tr("challenges the pawn on %1").arg(wordFor(target)),
            opens ? tr("challenges the pawn on %1 to open the %2 for the rook").arg(wordFor(target), fileOf(m.to))
                  : tr("challenges the pawn on %1").arg(wordFor(target)));
}

bool Strategy::makesPossible(Move step) const
{
    Position early = m.before, late = passed(m.after);
    if (!LegalMoves(early).contains(step) || !LegalMoves(late).contains(step))
        return false;
    early.make(step);
    late.make(step);
    Exchanges exchanges;
    const bool backed = guardsOf(late, step.to(), m.us) & ~guardsOf(early, step.to(), m.us);
    return backed && exchanges.winsOn(early, step.to()) && !exchanges.winsOn(late, step.to());
}

void Strategy::prepareBreak()
{
    if (!m.score || m.taken || m.check || m.before.checkers())
        return;
    for (size_t ply = 2; ply < std::min<size_t>(m.line.size(), 6); ply += 2) {
        const Position& then = m.path[ply];
        const Move step = m.line[ply];
        if (type_of(then.piece_on(step.from())) != Pawn || then.is_capture(step) || step.from() == m.to)
            continue;
        const Bitboard targets = pawn_attacks(m.us, step.to()) & then.pieces(m.them, Pawn) & m.after.pieces(m.them, Pawn);
        if (!targets)
            continue;
        const QString pawn = wordFor(step.to()), target = wordFor(lsb(targets));
        const Bitboard way = between_bb(step.from(), step.to()) | step.to();
        if (way & m.from) {
            add(420, square_bb(step.to()), tr("prepares the %1 pawn break").arg(pawn),
                tr("clears the way for the pawn break %1, which challenges the pawn on %2").arg(pawn, target));
            return;
        }
        const bool chained = m.piece == Pawn && (pawn_attacks(m.us, m.to) & step.to()) && then.piece_on(m.to) == m.after.piece_on(m.to);
        if (!chained && !makesPossible(step))
            continue;
        add(420, square_bb(step.to()), tr("prepares the %1 pawn break").arg(pawn),
            tr("supports the pawn break %1, which will challenge the pawn on %2").arg(pawn, target));
        return;
    }
}

void Strategy::denySquares()
{
    if (m.piece != Pawn || m.taken || m.check || m.before.checkers())
        return;
    Exchanges exchanges;
    const Position waiting = passed(m.before);
    const LegalMoves replies(m.after);
    const Bitboard fresh = pawn_attacks(m.us, m.to) & ~m.after.occupied() & ~pawnGuard(m.before, m.us);
    Move barred = Move::none();
    for (const ScoredMove& entry : LegalMoves(waiting)) {
        const Move visit = entry.move;
        const PieceType visitor = type_of(waiting.piece_on(visit.from()));
        if (!(fresh & visit.to()) || (visitor != Knight && visitor != Bishop) || !replies.contains(visit))
            continue;
        Position then = waiting, now = m.after;
        then.make(visit);
        now.make(visit);
        if (exchanges.winsOn(then, visit.to()) || !exchanges.winsOn(now, visit.to()))
            continue;
        if (!barred && (EdgeFiles & m.to) && relative_rank(m.us, m.to) == Rank3)
            barred = visit;
        for (const Pin& pin : pinsOf(then, m.them)) {
            if (pin.by != visit.to())
                continue;
            const QString where = wordFor(visit.to());
            add(420, square_bb(visit.to()), tr("keeps the %1 out of %2").arg(wordFor(visitor), where),
                tr("keeps the %1 out of %2, where it could pin the %3").arg(pieceOn(m.before, visit.from()), where, pieceOn(m.before, pin.pinned)));
            return;
        }
    }
    if (!barred)
        return;
    const QString where = wordFor(barred.to());
    add(340, square_bb(barred.to()), tr("keeps the %1 out of %2").arg(wordFor(type_of(waiting.piece_on(barred.from()))), where),
        tr("takes the square %1 away from the %2").arg(where, pieceOn(m.before, barred.from())));
}

void Strategy::denyAdvance()
{
    if (m.piece != Pawn || m.taken || m.check || m.before.checkers())
        return;
    Exchanges exchanges;
    const Position waiting = passed(m.before);
    const LegalMoves replies(m.after);
    const Bitboard fresh = pawn_attacks(m.us, m.to) & ~m.after.occupied() & ~pawnGuard(m.before, m.us);
    Bitboard unguarded = 0;
    for (Bitboard pawns = m.after.pieces(m.them, Pawn); pawns;)
        if (const Square pawn = pop_lsb(pawns); !guardsOf(m.after, pawn, m.them))
            unguarded |= pawn;
    for (const ScoredMove& entry : LegalMoves(waiting)) {
        const Move step = entry.move;
        if (!(fresh & step.to()) || type_of(waiting.piece_on(step.from())) != Pawn || !replies.contains(step))
            continue;
        const Bitboard touched = pawn_attacks(m.them, step.to());
        const Bitboard harried = touched & m.after.pieces(m.us) & ~m.after.pieces(Pawn), backed = touched & unguarded;
        Position then = waiting, now = m.after;
        then.make(step);
        now.make(step);
        if ((!harried && !backed) || exchanges.winsOn(then, step.to()) || !exchanges.winsOn(now, step.to()))
            continue;
        const Square focus = lsb(harried ? harried : backed);
        const QString pawn = wordFor(step.to());
        add(425, square_bb(step.to()) | focus, tr("holds back the advance %1").arg(pawn),
            (harried ? tr("holds back the advance %1, which would attack the %2") : tr("holds back the advance %1, which would protect the %2"))
                .arg(pawn, pieceOn(m.before, focus)));
        return;
    }
}

void Strategy::openEscape()
{
    const Square king = m.before.king_square(m.us);
    const bool central = file_of(king) == FileD || file_of(king) == FileE;
    if (m.piece != Pawn || central || relative_rank(m.us, king) != Rank1 || !(king_attacks(king) & m.from))
        return;
    bool open = false;
    for (File file = FileA; file <= FileH; ++file)
        open |= !(file_bb(file) & m.after.pieces(Pawn));
    if (!open || !m.after.pieces(m.them, Rook, Queen))
        return;
    const Bitboard front = king_attacks(king) & forward_ranks(m.us, king);
    const auto exits = [&](const Position& position) {
        Bitboard free = 0;
        for (Bitboard squares = front & ~position.occupied(); squares;) {
            const Square square = pop_lsb(squares);
            if (!position.is_attacked_by(m.them, square, position.occupied()))
                free |= square;
        }
        return free;
    };
    if (front & ~m.before.occupied())
        return;
    if (const Bitboard free = exits(m.after))
        add(390, square_bb(king), tr("gives the king an escape square"),
            tr("gives the king an escape square on %1 against mate on the back rank").arg(wordFor(lsb(free))));
}

void Strategy::preventCastling()
{
    const int rights = m.them == White ? WhiteKingside | WhiteQueenside : BlackKingside | BlackQueenside;
    if (!m.before.can_castle(rights))
        return;
    const LegalMoves replies(m.after);
    if (m.check) {
        const Square king = m.after.king_square(m.them);
        if (m.after.can_castle(rights) && std::ranges::all_of(replies, [&](const ScoredMove& reply) { return reply.move.from() == king; }))
            add(490, square_bb(king), tr("takes away the right to castle"),
                tr("forces the king to move, so that %1 can no longer castle").arg(wordFor(m.them)));
        return;
    }
    if (m.before.checkers())
        return;
    const auto castles = [](const LegalMoves& moves) {
        return std::ranges::any_of(moves, [](const ScoredMove& entry) { return entry.move.type() == MoveType::Castling; });
    };
    if (m.after.can_castle(rights) && castles(LegalMoves(passed(m.before))) && !castles(replies) && m.stays())
        add(445, 0, tr("stops %1 from castling").arg(wordFor(m.them)), tr("keeps %1 from castling for the moment").arg(wordFor(m.them)));
}

void Strategy::keepBishops()
{
    const bool settled = m.score && m.line.size() > 2;
    const Position& last = settled ? m.path.back() : m.after;
    if (!settled && !m.safe())
        return;
    if (m.taken != Bishop || m.before.count(m.them, Bishop) != 2 || last.count(m.us, Bishop) != 2 || last.count(m.them, Bishop) > 1)
        return;
    add(310, 0, tr("gains the bishop pair"), tr("leaves %1 with both bishops against one").arg(wordFor(m.us)));
}

void Strategy::gainTime()
{
    if (!m.score || !m.taken || m.line.size() < 4 || m.line[1].to() != m.to || m.line[3].from() != m.to)
        return;
    const Move hit = m.line[2];
    const PieceType hunter = type_of(m.path[2].piece_on(hit.from()));
    if (type_of(m.path[2].piece_on(m.to)) != Queen || hunter == Queen || hunter == King || !(attacksFrom(m.path[3], hit.to()) & m.to))
        return;
    add(435, square_bb(m.to), tr("draws the queen out to %1").arg(wordFor(m.to)),
        tr("draws the queen out to %1, where %2 attacks it and gains time").arg(wordFor(m.to), notation(m.path[2], hit)));
}

void Strategy::simplify()
{
    if (!m.score || m.line.size() < 2 || m.line[1].to() != m.to || m.prize)
        return;
    if (m.lead() < 2 * PawnWorth)
        return;
    const bool trade = m.taken > Pawn && std::abs(SeeValue[m.taken] - SeeValue[m.placed]) < PawnWorth;
    const bool offer = !m.taken && m.line.size() > 2 && m.path[2].is_capture(m.line[2]) && m.line[2].to() == m.to
                    && type_of(m.after.piece_on(m.line[1].from())) == m.placed && m.placed > Pawn;
    if (trade && !m.takesBack)
        add(440, square_bb(m.to), tr("trades pieces while ahead"), tr("trades pieces, because the extra material counts for more with fewer pieces left"));
    else if (offer)
        add(440, square_bb(m.to), tr("offers a trade while ahead"),
            tr("offers to trade %1, because the extra material counts for more with fewer pieces left").arg(m.placed == Queen ? tr("queens") : tr("pieces")));
}

void Strategy::activateKing()
{
    if (m.piece != King || m.move.type() == MoveType::Castling || m.before.checkers())
        return;
    const Square rival = m.after.king_square(m.them);
    const bool pawnEnding = !m.after.has_non_pawn_material(White) && !m.after.has_non_pawn_material(Black);
    const bool facing = distance(m.to, rival) == 2 && (file_of(m.to) == file_of(rival) || rank_of(m.to) == rank_of(rival));
    if (pawnEnding && facing && m.after.pieces(Pawn)) {
        const LegalMoves replies(m.after);
        const bool yields = std::ranges::all_of(replies, [&](const ScoredMove& reply) { return reply.move.from() == rival; });
        add(560, square_bb(rival), tr("takes the opposition"),
            (yields ? tr("takes the opposition, so that %1 king has to give way") : tr("takes the opposition and keeps %1 king from advancing"))
                .arg(theirs()));
        return;
    }
    const bool hopeless = m.score && m.score->value <= -Hopeless;
    if (game_phase(m.after) <= 8 && centerDistance(m.to) < centerDistance(m.from) && !hopeless)
        add(385, 0, tr("brings the king into play"), tr("brings the king toward the center, where it is strong in an endgame"));
}

void Strategy::connectRooks()
{
    const Bitboard home = rank_bb(relative_square(m.us, A1)), rooks = home & m.after.pieces(m.us, Rook);
    if (!more_than_one(rooks) || game_phase(m.after) < 12)
        return;
    const Bitboard between = between_bb(lsb(rooks), msb(rooks));
    if (!(between & m.after.occupied()) && (between & m.before.occupied()) == square_bb(m.from) && (m.before.pieces(m.us, Rook) & rooks) == rooks)
        add(300, 0, tr("connects the rooks"), tr("connects the rooks, so that they protect each other"));
}

void Strategy::pressPawn()
{
    if (m.placed == Pawn || m.placed == King || !m.stays())
        return;
    for (Bitboard pawns = m.reach() & m.after.pieces(m.them, Pawn) & ~attacksFrom(m.before, m.from); pawns;) {
        const Square pawn = pop_lsb(pawns);
        const bool isolated = isIsolated(m.after, m.them, pawn);
        if (m.threat(pawn) || !guardsOf(m.after, pawn, m.them) || (!isolated && !isBackward(m.after, m.them, pawn)))
            continue;
        add(395, square_bb(pawn), tr("presses a weak pawn"),
            (isolated ? tr("puts pressure on the isolated pawn on %1") : tr("puts pressure on the backward pawn on %1")).arg(wordFor(pawn)));
        return;
    }
}

void Strategy::aimAtKing()
{
    if (m.placed == Pawn || m.placed == King || !m.after.pieces(m.us, Queen) || game_phase(m.after) < 12)
        return;
    const Square king = m.after.king_square(m.them);
    const Bitboard ring = king_attacks(king), fresh = m.reach() & ring & ~attacksFrom(m.before, m.from);
    if (!fresh || !m.stays())
        return;
    for (Bitboard helpers = m.after.pieces(m.us) & ~m.after.pieces(Pawn, King) & ~square_bb(m.to); helpers;) {
        const Square helper = pop_lsb(helpers);
        const Bitboard shared = fresh & attacksFrom(m.after, helper);
        if (!shared)
            continue;
        const Bitboard pawns = shared & m.after.pieces(m.them, Pawn);
        const Square focus = lsb(pawns ? pawns : shared);
        add(445, square_bb(focus), tr("joins the attack on the king"),
            tr("aims at %1 next to the king, together with the %2").arg(wordFor(focus), there(helper)));
        return;
    }
}

void Strategy::improve()
{
    if (m.taken || m.check || m.piece == Pawn || m.piece == King || (m.loose & m.from) || !m.stays() || !m.after.has_non_pawn_material(m.them))
        return;
    const int then = roomOf(m.before, m.from), now = roomOf(m.after, m.to);
    const bool heavy = m.placed == Rook || m.placed == Queen;
    if (now - then < (heavy ? 4 : 3) || then > (heavy ? 7 : 4))
        return;
    const QString piece = wordFor(m.placed);
    add(std::min(250 + 8 * (now - then), 320), 0, tr("improves the %1's activity").arg(piece),
        tr("improves the %1, which now reaches %2 squares instead of %3").arg(piece).arg(now).arg(then));
}
}

std::vector<Idea> strategicIdeas(const MoveStudy& study)
{
    return Strategy(study).ideas();
}
