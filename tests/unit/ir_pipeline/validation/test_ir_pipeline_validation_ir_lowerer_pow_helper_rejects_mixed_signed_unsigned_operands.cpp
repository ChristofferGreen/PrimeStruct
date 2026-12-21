#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer pow helper rejects mixed signed unsigned operands") {
  primec::Expr left;
  left.setKind(primec::Expr::Kind::Literal);
  left.setLiteralValue(1);
  left.isUnsigned = true;
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Literal);
  right.setLiteralValue(2);
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("pow");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitPowAbsSignOperatorExpr(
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
      []() {},
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorPowAbsSignEmitResult::Error);
  CHECK(error == "pow requires numeric arguments of the same type");
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer pow helper ignores non pow/abs/sign builtins") {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("clamp");

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitPowAbsSignOperatorExpr(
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
      []() {},
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorPowAbsSignEmitResult::NotHandled);
  CHECK(error.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer conversions helper emits float conversion opcode") {
  primec::Expr arg;
  arg.setKind(primec::Expr::Kind::Literal);
  arg.setLiteralValue(7);
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("convert");
  expr.mutableTemplateArgs() = {"f32"};
  expr.mutableArgs() = {arg};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  bool handled = false;
  int32_t nextLocal = 0;
  const bool ok = primec::ir_lowerer::emitConversionsAndCallsOperatorExpr(
      expr,
      {},
      nextLocal,
      [&](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back(
            {primec::IrOpcode::PushI32, static_cast<uint64_t>(valueExpr.literalValue())});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind, bool) { return true; },
      [&]() { return nextLocal++; },
      []() {},
      []() {},
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         int32_t &,
         size_t &) { return false; },
      [](const std::string &typeName) {
        if (typeName == "f32") {
          return primec::ir_lowerer::LocalInfo::ValueKind::Float32;
        }
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const std::string &, std::string &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const std::string &, const std::string &, std::string &) { return false; },
      [](const std::string &, int32_t &) { return false; },
      [](const std::string &, const std::string &, int32_t &, int32_t &, std::string &) {
        return false;
      },
      [](int32_t, int32_t, int32_t) { return false; },
      instructions,
      handled,
      error);

  CHECK(ok);
  CHECK(handled);
  CHECK(error.empty());
  CHECK(std::any_of(instructions.begin(),
                    instructions.end(),
                    [](const primec::IrInstruction &inst) { return inst.op == primec::IrOpcode::ConvertI32ToF32; }));
}

TEST_CASE("ir lowerer conversions helper lowers alloc intrinsic to heap alloc") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Literal);
  countExpr.intWidth = 32;
  countExpr.setLiteralValue(3);

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("/std/intrinsics/memory/alloc");
  expr.mutableTemplateArgs() = {"Pair"};
  expr.mutableArgs() = {countExpr};
  expr.setNamespacePrefix("/pkg");

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  bool handled = false;
  int32_t nextLocal = 0;
  const bool ok = primec::ir_lowerer::emitConversionsAndCallsOperatorExpr(
      expr,
      {},
      nextLocal,
      [&](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back(
            {primec::IrOpcode::PushI32, static_cast<uint64_t>(valueExpr.literalValue())});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
        if (valueExpr.kind() == primec::Expr::Kind::Literal) {
          return ValueKind::Int32;
        }
        return ValueKind::Unknown;
      },
      [](ValueKind, bool) { return true; },
      [&]() { return nextLocal++; },
      []() {},
      []() {},
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         int32_t &,
         size_t &) { return false; },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const std::string &, std::string &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const std::string &typeName,
         const std::string &namespacePrefix,
         std::string &resolvedOut) {
        if (typeName == "Pair" && namespacePrefix == "/pkg") {
          resolvedOut = "/pkg/Pair";
          return true;
        }
        return false;
      },
      [](const std::string &structTypeName, int32_t &slotCount) {
        if (structTypeName == "/pkg/Pair") {
          slotCount = 2;
          return true;
        }
        return false;
      },
      [](const std::string &, const std::string &, int32_t &, int32_t &, std::string &) {
        return false;
      },
      [](int32_t, int32_t, int32_t) { return false; },
      instructions,
      handled,
      error);

  CHECK(ok);
  CHECK(handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 4);
  CHECK(instructions[0].op == primec::IrOpcode::PushI32);
  CHECK(instructions[0].imm == 3);
  CHECK(instructions[1].op == primec::IrOpcode::PushI32);
  CHECK(instructions[1].imm == 2);
  CHECK(instructions[2].op == primec::IrOpcode::MulI32);
  CHECK(instructions[3].op == primec::IrOpcode::HeapAlloc);
}

TEST_CASE("ir lowerer conversions helper lowers free intrinsic to heap free") {
  primec::Expr pointerExpr;
  pointerExpr.setKind(primec::Expr::Kind::Name);
  pointerExpr.setName("ptr");

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("/std/intrinsics/memory/free");
  expr.mutableArgs() = {pointerExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.index = 4;
  locals.emplace("ptr", pointerInfo);

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  bool handled = false;
  int32_t nextLocal = 0;
  const bool ok = primec::ir_lowerer::emitConversionsAndCallsOperatorExpr(
      expr,
      locals,
      nextLocal,
      [&](const primec::ir_lowerer::HirExprView &valueExpr,
          const primec::ir_lowerer::LocalMap &localsIn) {
        if (valueExpr.kind() != primec::Expr::Kind::Name) {
          return false;
        }
        const auto it = localsIn.find(valueExpr.name());
        if (it == localsIn.end()) {
          return false;
        }
        instructions.push_back({primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind, bool) { return true; },
      [&]() { return nextLocal++; },
      []() {},
      []() {},
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         int32_t &,
         size_t &) { return false; },
      [](const std::string &) { return primec::ir_lowerer::LocalInfo::ValueKind::Unknown; },
      [](const std::string &, std::string &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const std::string &, const std::string &, std::string &) { return false; },
      [](const std::string &, int32_t &) { return false; },
      [](const std::string &, const std::string &, int32_t &, int32_t &, std::string &) {
        return false;
      },
      [](int32_t, int32_t, int32_t) { return false; },
      instructions,
      handled,
      error);

  CHECK(ok);
  CHECK(handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 4);
  CHECK(instructions[1].op == primec::IrOpcode::HeapFree);
}

TEST_CASE("ir lowerer conversions helper lowers realloc intrinsic to heap realloc") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr pointerExpr;
  pointerExpr.setKind(primec::Expr::Kind::Name);
  pointerExpr.setName("ptr");

  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Literal);
  countExpr.intWidth = 32;
  countExpr.setLiteralValue(3);

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("/std/intrinsics/memory/realloc");
  expr.mutableArgs() = {pointerExpr, countExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.index = 4;
  pointerInfo.structTypeName = "/pkg/Pair";
  locals.emplace("ptr", pointerInfo);

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  bool handled = false;
  int32_t nextLocal = 0;
  const bool ok = primec::ir_lowerer::emitConversionsAndCallsOperatorExpr(
      expr,
      locals,
      nextLocal,
      [&](const primec::ir_lowerer::HirExprView &valueExpr,
          const primec::ir_lowerer::LocalMap &localsIn) {
        if (valueExpr.kind() == primec::Expr::Kind::Name) {
          auto it = localsIn.find(valueExpr.name());
          if (it == localsIn.end()) {
            return false;
          }
          instructions.push_back({primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
          return true;
        }
        instructions.push_back(
            {primec::IrOpcode::PushI32, static_cast<uint64_t>(valueExpr.literalValue())});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
        if (valueExpr.kind() == primec::Expr::Kind::Literal) {
          return ValueKind::Int32;
        }
        return ValueKind::Unknown;
      },
      [](ValueKind, bool) { return true; },
      [&]() { return nextLocal++; },
      []() {},
      []() {},
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         int32_t &,
         size_t &) { return false; },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const std::string &, std::string &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const std::string &typeName,
         const std::string &namespacePrefix,
         std::string &resolvedOut) {
        if (typeName == "Pair" && namespacePrefix == "/pkg") {
          resolvedOut = "/pkg/Pair";
          return true;
        }
        return false;
      },
      [](const std::string &structTypeName, int32_t &slotCount) {
        if (structTypeName == "/pkg/Pair") {
          slotCount = 2;
          return true;
        }
        return false;
      },
      [](const std::string &, const std::string &, int32_t &, int32_t &, std::string &) {
        return false;
      },
      [](int32_t, int32_t, int32_t) { return false; },
      instructions,
      handled,
      error);

  CHECK(ok);
  CHECK(handled);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 5);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 4);
  CHECK(instructions[1].op == primec::IrOpcode::PushI32);
  CHECK(instructions[1].imm == 3);
  CHECK(instructions[2].op == primec::IrOpcode::PushI32);
  CHECK(instructions[2].imm == 2);
  CHECK(instructions[3].op == primec::IrOpcode::MulI32);
  CHECK(instructions[4].op == primec::IrOpcode::HeapRealloc);
}

TEST_CASE("ir lowerer conversions helper sizes memory pointer arithmetic from semantic facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo stalePointer;
  stalePointer.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  stalePointer.index = 4;
  stalePointer.structTypeName = "/pkg/StalePair";
  locals.emplace("ptr", stalePointer);
  locals.emplace("autoPtr", stalePointer);

  primec::SemanticProgram semanticProgram;
  auto internType = [&](const std::string &typeText) {
    return primec::semanticProgramInternCallTargetString(semanticProgram, typeText);
  };
  auto addBindingFact = [&](uint64_t semanticNodeId, std::string name, std::string typeText) {
    const std::size_t factIndex = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
        .name = name,
        .bindingTypeText = "Pointer<StalePair>",
        .semanticNodeId = semanticNodeId,
        .bindingTypeTextId = internType(typeText),
    });
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr[semanticNodeId] = factIndex;
  };
  auto addLocalAutoFact = [&](uint64_t semanticNodeId, std::string name, std::string typeText) {
    const std::size_t factIndex = semanticProgram.localAutoFacts.size();
    semanticProgram.localAutoFacts.push_back(primec::SemanticProgramLocalAutoFact{
        .bindingName = name,
        .bindingTypeText = "Pointer<StalePair>",
        .semanticNodeId = semanticNodeId,
        .bindingTypeTextId = internType(typeText),
    });
    semanticProgram.publishedRoutingLookups.localAutoFactIndicesByExpr[semanticNodeId] = factIndex;
  };
  auto addQueryFact = [&](uint64_t semanticNodeId, std::string typeText) {
    const std::size_t factIndex = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
        .callName = "makePtr",
        .queryTypeText = "Pointer<StalePair>",
        .bindingTypeText = "Pointer<StalePair>",
        .semanticNodeId = semanticNodeId,
        .queryTypeTextId = internType(typeText),
        .bindingTypeTextId = internType(typeText),
    });
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr[semanticNodeId] = factIndex;
  };
  addBindingFact(3301, "ptr", "Pointer<Pair>");
  addBindingFact(3302, "ptr", "i32");
  addLocalAutoFact(3303, "autoPtr", "Reference<AutoPair>");
  addQueryFact(3304, "Pointer<QueryPair>");
  const primec::ir_lowerer::SemanticProductTargetAdapter semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  auto makePointerName = [](std::string name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.setNamespacePrefix("/pkg");
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };
  auto makePointerCall = [](uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("makePtr");
    expr.setNamespacePrefix("/pkg");
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };
  auto emitAtUnsafe = [&](primec::Expr pointerExpr) {
    primec::Expr indexExpr;
    indexExpr.setKind(primec::Expr::Kind::Literal);
    indexExpr.intWidth = 32;
    indexExpr.setLiteralValue(1);

    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("/std/intrinsics/memory/at_unsafe");
    expr.mutableArgs() = {pointerExpr, indexExpr};

    std::vector<primec::IrInstruction> instructions;
    std::string error;
    bool handled = false;
    int32_t nextLocal = 0;
    const bool ok = primec::ir_lowerer::emitConversionsAndCallsOperatorExpr(
        expr,
        locals,
        nextLocal,
        [&](const primec::ir_lowerer::HirExprView &valueExpr,
            const primec::ir_lowerer::LocalMap &localsIn) {
          if (valueExpr.kind() == primec::Expr::Kind::Name) {
            auto it = localsIn.find(valueExpr.name());
            if (it == localsIn.end()) {
              return false;
            }
            instructions.push_back({primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
            return true;
          }
          if (valueExpr.kind() == primec::Expr::Kind::Call) {
            instructions.push_back({primec::IrOpcode::PushI64, 100});
            return true;
          }
          instructions.push_back(
              {primec::IrOpcode::PushI32, static_cast<uint64_t>(valueExpr.literalValue())});
          return true;
        },
        [](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
          return valueExpr.kind() == primec::Expr::Kind::Literal ? ValueKind::Int32
                                                                 : ValueKind::Unknown;
        },
        [](ValueKind, bool) { return true; },
        [&]() { return nextLocal++; },
        []() {},
        []() {},
        [](const primec::ir_lowerer::HirExprView &,
           const primec::ir_lowerer::LocalMap &,
           int32_t &,
           size_t &) { return false; },
        [](const std::string &) { return ValueKind::Unknown; },
        [](const std::string &, std::string &) { return false; },
        [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
          return std::string();
        },
        [](const std::string &typeName,
           const std::string &namespacePrefix,
           std::string &resolvedOut) {
          if (namespacePrefix != "/pkg") {
            return false;
          }
          if (typeName == "Pair" || typeName == "AutoPair" || typeName == "QueryPair" ||
              typeName == "StalePair") {
            resolvedOut = "/pkg/" + typeName;
            return true;
          }
          return false;
        },
        [](const std::string &structTypeName, int32_t &slotCount) {
          if (structTypeName == "/pkg/Pair") {
            slotCount = 2;
            return true;
          }
          if (structTypeName == "/pkg/AutoPair") {
            slotCount = 3;
            return true;
          }
          if (structTypeName == "/pkg/QueryPair") {
            slotCount = 4;
            return true;
          }
          if (structTypeName == "/pkg/StalePair") {
            slotCount = 7;
            return true;
          }
          return false;
        },
        [](const std::string &, const std::string &, int32_t &, int32_t &, std::string &) {
          return false;
        },
        [](const std::string &, const std::string &, primec::ir_lowerer::LayoutFieldBinding &) {
          return false;
        },
        [](int32_t, int32_t, int32_t) { return false; },
        instructions,
        handled,
        error,
        [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
          return nullptr;
        });
    CHECK(ok);
    CHECK(handled);
    CHECK(error.empty());
    return instructions;
  };
  auto hasScaleImmediate = [](const std::vector<primec::IrInstruction> &instructions,
                              uint64_t expectedImmediate) {
    return std::any_of(instructions.begin(), instructions.end(), [&](const primec::IrInstruction &inst) {
      return inst.op == primec::IrOpcode::PushI32 && inst.imm == expectedImmediate;
    });
  };

  CHECK(hasScaleImmediate(emitAtUnsafe(makePointerName("ptr", 3301)), 32));
  CHECK(hasScaleImmediate(emitAtUnsafe(makePointerName("autoPtr", 3303)), 48));
  CHECK(hasScaleImmediate(emitAtUnsafe(makePointerCall(3304)), 64));
  CHECK(hasScaleImmediate(emitAtUnsafe(makePointerName("ptr", 3302)), 16));
  CHECK(hasScaleImmediate(emitAtUnsafe(makePointerName("ptr", 0)), 112));
}

TEST_CASE("ir lowerer conversions helper lowers checked memory at intrinsic to bounded pointer arithmetic") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr pointerExpr;
  pointerExpr.setKind(primec::Expr::Kind::Name);
  pointerExpr.setName("ptr");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);

  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Literal);
  countExpr.intWidth = 32;
  countExpr.setLiteralValue(2);

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("/std/intrinsics/memory/at");
  expr.mutableArgs() = {pointerExpr, indexExpr, countExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.index = 4;
  pointerInfo.structTypeName = "/pkg/Pair";
  locals.emplace("ptr", pointerInfo);

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  bool handled = false;
  int32_t nextLocal = 0;
  const bool ok = primec::ir_lowerer::emitConversionsAndCallsOperatorExpr(
      expr,
      locals,
      nextLocal,
      [&](const primec::ir_lowerer::HirExprView &valueExpr,
          const primec::ir_lowerer::LocalMap &localsIn) {
        if (valueExpr.kind() == primec::Expr::Kind::Name) {
          auto it = localsIn.find(valueExpr.name());
          if (it == localsIn.end()) {
            return false;
          }
          instructions.push_back({primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
          return true;
        }
        instructions.push_back(
            {primec::IrOpcode::PushI32, static_cast<uint64_t>(valueExpr.literalValue())});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
        return valueExpr.kind() == primec::Expr::Kind::Literal ? ValueKind::Int32
                                                               : ValueKind::Unknown;
      },
      [](ValueKind, bool) { return true; },
      [&]() { return nextLocal++; },
      [&]() {
        instructions.push_back(
            {primec::IrOpcode::PrintString, primec::encodePrintStringImm(0, primec::encodePrintFlags(true, true))});
      },
      []() {},
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         int32_t &,
         size_t &) { return false; },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const std::string &, std::string &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const std::string &typeName,
         const std::string &namespacePrefix,
         std::string &resolvedOut) {
        if (typeName == "Pair" && namespacePrefix == "/pkg") {
          resolvedOut = "/pkg/Pair";
          return true;
        }
        return false;
      },
      [](const std::string &structTypeName, int32_t &slotCount) {
        if (structTypeName == "/pkg/Pair") {
          slotCount = 2;
          return true;
        }
        return false;
      },
      [](const std::string &, const std::string &, int32_t &, int32_t &, std::string &) {
        return false;
      },
      [](int32_t, int32_t, int32_t) { return false; },
      instructions,
      handled,
      error);

  CHECK(ok);
  CHECK(handled);
  CHECK(error.empty());
  CHECK(std::any_of(instructions.begin(),
                    instructions.end(),
                    [](const primec::IrInstruction &inst) { return inst.op == primec::IrOpcode::CmpLtI32; }));
  CHECK(std::any_of(instructions.begin(),
                    instructions.end(),
                    [](const primec::IrInstruction &inst) { return inst.op == primec::IrOpcode::CmpGeI32; }));
  CHECK(std::any_of(instructions.begin(),
                    instructions.end(),
                    [](const primec::IrInstruction &inst) { return inst.op == primec::IrOpcode::JumpIfZero; }));
  CHECK(std::any_of(instructions.begin(), instructions.end(), [](const primec::IrInstruction &inst) {
    return inst.op == primec::IrOpcode::PushI32 && inst.imm == 32;
  }));
  CHECK(std::any_of(instructions.begin(),
                    instructions.end(),
                    [](const primec::IrInstruction &inst) { return inst.op == primec::IrOpcode::MulI32; }));
  CHECK(std::any_of(instructions.begin(),
                    instructions.end(),
                    [](const primec::IrInstruction &inst) { return inst.op == primec::IrOpcode::AddI64; }));
}

TEST_CASE("ir lowerer conversions helper lowers unchecked memory at intrinsic to raw pointer arithmetic") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr pointerExpr;
  pointerExpr.setKind(primec::Expr::Kind::Name);
  pointerExpr.setName("ptr");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("/std/intrinsics/memory/at_unsafe");
  expr.mutableArgs() = {pointerExpr, indexExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.index = 4;
  pointerInfo.structTypeName = "/pkg/Pair";
  locals.emplace("ptr", pointerInfo);

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  bool handled = false;
  int32_t nextLocal = 0;
  const bool ok = primec::ir_lowerer::emitConversionsAndCallsOperatorExpr(
      expr,
      locals,
      nextLocal,
      [&](const primec::ir_lowerer::HirExprView &valueExpr,
          const primec::ir_lowerer::LocalMap &localsIn) {
        if (valueExpr.kind() == primec::Expr::Kind::Name) {
          auto it = localsIn.find(valueExpr.name());
          if (it == localsIn.end()) {
            return false;
          }
          instructions.push_back({primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
          return true;
        }
        instructions.push_back(
            {primec::IrOpcode::PushI32, static_cast<uint64_t>(valueExpr.literalValue())});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
        return valueExpr.kind() == primec::Expr::Kind::Literal ? ValueKind::Int32
                                                               : ValueKind::Unknown;
      },
      [](ValueKind, bool) { return true; },
      [&]() { return nextLocal++; },
      []() {},
      []() {},
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         int32_t &,
         size_t &) { return false; },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const std::string &, std::string &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const std::string &typeName,
         const std::string &namespacePrefix,
         std::string &resolvedOut) {
        if (typeName == "Pair" && namespacePrefix == "/pkg") {
          resolvedOut = "/pkg/Pair";
          return true;
        }
        return false;
      },
      [](const std::string &structTypeName, int32_t &slotCount) {
        if (structTypeName == "/pkg/Pair") {
          slotCount = 2;
          return true;
        }
        return false;
      },
      [](const std::string &, const std::string &, int32_t &, int32_t &, std::string &) {
        return false;
      },
      [](int32_t, int32_t, int32_t) { return false; },
      instructions,
      handled,
      error);

  CHECK(ok);
  CHECK(handled);
  CHECK(error.empty());
  CHECK_FALSE(std::any_of(instructions.begin(), instructions.end(), [](const primec::IrInstruction &inst) {
    return inst.op == primec::IrOpcode::CmpLtI32 || inst.op == primec::IrOpcode::CmpGeI32;
  }));
  CHECK(std::any_of(instructions.begin(), instructions.end(), [](const primec::IrInstruction &inst) {
    return inst.op == primec::IrOpcode::PushI32 && inst.imm == 32;
  }));
  CHECK(std::any_of(instructions.begin(),
                    instructions.end(),
                    [](const primec::IrInstruction &inst) { return inst.op == primec::IrOpcode::MulI32; }));
  CHECK(std::any_of(instructions.begin(),
                    instructions.end(),
                    [](const primec::IrInstruction &inst) { return inst.op == primec::IrOpcode::AddI64; }));
}

TEST_CASE("ir lowerer conversions helper emits vector record from layout fields") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr argA;
  argA.setKind(primec::Expr::Kind::Literal);
  argA.intWidth = 32;
  argA.setLiteralValue(11);

  primec::Expr argB;
  argB.setKind(primec::Expr::Kind::Literal);
  argB.intWidth = 32;
  argB.setLiteralValue(22);

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("vector");
  expr.mutableTemplateArgs() = {"i32"};
  expr.mutableArgs() = {argA, argB};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  bool handled = false;
  int32_t nextLocal = 5;
  const bool ok = primec::ir_lowerer::emitConversionsAndCallsOperatorExpr(
      expr,
      {},
      nextLocal,
      [&](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back(
            {primec::IrOpcode::PushI32, static_cast<uint64_t>(valueExpr.literalValue())});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
        if (valueExpr.kind() == primec::Expr::Kind::Literal) {
          return ValueKind::Int32;
        }
        return ValueKind::Unknown;
      },
      [](ValueKind, bool) { return true; },
      [&]() { return nextLocal++; },
      []() {},
      []() {},
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         int32_t &,
         size_t &) { return false; },
      [](const std::string &typeName) {
        if (typeName == "i32") {
          return ValueKind::Int32;
        }
        return ValueKind::Unknown;
      },
      [](const std::string &, std::string &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return std::string();
      },
      [](const std::string &, const std::string &, std::string &) { return false; },
      [](const std::string &, int32_t &) { return false; },
      [](const std::string &structTypeName,
         const std::string &fieldName,
         int32_t &slotOffset,
         int32_t &slotCount,
         std::string &fieldStructPath) {
        if (structTypeName != "/std/collections/vector") {
          return false;
        }
        if (fieldName == "count") {
          slotOffset = 0;
        } else if (fieldName == "capacity") {
          slotOffset = 1;
        } else if (fieldName == "data") {
          slotOffset = 2;
        } else {
          return false;
        }
        slotCount = 1;
        fieldStructPath.clear();
        return true;
      },
      [](int32_t, int32_t, int32_t) { return false; },
      instructions,
      handled,
      error);

  CHECK(ok);
  CHECK(handled);
  CHECK(error.empty());
  CHECK(nextLocal == 8);
  REQUIRE(instructions.size() == 18);
  CHECK(instructions[0].op == primec::IrOpcode::PushI32);
  CHECK(instructions[0].imm == 2);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 5);
  CHECK(instructions[2].op == primec::IrOpcode::PushI32);
  CHECK(instructions[2].imm == 2);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 6);
  CHECK(instructions[4].op == primec::IrOpcode::PushI32);
  CHECK(instructions[4].imm == 1024);
  CHECK(instructions[5].op == primec::IrOpcode::HeapAlloc);
  CHECK(instructions[6].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[6].imm == 7);
  CHECK(instructions[7].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[7].imm == 7);
  CHECK(instructions[8].op == primec::IrOpcode::PushI32);
  CHECK(instructions[8].imm == 11);
  CHECK(instructions[9].op == primec::IrOpcode::StoreIndirect);
  CHECK(instructions[10].op == primec::IrOpcode::Pop);
  CHECK(instructions[11].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[11].imm == 7);
  CHECK(instructions[12].op == primec::IrOpcode::PushI64);
  CHECK(instructions[12].imm == primec::IrSlotBytes);
  CHECK(instructions[13].op == primec::IrOpcode::AddI64);
  CHECK(instructions[14].op == primec::IrOpcode::PushI32);
  CHECK(instructions[14].imm == 22);
  CHECK(instructions[15].op == primec::IrOpcode::StoreIndirect);
  CHECK(instructions[16].op == primec::IrOpcode::Pop);
  CHECK(instructions[17].op == primec::IrOpcode::AddressOfLocal);
  CHECK(instructions[17].imm == 5);
}

TEST_CASE("ir lowerer vector record materialization uses layout helpers") {
  auto readText = [](const std::filesystem::path &path) {
    std::ifstream file(path);
    CHECK(file.is_open());
    if (!file.is_open()) {
      return std::string{};
    }
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
  };

  const std::filesystem::path repoRoot = std::filesystem::exists(std::filesystem::path(
                                             "compiler/sema/src/validator/SemanticsValidator.cpp"))
                                             ? std::filesystem::path(".")
                                             : std::filesystem::path("..");
  const std::string collectionMutation =
      readText(repoRoot / "compiler" / "ir" / "lowerer" / "operators" /
               "IrLowererOperatorCollectionMutationHelpers.cpp");
  const std::string inlineCalls = readText(repoRoot / "compiler" / "ir" / "lowerer" / "inline" /
                                           "IrLowererLowerInlineCalls.cpp") +
                                  readText(repoRoot / "compiler" / "ir" / "lowerer" / "inline" /
                                           "IrLowererInlineBuiltinHelperCalls.cpp") +
                                  readText(repoRoot / "compiler" / "ir" / "lowerer" / "inline" /
                                           "IrLowererInlineExpansion.cpp") +
                                  readText(repoRoot / "compiler" / "ir" / "lowerer" / "inline" /
                                           "IrLowererInlineParameterBinding.cpp");

  CHECK(collectionMutation.find("nextLocal += 8") == std::string::npos);
  CHECK(inlineCalls.find("nextLocal += 4") == std::string::npos);
  CHECK(collectionMutation.find("emitExperimentalVectorHeader") ==
        std::string::npos);
  CHECK(collectionMutation.find("resolveVectorRecordFieldSlotsFromFields") !=
        std::string::npos);
  CHECK(inlineCalls.find("resolveVectorRecordFieldSlotsFromLayout") !=
        std::string::npos);
}

TEST_CASE("ir lowerer pow helper emits ConvertI64ToU8 for u8 operands") {
  primec::Expr left;
  left.setKind(primec::Expr::Kind::Literal);
  left.setLiteralValue(2);
  left.intWidth = 8;
  left.isUnsigned = true;
  primec::Expr right;
  right.setKind(primec::Expr::Kind::Literal);
  right.setLiteralValue(8);
  right.intWidth = 8;
  right.isUnsigned = true;
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("pow");
  expr.mutableArgs() = {left, right};

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  int32_t nextLocal = 0;
  auto result = primec::ir_lowerer::emitPowAbsSignOperatorExpr(
      expr,
      {},
      true,
      [&](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back(
            {primec::IrOpcode::PushI64, static_cast<uint64_t>(valueExpr.literalValue())});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::UInt8;
      },
      [](primec::ir_lowerer::LocalInfo::ValueKind leftKind,
         primec::ir_lowerer::LocalInfo::ValueKind rightKind) {
        return (leftKind == rightKind) ? leftKind
                                       : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [&]() { return nextLocal++; },
      []() {},
      instructions,
      error);

  CHECK(result == primec::ir_lowerer::OperatorPowAbsSignEmitResult::Handled);
  CHECK(error.empty());
  CHECK(
      std::any_of(instructions.begin(), instructions.end(), [](const primec::IrInstruction &inst) {
        return inst.op == primec::IrOpcode::ConvertI64ToU8;
      }));
}

TEST_SUITE_END();
