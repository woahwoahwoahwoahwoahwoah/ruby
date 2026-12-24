#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "chess/notation.hpp"
#include "opening/book.hpp"

using namespace ruby;

namespace {

void append(std::string& bytes, std::uint64_t value, int size) {
  for (int i = size - 1; i >= 0; --i) bytes += char(value >> (8 * i) & 0xFF);
}

}  // namespace

// Turns lines of moves into a Polyglot book. A line may start with its weight in the form "20:".
int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: ruby_book <lines.txt> <book.bin>\n");
    return 2;
  }
  std::ifstream in(argv[1]);
  if (!in) {
    std::fprintf(stderr, "cannot open %s\n", argv[1]);
    return 1;
  }

  std::map<std::pair<Key, std::uint16_t>, std::uint64_t> weights;
  int lines = 0;
  int number = 0;
  for (std::string text; std::getline(in, text);) {
    ++number;
    text = text.substr(0, text.find('#'));
    std::istringstream words(text);
    Position pos;
    int weight = 10;
    bool any = false;
    for (std::string word; words >> word;) {
      if (word.back() == ':') {
        weight = std::stoi(word);
        continue;
      }
      if (const std::size_t dot = word.rfind('.'); dot != std::string::npos) word = word.substr(dot + 1);
      if (word.empty()) continue;
      const Move move = parse_san(pos, word);
      if (!move) {
        std::fprintf(stderr, "line %d: illegal move %s\n", number, word.c_str());
        return 1;
      }
      weights[{OpeningBook::key(pos), OpeningBook::encode(move)}] += std::uint64_t(weight);
      pos.make(move);
      any = true;
    }
    lines += any;
  }

  std::uint64_t heaviest = 1;
  for (const auto& [entry, weight] : weights) heaviest = std::max(heaviest, weight);
  std::string bytes;
  for (const auto& [entry, weight] : weights) {
    const std::uint64_t scaled = heaviest > 65535 ? std::max<std::uint64_t>(1, weight * 65535 / heaviest) : weight;
    append(bytes, entry.first, 8);
    append(bytes, entry.second, 2);
    append(bytes, scaled, 2);
    append(bytes, 0, 4);
  }
  std::ofstream out(argv[2], std::ios::binary);
  out.write(bytes.data(), std::streamsize(bytes.size()));
  if (!out.flush()) {
    std::fprintf(stderr, "cannot write %s\n", argv[2]);
    return 1;
  }
  std::printf("%d lines, %zu book moves\n", lines, weights.size());
  return 0;
}
