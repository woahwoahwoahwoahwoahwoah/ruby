#include <filesystem>
#include <iostream>
#include <string>

#include "protocols/uci.hpp"

int main(int argc, char** argv) {
  ruby::UciSession session(std::cin, std::cout, std::filesystem::path(argv[0]).parent_path());
  if (argc > 1) {
    std::string command = argv[1];
    for (int i = 2; i < argc; ++i) command += std::string(" ") + argv[i];
    session.execute(command);
    return 0;
  }
  session.run();
  return 0;
}
