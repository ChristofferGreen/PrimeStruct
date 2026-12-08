#include "third_party/doctest.h"

#include "../test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.calls_flow.control");

TEST_CASE("repeat rejects missing count") {
  const std::string source = R"(
[return<int>]
main() {
  repeat() {
  }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("repeat requires exactly one argument") != std::string::npos);
}

TEST_CASE("repeat requires block arguments") {
  const std::string source = R"(
[return<int>]
main() {
  repeat(2i32)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("repeat requires block arguments") != std::string::npos);
}

TEST_CASE("repeat rejects template arguments") {
  const std::string source = R"(
[return<int>]
main() {
  repeat<i32>(2i32) { 1i32 }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("repeat does not accept template arguments") != std::string::npos);
}

TEST_CASE("loop rejects named arguments") {
  const std::string source = R"(
[return<int>]
main() {
  loop([count] 2i32, do(){ })
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("named arguments not supported for builtin calls") != std::string::npos);
}

TEST_CASE("loop body rejects named arguments") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  loop(2i32, body([step] 1i32) {
    assign(total, plus(total, 1i32))
  })
  return(total)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("loop body requires a block envelope") != std::string::npos);
}

TEST_CASE("for accepts comma separators") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  for([i32 mut] i{0i32}, less_than(i, 2i32), assign(i, plus(i, 1i32))) {
    assign(total, plus(total, i))
  }
  return(total)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("loop rejects template arguments") {
  const std::string source = R"(
[return<int>]
main() {
  loop<i32>(2i32) { }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("loop does not accept template arguments") != std::string::npos);
}

TEST_CASE("brace constructor values validate") {
  const std::string source = R"(
[return<int>]
pick([i32] value) {
  return(value)
}

[return<int>]
main() {
  return(pick{ 3i32 })
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("loop while for validate") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  [i32 mut] i{0i32}
  loop(2i32) {
    assign(total, plus(total, 1i32))
  }
  while(less_than(i 3i32)) {
    assign(total, plus(total, i))
    assign(i, plus(i, 1i32))
  }
  for([i32 mut] j{0i32} less_than(j 2i32) assign(j, plus(j, 1i32))) {
    assign(total, plus(total, j))
  }
  return(total)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("loop accepts i64 count") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  loop(2i64) {
    assign(total, plus(total, 1i32))
  }
  return(total)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("for accepts semicolon separators") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  for([i32 mut] i{0i32}; less_than(i, 3i32); assign(i, plus(i, 1i32))) {
    assign(total, plus(total, i))
  }
  return(total)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("loop rejected in value blocks") {
  const std::string source = R"(
[return<int>]
main() {
  value{
    loop(2i32) { }
    7i32
  }
  return(value)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("loop is only supported as a statement") != std::string::npos);
}

TEST_CASE("loop rejected in single-item value blocks") {
  const std::string source = R"(
[return<int>]
main() {
  value{ loop(1i32) { } }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("loop is only supported as a statement") != std::string::npos);
}

TEST_CASE("for condition accepts binding") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  for([i32 mut] i{0i32} [bool] keep{less_than(i, 2i32)} assign(i, plus(i, 1i32))) {
    if(keep, then(){ assign(total, plus(total, 1i32)) }, else(){ assign(total, plus(total, 0i32)) })
  }
  return(total)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("for step accepts binding") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  for([i32 mut] i{0i32} less_than(i, 2i32) [i32] step{1i32}) {
    assign(total, plus(total, step))
    assign(i, plus(i, step))
  }
  return(total)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("for condition binding requires bool in source syntax") {
  const std::string source = R"(
[return<int>]
main() {
  for([i32] i{0i32} [i32] keep{1i32} assign(i, plus(i, 1i32))) {
  }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("for condition requires bool") != std::string::npos);
}

TEST_CASE("for requires init condition step and body") {
  const std::string source = R"(
[return<int>]
main() {
  for([i32 mut] i{0i32} less_than(i, 2i32) assign(i, plus(i, 1i32)))
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("for requires init, condition, step, and body") != std::string::npos);
}

TEST_CASE("loop rejects non-block body") {
  const std::string source = R"(
[return<int>]
main() {
  loop(2i32, plus(1i32, 2i32))
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("loop body requires a block envelope") != std::string::npos);
}

TEST_CASE("loop rejects negative count") {
  const std::string source = R"(
[return<int>]
main() {
  loop(-1i32) { }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("loop count must be non-negative") != std::string::npos);
}

TEST_CASE("loop rejects non-integer count") {
  const std::string source = R"(
[return<int>]
main() {
  loop(1.5f32) { }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("loop count requires integer") != std::string::npos);
}

TEST_CASE("loop requires count and body") {
  const std::string source = R"(
[return<int>]
main() {
  loop(2i32)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("loop requires count and body") != std::string::npos);
}

TEST_CASE("while condition requires bool") {
  const std::string source = R"(
[return<int>]
main() {
  while(1i32) { }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("while condition requires bool") != std::string::npos);
}

TEST_CASE("while requires condition and body") {
  const std::string source = R"(
[return<int>]
main() {
  while(true)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("while requires condition and body") != std::string::npos);
}

TEST_CASE("loop blocks ignore definition name collisions") {
  const std::string source = R"(
[return<void>]
branch() {
  return()
}

[return<void>]
stepper() {
  return()
}

[return<int>]
main() {
  [i32 mut] total{0i32}
  loop(2i32, branch() {
    assign(total, plus(total, 1i32))
  })
  while(less_than(total, 3i32), branch() {
    assign(total, plus(total, 1i32))
  })
  for([i32 mut] i{0i32}, less_than(i, 2i32), assign(i, plus(i, 1i32)), stepper() {
    assign(total, plus(total, i))
  })
  return(total)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("shared_scope rejects non-loop statements") {
  const std::string source = R"(
[return<int>]
ping() {
  return(0i32)
}

[return<int>]
main() {
  [shared_scope] ping()
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("shared_scope is only valid on loop/while/for statements") != std::string::npos);
}

TEST_CASE("shared_scope rejects arguments") {
  const std::string source = R"(
[return<int>]
main() {
  [shared_scope(1)] loop(1i32) { }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("shared_scope does not accept arguments") != std::string::npos);
}

TEST_CASE("shared_scope rejects template arguments") {
  const std::string source = R"(
[return<int>]
main() {
  [shared_scope<i32>] loop(1i32) { }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("shared_scope does not accept template arguments") != std::string::npos);
}

TEST_CASE("shared_scope requires loop body envelope") {
  const std::string source = R"(
[return<int>]
main() {
  [shared_scope] loop(1i32, do())
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("shared_scope requires loop body in do() { ... }") != std::string::npos);
}

TEST_CASE("shared_scope hoists while bindings") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  [i32 mut] i{0i32}
  [shared_scope]
  while(less_than(i, 3i32)) {
    [i32 mut] acc{0i32}
    assign(acc, plus(acc, 1i32))
    assign(total, plus(total, acc))
    assign(i, plus(i, 1i32))
  }
  return(total)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("reference participates in signedness checks") {
  const std::string source = R"(
[return<int>]
main() {
  [u64 mut] value{1u64}
  [Reference<u64>] ref{location(value)}
  return(plus(ref, 1i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("mixed signed/unsigned") != std::string::npos);
}

#include "test_semantics_calls_and_flow_control_blocks.h"

namespace {

// Validates `body` as the body of a `main` that owns `[vector<i32> mut] xs{vector<i32>(1, 2)}`, through the
// whole pipeline (text filters and the collections import), and returns the diagnostic and its position.
bool validateRangeForBody(const std::string &body,
                          std::string &error,
                          int *line = nullptr,
                          int *column = nullptr) {
  const std::string source =
      "import /std/collections/*\n\n[effects(heap_alloc, io_out)]\nmain() {\n"
      "  [vector<i32> mut] xs{vector<i32>(1, 2)}\n" +
      body + "\n}\n";
  primec::CompilePipelineDiagnosticInfo diagnostics;
  const bool ok = validateProgramThroughCompilePipeline(
      source, "/main", {"io_out", "io_err"}, {"io_out", "io_err"}, error, &diagnostics);
  if (line != nullptr) {
    *line = diagnostics.primarySpan.line;
    *column = diagnostics.primarySpan.column;
  }
  return ok;
}

} // namespace

TEST_CASE("range for accepts reads, mut writes and a call operand") {
  std::string error;
  CHECK(validateRangeForBody("  for([i32] x : xs) {\n    print_line(x)\n  }\n"
                             "  for([i32 mut] x : xs) {\n    x = x + 1\n  }\n"
                             "  for([i32] x : vector<i32>(3)) {\n    print_line(x)\n  }",
                             error));
  CHECK(error.empty());
}

TEST_CASE("range for rejects a non-collection operand at the for") {
  std::string error;
  int line = 0;
  int column = 0;
  CHECK_FALSE(validateRangeForBody(
      "  [i32] n{5}\n  for([i32] x : n) {\n    print_line(x)\n  }", error, &line, &column));
  CHECK(error.find("unknown method: /i32/count") != std::string::npos);
  CHECK(line == 7);
  CHECK(column == 3);
}

TEST_CASE("range for rejects a body that changes the walked collection's count") {
  std::string error;
  int line = 0;
  int column = 0;
  CHECK_FALSE(
      validateRangeForBody("  for([i32] x : xs) {\n    xs.push(x)\n  }", error, &line, &column));
  CHECK(error.find("range for body changes the count of `xs` with `push`") != std::string::npos);
  CHECK(line == 6);
  CHECK(column == 3);
}

TEST_CASE("range for rejects a missing element type and a write without mut") {
  std::string error;
  int line = 0;
  int column = 0;
  CHECK_FALSE(
      validateRangeForBody("  for(x : xs) {\n    print_line(x)\n  }", error, &line, &column));
  CHECK(error.find("range for requires an element type: for([T] item : items)") !=
        std::string::npos);
  CHECK(line == 6);
  CHECK(column == 3);
  error.clear();
  CHECK_FALSE(validateRangeForBody("  for([mut] x : xs) {\n    print_line(x)\n  }", error));
  CHECK(error.find("range for element `x` requires an element type") != std::string::npos);
  error.clear();
  CHECK_FALSE(validateRangeForBody("  for([i32] x : xs) {\n    x = 3\n  }", error));
  CHECK(error.find("range for element `x` is not mutable (`assign`)") != std::string::npos);
}

TEST_CASE("range for rejects an element type that is not the collection's") {
  std::string error;
  int line = 0;
  int column = 0;
  CHECK_FALSE(
      validateRangeForBody("  for([i64] x : xs) {\n    print_line(x)\n  }", error, &line, &column));
  CHECK(error.find("range for element `x` has type i64, but the elements of `xs` are i32") !=
        std::string::npos);
  CHECK(line == 6);
  CHECK(column == 3);
  error.clear();
  CHECK_FALSE(validateRangeForBody(
      "  [array<i32>] fixed{array<i32>(1)}\n  for([bool] x : fixed) {\n    print_line(x)\n  }",
      error));
  CHECK(error.find("range for element `x` has type bool, but the elements of `fixed` are i32") !=
        std::string::npos);
  error.clear();
  CHECK_FALSE(
      validateRangeForBody("  for([f64] x : vector<i32>(3)) {\n    print_line(x)\n  }", error));
  CHECK(error.find("range for element `x` has type f64, but the elements of the collection are "
                   "i32") != std::string::npos);
}

TEST_CASE("range for compares the element type with stdlib vector and String elements") {
  const std::string prelude = "import /std/collections/*\nimport /std/text/*\n\n"
                              "[effects(heap_alloc, io_out)]\nmain() {\n"
                              "  [Vector<String> mut] names{Vector<String>{}}\n"
                              "  [String mut] word{String{}}\n";
  const auto validate = [&](const std::string &body, std::string &error) {
    return validateProgramThroughCompilePipeline(
        prelude + body + "\n}\n", "/main", {"io_out", "io_err"}, {"io_out", "io_err"}, error);
  };
  std::string error;
  CHECK(validate("  for([String] name : names) {\n    print_line(name.count())\n  }\n"
                 "  for([u8] byte : word) {\n    print_line(convert<i32>(byte))\n  }",
                 error));
  CHECK(error.empty());
  error.clear();
  CHECK_FALSE(validate("  for([i32] name : names) {\n    print_line(name)\n  }", error));
  CHECK(error.find("range for element `name` has type i32, but the elements of `names` are") !=
        std::string::npos);
  error.clear();
  CHECK_FALSE(validate("  for([i32] byte : word) {\n    print_line(byte)\n  }", error));
  CHECK(error.find("range for element `byte` has type i32, but the elements of `word` are u8") !=
        std::string::npos);
}

TEST_CASE("range for checks a generic element type after substitution") {
  const std::string source = "import /std/collections/*\n\n"
                             "sum_all<T>([vector<T>] xs) {\n"
                             "  [T mut] total{0}\n"
                             "  for([T] x : xs) {\n    total = total + x\n  }\n"
                             "  return(total)\n}\n\n"
                             "wrong<T>([vector<T>] xs) {\n"
                             "  for([i64] x : xs) {\n    print_line(x)\n  }\n}\n\n"
                             "[effects(heap_alloc, io_out, io_err)]\nmain() {\n"
                             "  [vector<i32> mut] xs{vector<i32>(1, 2)}\n"
                             "  print_line(sum_all(xs))\n  CALL\n}\n";
  const auto withCall = [&](const std::string &call) {
    std::string text = source;
    text.replace(text.find("CALL"), 4, call);
    return text;
  };
  std::string error;
  CHECK(validateProgramThroughCompilePipeline(
      withCall(""), "/main", {"io_out", "io_err"}, {"io_out", "io_err"}, error));
  CHECK_MESSAGE(error.empty(), error);
  error.clear();
  CHECK_FALSE(validateProgramThroughCompilePipeline(
      withCall("wrong(xs)"), "/main", {"io_out", "io_err"}, {"io_out", "io_err"}, error));
  CHECK(error.find("range for element `x` has type i64, but the elements of `xs` are i32") !=
        std::string::npos);
}

TEST_CASE("indexing a vector parameter or local needs the collections import alike") {
  const std::string body = "first_over([vector<i32>] items, [i32] limit) {\n"
                           "  for([i32 mut] i{0}; i < items.count(); ++i) {\n"
                           "    [i32] item{items[i]}\n"
                           "    if(item > limit) {\n      return(item)\n    }\n"
                           "  }\n  return(-1)\n}\n\n"
                           "[effects(heap_alloc, io_out, io_err)]\nmain() {\n"
                           "  [vector<i32> mut] xs{vector<i32>(1, 2, 3, 4)}\n"
                           "  print_line(first_over(xs, 2))\n"
                           "  print_line(xs[1])\n}\n";
  const auto validate = [](const std::string &source, std::string &error, int *line) {
    primec::CompilePipelineDiagnosticInfo diagnostics;
    const bool ok = validateProgramThroughCompilePipeline(
        source, "/main", {"io_out", "io_err"}, {"io_out", "io_err"}, error, &diagnostics);
    if (line != nullptr) {
      *line = diagnostics.primarySpan.line;
    }
    return ok;
  };
  const std::string hint =
      "unknown call target: /std/collections/vector/at (indexing a vector needs "
      "import /std/collections/*)";
  std::string error;
  CHECK_MESSAGE(validate("import /std/collections/*\n\n" + body, error, nullptr), error);
  error.clear();
  int line = 0;
  CHECK_FALSE(validate(body, error, &line));
  CHECK(error.find(hint) != std::string::npos);
  CHECK(line == 3);
  const std::string localOnly = "[effects(heap_alloc, io_out, io_err)]\nmain() {\n"
                                "  [vector<i32> mut] xs{vector<i32>(1, 2, 3, 4)}\n"
                                "  [i32] i{1}\n  print_line(xs[i])\n}\n";
  error.clear();
  CHECK_FALSE(validate(localOnly, error, &line));
  CHECK(error.find(hint) != std::string::npos);
  CHECK(line == 5);
}

TEST_SUITE_END();
