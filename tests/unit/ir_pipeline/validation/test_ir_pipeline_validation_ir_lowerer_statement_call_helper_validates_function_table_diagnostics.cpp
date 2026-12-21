#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer arithmetic helper emits integer add opcode") {
  primec::Expr left;
  left.setKind(primec::Expr::Kind::Literal);
  left.setLiteralValue(1);
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Literal);
  right.setLiteralValue(2);
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("plus");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      {},
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back(
            {primec::IrOpcode::PushI32, static_cast<uint64_t>(arg.literalValue())});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 4);
  CHECK(instructions[2].op == primec::IrOpcode::AddI32);
  CHECK(instructions[3].op == primec::IrOpcode::ConvertI64ToI32);
}

TEST_CASE("ir lowerer arithmetic helper rewrites quaternion multiply from result-type fallback") {
  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("lhs");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Name);
  right.setName("rhs");
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("multiply");
  expr.mutableArgs() = {left, right};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo leftInfo;
  leftInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  leftInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  leftInfo.structTypeName = "/std/math/Quat";
  locals.emplace("lhs", leftInfo);
  primec::ir_lowerer::LocalInfo rightInfo;
  rightInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  rightInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  locals.emplace("rhs", rightInfo);

  std::string forwardedName;
  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      locals,
      [&](const primec::ir_lowerer::HirExprView &forwardedExpr,
          const primec::ir_lowerer::LocalMap &) {
        forwardedName = forwardedExpr.name();
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &candidate, const primec::ir_lowerer::LocalMap &) {
        if (candidate.kind() == primec::Expr::Kind::Name && candidate.name() == "lhs") {
          return primec::ir_lowerer::LocalInfo::ValueKind::Int64;
        }
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &candidate,
         const primec::ir_lowerer::LocalMap &localsIn) {
        if (candidate.kind() == primec::Expr::Kind::Name) {
          auto it = localsIn.find(candidate.name());
          return it == localsIn.end() ? std::string{} : it->second.structTypeName;
        }
        if (candidate.kind() == primec::Expr::Kind::Call && candidate.name() == "multiply") {
          return std::string("/std/math/Quat");
        }
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::IrOpcode, uint64_t) {},
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  CHECK(forwardedName == "/std/math/quat_multiply_internal");
}

TEST_CASE("ir lowerer arithmetic helper rewrites mat3 vec3 multiply from result-type fallback") {
  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("lhs");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Name);
  right.setName("rhs");
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("multiply");
  expr.mutableArgs() = {left, right};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo leftInfo;
  leftInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  leftInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  leftInfo.structTypeName = "/std/math/Mat3";
  locals.emplace("lhs", leftInfo);
  primec::ir_lowerer::LocalInfo rightInfo;
  rightInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  rightInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  locals.emplace("rhs", rightInfo);

  std::string forwardedName;
  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      locals,
      [&](const primec::ir_lowerer::HirExprView &forwardedExpr,
          const primec::ir_lowerer::LocalMap &) {
        forwardedName = forwardedExpr.name();
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &candidate,
         const primec::ir_lowerer::LocalMap &localsIn) {
        if (candidate.kind() == primec::Expr::Kind::Name) {
          auto it = localsIn.find(candidate.name());
          return it == localsIn.end() ? std::string{} : it->second.structTypeName;
        }
        if (candidate.kind() == primec::Expr::Kind::Call && candidate.name() == "multiply") {
          return std::string("/std/math/Vec3");
        }
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::IrOpcode, uint64_t) {},
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  CHECK(forwardedName == "/std/math/mat3_mul_vec3_internal");
}

TEST_CASE("ir lowerer arithmetic helper validates pointer operand side") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("ptr", pointerInfo);
  primec::ir_lowerer::LocalInfo intInfo;
  intInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  intInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("value", intInfo);

  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("value");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Name);
  right.setName("ptr");
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("plus");
  expr.mutableArgs() = {left, right};

  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      locals,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &localMap) {
        auto it = localMap.find(arg.name());
        return (it == localMap.end()) ? primec::ir_lowerer::LocalInfo::ValueKind::Unknown : it->second.valueKind;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::IrOpcode, uint64_t) {},
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Error);
  CHECK(error == "pointer arithmetic requires pointer on the left");
}

TEST_CASE("ir lowerer arithmetic helper uses semantic pointer operand facts before stale locals") {
  using Kind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::SemanticProgram semanticProgram;
  auto intern = [](primec::SemanticProgram &program, const std::string &text) {
    return primec::semanticProgramInternCallTargetString(program, text);
  };
  auto addBindingFact = [&](uint64_t semanticNodeId,
                            const std::string &name,
                            const std::string &typeText) {
    primec::SemanticProgramBindingFact fact;
    fact.scopePath = "/main";
    fact.siteKind = "local";
    fact.name = name;
    fact.bindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.siteKindId = intern(semanticProgram, "local");
    fact.nameId = intern(semanticProgram, name);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(fact);
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };
  auto addLocalAutoFact = [&](uint64_t semanticNodeId,
                              const std::string &name,
                              const std::string &typeText) {
    primec::SemanticProgramLocalAutoFact fact;
    fact.scopePath = "/main";
    fact.bindingName = name;
    fact.bindingTypeText = typeText;
    fact.initializerBindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.bindingNameId = intern(semanticProgram, name);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.localAutoFacts.size();
    semanticProgram.localAutoFacts.push_back(fact);
    semanticProgram.publishedRoutingLookups.localAutoFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };
  auto addQueryFact = [&](uint64_t semanticNodeId,
                          const std::string &name,
                          const std::string &typeText) {
    primec::SemanticProgramQueryFact fact;
    fact.scopePath = "/main";
    fact.callName = name;
    fact.queryTypeText = typeText;
    fact.bindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.callNameId = intern(semanticProgram, name);
    fact.resolvedPathId = intern(semanticProgram, "/main/" + name);
    fact.queryTypeTextId = intern(semanticProgram, typeText);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(fact);
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };
  addBindingFact(701, "staleRightPointer", "i32");
  addLocalAutoFact(702, "semanticRightPointer", "Pointer<i32>");
  addQueryFact(703, "semanticLeftPointer", "Pointer<i64>");
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  auto makeName = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };
  auto makePlus = [](primec::Expr left, primec::Expr right) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("plus");
    expr.mutableArgs() = {left, right};
    return expr;
  };
  auto inferKind = [](const primec::ir_lowerer::HirExprView &arg,
                      const primec::ir_lowerer::LocalMap &localMap) {
    if (arg.kind() != primec::Expr::Kind::Name) {
      return Kind::Int32;
    }
    auto it = localMap.find(arg.name());
    return (it == localMap.end()) ? Kind::Unknown : it->second.valueKind;
  };
  auto combineKinds = [](Kind leftKind, Kind rightKind) {
    return (leftKind == rightKind) ? leftKind : Kind::Unknown;
  };
  auto makeLocal = [](primec::ir_lowerer::LocalInfo::Kind kind, Kind valueKind, uint64_t index) {
    primec::ir_lowerer::LocalInfo info;
    info.kind = kind;
    info.valueKind = valueKind;
    info.index = index;
    return info;
  };

  primec::ir_lowerer::LocalMap staleLocals;
  staleLocals.emplace("value", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Value, Kind::Int32, 1));
  staleLocals.emplace("staleRightPointer",
                      makeLocal(primec::ir_lowerer::LocalInfo::Kind::Pointer, Kind::Int32, 2));
  staleLocals.emplace("semanticRightPointer",
                      makeLocal(primec::ir_lowerer::LocalInfo::Kind::Value, Kind::Int32, 3));
  staleLocals.emplace("semanticLeftPointer",
                      makeLocal(primec::ir_lowerer::LocalInfo::Kind::Value, Kind::Int64, 4));
  staleLocals.emplace("offset", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Value, Kind::Int32, 5));

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      makePlus(makeName("value", 0), makeName("staleRightPointer", 701)),
      staleLocals,
      [&](const primec::ir_lowerer::HirExprView &arg,
          const primec::ir_lowerer::LocalMap &localMap) {
        auto it = localMap.find(arg.name());
        if (it == localMap.end()) {
          return false;
        }
        instructions.push_back(
            {primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
        return true;
      },
      inferKind,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      combineKinds,
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);
  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 4);
  CHECK(instructions[2].op == primec::IrOpcode::AddI32);
  CHECK(instructions[3].op == primec::IrOpcode::ConvertI64ToI32);

  error.clear();
  instructions.clear();
  result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      makePlus(makeName("value", 0), makeName("semanticRightPointer", 702)),
      staleLocals,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      inferKind,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      combineKinds,
      [](primec::IrOpcode, uint64_t) {},
      error);
  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Error);
  CHECK(error == "pointer arithmetic requires pointer on the left");

  error.clear();
  instructions.clear();
  result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      makePlus(makeName("semanticLeftPointer", 703), makeName("offset", 0)),
      staleLocals,
      [&](const primec::ir_lowerer::HirExprView &arg,
          const primec::ir_lowerer::LocalMap &localMap) {
        auto it = localMap.find(arg.name());
        if (it == localMap.end()) {
          return false;
        }
        instructions.push_back(
            {primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
        return true;
      },
      inferKind,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      combineKinds,
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);
  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 3);
  CHECK(instructions[2].op == primec::IrOpcode::AddI64);
}

TEST_CASE("ir lowerer arithmetic helper treats reference handles as pointer operands") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo referenceInfo;
  referenceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  referenceInfo.isMutable = false;
  referenceInfo.index = 7;
  referenceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  // TODO-5200 (resolved): a plain scalar Reference<i32> is deliberately
  // NOT a pointer operand (emitArithmeticOperatorExpr's
  // isScalarReferenceValueOperand exclusion - it lowers as an implicit
  // value load, not pointer arithmetic). This test's own name and its
  // AddI64/LoadLocal expectations only make sense for an array-backed
  // reference, which is what production code
  // (IrLowererBindingAdapters.cpp) actually sets referenceToArray for
  // - the fixture was missing this field.
  referenceInfo.referenceToArray = true;
  locals.emplace("ref", referenceInfo);

  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("ref");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Literal);
  right.setLiteralValue(0);
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("plus");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      locals,
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        if (arg.kind() == primec::Expr::Kind::Literal) {
          instructions.push_back(
              {primec::IrOpcode::PushI32, static_cast<uint64_t>(arg.literalValue())});
          return true;
        }
        return false;
      },
      [](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &localMap) {
        if (arg.kind() == primec::Expr::Kind::Name) {
          auto it = localMap.find(arg.name());
          return (it == localMap.end()) ? primec::ir_lowerer::LocalInfo::ValueKind::Unknown : it->second.valueKind;
        }
        return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 3);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 7);
  CHECK(instructions[1].op == primec::IrOpcode::PushI32);
  CHECK(instructions[2].op == primec::IrOpcode::AddI64);
}

TEST_CASE("ir lowerer arithmetic helper allows scalar reference offsets on the right") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.index = 3;
  pointerInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("ptr", pointerInfo);
  primec::ir_lowerer::LocalInfo referenceInfo;
  referenceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  referenceInfo.index = 9;
  referenceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("offset", referenceInfo);

  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("ptr");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Name);
  right.setName("offset");
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("plus");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      locals,
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        if (arg.kind() == primec::Expr::Kind::Name && arg.name() == "offset") {
          instructions.push_back({primec::IrOpcode::LoadLocal, 9});
          return true;
        }
        return false;
      },
      [](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &localMap) {
        if (arg.kind() == primec::Expr::Kind::Name) {
          auto it = localMap.find(arg.name());
          return (it == localMap.end()) ? primec::ir_lowerer::LocalInfo::ValueKind::Unknown : it->second.valueKind;
        }
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 3);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 3);
  CHECK(instructions[1].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].imm == 9);
  CHECK(instructions[2].op == primec::IrOpcode::AddI64);
}

TEST_CASE("ir lowerer arithmetic helper infers scalar reference offsets on the right") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.index = 3;
  pointerInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("ptr", pointerInfo);
  primec::ir_lowerer::LocalInfo referenceInfo;
  referenceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  referenceInfo.index = 9;
  referenceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  locals.emplace("offset", referenceInfo);

  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("ptr");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Name);
  right.setName("offset");
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("plus");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      locals,
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        if (arg.kind() == primec::Expr::Kind::Name && arg.name() == "offset") {
          instructions.push_back({primec::IrOpcode::LoadLocal, 9});
          return true;
        }
        return false;
      },
      [](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &localMap) {
        if (arg.kind() == primec::Expr::Kind::Name) {
          if (arg.name() == "offset") {
            return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
          }
          auto it = localMap.find(arg.name());
          return (it == localMap.end()) ? primec::ir_lowerer::LocalInfo::ValueKind::Unknown
                                        : it->second.valueKind;
        }
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 3);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 3);
  CHECK(instructions[1].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].imm == 9);
  CHECK(instructions[2].op == primec::IrOpcode::AddI64);
}

TEST_CASE("ir lowerer arithmetic helper keeps mutable scalar locals numeric") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo widthInfo;
  widthInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  widthInfo.isMutable = true;
  widthInfo.index = 4;
  widthInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("width", widthInfo);
  primec::ir_lowerer::LocalInfo heightInfo;
  heightInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  heightInfo.isMutable = true;
  heightInfo.index = 6;
  heightInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("height", heightInfo);

  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("width");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Name);
  right.setName("height");
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("plus");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      locals,
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        if (arg.kind() == primec::Expr::Kind::Name && arg.name() == "width") {
          instructions.push_back({primec::IrOpcode::LoadLocal, 4});
          return true;
        }
        if (arg.kind() == primec::Expr::Kind::Name && arg.name() == "height") {
          instructions.push_back({primec::IrOpcode::LoadLocal, 6});
          return true;
        }
        return false;
      },
      [](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &localMap) {
        if (arg.kind() == primec::Expr::Kind::Name) {
          auto it = localMap.find(arg.name());
          return (it == localMap.end()) ? primec::ir_lowerer::LocalInfo::ValueKind::Unknown
                                        : it->second.valueKind;
        }
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 4);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 4);
  CHECK(instructions[1].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].imm == 6);
  CHECK(instructions[2].op == primec::IrOpcode::AddI32);
  CHECK(instructions[3].op == primec::IrOpcode::ConvertI64ToI32);
}

TEST_CASE("ir lowerer arithmetic helper infers mutable scalar locals as numeric") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo widthInfo;
  widthInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  widthInfo.isMutable = true;
  widthInfo.index = 4;
  widthInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  locals.emplace("width", widthInfo);
  primec::ir_lowerer::LocalInfo heightInfo;
  heightInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  heightInfo.isMutable = true;
  heightInfo.index = 6;
  heightInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  locals.emplace("height", heightInfo);

  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("width");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Name);
  right.setName("height");
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("plus");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      locals,
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        if (arg.kind() == primec::Expr::Kind::Name && arg.name() == "width") {
          instructions.push_back({primec::IrOpcode::LoadLocal, 4});
          return true;
        }
        if (arg.kind() == primec::Expr::Kind::Name && arg.name() == "height") {
          instructions.push_back({primec::IrOpcode::LoadLocal, 6});
          return true;
        }
        return false;
      },
      [](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        if (arg.kind() == primec::Expr::Kind::Name &&
            (arg.name() == "width" || arg.name() == "height")) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        }
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 4);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 4);
  CHECK(instructions[1].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].imm == 6);
  CHECK(instructions[2].op == primec::IrOpcode::AddI32);
  CHECK(instructions[3].op == primec::IrOpcode::ConvertI64ToI32);
}

TEST_CASE("ir lowerer arithmetic helper allows scoped buffer byte offsets on the right") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.index = 5;
  pointerInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("baseBytes", pointerInfo);
  primec::ir_lowerer::LocalInfo offsetInfo;
  offsetInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  offsetInfo.index = 11;
  offsetInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("byteOffset", offsetInfo);

  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("baseBytes");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Name);
  right.setName("byteOffset");
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("plus");
  expr.setNamespacePrefix("/std/collections/buffer_unchecked");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      locals,
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        if (arg.kind() == primec::Expr::Kind::Name && arg.name() == "byteOffset") {
          instructions.push_back({primec::IrOpcode::LoadLocal, 11});
          return true;
        }
        return false;
      },
      [](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &localMap) {
        if (arg.kind() == primec::Expr::Kind::Name) {
          auto it = localMap.find(arg.name());
          return (it == localMap.end()) ? primec::ir_lowerer::LocalInfo::ValueKind::Unknown : it->second.valueKind;
        }
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 3);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 5);
  CHECK(instructions[1].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].imm == 11);
  CHECK(instructions[2].op == primec::IrOpcode::AddI64);
}

TEST_CASE("ir lowerer arithmetic helper ignores non arithmetic calls") {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("equal");

  std::string error;
  auto result = primec::ir_lowerer::emitArithmeticOperatorExpr(
      expr,
      {},
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string{};
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::IrOpcode, uint64_t) {},
      error);

  CHECK(result == primec::ir_lowerer::OperatorArithmeticEmitResult::NotHandled);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer comparison helper emits integer less-than opcode") {
  primec::Expr left;
  left.setKind(primec::Expr::Kind::Literal);
  left.setLiteralValue(1);
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Literal);
  right.setLiteralValue(2);
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("less_than");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitComparisonOperatorExpr(
      expr,
      {},
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back(
            {primec::IrOpcode::PushI32, static_cast<uint64_t>(arg.literalValue())});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind, bool) { return true; },
      []() { return 0; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorComparisonEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 3);
  CHECK(instructions.back().op == primec::IrOpcode::CmpLtI32);
}

TEST_CASE("ir lowerer comparison helper lowers logical and short-circuit") {
  primec::Expr left;
  left.setKind(primec::Expr::Kind::BoolLiteral);
  left.boolValue = true;
  primec::Expr right;
  right.setKind(primec::Expr::Kind::BoolLiteral);
  right.boolValue = false;
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("and");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitComparisonOperatorExpr(
      expr,
      {},
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back({primec::IrOpcode::PushI32, arg.boolValue ? 1u : 0u});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Bool;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&](primec::ir_lowerer::LocalInfo::ValueKind kind, bool equals) {
        if (kind != primec::ir_lowerer::LocalInfo::ValueKind::Bool &&
            kind != primec::ir_lowerer::LocalInfo::ValueKind::Int32) {
          return false;
        }
        instructions.push_back({primec::IrOpcode::PushI32, 0});
        instructions.push_back({equals ? primec::IrOpcode::CmpEqI32 : primec::IrOpcode::CmpNeI32, 0});
        return true;
      },
      []() { return 0; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorComparisonEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 9);
  CHECK(instructions[3].op == primec::IrOpcode::JumpIfZero);
  CHECK(instructions[3].imm == 8);
  CHECK(instructions[7].op == primec::IrOpcode::Jump);
  CHECK(instructions[7].imm == 9);
  CHECK(instructions[8].op == primec::IrOpcode::PushI32);
  CHECK(instructions[8].imm == 0);
}

TEST_CASE("ir lowerer comparison helper rejects ordered string comparisons") {
  // equal()/not_equal() on two strings is handled (see
  // "ir lowerer comparison helper lowers string equality byte-by-byte"
  // below) - only ordering comparisons (no stdlib string ordering helper
  // exists) still hit this rejection.
  primec::Expr left;
  left.setKind(primec::Expr::Kind::StringLiteral);
  left.setStringValue("\"a\"");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::StringLiteral);
  right.setStringValue("\"b\"");
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("less_than");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitComparisonOperatorExpr(
      expr,
      {},
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back({primec::IrOpcode::PushI64, 0});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::String;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind, bool) { return true; },
      []() { return 0; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorComparisonEmitResult::Error);
  CHECK(error == "native backend does not support string comparisons");
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer comparison helper rejects mixed string/numeric equal operands") {
  primec::Expr left;
  left.setKind(primec::Expr::Kind::StringLiteral);
  left.setStringValue("\"a\"");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Literal);
  right.setLiteralValue(1);
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("equal");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitComparisonOperatorExpr(
      expr,
      {},
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back({primec::IrOpcode::PushI64, 0});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        return arg.kind() == primec::Expr::Kind::StringLiteral
                   ? primec::ir_lowerer::LocalInfo::ValueKind::String
                   : primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind, bool) { return true; },
      []() { return 0; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorComparisonEmitResult::Error);
  CHECK(error == "native backend does not support string comparisons");
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer comparison helper lowers string equality byte-by-byte") {
  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("a");
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Name);
  right.setName("b");
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("equal");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 100;
  int emitCount = 0;
  auto result = primec::ir_lowerer::emitComparisonOperatorExpr(
      expr,
      {},
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        ++emitCount;
        instructions.push_back({primec::IrOpcode::PushI64, 0});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::String;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind, bool) { return true; },
      [&]() { return nextLocal++; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorComparisonEmitResult::Handled);
  CHECK(error.empty());
  // self, other, count(self), count(other), and the byte-compare's
  // at(self,i) and at(other,i) (the bytes compare with the i32 inequality
  // the helper pushes itself) each go through the real emitExpr callback
  // (6 total).
  CHECK(emitCount == 6);
  CHECK_FALSE(instructions.empty());
  // Ends by leaving the boolean result on the stack via a LoadLocal of the
  // result local this helper allocates last in its four-temp-local sequence
  // (self=100, other=101, limit=102, result=103, index=104).
  CHECK(instructions.back().op == primec::IrOpcode::LoadLocal);
  CHECK(instructions.back().imm == 103);
}

TEST_CASE("ir lowerer comparison helper ignores non comparison calls") {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("plus");

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  auto result = primec::ir_lowerer::emitComparisonOperatorExpr(
      expr,
      {},
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind, bool) { return true; },
      []() { return 0; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorComparisonEmitResult::NotHandled);
  CHECK(error.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer saturate helper emits is_nan predicate opcode") {
  primec::Expr arg;
  arg.setKind(primec::Expr::Kind::FloatLiteral);
  arg.setFloatValue("1.0");
  arg.floatWidth = 32;
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("is_nan");
  expr.mutableArgs() = {arg};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitSaturateRoundingRootsOperatorExpr(
      expr,
      {},
      true,
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back({primec::IrOpcode::PushF32, 0});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Float32;
      },
      [&]() { return nextLocal++; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorSaturateRoundingRootsEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 5);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[4].op == primec::IrOpcode::CmpNeF32);
}

TEST_CASE("ir lowerer saturate helper rejects bool saturate operand") {
  primec::Expr arg;
  arg.setKind(primec::Expr::Kind::BoolLiteral);
  arg.boolValue = true;
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("saturate");
  expr.mutableArgs() = {arg};

  std::vector<primec::IrInstruction> instructions;
  bool emitted = false;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitSaturateRoundingRootsOperatorExpr(
      expr,
      {},
      true,
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        emitted = true;
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Bool;
      },
      [&]() { return nextLocal++; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorSaturateRoundingRootsEmitResult::Error);
  CHECK(error == "saturate requires numeric argument");
  CHECK_FALSE(emitted);
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer saturate helper ignores non saturate builtins") {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("plus");

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitSaturateRoundingRootsOperatorExpr(
      expr,
      {},
      true,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&]() { return nextLocal++; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorSaturateRoundingRootsEmitResult::NotHandled);
  CHECK(error.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer clamp helper emits radians multiply opcode") {
  primec::Expr arg;
  arg.setKind(primec::Expr::Kind::FloatLiteral);
  arg.setFloatValue("1.0");
  arg.floatWidth = 64;
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("radians");
  expr.mutableArgs() = {arg};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitClampMinMaxTrigOperatorExpr(
      expr,
      {},
      true,
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back({primec::IrOpcode::PushF64, 0});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Float64;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&]() { return nextLocal++; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorClampMinMaxTrigEmitResult::Handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 3);
  CHECK(instructions.back().op == primec::IrOpcode::MulF64);
}

TEST_CASE("ir lowerer clamp helper rejects mixed signed unsigned clamp args") {
  primec::Expr value;
  value.setKind(primec::Expr::Kind::Literal);
  value.setLiteralValue(1);
  value.isUnsigned = true;
  primec::Expr minValue;
  minValue.setKind(primec::Expr::Kind::Literal);
  minValue.setLiteralValue(0);
  primec::Expr maxValue;
  maxValue.setKind(primec::Expr::Kind::Literal);
  maxValue.setLiteralValue(2);
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("clamp");
  expr.mutableArgs() = {value, minValue, maxValue};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitClampMinMaxTrigOperatorExpr(
      expr,
      {},
      true,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&]() { return nextLocal++; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorClampMinMaxTrigEmitResult::Error);
  CHECK(error == "clamp requires numeric arguments of the same type");
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer clamp helper ignores non clamp builtins") {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("saturate");

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitClampMinMaxTrigOperatorExpr(
      expr,
      {},
      true,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&]() { return nextLocal++; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorClampMinMaxTrigEmitResult::NotHandled);
  CHECK(error.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer arc helper emits exp2 float multiply opcode") {
  primec::Expr arg;
  arg.setKind(primec::Expr::Kind::FloatLiteral);
  arg.setFloatValue("1.0");
  arg.floatWidth = 64;
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("exp2");
  expr.mutableArgs() = {arg};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitArcHyperbolicOperatorExpr(
      expr,
      {},
      true,
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back({primec::IrOpcode::PushF64, 0});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Float64;
      },
      [&]() { return nextLocal++; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorArcHyperbolicEmitResult::Handled);
  CHECK(error.empty());
  CHECK(instructions.size() > 10);
  CHECK(std::any_of(instructions.begin(),
                    instructions.end(),
                    [](const primec::IrInstruction &inst) { return inst.op == primec::IrOpcode::MulF64; }));
}

TEST_CASE("ir lowerer arc helper rejects non-float arc operands") {
  primec::Expr arg;
  arg.setKind(primec::Expr::Kind::BoolLiteral);
  arg.boolValue = true;
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("asin");
  expr.mutableArgs() = {arg};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitArcHyperbolicOperatorExpr(
      expr,
      {},
      true,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Bool;
      },
      [&]() { return nextLocal++; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorArcHyperbolicEmitResult::Error);
  CHECK(error == "asin requires float argument");
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer arc helper ignores non arc builtins") {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("clamp");

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitArcHyperbolicOperatorExpr(
      expr,
      {},
      true,
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&]() { return nextLocal++; },
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorArcHyperbolicEmitResult::NotHandled);
  CHECK(error.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer pow helper emits integer multiply opcode") {
  primec::Expr base;
  base.setKind(primec::Expr::Kind::Literal);
  base.setLiteralValue(2);
  primec::Expr exponent;
  exponent.setKind(primec::Expr::Kind::Literal);
  exponent.setLiteralValue(3);
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("pow");
  expr.mutableArgs() = {base, exponent};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitPowAbsSignOperatorExpr(
      expr,
      {},
      true,
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back(
            {primec::IrOpcode::PushI32, static_cast<uint64_t>(arg.literalValue())});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&]() { return nextLocal++; },
      []() {},
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorPowAbsSignEmitResult::Handled);
  CHECK(error.empty());
  CHECK(std::any_of(instructions.begin(),
                    instructions.end(),
                    [](const primec::IrInstruction &inst) { return inst.op == primec::IrOpcode::MulI32; }));
}

TEST_SUITE_END();
