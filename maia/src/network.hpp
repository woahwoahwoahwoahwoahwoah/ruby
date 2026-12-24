#pragma once

#include <onnxruntime_cxx_api.h>

#include <filesystem>
#include <optional>
#include <span>
#include <vector>

#include "board.hpp"
#include "checkpoint.hpp"

namespace maia {

struct Question {
  std::vector<Board> line;  // The position in question comes last, after the ones that led to it.
  int rating = 0;           // Of the side to move.
  int opponent = 0;
};

struct Reply {
  Move move;
  double probability = 0;
};

// What players with these ratings are likely to do, and how their game is likely to end for the side
// to move.
struct Judgement {
  std::vector<Reply> replies;  // All legal moves, likeliest first.
  double win = 0;
  double draw = 0;
  double loss = 0;
};

// The Maia-3 network. ONNX Runtime calculates it; the network is put together here from the weights in
// the published file, whose tensors also tell how large each part is.
class Network {
 public:
  // Calculates on the processor unless a graphics card is named. Throws std::exception when the model or
  // the card cannot be used.
  Network(const std::filesystem::path& file, int threads, std::optional<int> graphicsCard = std::nullopt);

  // The most capable graphics card. One that shares the processor's memory is no faster than the
  // processor and only counts on request.
  static std::optional<int> graphics_card(bool shared);

  std::vector<Judgement> judge(std::span<const Question> questions);

 private:
  void encode(const Question& question, std::span<float> input) const;
  void run(std::span<const Question> questions, std::vector<Judgement>& judgements);

  Checkpoint checkpoint_;
  Ort::Env environment_{ORT_LOGGING_LEVEL_ERROR, "maia"};
  Ort::Session session_{nullptr};
  bool fixedBatch_;  // Graphics cards are fast only when the number of positions never changes.
  std::vector<float> input_;
};

}  // namespace maia
