#include "RaiseLintTestSupport.h"

#include "third_party/doctest.h"

#include <string>

TEST_SUITE_BEGIN("primestruct.ir.raise_lint_rules_cli");

// The syntax rules of `primec --lint=raise` (docs/spec/integration-and-tooling.md, Raise lint): indexing and the block
// form of control flow. Each has a finding with its
// replacement and a case where the rewrite would change the program and is not reported.

using namespace raise_lint_test;

TEST_CASE("the raise lint writes at(values, i) as an index") {
  const std::string path = writeSource("index/app.prime", R"(import /std/collections/*

[i32 effects(heap_alloc)]
main() {
  [vector<i32>] values{1, 2, 3}
  return(at(values, 1))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(countOf(result.err, "\"code\":\"PSL0003\"") == 1);
  CHECK(has(result.err, "\"replacement\":\"values[1]\""));
}

TEST_CASE("the raise lint does not turn a member called at into an index") {
  const std::string path = writeSource("index_member/app.prime", R"([struct]
Table() {
  [i32] base{10}

  [i32 effects(none)]
  at([i32] offset) {
    return(this.base + offset)
  }
}

[i32]
main() {
  [Table] table{Table{10}}
  return(table.at(1))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(countOf(result.err, "PSL0003") == 0);
}

TEST_CASE("the raise lint writes if, loop and while calls as blocks") {
  const std::string path = writeSource("control/app.prime", R"([i32 effects(none)]
count_up([i32] which) {
  [i32 mut] total{0}
  if(greater_than(which, 0), then() {
    assign(total, 1)
  }, else() {
    assign(total, 2)
  })
  while(less_than(total, 5), do() {
    assign(total, plus(total, 1))
  })
  loop(2, do() {
    assign(total, plus(total, 1))
  })
  return(total)
}

[i32 effects(none)]
main() {
  return(count_up(1))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(countOf(result.err, "\"code\":\"PSL0004\"") == 3);
  CHECK(has(result.err, "\"replacement\":\"if(greater_than(which, 0)) {"));
  CHECK(has(result.err, "} else {"));
  CHECK(has(result.err, "\"replacement\":\"while(less_than(total, 5)) {"));
  CHECK(has(result.err, "\"replacement\":\"loop(2) {"));
}

TEST_CASE("the raise lint leaves an if that is a value alone") {
  const std::string path = writeSource("control_value/app.prime", R"([i32 effects(none)]
pick([bool] flag) {
  return(if(flag, then() { 1 }, else() { 2 }))
}

[i32 effects(none)]
main() {
  return(pick(true))
}
)");
  const RunResult result = lint(path);
  CHECK(result.exitCode == 0);
  CHECK(countOf(result.err, "PSL0004") == 0);
}

TEST_CASE("the outline with the lint counts findings and low-level constructs per definition") {
  const std::string path = writeSource("outline_counts/app.prime", R"(namespace app {
  [i32 effects(none)]
  first() {
    return(1i32)
  }

  [i64 effects(none)]
  widen([i32] value) {
    return(convert<i64>(value))
  }

  [i32 effects(none)]
  clean([i32] value) {
    return(value + 2)
  }
}

[i32 effects(none)]
main() {
  return(/app/clean(/app/first()))
}
)");
  const RunResult result = runCommand("./primec --emit=outline --lint=raise '" + path + "'");
  CHECK(result.exitCode == 0);
  // One raisable construct in /app/first, one low-level (the template arguments) in /app/widen, and the namespace sums them.
  CHECK(has(result.out, "\"path\": \"/app/first\""));
  CHECK(countOf(result.out, "\"raisable\": 1,") == 2);
  CHECK(countOf(result.out, "\"lowLevel\": 1") == 2);
  CHECK(has(result.out, "\"lint\": {\"rule\": \"raise\", \"findings\": ["));
  CHECK(has(result.out, "\"definition\": \"/app/first\""));
  CHECK(has(result.out, "\"original\": \"1i32\", \"replacement\": \"1\""));
  // Nothing is printed as diagnostics in this mode.
  CHECK(result.err.empty());
}

TEST_CASE("a plain outline has no lint counts and costs no lint run") {
  const std::string path = writeSource("outline_plain/app.prime", R"([i32 effects(none)]
main() {
  return(1i32)
}
)");
  const RunResult result = runCommand("./primec --emit=outline '" + path + "'");
  CHECK(result.exitCode == 0);
  CHECK_FALSE(has(result.out, "raisable"));
  CHECK_FALSE(has(result.out, "\"lint\""));
}

TEST_SUITE_END();
