#pragma once

#include "test_compile_run_path_png_helpers.h"

#include "third_party/doctest.h"

#include "tests/support/TestScratch.h"
#include "primec/support/ProgressBeat.h"

#include <cstdlib>
#include <chrono>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

inline std::filesystem::path testScratchPath(std::string_view relativePath) {
  return primec::testing::testScratchPath(relativePath);
}

inline std::filesystem::path testScratchDir(std::string_view prefix) {
  return primec::testing::testScratchDir(prefix);
}

inline std::string writeTemp(const std::string &name, const std::string &contents) {
  const auto path = testScratchPath("sources/" + name);
  std::ofstream file(path);
  CHECK(file.good());
  file << contents;
  CHECK(file.good());
  return path.string();
}

inline std::string quoteShellArg(const std::string &value) {
  std::string quoted = "'";
  for (char c : value) {
    if (c == '\'') {
      quoted += "'\\''";
    } else {
      quoted += c;
    }
  }
  quoted += "'";
  return quoted;
}

inline int runCommand(const std::string &command) {
  // One beat per command: a case that runs many commands keeps reporting progress (docs/guides/TestWatchdog.md).
  primec::emitProgressBeat("command: " + command);
  int code = -1;
  constexpr int MaxAttempts = 3;
  for (int attempt = 0; attempt < MaxAttempts; ++attempt) {
    code = std::system(command.c_str());
    if (code != -1 || attempt + 1 == MaxAttempts) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50 * (attempt + 1)));
  }
#if defined(__unix__) || defined(__APPLE__)
  if (code == -1) {
    return -1;
  }
  if (WIFEXITED(code)) {
    return WEXITSTATUS(code);
  }
  // A signal-terminated child: some `sh -c` implementations exec a lone command
  // directly (macOS), so system() sees the signal instead of the shell's
  // 128 + signal exit status (Linux). Report the shell convention on both.
  if (WIFSIGNALED(code)) {
    return 128 + WTERMSIG(code);
  }
  return -1;
#else
  return code;
#endif
}

inline int expectedProcessExitCode(int code) {
#if defined(__unix__) || defined(__APPLE__)
  return code & 0xff;
#else
  return code;
#endif
}

// The VM schedules a program with tasks runs under (docs/spec/vm-design.md, Tasks): the eager default, seeds 1 to 8
// and the threads mode, as `primec --emit=vm` flags. A program free of races prints the same on all of them. With
// PRIMESTRUCT_VM_THREADS_CORPUS=<n> (the corpus entries of tests/vm_threads_corpus.txt, TODO-5900) the list is the
// eager default and n threads runs instead.
inline std::vector<std::string> vmTaskScheduleFlags() {
  std::vector<std::string> flags = {""};
  const char *corpus = std::getenv("PRIMESTRUCT_VM_THREADS_CORPUS");
  const int repeats = corpus == nullptr ? 0 : std::atoi(corpus);
  if (repeats > 0) {
    for (int run = 0; run < repeats; ++run) {
      flags.push_back(" --vm-threads");
    }
    return flags;
  }
  for (int seed = 1; seed <= 8; ++seed) {
    flags.push_back(" --vm-schedule-seed " + std::to_string(seed));
  }
  flags.push_back(" --vm-threads");
  return flags;
}

inline std::string readFile(const std::string &path) {
  std::ifstream file(path);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

// A doctest source split into <stem>_part2.cpp, <stem>_part3.cpp, ... (TODO-5414) is read as one
// text, so source-lock tests keep finding cases that moved into a part.
inline std::string readFileWithParts(const std::string &path) {
  std::string text = readFile(path);
  const std::filesystem::path original(path);
  for (int part = 2;; ++part) {
    const std::filesystem::path sibling =
        original.parent_path() / (original.stem().string() + "_part" + std::to_string(part) + original.extension().string());
    if (!std::filesystem::exists(sibling)) {
      break;
    }
    text += readFile(sibling.string());
  }
  return text;
}

// docs/PrimeStruct.md is the index of docs/spec/*.md (TODO-5368); doc-lock
// tests that search the language spec read the index plus every part.
inline std::string readPrimeStructSpec(const std::string &indexPath) {
  std::string text = readFile(indexPath);
  const std::filesystem::path specDir = std::filesystem::path(indexPath).parent_path() / "spec";
  std::vector<std::filesystem::path> parts;
  if (std::filesystem::is_directory(specDir)) {
    for (const auto &entry : std::filesystem::directory_iterator(specDir)) {
      if (entry.path().extension() == ".md") {
        parts.push_back(entry.path());
      }
    }
  }
  std::sort(parts.begin(), parts.end());
  for (const auto &part : parts) {
    text += "\n";
    text += readFile(part.string());
  }
  return text;
}

inline std::vector<unsigned char> readBinaryFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::vector<unsigned char>((std::istreambuf_iterator<char>(file)),
                                    std::istreambuf_iterator<char>());
}

inline bool hasZipTools() {
  return runCommand("zip -v > /dev/null 2>&1") == 0 &&
         runCommand("unzip -v > /dev/null 2>&1") == 0;
}

inline bool hasPython3() {
  return runCommand("python3 --version > /dev/null 2>&1") == 0;
}

inline bool hasSpirvTools() {
  return runCommand("glslangValidator -v > /dev/null 2>&1") == 0 ||
         runCommand("glslc --version > /dev/null 2>&1") == 0;
}

inline bool hasWasmtime() {
  return runCommand("wasmtime --version > /dev/null 2>&1") == 0;
}

inline bool hasNode() {
  return runCommand("node --version > /dev/null 2>&1") == 0;
}

// Executes a compiled --wasm-profile wasi module's exported `main` (a
// pure-compute program with no import requirements) via Node's built-in
// WebAssembly API and returns its numeric result as a string. Only
// meaningful when hasNode() is true - unlike wasmtime (gated by
// hasWasmtime(), often unavailable), Node is present in more environments
// this test suite runs in, so this is the more broadly effective way to
// catch real wasm-execution regressions (see TODO-4748).
inline bool runWasmMainViaNode(const std::string &wasmPath, std::string &outResult, std::string &outError) {
  static const std::string runnerScript = R"(
const fs = require('fs');
const bytes = fs.readFileSync(process.argv[2]);
WebAssembly.instantiate(bytes, {}).then(({ instance }) => {
  const result = instance.exports.main();
  process.stdout.write(String(result));
}).catch((e) => {
  process.stderr.write('ERROR: ' + e.message);
  process.exitCode = 1;
});
)";
  const std::string runnerPath = writeTemp("primec_wasm_node_runner.cjs", runnerScript);
  const std::string outPath = (testScratchPath("") / "primec_wasm_node_result.txt").string();
  const std::string errPath = (testScratchPath("") / "primec_wasm_node_error.txt").string();
  const std::string cmd = "node " + quoteShellArg(runnerPath) + " " + quoteShellArg(wasmPath) + " > " +
                          quoteShellArg(outPath) + " 2> " + quoteShellArg(errPath);
  if (runCommand(cmd) != 0) {
    outError = readFile(errPath);
    return false;
  }
  outResult = readFile(outPath);
  outError.clear();
  return true;
}

inline bool createZip(const std::filesystem::path &zipPath,
                      const std::filesystem::path &sourceDir) {
  const std::string command = "cd " + quoteShellArg(sourceDir.string()) +
                              " && zip -q -r " + quoteShellArg(zipPath.string()) +
                              " .";
  return runCommand(command) == 0;
}
