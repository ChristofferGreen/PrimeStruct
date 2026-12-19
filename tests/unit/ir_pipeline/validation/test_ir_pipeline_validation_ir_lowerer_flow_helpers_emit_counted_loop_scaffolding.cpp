#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer flow helpers emit counted loop scaffolding") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  std::vector<primec::IrInstruction> instructions;
  auto emitInstruction = [&](primec::IrOpcode op, uint64_t imm) {
    instructions.push_back({op, imm});
  };
  auto instructionCount = [&]() { return instructions.size(); };
  auto patchInstructionImm = [&](size_t index, int32_t imm) { instructions.at(index).imm = imm; };

  int nextLocal = 50;
  int loopCountNegativeCalls = 0;
  primec::ir_lowerer::CountedLoopControl control;
  std::string error;
  CHECK(primec::ir_lowerer::emitCountedLoopPrologue(
      ValueKind::Int32,
      [&]() { return nextLocal++; },
      instructionCount,
      emitInstruction,
      patchInstructionImm,
      [&]() {
        ++loopCountNegativeCalls;
        emitInstruction(primec::IrOpcode::PushI32, 999);
      },
      control,
      error));
  CHECK(error.empty());
  CHECK(loopCountNegativeCalls == 1);
  CHECK(control.counterLocal == 50);
  CHECK(control.countKind == ValueKind::Int32);
  CHECK(control.checkIndex == 6);
  CHECK(control.jumpEndIndex == 9);
  REQUIRE(instructions.size() == 10);
  CHECK(instructions[0].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[0].imm == 50);
  CHECK(instructions[1].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[2].op == primec::IrOpcode::PushI32);
  CHECK(instructions[3].op == primec::IrOpcode::CmpLtI32);
  CHECK(instructions[4].op == primec::IrOpcode::JumpIfZero);
  CHECK(instructions[4].imm == 6);
  CHECK(instructions[6].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[7].op == primec::IrOpcode::PushI32);
  CHECK(instructions[8].op == primec::IrOpcode::CmpGtI32);
  CHECK(instructions[9].op == primec::IrOpcode::JumpIfZero);

  primec::ir_lowerer::emitCountedLoopIterationStep(control, emitInstruction);
  REQUIRE(instructions.size() == 15);
  CHECK(instructions[10].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[10].imm == 50);
  CHECK(instructions[11].op == primec::IrOpcode::PushI32);
  CHECK(instructions[11].imm == 1);
  CHECK(instructions[12].op == primec::IrOpcode::SubI32);
  CHECK(instructions[13].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[13].imm == 50);
  CHECK(instructions[14].op == primec::IrOpcode::Jump);
  CHECK(instructions[14].imm == 6);

  primec::ir_lowerer::patchCountedLoopEnd(control, instructionCount, patchInstructionImm);
  CHECK(instructions[9].imm == 15);

  instructions.clear();
  loopCountNegativeCalls = 0;
  error.clear();
  CHECK(primec::ir_lowerer::emitCountedLoopPrologue(
      ValueKind::UInt64,
      [&]() { return nextLocal++; },
      instructionCount,
      emitInstruction,
      patchInstructionImm,
      [&]() { ++loopCountNegativeCalls; },
      control,
      error));
  CHECK(error.empty());
  CHECK(loopCountNegativeCalls == 0);
  REQUIRE(instructions.size() == 5);
  CHECK(instructions[0].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[2].op == primec::IrOpcode::PushI64);
  CHECK(instructions[3].op == primec::IrOpcode::CmpNeI64);
  CHECK(instructions[4].op == primec::IrOpcode::JumpIfZero);
}

TEST_CASE("ir lowerer flow helpers emit body statements") {
  primec::Expr firstStmt;
  firstStmt.setKind(primec::Expr::Kind::Name);
  firstStmt.setName("first");
  primec::Expr secondStmt;
  secondStmt.setKind(primec::Expr::Kind::Name);
  secondStmt.setName("second");

  std::vector<std::string> seen;
  primec::ir_lowerer::LocalMap locals;
  CHECK(primec::ir_lowerer::emitBodyStatements(
      {firstStmt, secondStmt},
      locals,
      [&](const primec::ir_lowerer::HirExprView &stmt, primec::ir_lowerer::LocalMap &bodyLocals) {
        seen.push_back(stmt.name());
        if (stmt.name() == "first") {
          primec::ir_lowerer::LocalInfo temp;
          temp.index = 5;
          bodyLocals.emplace("temp", temp);
          return true;
        }
        return bodyLocals.count("temp") == 1;
      }));
  REQUIRE(seen.size() == 2);
  CHECK(seen[0] == "first");
  CHECK(seen[1] == "second");

  seen.clear();
  CHECK_FALSE(primec::ir_lowerer::emitBodyStatements(
      {firstStmt, secondStmt},
      locals,
      [&](const primec::ir_lowerer::HirExprView &stmt, primec::ir_lowerer::LocalMap &) {
        seen.push_back(stmt.name());
        return stmt.name() != "second";
      }));
  REQUIRE(seen.size() == 2);
  CHECK(seen[0] == "first");
  CHECK(seen[1] == "second");
}

TEST_CASE("ir lowerer flow helpers emit body statements with file scope") {
  primec::Expr bodyStmt;
  bodyStmt.setKind(primec::Expr::Kind::Name);
  bodyStmt.setName("body");

  primec::ir_lowerer::LocalMap locals;
  std::vector<std::string> events;
  CHECK(primec::ir_lowerer::emitBodyStatementsWithFileScope(
      {bodyStmt},
      locals,
      [&](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalMap &) {
        events.push_back("body");
        return true;
      },
      [&]() {
        events.push_back("after");
        return true;
      },
      [&]() { events.push_back("push"); },
      [&]() { events.push_back("cleanup"); },
      [&]() { events.push_back("pop"); }));
  REQUIRE(events.size() == 5);
  CHECK(events[0] == "push");
  CHECK(events[1] == "body");
  CHECK(events[2] == "after");
  CHECK(events[3] == "cleanup");
  CHECK(events[4] == "pop");

  events.clear();
  CHECK_FALSE(primec::ir_lowerer::emitBodyStatementsWithFileScope(
      {bodyStmt},
      locals,
      [&](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalMap &) {
        events.push_back("body");
        return true;
      },
      [&]() {
        events.push_back("after");
        return false;
      },
      [&]() { events.push_back("push"); },
      [&]() { events.push_back("cleanup"); },
      [&]() { events.push_back("pop"); }));
  REQUIRE(events.size() == 3);
  CHECK(events[0] == "push");
  CHECK(events[1] == "body");
  CHECK(events[2] == "after");
}

TEST_CASE("ir lowerer flow helpers declare for-condition bindings") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;
  using Kind = primec::ir_lowerer::LocalInfo::Kind;

  primec::Expr initExpr;
  initExpr.setKind(primec::Expr::Kind::Literal);
  initExpr.intWidth = 32;
  initExpr.setLiteralValue(1);

  primec::Expr bindingExpr = primec::validation_test_support::makeBindingNameExpr("cond");
  bindingExpr.mutableArgs() = {initExpr};

  primec::ir_lowerer::LocalMap locals;
  int32_t nextLocal = 7;
  std::string error;
  CHECK(primec::ir_lowerer::declareForConditionBinding(
      bindingExpr,
      locals,
      nextLocal,
      [](const primec::ir_lowerer::HirExprView &) { return true; },
      [](const primec::ir_lowerer::HirExprView &) { return Kind::Value; },
      [](const primec::ir_lowerer::HirExprView &, Kind) { return ValueKind::Int64; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      error));
  CHECK(error.empty());
  CHECK(nextLocal == 8);
  auto it = locals.find("cond");
  REQUIRE(it != locals.end());
  CHECK(it->second.index == 7);
  CHECK(it->second.valueKind == ValueKind::Int32);

  primec::Expr structBindingExpr = bindingExpr;
  structBindingExpr.setName("cond_struct");
  CHECK(primec::ir_lowerer::declareForConditionBinding(
      structBindingExpr,
      locals,
      nextLocal,
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &) { return Kind::Value; },
      [](const primec::ir_lowerer::HirExprView &, Kind) { return ValueKind::Unknown; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string("/Vec3");
      },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      error));
  auto structIt = locals.find("cond_struct");
  REQUIRE(structIt != locals.end());
  CHECK(structIt->second.structTypeName == "/Vec3");
  CHECK(structIt->second.valueKind == ValueKind::Int64);

  error.clear();
  CHECK_FALSE(primec::ir_lowerer::declareForConditionBinding(
      bindingExpr,
      locals,
      nextLocal,
      [](const primec::ir_lowerer::HirExprView &) { return true; },
      [](const primec::ir_lowerer::HirExprView &) { return Kind::Value; },
      [](const primec::ir_lowerer::HirExprView &, Kind) { return ValueKind::Int64; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      error));
  CHECK(error == "binding redefines existing name: cond");

  primec::Expr badArityExpr = bindingExpr;
  badArityExpr.mutableArgs().clear();
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::declareForConditionBinding(
      badArityExpr,
      locals,
      nextLocal,
      [](const primec::ir_lowerer::HirExprView &) { return true; },
      [](const primec::ir_lowerer::HirExprView &) { return Kind::Value; },
      [](const primec::ir_lowerer::HirExprView &, Kind) { return ValueKind::Int64; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      error));
  CHECK(error == "binding requires exactly one argument");
}

TEST_CASE("ir lowerer flow helpers recover bool for comparison-backed for-condition bindings") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;
  using Kind = primec::ir_lowerer::LocalInfo::Kind;

  primec::Expr lhs;
  lhs.setKind(primec::Expr::Kind::Literal);
  lhs.intWidth = 32;
  lhs.setLiteralValue(1);

  primec::Expr rhs = lhs;
  rhs.setLiteralValue(0);

  primec::Expr comparisonExpr;
  comparisonExpr.setKind(primec::Expr::Kind::Call);
  comparisonExpr.setName("less_than");
  comparisonExpr.mutableArgs() = {lhs, rhs};

  primec::Expr bindingExpr = primec::validation_test_support::makeBindingNameExpr("cond_bool");
  bindingExpr.mutableArgs() = {comparisonExpr};

  primec::ir_lowerer::LocalMap locals;
  int32_t nextLocal = 9;
  std::string error;
  CHECK(primec::ir_lowerer::declareForConditionBinding(
      bindingExpr,
      locals,
      nextLocal,
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &) { return Kind::Value; },
      [](const primec::ir_lowerer::HirExprView &, Kind) { return ValueKind::Unknown; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      error));
  CHECK(error.empty());
  auto it = locals.find("cond_bool");
  REQUIRE(it != locals.end());
  CHECK(it->second.kind == Kind::Value);
  CHECK(it->second.valueKind == ValueKind::Bool);
  CHECK(nextLocal == 10);
}

TEST_CASE("ir lowerer flow helpers init for-condition bindings") {
  primec::Expr initExpr;
  initExpr.setKind(primec::Expr::Kind::Literal);
  initExpr.intWidth = 32;
  initExpr.setLiteralValue(9);

  primec::Expr bindingExpr = primec::validation_test_support::makeBindingNameExpr("cond");
  bindingExpr.mutableArgs() = {initExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo info;
  info.index = 13;
  locals.emplace("cond", info);

  std::vector<primec::IrInstruction> instructions;
  int emitExprCalls = 0;
  std::string error;
  CHECK(primec::ir_lowerer::emitForConditionBindingInit(
      bindingExpr,
      locals,
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        ++emitExprCalls;
        return true;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error));
  CHECK(error.empty());
  CHECK(emitExprCalls == 1);
  REQUIRE(instructions.size() == 1);
  CHECK(instructions[0].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[0].imm == 13);

  primec::Expr missingBindingExpr = bindingExpr;
  missingBindingExpr.setName("missing");
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::emitForConditionBindingInit(
      missingBindingExpr,
      locals,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [&](primec::IrOpcode, uint64_t) {},
      error));
  CHECK(error == "binding missing local: missing");

  primec::Expr badArityExpr = bindingExpr;
  badArityExpr.mutableArgs().clear();
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::emitForConditionBindingInit(
      badArityExpr,
      locals,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [&](primec::IrOpcode, uint64_t) {},
      error));
  CHECK(error == "binding requires exactly one argument");

  instructions.clear();
  emitExprCalls = 0;
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::emitForConditionBindingInit(
      bindingExpr,
      locals,
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        ++emitExprCalls;
        return false;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error));
  CHECK(emitExprCalls == 1);
  CHECK(instructions.empty());
}

TEST_SUITE_END();
