#include "MoveStudy.h"
#include "engine/evaluation.hpp"
#include <algorithm>
#include <cstdlib>

using namespace ruby;

namespace {
constexpr int PawnWorth = SeeValue[Pawn];
constexpr int LongestExchange = 8;
constexpr int MostPositions = 60000;
constexpr size_t LongestPath = 12;
constexpr size_t SoonWon = 7;
constexpr size_t Lasting = 5;
constexpr size_t LeastProof = 4;
constexpr int LeastDepthLeft = 6;
constexpr double LeastWhenAhead = 0.7;
constexpr double LeastWhenFarAhead = 0.5;
constexpr int LargestLead = 3 * PawnWorth;
constexpr int Promising = 3 * PawnWorth;
constexpr int Middlegame = 12;

int valueOf(const PieceCounts& pieces)
{
    int sum = 0;
    for (int type = Pawn; type < King; ++type)
        sum += pieces[type] * SeeValue[type];
    return sum;
}

PieceCounts countsOf(const Position& position, Color side)
{
    PieceCounts counts{};
    for (int type = Pawn; type < King; ++type)
        counts[type] = popcount(position.pieces(side, PieceType(type)));
    return counts;
}

PieceCounts lostInExchange(const Position& position)
{
    PieceCounts lost{};
    for (int plies = 0; plies < position.state().pliesFromNull; ++plies) {
        const Piece captured = position.previous_state(plies).captured;
        if (captured == NoPiece)
            break;
        lost[type_of(captured)] += plies % 2 ? -1 : 1;
    }
    return valueOf(lost) > 0 ? lost : PieceCounts{};
}

Square lastLanding(const Position& position)
{
    const State& last = position.state();
    if (last.pliesFromNull > 0)
        for (int i = 0; i < last.changeCount; ++i)
            if (last.changes[i].to != NoSquare && color_of(last.changes[i].piece) != position.side_to_move())
                return last.changes[i].to;
    return NoSquare;
}

Position withoutHistory(const Position& position)
{
    return Position::from_setup(position.to_setup()).value_or(position);
}

const Capture* findOn(const std::vector<Capture>& captures, Square square)
{
    const auto found = std::ranges::find_if(captures, [&](const Capture& capture) { return capture.move.to() == square; });
    return found == captures.end() ? nullptr : &*found;
}
}

bool Capture::mates() const
{
    return gain >= Exchanges::Mate;
}

int valueOf(const Position& position, Move move)
{
    const int promoted = move.type() == MoveType::Promotion ? SeeValue[move.promoted_to()] - PawnWorth : 0;
    return SeeValue[position.captured_type(move)] + promoted;
}

Square capturedOn(const Position& position, Move move)
{
    return move.type() == MoveType::EnPassant ? move.to() - pawn_push(position.side_to_move()) : move.to();
}

int materialOf(const Position& position, Color side)
{
    return valueOf(countsOf(position, side));
}

Position passed(Position position)
{
    position.make_null();
    return position;
}

Move matingMove(Position& position)
{
    for (const ScoredMove& entry : LegalMoves(position)) {
        if (!position.gives_check(entry.move))
            continue;
        position.make(entry.move, true);
        const bool mate = LegalMoves(position).size() == 0;
        position.unmake(entry.move);
        if (mate)
            return entry.move;
    }
    return Move::none();
}

Bitboard attacksFrom(const Position& position, Square square)
{
    const Piece piece = position.piece_on(square);
    return type_of(piece) == Pawn ? pawn_attacks(color_of(piece), square)
                                  : attacks_bb(type_of(piece), square, position.occupied());
}

Bitboard guardsOf(const Position& position, Square square, Color side)
{
    return position.attackers_to(square, position.occupied()) & position.pieces(side);
}

Bitboard preyOf(const Position& position, Square square)
{
    const PieceType hunter = type_of(position.piece_on(square));
    const Bitboard others = position.pieces(~color_of(position.piece_on(square)));
    Bitboard prey = 0;
    for (Bitboard hits = attacksFrom(position, square) & others & ~position.pieces(Pawn); hits;) {
        const Square target = pop_lsb(hits);
        const PieceType type = type_of(position.piece_on(target));
        const bool guarded = position.attackers_to(target, position.occupied() ^ square) & others;
        if (type == King || !guarded || (hunter != King && SeeValue[type] >= SeeValue[hunter] + PawnWorth))
            prey |= target;
    }
    return prey;
}

bool isPassed(const Position& position, Color side, Square square)
{
    return position.piece_on(square) == make_piece(side, Pawn) && !(passed_pawn_span(side, square) & position.pieces(~side, Pawn))
        && !(forward_file(side, square) & position.pieces(side, Pawn));
}

std::vector<Pin> pinsOf(const Position& position, Color side)
{
    std::vector<Pin> pins;
    const Bitboard pieces = position.pieces(~side) & ~position.pieces(Pawn);
    Bitboard sliders = position.pieces(side) & (position.pieces(Bishop, Rook) | position.pieces(Queen));
    while (sliders) {
        const Square by = pop_lsb(sliders);
        const PieceType slider = type_of(position.piece_on(by));
        Bitboard valuable = empty_board_attacks(slider, by) & pieces;
        while (valuable) {
            const Square behind = pop_lsb(valuable);
            const Bitboard between = between_bb(by, behind) & position.occupied();
            if (!between || more_than_one(between) || !(between & pieces))
                continue;
            const Square pinned = lsb(between);
            const PieceType front = type_of(position.piece_on(pinned)), back = type_of(position.piece_on(behind));
            if (front == King)
                continue;
            if (back != King) {
                const Bitboard guards = position.attackers_to(behind, position.occupied() ^ pinned) & position.pieces(~side) & ~between;
                if (SeeValue[back] <= SeeValue[front] || (SeeValue[back] < SeeValue[slider] + PawnWorth && guards))
                    continue;
            }
            const bool strikesBack = attacksFrom(position, pinned) & by;
            if (strikesBack && (SeeValue[front] < SeeValue[slider] + PawnWorth || !guardsOf(position, by, side)))
                continue;
            pins.push_back({by, pinned, behind});
        }
    }
    return pins;
}

bool Exchanges::exhausted() const
{
    return m_positions > MostPositions;
}

int Exchanges::best(Position& position, int least, int most, int depth)
{
    if (++m_positions > MostPositions || depth == 0)
        return 0;
    const bool checked = position.checkers() != 0;
    int result = checked ? None : 0;
    if (result >= most)
        return result;
    least = std::max(least, result);

    ScoredMove moves[MaxMoves];
    ScoredMove* const end = checked ? generate_moves<MoveSet::All>(position, moves) : generate_moves<MoveSet::Noisy>(position, moves);
    for (ScoredMove* entry = moves; entry != end; ++entry)
        entry->score = 16 * valueOf(position, entry->move) - SeeValue[type_of(position.piece_on(entry->move.from()))];
    std::stable_sort(moves, end, [](const ScoredMove& a, const ScoredMove& b) { return a.score > b.score; });

    for (const ScoredMove* entry = moves; entry != end && least < most; ++entry) {
        const int taken = valueOf(position, entry->move);
        position.make(entry->move);
        const int gain = taken - best(position, taken - most, taken - least, depth - 1);
        position.unmake(entry->move);
        result = std::max(result, gain);
        least = std::max(least, gain);
    }
    return result;
}

int Exchanges::gainOf(Position& position, Move move, int least)
{
    const int taken = valueOf(position, move);
    position.make(move);
    int reply = best(position, None, least == None ? -None : taken - least + 1, LongestExchange);
    if (taken - reply >= least && matingMove(position))
        reply = -None;
    position.unmake(move);
    return taken - reply;
}

std::vector<Capture> Exchanges::winning(Position& position)
{
    const auto attacker = [&](const Capture& capture) { return SeeValue[type_of(position.piece_on(capture.move.from()))]; };
    std::vector<Capture> captures;
    for (const ScoredMove& entry : MoveList<MoveSet::Noisy>(position)) {
        if (!position.is_capture(entry.move) || !position.see_ge(entry.move, PawnWorth))
            continue;
        const Capture capture{entry.move, gainOf(position, entry.move, PawnWorth)};
        if (capture.gain < PawnWorth)
            continue;
        const auto rival = std::ranges::find_if(captures, [&](const Capture& other) { return other.move.to() == entry.move.to(); });
        if (rival == captures.end())
            captures.push_back(capture);
        else if (capture.gain > rival->gain || (capture.gain == rival->gain && attacker(capture) < attacker(*rival)))
            *rival = capture;
    }
    std::ranges::stable_sort(captures, std::greater(), &Capture::gain);
    return captures;
}

int Exchanges::bestOn(Position& position, Square square)
{
    int most = None;
    for (const ScoredMove& entry : MoveList<MoveSet::Noisy>(position))
        if (position.is_capture(entry.move) && capturedOn(position, entry.move) == square)
            most = std::max(most, gainOf(position, entry.move));
    return most;
}

bool Exchanges::winsOn(Position& position, Square square)
{
    return std::ranges::any_of(MoveList<MoveSet::Noisy>(position), [&](const ScoredMove& entry) {
        return position.is_capture(entry.move) && capturedOn(position, entry.move) == square && position.see_ge(entry.move, PawnWorth)
            && gainOf(position, entry.move, PawnWorth) >= PawnWorth;
    });
}

int Exchanges::outcome(Position& position)
{
    int most = position.checkers() ? None : 0;
    const auto consider = [&](const auto& moves) {
        for (const ScoredMove& entry : moves)
            most = std::max(most, gainOf(position, entry.move, most + 1));
    };
    if (position.checkers())
        consider(LegalMoves(position));
    else
        consider(MoveList<MoveSet::Noisy>(position));
    return most;
}

Harvest Exchanges::harvestOf(Position& position)
{
    Harvest harvest{.least = -None};
    ScoredMove replies[MaxMoves];
    ScoredMove* const end = generate_moves<MoveSet::All>(position, replies);
    ScoredMove* const known = std::find_if(replies, end, [&](const ScoredMove& entry) { return entry.move == m_defence; });
    if (known != end)
        std::iter_swap(replies, known);
    for (const ScoredMove* entry = replies; entry != end; ++entry) {
        const Move reply = entry->move;
        const int given = valueOf(position, reply);
        position.make(reply);
        const std::vector<Capture> captures = winning(position);
        int gain = captures.empty() ? 0 : captures.front().gain;
        if (!captures.empty()) {
            const Square target = capturedOn(position, captures.front().move);
            harvest.targets |= target == reply.to() ? reply.from() : target;
        } else if (matingMove(position)) {
            gain = -None;
        }
        position.unmake(reply);
        harvest.least = std::min(harvest.least, gain - given);
        if (harvest.least < PawnWorth) {
            m_defence = reply;
            return {};
        }
    }
    return harvest;
}

bool Exchanges::isAnswered(Position& position, const Capture& capture)
{
    const auto aims = [&](Square square) {
        const PieceType type = type_of(position.piece_on(square));
        const Bitboard pieces = position.pieces(position.side_to_move()) & ~position.pieces(Pawn);
        return position.checkers() || (attacksFrom(position, square) & pieces) || (type != Pawn && (empty_board_attacks(type, square) & capture.move.to()));
    };
    position.make(capture.move);
    const bool answered = std::ranges::any_of(LegalMoves(position), [&](const ScoredMove& entry) {
        const int taken = valueOf(position, entry.move);
        position.make(entry.move);
        const Harvest harvest = taken || aims(entry.move.to()) ? harvestOf(position) : Harvest{};
        position.unmake(entry.move);
        return harvest.least >= PawnWorth && taken + harvest.least > capture.gain - PawnWorth / 2;
    });
    position.unmake(capture.move);
    return answered;
}

Strike Exchanges::strikeOf(Position& position, Move only)
{
    Strike best;
    Bitboard known = 0;
    for (const Capture& capture : winning(position))
        known |= capture.move.to();
    for (const ScoredMove& entry : LegalMoves(position)) {
        if (only && entry.move != only)
            continue;
        const int taken = valueOf(position, entry.move);
        position.make(entry.move);
        const Bitboard prey = preyOf(position, entry.move.to()) & ~known;
        const PieceType single = prey && !more_than_one(prey) ? type_of(position.piece_on(lsb(prey))) : NoPieceType;
        const Harvest harvest = prey && single != King ? harvestOf(position) : Harvest{.least = None};
        position.unmake(entry.move);
        const int enough = single == NoPieceType ? PawnWorth : SeeValue[single] - 3 * PawnWorth / 2;
        if (harvest.least >= enough && harvest.least < Mate && !(harvest.targets & ~prey) && taken + harvest.least > best.gain)
            best = {entry.move, prey, taken + harvest.least};
    }
    return best;
}

MoveStudy::MoveStudy(const Position& position, const std::vector<Move>& moves, std::optional<EngineScore> score, int depth)
    : before(withoutHistory(position)), after(before), score(score), depth(depth), move(moves.front()), us(position.side_to_move()), them(~us),
      from(move.from()), to(move.to()), piece(type_of(position.piece_on(from))), placed(piece),
      taken(position.captured_type(move)), gained(valueOf(position, move)), victim(capturedOn(position, move)), check(position.gives_check(move)),
      lost(lostInExchange(position)), owed(valueOf(lost))
{
    after.make(move);
    placed = type_of(after.piece_on(to));
    path.push_back(before);
    for (const Move next : moves) {
        if (path.size() > LongestPath)
            break;
        Position then = path.back();
        then.make(next);
        path.push_back(withoutHistory(then));
        line.push_back(next);
    }

    Exchanges exchanges, strikes;
    chances = exchanges.winning(before);
    risks = exchanges.winning(after);
    exposure = exchanges.bestOn(after, to);
    takesBack = taken && position.state().captured && lastLanding(position) == victim && (owed || !trades());
    matedNow = matingMove(after);
    if (!score)
        std::erase_if(risks, [&](const Capture& risk) { return exchanges.isAnswered(after, risk); });
    if (!before.checkers()) {
        Position waiting = passed(before);
        dangers = exchanges.winning(waiting);
        for (const Capture& danger : dangers)
            loose |= danger.move.to();
        dismiss([&](const Capture& danger) { return exchanges.isAnswered(waiting, danger); });
        matedNext = matingMove(waiting);
        prevented = strikes.strikeOf(waiting);
    }
    if (!score || prevented.move)
        allowed = strikes.strikeOf(after);
    if (allowed.gain >= prevented.gain || !isAverted(prevented))
        prevented = {};
    if (!check) {
        Position waiting = passed(after);
        threats = exchanges.winning(waiting);
        std::erase_if(threats, [&](const Capture& threat) { return isIgnored(threat, exchanges) || exchanges.isAnswered(waiting, threat); });
        matesNext = matingMove(waiting);
        threatened = strikes.strikeOf(waiting);
        if (threatened.move && (isIgnored(threatened, strikes) || strikes.strikeOf(before).gain >= threatened.gain))
            threatened = {};
    }
    if (strikes.exhausted())
        threatened = prevented = allowed = {};
    if (check || !threats.empty())
        harvest = exchanges.harvestOf(after);
    pins = pinsOf(after, us);
    burdens = pinsOf(before, them);
    for (Position& now : path) {
        const int outcome = exchanges.outcome(now);
        balance.push_back(valueOf(piecesWon(now)) + (now.side_to_move() == us ? outcome : -outcome));
        quiet.push_back(outcome == 0 && !now.checkers());
    }
    prize = score ? prizeInLine() : prizeOnBoard(exchanges);
    if (prize && hasCompensation(*prize)) {
        compensated = taken && prize->square == victim && score->value > -PawnWorth && line.size() > LeastProof;
        prize.reset();
    }
    runner = runnerInLine();
    repaid = repaidInLine();
    reliable = !exchanges.exhausted();
}

PieceCounts MoveStudy::piecesWon(const Position& now) const
{
    const PieceCounts ours = countsOf(before, us), oursNow = countsOf(now, us);
    const PieceCounts theirs = countsOf(before, them), theirsNow = countsOf(now, them);
    PieceCounts won{};
    for (int type = Pawn; type < King; ++type)
        won[type] = theirs[type] - theirsNow[type] - (ours[type] - oursNow[type]) - lost[type];
    return won;
}

std::optional<Prize> MoveStudy::prizeOnBoard(Exchanges& exchanges) const
{
    if (taken || move.type() == MoveType::Promotion) {
        Position work = before;
        const int gain = exchanges.gainOf(work, move) - owed;
        const PieceCounts won = piecesWon(after);
        if (gain >= PawnWorth && before.see_ge(move, PawnWorth + owed) && !exchanges.isAnswered(work, {move, gain}))
            return Prize{.value = gain, .pieces = gain == valueOf(won) ? won : PieceCounts{}, .square = victim, .forced = true};
    }
    if (owed == 0 && harvest.least >= PawnWorth && harvest.targets && !more_than_one(harvest.targets))
        return Prize{.value = harvest.least, .square = lsb(harvest.targets), .moves = 2, .forced = true};
    return {};
}

std::optional<Prize> MoveStudy::prizeInLine() const
{
    const size_t last = path.size() - 1;
    const auto lasts = [&](size_t ply) {
        const auto start = balance.begin() + ply;
        const bool proven = ply + LeastProof <= last || harvest.least >= PawnWorth || (ply == 1 && taken);
        return proven && std::all_of(start, start + std::min(Lasting, last - ply) + 1, [](int value) { return value >= PawnWorth; });
    };
    size_t first = 1;
    while (first <= std::min(SoonWon, last) && !lasts(first))
        ++first;
    if (first > std::min(SoonWon, last))
        return {};
    size_t hand = 0;
    for (size_t ply = first; ply <= std::min(first + Lasting, last); ++ply)
        if (quiet[ply] && (!hand || 5 * balance[ply] < 3 * balance[hand]))
            hand = ply;
    if (!hand && last < first + Lasting)
        return {};
    if (!hand)
        return Prize{.value = balance[first], .moves = int(first / 2 + 1)};

    Prize won{.value = balance[hand], .pieces = piecesWon(path[hand]), .moves = int((hand + 1) / 2)};
    PieceType most = Pawn;
    for (int type = Pawn; type < King; ++type)
        if (won.pieces[type] > 0)
            most = PieceType(type);
    bool given = false;
    for (size_t ply = 0; ply < hand; ply += 2) {
        const Square where = capturedOn(path[ply], line[ply]);
        if (path[ply].captured_type(line[ply]) != most)
            continue;
        won.square = originOf(ply, where);
        given = most == Pawn && isGift(ply, where);
    }
    const bool atOnce = taken && won.square == victim;
    won.forced = harvest.least >= PawnWorth || (atOnce && balance[1] >= PawnWorth);
    if (!won.forced && (atOnce || given || depth - int(hand) < LeastDepthLeft))
        return {};
    const Capture* known = won.square == NoSquare ? nullptr : findOn(chances, won.square);
    if (known && !atOnce && won.value < known->gain + PawnWorth)
        return {};
    return won;
}

bool MoveStudy::hasCompensation(const Prize& won) const
{
    const int ahead = lead() + won.value;
    const bool comparable = score && !score->mate && ahead > PawnWorth / 2 && game_phase(before) >= Middlegame;
    return comparable && score->value < ahead * (ahead > LargestLead ? LeastWhenFarAhead : LeastWhenAhead);
}

Square MoveStudy::originOf(size_t ply, Square square) const
{
    while (ply-- > 0) {
        const Move last = line[ply];
        if (last.to() == square)
            square = last.from();
        else if (last.type() == MoveType::Castling && square == (last.from() + last.to()) / 2)
            square = last.to() > last.from() ? Square(last.to() + 1) : Square(last.to() - 2);
    }
    return square;
}

bool MoveStudy::isGift(size_t ply, Square square) const
{
    while (ply-- > 0) {
        const Position& then = path[ply];
        if (line[ply].to() == square)
            return !then.is_capture(line[ply]) && !then.checkers() && !guardsOf(then, line[ply].from(), ~then.side_to_move());
    }
    return false;
}

Square MoveStudy::runnerInLine() const
{
    if (!score || score->mate || score->value < Promising)
        return NoSquare;
    Square pawn = NoSquare;
    for (size_t ply = 0; ply < line.size(); ++ply) {
        if (line[ply].type() != MoveType::Promotion)
            continue;
        if (ply % 2 || (ply + 1 < line.size() && line[ply + 1].to() == line[ply].to()))
            return NoSquare;
        if (pawn == NoSquare)
            pawn = originOf(ply, line[ply].from());
    }
    return pawn;
}

Square MoveStudy::repaidInLine() const
{
    const bool kept = balance[1] >= PawnWorth || exposure <= 0;
    if (!score || score->mate || !taken || takesBack || prize || !kept || std::abs(balance.back()) >= PawnWorth / 2)
        return NoSquare;
    for (size_t ply = 3; ply < line.size(); ply += 2) {
        const Square where = capturedOn(path[ply], line[ply]);
        const bool level = std::all_of(balance.begin() + ply + 1, balance.end(), [](int value) { return value < PawnWorth / 2; });
        const bool settled = std::find(quiet.begin() + ply + 1, quiet.end(), true) != quiet.end();
        if (path[ply].is_capture(line[ply]) && level && settled)
            return isGift(ply, where) ? NoSquare : originOf(ply, where);
    }
    return NoSquare;
}

bool MoveStudy::pays() const
{
    return balance.size() > SoonWon && quiet.back() && !hasCompensation({.value = balance.back()})
        && std::all_of(balance.begin() + SoonWon, balance.end(), [](int value) { return value >= PawnWorth; });
}

bool MoveStudy::isLeftAlone() const
{
    return score && line.size() > 2 && !after.is_capture(line[1]) && !after.gives_check(line[1]);
}

bool MoveStudy::isIgnored(const Capture& threat, Exchanges& exchanges) const
{
    if (!isLeftAlone())
        return false;
    const Square target = threat.move.to();
    Position next = path[2];
    return next.piece_on(target) == after.piece_on(target) && line[2].to() != target && exchanges.bestOn(next, target) >= PawnWorth;
}

bool MoveStudy::isAverted(const Strike& strike) const
{
    if (!LegalMoves(after).contains(strike.move) || !after.see_ge(strike.move, 0))
        return true;
    Position next = after;
    next.make(strike.move);
    return popcount(preyOf(next, strike.move.to()) & ~loose) < popcount(strike.targets);
}

bool MoveStudy::isIgnored(const Strike& strike, Exchanges& exchanges) const
{
    if (!isLeftAlone() || line[2] == strike.move)
        return false;
    Position next = path[2];
    return bool(exchanges.strikeOf(next, strike.move).move);
}

int MoveStudy::lead() const
{
    return materialOf(before, us) - materialOf(before, them) + owed;
}

bool MoveStudy::evens() const
{
    return prize && lead() <= -PawnWorth && std::abs(lead() + prize->value) < PawnWorth / 2;
}

const Capture* MoveStudy::risk(Square square) const
{
    return findOn(risks, square);
}

const Capture* MoveStudy::threat(Square square) const
{
    return findOn(threats, square);
}

bool MoveStudy::isNew(const Capture& threat) const
{
    return !findOn(chances, threat.move.to());
}

bool MoveStudy::keeps(int worth) const
{
    const auto end = balance.begin() + std::min(Lasting + 2, balance.size());
    return std::all_of(balance.begin() + 1, end, [&](int value) { return value > -worth / 2; });
}

bool MoveStudy::trades() const
{
    const bool even = taken && std::abs(SeeValue[taken] - SeeValue[placed]) < PawnWorth && exposure > SeeValue[taken] - 2 * PawnWorth;
    return even && (!score || !safe());
}

bool MoveStudy::safe() const
{
    return score && line.size() > 1 ? line[1].to() != to : exposure < (taken ? SeeValue[taken] - PawnWorth / 2 : PawnWorth);
}

bool MoveStudy::stays() const
{
    return safe() && (!score || line.size() < 3 || line[2].from() != to);
}

bool MoveStudy::survives(Square square) const
{
    if (!score || line.size() < 2)
        return !risk(square);
    for (size_t ply = 1; ply < line.size(); ++ply) {
        if (path[ply].is_capture(line[ply]) && capturedOn(path[ply], line[ply]) == square)
            return false;
        if (line[ply].from() == square)
            square = line[ply].to();
    }
    return true;
}

Bitboard MoveStudy::reach() const
{
    return attacksFrom(after, to);
}
