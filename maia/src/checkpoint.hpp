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

// A model file as PyTorch saves it and the Maia-3 authors publish it: a ZIP archive with one raw
// file per tensor and a pickled table of contents. The file is mapped into memory and the tensors
// point into it, so nothing is copied. Only the few pickle instructions such a table needs are
// understood; code in a file is never run.
class Checkpoint {
 public:
  // Throws std::runtime_error when the file is missing, damaged or of another kind.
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

}  // namespace maia
