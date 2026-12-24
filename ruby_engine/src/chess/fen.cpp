#include "chess/fen.hpp"

#include <charconv>
#include <vector>

namespace ruby {

namespace {

constexpr std::string_view PieceLetters = " PNBRQK  pnbrqk";

std::vector<std::string_view> split_fields(std::string_view text) {
  std::vector<std::string_view> fields;
  std::size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
    const std::size_t start = i;
    while (i < text.size() && text[i] != ' ' && text[i] != '\t') ++i;
    if (i > start) fields.push_back(text.substr(start, i - start));
  }
  return fields;
}

std::nullopt_t fail(std::string* error, const char* reason) {
  if (error) *error = reason;
  return std::nullopt;
}

bool parse_board(std::string_view text, PositionSetup& setup) {
  int file = 0;
  int rank = 7;
  for (char c : text) {
    if (c == '/') {
      if (file != 8 || rank == 0) return false;
      file = 0;
      --rank;
    } else if (c >= '1' && c <= '8') {
      file += c - '0';
      if (file > 8) return false;
    } else {
      const std::size_t code = PieceLetters.find(c);
      if (code == std::string_view::npos || c == ' ' || file > 7) return false;
      setup.board[make_square(File(file), Rank(rank))] = Piece(code);
      ++file;
    }
  }
  return rank == 0 && file == 8;
}

bool parse_castling(std::string_view text, PositionSetup& setup) {
  if (text == "-") return true;
  for (char c : text) {
    switch (c) {
      case 'K': setup.castling |= WhiteKingside; break;
      case 'Q': setup.castling |= WhiteQueenside; break;
      case 'k': setup.castling |= BlackKingside; break;
      case 'q': setup.castling |= BlackQueenside; break;
      default: return false;
    }
  }
  return true;
}

bool parse_en_passant(std::string_view text, PositionSetup& setup) {
  if (text == "-") return true;
  if (text.size() != 2 || text[0] < 'a' || text[0] > 'h' || (text[1] != '3' && text[1] != '6'))
    return false;
  setup.epSquare = make_square(File(text[0] - 'a'), Rank(text[1] - '1'));
  return true;
}

bool parse_number(std::string_view text, int& value) {
  const auto [end, code] = std::from_chars(text.data(), text.data() + text.size(), value);
  return code == std::errc() && end == text.data() + text.size() && value >= 0;
}

}  // namespace

std::optional<Position> parse_fen(std::string_view fen, std::string* error) {
  const std::vector<std::string_view> fields = split_fields(fen);
  if (fields.size() < 2) return fail(error, "incomplete FEN");

  PositionSetup setup;
  if (!parse_board(fields[0], setup)) return fail(error, "invalid piece placement");
  if (fields[1] != "w" && fields[1] != "b") return fail(error, "invalid side to move");
  setup.sideToMove = fields[1] == "w" ? White : Black;
  if (fields.size() > 2 && !parse_castling(fields[2], setup))
    return fail(error, "invalid castling rights");
  if (fields.size() > 3 && !parse_en_passant(fields[3], setup))
    return fail(error, "invalid en passant square");
  if (fields.size() > 5) {
    if (!parse_number(fields[4], setup.rule50)) return fail(error, "invalid halfmove clock");
    if (!parse_number(fields[5], setup.fullmove)) return fail(error, "invalid fullmove number");
  }
  return Position::from_setup(setup, error);
}

std::string to_fen(const Position& pos) {
  std::string fen;
  for (int rank = Rank8; rank >= Rank1; --rank) {
    int empty = 0;
    for (int file = FileA; file <= FileH; ++file) {
      const Piece piece = pos.piece_on(make_square(File(file), Rank(rank)));
      if (piece == NoPiece) {
        ++empty;
        continue;
      }
      if (empty) fen += char('0' + empty);
      empty = 0;
      fen += PieceLetters[piece];
    }
    if (empty) fen += char('0' + empty);
    if (rank > Rank1) fen += '/';
  }

  fen += pos.side_to_move() == White ? " w " : " b ";
  if (pos.can_castle(WhiteKingside)) fen += 'K';
  if (pos.can_castle(WhiteQueenside)) fen += 'Q';
  if (pos.can_castle(BlackKingside)) fen += 'k';
  if (pos.can_castle(BlackQueenside)) fen += 'q';
  if (pos.castling() == NoCastling) fen += '-';
  fen += ' ';
  if (const Square ep = pos.ep_square(); ep != NoSquare) {
    fen += char('a' + file_of(ep));
    fen += char('1' + rank_of(ep));
  } else {
    fen += '-';
  }
  fen += ' ' + std::to_string(pos.rule50()) + ' ' + std::to_string(pos.fullmove());
  return fen;
}

}  // namespace ruby
