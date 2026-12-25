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
  std::vector<Board> line;
  int rating = 0;
  int opponent = 0;
};

struct Reply {
  Move move;
  double probability = 0;
};

struct Judgement {
  std::vector<Reply> replies;
  double win = 0;
  double draw = 0;
  double loss = 0;
};

class Network {
 public:
  Network(const std::filesystem::path& file, int threads, std::optional<int> graphicsCard = std::nullopt);

  static std::optional<int> graphics_card(bool shared);

  std::vector<Judgement> judge(std::span<const Question> questions);

 private:
  void encode(const Question& question, std::span<float> input) const;
  void run(std::span<const Question> questions, std::vector<Judgement>& judgements);

  Checkpoint checkpoint_;
  Ort::Env environment_{ORT_LOGGING_LEVEL_ERROR, "maia"};
  Ort::Session session_{nullptr};
  bool fixedBatch_;
  std::vector<float> input_;
};

}
