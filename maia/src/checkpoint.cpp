#include "checkpoint.hpp"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace maia {

namespace {

using Bytes = std::span<const std::byte>;

[[noreturn]] void damaged() { throw std::runtime_error("the file is damaged or no Maia-3 model"); }

// Both formats store numbers with the lowest byte first, as this processor does.
template <typename T>
T read(Bytes bytes, std::size_t offset) {
  if (offset > bytes.size() || bytes.size() - offset < sizeof(T)) damaged();
  T value;
  std::memcpy(&value, bytes.data() + offset, sizeof(T));
  return value;
}

Bytes part(Bytes bytes, std::size_t offset, std::size_t size) {
  if (offset > bytes.size() || bytes.size() - offset < size) damaged();
  return bytes.subspan(offset, size);
}

std::string_view text(Bytes bytes) {
  return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

// The files in the archive by name, without the folder all of them are in.
std::map<std::string, Bytes, std::less<>> list_files(Bytes archive) {
  constexpr std::size_t EndSize = 22;
  constexpr std::uint32_t EndMark = 0x06054b50;
  constexpr std::uint32_t EntryMark = 0x02014b50;
  if (archive.size() < EndSize) damaged();
  std::size_t end = archive.size() - EndSize;
  while (read<std::uint32_t>(archive, end) != EndMark)
    if (end-- == 0) damaged();

  std::map<std::string, Bytes, std::less<>> files;
  const int count = read<std::uint16_t>(archive, end + 10);
  std::size_t entry = read<std::uint32_t>(archive, end + 16);
  for (int i = 0; i < count; ++i) {
    if (read<std::uint32_t>(archive, entry) != EntryMark) damaged();
    const bool compressed = read<std::uint16_t>(archive, entry + 10) != 0;
    const std::size_t size = read<std::uint32_t>(archive, entry + 24);
    const std::size_t nameSize = read<std::uint16_t>(archive, entry + 28);
    const std::size_t header = read<std::uint32_t>(archive, entry + 42);
    const std::string_view name = text(part(archive, entry + 46, nameSize));
    const std::size_t start =
        header + 30 + read<std::uint16_t>(archive, header + 26) + read<std::uint16_t>(archive, header + 28);
    if (compressed) damaged();
    files.emplace(name.substr(name.find('/') + 1), part(archive, start, size));
    entry += 46 + nameSize + read<std::uint16_t>(archive, entry + 30) +
             read<std::uint16_t>(archive, entry + 32);
  }
  return files;
}

struct Item {
  enum Kind { Mark, Other, Number, Text, Tuple, Storage, Tensor } kind = Other;
  std::int64_t number = 0;
  std::string text;
  std::vector<Item> items;
};

class TableReader {
 public:
  explicit TableReader(Bytes table) : table_(table) {}

  // The entries of the dictionary the table consists of.
  std::vector<std::pair<std::string, Item>> read_all();

 private:
  template <typename T>
  T next() {
    const T value = read<T>(table_, position_);
    position_ += sizeof(T);
    return value;
  }
  std::string next_text(std::size_t size);
  std::string next_line();
  Item pop();
  std::vector<Item> pop_to_mark();
  void push(Item::Kind kind, std::int64_t number = 0) { stack_.push_back({.kind = kind, .number = number}); }
  void push_tuple(std::vector<Item> items) { stack_.push_back({.kind = Item::Tuple, .items = std::move(items)}); }
  void push_last(std::size_t count);
  void remember(std::size_t index);
  void recall(std::size_t index);
  void call();

  Bytes table_;
  std::size_t position_ = 0;
  std::vector<Item> stack_;
  std::vector<Item> memory_;
};

std::string TableReader::next_text(std::size_t size) {
  const std::string_view found = text(part(table_, position_, size));
  position_ += size;
  return std::string(found);
}

std::string TableReader::next_line() {
  const std::string_view rest = text(table_.subspan(position_));
  const std::size_t size = rest.find('\n');
  if (size == std::string_view::npos) damaged();
  position_ += size + 1;
  return std::string(rest.substr(0, size));
}

Item TableReader::pop() {
  if (stack_.empty()) damaged();
  Item item = std::move(stack_.back());
  stack_.pop_back();
  return item;
}

std::vector<Item> TableReader::pop_to_mark() {
  std::vector<Item> items;
  for (Item item = pop(); item.kind != Item::Mark; item = pop()) items.push_back(std::move(item));
  std::reverse(items.begin(), items.end());
  return items;
}

void TableReader::push_last(std::size_t count) {
  std::vector<Item> items(count);
  for (std::size_t i = count; i-- > 0;) items[i] = pop();
  push_tuple(std::move(items));
}

void TableReader::remember(std::size_t index) {
  if (stack_.empty() || index > table_.size()) damaged();
  if (index >= memory_.size()) memory_.resize(index + 1);
  memory_[index] = stack_.back();
}

void TableReader::recall(std::size_t index) {
  if (index >= memory_.size()) damaged();
  stack_.push_back(memory_[index]);
}

// Tensors are the only thing a call can make here. Its arguments are the storage, the offset in it,
// the shape and the strides.
void TableReader::call() {
  Item arguments = pop();
  const Item function = pop();
  if (function.text == "torch._utils _rebuild_tensor_v2") {
    if (arguments.items.size() < 4 || arguments.items[0].kind != Item::Storage) damaged();
    stack_.push_back({.kind = Item::Tensor, .items = std::move(arguments.items)});
  } else {
    push(Item::Other);
  }
}

std::vector<std::pair<std::string, Item>> TableReader::read_all() {
  std::vector<std::pair<std::string, Item>> entries;
  for (;;) {
    switch (next<std::uint8_t>()) {
      case 0x80: next<std::uint8_t>(); break;                                  // PROTO
      case '}': push(Item::Other); break;                                      // EMPTY_DICT
      case '(': push(Item::Mark); break;                                       // MARK
      case 'q': remember(next<std::uint8_t>()); break;                         // BINPUT
      case 'r': remember(next<std::uint32_t>()); break;                        // LONG_BINPUT
      case 'h': recall(next<std::uint8_t>()); break;                           // BINGET
      case 'j': recall(next<std::uint32_t>()); break;                          // LONG_BINGET
      case 'K': push(Item::Number, next<std::uint8_t>()); break;               // BININT1
      case 'M': push(Item::Number, next<std::uint16_t>()); break;              // BININT2
      case 'J': push(Item::Number, next<std::int32_t>()); break;               // BININT
      case 0x88:                                                               // NEWTRUE
      case 0x89: push(Item::Other); break;                                     // NEWFALSE
      case ')': push_tuple({}); break;                                         // EMPTY_TUPLE
      case 0x85: push_last(1); break;                                          // TUPLE1
      case 0x86: push_last(2); break;                                          // TUPLE2
      case 0x87: push_last(3); break;                                          // TUPLE3
      case 't': push_tuple(pop_to_mark()); break;                              // TUPLE
      case 'R': call(); break;                                                 // REDUCE
      case 'X': {                                                              // BINUNICODE
        const std::size_t size = next<std::uint32_t>();
        stack_.push_back({.kind = Item::Text, .text = next_text(size)});
        break;
      }
      case 'c': {                                                              // GLOBAL
        const std::string module = next_line();
        stack_.push_back({.kind = Item::Other, .text = module + " " + next_line()});
        break;
      }
      case 'Q': {                                                              // BINPERSID
        const Item id = pop();
        if (id.items.size() < 3 || id.items[1].text != "torch FloatStorage") damaged();
        stack_.push_back({.kind = Item::Storage, .text = id.items[2].text});
        break;
      }
      case 'u': {                                                              // SETITEMS
        std::vector<Item> items = pop_to_mark();
        if (items.size() % 2) damaged();
        for (std::size_t i = 0; i < items.size(); i += 2)
          entries.emplace_back(items[i].text, std::move(items[i + 1]));
        break;
      }
      case '.': return entries;                                                // STOP
      default: damaged();
    }
  }
}

}  // namespace

Checkpoint::Checkpoint(const std::filesystem::path& file) {
  const Bytes archive = map(file);
  try {
    const auto files = list_files(archive);
    const auto table = files.find("data.pkl");
    if (table == files.end()) damaged();

    for (auto& [name, item] : TableReader(table->second).read_all()) {
      if (item.kind != Item::Tensor) continue;
      const auto storage = files.find("data/" + item.items[0].text);
      if (storage == files.end()) damaged();

      Tensor tensor;
      std::int64_t count = 1;
      const std::vector<Item>& strides = item.items[3].items;
      for (const Item& size : item.items[2].items) {
        if (size.number <= 0 || size.number > std::numeric_limits<std::int32_t>::max() / count) damaged();
        tensor.shape.push_back(size.number);
        count *= size.number;
      }
      // Only tensors stored row by row can be used where they are.
      std::int64_t stride = count;
      for (std::size_t i = 0; i < tensor.shape.size(); ++i) {
        stride /= tensor.shape[i];
        if (strides.size() != tensor.shape.size() || (strides[i].number != stride && tensor.shape[i] > 1)) damaged();
      }
      const Bytes values = part(storage->second, std::size_t(item.items[1].number) * sizeof(float),
                                std::size_t(count) * sizeof(float));
      if (reinterpret_cast<std::uintptr_t>(values.data()) % alignof(float)) damaged();
      tensor.values = {reinterpret_cast<const float*>(values.data()), std::size_t(count)};
      tensors_.emplace(name, std::move(tensor));
    }
  } catch (...) {
    UnmapViewOfFile(view_);
    throw;
  }
}

Checkpoint::~Checkpoint() { UnmapViewOfFile(view_); }

Checkpoint::Bytes Checkpoint::map(const std::filesystem::path& file) {
  const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("the file is missing or cannot be opened");
  LARGE_INTEGER size{};
  GetFileSizeEx(handle, &size);
  if (const HANDLE mapping = CreateFileMappingW(handle, nullptr, PAGE_READONLY, 0, 0, nullptr)) {
    view_ = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    CloseHandle(mapping);
  }
  CloseHandle(handle);
  if (!view_) throw std::runtime_error("the file cannot be read into memory");
  return {static_cast<const std::byte*>(view_), std::size_t(size.QuadPart)};
}

const Tensor& Checkpoint::operator[](const std::string& name) const {
  const auto found = tensors_.find(name);
  if (found == tensors_.end()) throw std::runtime_error("the file holds no Maia-3 model, " + name + " is missing");
  return found->second;
}

}  // namespace maia
