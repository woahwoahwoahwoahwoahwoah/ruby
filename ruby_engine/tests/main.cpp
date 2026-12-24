#include <chrono>
#include <cstdio>
#include <exception>

#include "test.hpp"

namespace ruby::test {

namespace {
int failures = 0;
}

std::vector<Case>& cases() {
  static std::vector<Case> all;
  return all;
}

void report_failure(const char* file, int line, const std::string& message) {
  ++failures;
  if (failures <= 50) std::printf("  FAILED %s:%d: %s\n", file, line, message.c_str());
}

}  // namespace ruby::test

int main(int argc, char** argv) {
  using namespace ruby::test;
  int ran = 0;
  int failedCases = 0;
  for (const Case& test : cases()) {
    bool selected = argc < 2;
    for (int i = 1; i < argc; ++i)
      selected |= test.name.find(argv[i]) != std::string::npos || test.file.find(argv[i]) != std::string::npos;
    if (!selected) continue;

    const int before = failures;
    const auto start = std::chrono::steady_clock::now();
    try {
      test.run();
    } catch (const std::exception& error) {
      report_failure(test.file.c_str(), 0, error.what());
    }
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const bool passed = failures == before;
    ++ran;
    failedCases += !passed;
    std::printf("%-6s %-44s %8.2fs\n", passed ? "ok" : "FAIL", test.name.c_str(), seconds);
    std::fflush(stdout);
  }
  std::printf("%d tests, %d failed\n", ran, failedCases);
  return failedCases || !ran ? 1 : 0;
}
