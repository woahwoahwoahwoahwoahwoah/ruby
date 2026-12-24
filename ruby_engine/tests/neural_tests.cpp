#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <vector>

#include "engine/search.hpp"
#include "neural/evaluator.hpp"
#include "positions.hpp"
#include "test.hpp"

using namespace ruby;

namespace {

std::shared_ptr<Network> random_network(int hidden, int kingBuckets) {
  Network::Shape shape;
  shape.hidden = hidden;
  shape.kingBuckets = kingBuckets;
  shape.description = "random weights";
  for (int i = 0; i < 32; ++i) shape.bucketMap[std::size_t(i)] = std::uint8_t(i % kingBuckets);
  auto network = std::make_shared<Network>(shape);
  std::mt19937 random(7);
  const auto draw = [&random](int limit) {
    return std::int16_t(int(random() % unsigned(2 * limit + 1)) - limit);
  };
  for (int i = 0; i < kingBuckets * Network::InputsPerBucket * hidden; ++i)
    network->input_weights(0)[i] = draw(120);
  for (int i = 0; i < hidden; ++i) network->input_bias()[i] = draw(200);
  for (int i = 0; i < Network::OutputBuckets * 2 * hidden; ++i) network->output_weights(0)[i] = draw(127);
  for (int i = 0; i < Network::OutputBuckets; ++i) network->output_bias(i) = draw(20000);
  return network;
}

// Direct evaluation of the network definition, without incremental updates or vector code.
Value reference_evaluation(const Network& network, const Position& pos) {
  const int bucket = Network::output_bucket(popcount(pos.occupied()));
  std::int64_t total = 0;
  for (int side = 0; side < 2; ++side) {
    const Color view = side == 0 ? pos.side_to_move() : ~pos.side_to_move();
    const int orientation = network.orientation(view, pos.king_square(view));
    for (int unit = 0; unit < network.hidden(); ++unit) {
      std::int64_t sum = network.input_bias()[unit];
      for (Bitboard b = pos.occupied(); b;) {
        const Square s = pop_lsb(b);
        sum += network.input_weights(Network::feature(view, orientation, pos.piece_on(s), s))[unit];
      }
      const std::int64_t clamped = std::clamp<std::int64_t>(sum, 0, Network::InputQuant);
      total += clamped * clamped * network.output_weights(bucket)[side * network.hidden() + unit];
    }
  }
  total = total / Network::InputQuant + network.output_bias(bucket);
  return Value(total * network.shape().scale / (Network::InputQuant * Network::OutputQuant));
}

std::vector<char> read_file(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

}  // namespace

TEST(network_updates_match_reference) {
  for (const auto& [hidden, buckets] : {std::pair{64, 1}, std::pair{128, 4}, std::pair{192, 7}}) {
    NetworkEvaluator evaluator;
    evaluator.set_network(random_network(hidden, buckets));
    std::mt19937 random(11);
    for (const char* fen : test::SeedFens) {
      Position pos = test::position(fen);
      std::vector<Move> path;
      evaluator.position_changed(0);
      for (int step = 0; step < 1200; ++step) {
        const LegalMoves moves(pos);
        const bool back = !path.empty() && (moves.size() == 0 || path.size() > 90 || random() % 5 < 2);
        if (back) {
          path.back() == Move::null() ? pos.unmake_null() : pos.unmake(path.back());
          path.pop_back();
        } else if (moves.size()) {
          const bool pass = !pos.checkers() && random() % 12 == 0;
          path.push_back(pass ? Move::null() : moves[int(random() % unsigned(moves.size()))]);
          pass ? pos.make_null() : pos.make(path.back());
          evaluator.position_changed(int(path.size()));
        }
        if (random() % 3 == 0)
          CHECK_EQ_IN(evaluator.evaluate(pos, int(path.size())),
                      reference_evaluation(*evaluator.network(), pos), to_fen(pos));
      }
    }
  }
}

TEST(network_sees_both_colours_alike) {
  const auto network = random_network(64, 1);
  NetworkEvaluator evaluator;
  evaluator.set_network(network);
  const auto evaluate = [&evaluator](const char* fen) {
    evaluator.position_changed(0);
    return evaluator.evaluate(test::position(fen), 0);
  };
  CHECK_EQ(evaluate("r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3"),
           evaluate("rnbqkb1r/pppp1ppp/5n2/4p3/4P3/2N5/PPPP1PPP/R1BQKBNR b KQkq - 2 3"));
  CHECK_EQ(evaluate("8/5k2/8/3P4/8/8/2K5/8 w - - 0 1"), evaluate("8/2k5/8/4P3/8/8/5K2/8 w - - 0 1"));
}

TEST(correction_network_adds_to_the_handcrafted_evaluation) {
  Network::Shape shape;
  shape.correction = true;
  Network silent(shape);
  Network constant(shape);
  for (int bucket = 0; bucket < Network::OutputBuckets; ++bucket)
    constant.output_bias(bucket) = 40 * Network::InputQuant * Network::OutputQuant / shape.scale;

  const std::string path = "correction_test.nnue";
  const auto evaluations = [&path](const Network* network) {
    Search search(1, 1);
    std::string error;
    if (network) CHECK(network->save(path));
    search.set_network(network ? Network::load(path, error) : nullptr);
    CHECK_EQ(error, "");
    std::vector<Value> values;
    for (const char* fen : test::SeedFens) {
      const Position pos = test::position(fen);
      if (popcount(pos.occupied()) > 8) values.push_back(search.static_evaluation(pos));
    }
    return values;
  };
  const std::vector<Value> handcrafted = evaluations(nullptr);
  std::vector<Value> shifted = evaluations(&constant);
  CHECK(!handcrafted.empty());
  CHECK(evaluations(&silent) == handcrafted);
  for (Value& value : shifted) value -= 40;
  CHECK(shifted == handcrafted);
  std::remove(path.c_str());
}

TEST(network_files_are_validated) {
  const std::string path = "network_test.nnue";
  const auto network = random_network(128, 2);
  CHECK(network->save(path));
  std::string error;
  const auto loaded = Network::load(path, error);
  CHECK(loaded != nullptr);
  if (loaded) {
    CHECK_EQ(loaded->shape().description, network->shape().description);
    CHECK(std::equal(network->input_weights(0), network->input_weights(2 * Network::InputsPerBucket),
                     loaded->input_weights(0)));
    CHECK(std::equal(network->output_weights(0), network->output_weights(Network::OutputBuckets),
                     loaded->output_weights(0)));
    CHECK_EQ(loaded->output_bias(7), network->output_bias(7));
  }

  std::vector<char> content = read_file(path);
  const auto parse = [&error](const std::vector<char>& bytes) {
    return Network::parse({reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size()}, error);
  };
  std::vector<char> damaged = content;
  damaged[damaged.size() / 2] ^= 4;
  CHECK(!parse(damaged));
  CHECK_EQ(error, "checksum mismatch");
  CHECK(!parse({content.begin(), content.end() - 100}));
  CHECK(!parse({content.begin(), content.begin() + 10}));
  CHECK(!parse({}));
  content[0] = 'X';
  CHECK(!parse(content));
  CHECK(!Network::load("no_such_file.nnue", error));
  std::remove(path.c_str());
}
