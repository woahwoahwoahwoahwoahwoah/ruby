#pragma once

#include <filesystem>
#include <iosfwd>
#include <mutex>
#include <string>

#include "engine/engine.hpp"

namespace ruby {

class UciSession {
 public:
  UciSession(std::istream& in, std::ostream& out, std::filesystem::path home = {});

  // Reads commands until quit or end of input.
  void run();
  // Returns false once the session should end.
  bool execute(const std::string& line);

 private:
  void send(const std::string& text);
  void identify();
  void position(std::istream& args);
  void go(std::istream& args);
  void set_option(std::istream& args);
  void report(const SearchInfo& info);

  std::istream& in_;
  std::ostream& out_;
  std::mutex outputMutex_;
  bool debug_ = false;
  Engine engine_;
};

std::string format_score(Value score);

}  // namespace ruby
