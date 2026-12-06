#include "third_party/doctest.h"

#include "../test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.bindings.struct_defaults");

TEST_CASE("struct binding omits initializer when effect-free") {
  const std::string source = R"(
[struct]
Thing() {
  [i32] value{1i32}
}

[return<int>]
main() {
  [Thing] value
  return(1i32)
}
)";
  auto program = parseProgram(source);
  primec::Semantics semantics;
  std::string error;
  const std::vector<std::string> defaults = {"io_out", "io_err"};
  REQUIRE(semantics.validate(program, "/main", error, defaults, defaults));
  CHECK(error.empty());

  const primec::Definition *mainDef = nullptr;
  for (const auto &def : program.definitions) {
    if (def.fullPath == "/main") {
      mainDef = &def;
      break;
    }
  }
  REQUIRE(mainDef != nullptr);
  REQUIRE_FALSE(mainDef->statements.empty());
  const primec::Expr &valueBinding = mainDef->statements.front();
  REQUIRE(valueBinding.isBinding);
  CHECK(valueBinding.name() == "value");
  REQUIRE(valueBinding.args().size() == 1);
  const primec::Expr &initializer = valueBinding.args().front();
  REQUIRE(initializer.kind() == primec::Expr::Kind::Call);
  CHECK(initializer.isBraceConstructor);
  CHECK(initializer.name() == "/Thing");
}

TEST_CASE("omitted initializer rejects non-struct binding") {
  const std::string source = R"(
[return<int>]
main() {
  [i32] value
  return(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("omitted initializer requires struct type") != std::string::npos);
}

TEST_CASE("struct field omits initializer for a non-vector/soa templated type") {
  // TODO-4610 fix: a struct field with a templated type (e.g. Pointer<T>)
  // and no initializer is a required constructor argument, exactly like a
  // bare non-templated field - the omitted-initializer sugar-expansion pass
  // (which only knows how to synthesize an empty-collection default for
  // vector/soa) must leave it alone rather than reject it, since it is never
  // going to be sugar-expanded in the first place.
  const std::string source = R"(
[struct]
Holder {
  [Pointer<i32>] value
}

[return<int>]
makeHolder([Pointer<i32>] p) {
  [Holder] holder{Holder{p}}
  return(dereference(holder.value))
}

[return<int>]
main() {
  [i32 mut] target{42i32}
  return(makeHolder(location(target)))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("non-struct binding still rejects an omitted templated initializer") {
  // Regression guard: the TODO-4610 fix only relaxes the check for struct
  // field declarations - an ordinary local binding with a templated,
  // non-vector/soa type and no initializer at all must still be rejected,
  // since there is no later constructor call to supply its value.
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] target{42i32}
  [Pointer<i32>] value
  return(dereference(value))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("omitted initializer requires") != std::string::npos);
}

TEST_CASE("omitted initializer rejects effectful Create") {
  const std::string source = R"(
[struct]
Thing() {
  [i32] value{1i32}
}

[effects(io_out) return<void>]
/Thing/Create() {
  print_line("hi"utf8)
}

[return<int>]
main() {
  [Thing] value
  return(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("effect-free zero-arg constructor") != std::string::npos);
}

TEST_CASE("omitted initializer accepts builtin array field initializer") {
  const std::string source = R"(
[struct]
Thing() {
  [array<i32>] values{array<i32>(1i32, 2i32)}
}

[return<int>]
main() {
  [Thing] value
  return(1i32)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("omitted initializer rejects effectful user-defined array field initializer") {
  const std::string source = R"(
[effects(io_out), return<i32>]
array<T>([T] value) {
  print_line("side effect"utf8)
  return(1i32)
}

[struct]
Thing() {
  [i32] value{array<i32>(7i32)}
}

[return<int>]
main() {
  [Thing] value
  return(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("effect-free zero-arg constructor") != std::string::npos);
}

TEST_CASE("omitted initializer accepts effect-free Create") {
  const std::string source = R"(
[struct]
Thing() {
  [i32] value{1i32}
}

[mut return<void>]
/Thing/Create() {
  assign(this, this)
}

[return<int>]
main() {
  [Thing] value
  return(1i32)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("omitted initializer rejects effect-free Create with vector alias call helper fallback") {
  const std::string source = R"(
[public return<i32>]
/std/collections/vector/count([array<i32>] values, [bool] marker) {
  return(11i32)
}

[struct]
Thing() {
  [i32] value
}

[mut return<void>]
/Thing/Create() {
  [array<i32>] items{array<i32>(1i32, 2i32)}
  assign(this.value, /vector/count(items, true))
}

[return<int>]
main() {
  [Thing] value
  return(value.value)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK((error.find("argument count mismatch for builtin count") != std::string::npos ||
         error.find("unknown call target: /vector/count") != std::string::npos ||
         error.find("unknown call target: /std/collections/vector/count") != std::string::npos));
}

TEST_CASE("omitted initializer rejects effect-free Create with vector alias method helper fallback") {
  const std::string source = R"(
[public return<i32>]
/std/collections/vector/count([array<i32>] values, [bool] marker) {
  return(13i32)
}

[struct]
Thing() {
  [i32] value
}

[mut return<void>]
/Thing/Create() {
  [array<i32>] items{array<i32>(1i32, 2i32)}
  assign(this.value, items./vector/count(true))
}

[return<int>]
main() {
  [Thing] value
  return(value.value)
}
  )";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK((error.find("unknown method: /vector/count") != std::string::npos ||
         error.find("unknown method: /array/count") != std::string::npos ||
         error.find("unknown method: /std/collections/vector/count") != std::string::npos ||
         error.find("unknown call target: /vector/count") != std::string::npos ||
         error.find("unknown call target: /std/collections/vector/count") != std::string::npos));
}

TEST_CASE("omitted initializer rejects effect-free Create with canonical slash-path vector method helper") {
  const std::string source = R"(
[public return<i32>]
/std/collections/vector/count([array<i32>] values, [bool] marker) {
  return(15i32)
}

[struct]
Thing() {
  [i32] value
}

[mut return<void>]
/Thing/Create() {
  [array<i32>] items{array<i32>(1i32, 2i32)}
  assign(this.value, items./std/collections/vector/count(true))
}

[return<int>]
main() {
  [Thing] value
  return(value.value)
}
  )";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("argument count mismatch for builtin count") != std::string::npos);
}

TEST_CASE("omitted initializer keeps explicit-template vector alias call diagnostics in Create") {
  const std::string source = R"(
[effects(io_out), return<i32>]
/vector/count([array<i32>] values, [bool] marker) {
  print_line("alias"utf8)
  return(9i32)
}

[public return<i32>]
/std/collections/vector/count<T>([array<T>] values, [bool] marker) {
  return(17i32)
}

[struct]
Thing() {
  [i32] value
}

[mut return<void>]
/Thing/Create() {
  [array<i32>] items{array<i32>(1i32, 2i32)}
  assign(this.value, /vector/count<i32>(items, true))
}

[return<int>]
main() {
  [Thing] value
  return(value.value)
}
  )";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("template arguments are only supported on templated definitions: /vector/count") !=
        std::string::npos);
}

TEST_CASE("omitted initializer rejects Create when extra-arg vector alias method fallback makes constructor effectful") {
  const std::string source = R"(
[effects(io_out), return<i32>]
/vector/count([array<i32>] values, [bool] marker) {
  print_line("alias"utf8)
  return(9i32)
}

[public return<i32>]
/std/collections/vector/count<T>([array<T>] values, [bool] marker) {
  return(19i32)
}

[struct]
Thing() {
  [i32] value
}

[mut return<void>]
/Thing/Create() {
  [array<i32>] items{array<i32>(1i32, 2i32)}
  assign(this.value, items./vector/count<i32>(true))
}

[return<int>]
main() {
  [Thing] value
  return(value.value)
}
  )";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("omitted initializer requires effect-free zero-arg constructor: /Thing") !=
        std::string::npos);
}

TEST_CASE("omitted initializer accepts effect-free Create with bare array count method") {
  const std::string source = R"(
[return<i32>]
/array/count([array<i32>] values) {
  return(23i32)
}

[struct]
Thing() {
  [i32] value
}

[mut return<void>]
/Thing/Create() {
  [array<i32>] items{array<i32>(1i32, 2i32)}
  assign(this.value, items.count())
}

[return<int>]
main() {
  [Thing] value
  return(value.value)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("explicit-template vector alias fallback keeps mismatch diagnostics in Create") {
  const std::string source = R"(
[return<i32>]
/vector/count([array<i32>] values, [bool] marker) {
  return(7i32)
}

[public return<i32>]
/std/collections/vector/count<T>([array<T>] values, [i32] marker) {
  return(marker)
}

[struct]
Thing() {
  [i32] value
}

[mut return<void>]
/Thing/Create() {
  [array<i32>] items{array<i32>(1i32, 2i32)}
  assign(this.value, /vector/count<i32>(items, true))
}

[return<int>]
main() {
  [Thing] value
  return(value.value)
}
  )";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("template arguments are only supported on templated definitions: /vector/count") !=
        std::string::npos);
  CHECK(error.find("effect-free zero-arg constructor") == std::string::npos);
}

TEST_CASE("vector alias method fallback keeps canonical mismatch diagnostics in Create") {
  const std::string source = R"(
[public return<i32>]
/std/collections/vector/count([array<i32>] values, [i32] marker) {
  return(marker)
}

[struct]
Thing() {
  [i32] value
}

[mut return<void>]
/Thing/Create() {
  [array<i32>] items{array<i32>(1i32, 2i32)}
  assign(this.value, items./vector/count(true))
}

[return<int>]
main() {
  [Thing] value
  return(value.value)
}
  )";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_FALSE(error.empty());
}

TEST_CASE("a brace constructor in a field initializer needs every entry a local's needs") {
  // docs/spec/literals-and-composite-construction.md, Defaults & validation: `x` has no initializer, so `P{}`
  // lacks an entry, as a field's default as much as a local's initializer.
  const std::string source = R"([struct]
P() {
  [i32] x
  [i32] y{2i32}
}

[struct]
Bag() {
  [P] p{P{}}
}

[return<int>]
main() {
  [Bag] bag{Bag{}}
  return(bag.p.x)
}
)";
  primec::SemanticDiagnosticInfo diagnosticInfo;
  std::string error;
  CHECK_FALSE(validateProgramReportingDiagnostic(source, "/main", error, diagnosticInfo));
  CHECK_MESSAGE(error.find("argument count mismatch for /P") != std::string::npos, error);
  REQUIRE(diagnosticInfo.hasPrimarySpan);
  CHECK(diagnosticInfo.primarySpan.line == 9);
  CHECK(diagnosticInfo.primarySpan.column == 9);
}

TEST_CASE(
    "a brace constructor in a field initializer cannot fill a private field of another module") {
  // The entries of `Vector<i32>{1i32}` are the storage fields, which are private to the collections module: as a
  // field's default it would build a vector that claims an element it does not have.
  const std::string source = R"(import /std/collections/*

[struct]
Bag() {
  [Vector<i32>] values{Vector<i32>{1i32}}
}

[effects(heap_alloc), return<int>]
main() {
  [Bag] bag{Bag{}}
  return(0i32)
}
)";
  primec::SemanticDiagnosticInfo diagnosticInfo;
  std::string error;
  CHECK_FALSE(validateProgramReportingDiagnostic(source, "/main", error, diagnosticInfo));
  CHECK_MESSAGE(
      error.find("private field is not accessible: /std/collections/vector/Vector/fieldCount") !=
          std::string::npos,
      error);
  REQUIRE(diagnosticInfo.hasPrimarySpan);
  CHECK(diagnosticInfo.primarySpan.line == 5);
  CHECK(diagnosticInfo.primarySpan.column == 24);
}

TEST_CASE("a complete brace constructor is a field's initializer") {
  const std::string source = R"(import /std/collections/*

[struct]
P() {
  [i32] x
  [i32] y{2i32}
}

[struct]
Pair() {
  [P] first
  [P] second{P{4i32}}
}

[struct]
Bag() {
  [P] positional{P{1i32}}
  [P] labeled{P{[x] 3i32, [y] 5i32}}
  [Pair] nested{Pair{P{6i32}}}
  [Vector<i32> mut] values{Vector<i32>{}}
}

[effects(heap_alloc), return<int>]
main() {
  [Bag mut] bag{Bag{}}
  bag.values.push(1i32)
  return(bag.positional.x + bag.labeled.y + bag.nested.first.x + bag.nested.second.x)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
  CHECK(error.empty());
}

TEST_CASE("a call in a field initializer is validated as a local's initializer is") {
  const auto checkRejected = [](const std::string &field, const std::string &expected) {
    const std::string source =
        "[return<i32>]\nthree([i32] a) {\n  return(3i32)\n}\n\n[return<bool>]\nyes() {\n"
        "  return(true)\n}\n\n[struct]\nBag() {\n  " +
        field +
        "\n}\n\n[effects(io_out), return<int>]\nmain() {\n  [Bag] bag{Bag{}}\n"
        "  print_line(bag.r)\n  return(0i32)\n}\n";
    primec::SemanticDiagnosticInfo diagnosticInfo;
    std::string error;
    CHECK_FALSE(validateProgramReportingDiagnostic(source, "/main", error, diagnosticInfo));
    CHECK_MESSAGE(error.find(expected) != std::string::npos, error);
    REQUIRE(diagnosticInfo.hasPrimarySpan);
    CHECK(diagnosticInfo.primarySpan.line == 13);
  };
  checkRejected("[i32] r{three()}", "argument count mismatch for /three");
  checkRejected("[i32] r{nosuch(1i32)}", "unknown call target: nosuch");
  checkRejected("[i32] r{yes()}", "binding initializer type mismatch");
}

TEST_CASE("a call is a field's initializer when its arguments and type fit the field") {
  const std::string source = R"([return<i32>]
three([i32] a) {
  return(plus(a, 3i32))
}

[return<f64>]
half() {
  return(0.5f64)
}

[struct]
Bag() {
  [i32] r{three(4i32)}
  [f64] h{half()}
  [bool] flag{not(false)}
}

[effects(io_out), return<int>]
main() {
  [Bag] bag{Bag{}}
  print_line(bag.r)
  return(0i32)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

#include "test_semantics_bindings_struct_defaults_maps.h"
