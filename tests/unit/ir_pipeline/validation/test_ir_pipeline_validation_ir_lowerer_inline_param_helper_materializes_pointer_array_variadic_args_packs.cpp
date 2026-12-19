#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer inline param helper preserves generic pointer target metadata") {
  primec::Expr ptrParam = primec::validation_test_support::makeBindingNameExpr("ptr");

  primec::Expr valuesArg;
  valuesArg.setKind(primec::Expr::Kind::Name);
  valuesArg.setName("values");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo valuesInfo;
  valuesInfo.index = 12;
  valuesInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  valuesInfo.structTypeName = "/Token";
  valuesInfo.structSlotCount = 2;
  valuesInfo.targetsUninitializedStorage = true;
  callerLocals.emplace("values", valuesInfo);

  int32_t nextLocal = 4;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::ir_lowerer::emitInlineDefinitionCallParameters(
      primec::ir_lowerer::InlineDefinitionCallParameters{
          .callParams = {ptrParam},
          .orderedArgs = {&valuesArg},
          .packedArgs = {},
          .packedParamIndex = 1,
          .callerLocals = callerLocals,
          .nextLocal = nextLocal,
          .calleeLocals = calleeLocals,
          .inferCallParameterLocalInfo =
              [](const primec::ir_lowerer::HirExprView &,
                 primec::ir_lowerer::LocalInfo &infoOut,
                 std::string &) {
                infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
                infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
                return true;
              },
          .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .emitStringValueForCall = [](const primec::ir_lowerer::HirExprView &,
                                       const primec::ir_lowerer::LocalMap &,
                                       primec::ir_lowerer::LocalInfo::StringSource &,
                                       int32_t &,
                                       bool &) { return true; },
          .inferStructExprPath = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return std::string(); },
          .inferExprKind =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .resolveStructSlotLayout =
              [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return true; },
          .emitExpr =
              [&](const primec::ir_lowerer::HirExprView &expr,
                  const primec::ir_lowerer::LocalMap &) {
                CHECK(expr.name() == "values");
                instructions.push_back({primec::IrOpcode::LoadLocal, 12});
                return true;
              },
          .emitStructCopySlots = [](int32_t, int32_t, int32_t) { return true; },
          .allocTempLocal = []() { return 0; },
          .emitInstruction = [&](primec::IrOpcode op,
                                 uint64_t imm) { instructions.push_back({op, imm}); },
          .trackFileHandleLocal = [](int32_t) {},
          .error = error,
          .inferExprLocalInfo =
              [](const primec::ir_lowerer::HirExprView &expr,
                 const primec::ir_lowerer::LocalMap &locals,
                 primec::ir_lowerer::LocalInfo &infoOut,
                 std::string &) {
                auto localIt = locals.find(expr.name());
                if (localIt == locals.end()) {
                  return false;
                }
                infoOut = localIt->second;
                return true;
              }}));

  CHECK(error.empty());
  CHECK(nextLocal == 5);
  REQUIRE(calleeLocals.count("ptr") == 1u);
  const primec::ir_lowerer::LocalInfo &ptrInfo = calleeLocals.at("ptr");
  CHECK(ptrInfo.kind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(ptrInfo.structTypeName == "/Token");
  CHECK(ptrInfo.structSlotCount == 2);
  CHECK(ptrInfo.targetsUninitializedStorage);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 12u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 4u);
}

TEST_CASE("ir lowerer inline param helper materializes pointer array variadic args packs") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr firstArg;
  firstArg.setKind(primec::Expr::Kind::Name);
  firstArg.setName("left");
  primec::Expr secondArg;
  secondArg.setKind(primec::Expr::Kind::Name);
  secondArg.setName("right");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo leftInfo;
  leftInfo.index = 21;
  leftInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  leftInfo.pointerToArray = true;
  leftInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  callerLocals.emplace("left", leftInfo);

  primec::ir_lowerer::LocalInfo rightInfo = leftInfo;
  rightInfo.index = 22;
  callerLocals.emplace("right", rightInfo);

  int32_t nextLocal = 3;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::ir_lowerer::emitInlineDefinitionCallParameters(
      primec::ir_lowerer::InlineDefinitionCallParameters{
          .callParams = {valuesParam},
          .orderedArgs = {nullptr},
          .packedArgs = {&firstArg, &secondArg},
          .packedParamIndex = 0,
          .callerLocals = callerLocals,
          .nextLocal = nextLocal,
          .calleeLocals = calleeLocals,
          .inferCallParameterLocalInfo =
              [](const primec::ir_lowerer::HirExprView &,
                 primec::ir_lowerer::LocalInfo &infoOut,
                 std::string &) {
                infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
                infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
                infoOut.isArgsPack = true;
                infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
                infoOut.pointerToArray = true;
                return true;
              },
          .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .emitStringValueForCall = [](const primec::ir_lowerer::HirExprView &,
                                       const primec::ir_lowerer::LocalMap &,
                                       primec::ir_lowerer::LocalInfo::StringSource &,
                                       int32_t &,
                                       bool &) { return true; },
          .inferStructExprPath = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return std::string(); },
          .inferExprKind =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .resolveStructSlotLayout =
              [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return true; },
          .emitExpr = [](const primec::ir_lowerer::HirExprView &,
                         const primec::ir_lowerer::LocalMap &) { return true; },
          .emitStructCopySlots = [](int32_t, int32_t, int32_t) { return true; },
          .allocTempLocal = []() { return 0; },
          .emitInstruction = [&](primec::IrOpcode op,
                                 uint64_t imm) { instructions.push_back({op, imm}); },
          .trackFileHandleLocal = [](int32_t) {},
          .error = error}));

  CHECK(error.empty());
  CHECK(nextLocal == 7);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").isArgsPack);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(calleeLocals.at("values").pointerToArray);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 6u);
}

TEST_CASE("ir lowerer inline param helper aliases pure pointer to array variadic forwarding") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  sourceInfo.pointerToArray = true;
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 2;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::validation_test_support::emitInlineParamsInert(
      {valuesParam},
      {nullptr},
      {&spreadArg},
      0,
      callerLocals,
      nextLocal,
      calleeLocals,
      [](const primec::ir_lowerer::HirExprView &,
         primec::ir_lowerer::LocalInfo &infoOut,
         std::string &) {
        infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
        infoOut.pointerToArray = true;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 3);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(calleeLocals.at("values").pointerToArray);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 18u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 2u);
}

TEST_CASE("ir lowerer inline param helper materializes borrowed map variadic args packs") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr firstArg;
  firstArg.setKind(primec::Expr::Kind::Name);
  firstArg.setName("left");
  primec::Expr secondArg;
  secondArg.setKind(primec::Expr::Kind::Name);
  secondArg.setName("right");

  int32_t nextLocal = 3;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::validation_test_support::emitInlineParamsInert(
      {valuesParam},
      {nullptr},
      {&firstArg, &secondArg},
      0,
      {},
      nextLocal,
      calleeLocals,
      [](const primec::ir_lowerer::HirExprView &,
         primec::ir_lowerer::LocalInfo &infoOut,
         std::string &) {
        infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
        infoOut.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        return true;
      },
      instructions,
      error,
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        instructions.push_back(
            {primec::IrOpcode::LoadLocal, static_cast<uint64_t>(arg.name() == "left" ? 21 : 22)});
        return true;
      }));

  CHECK(error.empty());
  CHECK(nextLocal == 7);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").isArgsPack);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(primec::ir_lowerer::hasKeyValueKinds(calleeLocals.at("values")));
  CHECK(calleeLocals.at("values").keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(calleeLocals.at("values").keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 8u);
  CHECK(instructions[0].op == primec::IrOpcode::PushI32);
  CHECK(instructions[0].imm == 2u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 4u);
  CHECK(instructions[2].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[2].imm == 21u);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 5u);
  CHECK(instructions[4].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[4].imm == 22u);
  CHECK(instructions[5].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[5].imm == 6u);
  CHECK(instructions[6].op == primec::IrOpcode::AddressOfLocal);
  CHECK(instructions[6].imm == 4u);
  CHECK(instructions[7].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[7].imm == 3u);
}

TEST_CASE("ir lowerer inline param helper aliases pure borrowed map variadic forwarding") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  sourceInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 2;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::validation_test_support::emitInlineParamsInert(
      {valuesParam},
      {nullptr},
      {&spreadArg},
      0,
      callerLocals,
      nextLocal,
      calleeLocals,
      [](const primec::ir_lowerer::HirExprView &,
         primec::ir_lowerer::LocalInfo &infoOut,
         std::string &) {
        infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
        infoOut.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 3);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(primec::ir_lowerer::hasKeyValueKinds(calleeLocals.at("values")));
  CHECK(calleeLocals.at("values").keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(calleeLocals.at("values").keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 18u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 2u);
}

TEST_CASE("ir lowerer inline param helper materializes pointer map variadic args packs") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr firstArg;
  firstArg.setKind(primec::Expr::Kind::Name);
  firstArg.setName("left");
  primec::Expr secondArg;
  secondArg.setKind(primec::Expr::Kind::Name);
  secondArg.setName("right");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo leftInfo;
  leftInfo.index = 21;
  leftInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  leftInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  leftInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  leftInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  callerLocals.emplace("left", leftInfo);

  primec::ir_lowerer::LocalInfo rightInfo = leftInfo;
  rightInfo.index = 22;
  callerLocals.emplace("right", rightInfo);

  int32_t nextLocal = 3;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::validation_test_support::emitInlineParamsInert(
      {valuesParam},
      {nullptr},
      {&firstArg, &secondArg},
      0,
      callerLocals,
      nextLocal,
      calleeLocals,
      [](const primec::ir_lowerer::HirExprView &,
         primec::ir_lowerer::LocalInfo &infoOut,
         std::string &) {
        infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
        infoOut.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 7);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").isArgsPack);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(primec::ir_lowerer::hasKeyValueKinds(calleeLocals.at("values")));
  CHECK(calleeLocals.at("values").keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(calleeLocals.at("values").keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 6u);
}

TEST_CASE("ir lowerer inline param helper materializes pointer vector variadic args packs") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr firstArg;
  firstArg.setKind(primec::Expr::Kind::Name);
  firstArg.setName("left");
  primec::Expr secondArg;
  secondArg.setKind(primec::Expr::Kind::Name);
  secondArg.setName("right");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo leftInfo;
  leftInfo.index = 21;
  leftInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  leftInfo.pointerToVector = true;
  leftInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  callerLocals.emplace("left", leftInfo);

  primec::ir_lowerer::LocalInfo rightInfo = leftInfo;
  rightInfo.index = 22;
  callerLocals.emplace("right", rightInfo);

  int32_t nextLocal = 3;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::validation_test_support::emitInlineParamsInert(
      {valuesParam},
      {nullptr},
      {&firstArg, &secondArg},
      0,
      callerLocals,
      nextLocal,
      calleeLocals,
      [](const primec::ir_lowerer::HirExprView &,
         primec::ir_lowerer::LocalInfo &infoOut,
         std::string &) {
        infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
        infoOut.pointerToVector = true;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 7);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").isArgsPack);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(calleeLocals.at("values").pointerToVector);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 6u);
}

TEST_CASE("ir lowerer inline param helper aliases pure pointer map variadic forwarding") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  sourceInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 2;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::validation_test_support::emitInlineParamsInert(
      {valuesParam},
      {nullptr},
      {&spreadArg},
      0,
      callerLocals,
      nextLocal,
      calleeLocals,
      [](const primec::ir_lowerer::HirExprView &,
         primec::ir_lowerer::LocalInfo &infoOut,
         std::string &) {
        infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
        infoOut.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 3);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(primec::ir_lowerer::hasKeyValueKinds(calleeLocals.at("values")));
  CHECK(calleeLocals.at("values").keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(calleeLocals.at("values").keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 18u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 2u);
}

TEST_CASE("ir lowerer inline param helper aliases pure pointer vector variadic forwarding") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  sourceInfo.pointerToVector = true;
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 2;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::validation_test_support::emitInlineParamsInert(
      {valuesParam},
      {nullptr},
      {&spreadArg},
      0,
      callerLocals,
      nextLocal,
      calleeLocals,
      [](const primec::ir_lowerer::HirExprView &,
         primec::ir_lowerer::LocalInfo &infoOut,
         std::string &) {
        infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
        infoOut.pointerToVector = true;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 3);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(calleeLocals.at("values").pointerToVector);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 18u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 2u);
}

TEST_CASE("ir lowerer inline param helper aliases pointer to soa variadic forwarding") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  sourceInfo.pointerToVector = true;
  sourceInfo.isSoaVector = true;
  sourceInfo.usesBuiltinCollectionLayout = true;
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 2;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::validation_test_support::emitInlineParamsInert(
      {valuesParam},
      {nullptr},
      {&spreadArg},
      0,
      callerLocals,
      nextLocal,
      calleeLocals,
      [](const primec::ir_lowerer::HirExprView &,
         primec::ir_lowerer::LocalInfo &infoOut,
         std::string &) {
        infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
        infoOut.pointerToVector = true;
        infoOut.isSoaVector = true;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 3);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(calleeLocals.at("values").pointerToVector);
  CHECK(calleeLocals.at("values").isSoaVector);
  CHECK(calleeLocals.at("values").usesBuiltinCollectionLayout);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 18u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 2u);
}


TEST_SUITE_END();
