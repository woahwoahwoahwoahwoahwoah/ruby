#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "chess/bitboard.hpp"
#include "chess/position.hpp"

namespace ruby {

// One quiet position with the search score and the final result, both from White's side.
struct TrainingRecord {
  static constexpr std::uint8_t UnknownResult = 3;

  std::uint64_t occupied;
  std::uint8_t pieces[16];
  std::int16_t score;
  std::uint8_t result;
  std::uint8_t side : 1;
  std::uint8_t castling : 4;
  std::uint8_t rule50;
  std::uint8_t epSquare;
  std::uint16_t ply;

  static TrainingRecord pack(const Position& pos, int whiteScore) {
    TrainingRecord record{};
    record.occupied = pos.occupied();
    int index = 0;
    for (Bitboard b = record.occupied; b; ++index)
      record.pieces[index / 2] |= std::uint8_t(pos.piece_on(pop_lsb(b)) << (4 * (index % 2)));
    record.score = std::int16_t(whiteScore);
    record.side = std::uint8_t(pos.side_to_move()) & 1;
    record.castling = std::uint8_t(pos.castling()) & 15;
    record.rule50 = std::uint8_t(pos.rule50());
    record.epSquare = std::uint8_t(pos.ep_square());
    record.ply = std::uint16_t(pos.game_ply());
    return record;
  }

  bool has_result() const { return result != UnknownResult; }
  Piece piece(int index) const { return Piece((pieces[index / 2] >> (4 * (index % 2))) & 15); }

  Position unpack() const {
    PositionSetup setup;
    int index = 0;
    for (Bitboard b = occupied; b;) setup.board[pop_lsb(b)] = piece(index++);
    setup.sideToMove = Color(side);
    setup.castling = castling;
    setup.epSquare = Square(epSquare);
    setup.rule50 = rule50;
    setup.fullmove = 1 + ply / 2;
    return *Position::from_setup(setup);
  }
};
static_assert(sizeof(TrainingRecord) == 32);

inline std::uint64_t record_count(const std::string& path) {
  std::FILE* file = std::fopen(path.c_str(), "rb");
  if (!file) return 0;
#ifdef _WIN32
  _fseeki64(file, 0, SEEK_END);
  const std::uint64_t bytes = std::uint64_t(_ftelli64(file));
#else
  fseeko(file, 0, SEEK_END);
  const std::uint64_t bytes = std::uint64_t(ftello(file));
#endif
  std::fclose(file);
  return bytes / sizeof(TrainingRecord);
}

}  // namespace ruby
