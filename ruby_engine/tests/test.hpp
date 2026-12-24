#pragma once

#include <iostream>
#include <string>
#include <vector>

namespace ruby::test {

struct Case {
  std::string name;
  std::string file;
  void (*run)();
};

std::vector<Case>& cases();
void report_failure(const char* file, int line, const std::string& message);

struct Registrar {
  Registrar(const char* name, const char* file, void (*run)()) { cases().push_back({name, file, run}); }
};

template <typename A, typename B>
void check_equal(const A& actual, const B& expected, const char* text, const std::string& context,
                 const char* file, int line) {
  if (actual == expected) return;
  std::string message = std::string(text) + " is ";
  if constexpr (requires { std::to_string(actual); std::to_string(expected); })
    message += std::to_string(actual) + ", expected " + std::to_string(expected);
  else
    message += "'" + std::string(actual) + "', expected '" + std::string(expected) + "'";
  if (!context.empty()) message += " [" + context + "]";
  report_failure(file, line, message);
}

}  // namespace ruby::test

#define TEST(name)                                                       \
  static void name();                                                    \
  static const ::ruby::test::Registrar registrar_##name(#name, __FILE__, name); \
  static void name()

#define CHECK(condition)                                                                 \
  do {                                                                                   \
    if (!(condition)) ::ruby::test::report_failure(__FILE__, __LINE__, #condition);      \
  } while (false)

#define CHECK_IN(condition, context)                                                         \
  do {                                                                                       \
    if (!(condition))                                                                        \
      ::ruby::test::report_failure(__FILE__, __LINE__,                                       \
                                   std::string(#condition) + " [" + std::string(context) + "]"); \
  } while (false)

#define CHECK_EQ(actual, expected) \
  ::ruby::test::check_equal(actual, expected, #actual, "", __FILE__, __LINE__)

#define CHECK_EQ_IN(actual, expected, context) \
  ::ruby::test::check_equal(actual, expected, #actual, context, __FILE__, __LINE__)
