#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.ir.raise_lint_cli");

// `primec --lint=raise` (docs/spec/integration-and-tooling.md, Raise lint): warnings with a replacement for the
// constructs that a plainer spelling lowers identically. The tests run the primec binary from the build directory.

namespace {

struct RunResult {
  int exitCode = -1;
  std::string out;
  std::string err;
};

std::string readFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

RunResult runCommand(const std::string &command) {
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

std::string writeSource(const std::string &relative, const std::string &text) {
  const std::filesystem::path path = primec::testing::testScratchPath("raise_lint_cli/" + relative);
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
  return path.string();
}

RunResult lint(const std::string &path, const std::string &flags = "--emit-diagnostics") {
  return runCommand("./primec --lint=raise " + flags + " '" + path + "'");
}

size_t countOf(const std::string &text, const std::string &needle) {
  size_t count = 0;
  for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) {
    ++count;
  }
  return count;
}

bool has(const std::string &text, const std::string &needle) {
  return text.find(needle) != std::string::npos;
}

} // namespace

TEST_CASE("the raise lint reports an implied literal suffix with its replacement") {
  const std::string path = writeSource("suffix/app.prime", R"([i32 effects(none)]
add_one([i32] value) {
  return(value + 1i32)
}

[i32]
main() {
  return(add_one(41i32))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(countOf(result.err, "\"code\":\"PSL0001\"") == 2);
  CHECK(has(result.err, "\"severity\":\"warning\""));
  CHECK(has(result.err,
            "\"fixes\":[{\"span\":{\"file\":\"" + path +
                "\",\"line\":3,\"column\":18,\"end_line\":3,\"end_column\":22},"
                "\"replacement\":\"1\"}]"));
  CHECK(has(result.err, "\"replacement\":\"41\""));
  CHECK(has(result.err, "\"primary_span\":{\"file\":\"" + path + "\",\"line\":8,\"column\":18,"));
}

TEST_CASE("the raise lint keeps a suffix that picks another type") {
  // `id(5u64)` is a `u64`; the plain literal would make it an `i32` and a different instance of `id`.
  const std::string path = writeSource("suffix_type/app.prime", R"([T effects(none)]
id<T>([T] value) {
  return(value)
}

[i32]
main() {
  [u64] wide{id(5u64)}
  [i32] narrow{id(7i32)}
  return(narrow)
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(countOf(result.err, "\"code\":\"PSL0001\"") == 1);
  CHECK(has(result.err, "\"line\":9,\"column\":19"));
  CHECK_FALSE(has(result.err, "5u64"));
}

TEST_CASE("the raise lint writes operator calls as operators and parenthesizes where needed") {
  const std::string path = writeSource("operators/app.prime", R"([i32 effects(none)]
calc([i32] a, [i32] b) {
  [i32] c{plus(a, b)}
  [bool] same{equal(c, 3)}
  return(minus(a, minus(b, multiply(c, 2))))
}

[i32]
main() {
  return(calc(1, 2))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(has(result.err, "\"replacement\":\"a + b\""));
  CHECK(has(result.err, "\"replacement\":\"c == 3\""));
  // The right operand of `-` keeps its parentheses, the product needs none.
  CHECK(has(result.err, "\"replacement\":\"a - (b - c * 2)\""));
  CHECK(countOf(result.err, "\"code\":\"PSL0002\"") == 3);
}

TEST_CASE("the raise lint parenthesizes an operator call that has neighbors") {
  const std::string path = writeSource("neighbors/app.prime", R"([i32 effects(none)]
scale([i32] a, [i32] b) {
  return(plus(a, b) * 2)
}

[i32]
main() {
  return(scale(1, 2))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(has(result.err, "\"replacement\":\"(a + b)\""));
}

TEST_CASE(
    "the raise lint leaves member calls and definitions that are named like an operator alone") {
  const std::string path = writeSource("lookalikes/app.prime", R"([struct]
Box() {
  [i32] value{1}

  [i32 effects(none)]
  plus([i32] other) {
    return(this.value + other)
  }
}

[i32]
main() {
  [Box] box{Box{2}}
  return(box.plus(3))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(countOf(result.err, "PSL0002") == 0);
}

TEST_CASE("the raise lint is silent on a program that is already plain") {
  const std::string path = writeSource("plain/app.prime", R"([i32]
main() {
  [i32] value{40}
  return(value + 2)
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(result.err == "{\"version\":1,\"diagnostics\":[]}\n");
}

TEST_CASE("the raise lint prints text warnings without --emit-diagnostics") {
  const std::string path = writeSource("text/app.prime", R"([i32]
main() {
  return(1i32 + 2)
}
)");
  const RunResult result = lint(path, "");
  CHECK(result.exitCode == 0);
  CHECK(has(result.err, path + ":3:10: warning: the `i32` suffix is implied: write `1` [PSL0001]"));
}

TEST_CASE("the raise lint output is sorted and repeatable") {
  const std::string path = writeSource("sorted/app.prime", R"([i32 effects(none)]
mix([i32] a) {
  return(plus(a, 1i32))
}

[i32]
main() {
  return(mix(2i32))
}
)");
  const RunResult first = lint(path);
  const RunResult second = lint(path);
  CHECK(first.err == second.err);
  const size_t suffixInMix = first.err.find("\"code\":\"PSL0001\"");
  const size_t operatorInMix = first.err.find("\"code\":\"PSL0002\"");
  CHECK(operatorInMix != std::string::npos);
  CHECK(suffixInMix != std::string::npos);
  // Same line: the operator call starts before the suffix inside it, so it is listed first.
  CHECK(operatorInMix < suffixInMix);
}

TEST_CASE("the raise lint skips files classed as bridge or substrate code") {
  const std::string path =
      writeSource("exempt/stdlib/std/collections/internal_probe.prime", R"([i32]
main() {
  return(plus(1i32, 2i32))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(result.err == "{\"version\":1,\"diagnostics\":[]}\n");
}

TEST_CASE("the raise lint lints an imported user file and not the standard library") {
  writeSource("imports/lib/helpers.prime", R"([public i32 effects(none)]
twice([i32] value) {
  return(multiply(value, 2i32))
}
)");
  const std::string path = writeSource("imports/app.prime", R"(import<"lib/helpers.prime">

[i32]
main() {
  return(twice(21))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(has(result.err, "lib/helpers.prime"));
  CHECK(has(result.err, "\"replacement\":\"value * 2i32\""));
  CHECK(countOf(result.err, "/stdlib/") == 0);
}

TEST_CASE("the raise lint reports the error of a program that does not compile") {
  const std::string path = writeSource("broken/app.prime", R"([i32]
main() {
  return(missing(1i32))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode != 0);
  CHECK(has(result.err, "\"code\":\"PSC1005\""));
}

TEST_CASE("the raise lint is off unless asked for and rejects an unknown lint name") {
  const std::string path = writeSource("off/app.prime", R"([i32]
main() {
  return(1i32)
}
)");
  const RunResult plain = runCommand("./primec --emit-diagnostics --dump-stage ast '" + path + "'");
  CHECK(plain.exitCode == 0);
  CHECK(countOf(plain.err, "PSL") == 0);
  const RunResult unknown = runCommand("./primec --lint=other '" + path + "'");
  CHECK(unknown.exitCode == 2);
  CHECK(has(unknown.err, "--lint"));
}

TEST_SUITE_END();
