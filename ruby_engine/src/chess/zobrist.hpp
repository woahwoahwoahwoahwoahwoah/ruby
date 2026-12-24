#pragma once

#include "chess/types.hpp"

namespace ruby::zobrist {

struct Keys {
  Key piece[PieceNb][SquareNb];
  Key enPassant[FileNb];
  Key castling[CastlingNb];
  Key side;
};

extern const Keys Table;

inline Key piece(Piece p, Square s) { return Table.piece[p][s]; }
inline Key en_passant(Square s) { return Table.enPassant[file_of(s)]; }
inline Key castling(int rights) { return Table.castling[rights]; }
inline Key side() { return Table.side; }

// Reversible moves keyed by the hash difference they produce.
Move reversible_move(Key difference);

}  // namespace ruby::zobrist
