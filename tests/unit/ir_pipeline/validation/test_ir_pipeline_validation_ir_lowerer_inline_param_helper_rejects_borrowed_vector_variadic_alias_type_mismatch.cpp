#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer inline param helper rejects borrowed vector variadic alias type mismatch") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  sourceInfo.referenceToVector = true;
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 2;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  CHECK_FALSE(primec::validation_test_support::emitInlineParamsInert(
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
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
        infoOut.referenceToVector = true;
        return true;
      },
      instructions,
      error));

  CHECK(error == "variadic parameter type mismatch");
  CHECK(calleeLocals.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer inline param helper rejects borrowed soa variadic alias type mismatch") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  sourceInfo.referenceToVector = true;
  sourceInfo.isSoaVector = true;
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 2;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  CHECK_FALSE(primec::validation_test_support::emitInlineParamsInert(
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
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
        infoOut.referenceToVector = true;
        return true;
      },
      instructions,
      error));

  CHECK(error == "variadic parameter type mismatch");
  CHECK(calleeLocals.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer inline param helper preserves borrowed soa spread struct metadata") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  sourceInfo.structTypeName =
      "/std/collections/soa/SoaVector__Particle";
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  sourceInfo.referenceToVector = true;
  sourceInfo.isSoaVector = true;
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
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
        infoOut.referenceToVector = true;
        infoOut.isSoaVector = true;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  REQUIRE(calleeLocals.count("values") == 1u);
  const auto &valuesInfo = calleeLocals.at("values");
  CHECK(valuesInfo.structTypeName ==
        "/std/collections/soa/SoaVector__Particle");
  CHECK(valuesInfo.isSoaVector);
  CHECK(valuesInfo.referenceToVector);
  CHECK(valuesInfo.argsPackElementCount == 2);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 18u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 2u);
}

TEST_CASE("ir lowerer inline param helper materializes struct pointer variadic args packs") {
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
  leftInfo.structTypeName = "/pkg/Pair";
  callerLocals.emplace("left", leftInfo);

  primec::ir_lowerer::LocalInfo rightInfo;
  rightInfo.index = 22;
  rightInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  rightInfo.structTypeName = "/pkg/Pair";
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
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
        infoOut.structTypeName = "/pkg/Pair";
        return true;
      },
      instructions,
      error,
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &locals) {
        auto it = locals.find(arg.name());
        if (it == locals.end()) {
          return false;
        }
        instructions.push_back({primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
        return true;
      }));

  CHECK(error.empty());
  CHECK(nextLocal == 7);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").isArgsPack);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(calleeLocals.at("values").structTypeName == "/pkg/Pair");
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

TEST_CASE("ir lowerer inline param helper aliases pure struct pointer variadic forwarding") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  sourceInfo.structTypeName = "/pkg/Pair";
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
        infoOut.structTypeName = "/pkg/Pair";
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 3);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(calleeLocals.at("values").structTypeName == "/pkg/Pair");
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 18u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 2u);
}

TEST_CASE("ir lowerer inline param helper materializes mixed struct pointer variadic forwarding") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr firstArg;
  firstArg.setKind(primec::Expr::Kind::Name);
  firstArg.setName("head");
  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo headInfo;
  headInfo.index = 21;
  headInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  headInfo.structTypeName = "/pkg/Pair";
  callerLocals.emplace("head", headInfo);

  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 33;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  sourceInfo.structTypeName = "/pkg/Pair";
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 3;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::ir_lowerer::emitInlineDefinitionCallParameters(
      primec::ir_lowerer::InlineDefinitionCallParameters{
          .callParams = {valuesParam},
          .orderedArgs = {nullptr},
          .packedArgs = {&firstArg, &spreadArg},
          .packedParamIndex = 0,
          .callerLocals = callerLocals,
          .nextLocal = nextLocal,
          .calleeLocals = calleeLocals,
          .inferCallParameterLocalInfo =
              [](const primec::ir_lowerer::HirExprView &,
                 primec::ir_lowerer::LocalInfo &infoOut,
                 std::string &) {
                infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
                infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
                infoOut.isArgsPack = true;
                infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
                infoOut.structTypeName = "/pkg/Pair";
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
              [&](const primec::ir_lowerer::HirExprView &arg,
                  const primec::ir_lowerer::LocalMap &locals) {
                auto it = locals.find(arg.name());
                if (it == locals.end()) {
                  return false;
                }
                instructions.push_back(
                    {primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
                return true;
              },
          .emitStructCopySlots = [](int32_t, int32_t, int32_t) { return true; },
          .allocTempLocal = [&]() { return nextLocal++; },
          .emitInstruction = [&](primec::IrOpcode op,
                                 uint64_t imm) { instructions.push_back({op, imm}); },
          .trackFileHandleLocal = [](int32_t) {},
          .error = error}));

  CHECK(error.empty());
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(calleeLocals.at("values").structTypeName == "/pkg/Pair");
  CHECK(calleeLocals.at("values").argsPackElementCount == 3);
  REQUIRE(instructions.size() >= 9u);
  CHECK(instructions[0].op == primec::IrOpcode::PushI32);
  CHECK(instructions[0].imm == 3u);
  CHECK(instructions[2].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[2].imm == 21u);
  CHECK(instructions[4].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[4].imm == 33u);
}

TEST_CASE("ir lowerer inline param helper rejects struct pointer variadic alias type mismatch") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  sourceInfo.structTypeName = "/pkg/Pair";
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 2;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  CHECK_FALSE(primec::ir_lowerer::emitInlineDefinitionCallParameters(
      primec::ir_lowerer::InlineDefinitionCallParameters{
          .callParams = {valuesParam},
          .orderedArgs = {nullptr},
          .packedArgs = {&spreadArg},
          .packedParamIndex = 0,
          .callerLocals = callerLocals,
          .nextLocal = nextLocal,
          .calleeLocals = calleeLocals,
          .inferCallParameterLocalInfo =
              [](const primec::ir_lowerer::HirExprView &,
                 primec::ir_lowerer::LocalInfo &infoOut,
                 std::string &) {
                infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
                infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
                infoOut.isArgsPack = true;
                infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
                infoOut.structTypeName = "/pkg/OtherPair";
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

  CHECK(error == "variadic parameter type mismatch");
  CHECK(calleeLocals.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer inline param helper rejects borrowed array variadic alias type mismatch") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  sourceInfo.referenceToArray = true;
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 2;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  CHECK_FALSE(primec::validation_test_support::emitInlineParamsInert(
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
        return true;
      },
      instructions,
      error));

  CHECK(error == "variadic parameter type mismatch");
  CHECK(calleeLocals.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer inline param helper rejects array variadic alias type mismatch") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.argsPackElementCount = 2;
  callerLocals.emplace("source", sourceInfo);

  int32_t nextLocal = 2;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  CHECK_FALSE(primec::validation_test_support::emitInlineParamsInert(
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
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Array;
        return true;
      },
      instructions,
      error));

  CHECK(error == "variadic parameter type mismatch");
  CHECK(calleeLocals.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer inline param helper materializes map variadic args packs") {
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
        infoOut.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Value;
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
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Value);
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

TEST_CASE("ir lowerer inline param helper aliases immutable concrete map params from map locals") {
  primec::Expr entriesParam = primec::validation_test_support::makeBindingNameExpr("entries");

  primec::Expr argExpr;
  argExpr.setKind(primec::Expr::Kind::Name);
  argExpr.setName("values");

  constexpr const char *MapStructPath = "/std/collections/experimental_map/Map__tabc";

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo valuesInfo;
  valuesInfo.index = 21;
  valuesInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  valuesInfo.structTypeName = MapStructPath;
  valuesInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  valuesInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  callerLocals.emplace("values", valuesInfo);

  int32_t nextLocal = 3;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::ir_lowerer::emitInlineDefinitionCallParameters(
      primec::ir_lowerer::InlineDefinitionCallParameters{
          .callParams = {entriesParam},
          .orderedArgs = {&argExpr},
          .packedArgs = {},
          .packedParamIndex = 0,
          .callerLocals = callerLocals,
          .nextLocal = nextLocal,
          .calleeLocals = calleeLocals,
          .inferCallParameterLocalInfo =
              [](const primec::ir_lowerer::HirExprView &,
                 primec::ir_lowerer::LocalInfo &infoOut,
                 std::string &) {
                infoOut.index = 7;
                infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
                infoOut.structTypeName = MapStructPath;
                infoOut.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
                infoOut.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
                return true;
              },
          .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .emitStringValueForCall = [](const primec::ir_lowerer::HirExprView &,
                                       const primec::ir_lowerer::LocalMap &,
                                       primec::ir_lowerer::LocalInfo::StringSource &,
                                       int32_t &,
                                       bool &) { return true; },
          .inferStructExprPath =
              [](const primec::ir_lowerer::HirExprView &expr,
                 const primec::ir_lowerer::LocalMap &) {
                return expr.name() == "values" ? std::string(MapStructPath) : std::string();
              },
          .inferExprKind =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .resolveStructSlotLayout =
              [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return true; },
          .emitExpr =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                FAIL(
                    "emitExpr should not materialize map locals for immutable concrete map params");
                return false;
              },
          .emitStructCopySlots = [](int32_t, int32_t, int32_t) { return true; },
          .allocTempLocal = []() { return 0; },
          .emitInstruction = [&](primec::IrOpcode op,
                                 uint64_t imm) { instructions.push_back({op, imm}); },
          .trackFileHandleLocal = [](int32_t) {},
          .error = error}));

  CHECK(error.empty());
  CHECK(nextLocal == 4);
  REQUIRE(calleeLocals.count("entries") == 1u);
  CHECK(calleeLocals.at("entries").structTypeName == MapStructPath);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 21u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 3u);
}

TEST_CASE("ir lowerer inline param helper aliases mutable concrete map params from map locals") {
  primec::Expr entriesParam = primec::validation_test_support::makeBindingNameExpr("entries");

  primec::Expr argExpr;
  argExpr.setKind(primec::Expr::Kind::Name);
  argExpr.setName("values");

  constexpr const char *MapStructPath = "/std/collections/experimental_map/Map__tabc";

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo valuesInfo;
  valuesInfo.index = 23;
  valuesInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  valuesInfo.structTypeName = MapStructPath;
  valuesInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  valuesInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  callerLocals.emplace("values", valuesInfo);

  int32_t nextLocal = 5;
  primec::ir_lowerer::LocalMap calleeLocals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  REQUIRE(primec::ir_lowerer::emitInlineDefinitionCallParameters(
      primec::ir_lowerer::InlineDefinitionCallParameters{
          .callParams = {entriesParam},
          .orderedArgs = {&argExpr},
          .packedArgs = {},
          .packedParamIndex = 0,
          .callerLocals = callerLocals,
          .nextLocal = nextLocal,
          .calleeLocals = calleeLocals,
          .inferCallParameterLocalInfo =
              [](const primec::ir_lowerer::HirExprView &,
                 primec::ir_lowerer::LocalInfo &infoOut,
                 std::string &) {
                infoOut.index = 11;
                infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
                infoOut.isMutable = true;
                infoOut.structTypeName = MapStructPath;
                infoOut.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
                infoOut.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
                return true;
              },
          .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .emitStringValueForCall = [](const primec::ir_lowerer::HirExprView &,
                                       const primec::ir_lowerer::LocalMap &,
                                       primec::ir_lowerer::LocalInfo::StringSource &,
                                       int32_t &,
                                       bool &) { return true; },
          .inferStructExprPath =
              [](const primec::ir_lowerer::HirExprView &expr,
                 const primec::ir_lowerer::LocalMap &) {
                return expr.name() == "values" ? std::string(MapStructPath) : std::string();
              },
          .inferExprKind =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .resolveStructSlotLayout =
              [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return true; },
          .emitExpr =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                FAIL("emitExpr should not materialize map locals for mutable concrete map params");
                return false;
              },
          .emitStructCopySlots = [](int32_t, int32_t, int32_t) { return true; },
          .allocTempLocal = []() { return 0; },
          .emitInstruction = [&](primec::IrOpcode op,
                                 uint64_t imm) { instructions.push_back({op, imm}); },
          .trackFileHandleLocal = [](int32_t) {},
          .error = error}));

  CHECK(error.empty());
  REQUIRE(calleeLocals.count("entries") == 1u);
  CHECK(calleeLocals.at("entries").structTypeName == MapStructPath);
  CHECK_FALSE(instructions.empty());
}

TEST_SUITE_END();
