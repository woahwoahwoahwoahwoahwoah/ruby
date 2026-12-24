#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "endgame/endgame.hpp"
#include "engine/evaluation.hpp"
#include "neural/network.hpp"
#include "training_data.hpp"

using namespace ruby;

namespace {

constexpr int Lanes = 16;
constexpr float InputLimit = 1.98f;
constexpr float OutputLimit = 127.0f / Network::OutputQuant;

struct Options {
  std::vector<std::string> data;
  std::string output = "network.nnue";
  std::string initial;
  std::string description;
  int hidden = 128;
  int kingBuckets = 1;
  bool correction = false;
  int epochs = 4;
  int batch = 8192;
  int threads = 2;
  std::uint64_t limit = 20'000'000;
  double rate = 0.001;
  double finalRate = 0.00005;
  double resultShare = 0.3;
  double scale = 0;
  double decay = 0.3;
  int maxScore = 3000;
  unsigned seed = 1;
};

using Values = std::vector<float>;

// All trainable values in one array: input rows, input bias, output rows, output bias. Positions
// labelled by tiny searches also get an offset and a stretch per output bucket. These absorb the
// optimism of such searches and are not part of the exported network.
struct Layout {
  int hidden;
  int inputs;
  std::size_t input_row(int feature) const { return std::size_t(feature) * std::size_t(hidden); }
  std::size_t input_bias() const { return input_row(inputs); }
  std::size_t output_row(int bucket) const {
    return input_bias() + std::size_t(hidden) + std::size_t(bucket) * 2 * std::size_t(hidden);
  }
  std::size_t output_bias() const { return output_row(Network::OutputBuckets); }
  std::size_t shallow_offset() const { return output_bias() + Network::OutputBuckets; }
  std::size_t shallow_stretch() const { return shallow_offset() + Network::OutputBuckets; }
  std::size_t size() const { return shallow_stretch() + Network::OutputBuckets; }
};

struct Example {
  int count = 0;
  int bucket = 0;
  bool shallow = false;
  std::int16_t features[2][32];
  float base = 0;
  float target = 0;
};

float sigmoid(float x) { return 1.0f / (1.0f + std::exp(-x)); }

void add_row(float* target, const float* row, int size) {
  for (int i = 0; i < size; ++i) target[i] += row[i];
}

void add_scaled(float* target, const float* row, float factor, int size) {
  for (int i = 0; i < size; ++i) target[i] += factor * row[i];
}

float dot(const float* a, const float* b, int size) {
  float lanes[Lanes] = {};
  for (int i = 0; i < size; i += Lanes)
    for (int j = 0; j < Lanes; ++j) lanes[j] += a[i + j] * b[i + j];
  return std::accumulate(lanes, lanes + Lanes, 0.0f);
}

// Working memory of one training thread.
struct Scratch {
  explicit Scratch(const Layout& layout)
      : gradient(layout.size()), touched(std::size_t(layout.inputs)),
        sums(2 * std::size_t(layout.hidden)), active(sums.size()), back(sums.size()) {}
  Values gradient;
  std::vector<char> touched;
  Values sums;
  Values active;
  Values back;
  double loss = 0;
};

class Trainer {
 public:
  explicit Trainer(Options options)
      : options_(std::move(options)),
        network_(make_shape(options_)),
        layout_{options_.hidden, options_.kingBuckets * Network::InputsPerBucket},
        values_(layout_.size()),
        first_(layout_.size()),
        second_(layout_.size()) {
    std::mt19937 random(options_.seed);
    std::uniform_real_distribution<float> input(-0.06f, 0.06f);
    const float reach = 1.0f / std::sqrt(float(2 * options_.hidden));
    std::uniform_real_distribution<float> output(-reach, reach);
    for (std::size_t i = 0; i < layout_.input_bias(); ++i) values_[i] = input(random);
    for (std::size_t i = layout_.input_bias(); i < layout_.output_row(0); ++i) values_[i] = 0.1f;
    for (std::size_t i = layout_.output_row(0); i < layout_.output_bias(); ++i) values_[i] = output(random);
    for (int i = 0; i < options_.threads; ++i) scratch_.emplace_back(layout_);
  }

  // Continues from an existing network of the same shape.
  bool resume() {
    std::string error;
    const auto start = Network::load(options_.initial, error);
    if (!start || start->hidden() != options_.hidden || start->shape().kingBuckets != options_.kingBuckets ||
        start->shape().correction != options_.correction) {
      std::fprintf(stderr, "cannot continue from %s: %s\n", options_.initial.c_str(),
                   start ? "different shape" : error.c_str());
      return false;
    }
    const std::size_t hidden = std::size_t(options_.hidden);
    const auto copy = [this](std::size_t offset, const std::int16_t* from, std::size_t count, int quant) {
      for (std::size_t i = 0; i < count; ++i) values_[offset + i] = float(from[i]) / float(quant);
    };
    copy(0, start->input_weights(0), layout_.input_bias(), Network::InputQuant);
    copy(layout_.input_bias(), start->input_bias(), hidden, Network::InputQuant);
    copy(layout_.output_row(0), start->output_weights(0), Network::OutputBuckets * 2 * hidden,
         Network::OutputQuant);
    for (int i = 0; i < Network::OutputBuckets; ++i)
      values_[layout_.output_bias() + std::size_t(i)] =
          float(start->output_bias(i)) / float(Network::InputQuant * Network::OutputQuant);
    if (options_.scale <= 0) scale_ = start->shape().scale;
    return true;
  }

  bool load() {
    std::uint64_t total = 0;
    for (const std::string& path : options_.data) total += record_count(path);
    const std::uint64_t stride = std::max<std::uint64_t>(1, (total + options_.limit - 1) / options_.limit);
    records_.reserve(std::size_t(total / stride + 1));
    for (const std::string& path : options_.data) {
      std::FILE* file = std::fopen(path.c_str(), "rb");
      if (!file) {
        std::fprintf(stderr, "cannot open %s\n", path.c_str());
        return false;
      }
      std::vector<TrainingRecord> buffer(1 << 14);
      std::uint64_t index = 0;
      for (std::size_t count;
           (count = std::fread(buffer.data(), sizeof(TrainingRecord), buffer.size(), file)) > 0;)
        for (std::size_t i = 0; i < count; ++i, ++index)
          if (index % stride == 0 && std::abs(buffer[i].score) <= options_.maxScore)
            records_.push_back(buffer[i]);
      std::fclose(file);
    }
    if (options_.correction) add_handcrafted();
    // Records of one game are adjacent, so the held-out part is a contiguous block of games.
    heldOut_ = std::min<std::size_t>(records_.size() / 20, 200000);
    if (records_.size() < 100000) {
      std::fprintf(stderr, "too little data: %zu positions\n", records_.size());
      return false;
    }
    if (options_.scale > 0) scale_ = options_.scale;
    else if (options_.initial.empty()) fit_scale();
    return true;
  }

  void run() {
    const std::size_t training = records_.size() - heldOut_;
    std::printf("%zu training and %zu held-out positions, %d hidden units, %d king buckets, scale %.1f\n",
                training, heldOut_, options_.hidden, options_.kingBuckets, scale_);
    std::fflush(stdout);
    std::mt19937 random(options_.seed);
    double best = 1e9;
    for (int epoch = 0; epoch < options_.epochs; ++epoch) {
      const auto began = std::chrono::steady_clock::now();
      std::shuffle(records_.begin(), records_.begin() + std::ptrdiff_t(training), random);
      const double progress = double(epoch) / std::max(1, options_.epochs - 1);
      const double rate = options_.rate * std::pow(options_.finalRate / options_.rate, progress);
      double loss = 0;
      std::size_t seen = 0;
      const std::size_t batch = std::size_t(options_.batch);
      for (std::size_t begin = 0; begin + batch <= training; begin += batch, seen += batch)
        loss += train_batch(begin, rate);
      const double validation = held_out_loss();
      const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
      const bool better = validation < best;
      if (better) {
        best = validation;
        export_network();
      }
      std::printf("epoch %3d  rate %.6f  loss %.6f  held out %.6f  %.1f s%s\n", epoch + 1, rate,
                  loss / double(seen), validation, seconds, better ? "  saved" : "");
      std::fflush(stdout);
    }
  }

 private:
  static Network::Shape make_shape(const Options& options) {
    Network::Shape shape;
    shape.hidden = options.hidden;
    shape.kingBuckets = options.kingBuckets;
    shape.correction = options.correction;
    shape.description = options.description;
    // Four buckets separate castled, central, advanced and far-advanced kings.
    for (int rank = 0; rank < 8; ++rank)
      for (int file = 0; file < 4; ++file) {
        const int zone = rank >= 4 ? 3 : rank >= 2 ? 2 : file == 3 ? 1 : 0;
        shape.bucketMap[std::size_t(rank * 4 + file)] =
            std::uint8_t(options.kingBuckets == 4 ? zone : options.kingBuckets == 2 ? zone >= 2 : 0);
      }
    return shape;
  }

  // Training has no use for the ply of a record, so its place holds the handcrafted evaluation that
  // the network is to correct. Exactly known endings are never evaluated by the network.
  void add_handcrafted() {
    parallel([&](int t) {
      PawnTable pawns;
      for (std::size_t i = std::size_t(t); i < records_.size(); i += std::size_t(options_.threads)) {
        const Value value = evaluate_handcrafted(records_[i].unpack(), pawns);
        records_[i].ply = std::uint16_t(std::int16_t(value));
      }
    });
    std::erase_if(records_, [](const TrainingRecord& record) {
      return std::abs(int(std::int16_t(record.ply))) >= endgame::KnownWin;
    });
  }

  // Maps search scores to expected results as observed in the games themselves.
  void fit_scale() {
    const std::size_t step = std::max<std::size_t>(1, records_.size() / 500000);
    const auto error = [&](double scale) {
      double sum = 0;
      for (std::size_t i = 0; i < records_.size(); i += step) {
        if (!records_[i].has_result()) continue;
        const double e = 1 / (1 + std::exp(-records_[i].score / scale)) - records_[i].result / 2.0;
        sum += e * e;
      }
      return sum;
    };
    double low = 50;
    double high = 600;
    for (int i = 0; i < 30; ++i) {
      const double a = low + (high - low) / 3;
      const double b = high - (high - low) / 3;
      if (error(a) < error(b)) high = b;
      else low = a;
    }
    scale_ = std::round((low + high) / 2);
  }

  Example decode(const TrainingRecord& record) const {
    Example example;
    Square squares[32];
    Square kings[ColorNb] = {};
    for (Bitboard b = record.occupied; b;) {
      const Square s = pop_lsb(b);
      const Piece piece = record.piece(example.count);
      if (type_of(piece) == King) kings[color_of(piece)] = s;
      squares[example.count++] = s;
    }
    const Color us = Color(record.side);
    for (int side = 0; side < 2; ++side) {
      const Color view = side == 0 ? us : ~us;
      const int orientation = network_.orientation(view, kings[view]);
      for (int i = 0; i < example.count; ++i)
        example.features[side][i] =
            std::int16_t(Network::feature(view, orientation, record.piece(i), squares[i]));
    }
    example.bucket = Network::output_bucket(example.count);
    const float sign = us == White ? 1.0f : -1.0f;
    const float result = us == White ? record.result / 2.0f : 1.0f - record.result / 2.0f;
    example.shallow = !record.has_result();
    const float share = example.shallow ? 0.0f : float(options_.resultShare);
    if (options_.correction) example.base = float(std::int16_t(record.ply)) / float(scale_);
    example.target = share * result + (1 - share) * sigmoid(sign * record.score / float(scale_));
    return example;
  }

  float shallow_shift(const Example& example) const {
    if (!example.shallow) return 0;
    const std::size_t bucket = std::size_t(example.bucket);
    return values_[layout_.shallow_offset() + bucket] + values_[layout_.shallow_stretch() + bucket] * example.base;
  }

  float forward(const Example& example, Scratch& work) const {
    const int hidden = options_.hidden;
    for (int side = 0; side < 2; ++side) {
      float* sums = work.sums.data() + side * hidden;
      std::copy_n(&values_[layout_.input_bias()], hidden, sums);
      for (int i = 0; i < example.count; ++i)
        add_row(sums, &values_[layout_.input_row(example.features[side][i])], hidden);
    }
    for (int i = 0; i < 2 * hidden; ++i) {
      const float clamped = std::min(std::max(work.sums[std::size_t(i)], 0.0f), 1.0f);
      work.active[std::size_t(i)] = clamped * clamped;
    }
    return dot(work.active.data(), &values_[layout_.output_row(example.bucket)], 2 * hidden) +
           values_[layout_.output_bias() + std::size_t(example.bucket)] + example.base +
           shallow_shift(example);
  }

  void accumulate(const Example& example, Scratch& work) const {
    const int hidden = options_.hidden;
    const float predicted = sigmoid(forward(example, work));
    const float error = predicted - example.target;
    work.loss += double(error) * error;
    const float slope = 2 * error * predicted * (1 - predicted);

    const float* output = &values_[layout_.output_row(example.bucket)];
    add_scaled(&work.gradient[layout_.output_row(example.bucket)], work.active.data(), slope, 2 * hidden);
    work.gradient[layout_.output_bias() + std::size_t(example.bucket)] += slope;
    if (example.shallow) {
      work.gradient[layout_.shallow_offset() + std::size_t(example.bucket)] += slope;
      work.gradient[layout_.shallow_stretch() + std::size_t(example.bucket)] += slope * example.base;
    }
    for (int i = 0; i < 2 * hidden; ++i) {
      const float sum = work.sums[std::size_t(i)];
      const float inside = sum > 0.0f && sum < 1.0f ? sum : 0.0f;
      work.back[std::size_t(i)] = slope * output[i] * 2.0f * inside;
    }
    for (int side = 0; side < 2; ++side) {
      const float* back = work.back.data() + side * hidden;
      add_row(&work.gradient[layout_.input_bias()], back, hidden);
      for (int i = 0; i < example.count; ++i) {
        const int feature = example.features[side][i];
        work.touched[std::size_t(feature)] = 1;
        add_row(&work.gradient[layout_.input_row(feature)], back, hidden);
      }
    }
  }

  template <typename Task>
  void parallel(Task task) {
    std::vector<std::thread> pool;
    for (int t = 1; t < options_.threads; ++t) pool.emplace_back(task, t);
    task(0);
    for (std::thread& thread : pool) thread.join();
  }

  double train_batch(std::size_t begin, double rate) {
    parallel([&](int t) {
      Scratch& work = scratch_[std::size_t(t)];
      work.loss = 0;
      const std::size_t end = begin + std::size_t(options_.batch);
      for (std::size_t i = begin + std::size_t(t); i < end; i += std::size_t(options_.threads))
        accumulate(decode(records_[i]), work);
    });

    ++steps_;
    const double correction = std::sqrt(1 - std::pow(0.999, steps_)) / (1 - std::pow(0.9, steps_));
    const float step = float(rate * correction);
    const float shrink = float(1 - rate * options_.decay);
    std::atomic<int> nextRow{0};
    parallel([&](int) {
      while (true) {
        const int row = nextRow.fetch_add(16);
        if (row >= layout_.inputs) break;
        for (int feature = row; feature < std::min(row + 16, layout_.inputs); ++feature) {
          bool used = false;
          for (Scratch& work : scratch_) used = used || work.touched[std::size_t(feature)];
          if (used) apply(layout_.input_row(feature), std::size_t(options_.hidden), step, shrink, InputLimit);
          for (Scratch& work : scratch_) work.touched[std::size_t(feature)] = 0;
        }
      }
    });
    apply(layout_.input_bias(), std::size_t(options_.hidden), step, 1.0f, InputLimit);
    apply(layout_.output_row(0), layout_.output_bias() - layout_.output_row(0), step, shrink, OutputLimit);
    apply(layout_.output_bias(), layout_.size() - layout_.output_bias(), step, 1.0f, 100.0f);

    double loss = 0;
    for (const Scratch& work : scratch_) loss += work.loss;
    return loss;
  }

  void apply(std::size_t begin, std::size_t count, float step, float shrink, float limit) {
    constexpr float Epsilon = 1e-8f;
    const float share = 1.0f / float(options_.batch);
    for (std::size_t i = begin; i < begin + count; ++i) {
      float g = 0;
      for (Scratch& work : scratch_) {
        g += work.gradient[i];
        work.gradient[i] = 0;
      }
      g *= share;
      first_[i] += 0.1f * (g - first_[i]);
      second_[i] += 0.001f * (g * g - second_[i]);
      const float moved = values_[i] * shrink - step * first_[i] / (std::sqrt(second_[i]) + Epsilon);
      values_[i] = std::min(std::max(moved, -limit), limit);
    }
  }

  double held_out_loss() {
    std::vector<double> sums(std::size_t(options_.threads));
    parallel([&](int t) {
      double sum = 0;
      for (std::size_t i = records_.size() - heldOut_ + std::size_t(t); i < records_.size();
           i += std::size_t(options_.threads)) {
        const Example example = decode(records_[i]);
        const double error = sigmoid(forward(example, scratch_[std::size_t(t)])) - example.target;
        sum += error * error;
      }
      sums[std::size_t(t)] = sum;
    });
    return std::accumulate(sums.begin(), sums.end(), 0.0) / double(heldOut_);
  }

  void export_network() const {
    Network::Shape shape = network_.shape();
    shape.scale = int(scale_);
    Network network(shape);
    const auto quantise = [](float value, float factor) {
      return std::int16_t(std::lround(value * factor));
    };
    const std::size_t hidden = std::size_t(options_.hidden);
    for (std::size_t i = 0; i < layout_.input_bias(); ++i)
      network.input_weights(0)[i] = quantise(values_[i], Network::InputQuant);
    for (std::size_t i = 0; i < hidden; ++i)
      network.input_bias()[i] = quantise(values_[layout_.input_bias() + i], Network::InputQuant);
    for (std::size_t i = 0; i < Network::OutputBuckets * 2 * hidden; ++i)
      network.output_weights(0)[i] = quantise(values_[layout_.output_row(0) + i], Network::OutputQuant);
    for (int i = 0; i < Network::OutputBuckets; ++i)
      network.output_bias(i) = std::int32_t(std::lround(values_[layout_.output_bias() + std::size_t(i)] *
                                                        Network::InputQuant * Network::OutputQuant));
    if (!network.save(options_.output)) std::fprintf(stderr, "cannot write %s\n", options_.output.c_str());
  }

  const Options options_;
  const Network network_;
  const Layout layout_;
  Values values_;
  Values first_;
  Values second_;
  std::vector<Scratch> scratch_;
  std::vector<TrainingRecord> records_;
  std::size_t heldOut_ = 0;
  double scale_ = 160;
  double steps_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
  Options options;
  for (int i = 1; i < argc; ++i) {
    const std::string argument = argv[i];
    const std::size_t split = argument.find('=');
    const std::string key = argument.substr(0, split);
    if (split == std::string::npos) {
      options.data.push_back(argument);
      continue;
    }
    const std::string value = argument.substr(split + 1);
    if (key == "out") options.output = value;
    else if (key == "init") options.initial = value;
    else if (key == "scale") options.scale = std::stod(value);
    else if (key == "description") options.description = value;
    else if (key == "hidden") options.hidden = std::stoi(value);
    else if (key == "buckets") options.kingBuckets = std::stoi(value);
    else if (key == "correction") options.correction = std::stoi(value) != 0;
    else if (key == "epochs") options.epochs = std::stoi(value);
    else if (key == "batch") options.batch = std::max(256, std::stoi(value));
    else if (key == "threads") options.threads = std::max(1, std::stoi(value));
    else if (key == "limit") options.limit = std::stoull(value);
    else if (key == "rate") options.rate = std::stod(value);
    else if (key == "final") options.finalRate = std::stod(value);
    else if (key == "result") options.resultShare = std::stod(value);
    else if (key == "decay") options.decay = std::stod(value);
    else if (key == "seed") options.seed = unsigned(std::stoul(value));
    else options.data.clear(), argc = 0;
  }
  if (options.data.empty() || options.hidden % Network::HiddenStep || options.hidden < Network::HiddenStep ||
      options.hidden > Network::MaxHidden ||
      (options.kingBuckets != 1 && options.kingBuckets != 2 && options.kingBuckets != 4)) {
    std::printf(
        "usage: ruby_train <data.bin ...> [out=network.nnue] [description=text] [hidden=128]\n"
        "  [correction=0|1] [buckets=1|2|4] [init=network.nnue] [epochs=4] [batch=8192] [threads=2]\n"
        "  [limit=20000000] [rate=0.001] [final=0.00005] [result=0.3] [scale=fitted] [decay=0.3] [seed=1]\n"
        "correction=1 trains a network that adds to the handcrafted evaluation instead of replacing it.\n");
    return 2;
  }
  Trainer trainer(options);
  if ((!options.initial.empty() && !trainer.resume()) || !trainer.load()) return 1;
  trainer.run();
  return 0;
}
