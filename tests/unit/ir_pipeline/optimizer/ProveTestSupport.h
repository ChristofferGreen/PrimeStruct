#pragma once

// Shared by the `primec --prove` tests: the fixtures of tests/fixtures/prove and the command lines that run them.

#include "RaiseLintTestSupport.h"

#include <filesystem>
#include <fstream>
#include <string>

namespace prove_test {

using namespace raise_lint_test;

inline std::string fixture(const std::string &name) {
  return std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/prove/" + name;
}

// `primec --prove` on a fixture, with `flags` before the file.
inline RunResult prove(const std::string &name, const std::string &flags = "") {
  return runCommand("./primec --prove --prove-no-cache " + flags + " '" + fixture(name) + "'");
}

// `primec --prove` on a program written under the scratch root.
inline RunResult proveSource(const std::string &relative, const std::string &text, const std::string &flags = "") {
  const std::string path = writeSource("prove/" + relative, text);
  return runCommand("./primec --prove --prove-no-cache " + flags + " '" + path + "'");
}

// The stand-in solver of the fixtures (it answers `unsat` to every check unless PROVE_FAKE_ANSWER says otherwise).
inline std::string fakeSolverFlagsCached() {
  return "--prove-solver '" + fixture("fake_solver.sh") + "'";
}

// The same, with the proof cache off: the fixtures live in the repository and must not get a `.ps/` next to them.
inline std::string fakeSolverFlags() {
  return "--prove-no-cache " + fakeSolverFlagsCached();
}

// Where `writeSource("prove/" + relative, ...)` puts a program, without writing anything.
inline std::filesystem::path scratchPath(const std::string &relative) {
  return primec::testing::testScratchPath("raise_lint_cli/prove/" + relative);
}

// The directory a program written by `proveCached` keeps its proof cache in (`<dir of the file>/.ps/proof-cache`).
inline std::filesystem::path proofCacheDir(const std::string &relative) {
  return scratchPath(relative).parent_path() / ".ps" / "proof-cache";
}

// `primec --prove` with the proof cache on, on a program written under the scratch root, with the stand-in solver
// logging each run it makes into `<scratch>/solver.log`. The cache and the log of the program start empty.
inline RunResult proveCached(const std::string &relative, const std::string &text, const std::string &env = "",
                             bool clean = true) {
  const std::string path = writeSource("prove/" + relative, text);
  const std::filesystem::path dir = std::filesystem::path(path).parent_path();
  if (clean) {
    std::error_code ec;
    std::filesystem::remove_all(dir / ".ps", ec);
    std::filesystem::remove(dir / "solver.log", ec);
  }
  return runCommand("PROVE_FAKE_LOG='" + (dir / "solver.log").string() + "' " + env + " ./primec --prove " +
                    fakeSolverFlagsCached() + " '" + path + "'");
}

// How many times the stand-in solver ran for the program of `relative` (a cache hit does not run it).
inline int solverRuns(const std::string &relative) {
  const std::filesystem::path log = scratchPath(relative).parent_path() / "solver.log";
  std::ifstream in(log);
  int runs = 0;
  std::string line;
  while (std::getline(in, line)) {
    ++runs;
  }
  return runs;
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
