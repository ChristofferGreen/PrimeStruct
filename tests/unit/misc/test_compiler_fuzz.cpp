#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/semantics/Semantics.h"
#include "tests/support/TestScratch.h"
#include "third_party/doctest.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

TEST_SUITE_BEGIN("primestruct.misc.compiler_fuzz");

namespace {

struct SplitMix64 {
  uint64_t state;

  explicit SplitMix64(uint64_t seed) : state(seed) {
  }

  uint64_t next() {
    uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
  }

  uint64_t range(uint64_t bound) {
    return bound == 0 ? 0 : (next() % bound);
  }

  int64_t signedRange(int64_t lo, int64_t hi) {
    return lo + static_cast<int64_t>(range(static_cast<uint64_t>(hi - lo + 1)));
  }

  bool coin() {
    return (next() & 1ULL) != 0ULL;
  }
};

struct CommandResult {
  int exitCode = -1;
  bool signaled = false;
  std::string stdoutText;
  std::string stderrText;
};

std::string shellQuote(const std::string &arg) {
  std::string out = "'";
  for (char c : arg) {
    if (c == '\'') {
      out += "'\\''";
    } else {
      out.push_back(c);
    }
  }
  out.push_back('\'');
  return out;
}

std::string readFileText(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

CommandResult runShellCommand(const std::string &command,
                              const std::filesystem::path &stdoutPath,
                              const std::filesystem::path &stderrPath) {
  const std::string full =
      command + " >" + shellQuote(stdoutPath.string()) + " 2>" + shellQuote(stderrPath.string());
  const int rawStatus = std::system(full.c_str());
  CommandResult result;
  if (rawStatus == -1) {
    result.exitCode = -1;
    result.stderrText = "std::system failed";
    return result;
  }
  if (WIFEXITED(rawStatus)) {
    result.exitCode = WEXITSTATUS(rawStatus);
  } else if (WIFSIGNALED(rawStatus)) {
    result.signaled = true;
    result.exitCode = 128 + WTERMSIG(rawStatus);
  } else {
    result.exitCode = rawStatus;
  }
  result.stdoutText = readFileText(stdoutPath);
  result.stderrText = readFileText(stderrPath);
  return result;
}

std::string findNodeBinary() {
  const char *candidates[] = {"/opt/homebrew/bin/node", "/usr/local/bin/node", "/usr/bin/node"};
  for (const char *path : candidates) {
    if (std::filesystem::exists(path)) {
      return path;
    }
  }
  const int rc = std::system("command -v node >/dev/null 2>&1");
  if (rc == 0) {
    return "node";
  }
  return "";
}

std::string intBinOp(SplitMix64 &rng) {
  switch (rng.range(4)) {
  case 0:
    return "plus";
  case 1:
    return "minus";
  case 2:
    return "multiply";
  default:
    return "divide";
  }
}

std::string cmpOp(SplitMix64 &rng) {
  switch (rng.range(6)) {
  case 0:
    return "less_than";
  case 1:
    return "greater_than";
  case 2:
    return "equal";
  case 3:
    return "not_equal";
  case 4:
    return "less_equal";
  default:
    return "greater_equal";
  }
}

std::string fmtI32(int64_t v) {
  return std::to_string(v) + "i32";
}
std::string fmtI64(int64_t v) {
  return std::to_string(v) + "i64";
}
std::string fmtU64(uint64_t v) {
  return std::to_string(v) + "u64";
}

std::string fmtFloatLiteral(SplitMix64 &rng, bool isF64) {
  static constexpr std::array<const char *, 8> kValues = {
      "0.5", "1.0", "1.25", "1.5", "2.0", "2.5", "3.0", "4.0"};
  const char *lit = kValues[rng.range(kValues.size())];
  return std::string(lit) + (isF64 ? "f64" : "f32");
}

std::string generateValidProgram(uint64_t seed) {
  SplitMix64 rng(seed ^ 0x517cc1b727220a95ULL);

  const int64_t pA = rng.signedRange(1, 29);
  const int64_t pB = rng.signedRange(1, 29);
  const int64_t pC = rng.signedRange(1, 17);
  const uint64_t uInit = 1000ULL + rng.range(50000ULL);
  const uint64_t uStep = 3ULL + rng.range(97ULL);
  const int64_t whileLimit = rng.signedRange(2, 6);
  const int64_t repeatCount = rng.signedRange(2, 5);
  const std::string opI32A = intBinOp(rng);
  const std::string opI32B = intBinOp(rng);
  const std::string opI64 = intBinOp(rng);
  const std::string opU64 = intBinOp(rng);
  const std::string cmp1 = cmpOp(rng);
  const std::string cmp2 = cmpOp(rng);
  const std::string cmpF = cmpOp(rng);
  const std::string f32A = fmtFloatLiteral(rng, false);
  const std::string f32B = fmtFloatLiteral(rng, false);
  const std::string f64A = fmtFloatLiteral(rng, true);
  const std::string f64B = fmtFloatLiteral(rng, true);
  const int64_t divI32 = rng.signedRange(2, 7);
  const int64_t divI64 = rng.signedRange(2, 11);
  const uint64_t divU64 = 2ULL + rng.range(11ULL);
  const bool flipBranch = rng.coin();

  std::string rhsI32A = (opI32A == "divide") ? fmtI32(divI32) : fmtI32(rng.signedRange(1, 13));
  std::string rhsI32B = (opI32B == "divide") ? fmtI32(divI32) : "y";
  std::string rhsI64 = (opI64 == "divide") ? fmtI64(divI64) : "b";
  std::string rhsU64 = (opU64 == "divide") ? fmtU64(divU64) : "b";

  std::ostringstream out;
  out << "[struct]\n";
  out << "Pair() {\n";
  out << "  [i32 mut] a{" << fmtI32(pA) << "}\n";
  out << "  [i64 mut] b{" << fmtI64(pB) << "}\n";
  out << "  [f64 mut] c{" << f64A << "}\n";
  out << "}\n\n";

  out << "[return<i32>]\n";
  out << "mix_i32([i32] x, [i32] y) {\n";
  out << "  [i32 mut] acc{" << opI32A << "(x, " << rhsI32A << ")}\n";
  out << "  if(" << cmp1 << "(acc, y)) {\n";
  out << "    acc = plus(acc, " << opI32B << "(x, " << rhsI32B << "))\n";
  out << "  } else {\n";
  out << "    acc = minus(acc, " << fmtI32(rng.signedRange(1, 9)) << ")\n";
  out << "  }\n";
  out << "  return(acc)\n";
  out << "}\n\n";

  out << "[return<i64>]\n";
  out << "mix_i64([i64] a, [i64] b) {\n";
  out << "  [i64 mut] acc{" << opI64 << "(a, " << rhsI64 << ")}\n";
  out << "  [i32 mut] i{0i32}\n";
  out << "  while(less_than(i, " << fmtI32(whileLimit) << ")) {\n";
  out << "    acc = plus(acc, convert<i64>(i))\n";
  out << "    acc = plus(acc, " << fmtI64(pC) << ")\n";
  out << "    i = plus(i, 1i32)\n";
  out << "  }\n";
  out << "  return(acc)\n";
  out << "}\n\n";

  out << "[return<u64>]\n";
  out << "mix_u64([u64] a, [u64] b) {\n";
  out << "  [u64 mut] acc{" << opU64 << "(a, " << rhsU64 << ")}\n";
  out << "  repeat(" << fmtI32(repeatCount) << ") {\n";
  out << "    acc = plus(acc, " << fmtU64(uStep) << ")\n";
  out << "  }\n";
  out << "  if(" << cmp2 << "(acc, a)) {\n";
  out << "    acc = plus(acc, 7u64)\n";
  out << "  } else {\n";
  out << "    acc = plus(acc, 3u64)\n";
  out << "  }\n";
  out << "  return(acc)\n";
  out << "}\n\n";

  out << "[return<i32>]\n";
  out << "mix_floats([f32] x, [f64] y) {\n";
  out << "  [f32] fx{plus(multiply(x, " << f32B << "), " << f32A << ")}\n";
  out << "  [f64] fy{divide(plus(y, " << f64B << "), 2.0f64)}\n";
  out << "  [i32 mut] score{0i32}\n";
  out << "  if(" << cmpF << "(convert<f64>(fx), fy)) {\n";
  out << "    score = plus(convert<i32>(multiply(fx, 4.0f32)), " << (flipBranch ? "11i32" : "5i32")
      << ")\n";
  out << "  } else {\n";
  out << "    score = plus(convert<i32>(multiply(fy, 4.0f64)), " << (flipBranch ? "3i32" : "17i32")
      << ")\n";
  out << "  }\n";
  out << "  return(score)\n";
  out << "}\n\n";

  out << "[return<i32>]\n";
  out << "eval_pair([Pair] p, [i32] k) {\n";
  out << "  [i32] s1{mix_i32(p.a, k)}\n";
  out << "  [i64] s2{mix_i64(p.b, convert<i64>(k))}\n";
  out << "  [u64] s3{mix_u64(" << fmtU64(uInit) << ", convert<u64>(plus(k, 11i32)))}\n";
  out << "  [i32] s4{mix_floats(" << f32A << ", p.c)}\n";
  out << "  [i32] part1{plus(s1, s4)}\n";
  out << "  [i32] part2{plus(convert<i32>(minus(s2, multiply(divide(s2, 1000i64), 1000i64))), "
         "convert<i32>(minus(s3, multiply(divide(s3, 1000u64), 1000u64))))}\n";
  out << "  return(plus(part1, part2))\n";
  out << "}\n\n";

  out << "[return<int> effects(io_out)]\n";
  out << "main() {\n";
  out << "  [Pair mut] p{Pair{}}\n";
  out << "  p.a = plus(p.a, " << fmtI32(rng.signedRange(1, 15)) << ")\n";
  out << "  p.b = plus(p.b, " << fmtI64(rng.signedRange(1, 19)) << ")\n";
  out << "  p.c = plus(p.c, " << f64B << ")\n";
  out << "  [i32 mut] total{eval_pair(p, " << fmtI32(pC) << ")}\n";
  out << "  if(less_than(total, 0i32)) {\n";
  out << "    total = minus(0i32, total)\n";
  out << "  }\n";
  out << "  print_line(total)\n";
  out << "  return(minus(total, multiply(divide(total, 125i32), 125i32)))\n";
  out << "}\n";

  return out.str();
}

std::string mutateSource(const std::string &seedSource, SplitMix64 &rng, uint64_t variant) {
  std::string out = seedSource;
  const uint64_t kind = variant % 7;

  if (kind == 0) {
    // Truncate at a deterministic offset.
    if (!out.empty()) {
      const size_t cut = static_cast<size_t>(rng.range(out.size()));
      out.resize(cut);
    }
  } else if (kind == 1) {
    // Splice random ASCII bytes and punctuation.
    const size_t edits = 1 + static_cast<size_t>(rng.range(8));
    static constexpr const char kAlphabet[] =
        "abcdefghijklmnopqrstuvwxyz0123456789()[]{}<>,;:=+-*/!@#$%^&|\\\"'`~?\n\t ";
    const size_t alphaLen = sizeof(kAlphabet) - 1;
    for (size_t i = 0; i < edits; ++i) {
      const size_t pos = out.empty() ? 0 : static_cast<size_t>(rng.range(out.size()));
      const char ch = kAlphabet[rng.range(alphaLen)];
      if (rng.coin() && !out.empty()) {
        out[pos] = ch;
      } else {
        out.insert(out.begin() + static_cast<std::ptrdiff_t>(pos), ch);
      }
    }
  } else if (kind == 2) {
    // Inject valid and invalid UTF-8 byte sequences.
    static constexpr std::array<const char *, 6> kUtf8 = {
        "\xC3\xA9", "\xE2\x9C\x93", "\xF0\x9F\x98\x80", "\xFF\xFE", "\xC0\xAF", "\xED\xA0\x80"};
    const size_t inserts = 1 + static_cast<size_t>(rng.range(4));
    for (size_t i = 0; i < inserts; ++i) {
      const size_t pos = out.empty() ? 0 : static_cast<size_t>(rng.range(out.size()));
      out.insert(pos, kUtf8[rng.range(kUtf8.size())]);
    }
  } else if (kind == 3) {
    // Unbalanced braces, parens, brackets, angle brackets.
    static constexpr std::array<const char *, 6> kTokens = {
        "(((", "}}}", "[[[", "<<<", ">]]", "){[(<"};
    const size_t pos = out.empty() ? 0 : static_cast<size_t>(rng.range(out.size()));
    out.insert(pos, kTokens[rng.range(kTokens.size())]);
  } else if (kind == 4) {
    // Malformed transforms and generics.
    static constexpr std::array<const char *, 6> kMalformed = {"[effects(,,,)] ",
                                                               "[effects(io_out] ",
                                                               "[struct<T,>] ",
                                                               "[return<Map<i32,>>] ",
                                                               "foo<T, , U<V>() { }",
                                                               "[mut const return<T<U>] "};
    out = std::string(kMalformed[rng.range(kMalformed.size())]) + out;
  } else if (kind == 5) {
    // Deep nesting within a bounded depth so parser exits cleanly without stack overflow.
    const size_t depth = 16 + static_cast<size_t>(rng.range(24));
    const char open = (rng.range(3) == 0) ? '(' : (rng.range(2) == 0 ? '{' : '[');
    const char close = (open == '(') ? ')' : (open == '{' ? '}' : ']');
    std::string nested;
    nested.reserve(depth * 2 + 8);
    nested.append(depth, open);
    nested += "1i32";
    nested.append(depth, close);
    out = "[return<int>] main() { return(" + nested + ") }";
  } else {
    // Delete a slice and inject a control/null byte.
    if (out.size() > 4) {
      const size_t start = static_cast<size_t>(rng.range(out.size() / 2));
      const size_t count = static_cast<size_t>(rng.range(out.size() - start));
      out.erase(start, count);
    }
    const size_t pos = out.empty() ? 0 : static_cast<size_t>(rng.range(out.size()));
    out.insert(pos, 1, static_cast<char>(rng.range(32)));
  }

  return out;
}

} // namespace

TEST_CASE("deterministic valid source differential fuzzer") {
  const std::string primecPath = PRIMESTRUCT_TEST_PRIMEC_PATH;
  const std::string primevmPath = PRIMESTRUCT_TEST_PRIMEVM_PATH;
  const std::filesystem::path sourceDir = PRIMESTRUCT_SOURCE_DIR;
  const std::filesystem::path wasmRunner = sourceDir / "scripts" / "checks" / "run_wasm_node.js";
  const std::string nodeBin = findNodeBinary();
  const bool runWasm = !nodeBin.empty() && std::filesystem::exists(wasmRunner);

#if defined(__aarch64__) || defined(__x86_64__)
  const bool runNative = true;
#else
  const bool runNative = false;
#endif

  constexpr uint64_t kProgramCount = 10;
  const std::filesystem::path workDir = primec::testing::testScratchPath("compiler_fuzz/diff");
  std::filesystem::create_directories(workDir);

  std::vector<std::string> failures(kProgramCount);
  std::atomic<uint64_t> nextSeed{1};
  const unsigned int workerCount =
      std::min<unsigned int>(10, std::max(1u, std::thread::hardware_concurrency()));

  auto worker = [&]() {
    while (true) {
      const uint64_t seed = nextSeed.fetch_add(1);
      if (seed > kProgramCount) {
        break;
      }
      const size_t idx = static_cast<size_t>(seed - 1);
      const std::string source = generateValidProgram(seed);
      const std::string stem = "seed_" + std::to_string(seed);
      const std::filesystem::path srcPath = workDir / (stem + ".prime");
      {
        std::ofstream out(srcPath);
        out << source;
      }

      const auto outPath = [&](const std::string &tag) {
        return workDir / (stem + "_" + tag + ".out");
      };
      const auto errPath = [&](const std::string &tag) {
        return workDir / (stem + "_" + tag + ".err");
      };

      const CommandResult vmO0 = runShellCommand(
          shellQuote(primevmPath) + " " + shellQuote(srcPath.string()) + " --entry /main -O0",
          outPath("vm0"),
          errPath("vm0"));
      if (vmO0.signaled || vmO0.exitCode < 0 || vmO0.exitCode > 125 || vmO0.stdoutText.empty()) {
        failures[idx] = "seed " + std::to_string(seed) +
                        ": VM -O0 failed (exit=" + std::to_string(vmO0.exitCode) +
                        "): " + vmO0.stderrText;
        continue;
      }

      const CommandResult vmO2 = runShellCommand(
          shellQuote(primevmPath) + " " + shellQuote(srcPath.string()) + " --entry /main -O2",
          outPath("vm2"),
          errPath("vm2"));
      if (vmO2.signaled || vmO2.exitCode != vmO0.exitCode || vmO2.stdoutText != vmO0.stdoutText) {
        failures[idx] = "seed " + std::to_string(seed) +
                        ": VM -O2 mismatch (O0 exit=" + std::to_string(vmO0.exitCode) +
                        " out=" + vmO0.stdoutText + ", O2 exit=" + std::to_string(vmO2.exitCode) +
                        " out=" + vmO2.stdoutText + " err=" + vmO2.stderrText + ")";
        continue;
      }

      if (runNative) {
        const std::filesystem::path binPath = workDir / (stem + ".native");
        const CommandResult compileNative = runShellCommand(
            shellQuote(primecPath) + " " + shellQuote(srcPath.string()) +
                " --emit=native -O2 --entry /main -o " + shellQuote(binPath.string()),
            outPath("natc"),
            errPath("natc"));
        if (compileNative.signaled || compileNative.exitCode != 0) {
          failures[idx] = "seed " + std::to_string(seed) + ": native -O2 compile failed (exit=" +
                          std::to_string(compileNative.exitCode) + "): " + compileNative.stderrText;
          continue;
        }
        const CommandResult runNat =
            runShellCommand(shellQuote(binPath.string()), outPath("natr"), errPath("natr"));
        std::error_code ec;
        std::filesystem::remove(binPath, ec);
        if (runNat.signaled || runNat.exitCode != vmO0.exitCode ||
            runNat.stdoutText != vmO0.stdoutText) {
          failures[idx] = "seed " + std::to_string(seed) +
                          ": native -O2 mismatch (VM exit=" + std::to_string(vmO0.exitCode) +
                          " out=" + vmO0.stdoutText +
                          ", native exit=" + std::to_string(runNat.exitCode) +
                          " out=" + runNat.stdoutText + " err=" + runNat.stderrText + ")";
          continue;
        }
      }

      if (runWasm) {
        const std::filesystem::path wasmPath = workDir / (stem + ".wasm");
        const CommandResult compileWasm = runShellCommand(
            shellQuote(primecPath) + " " + shellQuote(srcPath.string()) +
                " --emit=wasm -O2 --entry /main -o " + shellQuote(wasmPath.string()),
            outPath("wasmc"),
            errPath("wasmc"));
        if (compileWasm.signaled || compileWasm.exitCode != 0) {
          failures[idx] = "seed " + std::to_string(seed) + ": wasm -O2 compile failed (exit=" +
                          std::to_string(compileWasm.exitCode) + "): " + compileWasm.stderrText;
          continue;
        }
        const CommandResult runWasmRes =
            runShellCommand(shellQuote(nodeBin) + " " + shellQuote(wasmRunner.string()) + " " +
                                shellQuote(wasmPath.string()),
                            outPath("wasmr"),
                            errPath("wasmr"));
        std::error_code ec;
        std::filesystem::remove(wasmPath, ec);
        if (runWasmRes.signaled || runWasmRes.exitCode != vmO0.exitCode ||
            runWasmRes.stdoutText != vmO0.stdoutText) {
          failures[idx] = "seed " + std::to_string(seed) +
                          ": wasm -O2 mismatch (VM exit=" + std::to_string(vmO0.exitCode) +
                          " out=" + vmO0.stdoutText +
                          ", wasm exit=" + std::to_string(runWasmRes.exitCode) +
                          " out=" + runWasmRes.stdoutText + " err=" + runWasmRes.stderrText + ")";
          continue;
        }
      }
    }
  };

  std::vector<std::thread> workers;
  workers.reserve(workerCount);
  for (unsigned int i = 0; i < workerCount; ++i) {
    workers.emplace_back(worker);
  }
  for (std::thread &t : workers) {
    t.join();
  }

  for (size_t i = 0; i < failures.size(); ++i) {
    CHECK_MESSAGE(failures[i].empty(), failures[i]);
  }
}

TEST_CASE("deterministic malformed input lex parse sema fuzzer") {
  static const std::array<const char *, 5> kSeeds = {
      "[return<int>] main() { [i32 mut] x{1i32} x = plus(x, 2i32) return(x) }",
      "[struct] Box<T>() { [T] value{0i32} } [return<int>] main() { return(0i32) }",
      "[return<int> effects(io_out)] main() { [i32] a{3i32} if(greater_than(a, 1i32)) { "
      "print_line(a) } return(a) }",
      "[return<int>] helper([i32] n) { [i32 mut] i{0i32} while(less_than(i, n)) { i = plus(i, "
      "1i32) } return(i) }",
      "[return<int>] main() { repeat(3i32) { [f64] v{1.5f64} } return(0i32) }"};

  SplitMix64 rng(0x9e3779b97f4a7c15ULL);
  const std::vector<std::string> defaultEffects = {"io_out", "io_err"};
  size_t totalMutations = 0;
  size_t parseErrors = 0;
  size_t semaErrors = 0;
  size_t accepted = 0;

  const auto startTime = std::chrono::steady_clock::now();

  for (uint64_t i = 0; i < 160; ++i) {
    const std::string seed = kSeeds[rng.range(kSeeds.size())];
    const std::string mutated = mutateSource(seed, rng, i);
    ++totalMutations;

    bool threw = false;
    try {
      primec::Lexer lexer(mutated);
      std::vector<primec::Token> tokens = lexer.tokenize();
      primec::Parser parser(std::move(tokens));
      primec::Program program;
      std::string parseError;
      if (!parser.parse(program, parseError)) {
        ++parseErrors;
        continue;
      }
      primec::Semantics semantics;
      std::string semaError;
      if (!semantics.validate(program, "/main", semaError, defaultEffects, defaultEffects)) {
        ++semaErrors;
      } else {
        ++accepted;
      }
    } catch (const std::exception &ex) {
      threw = true;
      FAIL_CHECK("mutation ", i, " threw std::exception: ", ex.what());
    } catch (...) {
      threw = true;
      FAIL_CHECK("mutation ", i, " threw unknown exception");
    }
    REQUIRE_FALSE(threw);
  }

  const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - startTime)
                             .count();
  CHECK(totalMutations == 160);
  CHECK(parseErrors + semaErrors + accepted == totalMutations);
  CHECK(parseErrors > 0);
  CHECK_MESSAGE(elapsedMs < 2000, "malformed-input fuzzer exceeded 2s budget: ", elapsedMs, " ms");
}

TEST_SUITE_END();
