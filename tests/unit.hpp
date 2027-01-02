// Tests that call functions of the program directly, for what the command line does not reach: the window and the phone server.
// Each unit_*.cpp includes one source file, so it also sees what is private there. Nothing here opens a window or a browser,
// changes the firewall, or listens anywhere but on 127.0.0.1.
#pragma once
#include <functional>
#include <stdexcept>
#include <string>

#include "../src/core.hpp"

struct UnitTest {
  UnitTest(const char* name, std::function<void(const fs::path&)> body);
};

inline void expect(bool ok, const std::string& what) {
  if (!ok) throw std::runtime_error("expected: " + what);
}

template <class A, class B>
void expect_same(const A& got, const B& want, const std::string& what) {
  if (got == want) return;
  std::string s = "expected: " + what;
  if constexpr (std::is_convertible_v<A, std::string>) s += "\n  got  " + std::string(got) + "\n  want " + std::string(want);
  else if constexpr (std::is_arithmetic_v<A>) s += ", got " + std::to_string(got) + ", want " + std::to_string(want);
  throw std::runtime_error(s);
}
