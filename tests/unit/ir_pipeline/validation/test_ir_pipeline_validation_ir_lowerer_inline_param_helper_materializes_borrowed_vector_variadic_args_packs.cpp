#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer inline param helper materializes borrowed vector variadic args packs") {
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
        infoOut.referenceToVector = true;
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
  CHECK(calleeLocals.at("values").referenceToVector);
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

TEST_CASE("ir lowerer inline param helper aliases pure borrowed vector variadic forwarding") {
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
        infoOut.referenceToVector = true;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 3);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(calleeLocals.at("values").referenceToVector);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 18u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 2u);
}

TEST_CASE("ir lowerer inline param helper materializes borrowed soa variadic args packs") {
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
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
        infoOut.referenceToVector = true;
        infoOut.isSoaVector = true;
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
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(calleeLocals.at("values").referenceToVector);
  CHECK(calleeLocals.at("values").isSoaVector);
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

TEST_CASE("ir lowerer inline param helper aliases pure borrowed soa variadic forwarding") {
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
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
        infoOut.referenceToVector = true;
        infoOut.isSoaVector = true;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 3);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(calleeLocals.at("values").referenceToVector);
  CHECK(calleeLocals.at("values").isSoaVector);
  CHECK(calleeLocals.at("values").usesBuiltinCollectionLayout);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 18u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 2u);
}

TEST_CASE("ir lowerer inline param helper materializes direct borrowed imported SoaVector values") {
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
  leftInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  leftInfo.referenceToVector = true;
  leftInfo.isSoaVector = true;
  leftInfo.usesBuiltinCollectionLayout = true;
  leftInfo.structTypeName =
      "/std/collections/soa/SoaVector__Particle";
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
        infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        infoOut.isArgsPack = true;
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
        infoOut.referenceToVector = true;
        infoOut.isSoaVector = true;
        infoOut.structTypeName =
            "/std/collections/soa/SoaVector__Particle";
        return true;
      },
      instructions,
      error,
      [&](const primec::ir_lowerer::HirExprView &arg, const primec::ir_lowerer::LocalMap &) {
        const auto it = callerLocals.find(arg.name());
        instructions.push_back(
            {primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
        return true;
      }));

  CHECK(error.empty());
  CHECK(nextLocal == 7);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind ==
        primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(calleeLocals.at("values").referenceToVector);
  CHECK(calleeLocals.at("values").isSoaVector);
  CHECK(calleeLocals.at("values").usesBuiltinCollectionLayout);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  CHECK(calleeLocals.at("values").structTypeName ==
        "/std/collections/soa/SoaVector__Particle");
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

TEST_CASE("ir lowerer inline param helper materializes mixed borrowed soa variadic forwarding") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr firstArg;
  firstArg.setKind(primec::Expr::Kind::Name);
  firstArg.setName("head");
  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo headInfo;
  headInfo.index = 21;
  headInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  headInfo.referenceToVector = true;
  headInfo.isSoaVector = true;
  headInfo.usesBuiltinCollectionLayout = true;
  callerLocals.emplace("head", headInfo);

  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 33;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  sourceInfo.referenceToVector = true;
  sourceInfo.isSoaVector = true;
  sourceInfo.usesBuiltinCollectionLayout = true;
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
                infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
                infoOut.referenceToVector = true;
                infoOut.isSoaVector = true;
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
                  const primec::ir_lowerer::LocalMap &) {
                if (arg.name() != "head") {
                  return false;
                }
                instructions.push_back({primec::IrOpcode::LoadLocal, 21u});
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
  CHECK(calleeLocals.at("values").argsPackElementKind ==
        primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(calleeLocals.at("values").referenceToVector);
  CHECK(calleeLocals.at("values").isSoaVector);
  CHECK(calleeLocals.at("values").usesBuiltinCollectionLayout);
  CHECK(calleeLocals.at("values").argsPackElementCount == 3);
  CHECK_FALSE(instructions.empty());
}

TEST_CASE("ir lowerer inline param helper materializes soa variadic args packs") {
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

  REQUIRE(primec::ir_lowerer::emitInlineDefinitionCallParameters(
      primec::ir_lowerer::InlineDefinitionCallParameters{
          .callParams = {valuesParam},
          .orderedArgs = {nullptr},
          .packedArgs = {&firstArg, &secondArg},
          .packedParamIndex = 0,
          .callerLocals = {},
          .nextLocal = nextLocal,
          .calleeLocals = calleeLocals,
          .inferCallParameterLocalInfo =
              [](const primec::ir_lowerer::HirExprView &,
                 primec::ir_lowerer::LocalInfo &infoOut,
                 std::string &) {
                infoOut.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
                infoOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
                infoOut.isArgsPack = true;
                infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Vector;
                infoOut.isSoaVector = true;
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
                  const primec::ir_lowerer::LocalMap &) {
                instructions.push_back({primec::IrOpcode::LoadLocal,
                                        static_cast<uint64_t>(arg.name() == "left" ? 21 : 22)});
                return true;
              },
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
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Vector);
  CHECK(calleeLocals.at("values").isSoaVector);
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

TEST_CASE("ir lowerer inline param helper aliases pure soa variadic forwarding") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Vector;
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
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Vector;
        infoOut.isSoaVector = true;
        return true;
      },
      instructions,
      error));

  CHECK(error.empty());
  CHECK(nextLocal == 3);
  REQUIRE(calleeLocals.count("values") == 1u);
  CHECK(calleeLocals.at("values").argsPackElementKind == primec::ir_lowerer::LocalInfo::Kind::Vector);
  CHECK(calleeLocals.at("values").isSoaVector);
  CHECK(calleeLocals.at("values").usesBuiltinCollectionLayout);
  CHECK(calleeLocals.at("values").argsPackElementCount == 2);
  REQUIRE(instructions.size() == 2u);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 18u);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 2u);
}

TEST_CASE("ir lowerer inline param helper rejects soa variadic alias type mismatch") {
  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");

  primec::Expr spreadArg = primec::validation_test_support::makeSpreadNameExpr("source");

  primec::ir_lowerer::LocalMap callerLocals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.index = 18;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  sourceInfo.isArgsPack = true;
  sourceInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Vector;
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
        infoOut.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Vector;
        return true;
      },
      instructions,
      error));

  CHECK(error == "variadic parameter type mismatch");
  CHECK(calleeLocals.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer inline param helper rejects borrowed map variadic alias type mismatch") {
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
        infoOut.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
        infoOut.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        return true;
      },
      instructions,
      error));

  CHECK(error == "variadic parameter type mismatch");
  CHECK(calleeLocals.empty());
  CHECK(instructions.empty());
}


TEST_SUITE_END();
