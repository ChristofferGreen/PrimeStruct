#pragma once

// Shared by the `primec --prove` tests: the fixtures of tests/fixtures/prove and the command lines that run them.

#include "RaiseLintTestSupport.h"

#include <string>

namespace prove_test {

using namespace raise_lint_test;

inline std::string fixture(const std::string &name) {
  return std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/prove/" + name;
}

// `primec --prove` on a fixture, with `flags` before the file.
inline RunResult prove(const std::string &name, const std::string &flags = "") {
  return runCommand("./primec --prove " + flags + " '" + fixture(name) + "'");
}

// `primec --prove` on a program written under the scratch root.
inline RunResult proveSource(const std::string &relative, const std::string &text, const std::string &flags = "") {
  const std::string path = writeSource("prove/" + relative, text);
  return runCommand("./primec --prove " + flags + " '" + path + "'");
}

// The stand-in solver of the fixtures (it answers `unsat` to every check unless PROVE_FAKE_ANSWER says otherwise).
inline std::string fakeSolverFlags() {
  return "--prove-solver '" + fixture("fake_solver.sh") + "'";
}

inline std::string lineContaining(const std::string &text, const std::string &needle) {
  const size_t at = text.find(needle);
  if (at == std::string::npos) {
    return std::string();
  }
  const size_t begin = text.rfind('\n', at);
  const size_t end = text.find('\n', at);
  return text.substr(begin == std::string::npos ? 0 : begin + 1, end == std::string::npos ? std::string::npos : end - begin - 1);
}

} // namespace prove_test
