#include "neural/network.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace ruby {

// Defined in a source file the build generates from the configured network.
extern const unsigned char EmbeddedNetwork[];
extern const std::size_t EmbeddedNetworkSize;

namespace {

constexpr char Magic[8] = {'R', 'U', 'B', 'Y', 'N', 'N', 'U', 'E'};
constexpr std::uint32_t FormatVersion = 1;

std::uint64_t checksum(std::span<const unsigned char> bytes) {
  std::uint64_t hash = 0xCBF29CE484222325ULL;
  for (unsigned char byte : bytes) hash = (hash ^ byte) * 0x100000001B3ULL;
  return hash;
}

class Reader {
 public:
  explicit Reader(std::span<const unsigned char> bytes) : bytes_(bytes) {}

  bool read(void* target, std::size_t size) {
    if (size > bytes_.size()) return failed_ = true, false;
    std::memcpy(target, bytes_.data(), size);
    bytes_ = bytes_.subspan(size);
    return true;
  }
  template <typename T>
  T value() {
    T result{};
    read(&result, sizeof(T));
    return result;
  }
  std::size_t left() const { return bytes_.size(); }
  bool failed() const { return failed_; }

 private:
  std::span<const unsigned char> bytes_;
  bool failed_ = false;
};

class Writer {
 public:
  void write(const void* source, std::size_t size) {
    const std::size_t end = bytes_.size();
    bytes_.resize(end + size);
    std::memcpy(bytes_.data() + end, source, size);
  }
  template <typename T>
  void value(T v) {
    write(&v, sizeof(T));
  }
  const std::vector<unsigned char>& bytes() const { return bytes_; }

 private:
  std::vector<unsigned char> bytes_;
};

}  // namespace

Network::Network(const Shape& shape)
    : shape_(shape),
      inputWeights_(offset(shape.kingBuckets * InputsPerBucket)),
      inputBias_(offset(1)),
      outputWeights_(offset(2 * OutputBuckets)) {}

std::shared_ptr<const Network> Network::parse(std::span<const unsigned char> bytes, std::string& error) {
  const auto reject = [&error](const char* reason) {
    error = reason;
    return nullptr;
  };
  char magic[sizeof(Magic)];
  if (bytes.size() < sizeof(Magic) + sizeof(std::uint64_t)) return reject("file is too short");
  const auto body = bytes.first(bytes.size() - sizeof(std::uint64_t));
  Reader in(body);
  in.read(magic, sizeof(magic));
  if (std::memcmp(magic, Magic, sizeof(Magic)) != 0) return reject("not a Ruby network file");
  if (in.value<std::uint32_t>() != FormatVersion) return reject("unsupported network version");

  Shape shape;
  shape.hidden = in.value<std::int32_t>();
  shape.kingBuckets = in.value<std::int32_t>();
  const auto outputBuckets = in.value<std::int32_t>();
  shape.scale = in.value<std::int32_t>();
  const auto correction = in.value<std::int32_t>();
  in.read(shape.bucketMap.data(), shape.bucketMap.size());
  const auto textLength = in.value<std::uint32_t>();
  if (in.failed() || shape.hidden < HiddenStep || shape.hidden > MaxHidden ||
      shape.hidden % HiddenStep || shape.kingBuckets < 1 || shape.kingBuckets > 32 ||
      outputBuckets != OutputBuckets || shape.scale < 1 || shape.scale > 10000 ||
      (correction != 0 && correction != 1) ||
      *std::max_element(shape.bucketMap.begin(), shape.bucketMap.end()) >= shape.kingBuckets ||
      textLength > in.left())
    return reject("unsupported network shape");
  shape.correction = correction != 0;
  shape.description.resize(textLength);
  in.read(shape.description.data(), textLength);

  auto network = std::make_shared<Network>(shape);
  const auto fill = [&in](AlignedArray<std::int16_t>& values) {
    return in.read(values.data(), values.size() * sizeof(std::int16_t));
  };
  if (!fill(network->inputWeights_) || !fill(network->inputBias_) || !fill(network->outputWeights_) ||
      !in.read(network->outputBias_.data(), sizeof(network->outputBias_)) || in.left())
    return reject("file size does not match the network shape");

  std::uint64_t expected;
  std::memcpy(&expected, bytes.data() + body.size(), sizeof(expected));
  if (checksum(body) != expected) return reject("checksum mismatch");
  return network;
}

std::shared_ptr<const Network> Network::load(const std::string& path, std::string& error) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    error = "cannot open " + path;
    return nullptr;
  }
  const std::vector<char> content{std::istreambuf_iterator<char>(file), {}};
  return parse({reinterpret_cast<const unsigned char*>(content.data()), content.size()}, error);
}

std::shared_ptr<const Network> Network::embedded() {
  static const std::shared_ptr<const Network> network = [] {
    std::string error;
    return EmbeddedNetworkSize ? parse({EmbeddedNetwork, EmbeddedNetworkSize}, error) : nullptr;
  }();
  return network;
}

bool Network::save(const std::string& path) const {
  Writer out;
  out.write(Magic, sizeof(Magic));
  out.value(FormatVersion);
  out.value(std::int32_t(shape_.hidden));
  out.value(std::int32_t(shape_.kingBuckets));
  out.value(std::int32_t(OutputBuckets));
  out.value(std::int32_t(shape_.scale));
  out.value(std::int32_t(shape_.correction));
  out.write(shape_.bucketMap.data(), shape_.bucketMap.size());
  out.value(std::uint32_t(shape_.description.size()));
  out.write(shape_.description.data(), shape_.description.size());
  for (const auto* values : {&inputWeights_, &inputBias_, &outputWeights_})
    out.write(values->data(), values->size() * sizeof(std::int16_t));
  out.write(outputBias_.data(), sizeof(outputBias_));
  const std::uint64_t sum = checksum(out.bytes());
  out.value(sum);

  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file.write(reinterpret_cast<const char*>(out.bytes().data()), std::streamsize(out.bytes().size()));
  return bool(file.flush());
}

}  // namespace ruby
