#include "MoveIdeas.h"
#include "engine/evaluation.hpp"
#include <QCoreApplication>
#include <algorithm>

using namespace ruby;

namespace {
constexpr int PawnWorth = SeeValue[Pawn];
constexpr int Balanced = 50;
constexpr int Opening = 18;

int shelterAt(const Position& position, Color side, Square king)
{
    const Bitboard near = king_attacks(king);
    return popcount((near | shift_up(side, near)) & position.pieces(side, Pawn));
}

int bonusFor(int gain)
{
    return std::min(gain, SeeValue[Queen]) / 10;
}

class Tactics {
    Q_DECLARE_TR_FUNCTIONS(Tactics)

public:
    explicit Tactics(const MoveStudy& study) : m(study) {}

    std::vector<Idea> ideas();

private:
    void forceMate();
    void escape();
    void stopMate();
    void repeat();
    bool sacrifice();
    void offer();
    void gamble();
    void collect();
    void takeBack();
    void borrow();
    void doubleAttack();
    void skewer();
    void pin();
    void uncover();
    void trap();
    void threatenMate();
    void prepareStrike();
    void preventStrike();
    void threaten();
    void rescue();
    void unpin();
    void promote();
    void harvest();

    void add(int weight, Bitboard about, const QString& brief, const QString& full, const QString& detail = {});
    QString mainLine() const;
    QString verdict() const;
    bool wins(Bitboard targets) const;
    QString reward();
    QString there(Square square) const { return pieceOn(m.after, square); }
    PieceType typeOn(Square square) const { return type_of(m.after.piece_on(square)); }
    bool undefended(Square square, Square attacker) const;

    const MoveStudy& m;
    std::vector<Idea> m_ideas;
    Bitboard m_covered = 0;
    bool m_rewarded = false;
};

std::vector<Idea> Tactics::ideas()
{
    if (m.check && LegalMoves(m.after).size() == 0) {
        add(1000, 0, tr("is checkmate"), tr("is checkmate"),
            tr("The king has no safe square, and the check can be neither blocked nor removed."));
        return m_ideas;
    }
    forceMate();
    escape();
    stopMate();
    repeat();
    if (!sacrifice())
        gamble();
    offer();
    collect();
    takeBack();
    borrow();
    doubleAttack();
    skewer();
    trap();
    pin();
    uncover();
    threatenMate();
    prepareStrike();
    preventStrike();
    rescue();
    unpin();
    promote();
    harvest();
    threaten();
    return m_ideas;
}

void Tactics::add(int weight, Bitboard about, const QString& brief, const QString& full, const QString& detail)
{
    m_ideas.push_back({.weight = weight, .tactical = true, .brief = brief, .full = full, .detail = detail, .about = about});
    m_covered |= about;
}

bool Tactics::wins(Bitboard targets) const
{
    if (m.prize && m.prize->square != NoSquare)
        return targets & m.prize->square;
    return !m.score && m.harvest.least >= PawnWorth && !(m.harvest.targets & ~targets);
}

QString Tactics::reward()
{
    m_rewarded = true;
    return m.prize && m.prize->pieces != PieceCounts{} ? spoilsOf(m.prize->pieces) : tr("material");
}

bool Tactics::undefended(Square square, Square attacker) const
{
    return !(m.after.attackers_to(square, m.after.occupied() ^ attacker) & m.after.pieces(m.them));
}

QString Tactics::mainLine() const
{
    QStringList moves;
    for (size_t ply = 0; ply < m.line.size(); ++ply)
        moves << notation(m.path[ply], m.line[ply]);
    return tr("The main line is %1.").arg(moves.join(u' '));
}

QString Tactics::verdict() const
{
    if (m.score->value >= Balanced)
        return tr(", yet %1 stays better").arg(wordFor(m.us));
    return m.score->value > -Balanced ? tr(", yet the game stays level") : QString();
}

void Tactics::forceMate()
{
    if (m.score && m.score->mate && m.score->value > 1)
        add(940, 0, tr("forces checkmate in %1 moves").arg(m.score->value), tr("forces checkmate in %1 moves").arg(m.score->value), mainLine());
}

void Tactics::repeat()
{
    if (!m.score || m.score->mate || m.score->value != 0 || !m.check)
        return;
    for (size_t then = 1; then < m.path.size(); then += 2) {
        for (size_t now = then + 4; now < m.path.size(); now += 2) {
            bool checking = m.path[now].key() == m.path[then].key();
            for (size_t ply = 1; checking && ply <= now; ply += 2)
                checking = m.path[ply].checkers() != 0;
            if (!checking)
                continue;
            add(690, 0, tr("draws by perpetual check"), tr("keeps giving check, so that the game ends in a draw by repetition"));
            return;
        }
    }
}

void Tactics::escape()
{
    if (!m.before.checkers())
        return;
    const LegalMoves moves(m.before);
    if (moves.size() == 1) {
        add(900, 0, tr("is the only legal move"), tr("is the only legal move"));
        return;
    }
    if (m.rivalled || !m.risks.empty() || m.matedNow || (m.score && m.score->mate))
        return;
    Exchanges exchanges;
    bool alone = true, mated = true;
    for (const ScoredMove& other : moves) {
        if (other.move == m.move)
            continue;
        Position next = m.before;
        next.make(other.move);
        if (matingMove(next))
            continue;
        mated = false;
        std::vector<Capture> losses = exchanges.winning(next);
        if (!m.score)
            std::erase_if(losses, [&](const Capture& loss) { return exchanges.isAnswered(next, loss); });
        alone &= !losses.empty() && losses.front().gain - valueOf(m.before, other.move) >= PawnWorth;
    }
    if (mated)
        add(790, 0, tr("is the only way out of check that avoids mate"), tr("is the only way out of check that does not allow mate on the next move"));
    else if (alone)
        add(780, 0, tr("is the only safe way out of check"), tr("is the only way out of check that loses nothing at once"));
}

void Tactics::stopMate()
{
    if (!m.matedNext || m.matedNow || m.check)
        return;
    const Square where = m.matedNext.to();
    add(800, square_bb(where), tr("stops the threat of mate on %1").arg(wordFor(where)),
        tr("stops the threat of mate on %1").arg(wordFor(where)),
        tr("Otherwise %1 would be checkmate.").arg(notation(passed(m.before), m.matedNext)));
}

bool Tactics::sacrifice()
{
    if (!m.score || m.line.size() < 2)
        return false;
    const Square square = capturedOn(m.after, m.line[1]);
    const Capture* offered = m.risk(m.line[1].to());
    const bool neglected = square != m.to && (m.loose & square);
    if (!offered || neglected || offered->gain - m.gained < PawnWorth)
        return false;
    const PieceType given = typeOn(square);
    const bool exchange = given == Rook && (m.taken == Knight || m.taken == Bishop);
    const QString what = exchange ? tr("the exchange") : tr("the %1").arg(there(square));
    const QString brief = exchange ? tr("the exchange") : given == Pawn ? tr("a pawn") : tr("the %1").arg(wordFor(given));
    const Bitboard about = square_bb(square) | m.victim;
    if (m.score->mate) {
        if (m.score->value > 0)
            add(945, about, tr("sacrifices %1 to force checkmate").arg(brief), tr("sacrifices %1 to force checkmate in %2 moves").arg(what).arg(m.score->value),
                mainLine());
        return true;
    }
    if (m.prize) {
        const bool regained = !exchange && given != Pawn && m.prize->pieces[given] >= 0;
        PieceCounts won = m.prize->pieces;
        if (won[given] < 0)
            ++won[given];
        if (exchange && won[m.taken] > 0)
            --won[m.taken];
        const QString spoils = spoilsOf(won);
        m_rewarded = true;
        add(720, about, (regained ? tr("offers %1 for a moment and wins %2") : tr("sacrifices %1 to win %2")).arg(brief, spoils),
            (regained ? tr("offers %1 only for a moment and wins %2") : tr("sacrifices %1 to win %2")).arg(what, spoils), mainLine());
        return true;
    }
    if (m.pays()) {
        const QString spoils = spoilsOf(m.piecesWon(m.path.back()));
        add(715, about, tr("offers %1 for a moment and wins %2").arg(brief, spoils), tr("offers %1 only for a moment and wins %2").arg(what, spoils), mainLine());
        return true;
    }
    if (m.balance.back() > -PawnWorth) {
        add(610, about, tr("offers %1 only for a moment").arg(brief), tr("offers %1 only for a moment, because the material comes back").arg(what), mainLine());
        return true;
    }
    const Position& last = m.path.back();
    const Square king = m.before.king_square(m.them);
    const bool queen = last.pieces(m.us, Queen);
    const bool draws = queen && m.line[1].from() == king && relative_rank(m.them, last.king_square(m.them)) >= Rank3;
    const bool opens = queen && shelterAt(last, m.them, king) + 2 <= shelterAt(m.before, m.them, king);
    const QString purpose = draws ? tr(" to draw %1's king into the open").arg(wordFor(m.them))
                          : opens ? tr(" to open up %1's king").arg(wordFor(m.them)) : QString();
    if (!purpose.isEmpty() || !verdict().isEmpty())
        add(600, about, tr("gives up %1%2").arg(brief, purpose.isEmpty() ? verdict() : purpose), tr("gives up %1%2%3").arg(what, purpose, verdict()));
    return true;
}

void Tactics::offer()
{
    const bool spurned = m.score && !m.score->mate && m.score->value > -Balanced && m.line.size() > 1 && m.safe() && !m.after.is_capture(m.line[1])
                      && !m.after.gives_check(m.line[1]);
    if (spurned && m.exposure - m.gained >= 2 * PawnWorth)
        add(600, square_bb(m.to), tr("offers the %1").arg(wordFor(m.placed)),
            tr("offers the %1, which %2 does best to leave alone").arg(there(m.to), wordFor(m.them)));
}

void Tactics::gamble()
{
    constexpr size_t Soon = 4, Proven = 8;
    if (!m.score || m.score->mate || m.piece != Pawn || m.loose || game_phase(m.before) < Opening || m.path.size() <= Proven || verdict().isEmpty())
        return;
    if (m.owed && !m.after.is_capture(m.line[1]))
        return;
    size_t last = m.path.size() - 1;
    while (last > Proven && !m.quiet[last])
        --last;
    PieceCounts pawn{};
    pawn[Pawn] = -1;
    const bool stays = std::all_of(m.balance.begin() + Soon, m.balance.begin() + last + 1, [](int value) { return value < -PawnWorth / 2; });
    if (m.quiet[last] && stays && m.piecesWon(m.path[last]) == pawn)
        add(470, 0, tr("gives up a pawn%1").arg(verdict()), tr("gives up a pawn%1").arg(verdict()), mainLine());
}

void Tactics::collect()
{
    if (m.compensated && m.repaid == NoSquare) {
        const QString target = pieceOn(m.before, m.victim);
        add(500, square_bb(m.victim) | m.to, tr("takes the %1, but %2 has compensation").arg(wordFor(m.taken), wordFor(m.them)),
            tr("takes the %1, although %2 gets compensation for it").arg(target, wordFor(m.them)));
        return;
    }
    if (!m.prize || !m.taken || m.prize->square != m.victim || m_rewarded)
        return;
    const QString target = pieceOn(m.before, m.victim), piece = wordFor(m.taken);
    PieceCounts alone{};
    alone[m.taken] = 1;
    const int weight = 700 + bonusFor(m.prize->value);
    const Bitboard about = square_bb(m.victim) | m.to;
    if (m.takesBack && m.owed) {
        const QString spoils = reward();
        add(weight, about, tr("takes back and wins %1").arg(spoils), tr("takes back on %1 and wins %2").arg(wordFor(m.to), spoils));
        return;
    }
    if (m.prize->pieces != alone) {
        const QString spoils = reward();
        add(weight, about, tr("wins %1").arg(spoils), tr("takes the %1 and wins %2").arg(target, spoils));
        return;
    }
    m_rewarded = true;
    if (m.evens()) {
        add(weight, about, tr("wins back the %1").arg(piece), tr("wins back the %1, so that material is level again").arg(target));
        return;
    }
    const Bitboard guards = guardsOf(m.after, m.to, m.them);
    const Bitboard attackers = guardsOf(m.before, m.victim, m.us), defenders = guardsOf(m.before, m.victim, m.them);
    if (!guards)
        add(weight, about, tr("wins the undefended %1").arg(piece), tr("wins the %1, which nothing defends").arg(target));
    else if (!more_than_one(guards) && (guards & m.after.blockers(m.them)))
        add(weight, about, tr("wins the %1, whose defender is pinned").arg(piece),
            tr("wins the %1, because its defender, the %2, is pinned").arg(target, there(lsb(guards))));
    else if (m.exposure == Exchanges::None)
        add(weight, about, tr("wins the %1").arg(piece), tr("wins the %1, and nothing can take back").arg(target));
    else if (popcount(attackers) > popcount(defenders))
        add(weight, about, tr("wins the %1").arg(piece), tr("wins the %1, which is attacked more often than defended").arg(target));
    else
        add(weight, about, tr("wins the %1").arg(piece), tr("wins the %1").arg(target));
}

void Tactics::takeBack()
{
    if (!m.takesBack || m_rewarded)
        return;
    const QString target = pieceOn(m.before, m.victim);
    const bool even = m.owed && std::abs(m.balance[std::min<size_t>(m.balance.size() - 1, 6)]) < PawnWorth;
    add(560, square_bb(m.victim) | m.to, tr("takes back the %1").arg(wordFor(m.taken)),
        even ? tr("takes back the %1, so that no material is lost").arg(target) : tr("takes back the %1").arg(target));
}

void Tactics::borrow()
{
    if (m.repaid == NoSquare)
        return;
    const QString name = wordFor(m.taken), target = pieceOn(m.before, m.victim), enemy = wordFor(m.them);
    const Bitboard about = square_bb(m.victim) | m.to;
    if (m.repaid == m.from)
        add(345, about, tr("takes the %1, which %2 can win back").arg(name, enemy), tr("takes the %1, which %2 can win back").arg(target, enemy));
    else
        add(345, about, tr("takes the %1, but %2 can win a %3 back").arg(name, enemy, wordFor(type_of(m.before.piece_on(m.repaid)))),
            tr("takes the %1, although %2 can win a %3 back").arg(target, enemy, wordFor(type_of(m.before.piece_on(m.repaid)))));
}

void Tactics::doubleAttack()
{
    if (!m.safe() || !m.sound())
        return;
    Bitboard targets = preyOf(m.after, m.to);
    if (!m.check) {
        targets = 0;
        for (const Capture& threat : m.threats)
            if ((m.reach() & threat.move.to()) && (threat.move.from() == m.to || m.isNew(threat)))
                targets |= threat.move.to();
    }
    if (!more_than_one(targets) || !(targets & ~m.after.pieces(Pawn)))
        return;
    const bool decisive = wins(targets);
    if (!decisive && m.exposure >= 0)
        return;
    const bool fork = m.placed == Knight || m.placed == Pawn;
    const QString full = (fork ? tr("forks %1") : tr("attacks %1 at the same time")).arg(placesOf(m.after, targets));
    add(decisive ? 700 + (m.prize ? bonusFor(m.prize->value) : 0) : 520, targets,
        (fork ? tr("forks %1") : tr("attacks %1 at once")).arg(namesOf(m.after, targets)), decisive ? tr("%1 and wins %2").arg(full, reward()) : full,
        decisive && popcount(targets) == 2 ? tr("%1 cannot save both.").arg(wordFor(m.them)) : QString());
}

void Tactics::skewer()
{
    if ((m.placed != Bishop && m.placed != Rook && m.placed != Queen) || !m.safe() || !m.sound())
        return;
    const Bitboard enemies = m.after.pieces(m.them);
    Bitboard fronts = m.reach() & enemies;
    while (fronts) {
        const Square front = pop_lsb(fronts);
        if (typeOn(front) != King && !m.threat(front))
            continue;
        const Bitboard beyond = attacks_bb(m.placed, m.to, m.after.occupied() ^ front) & ~m.reach() & enemies & line_bb(m.to, front);
        if (!beyond || !wins(beyond) || (m_covered & beyond))
            continue;
        const Square back = lsb(beyond);
        add(700 + (m.prize ? bonusFor(m.prize->value) : 0), beyond | front,
            tr("skewers the %1 and the %2").arg(wordFor(typeOn(front)), wordFor(typeOn(back))),
            tr("attacks the %1, and when it moves, the %2 behind it falls").arg(there(front), there(back)));
        m_rewarded = true;
    }
}

void Tactics::pin()
{
    const std::vector<Pin> old = pinsOf(m.before, m.us);
    for (const Pin& pin : m.pins) {
        const bool known = std::ranges::any_of(old, [&](const Pin& other) { return other.pinned == pin.pinned && other.behind == pin.behind; });
        if (known || (pin.by == m.to ? !m.safe() || !m.sound() : m.risk(pin.by) != nullptr))
            continue;
        const PieceType pinned = typeOn(pin.pinned), behind = typeOn(pin.behind);
        const bool decisive = wins(square_bb(pin.pinned));
        const QString full = tr("pins the %1 to the %2").arg(there(pin.pinned), there(pin.behind));
        add(decisive ? 700 + (m.prize ? bonusFor(m.prize->value) : 0) : 530 + SeeValue[pinned] / 20, square_bb(pin.pinned),
            tr("pins the %1 to the %2").arg(wordFor(pinned), wordFor(behind)), decisive ? tr("%1 and wins %2").arg(full, reward()) : full,
            behind == King ? tr("The %1 cannot leave without exposing the king.").arg(wordFor(pinned))
                           : tr("If the %1 moves, the %2 is exposed.").arg(wordFor(pinned), wordFor(behind)));
    }
}

void Tactics::uncover()
{
    if (m.move.type() == MoveType::Castling)
        return;
    if (const Bitboard hidden = m.after.checkers() & ~square_bb(m.to)) {
        if (more_than_one(m.after.checkers()))
            add(590, hidden, tr("gives a double check"), tr("gives check with two pieces at once, so that the king has to move"));
        else
            add(580, hidden, tr("gives a discovered check"), tr("gives a discovered check from the %1").arg(there(lsb(hidden))));
        return;
    }
    for (const Capture& threat : m.threats) {
        const Square attacker = threat.move.from(), target = threat.move.to();
        if (attacker == m.to || !m.isNew(threat) || !(between_bb(attacker, target) & m.from) || (m_covered & target))
            continue;
        const bool decisive = wins(square_bb(target));
        const QString full = tr("uncovers an attack of the %1 against the %2").arg(there(attacker), there(target));
        add(decisive ? 700 + (m.prize ? bonusFor(m.prize->value) : 0) : 540, square_bb(target),
            tr("uncovers an attack on the %1").arg(wordFor(typeOn(target))), decisive ? tr("%1 and wins %2").arg(full, reward()) : full);
    }
}

void Tactics::trap()
{
    if (m.check)
        return;
    Exchanges exchanges;
    for (const Capture& threat : m.threats) {
        const Square target = threat.move.to();
        if (typeOn(target) == Pawn || (m_covered & target) || (m.after.blockers(m.them) & target) || !wins(square_bb(target)))
            continue;
        const bool escapes = std::ranges::any_of(LegalMoves(m.after), [&](const ScoredMove& entry) {
            if (entry.move.from() != target)
                return false;
            Position next = m.after;
            next.make(entry.move);
            const PieceType prey = m.after.captured_type(entry.move);
            return prey ? exchanges.bestOn(next, entry.move.to()) - SeeValue[prey] < PawnWorth : !exchanges.winsOn(next, entry.move.to());
        });
        if (escapes)
            continue;
        add(700 + (m.prize ? bonusFor(m.prize->value) : 0), square_bb(target), tr("traps the %1").arg(wordFor(typeOn(target))),
            tr("traps the %1, which has no safe square left").arg(there(target)));
        m_rewarded = true;
    }
}

void Tactics::threatenMate()
{
    Position before = m.before;
    if (!m.matesNext || matingMove(before))
        return;
    const QString where = wordFor(m.matesNext.to());
    add(670, square_bb(m.matesNext.to()), tr("threatens mate on %1").arg(where),
        tr("threatens mate with %1").arg(notation(passed(m.after), m.matesNext)));
}

void Tactics::prepareStrike()
{
    const Strike& strike = m.threatened;
    if (!strike.move || (strike.move.from() == m.to && (!m.safe() || !m.sound())))
        return;
    const QString name = notation(passed(m.after), strike.move), targets = namesOf(m.after, strike.targets);
    const PieceType piece = typeOn(strike.move.from());
    const int weight = 540 + bonusFor(strike.gain);
    if (!more_than_one(strike.targets))
        add(weight, strike.targets, tr("threatens to win %1").arg(targets), tr("threatens %1, which would win %2").arg(name, placesOf(m.after, strike.targets)));
    else if (piece == Knight || piece == Pawn)
        add(weight, strike.targets, tr("threatens a fork with %1").arg(name), tr("threatens %1, which would fork %2").arg(name, targets));
    else
        add(weight, strike.targets, tr("threatens a double attack with %1").arg(name),
            tr("threatens %1, which would attack %2 at the same time").arg(name, targets));
}

void Tactics::preventStrike()
{
    const Strike& strike = m.prevented;
    if (!strike.move || m.check || !m.sound())
        return;
    const QString name = notation(passed(m.before), strike.move), targets = namesOf(m.before, strike.targets);
    const PieceType piece = type_of(m.before.piece_on(strike.move.from()));
    const int weight = 575 + bonusFor(strike.gain);
    if (!more_than_one(strike.targets))
        add(weight, strike.targets, tr("prevents the loss of %1").arg(targets),
            tr("prevents %1, which would win %2").arg(name, placesOf(m.before, strike.targets)));
    else if (piece == Knight || piece == Pawn)
        add(weight, strike.targets, tr("prevents a fork with %1").arg(name), tr("prevents %1, which would fork %2").arg(name, targets));
    else
        add(weight, strike.targets, tr("prevents a double attack with %1").arg(name),
            tr("prevents %1, which would attack %2 at the same time").arg(name, targets));
}

void Tactics::threaten()
{
    int told = 0;
    for (const Capture& threat : m.threats) {
        const Square attacker = threat.move.from(), target = threat.move.to();
        if (threat.mates() || !m.isNew(threat) || (m_covered & target) || told == 2 || (attacker == m.to && (!m.safe() || !m.sound())))
            continue;
        const PieceType type = typeOn(target);
        const QString name = wordFor(type), place = there(target);
        const int weight = (type == Pawn ? 440 : 490) + bonusFor(threat.gain);
        const bool lostGuard = m.taken && (attacksFrom(m.before, m.victim) & target);
        const bool frozen = std::ranges::any_of(m.pins, [&](const Pin& pin) { return pin.pinned == target; });
        if (attacker != m.to && !(m.reach() & target)) {
            if (!lostGuard)
                continue;
            add(weight, square_bb(target), tr("removes a defender of the %1").arg(name), tr("removes a defender of the %1").arg(place));
        } else if (frozen) {
            add(weight + 20, square_bb(target), tr("attacks the pinned %1").arg(name), tr("attacks the %1, which is pinned").arg(place));
        } else if (typeOn(attacker) != King && SeeValue[type] >= SeeValue[typeOn(attacker)] + PawnWorth) {
            add(weight, square_bb(target), tr("attacks the %1").arg(name), tr("attacks the %1 with the %2").arg(place, wordFor(typeOn(attacker))));
        } else if (undefended(target, attacker)) {
            add(weight, square_bb(target), tr("attacks the undefended %1").arg(name), tr("attacks the %1, which nothing defends").arg(place));
        } else {
            add(weight - 20, square_bb(target), tr("adds an attacker against the %1").arg(place),
                tr("attacks the %1 more often than it is defended").arg(place));
        }
        ++told;
    }
}

void Tactics::rescue()
{
    if (!m.sound())
        return;
    for (const Capture& danger : m.dangers) {
        const Square attacker = danger.move.from(), target = danger.move.to();
        const PieceType type = type_of(m.before.piece_on(target));
        const Bitboard guards = guardsOf(m.before, target, m.us);
        const QString name = wordFor(type), place = pieceOn(m.before, target), enemy = pieceOn(m.before, attacker);
        const int weight = (type == Pawn ? 560 : 600) + bonusFor(danger.gain);
        if (danger.mates() || !m.keeps(danger.gain))
            continue;
        if (m.from == target) {
            if (!m.safe() || m_rewarded || m.takesBack || (m.taken && m.victim == attacker))
                continue;
            add(weight, square_bb(m.to), tr("saves the attacked %1").arg(name),
                tr("moves the %1 away from the attack of the %2").arg(name, enemy));
        } else if (m.taken && m.victim == attacker) {
            if (m_rewarded || m.takesBack)
                continue;
            add(weight, square_bb(target) | m.victim, tr("removes the attacker of the %1").arg(name),
                tr("takes the %1, which was attacking the %2").arg(enemy, place));
        } else if (m.check || m.risk(target) || !m.safe()) {
            continue;
        } else if (between_bb(attacker, target) & m.to) {
            add(weight, square_bb(target), tr("shields the attacked %1").arg(name),
                tr("blocks the attack of the %1 on the %2").arg(enemy, place));
        } else if (guardsOf(m.after, target, m.us) & ~guards && !(guards & m.from)) {
            add(weight, square_bb(target), tr("protects the attacked %1").arg(name),
                tr("protects the %1, which the %2 was attacking").arg(place, enemy));
        } else {
            continue;
        }
        return;
    }
    if (m.check || !m.safe())
        return;
    for (const Capture& nuisance : m.nuisances) {
        const Square target = nuisance.move.to();
        if (target == m.from || m.risk(target) || !(guardsOf(m.after, target, m.us) & ~guardsOf(m.before, target, m.us)))
            continue;
        add(430, square_bb(target), tr("protects the %1").arg(pieceOn(m.before, target)),
            tr("protects the %1, which the %2 was attacking").arg(pieceOn(m.before, target), pieceOn(m.before, nuisance.move.from())));
        return;
    }
}

void Tactics::unpin()
{
    const std::vector<Pin> left = pinsOf(m.after, m.them);
    for (const Pin& burden : m.burdens) {
        if (std::ranges::any_of(left, [&](const Pin& pin) { return pin.pinned == burden.pinned; }) || burden.pinned == m.from)
            continue;
        const QString name = wordFor(type_of(m.before.piece_on(burden.pinned)));
        const QString pinned = pieceOn(m.before, burden.pinned), by = pieceOn(m.before, burden.by);
        if (m.taken && m.victim == burden.by)
            add(545, square_bb(burden.pinned) | m.victim, tr("removes the %1 that pinned the %2").arg(wordFor(m.taken), name),
                tr("takes the %1, which was pinning the %2").arg(by, pinned));
        else if (m.from == burden.behind)
            add(480, square_bb(burden.pinned), tr("frees the %1 from a pin").arg(name),
                tr("steps out of the line of the %1, so that the %2 is free again").arg(by, pinned));
        else if (between_bb(burden.by, burden.behind) & m.to)
            add(480, square_bb(burden.pinned), tr("breaks the pin on the %1").arg(name), tr("breaks the pin on the %1").arg(pinned));
    }
}

void Tactics::promote()
{
    if (m.move.type() == MoveType::Promotion) {
        const QString piece = wordFor(m.placed);
        if (m.safe())
            add(820, square_bb(m.to), tr("gets a new %1").arg(piece), tr("promotes the pawn to a new %1").arg(piece));
        else if (m.score && m.line.size() > 1 && m.line[1].to() == m.to && m.prize)
            add(760, square_bb(m.to), tr("makes %1 pay for the new %2").arg(wordFor(m.them), piece),
                tr("promotes, and %1 has to give up a %2 for the new %3").arg(wordFor(m.them), wordFor(typeOn(m.line[1].from())), piece));
        m_rewarded = true;
        return;
    }
    if (m.runner == NoSquare)
        return;
    const QString pawn = pieceOn(m.before, m.runner);
    const Bitboard way = forward_file(m.us, m.runner);
    if (m.from == m.runner || (m.piece == Pawn && !isPassed(m.before, m.us, m.runner)))
        add(740, square_bb(m.runner) | m.to, tr("brings a pawn through to promotion"), tr("makes sure that the %1 gets through and promotes").arg(pawn));
    else if (m.piece != Pawn && (m.reach() & way & ~attacksFrom(m.before, m.from)))
        add(730, square_bb(m.runner) | m.to, tr("escorts a pawn to promotion"), tr("supports the %1, which gets through and promotes").arg(pawn));
    else
        return;
    m_rewarded = true;
}

void Tactics::harvest()
{
    if (!m.prize || m_rewarded || m.prize->square == NoSquare)
        return;
    const Piece target = m.before.piece_on(m.prize->square);
    PieceCounts alone{};
    alone[type_of(target)] = 1;
    const bool single = m.prize->pieces == PieceCounts{} ? std::abs(m.prize->value - SeeValue[type_of(target)]) < PawnWorth / 2 : m.prize->pieces == alone;
    const bool named = target != NoPiece && color_of(target) == m.them && single;
    const QString spoils = reward(), what = named ? tr("the %1").arg(pieceOn(m.before, m.prize->square)) : spoils;
    const Bitboard about = square_bb(m.prize->square) | (m.taken && m.prize->pieces[m.taken] > 0 ? square_bb(m.victim) : 0);
    if (m.evens())
        add(700 + bonusFor(m.prize->value), about, tr("soon wins back %1").arg(spoils), tr("wins back %1 within %2 moves").arg(what).arg(m.prize->moves),
            mainLine());
    else if (m.prize->forced)
        add(710 + bonusFor(m.prize->value), about, tr("wins %1 by force").arg(spoils), tr("wins %1 by force").arg(what), mainLine());
    else
        add(700 + bonusFor(m.prize->value), about, tr("soon wins %1").arg(spoils), tr("wins %1 within %2 moves").arg(what).arg(m.prize->moves),
            mainLine());
}
}

std::vector<Idea> tacticalIdeas(const MoveStudy& study)
{
    return Tactics(study).ideas();
}
