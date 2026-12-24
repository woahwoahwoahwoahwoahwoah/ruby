#include "opening/book.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "chess/movegen.hpp"
#include "opening/polyglot_keys.hpp"

namespace ruby {

namespace {

constexpr int RecordSize = 16;
constexpr int CastlingOffset = 768;
constexpr int EnPassantOffset = 772;
constexpr int TurnOffset = 780;

// The format counts an en passant file whenever a pawn stands beside the pushed one, even if the
// capture would be illegal.
std::optional<File> en_passant_file(const Position& pos) {
  if (pos.ep_square() != NoSquare) return file_of(pos.ep_square());
  const State& state = pos.state();
  const Color us = pos.side_to_move();
  if (state.changeCount != 1 || state.changes[0].piece != make_piece(~us, Pawn)) return std::nullopt;
  const Square from = state.changes[0].from;
  const Square to = state.changes[0].to;
  if (from == NoSquare || to == NoSquare || std::abs(to - from) != 16) return std::nullopt;
  const Bitboard beside = rank_bb(to) & adjacent_files(file_bb(to));
  if (!(beside & pos.pieces(us, Pawn))) return std::nullopt;
  return file_of(to);
}

template <typename T>
T big_endian(const unsigned char* bytes) {
  T value = 0;
  for (std::size_t i = 0; i < sizeof(T); ++i) value = T(value << 8 | bytes[i]);
  return value;
}

}  // namespace

Key OpeningBook::key(const Position& pos) {
  Key key = 0;
  for (Bitboard b = pos.occupied(); b;) {
    const Square s = pop_lsb(b);
    const Piece piece = pos.piece_on(s);
    const int kind = 2 * (type_of(piece) - Pawn) + (color_of(piece) == White);
    key ^= polyglot::Keys[64 * kind + s];
  }
  for (int right = 0; right < 4; ++right)
    if (pos.can_castle(1 << right)) key ^= polyglot::Keys[CastlingOffset + right];
  if (const auto file = en_passant_file(pos)) key ^= polyglot::Keys[EnPassantOffset + *file];
  if (pos.side_to_move() == White) key ^= polyglot::Keys[TurnOffset];
  return key;
}

std::uint16_t OpeningBook::encode(Move m) {
  Square to = m.to();
  // Castling is stored as the king moving onto its own rook.
  if (m.type() == MoveType::Castling) to = make_square(to > m.from() ? FileH : FileA, rank_of(to));
  const int promotion = m.type() == MoveType::Promotion ? m.promoted_to() - Pawn : 0;
  return std::uint16_t(to | m.from() << 6 | promotion << 12);
}

bool OpeningBook::open(const std::string& path, std::string& error) {
  close();
  file_.clear();
  file_.open(path, std::ios::binary | std::ios::ate);
  if (!file_) {
    error = "cannot open book " + path;
    return false;
  }
  const auto size = std::uint64_t(file_.tellg());
  if (size == 0 || size % RecordSize) {
    error = path + " is not a Polyglot book";
    close();
    return false;
  }
  entries_ = size / RecordSize;
  if (entries_ > 1 && (read(0).key > read(entries_ - 1).key || !file_)) {
    error = path + " is not a sorted Polyglot book";
    close();
    return false;
  }
  return true;
}

void OpeningBook::close() {
  if (file_.is_open()) file_.close();
  entries_ = 0;
}

OpeningBook::Record OpeningBook::read(std::uint64_t index) {
  std::array<unsigned char, RecordSize> bytes{};
  file_.clear();
  file_.seekg(std::streamoff(index * RecordSize));
  file_.read(reinterpret_cast<char*>(bytes.data()), RecordSize);
  return {big_endian<Key>(&bytes[0]), big_endian<std::uint16_t>(&bytes[8]),
          big_endian<std::uint16_t>(&bytes[10])};
}

std::vector<BookMove> OpeningBook::moves(const Position& pos) {
  std::vector<BookMove> found;
  if (!is_open()) return found;
  const Key wanted = key(pos);
  std::uint64_t low = 0;
  std::uint64_t high = entries_;
  while (low < high) {
    const std::uint64_t middle = low + (high - low) / 2;
    if (read(middle).key < wanted)
      low = middle + 1;
    else
      high = middle;
  }

  const LegalMoves legal(pos);
  for (std::uint64_t i = low; i < entries_; ++i) {
    const Record record = read(i);
    if (record.key != wanted) break;
    if (!record.weight) continue;
    for (const ScoredMove& entry : legal) {
      const bool castling = entry.move.type() == MoveType::Castling;
      // Some books store castling as the king's two-square move.
      if (encode(entry.move) == record.move ||
          (castling && record.move == (entry.move.to() | entry.move.from() << 6)))
        found.push_back({entry.move, record.weight});
    }
  }
  std::stable_sort(found.begin(), found.end(),
                   [](const BookMove& a, const BookMove& b) { return a.weight > b.weight; });
  return found;
}

Move OpeningBook::choose(const Position& pos, int variety) {
  const std::vector<BookMove> candidates = moves(pos);
  if (candidates.empty()) return Move::none();
  if (variety <= 0) return candidates.front().move;

  const double sharpness = 100.0 / std::min(variety, 100);
  std::vector<double> shares;
  for (const BookMove& candidate : candidates)
    shares.push_back(std::pow(double(candidate.weight) / candidates.front().weight, sharpness));
  std::discrete_distribution<std::size_t> pick(shares.begin(), shares.end());
  return candidates[pick(random_)].move;
}

}  // namespace ruby
