#pragma once

#include <atomic>
#include <cstddef>
#include <memory>

#include "chess/types.hpp"

#ifdef _MSC_VER
#include <intrin.h>
#endif

namespace ruby {

enum class Bound : int { None, Upper, Lower, Exact };

constexpr bool has_bound(Bound bound, Bound flag) { return (int(bound) & int(flag)) != 0; }

struct TTEntry {
  Move move = Move::none();
  Value value = ValueNone;
  Value eval = ValueNone;
  int depth = 0;
  Bound bound = Bound::None;
  bool pv = false;
};

// Entries are written as one 64-bit word plus a 16-bit check that mixes the key with that word,
// so an entry torn by a concurrent writer reads as a miss.
class TranspositionTable {
  static constexpr int EntriesPerCluster = 3;

  struct alignas(32) Cluster {
    std::atomic<std::uint64_t> data[EntriesPerCluster];
    std::atomic<std::uint16_t> check[EntriesPerCluster];
  };

 public:
  static constexpr int DepthOffset = 8;

  struct Slot {
    Cluster* cluster;
    int index;
  };
  struct Probe {
    bool hit;
    TTEntry entry;
    Slot slot;
  };

  explicit TranspositionTable(std::size_t megabytes = 16);

  // Returns false and restores the previous size when the memory is not available.
  bool resize(std::size_t megabytes, int threads = 1);
  void clear(int threads = 1);
  void new_search() { generation_ = std::uint8_t(generation_ + GenerationStep); }

  Probe probe(Key key) const;
  void store(const Slot& slot, Key key, Move move, Value value, Value eval, int depth, Bound bound,
             bool pv);
  void prefetch(Key key) const;
  int permille_used() const;
  std::size_t megabytes() const { return megabytes_; }

 private:
  static constexpr int GenerationStep = 8;
  static constexpr int GenerationMask = 0xF8;

  struct Deleter {
    void operator()(Cluster* clusters) const;
  };

  bool allocate(std::size_t megabytes);

  static std::uint16_t check_of(Key key, std::uint64_t data) {
    return std::uint16_t(key ^ data ^ (data >> 16) ^ (data >> 32) ^ (data >> 48));
  }
  int age(std::uint64_t data) const {
    return ((int(generation_) - int(data >> 56)) & GenerationMask) / GenerationStep;
  }
  Cluster* cluster(Key key) const {
#ifdef _MSC_VER
    return clusters_.get() + __umulh(key, clusterCount_);
#else
    __extension__ using Wide = unsigned __int128;
    return clusters_.get() + std::size_t((Wide(key) * clusterCount_) >> 64);
#endif
  }

  std::unique_ptr<Cluster[], Deleter> clusters_;
  std::size_t clusterCount_ = 0;
  std::size_t megabytes_ = 0;
  std::uint8_t generation_ = 0;
};

inline void TranspositionTable::prefetch(Key key) const {
#ifdef _MSC_VER
  _mm_prefetch(reinterpret_cast<const char*>(cluster(key)), _MM_HINT_T0);
#else
  __builtin_prefetch(cluster(key));
#endif
}

}  // namespace ruby
