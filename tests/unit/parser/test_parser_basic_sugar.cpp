#include "test_parser_basic_helpers.h"

#include "primec/ast/AstPrinter.h"

TEST_SUITE_BEGIN("primestruct.parser.basic");

TEST_CASE("normalizes string literals with double-quoted escapes") {
  const std::string source = R"(
[return<void>]
main() {
  log("he\"llo"utf8)
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].statements.size() == 1);
  const auto &stmt = program.definitions[0].statements[0];
  CHECK(stmt.kind() == primec::Expr::Kind::Call);
  REQUIRE(stmt.args().size() == 1);
  CHECK(stmt.args()[0].kind() == primec::Expr::Kind::StringLiteral);
  CHECK(stmt.args()[0].stringValue() == std::string("\"he\\\"llo\"utf8"));
}

TEST_CASE("parses ascii string literal arguments") {
  const std::string source = R"(
[return<void>]
main() {
  log("hello"ascii)
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].statements.size() == 1);
  const auto &stmt = program.definitions[0].statements[0];
  CHECK(stmt.kind() == primec::Expr::Kind::Call);
  REQUIRE(stmt.args().size() == 1);
  CHECK(stmt.args()[0].kind() == primec::Expr::Kind::StringLiteral);
  CHECK(stmt.args()[0].stringValue() == "\"hello\"ascii");
}

TEST_CASE("parses raw string literal arguments") {
  const std::string source =
      "[return<void>]\n"
      "main() {\n"
      "  log(\"hello world\"raw_utf8)\n"
      "}\n";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].statements.size() == 1);
  const auto &stmt = program.definitions[0].statements[0];
  CHECK(stmt.kind() == primec::Expr::Kind::Call);
  REQUIRE(stmt.args().size() == 1);
  CHECK(stmt.args()[0].kind() == primec::Expr::Kind::StringLiteral);
  CHECK(stmt.args()[0].stringValue() == "\"hello world\"utf8");
}

TEST_CASE("parses raw string literal escapes") {
  const std::string source = R"(
[return<void>]
main() {
  log("hello\q"raw_utf8)
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].statements.size() == 1);
  const auto &stmt = program.definitions[0].statements[0];
  CHECK(stmt.kind() == primec::Expr::Kind::Call);
  REQUIRE(stmt.args().size() == 1);
  CHECK(stmt.args()[0].kind() == primec::Expr::Kind::StringLiteral);
  CHECK(stmt.args()[0].stringValue() == "\"hello\\\\q\"utf8");
}

TEST_CASE("parses method call sugar") {
  const std::string source = R"(
[return<int>]
main() {
  return(items.count())
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.isMethodCall);
  CHECK(expr.name() == "count");
  REQUIRE(expr.args().size() == 1);
  CHECK(expr.args()[0].kind() == primec::Expr::Kind::Name);
  CHECK(expr.args()[0].name() == "items");
}

TEST_CASE("parses bracket index sugar into an at() call") {
  const std::string source = R"(
[return<int>]
main() {
  return(items[1i32])
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "at");
  REQUIRE(expr.args().size() == 2);
  CHECK(expr.args()[0].kind() == primec::Expr::Kind::Name);
  CHECK(expr.args()[0].name() == "items");
  CHECK(expr.args()[1].kind() == primec::Expr::Kind::Literal);
}

TEST_CASE("parses variadic parameter and spread sugar into canonical arg-pack markers") {
  const std::string source = R"(
[return<int>]
collect(values...) {
  return(vector(values...))
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  const auto &def = program.definitions[0];
  REQUIRE(def.templateArgs.size() == 1);
  CHECK(def.templateArgs[0] == "__pack_T");
  REQUIRE(def.parameters.size() == 1);
  const auto &param = def.parameters[0];
  REQUIRE(param.transforms().size() == 1);
  CHECK(param.transforms()[0].name == "args");
  REQUIRE(param.transforms()[0].templateArgs.size() == 1);
  CHECK(param.transforms()[0].templateArgs[0] == "__pack_T");
  REQUIRE(def.returnExpr.has_value());
  const auto &returnExpr = *def.returnExpr;
  REQUIRE(returnExpr.kind() == primec::Expr::Kind::Call);
  CHECK(returnExpr.name() == "vector");
  REQUIRE(returnExpr.args().size() == 1);
  CHECK(returnExpr.args()[0].isSpread);
  CHECK(returnExpr.args()[0].kind() == primec::Expr::Kind::Name);
  CHECK(returnExpr.args()[0].name() == "values");

  primec::AstPrinter printer;
  const std::string printed = printer.print(program);
  CHECK(printed.find("[args<__pack_T>] values") != std::string::npos);
  CHECK(printed.find("vector([spread] values)") != std::string::npos);
}

TEST_CASE("parses typed variadic parameters and canonical spread markers") {
  const std::string source = R"(
[return<int>]
collect([string] values...) {
  return(vector([spread] values))
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  const auto &def = program.definitions[0];
  CHECK(def.templateArgs.empty());
  REQUIRE(def.parameters.size() == 1);
  const auto &param = def.parameters[0];
  REQUIRE(param.transforms().size() == 1);
  CHECK(param.transforms()[0].name == "args");
  REQUIRE(param.transforms()[0].templateArgs.size() == 1);
  CHECK(param.transforms()[0].templateArgs[0] == "string");
  REQUIRE(def.returnExpr.has_value());
  const auto &returnExpr = *def.returnExpr;
  REQUIRE(returnExpr.kind() == primec::Expr::Kind::Call);
  CHECK(returnExpr.name() == "vector");
  REQUIRE(returnExpr.args().size() == 1);
  CHECK(returnExpr.args()[0].isSpread);
  CHECK(returnExpr.args()[0].name() == "values");
}

TEST_CASE("parses push method and call forms with equivalent argument wiring") {
  const std::string source = R"(
[return<void>]
main() {
  push(values, 2i32)
  values.push(2i32)
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].statements.size() == 2);
  const auto &callForm = program.definitions[0].statements[0];
  const auto &methodForm = program.definitions[0].statements[1];
  CHECK(callForm.kind() == primec::Expr::Kind::Call);
  CHECK(methodForm.kind() == primec::Expr::Kind::Call);
  CHECK_FALSE(callForm.isMethodCall);
  CHECK(methodForm.isMethodCall);
  CHECK(callForm.name() == "push");
  CHECK(methodForm.name() == "push");
  REQUIRE(callForm.args().size() == 2);
  REQUIRE(methodForm.args().size() == 2);
  CHECK(callForm.args()[0].kind() == primec::Expr::Kind::Name);
  CHECK(methodForm.args()[0].kind() == primec::Expr::Kind::Name);
  CHECK(callForm.args()[0].name() == "values");
  CHECK(methodForm.args()[0].name() == "values");
  CHECK(callForm.args()[1].kind() == primec::Expr::Kind::Literal);
  CHECK(methodForm.args()[1].kind() == primec::Expr::Kind::Literal);
  CHECK(callForm.args()[1].literalValue() == methodForm.args()[1].literalValue());
  CHECK(callForm.args()[1].isUnsigned == methodForm.args()[1].isUnsigned);
  CHECK(callForm.args()[1].intWidth == methodForm.args()[1].intWidth);
}

TEST_CASE("parses index, method-at, and call-at forms with equivalent at arguments") {
  const std::string source = R"(
[return<int>]
fromIndex() {
  return(items[1i32])
}

[return<int>]
fromMethod() {
  return(items.at(1i32))
}

[return<int>]
fromCall() {
  return(at(items, 1i32))
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 3);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  REQUIRE(program.definitions[1].returnExpr.has_value());
  REQUIRE(program.definitions[2].returnExpr.has_value());
  const auto &indexForm = *program.definitions[0].returnExpr;
  const auto &methodForm = *program.definitions[1].returnExpr;
  const auto &callForm = *program.definitions[2].returnExpr;

  auto checkAtShape = [](const primec::Expr &expr) {
    CHECK(expr.kind() == primec::Expr::Kind::Call);
    CHECK(expr.name() == "at");
    REQUIRE(expr.args().size() == 2);
    CHECK(expr.args()[0].kind() == primec::Expr::Kind::Name);
    CHECK(expr.args()[0].name() == "items");
    CHECK(expr.args()[1].kind() == primec::Expr::Kind::Literal);
  };
  checkAtShape(indexForm);
  checkAtShape(methodForm);
  checkAtShape(callForm);

  CHECK_FALSE(indexForm.isMethodCall);
  CHECK(methodForm.isMethodCall);
  CHECK_FALSE(callForm.isMethodCall);
  CHECK(indexForm.args()[1].literalValue() == methodForm.args()[1].literalValue());
  CHECK(indexForm.args()[1].literalValue() == callForm.args()[1].literalValue());
  CHECK(indexForm.args()[1].isUnsigned == methodForm.args()[1].isUnsigned);
  CHECK(indexForm.args()[1].isUnsigned == callForm.args()[1].isUnsigned);
  CHECK(indexForm.args()[1].intWidth == methodForm.args()[1].intWidth);
  CHECK(indexForm.args()[1].intWidth == callForm.args()[1].intWidth);
}

TEST_CASE("parses brace constructor in call arguments") {
  const std::string source = R"(
[return<void>]
main() {
  helper(Vec2{1f32, 2f32})
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].statements.size() == 1);
  const auto &stmt = program.definitions[0].statements[0];
  CHECK(stmt.kind() == primec::Expr::Kind::Call);
  CHECK(stmt.name() == "helper");
  REQUIRE(stmt.args().size() == 1);
  const auto &arg = stmt.args()[0];
  CHECK(arg.kind() == primec::Expr::Kind::Call);
  CHECK(arg.name() == "Vec2");
  CHECK_FALSE(arg.isBinding);
  CHECK(arg.isBraceConstructor);
  REQUIRE(arg.args().size() == 2);
  CHECK(arg.args()[0].kind() == primec::Expr::Kind::FloatLiteral);
  CHECK(arg.args()[1].kind() == primec::Expr::Kind::FloatLiteral);
}

TEST_CASE("parses brace constructor in return expression") {
  const std::string source = R"(
[return<Vec2>]
main() {
  return(Vec2{1f32})
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "Vec2");
  CHECK_FALSE(expr.isBinding);
  REQUIRE(expr.args().size() == 1);
  CHECK(expr.args()[0].kind() == primec::Expr::Kind::Call);
  CHECK(expr.args()[0].name() == "block");
  CHECK(expr.args()[0].hasBodyArguments);
  REQUIRE(expr.args()[0].bodyArguments().size() == 1);
  CHECK(expr.args()[0].bodyArguments()[0].kind() == primec::Expr::Kind::FloatLiteral);
}

TEST_CASE("parses binding after call without separator") {
  const std::string source = R"(
[return<void>]
main() {
  helper()
  [array<i32>] values{array<i32>(1i32, 2i32)}
  helper()
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].statements.size() == 3);
  CHECK(program.definitions[0].statements[0].kind() == primec::Expr::Kind::Call);
  CHECK(program.definitions[0].statements[0].name() == "helper");
  CHECK(program.definitions[0].statements[1].isBinding);
  CHECK(program.definitions[0].statements[1].name() == "values");
  CHECK(program.definitions[0].statements[2].kind() == primec::Expr::Kind::Call);
  CHECK(program.definitions[0].statements[2].name() == "helper");
}

TEST_CASE("parses if statement sugar") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  if(true) {
    assign(value, 2i32)
  } else {
    assign(value, 3i32)
  }
  return(value)
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].statements.size() == 3);
  const auto &stmt = program.definitions[0].statements[1];
  CHECK(stmt.kind() == primec::Expr::Kind::Call);
  CHECK(stmt.name() == "if");
  REQUIRE(stmt.args().size() == 3);
  CHECK(stmt.args()[1].name() == "then");
  CHECK(stmt.args()[2].name() == "else");
  CHECK(stmt.args()[1].bodyArguments().size() == 1);
  CHECK(stmt.args()[2].bodyArguments().size() == 1);
}

TEST_CASE("parses match statement sugar") {
  const std::string source = R"(
[return<void>]
main() {
  match(true) {
    log(1i32)
  } else {
    log(2i32)
  }
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].statements.size() == 1);
  const auto &stmt = program.definitions[0].statements[0];
  CHECK(stmt.kind() == primec::Expr::Kind::Call);
  CHECK(stmt.name() == "match");
  REQUIRE(stmt.args().size() == 3);
  CHECK(stmt.args()[1].name() == "then");
  CHECK(stmt.args()[2].name() == "else");
  CHECK(stmt.args()[1].bodyArguments().size() == 1);
  CHECK(stmt.args()[2].bodyArguments().size() == 1);
}

TEST_CASE("parses if sugar in return argument") {
  const std::string source = R"(
[return<int>]
main() {
  return(if(true) { 4i32 } else { 9i32 })
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "if");
  REQUIRE(expr.args().size() == 3);
  CHECK(expr.args()[1].name() == "then");
  CHECK(expr.args()[2].name() == "else");
  REQUIRE(expr.args()[1].bodyArguments().size() == 1);
  REQUIRE(expr.args()[2].bodyArguments().size() == 1);
  CHECK(expr.args()[1].bodyArguments()[0].kind() == primec::Expr::Kind::Literal);
  CHECK(expr.args()[2].bodyArguments()[0].kind() == primec::Expr::Kind::Literal);
}

TEST_CASE("parses match sugar in return argument") {
  const std::string source = R"(
[return<int>]
main() {
  return(match(true) { 4i32 } else { 9i32 })
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "match");
  REQUIRE(expr.args().size() == 3);
  CHECK(expr.args()[1].name() == "then");
  CHECK(expr.args()[2].name() == "else");
  REQUIRE(expr.args()[1].bodyArguments().size() == 1);
  REQUIRE(expr.args()[2].bodyArguments().size() == 1);
  CHECK(expr.args()[1].bodyArguments()[0].kind() == primec::Expr::Kind::Literal);
  CHECK(expr.args()[2].bodyArguments()[0].kind() == primec::Expr::Kind::Literal);
}

TEST_CASE("parses match cases as call form") {
  const std::string source = R"(
[return<int>]
main() {
  return(match(2i32, case(1i32) { 10i32 }, case(2i32) { 20i32 }, else() { 30i32 }))
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "match");
  REQUIRE(expr.args().size() == 4);
  CHECK(expr.args()[1].name() == "case");
  CHECK(expr.args()[2].name() == "case");
  CHECK(expr.args()[3].name() == "else");
  REQUIRE(expr.args()[1].args().size() == 1);
  REQUIRE(expr.args()[2].args().size() == 1);
  REQUIRE(expr.args()[1].bodyArguments().size() == 1);
  REQUIRE(expr.args()[2].bodyArguments().size() == 1);
  REQUIRE(expr.args()[3].bodyArguments().size() == 1);
}

TEST_CASE("parses block expression with parens") {
  const std::string source = R"(
[return<int>]
main() {
  return(block() { 1i32 })
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "block");
  CHECK(expr.args().empty());
  REQUIRE(expr.bodyArguments().size() == 1);
  CHECK(expr.bodyArguments()[0].kind() == primec::Expr::Kind::Literal);
}

TEST_CASE("parses block expression with mixed separators") {
  const std::string source = R"(
[return<int>]
main() {
  return(block() { 1i32, 2i32 3i32 })
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "block");
  CHECK(expr.args().empty());
  REQUIRE(expr.bodyArguments().size() == 3);
}

TEST_CASE("parses return inside block expression list") {
  const std::string source = R"(
[return<int>]
main() {
  return(block() { return(1i32) 2i32 })
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "block");
  REQUIRE(expr.bodyArguments().size() == 1);
  CHECK(expr.bodyArguments()[0].kind() == primec::Expr::Kind::Literal);
}

TEST_CASE("parses if sugar with block statements in return argument") {
  const std::string source = R"(
[return<int>]
main() {
  return(if(true) { [i32] x{4i32} plus(x, 1i32) } else { 0i32 })
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "if");
  REQUIRE(expr.args().size() == 3);
  REQUIRE(expr.args()[1].bodyArguments().size() == 2);
  CHECK(expr.args()[1].bodyArguments()[0].isBinding);
  CHECK(expr.args()[1].bodyArguments()[0].name() == "x");
  CHECK(expr.args()[1].bodyArguments()[1].kind() == primec::Expr::Kind::Call);
}

TEST_CASE("parses if sugar inside block with mixed separators") {
  const std::string source = R"(
[return<int>]
main() {
  return(block() { if(true) { 1i32 } else { 2i32 }, 3i32 4i32 })
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "block");
  REQUIRE(expr.bodyArguments().size() == 3);
  CHECK(expr.bodyArguments()[0].kind() == primec::Expr::Kind::Call);
  CHECK(expr.bodyArguments()[0].name() == "if");
 }

TEST_CASE("ignores line comments") {
  const std::string source = R"(
// header
[return<int>]
main() {
  // inside body
  return(1i32) // trailing
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Literal);
}

TEST_CASE("ignores block comments") {
  const std::string source = R"(
[return<int>]
main() {
  return(plus(1i32, /* comment */ 2i32))
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "plus");
  REQUIRE(expr.args().size() == 2);
}

TEST_CASE("parses call with body arguments in expression") {
  const std::string source = R"(
[return<int>]
main() {
  return(task() { step() })
}
)";
  const auto program = parseProgram(source);
  REQUIRE(program.definitions.size() == 1);
  REQUIRE(program.definitions[0].returnExpr.has_value());
  const auto &expr = *program.definitions[0].returnExpr;
  CHECK(expr.kind() == primec::Expr::Kind::Call);
  CHECK(expr.name() == "task");
  CHECK(expr.args().empty());
  REQUIRE(expr.bodyArguments().size() == 1);
  CHECK(expr.bodyArguments()[0].name() == "step");
}

TEST_SUITE_END();
