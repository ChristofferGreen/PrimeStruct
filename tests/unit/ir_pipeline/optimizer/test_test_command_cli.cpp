#include "RaiseLintTestSupport.h"

#include "third_party/doctest.h"

#include <string>

TEST_SUITE_BEGIN("primestruct.ir.test_command_cli");

// `primec --test` and the `[test]` transform (docs/spec/transforms.md, docs/spec/integration-and-tooling.md, Tests).

using namespace raise_lint_test;

namespace {

RunResult runTests(const std::string &path) {
  return runCommand("./primec --test '" + path + "'");
}

} // namespace

TEST_CASE("primec --test reports each test in path order and exits 1 on a failure") {
  const std::string path = writeSource("tests_report/app.prime", R"(import /std/collections/*

[i32 require(n > 0) effects(none)]
checked([i32] n) {
  return(n)
}

[i32 effects(none)]
zero() {
  return(0)
}

[test void effects(none)]
fails_require() {
  checked(zero())
}

[test void effects(heap_alloc)]
faults_on_index() {
  [vector<i32>] values{1, 2}
  [i32] unused{values[5]}
}

[test void]
passes() {
}

[test void]
a_first() {
}

[i32 effects(none)]
main() {
  return(7)
}
)");
  const RunResult result = runTests(path);
  CHECK(result.exitCode == 1);
  const size_t first = result.out.find("pass /a_first\n");
  const size_t second = result.out.find("fail /faults_on_index: ");
  const size_t third = result.out.find("fail /fails_require: ");
  const size_t fourth = result.out.find("pass /passes\n");
  CHECK(first != std::string::npos);
  CHECK(first < third);
  CHECK(third < second);
  CHECK(second < fourth);
  CHECK(has(result.out, "requirement contract failed on /checked"));
  CHECK(has(result.out, "2 passed, 2 failed\n"));
}

TEST_CASE("primec --test exits 0 when every test passes and names the count") {
  const std::string path = writeSource("tests_pass/app.prime", R"([test void]
holds() {
}

[i32 effects(none)]
main() {
  return(3)
}
)");
  const RunResult result = runTests(path);
  CHECK(result.exitCode == 0);
  CHECK(result.out == "pass /holds\n1 passed, 0 failed\n");
}

TEST_CASE("primec --test says so when the program has no tests") {
  const std::string path = writeSource("tests_none/app.prime", R"([i32 effects(none)]
main() {
  return(3)
}
)");
  const RunResult result = runTests(path);
  CHECK(result.exitCode == 0);
  CHECK(result.out == "no tests\n");
}

TEST_CASE("a test parameter of a type that cannot be generated fails the test") {
  const std::string path = writeSource("tests_params/app.prime", R"([test void]
needs_input([f32] value) {
}

[i32 effects(none)]
main() {
  return(3)
}
)");
  const RunResult result = runTests(path);
  CHECK(result.exitCode == 1);
  CHECK(has(result.out, "fail /needs_input: property test parameters take integers, bool, enums"));
}

TEST_CASE("a test is not part of a normal compile or run") {
  const std::string path = writeSource("tests_absent/app.prime", R"([test void]
never_called() {
}

[i32 effects(none)]
main() {
  return(3)
}
)");
  const RunResult dump = runCommand("./primec --emit=vm --dump-stage ir_lowered '" + path + "'");
  CHECK(dump.exitCode == 0);
  CHECK_FALSE(has(dump.out, "never_called"));
  CHECK(runCommand("./primec --emit=vm '" + path + "'").exitCode == 3);
}

TEST_CASE("the outline marks a test") {
  const std::string path = writeSource("tests_outline/app.prime", R"([test void]
marked() {
}

[i32 effects(none)]
main() {
  return(3)
}
)");
  const RunResult result = runCommand("./primec --emit=outline '" + path + "'");
  CHECK(result.exitCode == 0);
  CHECK(countOf(result.out, "\"test\": true") == 1);
}

TEST_CASE("--emit-coverage counts the instructions each test reaches per definition") {
  const std::string path = writeSource("tests_coverage/app.prime", R"(namespace app {
  [i32 effects(none)]
  first() {
    return(1)
  }

  [i32 effects(none)]
  second([i32] value) {
    if(value > 5, then() { return(value + 1) }, else() { return(value) })
  }

  [i32 effects(none)]
  never() {
    return(9)
  }
}

[test void effects(none)]
reaches_first() {
  [i32] unused{/app/first()}
}

[test void effects(none)]
reaches_second() {
  [i32] unused{/app/second(2)}
}

[i32 effects(none)]
main() {
  return(0)
}
)");
  const std::string output = path + ".coverage.json";
  const RunResult first =
      runCommand("./primec --test --emit-coverage -o '" + output + "' '" + path + "'");
  CHECK(first.exitCode == 0);
  CHECK(first.out == "pass /reaches_first\npass /reaches_second\n2 passed, 0 failed\n");
  const std::string document = readFile(output);
  CHECK(has(document, "\"coverageVersion\": 1"));
  CHECK(has(document, "\"tests\": [\"/reaches_first\", \"/reaches_second\"]"));
  CHECK(has(document, "{\"path\": \"/app/first\""));
  CHECK(has(document, "\"tests\": [\"/reaches_first\"]}"));
  CHECK(has(document, "\"tests\": [\"/reaches_second\"]}"));
  // `never` is in no test's module: nothing reached, but its size is known from a lowering that is not run. The
  // namespace has no entry of its own.
  const size_t never = document.find("{\"path\": \"/app/never\"");
  REQUIRE(never != std::string::npos);
  const std::string neverLine = document.substr(never, document.find('\n', never) - never);
  CHECK(has(neverLine, "\"reached\": 0, \"total\": "));
  CHECK_FALSE(has(neverLine, "\"total\": null"));
  CHECK(has(neverLine, "\"hits\": 0, \"tests\": []}"));
  CHECK_FALSE(has(document, "{\"path\": \"/app\","));
  // Byte-identical across runs.
  const RunResult second =
      runCommand("./primec --test --emit-coverage -o '" + output + ".2' '" + path + "'");
  CHECK(second.exitCode == 0);
  CHECK(readFile(output + ".2") == document);
}

namespace {

std::filesystem::path coverageFixtureDirectory() {
  return std::filesystem::current_path().parent_path() / "tests" / "fixtures" / "outline";
}

// Compares `actual` with the golden file of the outline fixtures; with PRIMESTRUCT_UPDATE_OUTLINE_GOLDENS set it writes
// the golden instead.
bool matchesOutlineGolden(const std::string &actual, const std::string &name) {
  const std::filesystem::path golden = coverageFixtureDirectory() / name;
  if (std::getenv("PRIMESTRUCT_UPDATE_OUTLINE_GOLDENS") != nullptr) {
    std::ofstream(golden, std::ios::binary) << actual;
    return true;
  }
  return readFile(golden) == actual;
}

// The text of the `coverage` member of the entry of `path` in `outline`; empty when there is none.
std::string coverageOf(const std::string &outline, const std::string &path) {
  const size_t entry = outline.find("\"path\": \"" + path + "\"");
  if (entry == std::string::npos) {
    return {};
  }
  size_t end = outline.find("\n    }", entry);
  const size_t at = outline.find("\"coverage\": ", entry);
  if (at == std::string::npos || at > end) {
    return {};
  }
  // The member after it, `trust`, is not part of it.
  const size_t next = outline.find(",\n      \"trust\"", at);
  end = next != std::string::npos && next < end ? next : end;
  return outline.substr(at + 12, end - at - 12);
}

// The number after `key` in `text`.
long numberAfter(const std::string &text, const std::string &key) {
  const size_t at = text.find(key);
  return at == std::string::npos ? -1 : std::strtol(text.c_str() + at + key.size(), nullptr, 10);
}

} // namespace

TEST_CASE(
    "--emit=outline --coverage merges the reached instructions and the tests per definition") {
  const std::filesystem::path source = coverageFixtureDirectory() / "coverage" / "main.prime";
  const std::string document = writeSource("outline_coverage/coverage.json", "");
  const RunResult tests =
      runCommand("./primec --test --emit-coverage -o '" + document + "' '" + source.string() + "'");
  REQUIRE(tests.exitCode == 0);
  const RunResult plain = runCommand("./primec --emit=outline '" + source.string() + "'");
  REQUIRE(plain.exitCode == 0);
  CHECK_FALSE(has(plain.out, "\"coverage\""));
  const RunResult merged =
      runCommand("./primec --emit=outline --coverage '" + document + "' '" + source.string() + "'");
  REQUIRE(merged.exitCode == 0);
  CHECK(matchesOutlineGolden(merged.out, "coverage.outline.json"));
  // A function the tests reach lists them, one nothing reaches has none and no size, and the namespace sums them.
  const std::string first = coverageOf(merged.out, "/app/first");
  CHECK(has(first, "\"tests\": [\"/reaches_both\", \"/reaches_first\"]"));
  CHECK(numberAfter(first, "\"reached\": ") > 0);
  CHECK(numberAfter(first, "\"reached\": ") == numberAfter(first, "\"total\": "));
  const std::string second = coverageOf(merged.out, "/app/second");
  CHECK(has(second, "\"tests\": [\"/reaches_both\"]"));
  CHECK(numberAfter(second, "\"reached\": ") < numberAfter(second, "\"total\": "));
  CHECK(has(coverageOf(merged.out, "/app/never"), "\"reached\": 0"));
  CHECK(numberAfter(coverageOf(merged.out, "/app/never"), "\"total\": ") > 0);
  const std::string space = coverageOf(merged.out, "/app");
  CHECK(numberAfter(space, "\"reached\": ") ==
        numberAfter(first, "\"reached\": ") + numberAfter(second, "\"reached\": "));
  CHECK(has(space, "\"tests\": [\"/reaches_both\", \"/reaches_first\"]"));
  // What the document does not list (a test) has `null`.
  CHECK(coverageOf(merged.out, "/reaches_first") == "null");
  // Byte-identical across runs.
  const RunResult again =
      runCommand("./primec --emit=outline --coverage '" + document + "' '" + source.string() + "'");
  CHECK(again.out == merged.out);
}

namespace {
// The text of the string member `key` of the entry of `path` in `outline` (`null` for a null one); empty without the entry.
std::string memberOf(const std::string &outline, const std::string &path, const std::string &key) {
  const size_t entry = outline.find("\"path\": \"" + path + "\"");
  if (entry == std::string::npos) {
    return {};
  }
  const size_t end = outline.find("\n    }", entry);
  const size_t at = outline.find("\"" + key + "\": ", entry);
  if (at == std::string::npos || at > end) {
    return {};
  }
  const size_t from = at + key.size() + 4;
  if (outline.compare(from, 4, "null") == 0) {
    return "null";
  }
  return outline.substr(from + 1, outline.find('"', from + 1) - from - 1);
}
} // namespace

TEST_CASE(
    "--emit=outline --coverage gives each function a trust level and a namespace the lowest") {
  const std::filesystem::path source = coverageFixtureDirectory() / "trust" / "main.prime";
  const std::string document = writeSource("outline_trust/coverage.json", "");
  REQUIRE(
      runCommand("./primec --test --emit-coverage -o '" + document + "' '" + source.string() + "'")
          .exitCode == 0);
  const RunResult merged =
      runCommand("./primec --emit=outline --coverage '" + document + "' '" + source.string() + "'");
  REQUIRE(merged.exitCode == 0);
  CHECK(matchesOutlineGolden(merged.out, "trust.outline.json"));
  // A function with contracts is contracted whether or not a test reaches it; one a test reaches is tested; else none.
  CHECK(memberOf(merged.out, "/app/guarded", "trust") == "contracted");
  CHECK(memberOf(merged.out, "/app/reached", "trust") == "tested");
  CHECK(memberOf(merged.out, "/app/bare", "trust") == "none");
  CHECK(memberOf(merged.out, "/app/bare", "trustCause") == "null");
  // A namespace takes the lowest level beneath it and names the function that sets it.
  CHECK(memberOf(merged.out, "/app", "trust") == "none");
  CHECK(memberOf(merged.out, "/app", "trustCause") == "/app/bare");
  CHECK(memberOf(merged.out, "/safe", "trust") == "contracted");
  // A test has no trust.
  CHECK(memberOf(merged.out, "/reaches_one", "trust") == "null");
  // Without a coverage document `tested` is unknown, so the outline carries no trust at all.
  const RunResult plain = runCommand("./primec --emit=outline '" + source.string() + "'");
  REQUIRE(plain.exitCode == 0);
  CHECK_FALSE(has(plain.out, "\"trust\""));
  const RunResult again =
      runCommand("./primec --emit=outline --coverage '" + document + "' '" + source.string() + "'");
  CHECK(again.out == merged.out);
}

TEST_CASE("--coverage with a missing file or a document that is not coverage is a diagnostic") {
  const std::filesystem::path source = coverageFixtureDirectory() / "coverage" / "main.prime";
  const RunResult missing = runCommand("./primec --emit=outline --coverage '" +
                                       writeSource("outline_coverage/missing/none.txt", "") +
                                       ".absent' '" + source.string() + "'");
  CHECK(missing.exitCode != 0);
  CHECK(missing.out.empty());
  CHECK(has(missing.err, "cannot read the coverage file"));
  const std::string wrong =
      writeSource("outline_coverage/wrong.json", "{\"coverageVersion\": 2}\n");
  const RunResult version =
      runCommand("./primec --emit=outline --coverage '" + wrong + "' '" + source.string() + "'");
  CHECK(version.exitCode != 0);
  CHECK(version.out.empty());
  CHECK(has(version.err, "not a coverageVersion 1 document"));
  const std::string broken =
      writeSource("outline_coverage/broken.json", "{\"coverageVersion\": 1,");
  const RunResult text =
      runCommand("./primec --emit=outline --coverage '" + broken + "' '" + source.string() + "'");
  CHECK(text.exitCode != 0);
  CHECK(has(text.err, "the coverage is not JSON"));
}

TEST_CASE("a run without --emit-coverage writes no coverage") {
  const std::string path = writeSource("tests_no_coverage/app.prime", R"([test void]
holds() {
}

[i32 effects(none)]
main() {
  return(0)
}
)");
  const RunResult result = runTests(path);
  CHECK_FALSE(has(result.out, "coverageVersion"));
}

TEST_SUITE_END();
