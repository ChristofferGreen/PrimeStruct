#pragma once

// Shared by the raise-lint CLI tests: run the primec binary of the build directory on a program written under the test
// scratch root and read what it printed.

#include "primec/testing/TestScratch.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

namespace raise_lint_test {

struct RunResult {
  int exitCode = -1;
  std::string out;
  std::string err;
};

inline std::string readFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

inline RunResult runCommand(const std::string &command) {
  const std::filesystem::path outPath =
      primec::testing::testScratchPath("raise_lint_cli/stdout.txt");
  const std::filesystem::path errPath =
      primec::testing::testScratchPath("raise_lint_cli/stderr.txt");
  std::filesystem::create_directories(outPath.parent_path());
  const int status = std::system(
      (command + " > '" + outPath.string() + "' 2> '" + errPath.string() + "'").c_str());
  RunResult result;
#if defined(__unix__) || defined(__APPLE__)
  result.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
  result.exitCode = status;
#endif
  result.out = readFile(outPath);
  result.err = readFile(errPath);
  return result;
}

// Writes `text` to `relative` under the scratch root and returns the absolute path.
inline std::string writeSource(const std::string &relative, const std::string &text) {
  const std::filesystem::path path = primec::testing::testScratchPath("raise_lint_cli/" + relative);
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
  return path.string();
}

inline RunResult lint(const std::string &path, const std::string &flags = "--emit-diagnostics") {
  return runCommand("./primec --lint=raise " + flags + " '" + path + "'");
}

inline size_t countOf(const std::string &text, const std::string &needle) {
  size_t count = 0;
  for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) {
    ++count;
  }
  return count;
}

inline bool has(const std::string &text, const std::string &needle) {
  return text.find(needle) != std::string::npos;
}

} // namespace raise_lint_test
