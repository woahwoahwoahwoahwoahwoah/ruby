#include "network.hpp"

#include <dml_provider_factory.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numeric>
#include <string>

namespace maia {

namespace {

constexpr std::int64_t Positions = 8;  // How many positions of a game the network sees.
constexpr std::int64_t PieceKinds = 12;
constexpr std::int64_t RatingWidth = 128;
constexpr std::int64_t InputWidth = Positions * PieceKinds + 2 * RatingWidth;
constexpr std::int64_t Batch = 8;  // Positions calculated at once, which is what graphics cards need.
constexpr float HighestRating = 5000;
constexpr std::string_view Promotions = "qrbn";

class Builder {
 public:
  Builder(const Checkpoint& checkpoint, std::int64_t batch) : checkpoint_(checkpoint), batch_(batch) {}

  Ort::Model build();

 private:
  using Shape = std::vector<std::int64_t>;

  std::string add(const char* operation, const std::vector<std::string>& inputs,
                  std::vector<Ort::OpAttr> attributes = {});
  void add_output(const std::string& value, const char* name, std::int64_t width);
  std::string weight(const std::string& name);
  template <typename T>
  std::string constant(const std::vector<T>& values, const Shape& shape);

  std::string reshape(const std::string& x, const Shape& shape);
  std::string transpose(const std::string& x, const Shape& order);
  std::string scale(const std::string& x, double factor);
  std::string linear(const std::string& x, const std::string& name);
  std::string layer_norm(const std::string& x, const std::string& name);
  std::string rms_norm(const std::string& x, const std::string& name);
  std::string mean_of_squares(const std::string& x);
  std::string attention_bias(const std::string& x, const std::string& layer, std::int64_t heads);
  std::string attention(const std::string& x, const std::string& layer);

  static Ort::OpAttr number(const char* name, std::int64_t value) { return {name, &value, 1, ORT_OP_ATTR_INT}; }
  static Ort::OpAttr number(const char* name, float value) { return {name, &value, 1, ORT_OP_ATTR_FLOAT}; }

  const Checkpoint& checkpoint_;
  std::int64_t batch_;
  std::int64_t width_ = 0;
  std::int64_t biasWidth_ = 0;
  std::string biasWeights_;
  Ort::Graph graph_;
  std::vector<Ort::ValueInfo> outputs_;
  int count_ = 0;
};

std::string Builder::add(const char* operation, const std::vector<std::string>& inputs,
                         std::vector<Ort::OpAttr> attributes) {
  const std::string result = "value" + std::to_string(++count_);
  Ort::Node node(operation, "", result, inputs, {result}, attributes);
  graph_.AddNode(node);
  return result;
}

void Builder::add_output(const std::string& value, const char* name, std::int64_t width) {
  Ort::Node node("Identity", "", name, {value}, {name});
  graph_.AddNode(node);
  const std::vector<std::string> symbols{"batch", ""};
  const Ort::TensorTypeAndShapeInfo info(ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, {batch_, width}, &symbols);
  outputs_.emplace_back(name, Ort::TypeInfo::CreateTensorInfo(info.GetConst()).GetConst());
}

// The runtime reads the weights where they are. It wants its own copy only of very small ones.
std::string Builder::weight(const std::string& name) {
  constexpr std::size_t SmallestShared = 32;
  const Tensor& tensor = checkpoint_[name];
  if (tensor.values.size() < SmallestShared)
    return constant(std::vector<float>(tensor.values.begin(), tensor.values.end()), tensor.shape);
  const auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  Ort::Value value = Ort::Value::CreateTensor<float>(memory, const_cast<float*>(tensor.values.data()),
                                                     tensor.values.size(), tensor.shape.data(), tensor.shape.size());
  graph_.AddInitializer(name, value, true);
  return name;
}

template <typename T>
std::string Builder::constant(const std::vector<T>& values, const Shape& shape) {
  const std::string name = "constant" + std::to_string(++count_);
  Ort::Value value =
      Ort::Value::CreateTensor<T>(Ort::AllocatorWithDefaultOptions(), shape.data(), shape.size());
  std::copy(values.begin(), values.end(), value.GetTensorMutableData<T>());
  graph_.AddInitializer(name, value, false);
  return name;
}

std::string Builder::reshape(const std::string& x, const Shape& shape) {
  return add("Reshape", {x, constant(shape, {std::int64_t(shape.size())})});
}

std::string Builder::transpose(const std::string& x, const Shape& order) {
  std::vector<Ort::OpAttr> attributes;
  attributes.emplace_back("perm", order.data(), int(order.size()), ORT_OP_ATTR_INTS);
  return add("Transpose", {x}, std::move(attributes));
}

std::string Builder::scale(const std::string& x, double factor) {
  return add("Mul", {x, constant<float>({float(factor)}, {})});
}

// PyTorch keeps the weights of a linear layer with one row per output, hence the transposition.
std::string Builder::linear(const std::string& x, const std::string& name) {
  std::vector<std::string> inputs{x, weight(name + ".weight")};
  if (checkpoint_.has(name + ".bias")) inputs.push_back(weight(name + ".bias"));
  std::vector<Ort::OpAttr> attributes;
  attributes.push_back(number("transB", std::int64_t(1)));
  return add("Gemm", inputs, std::move(attributes));
}

std::string Builder::layer_norm(const std::string& x, const std::string& name) {
  std::vector<Ort::OpAttr> attributes;
  attributes.push_back(number("epsilon", 1e-5f));
  return add("LayerNormalization", {x, weight(name + ".weight"), weight(name + ".bias")}, std::move(attributes));
}

std::string Builder::rms_norm(const std::string& x, const std::string& name) {
  std::vector<Ort::OpAttr> attributes;
  attributes.push_back(number("epsilon", std::numeric_limits<float>::epsilon()));
  return add("SimplifiedLayerNormalization", {x, weight(name + ".weight")}, std::move(attributes));
}

std::string Builder::mean_of_squares(const std::string& x) {
  std::vector<Ort::OpAttr> attributes;
  attributes.push_back(number("keepdims", std::int64_t(0)));
  return add("ReduceMean", {reshape(x, {-1, 64, width_}), constant<std::int64_t>({1}, {1})}, std::move(attributes));
}

// The geometric attention bias: how much each square should look at each other one in this position.
std::string Builder::attention_bias(const std::string& x, const std::string& layer, std::int64_t heads) {
  std::string y;
  if (checkpoint_.has(layer + "sm1.weight")) {
    const std::int64_t perSquare = checkpoint_[layer + "sm1.weight"].shape[0];
    y = reshape(linear(x, layer + "sm1"), {-1, 64 * perSquare});
  } else {
    y = mean_of_squares(x);
  }
  y = layer_norm(add("Gelu", {linear(y, layer + "sm2")}), layer + "ln1");
  y = layer_norm(add("Gelu", {linear(y, layer + "sm3")}), layer + "ln2");
  std::vector<Ort::OpAttr> attributes;
  attributes.push_back(number("transB", std::int64_t(1)));
  y = add("Gemm", {reshape(y, {-1, biasWidth_}), biasWeights_}, std::move(attributes));
  return reshape(y, {-1, heads, 64, 64});
}

std::string Builder::attention(const std::string& x, const std::string& layer) {
  const std::int64_t heads = checkpoint_[layer + "sm3.weight"].shape[0] / biasWidth_;
  const std::int64_t headWidth = width_ / heads;
  std::vector<Ort::OpAttr> attributes;
  attributes.push_back(number("transB", std::int64_t(1)));
  const std::string all =
      transpose(reshape(add("Gemm", {x, weight(layer + "mha.in_proj_weight")}, std::move(attributes)),
                        {-1, 64, 3, heads, headWidth}),
                {2, 0, 3, 1, 4});
  const auto pick = [&](std::int64_t index) { return add("Gather", {all, constant<std::int64_t>({index}, {})}); };

  const std::string query = scale(pick(0), 1 / std::sqrt(double(headWidth)));
  const std::string scores = add("MatMul", {query, transpose(pick(1), {0, 1, 3, 2})});
  const std::string weights = add("Softmax", {add("Add", {scores, attention_bias(x, layer, heads)})});
  const std::string mixed = transpose(add("MatMul", {weights, pick(2)}), {0, 2, 1, 3});
  return linear(reshape(mixed, {-1, width_}), layer + "mha.out_proj");
}

Ort::Model Builder::build() {
  // The published files still use the bias module's former name.
  biasWeights_ = weight(checkpoint_.has("gab_shared_weight") ? "gab_shared_weight" : "smolgen_shared_weight");
  biasWidth_ = checkpoint_[biasWeights_].shape.back();
  width_ = checkpoint_["token_projection.weight"].shape.front();
  const std::int64_t headWidth = checkpoint_["proj_sq_from.weight"].shape.front();

  // One row per square throughout; only the parts that look at a whole board take the rows together.
  std::string x = linear(reshape("input", {-1, InputWidth}), "token_projection");
  for (int i = 0;; ++i) {
    const std::string layer = "transformer.layers." + std::to_string(i) + ".";
    if (!checkpoint_.has(layer + "linear1.weight")) break;
    x = rms_norm(add("Add", {x, attention(x, layer + "self_attn.")}), layer + "norm1");
    const std::string y = linear(add("Gelu", {linear(x, layer + "linear1")}), layer + "linear2");
    x = rms_norm(add("Add", {x, y}), layer + "norm2");
  }
  x = layer_norm(x, "transformer.norm");

  const std::string from = reshape(linear(x, "proj_sq_from"), {-1, 64, headWidth});
  const std::string to = reshape(linear(x, "proj_sq_to"), {-1, 64, headWidth});
  const std::string scores = add("MatMul", {from, transpose(to, {0, 2, 1})});
  add_output(reshape(scale(scores, 1 / std::sqrt(double(headWidth))), {-1, 64 * 64}), "moves", 64 * 64);

  const auto index = [&](std::int64_t value) { return constant<std::int64_t>({value}, {1}); };
  const std::string lastRank = add("Slice", {to, index(56), index(64), index(1)});
  const std::string promotions = linear(reshape(lastRank, {-1, headWidth}), "promo_bias_proj");
  add_output(reshape(scale(promotions, std::sqrt(double(headWidth))), {-1, 8 * 4}), "promotions", 8 * 4);

  const std::string whole = layer_norm(mean_of_squares(x), "last_ln");
  add_output(add("Softmax", {linear(add("Relu", {linear(whole, "fc_value_hid")}), "fc_value")}), "result", 3);

  const std::vector<std::string> symbols{"batch", "", ""};
  const Ort::TensorTypeAndShapeInfo info(ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, {batch_, 64, InputWidth}, &symbols);
  std::vector<Ort::ValueInfo> inputs;
  inputs.emplace_back("input", Ort::TypeInfo::CreateTensorInfo(info.GetConst()).GetConst());
  graph_.SetInputs(inputs);
  graph_.SetOutputs(outputs_);

  // The other two sets hold operations of the runtime itself, which its optimizer puts in.
  Ort::Model model({{"", 20}, {"com.microsoft", 1}, {"com.microsoft.dml", 1}});
  model.AddGraph(graph_);
  return model;
}

}  // namespace

std::optional<int> Network::graphics_card(bool shared) {
  constexpr std::size_t OwnMemory = std::size_t(1) << 30;
  Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return std::nullopt;
  std::optional<int> best;
  std::size_t memory = 0;
  Microsoft::WRL::ComPtr<IDXGIAdapter1> card;
  for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, card.ReleaseAndGetAddressOf())); ++i) {
    DXGI_ADAPTER_DESC1 description{};
    if (FAILED(card->GetDesc1(&description)) || description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
    if (!shared && description.DedicatedVideoMemory < OwnMemory) continue;
    if (best && description.DedicatedVideoMemory <= memory) continue;
    best = int(i);
    memory = description.DedicatedVideoMemory;
  }
  return best;
}

Network::Network(const std::filesystem::path& file, int threads, std::optional<int> graphicsCard)
    : checkpoint_(file), fixedBatch_(graphicsCard.has_value()) {
  Ort::SessionOptions options;
  options.SetIntraOpNumThreads(threads);
  if (graphicsCard) {
    options.DisableMemPattern();
    options.SetExecutionMode(ORT_SEQUENTIAL);
    Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(options, *graphicsCard));
  }
  const Ort::Model model = Builder(checkpoint_, fixedBatch_ ? Batch : -1).build();
  session_ = Ort::Session(environment_, model, options);
}

// Every position is shown from the side to move: its own pieces first and its first rank at the bottom.
// When the game is shorter than what the network sees, the earliest position is repeated.
void Network::encode(const Question& question, std::span<float> input) const {
  const auto row = [&](int square) { return input.subspan(std::size_t(square * InputWidth), InputWidth); };
  const std::int64_t known = std::int64_t(question.line.size());
  for (std::int64_t slot = 0; slot < Positions; ++slot) {
    const Board& board = question.line[std::size_t(std::max<std::int64_t>(known - Positions + slot, 0))];
    for (int square = 0; square < 64; ++square) {
      const int piece = board.piece_on(square);
      if (!piece) continue;
      const bool own = (piece > 0) == board.white_to_move();
      const int seen = board.white_to_move() ? square : square ^ 56;
      row(seen)[std::size_t(slot * PieceKinds + std::abs(piece) - 1 + (own ? 0 : 6))] = 1;
    }
  }

  const auto& high = checkpoint_["elo_embedding_low.weight"].values;
  const auto& low = checkpoint_["elo_embedding_high.weight"].values;
  std::size_t column = Positions * PieceKinds;
  for (const int rating : {question.rating, question.opponent}) {
    const float share = std::clamp(float(rating), 0.0f, HighestRating) / HighestRating;
    for (std::size_t i = 0; i < std::size_t(RatingWidth); ++i, ++column) {
      const float value = share * high[i] + (1 - share) * low[i];
      for (int square = 0; square < 64; ++square) row(square)[column] = value;
    }
  }
}

std::vector<Judgement> Network::judge(std::span<const Question> questions) {
  std::vector<Judgement> judgements;
  judgements.reserve(questions.size());
  for (std::size_t i = 0; i < questions.size(); i += Batch)
    run(questions.subspan(i, std::min<std::size_t>(Batch, questions.size() - i)), judgements);
  return judgements;
}

void Network::run(std::span<const Question> questions, std::vector<Judgement>& judgements) {
  constexpr std::size_t Size = 64 * InputWidth;
  const std::size_t rows = fixedBatch_ ? Batch : questions.size();
  input_.assign(rows * Size, 0);
  for (std::size_t i = 0; i < questions.size(); ++i)
    encode(questions[i], std::span(input_).subspan(i * Size, Size));

  const std::array<std::int64_t, 3> shape{std::int64_t(rows), 64, InputWidth};
  const auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  const Ort::Value input =
      Ort::Value::CreateTensor<float>(memory, input_.data(), input_.size(), shape.data(), shape.size());
  constexpr std::array InputNames{"input"};
  constexpr std::array OutputNames{"moves", "promotions", "result"};
  const std::vector<Ort::Value> outputs = session_.Run(Ort::RunOptions{nullptr}, InputNames.data(), &input, 1,
                                                       OutputNames.data(), OutputNames.size());

  for (std::size_t i = 0; i < questions.size(); ++i) {
    const float* scores = outputs[0].GetTensorData<float>() + i * 64 * 64;
    const float* promotions = outputs[1].GetTensorData<float>() + i * 8 * 4;
    const float* result = outputs[2].GetTensorData<float>() + i * 3;
    const Board& board = questions[i].line.back();
    const int flip = board.white_to_move() ? 0 : 56;

    Judgement judgement{.win = result[2], .draw = result[1], .loss = result[0]};
    double highest = -std::numeric_limits<double>::infinity();
    for (const Move& move : board.legal_moves()) {
      double score = scores[(move.from ^ flip) * 64 + (move.to ^ flip)];
      if (move.promotion)
        score += promotions[(move.to & 7) * 4 + int(Promotions.find(move.promotion))];
      highest = std::max(highest, score);
      judgement.replies.push_back({move, score});
    }
    double sum = 0;
    for (Reply& reply : judgement.replies) sum += reply.probability = std::exp(reply.probability - highest);
    for (Reply& reply : judgement.replies) reply.probability /= sum;
    std::stable_sort(judgement.replies.begin(), judgement.replies.end(),
                     [](const Reply& a, const Reply& b) { return a.probability > b.probability; });
    judgements.push_back(std::move(judgement));
  }
}

}  // namespace maia
