#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <queue>
#include <random>
#include <string>
#include <vector>

#include "chess/fen.hpp"
#include "chess/movegen.hpp"
#include "endgame/endgame.hpp"
#include "endgame/syzygy.hpp"
#include "engine/search.hpp"
#include "positions.hpp"
#include "test.hpp"

using namespace ruby;
using syzygy::Tablebases;
using syzygy::Wdl;

namespace {

constexpr int WhiteQueenCode = 5;
constexpr int WhiteKingCode = 6;
constexpr int WhitePawnCode = 1;
constexpr int BlackKingCode = 14;

// King and queen against king solved by brute force, as plies to mate.
class QueenEnding {
 public:
  static constexpr int Illegal = -2;
  static constexpr int Drawn = -1;

  QueenEnding() : plies_(2 * 64 * 64 * 64, Drawn) {
    for_each([this](Color stm, Square k, Square q, Square l) {
      const bool attacked = (queen_attacks(q, square_bb(k) | square_bb(q)) & l) != 0;
      if (k == q || k == l || q == l || distance(k, l) <= 1 || (stm == White && attacked))
        at(stm, k, q, l) = Illegal;
    });
    for (int depth = 0, idle = 0; idle < 2; ++depth) {
      bool any = false;
      for_each([&](Color stm, Square k, Square q, Square l) {
        int& value = at(stm, k, q, l);
        if (value != Drawn || (stm == White) != (depth % 2 == 1)) return;
        if (stm == White ? can_reach(k, q, l, depth - 1) : is_lost(k, q, l, depth)) {
          value = depth;
          any = true;
        }
      });
      idle = any ? 0 : idle + 1;
    }
  }

  int plies(Color stm, Square k, Square q, Square l) const { return plies_[index(stm, k, q, l)]; }

 private:
  static std::size_t index(Color stm, Square k, Square q, Square l) {
    return ((std::size_t(stm) * 64 + std::size_t(k)) * 64 + std::size_t(q)) * 64 + std::size_t(l);
  }
  int& at(Color stm, Square k, Square q, Square l) { return plies_[index(stm, k, q, l)]; }
  template <typename Visit>
  void for_each(Visit visit) {
    for (Color stm : {White, Black})
      for (Square k = A1; k <= H8; ++k)
        for (Square q = A1; q <= H8; ++q)
          for (Square l = A1; l <= H8; ++l) visit(stm, k, q, l);
  }
  bool can_reach(Square k, Square q, Square l, int wanted) const {
    for (Bitboard b = king_attacks(k) & ~square_bb(q); b;)
      if (plies(Black, pop_lsb(b), q, l) == wanted) return true;
    for (Bitboard b = queen_attacks(q, square_bb(k) | l) & ~square_bb(k); b;)
      if (plies(Black, k, pop_lsb(b), l) == wanted) return true;
    return false;
  }
  bool is_lost(Square k, Square q, Square l, int depth) const {
    const Bitboard guarded = king_attacks(k) | queen_attacks(q, square_bb(k) | q);
    const Bitboard escapes = king_attacks(l) & ~(guarded & ~square_bb(q)) &
                             ~(distance(k, q) <= 1 ? square_bb(q) : Bitboard(0));
    if (!escapes) return depth == 0 && (queen_attacks(q, square_bb(k) | q) & l);
    if (escapes & q) return false;
    for (Bitboard b = escapes; b;) {
      const int value = plies(White, k, q, pop_lsb(b));
      if (value < 0 || value >= depth) return false;
    }
    return true;
  }

  std::vector<int> plies_;
};

class Bytes {
 public:
  void put(std::uint64_t value, int size) {
    for (int i = 0; i < size; ++i) data.push_back(std::uint8_t(value >> (8 * i)));
  }
  void align(std::size_t step) {
    while (data.size() % step) data.push_back(0);
  }
  std::vector<std::uint8_t> data;
};

// Compresses values the way the format prescribes: runs of the commonest value become pair
// symbols, symbols get canonical Huffman codes, and codes are packed into 64-byte blocks.
struct Compressed {
  static constexpr int BlockBits = 6;
  static constexpr int SpanBits = 7;

  explicit Compressed(const std::vector<int>& values) : count(values.size()) {
    std::map<int, std::uint64_t> histogram;
    for (int v : values) ++histogram[v];
    const int common = std::max_element(histogram.begin(), histogram.end(), [](auto& a, auto& b) {
                         return a.second < b.second;
                       })->first;

    struct Node {
      int left, right, length;
      std::uint64_t uses = 0;
      int bits = 0;
    };
    std::vector<Node> nodes;
    std::map<int, int> leaf;
    for (const auto& [value, uses] : histogram) {
      leaf[value] = int(nodes.size());
      nodes.push_back({value, 0xFFF, 1});
    }
    std::vector<int> runs{leaf[common]};
    for (int length = 2; length <= 16; length *= 2) {
      runs.push_back(int(nodes.size()));
      nodes.push_back({runs[runs.size() - 2], runs[runs.size() - 2], length});
    }

    std::vector<int> message;
    for (std::size_t at = 0; at < values.size();) {
      std::size_t run = 0;
      while (at + run < values.size() && run < 16 && values[at + run] == common) ++run;
      int symbol = leaf[values[at]];
      for (int r : runs)
        if (std::size_t(nodes[std::size_t(r)].length) <= run) symbol = r;
      message.push_back(symbol);
      ++nodes[std::size_t(symbol)].uses;
      at += std::size_t(nodes[std::size_t(symbol)].length);
    }

    // Plain Huffman construction to obtain code lengths.
    using Item = std::pair<std::uint64_t, std::vector<int>>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> queue;
    for (std::size_t i = 0; i < nodes.size(); ++i) queue.push({nodes[i].uses + 1, {int(i)}});
    while (queue.size() > 1) {
      Item a = queue.top();
      queue.pop();
      Item b = queue.top();
      queue.pop();
      a.first += b.first;
      a.second.insert(a.second.end(), b.second.begin(), b.second.end());
      for (int i : a.second) ++nodes[std::size_t(i)].bits;
      queue.push(a);
    }

    // Symbols are renumbered so that longer codes have smaller numbers.
    std::vector<int> order(nodes.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = int(i);
    std::stable_sort(order.begin(), order.end(), [&nodes](int a, int b) {
      return nodes[std::size_t(a)].bits > nodes[std::size_t(b)].bits;
    });
    std::vector<int> number(nodes.size());
    for (std::size_t i = 0; i < order.size(); ++i) number[std::size_t(order[i])] = int(i);
    maxBits = nodes[std::size_t(order.front())].bits;
    minBits = nodes[std::size_t(order.back())].bits;
    std::vector<std::uint64_t> codes(nodes.size());
    std::uint64_t code = 0;
    for (std::size_t i = 0; i < order.size(); ++i) {
      if (i) {
        const int previous = nodes[std::size_t(order[i - 1])].bits;
        const int current = nodes[std::size_t(order[i])].bits;
        code = (code + 1) >> (previous - current);
      }
      codes[i] = code;
    }
    for (int bits = minBits; bits <= maxBits; ++bits) {
      std::size_t first = 0;
      while (first < order.size() && nodes[std::size_t(order[first])].bits > bits) ++first;
      lowest.push_back(std::uint16_t(first));
    }
    for (int i : order) {
      const Node& node = nodes[std::size_t(i)];
      const int left = node.right == 0xFFF ? node.left : number[std::size_t(node.left)];
      const int right = node.right == 0xFFF ? 0xFFF : number[std::size_t(node.right)];
      tree.push_back(std::uint8_t(left));
      tree.push_back(std::uint8_t(left >> 8 | right << 4));
      tree.push_back(std::uint8_t(right >> 4));
    }

    std::vector<std::uint8_t> block(std::size_t(1) << BlockBits, 0);
    std::size_t used = 0;
    std::uint64_t held = 0;
    const auto flush = [&] {
      blocks.insert(blocks.end(), block.begin(), block.end());
      blockLengths.push_back(std::uint16_t(held - 1));
      std::fill(block.begin(), block.end(), std::uint8_t(0));
      used = held = 0;
    };
    for (int symbol : message) {
      const Node& node = nodes[std::size_t(symbol)];
      if (used + std::size_t(node.bits) > block.size() * 8) flush();
      const std::uint64_t bits = codes[std::size_t(number[std::size_t(symbol)])];
      for (int i = node.bits - 1; i >= 0; --i, ++used)
        if (bits >> i & 1) block[used / 8] |= std::uint8_t(0x80 >> (used % 8));
      held += std::uint64_t(node.length);
    }
    flush();

    std::uint64_t start = 0;
    std::uint32_t current = 0;
    for (std::uint64_t middle = 1 << (SpanBits - 1); middle < count + (1 << (SpanBits - 1)); middle += 1 << SpanBits) {
      while (current + 1 < blockLengths.size() && start + blockLengths[current] + 1 <= middle)
        start += blockLengths[current++] + 1u;
      sparse.put(current, 4);
      sparse.put(middle - start, 2);
    }
  }

  void write_sizes(Bytes& out, int flags) const {
    out.put(std::uint64_t(flags), 1);
    out.put(BlockBits, 1);
    out.put(SpanBits, 1);
    out.put(0, 1);
    out.put(blockLengths.size(), 4);
    out.put(std::uint64_t(maxBits), 1);
    out.put(std::uint64_t(minBits), 1);
    for (std::uint16_t symbol : lowest) out.put(symbol, 2);
    out.put(tree.size() / 3, 2);
    out.data.insert(out.data.end(), tree.begin(), tree.end());
    if (tree.size() / 3 % 2) out.put(0, 1);
  }

  std::uint64_t count;
  int minBits = 0;
  int maxBits = 0;
  std::vector<std::uint16_t> lowest;
  std::vector<std::uint8_t> tree;
  std::vector<std::uint16_t> blockLengths;
  std::vector<std::uint8_t> blocks;
  Bytes sparse;
};

void finish_file(Bytes& out, const std::vector<Compressed>& parts, const std::filesystem::path& path) {
  for (const Compressed& part : parts) out.data.insert(out.data.end(), part.sparse.data.begin(), part.sparse.data.end());
  for (const Compressed& part : parts)
    for (std::uint16_t length : part.blockLengths) out.put(length, 2);
  for (const Compressed& part : parts) {
    out.align(64);
    out.data.insert(out.data.end(), part.blocks.begin(), part.blocks.end());
  }
  out.align(64);
  // The checksum is only looked at to tell complete files from unfinished downloads.
  constexpr std::uint64_t Checksum = 0x0123456789ABCDEF;
  out.put(Checksum, 8);
  out.put(Checksum, 8);
  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char*>(out.data.data()), std::streamsize(out.data.size()));
}

// Placements of three different pieces up to board symmetry, in table order.
std::vector<std::array<Square, 3>> three_piece_placements() {
  const auto slope = [](Square s) { return int(rank_of(s)) - int(file_of(s)); };
  std::vector<Square> all, below, diagonal;
  for (Square s = A1; s <= H8; ++s) {
    all.push_back(s);
    if (slope(s) < 0) below.push_back(s);
    if (slope(s) == 0) diagonal.push_back(s);
  }
  const std::vector<Square> triangle{B1, C1, D1, C2, D2, D3};
  const std::vector<Square> shortDiagonal{A1, B2, C3, D4};
  std::vector<std::array<Square, 3>> placements;
  const auto extend = [&placements](const auto& firsts, const auto& seconds, const auto& thirds) {
    for (Square a : firsts)
      for (Square b : seconds)
        for (Square c : thirds)
          if (a != b && a != c && b != c) placements.push_back({a, b, c});
  };
  extend(triangle, all, all);
  extend(shortDiagonal, below, all);
  extend(shortDiagonal, diagonal, below);
  extend(shortDiagonal, diagonal, diagonal);
  return placements;
}

void write_queen_tables(const QueenEnding& truth, const std::filesystem::path& directory) {
  const auto placements = three_piece_placements();
  std::vector<int> results[ColorNb];
  std::vector<int> distances;
  for (const auto& [queen, king, loser] : placements) {
    for (Color stm : {White, Black}) {
      const int plies = truth.plies(stm, king, queen, loser);
      // Illegal positions may hold anything.
      results[stm].push_back(plies < 0 ? 2 : stm == White ? 4 : 0);
    }
    distances.push_back(std::max(1, truth.plies(White, king, queen, loser)));
  }

  Bytes wdl;
  for (int byte : {0x71, 0xE8, 0x23, 0x5D, 0x01, 0x00}) wdl.put(std::uint64_t(byte), 1);
  for (int code : {WhiteQueenCode, WhiteKingCode, BlackKingCode}) wdl.put(std::uint64_t(code << 4 | code), 1);
  wdl.align(2);
  const std::vector<Compressed> sides{Compressed(results[White]), Compressed(results[Black])};
  for (const Compressed& side : sides) side.write_sizes(wdl, 0);
  finish_file(wdl, sides, directory / "KQvK.rtbw");

  // Distances are numbered by frequency, with the original values kept in a map per result.
  std::map<int, int> histogram;
  for (int d : distances) ++histogram[d];
  std::vector<int> byFrequency;
  for (const auto& [distance, uses] : histogram) byFrequency.push_back(distance);
  std::sort(byFrequency.begin(), byFrequency.end(), [&](int a, int b) { return histogram[a] > histogram[b]; });
  std::vector<int> stored;
  for (int d : distances)
    stored.push_back(int(std::find(byFrequency.begin(), byFrequency.end(), d) - byFrequency.begin()));

  Bytes dtz;
  for (int byte : {0xD7, 0x66, 0x0C, 0xA5, 0x01, 0x00}) dtz.put(std::uint64_t(byte), 1);
  for (int code : {WhiteQueenCode, WhiteKingCode, BlackKingCode}) dtz.put(std::uint64_t(code), 1);
  dtz.align(2);
  const std::vector<Compressed> single{Compressed(stored)};
  constexpr int MappedInPlies = 2 | 4 | 8;
  single[0].write_sizes(dtz, MappedInPlies);
  dtz.put(byFrequency.size(), 1);
  for (int d : byFrequency) dtz.put(std::uint64_t(d - 1), 1);
  for (int other = 0; other < 3; ++other) dtz.put(0, 1);
  dtz.align(2);
  finish_file(dtz, single, directory / "KQvK.rtbz");
}

void write_pawn_table(const std::filesystem::path& directory) {
  Bytes out;
  for (int byte : {0x71, 0xE8, 0x23, 0x5D, 0x03}) out.put(std::uint64_t(byte), 1);
  std::vector<Compressed> parts;
  for (File file = FileA; file <= FileD; ++file) {
    out.put(0, 1);
    for (int code : {WhitePawnCode, WhiteKingCode, BlackKingCode}) out.put(std::uint64_t(code << 4 | code), 1);
    for (Color stm : {White, Black}) {
      std::vector<int> values;
      for (int loserCode = 0; loserCode < 62; ++loserCode)
        for (int kingCode = 0; kingCode < 63; ++kingCode)
          for (Rank rank = Rank2; rank <= Rank7; ++rank) {
            const Square pawn = make_square(file, rank);
            const Square king = Square(kingCode + (kingCode >= pawn));
            int loser = loserCode;
            for (int taken : {std::min<int>(pawn, king), std::max<int>(pawn, king)}) loser += loser >= taken;
            const bool legal = distance(king, Square(loser)) > 1 &&
                               !(stm == White && (pawn_attacks(White, pawn) & Square(loser)));
            const bool win = legal && endgame::kpk_is_win(king, pawn, Square(loser), stm == White);
            values.push_back(!win ? 2 : stm == White ? 4 : 0);
          }
      parts.emplace_back(values);
    }
  }
  out.align(2);
  for (const Compressed& part : parts) part.write_sizes(out, 0);
  finish_file(out, parts, directory / "KPvK.rtbw");
}

void check_searches_with_tables(const std::string& directory) {
  Search search(4);
  CHECK_EQ(search.open_tablebases(directory), 2);
  SearchLimits limits;
  limits.depth = 6;

  // At the root the tables rank the moves; deeper, a capture leads into a stored ending.
  for (const char* fen : {"8/8/8/3k4/8/8/8/KQ6 w - - 0 1", "7k/8/8/8/8/4Pp2/4K3/8 w - - 0 1"}) {
    search.clear();
    const SearchResult result = search.run(test::position(fen), limits);
    CHECK_IN(is_win(result.score) && result.tbHits > 0, fen);
  }
  search.settings.tablebasePieces = 2;
  CHECK_EQ(int(search.run(test::position("8/8/8/3k4/8/8/8/KQ6 w - - 0 1"), limits).tbHits), 0);
  search.settings.tablebasePieces = 7;

  // Too late to mate before the fifty-move rule applies, unless the rule is switched off.
  const Position late = test::position("8/8/8/3k4/8/8/8/KQ6 w - - 95 90");
  search.clear();
  const Value spoiled = search.run(late, limits).score;
  CHECK_IN(spoiled >= 0 && spoiled < 100, std::to_string(spoiled));

  Position pos = test::position("8/8/8/4k3/8/4K3/4P3/8 b - - 0 1");
  limits = {};
  limits.nodes = 3000;
  int plies = 0;
  while (plies < 150 && LegalMoves(pos).size() && !pos.is_draw_by_rule(0)) {
    pos.make(search.run(pos, limits).best);
    ++plies;
  }
  CHECK_IN(pos.checkers() && LegalMoves(pos).size() == 0, to_fen(pos));
}

// Damaged files may be refused or give wrong values, but must not lead the decoder astray.
void check_damaged_tables(const std::filesystem::path& directory, const char* name) {
  std::string intact;
  {
    std::ifstream file(directory / name, std::ios::binary);
    intact.assign(std::istreambuf_iterator<char>(file), {});
  }
  const auto count_answers = [&](const std::string& content) {
    std::ofstream(directory / name, std::ios::binary).write(content.data(), std::streamsize(content.size()));
    Tablebases tables;
    tables.open(directory.string());
    int answers = 0;
    for (Square loser = A1; loser <= H8; ++loser) {
      PositionSetup setup;
      setup.board[C3] = Piece(WhiteKingCode);
      setup.board[F5] = Piece(WhiteQueenCode);
      if (setup.board[loser] == NoPiece) setup.board[loser] = Piece(BlackKingCode);
      if (auto pos = Position::from_setup(setup)) answers += tables.probe_wdl(*pos) && tables.probe_dtz(*pos);
    }
    return answers;
  };

  CHECK(count_answers(intact) > 0);
  CHECK_EQ(count_answers(intact.substr(0, 200)), 0);
  CHECK_EQ(count_answers(intact.substr(0, intact.size() - 16) + std::string(16, '\0')), 0);
  for (const char filler : {'\0', '\xFF', '\x5A'})
    for (std::size_t at = 0; at + 16 < intact.size(); at += 1 + intact.size() / 10) {
      std::string damaged = intact;
      const std::size_t length = std::min<std::size_t>(intact.size() / 4, intact.size() - 16 - at);
      damaged.replace(at, length, length, filler);
      count_answers(damaged);
    }
  count_answers(intact);
}

struct TableDirectory {
  TableDirectory() { std::filesystem::create_directories(path); }
  ~TableDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
  std::filesystem::path path = "syzygy_test_tables";
};

Position place(Color stm, std::initializer_list<std::pair<Piece, Square>> pieces, bool swapped) {
  PositionSetup setup;
  for (const auto& [piece, square] : pieces)
    setup.board[std::size_t(swapped ? flip_rank(square) : square)] = Piece(swapped ? piece ^ 8 : piece);
  setup.sideToMove = swapped ? ~stm : stm;
  return *Position::from_setup(setup);
}

// Scatters the pieces of a table name such as KRvKP over the board.
std::optional<Position> random_ending(const std::string& name, std::mt19937& random) {
  PositionSetup setup;
  setup.sideToMove = Color(random() % 2);
  Color side = Color(random() % 2);
  // Pawns confined to the middle ranks often attack each other en passant.
  const Bitboard pawnSquares = random() % 2 ? rank_bb(Rank4) | rank_bb(Rank5) : ~(rank_bb(Rank1) | rank_bb(Rank8));
  for (char letter : name) {
    if (letter == 'v') {
      side = ~side;
      continue;
    }
    const PieceType type = PieceType(Pawn + int(std::string("PNBRQK").find(letter)));
    Square s;
    do s = Square(random() % 64);
    while (setup.board[s] != NoPiece || (type == Pawn && !(pawnSquares & s)));
    setup.board[s] = make_piece(side, type);
    if (type == Pawn && side != setup.sideToMove && relative_rank(side, s) == Rank4)
      setup.epSquare = Square(s - pawn_push(side));
  }
  return Position::from_setup(setup);
}

int sign_of(int value) { return (value > 0) - (value < 0); }

// Plies to the next capture, pawn move or mate according to the positions one move on.
int distance_by_successors(const Tablebases& tables, Position& pos) {
  const LegalMoves moves(pos);
  if (!moves.size()) return pos.checkers() ? -1 : 0;
  int quickestWin = 1000;
  int slowestLoss = 0;
  bool draw = false;
  for (const ScoredMove& entry : moves) {
    const bool zeroing = pos.is_capture(entry.move) || type_of(pos.piece_on(entry.move.from())) == Pawn;
    pos.make(entry.move);
    int distance = 0;
    if (!LegalMoves(pos).size()) {
      distance = pos.checkers() ? 1 : 0;
    } else if (zeroing) {
      const int result = -int(tables.probe_wdl(pos).value());
      distance = std::abs(result) == 1 ? 101 * result : sign_of(result);
    } else {
      distance = -tables.probe_dtz(pos).value();
      distance += sign_of(distance);
    }
    pos.unmake(entry.move);
    if (distance > 0) quickestWin = std::min(quickestWin, distance);
    slowestLoss = std::min(slowestLoss, distance);
    draw |= distance == 0;
  }
  return quickestWin < 1000 ? quickestWin : draw ? 0 : slowestLoss;
}

}  // namespace

TEST(syzygy_tables_probe_back_every_position) {
  const TableDirectory directory;
  const QueenEnding truth;
  write_queen_tables(truth, directory.path);
  write_pawn_table(directory.path);
  {
    Tablebases tables;
    CHECK_EQ(tables.open("missing_directory"), 0);
    CHECK_EQ(tables.max_pieces(), 0);
    CHECK_EQ(tables.open(directory.path.string()), 2);
    CHECK_EQ(tables.max_pieces(), 3);

    int step = 0;
    for (Color stm : {White, Black})
      for (Square king = A1; king <= H8; ++king)
        for (Square queen = A1; queen <= H8; ++queen)
          for (Square loser = A1; loser <= H8; ++loser) {
            const int plies = truth.plies(stm, king, queen, loser);
            if (plies == QueenEnding::Illegal || ++step % 3) continue;
            Position pos = place(stm, {{Piece(WhiteKingCode), king}, {Piece(WhiteQueenCode), queen}, {Piece(BlackKingCode), loser}},
                                 step % 2 == 0);
            const auto wdl = tables.probe_wdl(pos);
            const auto dtz = tables.probe_dtz(pos);
            CHECK_IN(wdl && dtz, to_fen(pos));
            if (!wdl || !dtz) return;
            const int expected = plies < 0 ? 0 : stm == White ? 2 : -2;
            CHECK_EQ_IN(int(*wdl), expected, to_fen(pos));
            if (expected) CHECK_EQ_IN(*dtz, stm == White ? plies : -std::max(1, plies), to_fen(pos));
          }

    for (Square pawn = A2; pawn <= H7; ++pawn)
      for (Square king = A1; king <= H8; ++king)
        for (Square loser = A1; loser <= H8; ++loser) {
          if (pawn == king || pawn == loser || distance(king, loser) <= 1) continue;
          const Color stm = ++step % 2 ? White : Black;
          if (stm == White && (pawn_attacks(White, pawn) & loser)) continue;
          Position pos = place(stm, {{Piece(WhiteKingCode), king}, {Piece(WhitePawnCode), pawn}, {Piece(BlackKingCode), loser}},
                               step % 4 < 2);
          const auto wdl = tables.probe_wdl(pos);
          CHECK_IN(wdl, to_fen(pos));
          if (!wdl) return;
          const bool win = endgame::kpk_is_win(king, pawn, loser, stm == White);
          CHECK_EQ_IN(int(*wdl), !win ? 0 : stm == White ? 2 : -2, to_fen(pos));
        }

    // Only moves that keep the win may share the best rank.
    Position pos = test::position("7k/8/6K1/8/8/8/8/1Q6 w - - 0 1");
    std::vector<Move> moves;
    for (const ScoredMove& entry : LegalMoves(pos)) moves.push_back(entry.move);
    const auto ranking = tables.rank_moves(pos, moves, true);
    CHECK(ranking && ranking->byDistance && ranking->moves.size() == moves.size());
    if (ranking)
      for (std::size_t i = 0; i < moves.size(); ++i) {
        pos.make(moves[i]);
        const auto wdl = tables.probe_wdl(pos);
        const bool keepsWin = wdl == Wdl::Loss;
        pos.unmake(moves[i]);
        CHECK_EQ(ranking->moves[i].rank == 1000, keepsWin);
      }
  }
  check_searches_with_tables(directory.path.string());

  check_damaged_tables(directory.path, "KQvK.rtbw");
  check_damaged_tables(directory.path, "KQvK.rtbz");
}

// Runs with RUBY_SYZYGY set to a directory with all published tables up to some number of pieces.
TEST(syzygy_published_tables) {
  const char* directory = std::getenv("RUBY_SYZYGY");
  if (!directory) return;
  Tablebases tables;
  CHECK(tables.open(directory) > 0);

  // Results and distances confirmed with Stockfish.
  struct Known {
    const char* fen;
    int wdl;
    int dtz;
  };
  constexpr Known Endings[] = {
      {"8/8/8/8/8/4k3/7N/K2B4 b - - 0 1", -2, -63},  {"8/8/8/4k3/2r5/8/7Q/K7 b - - 0 1", -2, -58},
      {"8/K7/7n/8/k7/6R1/8/8 w - - 0 1", 2, 46},     {"6K1/8/7Q/8/8/8/3pk3/8 w - - 0 1", 2, 45},
      {"8/8/1k6/8/3Pp2K/8/8/8 b - d3 0 1", 2, 1},    {"8/8/1k6/8/3Pp2K/8/8/8 b - - 0 1", 0, 0},
      {"8/K7/6k1/6Pp/8/8/8/8 w - h6 0 1", 0, 0},     {"8/K7/6k1/6Pp/8/8/8/8 w - - 0 1", -2, -1},
  };
  for (const Known& ending : Endings) {
    Position pos = test::position(ending.fen);
    CHECK_EQ_IN(int(tables.probe_wdl(pos).value()), ending.wdl, ending.fen);
    CHECK_EQ_IN(tables.probe_dtz(pos).value(), ending.dtz, ending.fen);
  }

  std::mt19937 random(7);
  for (const auto& entry : std::filesystem::directory_iterator(directory)) {
    if (entry.path().extension() != ".rtbw") continue;
    for (int checked = 0; checked < 300;) {
      auto pos = random_ending(entry.path().stem().string(), random);
      if (!pos) continue;
      ++checked;
      const int wdl = int(tables.probe_wdl(*pos).value());
      const int dtz = tables.probe_dtz(*pos).value();
      const int expected = distance_by_successors(tables, *pos);
      CHECK_EQ_IN(sign_of(dtz), sign_of(wdl), to_fen(*pos));
      // Tables may round distances up by one ply.
      CHECK_IN(sign_of(expected) == sign_of(dtz) && std::abs(expected - dtz) <= 1, to_fen(*pos));
    }
  }
}
