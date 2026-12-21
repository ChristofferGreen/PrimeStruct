#include "third_party/doctest.h"

#include "test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.proof_constructs");

// Proof constructs (docs/spec/host-and-core-library.md, "Proof constructs"): semantics records them as proof
// annotations, publishes the annotations in the semantic product and erases the constructs from the AST.

namespace {

const char *Source = R"(
[return<i32> pure prove(bounded(4i32))]
sum_to([i32] n, [ghost i32] limit) {
  [i32 mut] total{0i32}
  [i32 mut] i{0i32}
  [ghost i32 mut] steps{0i32}
  while(less_than(i, n)) [invariant(less_equal(0i32, i), less_equal(i, n)) decreases(minus(n, i))] {
    assign(total, plus(total, i))
    assign(i, plus(i, 1i32))
    increment(steps)
  }
  assert(equal(steps, n))
  assume("the caller passes a limit"utf8, greater_equal(limit, n))
  return(total)
}

[return<int>]
main() {
  [ghost i32] bound{9i32}
  return(sum_to(5i32, bound))
}
)";

struct Validated {
  primec::Program program;
  primec::SemanticProgram product;
  std::string error;
  bool ok = false;
};

Validated validate(const std::string &source) {
  Validated result;
  result.program = parseProgram(source);
  const std::vector<std::string> defaults = {"io_out", "io_err"};
  primec::Semantics semantics;
  result.ok = semantics.validate(result.program, "/main", result.error, defaults, defaults, {}, nullptr, false, &result.product);
  return result;
}

size_t countKind(const std::vector<primec::ProofAnnotation> &annotations, const std::string &kind) {
  size_t count = 0;
  for (const primec::ProofAnnotation &annotation : annotations) {
    count += annotation.kind == kind ? 1 : 0;
  }
  return count;
}

const primec::Definition *findDefinition(const primec::Program &program, const std::string &path) {
  for (const primec::Definition &def : program.definitions) {
    if (def.fullPath == path) {
      return &def;
    }
  }
  return nullptr;
}

bool mentionsGhost(const primec::Expr &expr) {
  for (const primec::Transform &transform : expr.transforms()) {
    if (transform.name == "ghost" || transform.name == "invariant" || transform.name == "decreases") {
      return true;
    }
  }
  if (expr.isCall() && (expr.name() == "assert" || expr.name() == "assume")) {
    return true;
  }
  for (const primec::Expr &arg : expr.args()) {
    if (mentionsGhost(arg)) {
      return true;
    }
  }
  for (const primec::Expr &arg : expr.bodyArguments()) {
    if (mentionsGhost(arg)) {
      return true;
    }
  }
  return false;
}

void checkRejected(const std::string &source, const std::string &fragment) {
  const Validated result = validate(source);
  CHECK_FALSE(result.ok);
  CHECK_MESSAGE(result.error.find(fragment) != std::string::npos, result.error);
}

} // namespace

TEST_CASE("proof constructs are recorded as proof annotations") {
  const Validated result = validate(Source);
  REQUIRE_MESSAGE(result.ok, result.error);
  const auto &annotations = result.program.proofAnnotations;
  CHECK(countKind(annotations, "prove") == 1);
  CHECK(countKind(annotations, "bounded") == 1);
  CHECK(countKind(annotations, "invariant") == 2);
  CHECK(countKind(annotations, "decreases") == 1);
  CHECK(countKind(annotations, "assert") == 1);
  CHECK(countKind(annotations, "assume") == 1);
  CHECK(countKind(annotations, "ghost") == 3);
  for (const primec::ProofAnnotation &annotation : annotations) {
    if (annotation.kind == "bounded") {
      CHECK(annotation.text == "4");
    }
    if (annotation.kind == "assume") {
      CHECK(annotation.reason == "the caller passes a limit");
      CHECK(annotation.text == "greater_equal(limit, n)");
      CHECK(annotation.definitionPath == "/sum_to");
    }
    if (annotation.kind == "decreases") {
      CHECK(annotation.text == "minus(n, i)");
    }
  }
}

TEST_CASE("proof annotations are published in the semantic product") {
  const Validated result = validate(Source);
  REQUIRE_MESSAGE(result.ok, result.error);
  CHECK(result.product.proofAnnotations.size() == result.program.proofAnnotations.size());
  REQUIRE_FALSE(result.product.proofAnnotations.empty());
  CHECK(result.product.proofAnnotations.front().kind == "prove");
  CHECK(result.product.proofAnnotations.front().definitionPath == "/sum_to");
  const std::string dump = primec::formatSemanticProgram(result.product);
  CHECK(dump.find("proof_annotations[0]: kind=\"prove\" definition_path=\"/sum_to\"") != std::string::npos);
  CHECK(dump.find("reason=\"the caller passes a limit\"") != std::string::npos);
  CHECK(primec::semanticProgramFactFamilyIsSemanticProductOwned("proofAnnotations"));
}

TEST_CASE("a program without proof constructs publishes no proof annotations") {
  const Validated result = validate("[return<int>]\nmain() { return(0i32) }\n");
  REQUIRE_MESSAGE(result.ok, result.error);
  CHECK(result.program.proofAnnotations.empty());
  CHECK(result.product.proofAnnotations.empty());
  CHECK(primec::formatSemanticProgram(result.product).find("proof_annotations") == std::string::npos);
}

TEST_CASE("proof constructs are erased from the validated AST") {
  const Validated result = validate(Source);
  REQUIRE_MESSAGE(result.ok, result.error);
  const primec::Definition *sumTo = findDefinition(result.program, "/sum_to");
  REQUIRE(sumTo != nullptr);
  CHECK(sumTo->parameters.size() == 1);
  for (const primec::Expr &statement : sumTo->statements) {
    CHECK_FALSE(mentionsGhost(statement));
  }
  // total, i, the loop and the return: the ghost local, the assert and the assume are gone.
  CHECK(sumTo->statements.size() == 4);
  const primec::Definition *entry = findDefinition(result.program, "/main");
  REQUIRE(entry != nullptr);
  for (const primec::Expr &statement : entry->statements) {
    CHECK_FALSE(mentionsGhost(statement));
  }
  CHECK(entry->statements.size() == 1);
  REQUIRE(entry->statements[0].args().size() == 1);
  REQUIRE(entry->statements[0].args()[0].args().size() == 1);
  // The call keeps the one run-time argument.
  CHECK(entry->statements[0].args()[0].name() == "sum_to");
}

TEST_CASE("a namespace with prove gives its functions prove and pure") {
  const Validated result = validate(R"(
[namespace pure prove]
math {
  [return<int>]
  twice([i32] x) { return(plus(x, x)) }
}
[return<int>]
main() { return(/math/twice(2i32)) }
)");
  REQUIRE_MESSAGE(result.ok, result.error);
  const primec::Definition *twice = findDefinition(result.program, "/math/twice");
  REQUIRE(twice != nullptr);
  bool pure = false;
  bool prove = false;
  for (const primec::Transform &transform : twice->transforms) {
    pure = pure || transform.name == "pure";
    prove = prove || transform.name == "prove";
  }
  CHECK(pure);
  CHECK(prove);
  CHECK(countKind(result.program.proofAnnotations, "prove") == 1);
  const primec::Definition *space = findDefinition(result.program, "/math");
  REQUIRE(space != nullptr);
  for (const primec::Transform &transform : space->transforms) {
    CHECK(transform.name != "prove");
    CHECK(transform.name != "pure");
  }
}

TEST_CASE("prove needs pure") {
  checkRejected("[return<int> prove]\nmain() { return(0i32) }\n", "prove requires a pure definition: add [pure] to /main");
}

TEST_CASE("prove accepts bounded with a positive integer only") {
  checkRejected("[return<int> pure prove(bounded(0i32))]\nmain() { return(0i32) }\n", "prove accepts no arguments or bounded(N)");
  checkRejected("[return<int> pure prove(bounded(n))]\nmain() { return(0i32) }\n", "prove accepts no arguments or bounded(N)");
  checkRejected("[return<int> pure prove(unbounded)]\nmain() { return(0i32) }\n", "prove accepts no arguments or bounded(N)");
  checkRejected("[return<int> pure prove prove]\nmain() { return(0i32) }\n", "duplicate prove transform on /main");
}

TEST_CASE("assume without a reason is rejected") {
  checkRejected("[return<int>]\nmain() {\n  assume(true)\n  return(0i32)\n}\n", "assume takes a reason and a predicate");
  checkRejected("[return<int>]\nmain() {\n  assume(\"\"utf8, true)\n  return(0i32)\n}\n", "assume requires a non-empty reason string");
}

TEST_CASE("a ghost value in a run-time expression is rejected") {
  checkRejected("[return<int>]\nmain() {\n  [ghost i32] g{3i32}\n  return(g)\n}\n", "ghost value g is used in a run-time expression");
  checkRejected("[return<int>]\nf([i32] a, [ghost i32] g) {\n  return(plus(a, g))\n}\n[return<int>]\nmain() { return(f(1i32, 2i32)) }\n",
                "ghost value g is used in a run-time expression");
}

TEST_CASE("a non-pure prove function is rejected through its pure check") {
  checkRejected("[return<int> pure prove effects(io_out)]\nmain() { return(0i32) }\n", "pure conflicts with effects(io_out)");
}

TEST_CASE("a loop without invariant or decreases keeps its other transforms") {
  const char *source = R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  [shared_scope]
  for([i32 mut] i{0i32} [bool] keep{less_than(i, 3i32)} assign(i, plus(i, 1i32))) {
    assign(total, plus(total, 1i32))
  }
  return(total)
}
)";
  const Validated result = validate(source);
  CHECK_MESSAGE(result.ok, result.error);
}
