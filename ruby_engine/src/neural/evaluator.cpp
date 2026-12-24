#include "neural/evaluator.hpp"

#include <algorithm>
#include <cassert>

#ifdef __AVX2__
#include <immintrin.h>
#endif

namespace ruby {

namespace {

using Row = const std::int16_t*;

struct RowList {
  Row rows[32];
  int count = 0;
  void add(Row row) { rows[count++] = row; }
};

constexpr int Block = Network::HiddenStep;

// out = in - removed + added, one cache-friendly block of the hidden layer at a time.
void apply_rows(Row in, std::int16_t* out, const RowList& removed, const RowList& added, int hidden) {
  for (int base = 0; base < hidden; base += Block) {
#ifdef __AVX2__
    __m256i sum[4];
    for (int i = 0; i < 4; ++i)
      sum[i] = _mm256_load_si256(reinterpret_cast<const __m256i*>(in + base) + i);
    for (int r = 0; r < removed.count; ++r)
      for (int i = 0; i < 4; ++i)
        sum[i] = _mm256_sub_epi16(
            sum[i], _mm256_load_si256(reinterpret_cast<const __m256i*>(removed.rows[r] + base) + i));
    for (int a = 0; a < added.count; ++a)
      for (int i = 0; i < 4; ++i)
        sum[i] = _mm256_add_epi16(
            sum[i], _mm256_load_si256(reinterpret_cast<const __m256i*>(added.rows[a] + base) + i));
    for (int i = 0; i < 4; ++i)
      _mm256_store_si256(reinterpret_cast<__m256i*>(out + base) + i, sum[i]);
#else
    std::int16_t sum[Block];
    std::copy_n(in + base, Block, sum);
    for (int r = 0; r < removed.count; ++r)
      for (int i = 0; i < Block; ++i) sum[i] = std::int16_t(sum[i] - removed.rows[r][base + i]);
    for (int a = 0; a < added.count; ++a)
      for (int i = 0; i < Block; ++i) sum[i] = std::int16_t(sum[i] + added.rows[a][base + i]);
    std::copy_n(sum, Block, out + base);
#endif
  }
}

// Sum of clamp(x)^2 * weight. The product with one clamped factor fits 16 bits because output
// weights are limited to +-127.
std::int32_t activate(Row own, Row other, Row weights, int hidden) {
#ifdef __AVX2__
  const __m256i zero = _mm256_setzero_si256();
  const __m256i one = _mm256_set1_epi16(Network::InputQuant);
  __m256i total = zero;
  for (Row side : {own, other}) {
    for (int i = 0; i < hidden; i += 16) {
      const __m256i sum = _mm256_load_si256(reinterpret_cast<const __m256i*>(side + i));
      const __m256i weight = _mm256_load_si256(reinterpret_cast<const __m256i*>(weights + i));
      const __m256i clamped = _mm256_min_epi16(_mm256_max_epi16(sum, zero), one);
      const __m256i product = _mm256_mullo_epi16(clamped, weight);
      total = _mm256_add_epi32(total, _mm256_madd_epi16(product, clamped));
    }
    weights += hidden;
  }
  __m128i half = _mm_add_epi32(_mm256_castsi256_si128(total), _mm256_extracti128_si256(total, 1));
  half = _mm_add_epi32(half, _mm_shuffle_epi32(half, 0x4E));
  half = _mm_add_epi32(half, _mm_shuffle_epi32(half, 0xB1));
  return _mm_cvtsi128_si32(half);
#else
  std::int32_t total = 0;
  for (Row side : {own, other}) {
    for (int i = 0; i < hidden; ++i) {
      const std::int32_t clamped = std::clamp<std::int32_t>(side[i], 0, Network::InputQuant);
      total += clamped * weights[i] * clamped;
    }
    weights += hidden;
  }
  return total;
#endif
}

}  // namespace

void NetworkEvaluator::set_network(std::shared_ptr<const Network> network) {
  if (network == network_) return;
  network_ = std::move(network);
  valid_ = {};
  if (!network_) return;
  const std::size_t hidden = std::size_t(network_->hidden());
  const std::size_t views = std::size_t(ColorNb * network_->orientations());
  sums_ = AlignedArray<std::int16_t>(std::size_t(Plies * ColorNb) * hidden);
  snapshotSums_ = AlignedArray<std::int16_t>(views * hidden);
  snapshots_.assign(views, {});
  for (std::size_t view = 0; view < views; ++view)
    std::copy_n(network_->input_bias(), hidden, snapshotSums_.data() + view * hidden);
}

void NetworkEvaluator::rebuild(const Position& pos, int ply, Color view, int orientation) {
  const std::size_t index = std::size_t(orientation * ColorNb + view);
  Snapshot& snapshot = snapshots_[index];
  std::int16_t* stored = snapshotSums_.data() + index * std::size_t(network_->hidden());
  RowList removed;
  RowList added;
  for (Color c : {White, Black})
    for (PieceType pt : {Pawn, Knight, Bishop, Rook, Queen, King}) {
      const Bitboard now = pos.pieces(c, pt);
      Bitboard& before = snapshot.pieces[c][pt];
      const Piece piece = make_piece(c, pt);
      for (Bitboard b = before & ~now; b;)
        removed.add(network_->input_weights(Network::feature(view, orientation, piece, pop_lsb(b))));
      for (Bitboard b = now & ~before; b;)
        added.add(network_->input_weights(Network::feature(view, orientation, piece, pop_lsb(b))));
      before = now;
    }
  apply_rows(stored, stored, removed, added, network_->hidden());
  std::copy_n(stored, network_->hidden(), sums(ply, view));
}

void NetworkEvaluator::update(const Position& pos, int ply, Color view) {
  if (valid_[std::size_t(ply)][view]) return;
  valid_[std::size_t(ply)][view] = true;

  const Square king = pos.king_square(view);
  const int orientation = network_->orientation(view, king);
  const Piece ownKing = make_piece(view, King);
  int start = ply;
  while (true) {
    const State& state = pos.previous_state(ply - start);
    const bool turned = state.changeCount && state.changes[0].piece == ownKing &&
                        network_->orientation(view, state.changes[0].from) != orientation;
    if (start == 0 || turned) return rebuild(pos, ply, view, orientation);
    if (valid_[std::size_t(--start)][view]) break;
  }

  for (int at = start + 1; at <= ply; ++at) {
    const State& state = pos.previous_state(ply - at);
    RowList removed;
    RowList added;
    for (int i = 0; i < state.changeCount; ++i) {
      const PieceChange& change = state.changes[i];
      if (change.from != NoSquare)
        removed.add(network_->input_weights(Network::feature(view, orientation, change.piece, change.from)));
      if (change.to != NoSquare)
        added.add(network_->input_weights(Network::feature(view, orientation, change.piece, change.to)));
    }
    apply_rows(sums(at - 1, view), sums(at, view), removed, added, network_->hidden());
    valid_[std::size_t(at)][view] = true;
  }
}

Value NetworkEvaluator::evaluate(const Position& pos, int ply) {
  assert(network_ && ply < Plies);
  update(pos, ply, White);
  update(pos, ply, Black);
  const Color us = pos.side_to_move();
  const int bucket = Network::output_bucket(popcount(pos.occupied()));
  const std::int64_t total =
      activate(sums(ply, us), sums(ply, ~us), network_->output_weights(bucket), network_->hidden()) /
          Network::InputQuant +
      network_->output_bias(bucket);
  return Value(total * network_->shape().scale / (Network::InputQuant * Network::OutputQuant));
}

}  // namespace ruby
