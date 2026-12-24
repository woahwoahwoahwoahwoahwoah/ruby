#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <span>
#include <string>

#include "chess/types.hpp"

namespace ruby {

template <typename T>
class AlignedArray {
 public:
  static constexpr std::align_val_t Alignment{64};

  AlignedArray() = default;
  explicit AlignedArray(std::size_t size)
      : data_(static_cast<T*>(::operator new(size * sizeof(T), Alignment))), size_(size) {
    std::uninitialized_value_construct_n(data_.get(), size);
  }

  T* data() { return data_.get(); }
  const T* data() const { return data_.get(); }
  std::size_t size() const { return size_; }

 private:
  struct Release {
    void operator()(T* p) const { ::operator delete(p, Alignment); }
  };
  std::unique_ptr<T[], Release> data_;
  std::size_t size_ = 0;
};

// Weights of a small efficiently updatable network. Piece placement seen from each side feeds a
// shared hidden layer; both halves, side to move first, feed one output per piece-count bucket.
// Boards are mirrored so that the king of the viewing side stands on files a to d.
class Network {
 public:
  static constexpr int InputsPerBucket = 768;
  static constexpr int OutputBuckets = 8;
  static constexpr int HiddenStep = 64;
  static constexpr int MaxHidden = 512;
  static constexpr int InputQuant = 255;
  static constexpr int OutputQuant = 64;

  struct Shape {
    int hidden = 128;
    int kingBuckets = 1;
    // Centipawns per unit of network output.
    int scale = 160;
    // The output is added to the handcrafted evaluation instead of replacing it.
    bool correction = false;
    // Bucket of a king on files a to d, indexed by rank * 4 + file.
    std::array<std::uint8_t, 32> bucketMap{};
    std::string description;
  };

  explicit Network(const Shape& shape);

  // The copy built into the executable, or null when the build has none.
  static std::shared_ptr<const Network> embedded();
  // Both return null and describe the problem when the data is not a valid network.
  static std::shared_ptr<const Network> load(const std::string& path, std::string& error);
  static std::shared_ptr<const Network> parse(std::span<const unsigned char> bytes, std::string& error);
  bool save(const std::string& path) const;

  const Shape& shape() const { return shape_; }
  int hidden() const { return shape_.hidden; }
  int orientations() const { return 2 * shape_.kingBuckets; }

  // An orientation combines the king bucket with the horizontal mirroring.
  int orientation(Color view, Square king) const {
    const Square relative = relative_square(view, king);
    const bool mirrored = file_of(relative) > FileD;
    const Square folded = mirrored ? flip_file(relative) : relative;
    return 2 * shape_.bucketMap[std::size_t(rank_of(folded) * 4 + file_of(folded))] + mirrored;
  }
  static int feature(Color view, int orientation, Piece piece, Square s) {
    const int square = s ^ (view * 56) ^ ((orientation & 1) * 7);
    const int kind = (color_of(piece) != view) * 6 + type_of(piece) - Pawn;
    return ((orientation >> 1) * 12 + kind) * 64 + square;
  }
  static int output_bucket(int pieces) { return (pieces - 2) / 4; }

  std::int16_t* input_weights(int feature) { return inputWeights_.data() + offset(feature); }
  const std::int16_t* input_weights(int feature) const { return inputWeights_.data() + offset(feature); }
  std::int16_t* input_bias() { return inputBias_.data(); }
  const std::int16_t* input_bias() const { return inputBias_.data(); }
  std::int16_t* output_weights(int bucket) { return outputWeights_.data() + 2 * offset(bucket); }
  const std::int16_t* output_weights(int bucket) const { return outputWeights_.data() + 2 * offset(bucket); }
  std::int32_t& output_bias(int bucket) { return outputBias_[std::size_t(bucket)]; }
  std::int32_t output_bias(int bucket) const { return outputBias_[std::size_t(bucket)]; }

 private:
  std::size_t offset(int row) const { return std::size_t(row) * std::size_t(shape_.hidden); }

  Shape shape_;
  AlignedArray<std::int16_t> inputWeights_;
  AlignedArray<std::int16_t> inputBias_;
  AlignedArray<std::int16_t> outputWeights_;
  std::array<std::int32_t, OutputBuckets> outputBias_{};
};

}  // namespace ruby
