#include "board.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace maia {

namespace {

enum Kind { Pawn = 1, Knight, Bishop, Rook, Queen, King };

struct Step {
  int file, rank;
};

constexpr std::array<Step, 8> KnightSteps{
    {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}}};
// Four straight directions, then four diagonal ones.
constexpr std::array<Step, 8> Directions{
    {{0, 1}, {1, 0}, {0, -1}, {-1, 0}, {1, 1}, {1, -1}, {-1, -1}, {-1, 1}}};

constexpr int file_of(int square) { return square & 7; }
constexpr int rank_of(int square) { return square >> 3; }

// The square a step away, or -1 beyond the edge.
constexpr int neighbour(int square, Step step, int distance = 1) {
  const int file = file_of(square) + step.file * distance;
  const int rank = rank_of(square) + step.rank * distance;
  return file < 0 || file > 7 || rank < 0 || rank > 7 ? -1 : rank * 8 + file;
}

constexpr bool runs_along(int kind, std::size_t direction) {
  return kind == Queen || kind == (direction < 4 ? Rook : Bishop);
}

// The castling rights that end once something moves from or to the square.
constexpr int rights_tied_to(int square) {
  switch (square) {
    case 0: return 2;
    case 4: return 3;
    case 7: return 1;
    case 56: return 8;
    case 60: return 12;
    case 63: return 4;
    default: return 0;
  }
}

}  // namespace

std::string to_string(const Move& move) {
  std::string text;
  for (const int square : {move.from, move.to}) {
    text += char('a' + file_of(square));
    text += char('1' + rank_of(square));
  }
  if (move.promotion) text += move.promotion;
  return text;
}

std::optional<Board> Board::from_fen(std::string_view fen) {
  std::istringstream fields{std::string(fen)};
  std::string placement, turn, castling = "-", enPassant = "-";
  if (!(fields >> placement >> turn) || (turn != "w" && turn != "b")) return std::nullopt;

  Board board;
  int file = 0;
  int rank = 7;
  for (const char c : placement) {
    if (c == '/') {
      if (file != 8 || rank == 0) return std::nullopt;
      file = 0;
      --rank;
    } else if (c >= '1' && c <= '8') {
      file += c - '0';
    } else {
      constexpr std::string_view Letters = " PNBRQK pnbrqk";
      const std::size_t index = Letters.find(c);
      if (index == std::string_view::npos || c == ' ' || file > 7) return std::nullopt;
      const int kind = int(index % 7);
      if (kind == Pawn && (rank == 0 || rank == 7)) return std::nullopt;
      board.squares_[std::size_t(rank * 8 + file)] = std::int8_t(index > 7 ? -kind : kind);
      ++file;
    }
    if (file > 8) return std::nullopt;
  }
  if (rank != 0 || file != 8) return std::nullopt;
  for (const int king : {+King, -King})
    if (std::count(board.squares_.begin(), board.squares_.end(), king) != 1) return std::nullopt;

  board.side_ = turn == "w" ? 1 : -1;
  if (board.attacked(board.king_square(-board.side_), board.side_)) return std::nullopt;

  fields >> castling >> enPassant >> board.quietMoves_;
  const auto allow = [&](char letter, int right, int king, int rook, int side) {
    if (castling.find(letter) != std::string::npos && board.piece_on(king) == side * King &&
        board.piece_on(rook) == side * Rook)
      board.castling_ |= right;
  };
  allow('K', 1, 4, 7, 1);
  allow('Q', 2, 4, 0, 1);
  allow('k', 4, 60, 63, -1);
  allow('q', 8, 60, 56, -1);

  if (enPassant.size() == 2 && enPassant[0] >= 'a' && enPassant[0] <= 'h' &&
      enPassant[1] == (board.side_ > 0 ? '6' : '3')) {
    const int target = (enPassant[1] - '1') * 8 + enPassant[0] - 'a';
    if (!board.piece_on(target) && board.piece_on(target - 8 * board.side_) == -board.side_ * Pawn)
      board.enPassant_ = target;
  }
  return board;
}

int Board::king_square(int side) const {
  return int(std::find(squares_.begin(), squares_.end(), side * King) - squares_.begin());
}

bool Board::in_check() const { return attacked(king_square(side_), -side_); }

bool Board::attacked(int square, int by) const {
  for (const int file : {-1, 1}) {
    const int from = neighbour(square, {file, -by});
    if (from >= 0 && piece_on(from) == by * Pawn) return true;
  }
  for (const Step step : KnightSteps) {
    const int from = neighbour(square, step);
    if (from >= 0 && piece_on(from) == by * Knight) return true;
  }
  for (std::size_t d = 0; d < Directions.size(); ++d) {
    for (int distance = 1;; ++distance) {
      const int from = neighbour(square, Directions[d], distance);
      if (from < 0) break;
      const int piece = piece_on(from) * by;
      if (!piece) continue;
      if (runs_along(piece, d) || (piece == King && distance == 1)) return true;
      break;
    }
  }
  return false;
}

void Board::add_pawn_moves(int from, std::vector<Move>& moves) const {
  const auto add = [&](int to) {
    if (rank_of(to) != 0 && rank_of(to) != 7) {
      moves.push_back({from, to});
      return;
    }
    for (const char promotion : {'q', 'r', 'b', 'n'}) moves.push_back({from, to, promotion});
  };
  const int ahead = from + 8 * side_;
  if (!piece_on(ahead)) {
    add(ahead);
    if (rank_of(from) == (side_ > 0 ? 1 : 6) && !piece_on(ahead + 8 * side_)) add(ahead + 8 * side_);
  }
  for (const int file : {-1, 1}) {
    const int to = neighbour(from, {file, side_});
    if (to >= 0 && (piece_on(to) * side_ < 0 || to == enPassant_)) add(to);
  }
}

void Board::add_castling(std::vector<Move>& moves) const {
  const int king = side_ > 0 ? 4 : 60;
  const int rights = side_ > 0 ? castling_ : castling_ >> 2;
  if (!(rights & 3) || attacked(king, -side_)) return;
  if (rights & 1 && !piece_on(king + 1) && !piece_on(king + 2) && !attacked(king + 1, -side_))
    moves.push_back({king, king + 2});
  if (rights & 2 && !piece_on(king - 1) && !piece_on(king - 2) && !piece_on(king - 3) &&
      !attacked(king - 1, -side_))
    moves.push_back({king, king - 2});
}

std::vector<Move> Board::legal_moves() const {
  std::vector<Move> moves;
  for (int from = 0; from < 64; ++from) {
    const int kind = piece_on(from) * side_;
    if (kind <= 0) continue;
    if (kind == Pawn) {
      add_pawn_moves(from, moves);
    } else if (kind == Knight) {
      for (const Step step : KnightSteps) {
        const int to = neighbour(from, step);
        if (to >= 0 && piece_on(to) * side_ <= 0) moves.push_back({from, to});
      }
    } else {
      for (std::size_t d = 0; d < Directions.size(); ++d) {
        if (kind != King && !runs_along(kind, d)) continue;
        for (int distance = 1; distance == 1 || kind != King; ++distance) {
          const int to = neighbour(from, Directions[d], distance);
          if (to < 0 || piece_on(to) * side_ > 0) break;
          moves.push_back({from, to});
          if (piece_on(to)) break;
        }
      }
    }
  }
  add_castling(moves);
  std::erase_if(moves, [this](const Move& move) {
    Board next = *this;
    next.play(move);
    return next.attacked(next.king_square(side_), -side_);
  });
  return moves;
}

std::optional<Move> Board::find_move(std::string_view text) const {
  for (const Move& move : legal_moves())
    if (to_string(move) == text) return move;
  return std::nullopt;
}

void Board::play(const Move& move) {
  auto at = [this](int square) -> std::int8_t& { return squares_[std::size_t(square)]; };
  const int kind = piece_on(move.from) * side_;
  const bool irreversible = kind == Pawn || piece_on(move.to);

  if (kind == Pawn && move.to == enPassant_) at(move.to - 8 * side_) = 0;
  if (kind == King && std::abs(move.to - move.from) == 2) {
    const bool kingside = move.to > move.from;
    at((move.from + move.to) / 2) = std::int8_t(side_ * Rook);
    at(kingside ? move.from + 3 : move.from - 4) = 0;
  }
  at(move.to) = at(move.from);
  at(move.from) = 0;
  if (move.promotion)
    at(move.to) = std::int8_t(side_ * int(std::string_view(" pnbrqk").find(move.promotion)));

  enPassant_ = -1;
  if (kind == Pawn && std::abs(move.to - move.from) == 16)
    for (const int file : {-1, 1}) {
      const int beside = neighbour(move.to, {file, 0});
      if (beside >= 0 && piece_on(beside) == -side_ * Pawn) enPassant_ = (move.from + move.to) / 2;
    }
  castling_ &= ~(rights_tied_to(move.from) | rights_tied_to(move.to));
  quietMoves_ = irreversible ? 0 : quietMoves_ + 1;
  side_ = -side_;
}

bool Board::dead() const {
  if (quietMoves_ >= 100) return true;
  int minorPieces = 0;
  for (const int piece : squares_) {
    const int kind = std::abs(piece);
    if (kind == Pawn || kind == Rook || kind == Queen) return false;
    minorPieces += kind == Knight || kind == Bishop;
  }
  return minorPieces < 2;
}

bool Board::operator==(const Board& other) const {
  return squares_ == other.squares_ && side_ == other.side_ && castling_ == other.castling_ &&
         enPassant_ == other.enPassant_;
}

}  // namespace maia
