#include "engine/transposition_table.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <thread>
#include <vector>

namespace ruby {

namespace {

constexpr std::align_val_t TableAlignment{4096};

std::uint64_t pack(Move move, Value value, Value eval, int depth, int flags) {
  return std::uint64_t(move.raw()) | std::uint64_t(std::uint16_t(value)) << 16 |
         std::uint64_t(std::uint16_t(eval)) << 32 | std::uint64_t(std::uint8_t(depth)) << 48 |
         std::uint64_t(std::uint8_t(flags)) << 56;
}

int stored_depth(std::uint64_t data) { return int((data >> 48) & 0xFF); }

}  // namespace

void TranspositionTable::Deleter::operator()(Cluster* clusters) const {
  ::operator delete[](clusters, TableAlignment);
}

TranspositionTable::TranspositionTable(std::size_t megabytes) { resize(megabytes); }

bool TranspositionTable::allocate(std::size_t megabytes) {
  const std::size_t count = megabytes * 1024 * 1024 / sizeof(Cluster);
  void* memory = ::operator new[](count * sizeof(Cluster), TableAlignment, std::nothrow);
  if (!memory) return false;
  clusters_.reset(static_cast<Cluster*>(memory));
  clusterCount_ = count;
  megabytes_ = megabytes;
  return true;
}

bool TranspositionTable::resize(std::size_t megabytes, int threads) {
  const std::size_t wanted = std::max<std::size_t>(1, megabytes);
  const std::size_t previous = megabytes_;
  if (wanted == previous) return true;

  clusters_.reset();
  const bool resized = allocate(wanted);
  if (!resized && !(previous && allocate(previous)) && !allocate(1)) throw std::bad_alloc();
  clear(threads);
  return resized;
}

void TranspositionTable::clear(int threads) {
  generation_ = 0;
  const std::size_t workers = std::size_t(std::max(1, threads));
  const auto wipe = [this, workers](std::size_t index) {
    const std::size_t begin = clusterCount_ * index / workers;
    const std::size_t end = clusterCount_ * (index + 1) / workers;
    std::memset(static_cast<void*>(clusters_.get() + begin), 0, (end - begin) * sizeof(Cluster));
  };
  std::vector<std::thread> pool;
  for (std::size_t i = 1; i < workers; ++i) pool.emplace_back(wipe, i);
  wipe(0);
  for (std::thread& thread : pool) thread.join();
}

TranspositionTable::Probe TranspositionTable::probe(Key key) const {
  Cluster* const c = cluster(key);
  int victim = 0;
  int victimWorth = std::numeric_limits<int>::max();
  for (int i = 0; i < EntriesPerCluster; ++i) {
    const std::uint64_t data = c->data[i].load(std::memory_order_relaxed);
    const std::uint16_t check = c->check[i].load(std::memory_order_relaxed);
    if (data && check == check_of(key, data)) {
      const int flags = int(data >> 56);
      return {true,
              {Move(std::uint16_t(data)), Value(std::int16_t(data >> 16)),
               Value(std::int16_t(data >> 32)), stored_depth(data) - DepthOffset, Bound(flags & 3),
               (flags & 4) != 0},
              {c, i}};
    }
    const int worth = data ? stored_depth(data) - 8 * age(data) : -10000;
    if (worth < victimWorth) {
      victimWorth = worth;
      victim = i;
    }
  }
  return {false, {}, {c, victim}};
}

void TranspositionTable::store(const Slot& slot, Key key, Move move, Value value, Value eval,
                               int depth, Bound bound, bool pv) {
  const std::uint64_t old = slot.cluster->data[slot.index].load(std::memory_order_relaxed);
  const bool same =
      old && slot.cluster->check[slot.index].load(std::memory_order_relaxed) == check_of(key, old);
  if (same) {
    if (!move) move = Move(std::uint16_t(old));
    if (bound != Bound::Exact && depth + DepthOffset + 2 * pv + 4 <= stored_depth(old) && !age(old))
      return;
  }
  const int flags = generation_ | (pv ? 4 : 0) | int(bound);
  const std::uint64_t data = pack(move, value, eval, depth + DepthOffset, flags);
  slot.cluster->data[slot.index].store(data, std::memory_order_relaxed);
  slot.cluster->check[slot.index].store(check_of(key, data), std::memory_order_relaxed);
}

int TranspositionTable::permille_used() const {
  constexpr std::size_t Sample = 1000;
  int used = 0;
  const std::size_t clusters = std::min(clusterCount_, Sample);
  for (std::size_t i = 0; i < clusters; ++i)
    for (const auto& word : clusters_[i].data) {
      const std::uint64_t data = word.load(std::memory_order_relaxed);
      used += data && age(data) == 0;
    }
  return int(used * 1000 / std::max<std::size_t>(1, clusters * EntriesPerCluster));
}

}  // namespace ruby
