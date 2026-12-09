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

TEST_CASE("a test with parameters is a diagnostic") {
  const std::string path = writeSource("tests_params/app.prime", R"([test void]
needs_input([i32] value) {
}

[i32 effects(none)]
main() {
  return(3)
}
)");
  const RunResult result = runTests(path);
  CHECK(result.exitCode == 2);
  CHECK(has(result.err, "test definition takes no parameters: /needs_input"));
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

TEST_SUITE_END();
