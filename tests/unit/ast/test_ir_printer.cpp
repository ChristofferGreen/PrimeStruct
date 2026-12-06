#include "third_party/doctest.h"

#include <string>

#include "primec/ast/Ast.h"
#include "primec/ir/IrPrinter.h"

TEST_SUITE_BEGIN("primestruct.ir_printer");

TEST_CASE("ir printer prints nested expression in return statement") {
  primec::Program program;
  primec::Definition def;
  def.fullPath = "/compute";
  def.transforms.push_back(primec::Transform{"return", {"int"}, {}});

  primec::Expr litA;
  litA.setKind(primec::Expr::Kind::Literal);
  litA.intWidth = 32;
  litA.setLiteralValue(2);

  primec::Expr litB;
  litB.setKind(primec::Expr::Kind::Literal);
  litB.intWidth = 32;
  litB.setLiteralValue(3);

  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("plus");
  callExpr.mutableArgs().push_back(litA);
  callExpr.mutableArgs().push_back(litB);

  primec::Expr returnStmt;
  returnStmt.setKind(primec::Expr::Kind::Call);
  returnStmt.setName("return");
  returnStmt.mutableArgs().push_back(callExpr);
  def.statements.push_back(returnStmt);

  program.definitions.push_back(def);

  primec::IrPrinter printer;
  std::string output = printer.print(program);
  CHECK(output.find("return plus(2, 3)") != std::string::npos);
}

TEST_CASE("ir printer prints struct definition with field binding") {
  primec::Program program;
  primec::Definition def;
  def.fullPath = "/data";
  def.transforms.push_back(primec::Transform{"struct", {}, {}});

  primec::Expr field;
  field.setKind(primec::Expr::Kind::Name);
  field.setName("value");
  field.isBinding = true;
  field.mutableTransforms().push_back(primec::Transform{"i32", {}, {}});

  primec::Expr literal;
  literal.setKind(primec::Expr::Kind::Literal);
  literal.intWidth = 32;
  literal.setLiteralValue(1);
  field.mutableArgs().push_back(literal);

  def.statements.push_back(field);
  program.definitions.push_back(def);

  primec::IrPrinter printer;
  std::string output = printer.print(program);
  const std::string expected =
      "module {\n"
      "  def /data(): void {\n"
      "    let value: i32 = 1\n"
      "    return\n"
      "  }\n"
      "}\n";
  CHECK(output == expected);
}

TEST_SUITE_END();
