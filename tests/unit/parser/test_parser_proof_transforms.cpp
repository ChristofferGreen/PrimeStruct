#include "test_parser_basic_helpers.h"

TEST_SUITE_BEGIN("primestruct.parser.proof_transforms");

// Proof constructs (docs/spec/host-and-core-library.md, "Proof constructs"): the parser keeps `[invariant(...)]` and
// `[decreases(...)]` between a loop header and its body as transforms of the loop call.

namespace {

const primec::Expr *findLoop(const primec::Definition &def, const std::string &name) {
  for (const primec::Expr &statement : def.statements) {
    if (statement.isCall() && statement.name() == name) {
      return &statement;
    }
  }
  return nullptr;
}

std::vector<std::string> transformNames(const primec::Expr &expr) {
  std::vector<std::string> names;
  for (const primec::Transform &transform : expr.transforms()) {
    names.push_back(transform.name);
  }
  return names;
}

} // namespace

TEST_CASE("a while header may carry invariant and decreases before its body") {
  const auto program = parseProgram(R"(
[return<int>]
main() {
  [i32 mut] i{0i32}
  while(less_than(i, 3i32)) [invariant(less_equal(0i32, i), less_equal(i, 3i32)) decreases(minus(3i32, i))] {
    assign(i, plus(i, 1i32))
  }
  return(i)
}
)");
  REQUIRE(program.definitions.size() == 1);
  const primec::Expr *loop = findLoop(program.definitions[0], "while");
  REQUIRE(loop != nullptr);
  CHECK(transformNames(*loop) == std::vector<std::string>{"invariant", "decreases"});
  REQUIRE(loop->transforms().size() == 2);
  CHECK(loop->transforms()[0].arguments.size() == 2);
  CHECK(loop->transforms()[1].arguments.size() == 1);
  REQUIRE(loop->args().size() == 2);
  CHECK(loop->args().back().name() == "do");
  CHECK(loop->args().back().bodyArguments().size() == 1);
}

TEST_CASE("a for header may carry invariant and decreases before its body") {
  const auto program = parseProgram(R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  for([i32 mut] i{0i32}; less_than(i, 3i32); increment(i)) [invariant(greater_equal(total, 0i32)) decreases(minus(3i32, i))] {
    assign(total, plus(total, i))
  }
  return(total)
}
)");
  const primec::Expr *loop = findLoop(program.definitions[0], "for");
  REQUIRE(loop != nullptr);
  CHECK(transformNames(*loop) == std::vector<std::string>{"invariant", "decreases"});
  CHECK(loop->args().size() == 4);
}

TEST_CASE("a loop keeps the transforms written before it and the ones after its header") {
  const auto program = parseProgram(R"(
[return<int>]
main() {
  [i32 mut] i{0i32}
  [invariant(greater_equal(i, 0i32))] while(less_than(i, 3i32)) [decreases(minus(3i32, i))] {
    assign(i, plus(i, 1i32))
  }
  return(i)
}
)");
  const primec::Expr *loop = findLoop(program.definitions[0], "while");
  REQUIRE(loop != nullptr);
  CHECK(transformNames(*loop) == std::vector<std::string>{"invariant", "decreases"});
}

TEST_CASE("prove, bounded and ghost parse as transforms") {
  const auto program = parseProgram(R"(
[return<i32> pure prove(bounded(8i32))]
f([i32] x, [ghost i32] bound) {
  [ghost i32 mut] steps{0i32}
  assert(greater_equal(x, 0i32))
  assume("the caller checks the sign"utf8, greater_than(bound, 0i32))
  return(x)
}
)");
  REQUIRE(program.definitions.size() == 1);
  const primec::Definition &def = program.definitions[0];
  const primec::Transform *prove = nullptr;
  for (const primec::Transform &transform : def.transforms) {
    if (transform.name == "prove") {
      prove = &transform;
    }
  }
  REQUIRE(prove != nullptr);
  REQUIRE(prove->arguments.size() == 1);
  CHECK(prove->arguments[0] == "bounded(8i32)");
  REQUIRE(def.parameters.size() == 2);
  CHECK(transformNames(def.parameters[1]) == std::vector<std::string>{"ghost", "i32"});
  REQUIRE(def.statements.size() == 4);
  CHECK(def.statements[0].isBinding);
  CHECK(transformNames(def.statements[0]) == std::vector<std::string>{"ghost", "i32", "mut"});
  CHECK(def.statements[1].name() == "assert");
  CHECK(def.statements[2].name() == "assume");
  CHECK(def.statements[2].args().size() == 2);
}

TEST_CASE("a namespace carries pure and prove for its functions") {
  const auto program = parseProgram(R"(
[namespace pure prove]
math {
  [return<int>]
  twice([i32] x) { return(plus(x, x)) }
}
)");
  bool found = false;
  for (const primec::Definition &def : program.definitions) {
    if (def.fullPath == "/math") {
      found = true;
      std::vector<std::string> names;
      for (const primec::Transform &transform : def.transforms) {
        names.push_back(transform.name);
      }
      CHECK(names == std::vector<std::string>{"namespace", "pure", "prove"});
    }
  }
  CHECK(found);
}

TEST_CASE("a bracket after a loop header that no body follows is not a transform list") {
  const auto program = parseProgram(R"(
[return<int>]
main() {
  [i32 mut] i{0i32}
  [array<i32>] values{array<i32>(1i32, 2i32)}
  while(less_than(i, 1i32)) { assign(i, plus(i, 1i32)) }
  return(at(values, 0i32))
}
)");
  const primec::Expr *loop = findLoop(program.definitions[0], "while");
  REQUIRE(loop != nullptr);
  CHECK(loop->transforms().empty());
}

TEST_CASE("an empty invariant list is a parse error") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] i{0i32}
  while(less_than(i, 3i32)) [invariant()] { assign(i, plus(i, 1i32)) }
  return(i)
}
)";
  primec::Lexer lexer(source);
  primec::Parser parser(lexer.tokenize());
  primec::Program program;
  std::string error;
  CHECK_FALSE(parser.parse(program, error));
  CHECK_MESSAGE(error.find("transform argument list cannot be empty") != std::string::npos, error);
}
