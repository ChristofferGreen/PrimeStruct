#include "RaiseLintTestSupport.h"

#include "third_party/doctest.h"

#include <string>

TEST_SUITE_BEGIN("primestruct.ir.test_command_property");

// Parameterized `[test]` definitions run as properties (docs/spec/integration-and-tooling.md, Property tests).

using namespace raise_lint_test;

namespace {

const char *IndexOfMaxProgram = R"(import /std/collections/*
import /std/test/*

[return<i32> effects(none)]
index_of_max([vector<i32>] values) {
  [i32 mut] best{0}
  [i32 mut] i{1}
  while(i < count(values) - BOUND) {
    if(values[i] > values[best]) { best = i }
    i = i + 1
  }
  return(best)
}

[test require(count(values) > 0) effects(none)]
finds_max([vector<i32>] values) {
  [i32] at{index_of_max(values)}
  check(forall(k in 0..count(values)) { values[at] >= values[k] })
}

[i32 effects(none)]
main() {
  return(0)
}
)";

std::string indexOfMax(const std::string &bound) {
  std::string text = IndexOfMaxProgram;
  text.replace(text.find("BOUND"), 5, bound);
  return text;
}

RunResult runProperty(const std::string &path, const std::string &flags = "") {
  return runCommand("./primec --test " + flags + " '" + path + "'");
}

} // namespace

TEST_CASE("a property that holds passes with its trial count and seed") {
  const std::string path = writeSource("property_pass/app.prime", indexOfMax("0"));
  const RunResult result = runProperty(path);
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "pass /finds_max (100 trials, seed 1)\n"));
}

TEST_CASE("a failing property shrinks to a minimal counterexample") {
  const std::string path = writeSource("property_fail/app.prime", indexOfMax("1"));
  const RunResult result = runProperty(path);
  CHECK(result.exitCode == 1);
  // The last element is never read, so two elements with the larger one last are the least that fail.
  CHECK(has(result.out, "fail /finds_max: counterexample values = [-1, 0] (seed 1, trial "));
  CHECK(has(result.out, "a check(...) did not hold"));
  CHECK(has(result.out, "0 passed, 1 failed\n"));
}

TEST_CASE("the same seed gives the same run and another seed another one") {
  const std::string path = writeSource("property_seed/app.prime", indexOfMax("1"));
  const RunResult first = runProperty(path, "--test-seed 7");
  const RunResult second = runProperty(path, "--test-seed 7");
  CHECK(first.out == second.out);
  CHECK(has(first.out, "seed 7, trial "));
  const RunResult other = runProperty(path, "--test-seed 8");
  CHECK(has(other.out, "seed 8, trial "));
  CHECK(has(other.out, "counterexample values = ["));
}

TEST_CASE("--test-trials sets how many inputs a property runs on") {
  const std::string path = writeSource("property_trials/app.prime", indexOfMax("0"));
  const RunResult result = runProperty(path, "--test-trials 12");
  CHECK(has(result.out, "pass /finds_max (12 trials, seed 1)\n"));
}

TEST_CASE("--emit-diagnostics reports the counterexample as a diagnostic") {
  const std::string path = writeSource("property_diag/app.prime", indexOfMax("1"));
  const RunResult result = runProperty(path, "--emit-diagnostics");
  CHECK(result.exitCode == 1);
  CHECK(has(result.err, "\"message\":\"property test /finds_max failed for values = [-1, 0]\""));
  CHECK(has(result.err, "\"counterexample: values = [-1, 0]\""));
  CHECK(has(result.err, "\"seed: 1\""));
}

TEST_CASE("the diagnostic of a failing property points at the test") {
  const std::string path = writeSource("property_span/app.prime", indexOfMax("1"));
  const RunResult result = runProperty(path, "--emit-diagnostics");
  CHECK(result.exitCode == 1);
  CHECK(has(result.err, "\"primary_span\":{\"file\":\"" + path + "\",\"line\":16,\"column\":1,"));
}

TEST_CASE("the diagnostic of a property in an imported file names that file") {
  const std::string lib = writeSource("property_span_import/lib/props.prime", R"(import /std/test/*

[test effects(none)]
prop([i32] a) {
  check(a < 0)
}
)");
  const std::string app = writeSource("property_span_import/app.prime", R"(import<"lib/props.prime">

[i32 effects(none)]
main() {
  return(0)
}
)");
  const std::string root = app.substr(0, app.rfind('/'));
  const RunResult result = runProperty(app, "--emit-diagnostics --import-path '" + root + "'");
  CHECK(result.exitCode == 1);
  CHECK(has(result.err, "\"primary_span\":{\"file\":\"" + lib + "\",\"line\":4,\"column\":1,"));
}

TEST_CASE("inputs the require of a test excludes are not run") {
  const std::string path = writeSource("property_require/app.prime", R"(import /std/test/*

[test require(n > 0, n < 10) effects(none)]
in_range([i32] n) {
  check(n >= 1)
  check(n <= 9)
}

[i32 effects(none)]
main() {
  return(0)
}
)");
  const RunResult result = runProperty(path);
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "pass /in_range (100 trials, seed 1)\n"));
}

TEST_CASE("a require joined with && narrows the inputs of a property") {
  const std::string path = writeSource("property_and/app.prime", R"(import /std/test/*

[test require(n > 0 && n < 10 && !(n == 5)) effects(none)]
in_range([i32] n) {
  check(n >= 1)
  check(n <= 9)
  check(n != 5)
}

[i32 effects(none)]
main() {
  return(0)
}
)");
  const RunResult result = runProperty(path);
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "pass /in_range (100 trials, seed 1)\n"));
}

TEST_CASE("a require no input satisfies fails the property") {
  const std::string path = writeSource("property_nothing/app.prime", R"(import /std/test/*

[test require(n > 5, n < 3) effects(none)]
impossible([i32] n) {
  check(true)
}

[i32 effects(none)]
main() {
  return(0)
}
)");
  const RunResult result = runProperty(path);
  CHECK(result.exitCode == 1);
  CHECK(has(result.out, "fail /impossible: no input satisfied the require(...) of /impossible"));
}

TEST_CASE("properties take fixed-width integers, bool, enums, structs and arrays") {
  const std::string path = writeSource("property_types/app.prime", R"(import /std/collections/*
import /std/test/*

[enum]
Color {
  red
  green
  blue
}

[struct]
Pair {
  [i32] left{0}
  [bool] right{false}
}

[test effects(none)]
narrow_integers([u8] a, [i8] b, [u16] c, [bool] flag) {
  check(a <= 255)
  check(b >= -128)
  check(c <= 65535)
}

[test effects(none)]
enum_and_struct([Color] c, [Pair] p) {
  check(c == Color.red || c == Color.green || c == Color.blue)
  check(p.left == p.left)
}

[test effects(heap_alloc)]
array_lengths([array<i32>] xs) {
  check(count(xs) < 4)
}

[test effects(heap_alloc)]
vectors_of_structs([vector<Pair>] ps) {
  check(count(ps) <= 6)
}

[i32 effects(none)]
main() {
  return(0)
}
)");
  const RunResult result = runProperty(path);
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "pass /array_lengths (100 trials, seed 1)\n"));
  CHECK(has(result.out, "pass /enum_and_struct (100 trials, seed 1)\n"));
  CHECK(has(result.out, "pass /narrow_integers (100 trials, seed 1)\n"));
  CHECK(has(result.out, "pass /vectors_of_structs (100 trials, seed 1)\n"));
  CHECK(has(result.out, "4 passed, 0 failed\n"));
}

TEST_CASE("a failing enum property shrinks to the first entry that fails") {
  const std::string path = writeSource("property_enum/app.prime", R"(import /std/test/*

[enum]
Color {
  red
  green
  blue
}

[test effects(none)]
not_blue([Color] c) {
  check(c != Color.blue)
}

[i32 effects(none)]
main() {
  return(0)
}
)");
  const RunResult result = runProperty(path);
  CHECK(result.exitCode == 1);
  CHECK(has(result.out, "counterexample c = Color.blue"));
}

TEST_CASE("parameterless tests and properties run in one report") {
  const std::string path = writeSource("property_mixed/app.prime", R"(import /std/test/*

[test void]
plain() {
}

[test effects(none)]
holds([i32] n) {
  check(n == n)
}

[i32 effects(none)]
main() {
  return(0)
}
)");
  const RunResult result = runProperty(path);
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "pass /holds (100 trials, seed 1)\npass /plain\n2 passed, 0 failed\n"));
}

TEST_SUITE_END();
