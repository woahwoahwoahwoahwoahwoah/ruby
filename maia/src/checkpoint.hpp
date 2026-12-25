#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace maia {

struct Tensor {
  std::vector<std::int64_t> shape;
  std::span<const float> values;
};

class Checkpoint {
 public:
  explicit Checkpoint(const std::filesystem::path& file);
  ~Checkpoint();
  Checkpoint(const Checkpoint&) = delete;
  Checkpoint& operator=(const Checkpoint&) = delete;

  bool has(const std::string& name) const { return tensors_.contains(name); }
  const Tensor& operator[](const std::string& name) const;

 private:
  using Bytes = std::span<const std::byte>;

  Bytes map(const std::filesystem::path& file);

  void* view_ = nullptr;
  std::map<std::string, Tensor> tensors_;
};

}
