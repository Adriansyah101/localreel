#include <cstdio>
#include <map>

#include "unit.hpp"

namespace {
std::map<std::string, std::function<void(const fs::path&)>>& tests() {
  static std::map<std::string, std::function<void(const fs::path&)>> t;
  return t;
}
}

UnitTest::UnitTest(const char* name, std::function<void(const fs::path&)> body) {
  tests()[name] = std::move(body);
}

// The window starts commands with this; no test does.
int run_command(const fs::path&, const std::vector<std::string>&) {
  return 1;
}

// unit.exe lists the tests, unit.exe NAME FOLDER runs one in an empty folder.
int main(int argc, char** argv) {
  if (argc == 1)
    for (const auto& [name, body] : tests()) std::printf("%s\n", name.c_str());
  if (argc != 3) return argc == 1 ? 0 : 2;
  try {
    tests().at(argv[1])(u8p(argv[2]));
    return 0;
  } catch (const std::exception& e) {
    std::printf("%s\n", e.what());
    return 1;
  }
}
