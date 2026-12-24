#include "chess/notation.hpp"

#include "chess/movegen.hpp"

namespace ruby {

namespace {
constexpr std::string_view PieceNames = " PNBRQK";
}

std::string to_string(Square s) {
  if (!is_ok(s)) return "-";
  return {char('a' + file_of(s)), char('1' + rank_of(s))};
}

std::string to_uci(Move m) {
  if (!m || m == Move::null()) return "0000";
  std::string text = to_string(m.from()) + to_string(m.to());
  if (m.type() == MoveType::Promotion) text += " pnbrqk"[m.promoted_to()];
  return text;
}

Move parse_uci(const Position& pos, std::string_view text) {
  std::string wanted(text);
  if (wanted.size() == 5 && wanted[4] >= 'A' && wanted[4] <= 'Z') wanted[4] += 'a' - 'A';
  for (const ScoredMove& entry : LegalMoves(pos))
    if (to_uci(entry.move) == wanted) return entry.move;
  return Move::none();
}

std::string to_san(const Position& pos, Move m) {
  const Square from = m.from();
  const Square to = m.to();
  const PieceType pt = type_of(pos.piece_on(from));
  std::string text;

  if (m.type() == MoveType::Castling) {
    text = to > from ? "O-O" : "O-O-O";
  } else if (pt == Pawn) {
    if (pos.is_capture(m)) text = {char('a' + file_of(from)), 'x'};
    text += to_string(to);
    if (m.type() == MoveType::Promotion) text += {'=', PieceNames[m.promoted_to()]};
  } else {
    text = PieceNames[pt];
    bool ambiguous = false;
    bool sameFile = false;
    bool sameRank = false;
    for (const ScoredMove& entry : LegalMoves(pos)) {
      const Square other = entry.move.from();
      if (other == from || entry.move.to() != to || type_of(pos.piece_on(other)) != pt) continue;
      ambiguous = true;
      sameFile |= file_of(other) == file_of(from);
      sameRank |= rank_of(other) == rank_of(from);
    }
    if (ambiguous && (!sameFile || sameRank)) text += char('a' + file_of(from));
    if (ambiguous && sameFile) text += char('1' + rank_of(from));
    if (pos.is_capture(m)) text += 'x';
    text += to_string(to);
  }

  if (pos.gives_check(m)) {
    Position next = pos;
    next.make(m);
    text += LegalMoves(next).size() ? '+' : '#';
  }
  return text;
}

Move parse_san(const Position& pos, std::string_view text) {
  while (!text.empty() && std::string_view("+#!?").find(text.back()) != std::string_view::npos)
    text.remove_suffix(1);
  if (text.empty()) return Move::none();

  const LegalMoves moves(pos);
  if (text == "O-O" || text == "0-0" || text == "O-O-O" || text == "0-0-0") {
    const bool kingside = text.size() == 3;
    for (const ScoredMove& entry : moves)
      if (entry.move.type() == MoveType::Castling && (entry.move.to() > entry.move.from()) == kingside)
        return entry.move;
    return Move::none();
  }

  PieceType pt = Pawn;
  if (const std::size_t index = PieceNames.find(text[0]); index != std::string_view::npos && index > 1) {
    pt = PieceType(index);
    text.remove_prefix(1);
  }

  PieceType promotion = NoPieceType;
  if (pt == Pawn && text.size() > 2) {
    const std::size_t index = PieceNames.find(text.back());
    if (index != std::string_view::npos && index > 1) {
      promotion = PieceType(index);
      text.remove_suffix(1);
      if (text.back() == '=') text.remove_suffix(1);
    }
  }
  if (text.size() < 2) return Move::none();

  const char toFile = text[text.size() - 2];
  const char toRank = text[text.size() - 1];
  if (toFile < 'a' || toFile > 'h' || toRank < '1' || toRank > '8') return Move::none();
  const Square to = make_square(File(toFile - 'a'), Rank(toRank - '1'));
  text.remove_suffix(2);

  int fromFile = -1;
  int fromRank = -1;
  for (char c : text) {
    if (c >= 'a' && c <= 'h')
      fromFile = c - 'a';
    else if (c >= '1' && c <= '8')
      fromRank = c - '1';
    else if (c != 'x' && c != '-')
      return Move::none();
  }

  Move found = Move::none();
  for (const ScoredMove& entry : moves) {
    const Move m = entry.move;
    if (m.to() != to || type_of(pos.piece_on(m.from())) != pt || m.type() == MoveType::Castling) continue;
    if (fromFile >= 0 && file_of(m.from()) != fromFile) continue;
    if (fromRank >= 0 && rank_of(m.from()) != fromRank) continue;
    if ((m.type() == MoveType::Promotion ? m.promoted_to() : NoPieceType) != promotion) continue;
    if (found) return Move::none();
    found = m;
  }
  return found;
}

}  // namespace ruby
