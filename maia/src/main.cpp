#include <filesystem>
#include <iostream>

#include "uci.hpp"

int wmain(int, wchar_t** arguments) {
  maia::Uci(std::cin, std::cout, std::filesystem::path(arguments[0]).parent_path() / "models").run();
  return 0;
}
