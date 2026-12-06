#include "third_party/doctest.h"

#include "../test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.bindings.control_flow");

TEST_CASE("borrow checker rejects assign before pointer alias use in repeat body") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  assign(value, 2i32)
  repeat(1i32) {
    [i32] observed{dereference(ptr)}
  }
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("borrowed binding: value") != std::string::npos);
}

TEST_CASE("borrow checker allows assign after pointer alias use in repeat body") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  repeat(1i32) {
    [i32] observed{dereference(ptr)}
  }
  assign(value, 2i32)
  return()
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("borrow checker rejects assign after pointer alias use across while iterations") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  while(true, body(){
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  })
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("borrowed binding: value") != std::string::npos);
}

TEST_CASE("borrow checker rejects assign after pointer alias use across for iterations") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  [i32 mut] i{0i32}
  for(assign(i, 0i32), less_than(i, 3i32), assign(i, plus(i, 1i32)), body(){
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  })
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("borrowed binding: value") != std::string::npos);
}

TEST_CASE("borrow checker allows assign after pointer alias use in single-iteration loop") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  loop(1i32, body(){
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  })
  return()
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("borrow checker allows assign after pointer alias use in single-iteration repeat") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  repeat(true) {
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  }
  return()
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("borrow checker rejects assign before pointer alias use in if branch") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  assign(value, 2i32)
  if(true, then(){
    [i32] observed{dereference(ptr)}
  }, else(){
    [i32] fallback{0i32}
  })
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("borrowed binding: value") != std::string::npos);
}

TEST_CASE("borrow checker allows assign after pointer alias use in if branch") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  if(true, then(){
    [i32] observed{dereference(ptr)}
  }, else(){
    [i32] fallback{0i32}
  })
  assign(value, 2i32)
  return()
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("borrow checker diagnostics include root and sink for pointer alias writes") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32> mut] ptr{location(ref)}
  [Pointer<i32> mut] alias{ptr}
  assign(dereference(alias), 2i32)
  [i32] observed{dereference(ptr)}
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("borrowed binding: value") != std::string::npos);
  CHECK(error.find("root: value") != std::string::npos);
  CHECK(error.find("sink: alias") != std::string::npos);
}

TEST_CASE("borrow checker allows branch-local assign after last pointer alias use with no merge use") {
  const std::string source = R"(
[return<void>]
main() {
  [bool] cond{true}
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  if(cond, then(){
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  }, else(){
  })
  return()
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("borrow checker rejects branch-local assign before post-merge pointer alias use") {
  const std::string source = R"(
[return<void>]
main() {
  [bool] cond{true}
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  if(cond, then(){
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  }, else(){
  })
  [i32] later{dereference(ptr)}
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("borrowed binding: value") != std::string::npos);
}

TEST_CASE("borrow checker rejects match-branch assign before post-merge pointer alias use") {
  const std::string source = R"(
[return<void>]
main() {
  [i32] selector{0i32}
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  match(selector, case(0i32) {
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  }, else() {
  })
  [i32] later{dereference(ptr)}
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("borrowed binding: value") != std::string::npos);
}

TEST_CASE("borrow checker rejects body-block assign before post-block pointer alias use") {
  const std::string source = R"(
[return<void>]
execute_repeat([i32] count) {
  return()
}

[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  execute_repeat(2i32) {
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  }
  [i32] later{dereference(ptr)}
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("borrowed binding: value") != std::string::npos);
}

TEST_CASE("borrow checker allows body-block assign after last pointer alias use with no post-block use") {
  const std::string source = R"(
[return<void>]
execute_repeat([i32] count) {
  return()
}

[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  execute_repeat(2i32) {
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  }
  return()
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("borrow checker rejects a write to a ref-captured binding while the closure is live") {
  // A closure with a `[ref name]` capture is a loan on `name` until the closure's last use
  // (docs/spec/value-lifecycle.md, Lambdas).
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  observe{[ref value, ref]([i32] x) { return(plus(x, value)) }}
  assign(value, 2i32)
  return(observe(1i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("borrowed binding: value") != std::string::npos);
}

TEST_CASE("borrow checker allows a write to a ref-captured binding after the closure's last use") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  observe{[ref value, ref]([i32] x) { return(plus(x, value)) }}
  [i32] seen{observe(1i32)}
  assign(value, 2i32)
  return(plus(seen, value))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("borrow checker rejects loop-body assign before post-loop pointer alias use") {
  SUBCASE("single-iteration repeat") {
    const std::string source = R"(
[return<i32>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  repeat(1i32) {
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  }
  return(dereference(ptr))
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(error.find("borrowed binding: value") != std::string::npos, error);
  }

  SUBCASE("single-iteration loop") {
    const std::string source = R"(
[return<i32>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  loop(1i32, body(){
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  })
  return(dereference(ptr))
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(error.find("borrowed binding: value") != std::string::npos, error);
  }

  SUBCASE("while false") {
    const std::string source = R"(
[return<i32>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  while(false, body(){
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  })
  return(dereference(ptr))
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(error.find("borrowed binding: value") != std::string::npos, error);
  }

  SUBCASE("for false") {
    const std::string source = R"(
[return<i32>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  [i32 mut] i{0i32}
  for(assign(i, 0i32), false, assign(i, plus(i, 1i32)), body(){
    [i32] observed{dereference(ptr)}
    assign(value, 2i32)
  })
  return(dereference(ptr))
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(error.find("borrowed binding: value") != std::string::npos, error);
  }
}

TEST_CASE("borrow checker keeps pointer borrow live across dereference write target") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32> mut] ref{location(value)}
  [Pointer<i32> mut] ptr{location(ref)}
  assign(value, 2i32)
  assign(dereference(ptr), 42i32)
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("borrowed binding: value") != std::string::npos, error);
}

TEST_CASE("borrow checker keeps pointer borrow live across indexed write target") {
  const std::string source = R"(
[return<void>]
main() {
  [array<i32> mut] arr{array<i32>(1i32, 2i32)}
  [i32 mut] index{0i32}
  [Reference<i32>] indexRef{location(index)}
  [Pointer<i32>] indexPtr{location(indexRef)}
  assign(index, 1i32)
  assign(at(arr, dereference(indexPtr)), 42i32)
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("borrowed binding: index") != std::string::npos, error);
}

TEST_CASE("borrow checker keeps pointer borrow live across field write through pointer") {
  const std::string source = R"(
[struct]
Box() {
  [i32 mut] x{0i32}
}

[return<void>]
main() {
  [Box mut] box{Box{}}
  [Reference<Box> mut] boxRef{location(box)}
  [Pointer<Box>] boxPtr{location(boxRef)}
  assign(box, Box{9i32})
  assign(boxPtr.x, 42i32)
  return()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("borrowed binding: box") != std::string::npos, error);
}

TEST_CASE("borrow checker expires pointer borrow before overwriting pointer variable") {
  const std::string source = R"(
[return<i32>]
main() {
  [i32 mut] value{1i32}
  [i32 mut] other{5i32}
  [Reference<i32>] ref{location(value)}
  [Reference<i32>] otherRef{location(other)}
  [Pointer<i32> mut] ptr{location(ref)}
  assign(value, 2i32)
  assign(ptr, location(otherRef))
  return(dereference(otherRef))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
  CHECK(error.empty());
}

TEST_CASE("borrow checker expires pointer borrow immediately after dereference write target") {
  const std::string source = R"(
[return<void>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32> mut] ref{location(value)}
  [Pointer<i32> mut] ptr{location(ref)}
  assign(dereference(ptr), 42i32)
  assign(value, 2i32)
  return()
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
  CHECK(error.empty());
}

TEST_SUITE_END();
