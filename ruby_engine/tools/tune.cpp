#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "endgame/endgame.hpp"
#include "engine/eval_weights.hpp"
#include "training_data.hpp"

using namespace ruby;

namespace {

constexpr int ScoreParams = 2 * ScoreWeightCount;
constexpr int DangerOffset = ScoreParams;
constexpr int InitiativeOffset = DangerOffset + DangerWeightCount;
constexpr int ParameterCount = InitiativeOffset + InitiativeWeightCount;

using Parameters = std::vector<double>;

struct Term {
  std::uint16_t index;
  std::int16_t count;
};

struct Sample {
  std::uint32_t firstTerm;
  std::uint16_t termCount;
  std::uint8_t phase;
  std::uint8_t scale[ColorNb];
  std::int8_t danger[ColorNb][DangerWeightCount];
  std::int8_t initiative[InitiativeWeightCount];
  float result;
  float score;
};

struct Dataset {
  std::vector<Sample> samples;
  std::vector<Term> terms;
};

struct Forward {
  double value;
  double danger[ColorNb];
  double egWeight;
  double initiativeSign;
  bool initiativeActive;
};

double sigmoid(double x) { return 1.0 / (1.0 + std::exp(-x)); }

Dataset load(const std::string& path, std::uint64_t limit) {
  Dataset data;
  const std::uint64_t total = record_count(path);
  const std::uint64_t stride = std::max<std::uint64_t>(1, total / std::max<std::uint64_t>(1, limit));
  std::FILE* file = std::fopen(path.c_str(), "rb");
  if (!file) return data;
  std::vector<TrainingRecord> buffer(1 << 14);
  std::uint64_t index = 0;
  for (std::size_t count; (count = std::fread(buffer.data(), sizeof(TrainingRecord), buffer.size(), file)) > 0;) {
    for (std::size_t i = 0; i < count; ++i, ++index) {
      if (index % stride || !buffer[i].has_result()) continue;
      const Position pos = buffer[i].unpack();
      EvalTrace trace;
      evaluate_with_trace(pos, trace);
      if (trace.specialised) continue;
      Sample sample{};
      sample.firstTerm = std::uint32_t(data.terms.size());
      for (int w = 0; w < ScoreWeightCount; ++w)
        if (const int c = trace.score[std::size_t(w)]) data.terms.push_back({std::uint16_t(w), std::int16_t(c)});
      sample.termCount = std::uint16_t(data.terms.size() - sample.firstTerm);
      sample.phase = std::uint8_t(trace.phase);
      for (Color c : {White, Black}) {
        sample.scale[c] = std::uint8_t(trace.scale[c]);
        for (int d = 0; d < DangerWeightCount; ++d)
          sample.danger[c][d] = std::int8_t(std::min(127, trace.danger[c][std::size_t(d)]));
      }
      for (int k = 0; k < InitiativeWeightCount; ++k)
        sample.initiative[k] = std::int8_t(trace.initiative[std::size_t(k)]);
      sample.result = buffer[i].result / 2.0f;
      sample.score = buffer[i].score;
      data.samples.push_back(sample);
    }
  }
  std::fclose(file);
  return data;
}

Forward evaluate(const Dataset& data, const Sample& s, const Parameters& p) {
  double mg = 0;
  double eg = 0;
  const Term* term = &data.terms[s.firstTerm];
  for (int i = 0; i < s.termCount; ++i) {
    mg += p[2 * term[i].index] * term[i].count;
    eg += p[2 * term[i].index + 1] * term[i].count;
  }
  Forward f{};
  for (Color c : {White, Black}) {
    double danger = 0;
    for (int d = 0; d < DangerWeightCount; ++d) danger += p[std::size_t(DangerOffset + d)] * s.danger[c][d];
    f.danger[c] = danger = std::max(0.0, danger);
    const double sign = c == White ? -1 : 1;
    mg += sign * danger * danger / DangerMgDivisor;
    eg += sign * danger / DangerEgDivisor;
  }
  double initiative = 0;
  for (int k = 0; k < InitiativeWeightCount; ++k)
    initiative += p[std::size_t(InitiativeOffset + k)] * s.initiative[k];
  f.initiativeSign = eg > 0 ? 1 : eg < 0 ? -1 : 0;
  f.initiativeActive = initiative > -std::abs(eg);
  eg += f.initiativeSign * std::max(initiative, -std::abs(eg));
  f.egWeight = double(PhaseMax - s.phase) * s.scale[eg > 0 ? White : Black] / endgame::NormalScale / PhaseMax;
  f.value = mg * s.phase / PhaseMax + eg * f.egWeight;
  return f;
}

struct Objective {
  double k = 0.0055;
  double resultShare = 0.6;
  double target(const Sample& s) const {
    return resultShare * s.result + (1 - resultShare) * sigmoid(k * s.score);
  }
};

double mean_error(const Dataset& data, const std::vector<std::uint32_t>& order, const Parameters& p,
                  const Objective& objective, int threads) {
  std::vector<double> sums(std::size_t(threads), 0.0);
  std::vector<std::thread> pool;
  for (int t = 0; t < threads; ++t)
    pool.emplace_back([&, t] {
      double sum = 0;
      for (std::size_t i = std::size_t(t); i < order.size(); i += std::size_t(threads)) {
        const Sample& s = data.samples[order[i]];
        const double error = sigmoid(objective.k * evaluate(data, s, p).value) - objective.target(s);
        sum += error * error;
      }
      sums[std::size_t(t)] = sum;
    });
  for (std::thread& thread : pool) thread.join();
  return std::accumulate(sums.begin(), sums.end(), 0.0) / double(std::max<std::size_t>(1, order.size()));
}

void add_gradient(const Dataset& data, const Sample& s, const Parameters& p, const Objective& objective,
                  Parameters& gradient) {
  const Forward f = evaluate(data, s, p);
  const double predicted = sigmoid(objective.k * f.value);
  const double slope = 2 * (predicted - objective.target(s)) * predicted * (1 - predicted) * objective.k;
  const double mgSlope = slope * s.phase / PhaseMax;
  const double egSlope = slope * f.egWeight;
  // When the initiative term cancels the endgame score, small changes to it have no effect.
  const double egBaseSlope = f.initiativeActive ? egSlope : 0;

  const Term* term = &data.terms[s.firstTerm];
  for (int i = 0; i < s.termCount; ++i) {
    gradient[2 * term[i].index] += mgSlope * term[i].count;
    gradient[2 * term[i].index + 1] += egBaseSlope * term[i].count;
  }
  for (Color c : {White, Black}) {
    if (f.danger[c] <= 0) continue;
    const double sign = c == White ? -1 : 1;
    const double dangerSlope =
        sign * (mgSlope * 2 * f.danger[c] / DangerMgDivisor + egBaseSlope / DangerEgDivisor);
    for (int d = 0; d < DangerWeightCount; ++d)
      gradient[std::size_t(DangerOffset + d)] += dangerSlope * s.danger[c][d];
  }
  if (f.initiativeActive)
    for (int k = 0; k < InitiativeWeightCount; ++k)
      gradient[std::size_t(InitiativeOffset + k)] += egSlope * f.initiativeSign * s.initiative[k];
}

Parameters initial_parameters() {
  Parameters p(ParameterCount);
  const Score* scores = reinterpret_cast<const Score*>(&DefaultScoreWeights);
  for (int i = 0; i < ScoreWeightCount; ++i) {
    p[std::size_t(2 * i)] = scores[i].mg();
    p[std::size_t(2 * i + 1)] = scores[i].eg();
  }
  const int* dangers = reinterpret_cast<const int*>(&DefaultDangerWeights);
  for (int i = 0; i < DangerWeightCount; ++i) p[std::size_t(DangerOffset + i)] = dangers[i];
  const int* initiatives = reinterpret_cast<const int*>(&DefaultInitiativeWeights);
  for (int i = 0; i < InitiativeWeightCount; ++i) p[std::size_t(InitiativeOffset + i)] = initiatives[i];
  return p;
}

double fit_scale(const Dataset& data, const std::vector<std::uint32_t>& order) {
  const auto error = [&](double k) {
    double sum = 0;
    for (std::uint32_t i : order) {
      const double e = sigmoid(k * data.samples[i].score) - data.samples[i].result;
      sum += e * e;
    }
    return sum;
  };
  double low = 0.001;
  double high = 0.02;
  for (int i = 0; i < 30; ++i) {
    const double a = low + (high - low) / 3;
    const double b = high - (high - low) / 3;
    (error(a) < error(b) ? high : low) = error(a) < error(b) ? b : a;
  }
  return (low + high) / 2;
}

std::string format_field(const std::string& name, const std::string& dims, const std::vector<std::string>& values) {
  std::vector<int> sizes;
  for (std::size_t at = 0; (at = dims.find('[', at)) != std::string::npos; ++at)
    sizes.push_back(std::atoi(dims.c_str() + at + 1));
  const std::size_t row = std::size_t(sizes.back());
  std::string text = "    ." + name + " = {";
  const auto append_row = [&](std::size_t begin, bool squares) {
    std::size_t column = text.size() - text.rfind('\n') - 1;
    for (std::size_t i = 0; i < row; ++i) {
      const std::string item = values[begin + i] + (i + 1 < row ? "," : "");
      if ((squares && i % 8 == 0) || column + item.size() + 1 > 98) {
        text += "\n        ";
        column = 8;
      } else if (i) {
        text += " ";
        ++column;
      }
      text += item;
      column += item.size();
    }
  };
  if (sizes.size() == 1) {
    append_row(0, false);
  } else {
    for (int i = 0; i < sizes[0]; ++i) {
      text += i ? ",\n        {" : "\n        {";
      append_row(std::size_t(i) * row, row == 64);
      text += "}";
    }
  }
  return text + "},\n";
}

void write_header(const std::string& path, const Parameters& p) {
  std::ofstream out(path, std::ios::binary);
  std::size_t at = 0;
  const auto rounded = [&p](std::size_t i) { return std::to_string(std::lround(p[i])); };
  const auto scores = [&](std::size_t count) {
    std::vector<std::string> values;
    for (std::size_t i = 0; i < count; ++i, at += 2)
      values.push_back("S(" + rounded(at) + ", " + rounded(at + 1) + ")");
    return values;
  };
  const auto integers = [&](std::size_t count) {
    std::vector<std::string> values;
    for (std::size_t i = 0; i < count; ++i) values.push_back(rounded(at++));
    return values;
  };
  out << "#pragma once\n\n#include \"engine/evaluation.hpp\"\n\n// Written by ruby_tune.\n\nnamespace ruby {\n\n"
         "namespace weights_detail {\n\nconstexpr Score S(int mg, int eg) { return Score(mg, eg); }\n\n"
         "// clang-format off\ninline constexpr ScoreWeights Scores = {\n";
#define RUBY_FIELD(name, dims) \
  out << format_field(#name, #dims, scores(sizeof(ScoreWeights::name) / sizeof(Score)));
  RUBY_SCORE_WEIGHTS(RUBY_FIELD)
#undef RUBY_FIELD
  out << "};\n\ninline constexpr DangerWeights Dangers = {\n";
#define RUBY_FIELD(name, dims) \
  out << format_field(#name, #dims, integers(sizeof(DangerWeights::name) / sizeof(int)));
  RUBY_DANGER_WEIGHTS(RUBY_FIELD)
#undef RUBY_FIELD
  out << "};\n\ninline constexpr InitiativeWeights Initiatives = {\n";
#define RUBY_FIELD(name, dims) \
  out << format_field(#name, #dims, integers(sizeof(InitiativeWeights::name) / sizeof(int)));
  RUBY_INITIATIVE_WEIGHTS(RUBY_FIELD)
#undef RUBY_FIELD
  out << "};\n// clang-format on\n\n}  // namespace weights_detail\n\n"
         "inline constexpr const ScoreWeights& DefaultScoreWeights = weights_detail::Scores;\n"
         "inline constexpr const DangerWeights& DefaultDangerWeights = weights_detail::Dangers;\n"
         "inline constexpr const InitiativeWeights& DefaultInitiativeWeights = weights_detail::Initiatives;\n\n"
         "}  // namespace ruby\n";
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: ruby_tune <data.bin> <eval_weights.hpp> [positions] [epochs] [threads] [result share]\n");
    return 2;
  }
  const std::uint64_t limit = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 700000;
  const int epochs = argc > 4 ? std::atoi(argv[4]) : 40;
  const int threads = argc > 5 ? std::max(1, std::atoi(argv[5])) : 2;
  Objective objective;
  if (argc > 6) objective.resultShare = std::atof(argv[6]);

  const Dataset data = load(argv[1], limit);
  if (data.samples.empty()) {
    std::fprintf(stderr, "no usable positions in %s\n", argv[1]);
    return 1;
  }
  // Neighbouring records come from the same game, so whole blocks are held out.
  std::vector<std::uint32_t> training;
  std::vector<std::uint32_t> held;
  for (std::uint32_t i = 0; i < data.samples.size(); ++i) (i / 2000 % 10 == 9 ? held : training).push_back(i);
  objective.k = fit_scale(data, training);

  const Parameters initial = initial_parameters();
  Parameters p = initial;
  std::printf("%zu training and %zu held-out positions, %.1f terms each, K %.5f\n", training.size(), held.size(),
              double(data.terms.size()) / double(data.samples.size()), objective.k);
  std::printf("start     training %.6f  held out %.6f\n", mean_error(data, training, p, objective, threads),
              mean_error(data, held, p, objective, threads));

  constexpr std::size_t BatchSize = 16384;
  constexpr double Anchor = 2e-9;
  std::vector<double> first(ParameterCount);
  std::vector<double> second(ParameterCount);
  std::vector<Parameters> gradients(std::size_t(threads), first);
  std::mt19937 random(1);
  double b1 = 1;
  double b2 = 1;
  for (int epoch = 1; epoch <= epochs; ++epoch) {
    std::shuffle(training.begin(), training.end(), random);
    const double rate = 1.2 * std::pow(0.03, double(epoch - 1) / std::max(1, epochs - 1));
    for (std::size_t begin = 0; begin < training.size(); begin += BatchSize) {
      const std::size_t end = std::min(training.size(), begin + BatchSize);
      std::vector<std::thread> pool;
      for (int t = 0; t < threads; ++t)
        pool.emplace_back([&, t] {
          Parameters& gradient = gradients[std::size_t(t)];
          std::fill(gradient.begin(), gradient.end(), 0.0);
          for (std::size_t i = begin + std::size_t(t); i < end; i += std::size_t(threads))
            add_gradient(data, data.samples[training[i]], p, objective, gradient);
        });
      for (std::thread& thread : pool) thread.join();

      b1 *= 0.9;
      b2 *= 0.999;
      for (std::size_t j = 0; j < ParameterCount; ++j) {
        double g = 0;
        for (const Parameters& gradient : gradients) g += gradient[j];
        g = g / double(end - begin) + 2 * Anchor * (p[j] - initial[j]);
        first[j] = 0.9 * first[j] + 0.1 * g;
        second[j] = 0.999 * second[j] + 0.001 * g * g;
        p[j] -= rate * (first[j] / (1 - b1)) / (std::sqrt(second[j] / (1 - b2)) + 1e-10);
      }
    }
    if (epoch % 5 == 0 || epoch == epochs) {
      std::printf("epoch %3d training %.6f  held out %.6f\n", epoch,
                  mean_error(data, training, p, objective, threads), mean_error(data, held, p, objective, threads));
      std::fflush(stdout);
      write_header(argv[2], p);
    }
  }
  return 0;
}
