#include "endgame/syzygy.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <unordered_map>

#include "chess/movegen.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ruby::syzygy {

namespace {

constexpr int MaxTablePieces = 7;

enum class Kind { Wdl, Dtz };
enum class Outcome { Failed, Ok, OtherSideStored, ZeroingMoveIsBest };

enum TableFlag : int {
  SideFlag = 1,
  MappedFlag = 2,
  WinPliesFlag = 4,
  LossPliesFlag = 8,
  WideFlag = 16,
  SingleValueFlag = 128
};

template <typename T>
T little_endian(const std::uint8_t* bytes) {
  T value = 0;
  for (std::size_t i = 0; i < sizeof(T); ++i) value = T(value | T(bytes[i]) << (8 * i));
  return value;
}

template <typename T>
T big_endian(const std::uint8_t* bytes) {
  T value = 0;
  for (std::size_t i = 0; i < sizeof(T); ++i) value = T(value << 8 | bytes[i]);
  return value;
}

class MappedFile {
 public:
  MappedFile() = default;
  MappedFile(const MappedFile&) = delete;
  MappedFile& operator=(const MappedFile&) = delete;

#ifdef _WIN32
  ~MappedFile() {
    if (data_) UnmapViewOfFile(data_);
    if (mapping_) CloseHandle(mapping_);
  }
  bool open(const std::filesystem::path& path) {
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    GetFileSizeEx(file, &size);
    size_ = std::size_t(size.QuadPart);
    if (size_) mapping_ = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    CloseHandle(file);
    if (mapping_) data_ = static_cast<const std::uint8_t*>(MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0));
    return data_ != nullptr;
  }
#else
  ~MappedFile() {
    if (data_) munmap(const_cast<std::uint8_t*>(data_), size_);
  }
  bool open(const std::filesystem::path& path) {
    const int file = ::open(path.c_str(), O_RDONLY);
    if (file < 0) return false;
    struct stat info {};
    if (fstat(file, &info) == 0 && info.st_size > 0) {
      size_ = std::size_t(info.st_size);
      void* view = mmap(nullptr, size_, PROT_READ, MAP_SHARED, file, 0);
      if (view != MAP_FAILED) data_ = static_cast<const std::uint8_t*>(view);
    }
    ::close(file);
    return data_ != nullptr;
  }
#endif

  const std::uint8_t* data() const { return data_; }
  std::size_t size() const { return size_; }

 private:
#ifdef _WIN32
  HANDLE mapping_ = nullptr;
#endif
  const std::uint8_t* data_ = nullptr;
  std::size_t size_ = 0;
};

constexpr int off_diagonal(Square s) { return int(rank_of(s)) - int(file_of(s)); }

// Square numberings and combination counts shared by all tables.
struct Geometry {
  int belowDiagonal[SquareNb] = {};
  int triangle[SquareNb] = {};
  int kings[10][SquareNb] = {};
  std::uint64_t binomial[7][64] = {};
  int pawnOrder[SquareNb] = {};
  std::uint64_t leadPawnIndex[6][SquareNb] = {};
  std::uint64_t leadPawnSize[6][4] = {};

  Geometry() {
    int code = 0;
    for (Square s = A1; s <= H8; ++s)
      if (off_diagonal(s) < 0) belowDiagonal[s] = code++;

    code = 0;
    for (Square s = A1; s <= D4; ++s)
      if (off_diagonal(s) < 0 && file_of(s) <= FileD) triangle[s] = code++;
    for (Square s = A1; s <= D4; ++s)
      if (off_diagonal(s) == 0) triangle[s] = code++;

    // King pairs with the first king in the a1-d1-d4 triangle; pairs on the diagonal come last.
    std::vector<std::pair<int, Square>> onDiagonal;
    code = 0;
    for (int zone = 0; zone < 10; ++zone)
      for (Square first = A1; first <= D4; ++first) {
        if (off_diagonal(first) > 0 || file_of(first) > FileD || triangle[first] != zone) continue;
        for (Square second = A1; second <= H8; ++second) {
          if ((king_attacks(first) | first) & second) continue;
          if (off_diagonal(first) == 0 && off_diagonal(second) > 0) continue;
          if (off_diagonal(first) == 0 && off_diagonal(second) == 0)
            onDiagonal.emplace_back(zone, second);
          else
            kings[zone][second] = code++;
        }
      }
    for (const auto& [zone, second] : onDiagonal) kings[zone][second] = code++;

    binomial[0][0] = 1;
    for (int n = 1; n < 64; ++n)
      for (int k = 0; k < 7 && k <= n; ++k)
        binomial[k][n] = (k > 0 ? binomial[k - 1][n - 1] : 0) + (k < n ? binomial[k][n - 1] : 0);

    // The leading pawn is the one nearest the edge and, on that file, the least advanced.
    int available = 47;
    for (int count = 1; count <= 5; ++count)
      for (File f = FileA; f <= FileD; ++f) {
        std::uint64_t index = 0;
        for (Rank r = Rank2; r <= Rank7; ++r) {
          const Square s = make_square(f, r);
          if (count == 1) {
            pawnOrder[s] = available--;
            pawnOrder[flip_file(s)] = available--;
          }
          leadPawnIndex[count][s] = index;
          index += binomial[count - 1][pawnOrder[s]];
        }
        leadPawnSize[count][f] = index;
      }
  }
};

const Geometry& geometry() {
  static const Geometry instance;
  return instance;
}

constexpr int Damaged = -1;

// One compressed value sequence: canonical Huffman codes over symbols that expand into pairs.
struct Pairs {
  int flags = 0;
  int singleValue = 0;
  int minLength = 0;
  std::uint64_t blockSize = 0;
  std::uint64_t span = 0;
  std::uint64_t sparseCount = 0;
  std::uint32_t blockCount = 0;
  std::uint32_t lengthCount = 0;
  const std::uint8_t* lowestSymbol = nullptr;
  const std::uint8_t* tree = nullptr;
  const std::uint8_t* sparse = nullptr;
  const std::uint8_t* blockLengths = nullptr;
  const std::uint8_t* blocks = nullptr;
  const std::uint8_t* fileEnd = nullptr;
  std::vector<std::uint64_t> base;
  std::vector<std::uint8_t> symbolLength;

  Piece pieces[MaxTablePieces] = {};
  int groupLength[MaxTablePieces + 1] = {};
  std::uint64_t groupFactor[MaxTablePieces + 1] = {};
  int groups = 0;
  std::uint32_t mapIndex[4] = {};
  int mapSize[4] = {};

  int left(int symbol) const {
    const std::uint8_t* entry = tree + 3 * symbol;
    return (entry[1] & 0xF) << 8 | entry[0];
  }
  int right(int symbol) const {
    const std::uint8_t* entry = tree + 3 * symbol;
    return entry[2] << 4 | entry[1] >> 4;
  }

  std::uint64_t positions() const { return groupFactor[groups]; }

  // Damaged when the data contradict themselves, as in files that were not downloaded completely.
  int value_at(std::uint64_t index) const;
};

int Pairs::value_at(std::uint64_t index) const {
  if (flags & SingleValueFlag) return singleValue;
  if (index >= positions()) return Damaged;

  // Every sparse entry locates the value in the middle of its span; walk to the wanted block.
  const std::uint8_t* entry = sparse + 6 * (index / span);
  std::uint32_t block = little_endian<std::uint32_t>(entry);
  std::int64_t offset = little_endian<std::uint16_t>(entry + 4);
  offset += std::int64_t(index % span) - std::int64_t(span / 2);
  if (block >= lengthCount) return Damaged;
  const auto last = [this](std::uint32_t b) { return std::int64_t(little_endian<std::uint16_t>(blockLengths + 2 * b)); };
  while (offset < 0) {
    if (block == 0) return Damaged;
    offset += last(--block) + 1;
  }
  while (offset > last(block)) {
    offset -= last(block) + 1;
    if (++block >= lengthCount) return Damaged;
  }
  if (block >= blockCount) return Damaged;

  const std::uint8_t* next = blocks + std::uint64_t(block) * blockSize;
  std::uint64_t bits = big_endian<std::uint64_t>(next);
  next += 8;
  int available = 64;
  int symbol;
  while (true) {
    int length = 0;
    while (bits < base[std::size_t(length)]) ++length;
    const int real = length + minLength;
    symbol = int((bits - base[std::size_t(length)]) >> (64 - real)) +
             little_endian<std::uint16_t>(lowestSymbol + 2 * length);
    if (std::size_t(symbol) >= symbolLength.size()) return Damaged;
    if (offset <= symbolLength[std::size_t(symbol)]) break;
    offset -= symbolLength[std::size_t(symbol)] + 1;
    bits <<= real;
    available -= real;
    if (available <= 32) {
      if (fileEnd - next < 4) return Damaged;
      available += 32;
      bits |= std::uint64_t(big_endian<std::uint32_t>(next)) << (64 - available);
      next += 4;
    }
  }

  while (symbolLength[std::size_t(symbol)]) {
    const int first = left(symbol);
    if (offset <= symbolLength[std::size_t(first)]) {
      symbol = first;
    } else {
      offset -= symbolLength[std::size_t(first)] + 1;
      symbol = right(symbol);
    }
  }
  return left(symbol);
}

constexpr Material swap_sides(Material m) { return m << 32 | m >> 32; }

struct TableFile {
  std::filesystem::path path;
  std::atomic<int> status{0};  // 0 untouched, 1 usable, -1 missing or damaged
  MappedFile file;
  Pairs pairs[ColorNb][4];
  const std::uint8_t* map = nullptr;
};

struct Table {
  Material key = 0;
  int pieceCount = 0;
  int pawns[ColorNb] = {};
  bool hasPawns = false;
  bool hasUniquePiece = false;
  TableFile files[2];

  bool symmetric() const { return key == swap_sides(key); }
  bool pawns_on_both_sides() const { return pawns[White] && pawns[Black]; }
};

bool parse_name(const std::string& name, Table& table) {
  Color side = White;
  int kings[ColorNb] = {};
  for (char letter : name) {
    if (letter == 'v') {
      if (side == Black) return false;
      side = Black;
      continue;
    }
    constexpr std::string_view Letters = "PNBRQK";
    const std::size_t kind = Letters.find(letter);
    if (kind == std::string_view::npos) return false;
    const PieceType type = PieceType(Pawn + int(kind));
    table.key += material_unit(make_piece(side, type));
    kings[side] += type == King;
    table.pawns[side] += type == Pawn;
    ++table.pieceCount;
  }
  if (kings[White] != 1 || kings[Black] != 1 || table.pieceCount < 3 || table.pieceCount > MaxTablePieces)
    return false;
  table.hasPawns = table.pawns[White] + table.pawns[Black] > 0;
  for (Color c : {White, Black})
    for (PieceType type : {Pawn, Knight, Bishop, Rook, Queen})
      table.hasUniquePiece |= material_count(table.key, make_piece(c, type)) == 1;
  return true;
}

// Splits the stored piece sequence into groups that are encoded together and works out how much
// each group contributes to a position's index.
void set_groups(const Table& table, Pairs& pairs, const int order[2], int file) {
  const Geometry& g = geometry();
  int lead = table.hasPawns ? 0 : table.hasUniquePiece ? 3 : 2;
  int n = 0;
  pairs.groupLength[0] = 1;
  for (int i = 1; i < table.pieceCount; ++i)
    if (--lead > 0 || pairs.pieces[i] == pairs.pieces[i - 1])
      ++pairs.groupLength[n];
    else
      pairs.groupLength[++n] = 1;
  pairs.groups = ++n;
  if (n < MaxTablePieces) pairs.groupLength[n] = 0;

  const bool bothPawns = table.pawns_on_both_sides();
  int next = bothPawns ? 2 : 1;
  int free = 64 - pairs.groupLength[0] - (bothPawns ? pairs.groupLength[1] : 0);
  std::uint64_t factor = 1;
  for (int k = 0; next < n || k == order[0] || k == order[1]; ++k) {
    if (k == order[0]) {
      pairs.groupFactor[0] = factor;
      factor *= table.hasPawns ? g.leadPawnSize[pairs.groupLength[0]][file]
                               : std::uint64_t(table.hasUniquePiece ? 31332 : 462);
    } else if (k == order[1]) {
      pairs.groupFactor[1] = factor;
      factor *= g.binomial[pairs.groupLength[1]][48 - pairs.groupLength[0]];
    } else {
      pairs.groupFactor[next] = factor;
      factor *= g.binomial[pairs.groupLength[next]][free];
      free -= pairs.groupLength[next++];
    }
  }
  pairs.groupFactor[n] = factor;
}

class DamagedTable {};

// Walks through a mapped file, refusing to step outside it.
class Cursor {
 public:
  explicit Cursor(const MappedFile& file) : begin_(file.data()), at_(begin_), end_(begin_ + file.size()) {}

  const std::uint8_t* take(std::uint64_t size) {
    if (size > std::uint64_t(end_ - at_)) throw DamagedTable();
    const std::uint8_t* start = at_;
    at_ += size;
    return start;
  }
  int byte() { return *take(1); }
  void align(int step) {
    const std::uint64_t misaligned = std::uint64_t(at_ - begin_) % std::uint64_t(step);
    if (misaligned) take(std::uint64_t(step) - misaligned);
  }
  const std::uint8_t* position() const { return at_; }
  const std::uint8_t* end() const { return end_; }

 private:
  const std::uint8_t* begin_;
  const std::uint8_t* at_;
  const std::uint8_t* end_;
};

enum class Visit : std::uint8_t { Pending, Open, Done };

void expand_symbol(Pairs& pairs, int symbol, std::vector<Visit>& visits) {
  visits[std::size_t(symbol)] = Visit::Open;
  int length = 0;
  if (const int right = pairs.right(symbol); right != 0xFFF) {
    length = 1;
    for (int child : {pairs.left(symbol), right}) {
      // A symbol that contains itself would never end.
      if (std::size_t(child) >= visits.size() || visits[std::size_t(child)] == Visit::Open) throw DamagedTable();
      if (visits[std::size_t(child)] == Visit::Pending) expand_symbol(pairs, child, visits);
      length += pairs.symbolLength[std::size_t(child)];
    }
    if (length > 0xFF) throw DamagedTable();
  }
  pairs.symbolLength[std::size_t(symbol)] = std::uint8_t(length);
  visits[std::size_t(symbol)] = Visit::Done;
}

void read_sizes(Pairs& pairs, Cursor& in) {
  pairs.flags = in.byte();
  if (pairs.flags & SingleValueFlag) {
    pairs.singleValue = in.byte();
    return;
  }
  const int blockBits = in.byte();
  const int spanBits = in.byte();
  if (blockBits > 30 || spanBits > 40) throw DamagedTable();
  pairs.blockSize = 1ULL << blockBits;
  pairs.span = 1ULL << spanBits;
  pairs.sparseCount = (pairs.positions() + pairs.span - 1) / pairs.span;
  const int padding = in.byte();
  pairs.blockCount = little_endian<std::uint32_t>(in.take(4));
  pairs.lengthCount = pairs.blockCount + std::uint32_t(padding);
  const int maxLength = in.byte();
  pairs.minLength = in.byte();
  const int lengths = maxLength - pairs.minLength + 1;
  if (pairs.minLength < 1 || maxLength > 32 || lengths < 1) throw DamagedTable();
  pairs.lowestSymbol = in.take(2 * std::uint64_t(lengths));

  // base[i] is the smallest code of length minLength + i, left-aligned in 64 bits.
  const auto lowest = [&pairs](int i) { return std::uint64_t(little_endian<std::uint16_t>(pairs.lowestSymbol + 2 * i)); };
  pairs.base.assign(std::size_t(lengths), 0);
  for (int i = lengths - 2; i >= 0; --i)
    pairs.base[std::size_t(i)] = (pairs.base[std::size_t(i + 1)] + lowest(i) - lowest(i + 1)) / 2;
  for (int i = 0; i < lengths; ++i) pairs.base[std::size_t(i)] <<= 64 - i - pairs.minLength;

  const int symbols = little_endian<std::uint16_t>(in.take(2));
  pairs.tree = in.take(3 * std::uint64_t(symbols));
  if (symbols & 1) in.take(1);
  pairs.symbolLength.assign(std::size_t(symbols), 0);
  std::vector<Visit> visits(std::size_t(symbols), Visit::Pending);
  for (int symbol = 0; symbol < symbols; ++symbol)
    if (visits[std::size_t(symbol)] == Visit::Pending) expand_symbol(pairs, symbol, visits);
}

// The stored pieces must be those of the table's name, pawns first.
void check_pieces(const Table& table, const Pairs& pairs) {
  Material material = 0;
  for (int i = 0; i < table.pieceCount; ++i) {
    const PieceType type = type_of(pairs.pieces[i]);
    if (type < Pawn || type > King) throw DamagedTable();
    if (i < table.pawns[White] + table.pawns[Black] && type != Pawn) throw DamagedTable();
    material += material_unit(pairs.pieces[i]);
  }
  if (material != table.key) throw DamagedTable();
}

void parse(const Table& table, Kind kind, TableFile& target) {
  constexpr std::uint8_t Magic[2][4] = {{0x71, 0xE8, 0x23, 0x5D}, {0xD7, 0x66, 0x0C, 0xA5}};
  Cursor in(target.file);
  if (target.file.size() % 64 != 16 || std::memcmp(in.take(4), Magic[int(kind)], 4) != 0) throw DamagedTable();
  // Files end with a 16-byte checksum. A blank one means that a download was never finished.
  if (std::all_of(in.end() - 16, in.end(), [](std::uint8_t byte) { return byte == 0; })) throw DamagedTable();
  const int layout = in.byte();
  if (((layout & 1) != 0) == table.symmetric() || ((layout & 2) != 0) != table.hasPawns) throw DamagedTable();

  const int sides = kind == Kind::Wdl && !table.symmetric() ? 2 : 1;
  const int files = table.hasPawns ? 4 : 1;
  const bool bothPawns = table.pawns_on_both_sides();
  for (int f = 0; f < files; ++f) {
    const int first = in.byte();
    const int second = bothPawns ? in.byte() : 0xFF;
    const int order[2][2] = {{first & 0xF, second & 0xF}, {first >> 4, second >> 4}};
    for (int k = 0; k < table.pieceCount; ++k) {
      const int packed = in.byte();
      for (int side = 0; side < sides; ++side)
        target.pairs[side][f].pieces[k] = Piece(side ? packed >> 4 : packed & 0xF);
    }
    for (int side = 0; side < sides; ++side) {
      Pairs& pairs = target.pairs[side][f];
      check_pieces(table, pairs);
      set_groups(table, pairs, order[side], f);
      pairs.fileEnd = in.end();
    }
  }
  in.align(2);

  const auto each = [&](auto action) {
    for (int f = 0; f < files; ++f)
      for (int side = 0; side < sides; ++side) action(target.pairs[side][f]);
  };
  each([&in](Pairs& pairs) { read_sizes(pairs, in); });

  if (kind == Kind::Dtz) {
    target.map = in.position();
    for (int f = 0; f < files; ++f) {
      Pairs& pairs = target.pairs[0][f];
      if (!(pairs.flags & MappedFlag)) continue;
      const bool wide = (pairs.flags & WideFlag) != 0;
      if (wide) in.align(2);
      for (int i = 0; i < 4; ++i) {
        const auto offset = std::uint32_t(in.position() - target.map);
        const int width = wide ? 2 : 1;
        pairs.mapSize[i] = wide ? little_endian<std::uint16_t>(in.take(2)) : in.byte();
        pairs.mapIndex[i] = offset / std::uint32_t(width) + 1;
        in.take(std::uint64_t(width) * std::uint64_t(pairs.mapSize[i]));
      }
    }
    in.align(2);
  }

  each([&in](Pairs& pairs) { pairs.sparse = in.take(6 * pairs.sparseCount); });
  each([&in](Pairs& pairs) { pairs.blockLengths = in.take(2 * std::uint64_t(pairs.lengthCount)); });
  each([&in](Pairs& pairs) {
    if (!pairs.blockCount) return;
    in.align(64);
    pairs.blocks = in.take(pairs.blockCount * pairs.blockSize);
  });
}

int dtz_before_zeroing(Wdl wdl) {
  switch (wdl) {
    case Wdl::Win: return 1;
    case Wdl::CursedWin: return 101;
    case Wdl::BlessedLoss: return -101;
    case Wdl::Loss: return -1;
    default: return 0;
  }
}

constexpr int sign_of(int value) { return (value > 0) - (value < 0); }
constexpr Wdl operator-(Wdl wdl) { return Wdl(-int(wdl)); }

bool is_zeroing(const Position& pos, Move m) {
  return pos.is_capture(m) || type_of(pos.piece_on(m.from())) == Pawn;
}

}  // namespace

class Tablebases::Library {
 public:
  int open(const std::string& directories) {
    constexpr char Separator =
#ifdef _WIN32
        ';';
#else
        ':';
#endif
    int found = 0;
    std::size_t begin = 0;
    while (begin <= directories.size()) {
      const std::size_t end = std::min(directories.find(Separator, begin), directories.size());
      const std::filesystem::path directory = directories.substr(begin, end - begin);
      begin = end + 1;
      if (directory.empty()) continue;
      std::error_code error;
      for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        const std::filesystem::path& path = entry.path();
        const bool wdl = path.extension() == ".rtbw";
        if (!wdl && path.extension() != ".rtbz") continue;
        auto table = std::make_unique<Table>();
        if (!parse_name(path.stem().string(), *table)) continue;
        std::unique_ptr<Table>& slot = tables_[table->key];
        if (!slot) slot = std::move(table);
        TableFile& file = slot->files[wdl ? 0 : 1];
        if (!file.path.empty()) continue;
        file.path = path;
        if (!wdl) continue;
        ++found;
        maxPieces = std::max(maxPieces, slot->pieceCount);
      }
    }
    return found;
  }

  template <bool ZeroingMoves>
  Wdl search(Position& pos, Outcome& outcome) const {
    Wdl best = Wdl::Loss;
    const LegalMoves moves(pos);
    int tried = 0;
    for (const ScoredMove& entry : moves) {
      const Move m = entry.move;
      if (!pos.is_capture(m) && !(ZeroingMoves && type_of(pos.piece_on(m.from())) == Pawn)) continue;
      ++tried;
      pos.make(m);
      const Wdl value = -search<false>(pos, outcome);
      pos.unmake(m);
      if (outcome == Outcome::Failed) return Wdl::Draw;
      if (value > best) {
        best = value;
        if (value == Wdl::Win) {
          outcome = Outcome::ZeroingMoveIsBest;
          return value;
        }
      }
    }

    // Tables know nothing about en passant and hold arbitrary values where a capture decides, so
    // the table is only consulted while other moves remain.
    const bool exhausted = tried && tried == moves.size();
    Wdl value = best;
    if (!exhausted) {
      value = Wdl(probe(Kind::Wdl, pos, outcome, Wdl::Draw));
      if (outcome == Outcome::Failed) return Wdl::Draw;
    }
    if (best >= value) {
      outcome = best > Wdl::Draw || exhausted ? Outcome::ZeroingMoveIsBest : Outcome::Ok;
      return best;
    }
    outcome = Outcome::Ok;
    return value;
  }

  int dtz(Position& pos, Outcome& outcome) const {
    outcome = Outcome::Ok;
    const Wdl wdl = search<true>(pos, outcome);
    if (outcome == Outcome::Failed || wdl == Wdl::Draw) return 0;
    if (outcome == Outcome::ZeroingMoveIsBest) return dtz_before_zeroing(wdl);

    const int stored = probe(Kind::Dtz, pos, outcome, wdl);
    if (outcome == Outcome::Failed) return 0;
    const bool drawnByRule = wdl == Wdl::BlessedLoss || wdl == Wdl::CursedWin;
    if (outcome != Outcome::OtherSideStored)
      return (stored + 100 * drawnByRule) * sign_of(int(wdl));

    // Only the opponent's view is stored, so look one move ahead for the quickest progress.
    outcome = Outcome::Ok;
    int best = 0xFFFF;
    for (const ScoredMove& entry : LegalMoves(pos)) {
      const bool zeroing = is_zeroing(pos, entry.move);
      pos.make(entry.move);
      int distance = zeroing ? -dtz_before_zeroing(search<false>(pos, outcome)) : -dtz(pos, outcome);
      if (distance == 1 && pos.checkers() && LegalMoves(pos).size() == 0) best = 1;
      if (!zeroing) distance += sign_of(distance);
      if (distance < best && sign_of(distance) == sign_of(int(wdl))) best = distance;
      pos.unmake(entry.move);
      if (outcome == Outcome::Failed) return 0;
    }
    return best == 0xFFFF ? -1 : best;
  }

  int maxPieces = 0;

 private:
  int probe(Kind kind, const Position& pos, Outcome& outcome, Wdl wdl) const;

  bool ready(const Table& table, Kind kind, TableFile& file) const {
    const int status = file.status.load(std::memory_order_acquire);
    if (status) return status > 0;
    const std::lock_guard lock(mutex_);
    if (file.status.load(std::memory_order_relaxed)) return file.status > 0;
    bool usable = false;
    if (!file.path.empty() && file.file.open(file.path)) {
      try {
        parse(table, kind, file);
        usable = true;
      } catch (const DamagedTable&) {
      }
    }
    file.status.store(usable ? 1 : -1, std::memory_order_release);
    return usable;
  }

  mutable std::mutex mutex_;
  std::unordered_map<Material, std::unique_ptr<Table>> tables_;
};

int Tablebases::Library::probe(Kind kind, const Position& pos, Outcome& outcome, Wdl wdl) const {
  if (popcount(pos.occupied()) == 2) return 0;
  auto found = tables_.find(pos.material());
  if (found == tables_.end()) found = tables_.find(swap_sides(pos.material()));
  if (found == tables_.end() || !ready(*found->second, kind, found->second->files[int(kind)])) {
    outcome = Outcome::Failed;
    return 0;
  }
  const Table& table = *found->second;
  TableFile& file = found->second->files[int(kind)];
  const Geometry& g = geometry();

  // Tables see the stronger side as White, and balanced material always with White to move.
  const bool swapped = table.symmetric() ? pos.side_to_move() == Black : pos.material() != table.key;
  const int colorFlip = swapped ? 8 : 0;
  const int squareFlip = swapped ? 56 : 0;
  const int side = int(swapped) ^ int(pos.side_to_move());

  Square squares[MaxTablePieces];
  Piece pieces[MaxTablePieces];
  int size = 0;
  int leading = 0;
  int tableFile = 0;
  Bitboard leadPawns = 0;
  const auto lessAdvanced = [&g](Square a, Square b) { return g.pawnOrder[a] < g.pawnOrder[b]; };
  if (table.hasPawns) {
    const Piece pawn = Piece(file.pairs[0][0].pieces[0] ^ colorFlip);
    leadPawns = pos.pieces(color_of(pawn), Pawn);
    for (Bitboard b = leadPawns; b;) squares[size++] = Square(pop_lsb(b) ^ squareFlip);
    leading = size;
    std::swap(squares[0], *std::max_element(squares, squares + leading, lessAdvanced));
    tableFile = std::min<int>(file_of(squares[0]), 7 - file_of(squares[0]));
  }

  const Pairs& pairs = file.pairs[kind == Kind::Wdl && !table.symmetric() ? side : 0][tableFile];
  if (kind == Kind::Dtz && (pairs.flags & SideFlag) != side && (!table.symmetric() || table.hasPawns)) {
    outcome = Outcome::OtherSideStored;
    return 0;
  }

  for (Bitboard b = pos.occupied() ^ leadPawns; b; ++size) {
    const Square s = pop_lsb(b);
    squares[size] = Square(s ^ squareFlip);
    pieces[size] = Piece(pos.piece_on(s) ^ colorFlip);
  }
  for (int i = leading; i < size - 1; ++i)
    for (int j = i; j < size; ++j)
      if (pairs.pieces[i] == pieces[j]) {
        std::swap(pieces[i], pieces[j]);
        std::swap(squares[i], squares[j]);
        break;
      }

  if (file_of(squares[0]) > FileD)
    for (int i = 0; i < size; ++i) squares[i] = flip_file(squares[i]);

  std::uint64_t index;
  if (table.hasPawns) {
    index = g.leadPawnIndex[leading][squares[0]];
    std::stable_sort(squares + 1, squares + leading, lessAdvanced);
    for (int i = 1; i < leading; ++i) index += g.binomial[i][g.pawnOrder[squares[i]]];
  } else {
    if (rank_of(squares[0]) > Rank4)
      for (int i = 0; i < size; ++i) squares[i] = flip_rank(squares[i]);
    for (int i = 0; i < pairs.groupLength[0]; ++i) {
      if (off_diagonal(squares[i]) == 0) continue;
      if (off_diagonal(squares[i]) > 0)
        for (int j = i; j < size; ++j)
          squares[j] = make_square(File(rank_of(squares[j])), Rank(file_of(squares[j])));
      break;
    }

    const Square a = squares[0];
    const Square b = squares[1];
    if (!table.hasUniquePiece) {
      index = std::uint64_t(g.kings[g.triangle[a]][b]);
    } else {
      const Square c = squares[2];
      const int shiftB = b > a;
      const int shiftC = (c > a) + (c > b);
      if (off_diagonal(a))
        index = std::uint64_t((g.triangle[a] * 63 + (b - shiftB)) * 62 + c - shiftC);
      else if (off_diagonal(b))
        index = std::uint64_t((6 * 63 + rank_of(a) * 28 + g.belowDiagonal[b]) * 62 + c - shiftC);
      else if (off_diagonal(c))
        index = std::uint64_t(6 * 63 * 62 + 4 * 28 * 62 + rank_of(a) * 7 * 28 +
                              (rank_of(b) - shiftB) * 28 + g.belowDiagonal[c]);
      else
        index = std::uint64_t(6 * 63 * 62 + 4 * 28 * 62 + 4 * 7 * 28 + rank_of(a) * 7 * 6 +
                              (rank_of(b) - shiftB) * 6 + (rank_of(c) - shiftC));
    }
  }

  index *= pairs.groupFactor[0];
  Square* group = squares + pairs.groupLength[0];
  bool remainingPawns = table.pawns_on_both_sides();
  for (int next = 1; next < pairs.groups; ++next) {
    std::sort(group, group + pairs.groupLength[next]);
    std::uint64_t code = 0;
    for (int i = 0; i < pairs.groupLength[next]; ++i) {
      const auto earlier = std::count_if(squares, group, [&](Square s) { return group[i] > s; });
      code += g.binomial[i + 1][group[i] - earlier - 8 * remainingPawns];
    }
    remainingPawns = false;
    index += code * pairs.groupFactor[next];
    group += pairs.groupLength[next];
  }

  int value = pairs.value_at(index);
  constexpr int MapOrder[] = {1, 3, 0, 2, 0};
  const int section = MapOrder[int(wdl) + 2];
  const bool mapped = kind == Kind::Dtz && (pairs.flags & MappedFlag);
  if (value == Damaged || (kind == Kind::Wdl && value > 4) || (mapped && value >= pairs.mapSize[section])) {
    file.status.store(-1, std::memory_order_relaxed);
    outcome = Outcome::Failed;
    return 0;
  }
  if (kind == Kind::Wdl) return value - 2;

  if (mapped) {
    const std::uint32_t at = pairs.mapIndex[section] + std::uint32_t(value);
    value = pairs.flags & WideFlag ? little_endian<std::uint16_t>(file.map + 2 * at) : file.map[at];
  }
  const bool inMoves = (wdl == Wdl::Win && !(pairs.flags & WinPliesFlag)) ||
                       (wdl == Wdl::Loss && !(pairs.flags & LossPliesFlag)) ||
                       wdl == Wdl::CursedWin || wdl == Wdl::BlessedLoss;
  return (inMoves ? 2 * value : value) + 1;
}

Tablebases::Tablebases() = default;
Tablebases::~Tablebases() = default;

int Tablebases::open(const std::string& directories) {
  maxPieces_ = 0;
  library_ = std::make_unique<Library>();
  const int found = library_->open(directories);
  maxPieces_ = library_->maxPieces;
  return found;
}

std::optional<Wdl> Tablebases::probe_wdl(Position& pos) const {
  if (!library_ || !covers(pos)) return std::nullopt;
  Outcome outcome = Outcome::Ok;
  const Wdl wdl = library_->search<false>(pos, outcome);
  return outcome == Outcome::Failed ? std::nullopt : std::optional(wdl);
}

std::optional<int> Tablebases::probe_dtz(Position& pos) const {
  if (!library_ || !covers(pos)) return std::nullopt;
  Outcome outcome = Outcome::Ok;
  const int distance = library_->dtz(pos, outcome);
  return outcome == Outcome::Failed ? std::nullopt : std::optional(distance);
}

std::optional<RootRanking> Tablebases::rank_moves(Position& pos, std::span<const Move> moves,
                                                  bool fiftyMoveRule) const {
  if (!library_ || !covers(pos)) return std::nullopt;
  const int played = pos.rule50();
  const bool repeated = pos.has_repeated();
  const int certain = fiftyMoveRule ? 900 : 1;
  constexpr Value TableWin = ValueTbWin;

  RootRanking ranking;
  bool complete = true;
  for (Move m : moves) {
    pos.make(m);
    int distance = 0;
    if (pos.rule50() == 0) {
      const auto wdl = probe_wdl(pos);
      complete = wdl.has_value();
      if (wdl) distance = dtz_before_zeroing(-*wdl);
    } else if (!pos.is_draw_by_rule(1)) {
      const auto dtz = probe_dtz(pos);
      complete = dtz.has_value();
      if (dtz) distance = -*dtz + sign_of(-*dtz);
    }
    if (distance == 2 && pos.checkers() && LegalMoves(pos).size() == 0) distance = 1;
    pos.unmake(m);
    if (!complete) break;

    // Certain wins rank equally so that the search can pick the quickest mate among them.
    const int total = std::abs(distance) + played;
    const int rank = distance > 0   ? (total <= 99 && !repeated ? 1000 : 1000 - total)
                     : distance < 0 ? (2 * -distance + played < 100 ? -1000 : -1000 + total)
                                    : 0;
    const Value score = rank >= certain    ? TableWin
                        : rank > 0         ? std::max(3, rank - 800) / 2
                        : rank == 0        ? ValueDraw
                        : rank > -certain  ? std::min(-3, rank + 800) / 2
                                           : -TableWin;
    ranking.moves.push_back({rank, score});
  }
  if (complete) {
    ranking.byDistance = true;
    return ranking;
  }

  // Without distance tables, at least never leave the best attainable result.
  ranking.moves.clear();
  for (Move m : moves) {
    pos.make(m);
    std::optional<Wdl> wdl = Wdl::Draw;
    if (!pos.is_draw_by_rule(1)) wdl = probe_wdl(pos);
    pos.unmake(m);
    if (!wdl) return std::nullopt;
    int result = -int(*wdl);
    if (!fiftyMoveRule) result = 2 * sign_of(result);
    constexpr int Ranks[] = {-1000, -899, 0, 899, 1000};
    const Value score = result == 2 ? TableWin : result == -2 ? -TableWin : Value(2 * result);
    ranking.moves.push_back({Ranks[result + 2], score});
  }
  return ranking;
}

}  // namespace ruby::syzygy
