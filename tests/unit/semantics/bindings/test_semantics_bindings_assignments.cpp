#include "third_party/doctest.h"

#include "../test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.bindings.assignments");

TEST_CASE("collections validate") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  array<i32>{1i32, 2i32, 3i32}
  vector<i32>{1i32, 2i32, 3i32}
  map<i32, i32>(1i32, 10i32, 2i32, 20i32)
  return(1i32)
}
)";
  std::string error;
  primec::Program program;
  REQUIRE(validateProgramCapturingProgram(source, "/main", error, program));
  CHECK(error.empty());

  const primec::Definition *mainDef = nullptr;
  for (const auto &def : program.definitions) {
    if (def.fullPath == "/main") {
      mainDef = &def;
      break;
    }
  }
  REQUIRE(mainDef != nullptr);
  REQUIRE(mainDef->statements.size() >= 3);
  CHECK(mainDef->statements[0].isBraceConstructor);
  CHECK(mainDef->statements[0].name() == "array");
  CHECK(mainDef->statements[1].isBraceConstructor);
  CHECK(mainDef->statements[1].name() == "vector");
  CHECK_FALSE(mainDef->statements[2].isBraceConstructor);
  // TODO-4683: the pair constructor ladder was deleted and calls are
  // rewritten to the single variadic entries constructor (map__ov1) at
  // monomorph time, so this pair-shaped call now resolves there instead of
  // a dedicated pair overload (map__ov4, which no longer exists).
  CHECK(mainDef->statements[2].name() == "/std/collections/map/map__ov1__ta77c4e1cde0d2ba9");
}

TEST_CASE("collection literals reject labeled entries") {
  const std::string source = R"(
[return<int>]
main() {
  array<i32>{[value] 1i32}
  return(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("named arguments not supported for builtin calls") != std::string::npos);
}

TEST_CASE("array requires one template argument") {
  const std::string source = R"(
[return<int>]
main() {
  array(1i32, 2i32)
  return(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("array literal requires exactly one template argument") != std::string::npos);
}

TEST_CASE("array rejects envelope-level length template arg") {
  const std::string source = R"(
[return<int>]
main() {
  array<i32, i32>(1i32, 2i32)
  return(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("array<T, N> is unsupported; use array<T> (runtime-count array)") != std::string::npos);
}

TEST_CASE("map constructor odd argument count uses ordinary diagnostics") {
  const std::string source = R"(
import /std/collections/map

[effects(heap_alloc), return<int>]
main() {
  /std/collections/map/map<i32, i32>(1i32, 10i32, 2i32)
  return(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("argument count mismatch") != std::string::npos);
}

TEST_CASE("assign to mutable binding succeeds") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  assign(value, 4i32)
  return(value)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("assign to immutable binding fails") {
  const std::string source = R"(
[return<int>]
main() {
  [i32] value{1i32}
  assign(value, 2i32)
  return(value)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("assign target must be a mutable binding") != std::string::npos);
}

TEST_CASE("assign allowed in expression context") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  return(assign(value, 2i32))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("assign to inferred mutable binding from convert call succeeds") {
  const std::string source = R"(
[return<int>]
main() {
  [mut] current{convert<u64>(1i32)}
  assign(current, plus(current, 2u64))
  return(convert<int>(current))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("assign to indexed vector element succeeds") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  [vector<i32> mut] values{vector<i32>(1i32, 2i32)}
  [i32] index{1i32}
  assign(values[index], 7i32)
  return(values[1i32])
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("assign to indexed inferred vector element succeeds") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  [mut] values{vector<i32>()}
  /std/collections/vector/push(values, 1i32)
  /std/collections/vector/push(values, 2i32)
  [i32] index{1i32}
  assign(values[index], 7i32)
  return(values[1i32])
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("assign to namespaced indexed inferred vector element succeeds") {
  const std::string source = R"(
import /std/collections/*

namespace foo {
[effects(heap_alloc), return<int>]
work() {
  [mut] values{vector<i32>()}
  /std/collections/vector/push(values, 1i32)
  values[0i32] = 9i32
  return(values[0i32])
}
}

[effects(heap_alloc), return<int>]
main() {
  return(/foo/work())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("assign to std-namespaced indexed inferred vector element succeeds") {
  const std::string source = R"(
import /std/collections/*

namespace std {
namespace image {
[public effects(heap_alloc), return<int>]
work() {
  [mut] values{vector<i32>()}
  /std/collections/vector/push(values, 1i32)
  values[0i32] = 9i32
  return(values[0i32])
}
}
}

[effects(heap_alloc), return<int>]
main() {
  return(/std/image/work())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("assign to indexed vector field succeeds") {
  const std::string source = R"(
import /std/collections/*

[struct]
Box {
  [vector<i32> mut] values
}

[effects(heap_alloc), return<int>]
main() {
  [Box mut] box{Box(vector<i32>(1i32, 2i32))}
  [i32] index{1i32}
  assign(box.values[index], 9i32)
  return(box.values[1i32])
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("assign to namespaced indexed vector field succeeds") {
  const std::string source = R"(
import /std/collections/*

namespace shapes {
namespace grid {
[public struct]
Grid() {
  [vector<i32> mut] rectXs{vector<i32>()}
}

namespace Grid {
  [return<void> effects(none)]
  assign_rect([Grid mut] self, [i32] nodeId, [i32] x) {
    self.rectXs[nodeId] = x
  }
}
}
}

[effects(heap_alloc), return<int>]
main() {
  [/shapes/grid/Grid mut] tree{/shapes/grid/Grid()}
  /std/collections/vector/push(tree.rectXs, 1i32)
  tree.assign_rect(0i32, 9i32)
  return(tree.rectXs[0i32])
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("pointer binding and dereference assignment validate") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{5i32}
  [Pointer<i32> mut] ptr{location(value)}
  assign(dereference(ptr), 4i32)
  return(value)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("reference participates in arithmetic") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{5i32}
  [Reference<i32> mut] ref{location(value)}
  assign(ref, plus(ref, 2i32))
  return(plus(1i32, ref))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("location accepts reference binding") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{8i32}
  [Reference<i32> mut] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  return(dereference(ptr))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("dereference requires pointer or reference") {
  const std::string source = R"(
[return<int>]
main() {
  [i32] value{5i32}
  return(dereference(value))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("dereference requires a pointer or reference") != std::string::npos);
}

TEST_CASE("pointer assignment requires mutable binding") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{5i32}
  [Pointer<i32>] ptr{location(value)}
  assign(dereference(ptr), 4i32)
  return(value)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("assign target must be a mutable binding") != std::string::npos);
}

TEST_CASE("assign through non-pointer dereference fails") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  assign(dereference(value), 3i32)
  return(value)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("assign target must be a mutable pointer binding") != std::string::npos);
}

TEST_CASE("reference binding assigns to target") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{5i32}
  [Reference<i32> mut] ref{location(value)}
  assign(ref, 4i32)
  return(value)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("reference assignment requires mutable binding") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{5i32}
  [Reference<i32>] ref{location(value)}
  assign(ref, 4i32)
  return(value)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("assign target must be a mutable binding") != std::string::npos);
}

TEST_CASE("reference binding requires location") {
  const std::string source = R"(
[return<int>]
main() {
  [Reference<i32>] ref{5i32}
  return(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("Reference bindings require location") != std::string::npos);
}

TEST_CASE("reference binding rejects location pointer type mismatch") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{5i32}
  [Pointer<i32>] ptr{location(value)}
  [Reference<i32>] ref{location(ptr)}
  return(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("Reference binding type mismatch") != std::string::npos);
}

TEST_CASE("reference binding rejects location reference type mismatch") {
  const std::string source = R"(
[return<int>]
main() {
  [i64 mut] value{5i64}
  [Reference<i64>] base{location(value)}
  [Reference<i32>] ref{location(base)}
  return(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("Reference binding type mismatch") != std::string::npos);
}

TEST_CASE("safe scope accepts pointer to reference conversion initializer at semantics time") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{5i32}
  [Pointer<i32>] ptr{location(value)}
  [Reference<i32>] ref{ptr}
  return(1i32)
}
  )";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

namespace {

struct AssignDiagnostic {
  std::string message;
  int line = 0;
  int column = 0;
};

AssignDiagnostic firstAssignDiagnostic(const std::string &source) {
  std::string error;
  primec::SemanticDiagnosticInfo info;
  CHECK_FALSE(validateProgramCollectingDiagnostics(source, "/main", error, info));
  AssignDiagnostic found;
  if (!info.records.empty()) {
    found.message = info.records.front().message;
    found.line = info.records.front().primarySpan.line;
    found.column = info.records.front().primarySpan.column;
  }
  return found;
}

} // namespace

TEST_CASE("assigning a scalar of another type to a local is a diagnostic with a span") {
  const std::string source = R"(
[return<int>]
main() {
  [i64 mut] other{2i64}
  assign(other, 2.5f64)
  return(0i32)
}
)";
  const AssignDiagnostic found = firstAssignDiagnostic(source);
  CHECK(found.message.find("assign value type mismatch: expected i64, got f64") == 0);
  CHECK(found.line == 5);
  CHECK(found.column > 0);
}

TEST_CASE("assigning a bool, an f32 or an i32 to a local of another scalar type is a diagnostic") {
  SUBCASE("bool to i64") {
    const AssignDiagnostic found = firstAssignDiagnostic(R"(
[return<int>]
main() {
  [i64 mut] other{2i64}
  assign(other, true)
  return(0i32)
}
)");
    CHECK(found.message.find("assign value type mismatch: expected i64, got bool") == 0);
  }
  SUBCASE("f64 to f32") {
    const AssignDiagnostic found = firstAssignDiagnostic(R"(
[return<int>]
main() {
  [f32 mut] other{1.0f32}
  assign(other, 2.5f64)
  return(0i32)
}
)");
    CHECK(found.message.find("assign value type mismatch: expected f32, got f64") == 0);
  }
  SUBCASE("i32 to bool") {
    const AssignDiagnostic found = firstAssignDiagnostic(R"(
[return<int>]
main() {
  [bool mut] flag{true}
  assign(flag, 1i32)
  return(0i32)
}
)");
    CHECK(found.message.find("assign value type mismatch: expected bool, got i32") == 0);
  }
}

TEST_CASE("assigning a scalar of another type through a Reference parameter is a diagnostic") {
  const AssignDiagnostic found = firstAssignDiagnostic(R"(
[return<void>]
put([Reference<i64> mut] r) {
  assign(dereference(r), 2.5f64)
}

[return<int>]
main() {
  [i64 mut] target{1i64}
  put(target)
  return(0i32)
}
)");
  CHECK(found.message.find("assign value type mismatch: expected i64, got f64") == 0);
  CHECK(found.line == 4);
}

TEST_CASE("assigning a bool through a Reference parameter or a Reference field is a diagnostic") {
  SUBCASE("parameter") {
    const AssignDiagnostic found = firstAssignDiagnostic(R"(
[return<void>]
put([Reference<i64> mut] r) {
  assign(dereference(r), true)
}

[return<int>]
main() {
  [i64 mut] target{1i64}
  put(target)
  return(0i32)
}
)");
    CHECK(found.message.find("assign value type mismatch: expected i64, got bool") == 0);
  }
  SUBCASE("field") {
    const AssignDiagnostic found = firstAssignDiagnostic(R"(
[struct]
Keeper() {
  [Reference<i64> mut] kept

  [return<void>]
  flip() {
    assign(dereference(this.kept), true)
  }
}

[return<int>]
main() {
  [i64 mut] target{1i64}
  [Keeper mut] keeper{Keeper{location(target)}}
  keeper.flip()
  return(0i32)
}
)");
    CHECK(found.message.find("assign value type mismatch: expected i64, got bool") == 0);
  }
}

TEST_CASE("assigning a value of the target's scalar type validates for every scalar") {
  const std::string source = R"(
[return<void>]
put([Reference<i64> mut] r) {
  assign(dereference(r), 7i64)
}

[return<int>]
main() {
  [i32 mut] a{1i32}
  [i64 mut] b{1i64}
  [u64 mut] c{1u64}
  [u8 mut] d{1u8}
  [f32 mut] e{1.0f32}
  [f64 mut] f{1.0f64}
  [bool mut] g{true}
  assign(a, 2i32)
  assign(b, plus(2i64, b))
  assign(c, 2u64)
  assign(d, 2u8)
  assign(e, 2.5f32)
  assign(f, 2.5f64)
  assign(g, false)
  put(b)
  return(a)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a binding initializer takes the exact float type or an explicit convert") {
  const std::string source = R"(
[return<int>]
main() {
  [f32] exact{2.5f32}
  [f64] wide{convert<f64>(exact)}
  [f64] literal{2.5f64}
  [f32] converted{convert<f32>(literal)}
  return(0i32)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a binding initializer does not widen an f32 into an f64") {
  const AssignDiagnostic found = firstAssignDiagnostic(R"(
[return<int>]
main() {
  [f32] exact{2.5f32}
  [f64] wide{exact}
  return(0i32)
}
)");
  CHECK(found.message.find(
            "binding initializer type mismatch: expected f64 got f32; write convert<f64>(...)") ==
        0);
  CHECK(found.line == 5);
}

TEST_CASE("an f32 argument does not widen into an f64 parameter") {
  const std::string source = R"(
[return<f64>]
take([f64] value) {
  return(value)
}

[return<int>]
main() {
  [f32] exact{2.5f32}
  take(exact)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("argument type mismatch for /take parameter value: expected f64 got f32; write "
                   "convert<f64>(...)") != std::string::npos);
}

TEST_CASE("a binding initializer does not narrow a float, like assignment") {
  SUBCASE("f64 literal to f32") {
    const AssignDiagnostic found = firstAssignDiagnostic(R"(
[return<int>]
main() {
  [f32] z{2.5f64}
  return(0i32)
}
)");
    CHECK(found.message.find("binding initializer type mismatch") == 0);
    CHECK(found.line == 4);
  }
  SUBCASE("f64 binding to f32") {
    const AssignDiagnostic found = firstAssignDiagnostic(R"(
[return<int>]
main() {
  [f64] wide{2.5f64}
  [f32] z{wide}
  return(0i32)
}
)");
    CHECK(found.message.find("binding initializer type mismatch") == 0);
  }
}

TEST_CASE("assign rejects mismatched generic struct specializations across target shapes") {
  const std::string boxDef = R"(
[struct]
Box<T>() {
  [T] value
}
)";
  SUBCASE("local Name target") {
    const std::string source = boxDef + R"(
[return<int>]
main() {
  [Box<i32> mut] box{Box<i32>{1i32}}
  assign(box, Box<string>{"hi"utf8})
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
  SUBCASE("struct field target") {
    const std::string source = boxDef + R"(
[struct]
Holder() {
  [Box<i32> mut] box{Box<i32>{1i32}}
}

[return<int>]
main() {
  [Holder mut] holder{Holder{}}
  assign(holder.box, Box<string>{"hi"utf8})
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
  SUBCASE("dereference target") {
    const std::string source = boxDef + R"(
[return<int>]
main() {
  [Box<i32> mut] box{Box<i32>{1i32}}
  [Pointer<Box<i32>> mut] ptr{location(box)}
  assign(dereference(ptr), Box<string>{"hi"utf8})
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
  SUBCASE("indexed array target") {
    const std::string source = boxDef + R"(
[return<int>]
main() {
  [array<Box<i32>> mut] items{array<Box<i32>>(Box<i32>{1i32})}
  assign(at(items, 0i32), Box<string>{"hi"utf8})
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
}

TEST_CASE("assign rejects scalar and non-scalar mixes across target shapes") {
  const std::string itemDef = R"(
[struct]
Item() {
  [i32 mut] count{1i32}
}
)";
  SUBCASE("struct assigned scalar") {
    const std::string source = itemDef + R"(
[return<int>]
main() {
  [Item mut] item{Item{}}
  assign(item, 42i32)
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
  SUBCASE("scalar assigned string") {
    const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  assign(value, "hi"utf8)
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch: expected i32, got string") != std::string::npos);
  }
  SUBCASE("string assigned scalar") {
    const std::string source = R"(
[return<int>]
main() {
  [string mut] text{"ok"utf8}
  assign(text, 42i32)
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch: expected string, got i32") != std::string::npos);
  }
  SUBCASE("scalar assigned struct") {
    const std::string source = itemDef + R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  assign(value, Item{})
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
  SUBCASE("field struct assigned scalar") {
    const std::string source = itemDef + R"(
[struct]
Holder() {
  [Item mut] item{Item{}}
}

[return<int>]
main() {
  [Holder mut] holder{Holder{}}
  assign(holder.item, 42i32)
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
  SUBCASE("deref struct assigned scalar") {
    const std::string source = itemDef + R"(
[return<int>]
main() {
  [Item mut] item{Item{}}
  [Pointer<Item> mut] ptr{location(item)}
  assign(dereference(ptr), 42i32)
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
}

TEST_CASE("assign rejects mismatched container element types across target shapes") {
  SUBCASE("builtin vector<f32> to vector<i32>") {
    const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  [vector<i32> mut] values{vector<i32>(1)}
  values = vector<f32>(1.0f32)
  return(0)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
  SUBCASE("stdlib Vector<f32> to Vector<i32>") {
    const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  [Vector<i32> mut] values{Vector<i32>{}}
  values = Vector<f32>{}
  return(0)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
  SUBCASE("field vector<f32> to vector<i32>") {
    const std::string source = R"(
import /std/collections/*

[struct]
Holder() {
  [vector<i32> mut] values{vector<i32>(1)}
}

[effects(heap_alloc), return<int>]
main() {
  [Holder mut] holder{Holder{}}
  holder.values = vector<f32>(1.0f32)
  return(0)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
  SUBCASE("array<f32> to array<i32>") {
    const std::string source = R"(
[return<int>]
main() {
  [array<i32> mut] values{array<i32>(1i32)}
  assign(values, array<f32>(1.0f32))
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch") != std::string::npos);
  }
}

TEST_CASE("assign rejects mismatched non-Name targets for fields dereferences and indices") {
  SUBCASE("field scalar mismatch") {
    const std::string source = R"(
[struct]
Holder() {
  [i32 mut] count{1i32}
}

[return<int>]
main() {
  [Holder mut] holder{Holder{}}
  assign(holder.count, "hi"utf8)
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch: expected i32, got string") != std::string::npos);
  }
  SUBCASE("deref scalar mismatch") {
    const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  [Pointer<i32> mut] ptr{location(value)}
  assign(dereference(ptr), "hi"utf8)
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch: expected i32, got string") != std::string::npos);
  }
  SUBCASE("indexed array scalar mismatch") {
    const std::string source = R"(
[return<int>]
main() {
  [array<i32> mut] values{array<i32>(1i32)}
  assign(at(values, 0i32), 2.5f32)
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch: expected i32, got f32") != std::string::npos);
  }
  SUBCASE("indexed vector string mismatch") {
    const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  [vector<i32> mut] values{vector<i32>(1)}
  values[0] = "hi"
  return(0)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch: expected i32, got string") != std::string::npos);
  }
  SUBCASE("soa field view element mismatch") {
    const std::string source = R"(
import /std/collections/soa/*

[struct reflect]
Particle() {
  [i32] x{1}
  [i32] y{2}
}

[effects(heap_alloc), return<int>]
main() {
  [SoaVector<Particle> mut] values{soaVectorNew<Particle>()}
  push(values, Particle(7, 8))
  values.y()[0] = "hi"
  return(0)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("assign value type mismatch: expected i32, got string") != std::string::npos);
  }
}

TEST_CASE("assign accepts matching generic structs containers and adapted literals") {
  SUBCASE("matching generic struct across Name field deref and index") {
    const std::string source = R"(
import /std/collections/*

[struct]
Box<T>() {
  [T mut] value
}

[struct]
Holder() {
  [Box<i32> mut] box{Box<i32>{1}}
}

[effects(heap_alloc), return<int>]
main() {
  [Box<i32> mut] box{Box<i32>{1}}
  box = Box<i32>{2}
  [Holder mut] holder{Holder{}}
  holder.box = Box<i32>{3}
  [Pointer<Box<i32>> mut] ptr{location(box)}
  *ptr = Box<i32>{4}
  [array<Box<i32>> mut] items{array<Box<i32>>(Box<i32>{5})}
  items[0] = Box<i32>{6}
  return(plus(box.value, items[0].value))
}
)";
    std::string error;
    CHECK_MESSAGE(validateProgram(source, "/main", error), error);
  }
  SUBCASE("matching containers and adapted literals") {
    const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  [vector<i32> mut] v1{vector<i32>(1)}
  v1 = vector<i32>(2, 3)
  [Vector<i32> mut] v2{Vector<i32>{}}
  v2 = vector<i32>(4)
  [i64 mut] a{1i64}
  a = 5
  [u8 mut] b{1u8}
  b = 5
  [f64 mut] c{1.0f64}
  c = 5
  return(convert<int>(a))
}
)";
    std::string error;
    CHECK_MESSAGE(validateProgram(source, "/main", error), error);
  }
}

TEST_CASE("assigning a vector of another element type to a vector field is a diagnostic") {
  // A vector field takes a copy of a vector place of its own element type only.
  const AssignDiagnostic found = firstAssignDiagnostic(R"(
import /std/collections/*

[struct]
Holder() {
  [vector<i32> mut] numbers{vector<i32>{}}
}

[effects(heap_alloc)]
main() {
  [Holder mut] holder{Holder{}}
  [i64] four{4}
  [vector<i64>] wide{vector<i64>{four}}
  holder.numbers = wide
  return(0)
}
)");
  CHECK(found.message.find("assign value type mismatch: expected vector<i32>, got vector<i64>") ==
        0);
  CHECK(found.line == 14);
}

TEST_CASE("an element of a read-only copy parameter of an array of structs cannot be assigned") {
  // A `copy` array parameter owns its copy but stays read-only unless it is `copy mut`.
  const AssignDiagnostic found = firstAssignDiagnostic(R"(
import /std/text/*

[struct]
Slot() {
  [i32 mut] id{1}
  [i32] weight{2}
}

[effects(heap_alloc)]
set_first([array<Slot> copy] src) {
  src[0].id = 9
  return(src[0].id)
}

[effects(heap_alloc)]
main() {
  [array<Slot> mut] a{array<Slot>{Slot{[id] 5}}}
  return(set_first(a))
}
)");
  CHECK(
      found.message.find("assign target must be a mutable binding: src[...].id (src is a read-only "
                         "parameter; take it as a [T copy mut] parameter)") == 0);
  CHECK(found.line == 12);
}

TEST_CASE("a mut array binding from an array place requires heap_alloc") {
  // The binding copies the place into a heap buffer: the allocation is declared, not inferred.
  const AssignDiagnostic found = firstAssignDiagnostic(R"(
import /std/text/*

first_copy([array<i32>] a) {
  [array<i32> mut] b{a}
  return(b[0])
}

[effects(heap_alloc)]
main() {
  [array<i32>] a{array<i32>{1, 2}}
  return(first_copy(a))
}
)");
  CHECK(found.message.find("mut array binding b copies its initializer into a heap buffer and "
                           "requires heap_alloc effect") == 0);
  CHECK(found.line == 5);
}

TEST_CASE("assigning an array place to a mut array local requires heap_alloc") {
  const AssignDiagnostic found = firstAssignDiagnostic(R"(
import /std/text/*

replace_first([array<i32>] a) {
  [array<i32> mut] b{array<i32>{7}}
  b = a
  return(b[0])
}

[effects(heap_alloc)]
main() {
  [array<i32>] a{array<i32>{1, 2}}
  return(replace_first(a))
}
)");
  CHECK(found.message.find("assign to mut array b copies the value into a heap buffer and "
                           "requires heap_alloc effect") == 0);
  CHECK(found.line == 6);
}

TEST_CASE("a mut array copy with heap_alloc declared, a literal and a move need no more") {
  std::string error;
  primec::SemanticDiagnosticInfo info;
  CHECK(validateProgramCollectingDiagnostics(R"(
import /std/text/*

[effects(heap_alloc)]
first_copy([array<i32>] a) {
  [array<i32> mut] b{a}
  b = a
  return(b[0])
}

[effects(none)]
from_literal() {
  [array<i32> mut] b{array<i32>{7}}
  [array<i32> mut] c{move(b)}
  c = array<i32>{8}
  return(c[0])
}

[effects(heap_alloc)]
main() {
  [array<i32>] a{array<i32>{1, 2}}
  return(first_copy(a) + from_literal())
}
)",
                                             "/main",
                                             error,
                                             info));
  CHECK(error.empty());
}

TEST_CASE("a mut vector binding or assign from a vector place requires heap_alloc") {
  // The local copies the place into a buffer of its own: the allocation is declared, not inferred.
  const AssignDiagnostic binding = firstAssignDiagnostic(R"(
import /std/collections/*

first_copy([vector<i32>] a) {
  [vector<i32> mut] b{a}
  return(b[0])
}

[effects(heap_alloc)]
main() {
  [vector<i32>] a{vector<i32>{1, 2}}
  return(first_copy(a))
}
)");
  CHECK(binding.message.find("mut vector binding b copies its initializer into a heap buffer and "
                             "requires heap_alloc effect") == 0);
  CHECK(binding.line == 5);
  // `move(a)` takes the vector over and allocates nothing; `b = src` copies the place `src`.
  const AssignDiagnostic assigned = firstAssignDiagnostic(R"(
import /std/collections/*

replace_first([vector<i32> move] a, [vector<i32> move] src) {
  [vector<i32> mut] b{move(a)}
  b = src
  return(b[0])
}

[effects(heap_alloc)]
main() {
  [vector<i32> mut] m{vector<i32>{3}}
  [vector<i32> mut] n{vector<i32>{4}}
  return(replace_first(move(m), move(n)))
}
)");
  CHECK(assigned.message.find("assign to mut vector b copies the value into a heap buffer and "
                              "requires heap_alloc effect") == 0);
  CHECK(assigned.line == 6);
}

TEST_CASE("a definition with a copy vector or array parameter requires heap_alloc") {
  // The parameter copies its argument on entry, whatever the call passes.
  const AssignDiagnostic vectorParameter = firstAssignDiagnostic(R"(
import /std/collections/*

first([vector<i32> copy] v) {
  return(v[0])
}

[effects(heap_alloc)]
main() {
  [vector<i32>] a{vector<i32>{1, 2}}
  return(first(a))
}
)");
  CHECK(vectorParameter.message.find("copy parameter v copies its argument into a heap buffer and "
                                     "requires heap_alloc effect") == 0);
  CHECK(vectorParameter.line == 4);
  const AssignDiagnostic arrayParameter = firstAssignDiagnostic(R"(
import /std/text/*

first([array<i32> copy] values) {
  return(values[0])
}

[effects(heap_alloc)]
main() {
  [array<i32>] a{array<i32>{1, 2}}
  return(first(a))
}
)");
  CHECK(arrayParameter.message.find("copy parameter values copies its argument into a heap buffer "
                                    "and requires heap_alloc effect") == 0);
  CHECK(arrayParameter.line == 4);
  // A generic definition that spells the collection type copies one whatever `T` is.
  const AssignDiagnostic genericParameter = firstAssignDiagnostic(R"(
import /std/collections/*

first<T>([vector<T> copy] v) {
  return(v[0])
}

[effects(heap_alloc)]
main() {
  [vector<i32>] a{vector<i32>{1, 2}}
  return(first<i32>(a))
}
)");
  CHECK(genericParameter.message.find("copy parameter v copies its argument into a heap buffer and "
                                      "requires heap_alloc effect") == 0);
  CHECK(genericParameter.line == 4);
}

TEST_CASE("vector copies with heap_alloc declared and vector views need no more") {
  std::string error;
  primec::SemanticDiagnosticInfo info;
  CHECK(validateProgramCollectingDiagnostics(R"(
import /std/collections/*

[effects(heap_alloc)]
copies([vector<i32>] a, [vector<i32> copy] b) {
  [vector<i32> mut] c{a}
  c = b
  return(c[0])
}

[effects(none)]
views([vector<i32>] a, [vector<i32> mut] b) {
  [vector<i32>] view{a}
  b[0] = view[0]
  return(b[0])
}

// What copying a `T` allocates depends on `T`: a generic `[T copy]` parameter needs no effect.
[effects(none)]
own_copy<T>([T copy] value) {
  return(value)
}

[effects(heap_alloc)]
main() {
  [vector<i32>] a{vector<i32>{1, 2}}
  [vector<i32> mut] m{vector<i32>{3}}
  [vector<i32>] c{own_copy<vector<i32>>(a)}
  return(copies(a, a) + views(a, m) + c[0])
}
)",
                                             "/main",
                                             error,
                                             info));
  CHECK(error.empty());
}

// A `soa<T>` field takes only a soa of its own element type.
TEST_CASE("a soa field rejects a soa of another element type") {
  std::string error;
  CHECK_FALSE(validateProgram(R"(
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0}
}

[reflect struct]
Other() {
  [i32] y{0}
}

[struct]
Cloud() {
  [soa<Particle> mut] items{soa<Particle>{}}
}

[effects(heap_alloc)]
main() {
  [soa<Other> mut] others{soa<Other>{}}
  [Cloud] cloud{Cloud{others}}
  return(count(cloud.items))
}
)",
                              "/main",
                              error));
  CHECK(error.find("argument type mismatch for /Cloud parameter items: expected soa<Particle> got "
                   "soa<Other>") != std::string::npos);
}

namespace {

// Two soa element types; `$INIT$` is the initializer of a `[B] b` binding.
std::string twoSoaElementTypesProgram(const std::string &initializer) {
  std::string source = R"(
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
A() {
  [i32] x{0}
}

[reflect struct]
B() {
  [i32] y{0}
}

[effects(heap_alloc)]
main() {
  [soa<A> mut] as{soa<A>{}}
  as.push(A{1})
  [soa<B> mut] bs{soa<B>{}}
  bs.push(B{2})
  [A] a{as.get(0)}
  [Reference<A>] ra{as.ref(0)}
  [B] b{$INIT$}
  [Reference<B>] rb{ref(bs, 0)}
  return(a.x + ra.x + b.y + rb.y + count(as) + bs.count())
}
)";
  source.replace(source.find("$INIT$"), 6, initializer);
  return source;
}

} // namespace

// `get` of a soa takes the specialization of its own element type, also after a soa of another type was read.
TEST_CASE("soa helpers of a second element type validate") {
  for (const std::string initializer : {"bs.get(0)", "get(bs, 0)"}) {
    CAPTURE(initializer);
    std::string error;
    CHECK(validateProgram(twoSoaElementTypesProgram(initializer), "/main", error));
    CHECK(error.empty());
  }
}

TEST_CASE("get of a soa of another element type is rejected") {
  std::string error;
  CHECK_FALSE(validateProgram(twoSoaElementTypesProgram("as.get(0)"), "/main", error));
  CHECK(error.find("binding initializer type mismatch") != std::string::npos);
}

namespace {

// A definition with no declared result type returning the vector field of a `Box`; `$MORE$` is more of its body.
std::string inferredFieldReturnProgram(const std::string &more) {
  std::string source = R"(
import /std/collections/*

[struct]
Box() {
  [vector<i32> mut] items{vector<i32>{1, 2}}
}

[effects(heap_alloc)]
field_items([Box] b, [bool] whole) {
  if(whole) {
    return(b.items)
  }
  $MORE$
}

[effects(heap_alloc)]
main() {
  [Box] b{Box{}}
  return(field_items(b, true)[1])
}
)";
  source.replace(source.find("$MORE$"), 6, more);
  return source;
}

} // namespace

// The inferred result of a returned vector field is the field's `vector<T>`, as for a vector local.
TEST_CASE("an inferred result can return a vector field") {
  std::string error;
  CHECK(validateProgram(inferredFieldReturnProgram("return(vector<i32>{3})"), "/main", error));
  CHECK(error.empty());
}

TEST_CASE("an inferred vector field result rejects a scalar return") {
  std::string error;
  CHECK_FALSE(validateProgram(inferredFieldReturnProgram("return(3)"), "/main", error));
  CHECK(error.find("conflicting return types on /field_items") != std::string::npos);
}

// A vector assigned to a vector field through a `Reference` has the field's element type.
TEST_CASE("a vector field assigned through a Reference rejects another element type") {
  std::string error;
  CHECK_FALSE(validateProgram(R"(
import /std/text/*
import /std/collections/*

[struct]
Entry() {
  [String mut] item{String{}}
}

[struct]
Holder() {
  [vector<Entry> mut] log{vector<Entry>{}}
}

[effects(heap_alloc)]
shrink([Reference<Holder> mut] holder) {
  [vector<i32> mut] shorter{vector<i32>{1}}
  holder.log = shorter
}

[effects(heap_alloc)]
main() {
  [Holder mut] holder{Holder{}}
  shrink(location(holder))
  return(holder.log.count())
}
)",
                              "/main",
                              error));
  CHECK(error.find("assign value type mismatch: expected vector<Entry>, got vector<i32>") !=
        std::string::npos);
}

// `push`, `get` and assignment on a `soa<T>` field validate as on a soa local.
TEST_CASE("push, get and assignment on a soa field validate") {
  std::string error;
  CHECK(validateProgram(R"(
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0}
}

[struct]
Cloud() {
  [soa<Particle> mut] items{soa<Particle>{}}
}

[effects(heap_alloc)]
main() {
  [Cloud mut] cloud{Cloud{}}
  cloud.items.push(Particle{4})
  [Particle] first{cloud.items.get(0)}
  cloud.items = soa<Particle>{}
  return(first.x + count(cloud.items))
}
)",
                        "/main",
                        error));
  CHECK(error.empty());
}

// A soa field takes only elements, and soa values, of its own element type.
TEST_CASE("push and assignment on a soa field reject another element type") {
  const std::string prelude = R"(
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0}
}

[reflect struct]
Other() {
  [i32] y{0}
}

[struct]
Cloud() {
  [soa<Particle> mut] items{soa<Particle>{}}
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(prelude + R"(
[effects(heap_alloc)]
main() {
  [Cloud mut] cloud{Cloud{}}
  cloud.items.push(Other{4})
  return(count(cloud.items))
}
)",
                              "/main",
                              error));
  CHECK(error.find("argument type mismatch") != std::string::npos);
  CHECK(error.find("expected /Particle got /Other") != std::string::npos);
  error.clear();
  CHECK_FALSE(validateProgram(prelude + R"(
[effects(heap_alloc)]
main() {
  [Cloud mut] cloud{Cloud{}}
  cloud.items = soa<Other>{}
  return(count(cloud.items))
}
)",
                              "/main",
                              error));
  CHECK(error.find("assign value type mismatch") != std::string::npos);
}

// Assignment to a `soa<T>` local validates as an assignment, not as a soa helper named assign.
TEST_CASE("assignment to a soa local validates") {
  std::string error;
  CHECK(validateProgram(R"(
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0}
}

[effects(heap_alloc)]
main() {
  [soa<Particle> mut] items{soa<Particle>{}}
  [soa<Particle> mut] other{soa<Particle>{}}
  other.push(Particle{4})
  items = other
  items = soa<Particle>{}
  return(count(items))
}
)",
                        "/main",
                        error));
  CHECK(error.empty());
}

// A soa local takes only soa values of its own element type.
TEST_CASE("assignment to a soa local rejects another element type") {
  std::string error;
  CHECK_FALSE(validateProgram(R"(
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0}
}

[reflect struct]
Other() {
  [i32] y{0}
}

[effects(heap_alloc)]
main() {
  [soa<Particle> mut] items{soa<Particle>{}}
  items = soa<Other>{}
  return(count(items))
}
)",
                              "/main",
                              error));
  CHECK(error.find("assign value type mismatch") != std::string::npos);
}

TEST_SUITE_END();
