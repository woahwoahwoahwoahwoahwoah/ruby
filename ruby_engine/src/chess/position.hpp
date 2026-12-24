#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "chess/bitboard.hpp"
#include "chess/types.hpp"
#include "chess/zobrist.hpp"

namespace ruby {

// Material counts packed as one nibble per piece code.
using Material = std::uint64_t;
constexpr Material material_unit(Piece p) { return Material(1) << (4 * p); }
constexpr int material_count(Material m, Piece p) { return int((m >> (4 * p)) & 15); }

struct PieceChange {
  Piece piece;
  Square from;
  Square to;
};

struct State {
  Key key;
  Key pawnKey;
  Key nonPawnKey[ColorNb];
  Material material;
  int castling;
  Square epSquare;
  int rule50;
  int pliesFromNull;
  int repetition;
  Piece captured;
  Bitboard checkers;
  Bitboard blockers[ColorNb];
  Bitboard pinners[ColorNb];
  Bitboard checkSquares[PieceTypeNb];
  int changeCount;
  PieceChange changes[3];
};

struct PositionSetup {
  std::array<Piece, SquareNb> board{};
  Color sideToMove = White;
  int castling = NoCastling;
  Square epSquare = NoSquare;
  int rule50 = 0;
  int fullmove = 1;
};

class Position {
 public:
  Position();
  Position(const Position& other);
  Position& operator=(const Position& other);

  static std::optional<Position> from_setup(const PositionSetup& setup, std::string* error = nullptr);
  PositionSetup to_setup() const;

  Color side_to_move() const { return side_; }
  int game_ply() const { return gamePly_; }
  int fullmove() const { return 1 + (gamePly_ - (side_ == Black)) / 2; }

  Piece piece_on(Square s) const { return board_[s]; }
  bool is_empty(Square s) const { return board_[s] == NoPiece; }
  Bitboard occupied() const { return byType_[NoPieceType]; }
  Bitboard pieces(Color c) const { return byColor_[c]; }
  Bitboard pieces(PieceType pt) const { return byType_[pt]; }
  Bitboard pieces(PieceType a, PieceType b) const { return byType_[a] | byType_[b]; }
  Bitboard pieces(Color c, PieceType pt) const { return byColor_[c] & byType_[pt]; }
  Bitboard pieces(Color c, PieceType a, PieceType b) const { return byColor_[c] & pieces(a, b); }
  Square king_square(Color c) const { return lsb(pieces(c, King)); }
  int count(Color c, PieceType pt) const {
    return material_count(state_->material, make_piece(c, pt));
  }
  bool has_non_pawn_material(Color c) const {
    return (byColor_[c] & ~(byType_[Pawn] | byType_[King])) != 0;
  }

  const State& state() const { return *state_; }
  const State& previous_state(int plies) const { return *(state_ - plies); }
  Key key() const { return state_->key; }
  Key pawn_key() const { return state_->pawnKey; }
  Key non_pawn_key(Color c) const { return state_->nonPawnKey[c]; }
  Material material() const { return state_->material; }
  int castling() const { return state_->castling; }
  bool can_castle(int right) const { return (state_->castling & right) != 0; }
  Square ep_square() const { return state_->epSquare; }
  int rule50() const { return state_->rule50; }
  Bitboard checkers() const { return state_->checkers; }
  Bitboard blockers(Color c) const { return state_->blockers[c]; }
  Bitboard pinners(Color c) const { return state_->pinners[c]; }
  Bitboard check_squares(PieceType pt) const { return state_->checkSquares[pt]; }

  Bitboard attackers_to(Square s, Bitboard occupied) const;
  bool is_attacked_by(Color c, Square s, Bitboard occupied) const {
    return (attackers_to(s, occupied) & pieces(c)) != 0;
  }

  bool is_capture(Move m) const {
    return !is_empty(m.to()) || m.type() == MoveType::EnPassant;
  }
  bool is_noisy(Move m) const {
    return is_capture(m) || (m.type() == MoveType::Promotion && m.promoted_to() == Queen);
  }
  PieceType captured_type(Move m) const {
    return m.type() == MoveType::EnPassant ? Pawn : type_of(board_[m.to()]);
  }

  bool is_legal(Move m) const;
  bool gives_check(Move m) const;
  bool see_ge(Move m, int threshold) const;

  bool is_draw_by_rule(int ply) const;
  bool has_repeated() const;
  bool has_upcoming_repetition(int ply) const;
  bool has_insufficient_material() const;

  Key key_after(Move m) const;

  void make(Move m) { make(m, gives_check(m)); }
  void make(Move m, bool givesCheck);
  void unmake(Move m);
  void make_null();
  void unmake_null();

  // Makes room for the given number of further plies; making moves beyond it reallocates.
  void reserve(int plies);
  // Drops states no draw rule can reach any more.
  void trim_history();

  bool is_consistent() const;

 private:
  explicit Position(std::size_t stateCapacity) : states_(stateCapacity), state_(states_.data()) {}

  void put_piece(Piece p, Square s);
  void remove_piece(Square s);
  void move_piece(Square from, Square to);
  Bitboard slider_blockers(Bitboard sliders, Square s, Bitboard& pinners) const;
  void update_check_info();
  void compute_keys(State& state) const;
  bool en_passant_is_legal(Color capturer, Square ep) const;
  void detect_repetition();

  std::array<Piece, SquareNb> board_{};
  std::array<Bitboard, PieceTypeNb> byType_{};
  std::array<Bitboard, ColorNb> byColor_{};
  Color side_ = White;
  int gamePly_ = 0;
  std::vector<State> states_;
  State* state_ = nullptr;
};

inline constexpr int SeeValue[PieceTypeNb] = {0, 100, 325, 335, 500, 975, 0};

}  // namespace ruby
