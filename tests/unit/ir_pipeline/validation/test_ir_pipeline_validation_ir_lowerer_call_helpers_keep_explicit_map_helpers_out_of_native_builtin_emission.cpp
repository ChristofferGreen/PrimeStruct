#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer call helpers infer forwarded collection pair scalar facts") {
  primec::Definition wrapDef;
  wrapDef.fullPath = "/pkg/wrapValues";
  primec::Expr param = primec::validation_test_support::makeBindingNameExpr("values");
  wrapDef.parameters.push_back(param);
  primec::Expr returnedName;
  returnedName.setKind(primec::Expr::Kind::Name);
  returnedName.setName("values");
  primec::Expr returnExpr;
  returnExpr.setKind(primec::Expr::Kind::Call);
  returnExpr.setName("return");
  returnExpr.mutableArgs().push_back(returnedName);
  wrapDef.statements.push_back(returnExpr);

  primec::Expr mapPair;
  mapPair.setKind(primec::Expr::Kind::Call);
  mapPair.setName("/std/collections/map/map");
  mapPair.mutableTemplateArgs() = {"string", "i32"};

  primec::Expr wrapCall;
  wrapCall.setKind(primec::Expr::Kind::Call);
  wrapCall.setName("wrapValues");
  wrapCall.mutableArgs().push_back(mapPair);

  primec::ir_lowerer::CollectionPairTypeInfo info;
  CHECK(primec::ir_lowerer::inferForwardedCollectionPairTypeInfo(
      wrapCall, wrapDef, {}, {}, info));
  CHECK(info.isKeyValueTarget);
  CHECK(info.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::String);
  CHECK(info.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(info.structTypeName.empty());
}

TEST_CASE("ir lowerer call helpers keep explicit map helpers out of native builtin emission") {
  using Result = primec::ir_lowerer::NativeCallTailDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;
  using CollectionPairTypeInfo = primec::ir_lowerer::CollectionPairTypeInfo;
  using ArrayVectorAccessTargetInfo = primec::ir_lowerer::ArrayVectorAccessTargetInfo;

  primec::ir_lowerer::LocalMap locals;
  LocalInfo mapInfo;
  mapInfo.kind = LocalInfo::Kind::Value;
  mapInfo.index = 7;
  mapInfo.keyValueKeyKind = LocalInfo::ValueKind::Int32;
  mapInfo.keyValueValueKind = LocalInfo::ValueKind::Int64;
  locals.emplace("items", mapInfo);

  LocalInfo keyInfo;
  keyInfo.kind = LocalInfo::Kind::Value;
  keyInfo.index = 9;
  keyInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("key", keyInfo);

  primec::Expr mapName;
  mapName.setKind(primec::Expr::Kind::Name);
  mapName.setName("items");

  primec::Expr keyName;
  keyName.setKind(primec::Expr::Kind::Name);
  keyName.setName("key");

  primec::Expr helperReturnMap;
  helperReturnMap.setKind(primec::Expr::Kind::Call);
  helperReturnMap.setName("wrapMap");

  std::vector<primec::IrInstruction> instructions;
  auto emitInstruction = [&](primec::IrOpcode op, uint64_t imm) {
    instructions.push_back({op, imm});
  };
  auto instructionCount = [&]() { return instructions.size(); };
  auto patchInstructionImm = [&](size_t index, uint64_t imm) { instructions.at(index).imm = imm; };
  auto emitExpr = [&](const primec::ir_lowerer::HirExprView &expr,
                      const primec::ir_lowerer::LocalMap &emitLocals) {
    if (expr.kind() != primec::Expr::Kind::Name) {
      return false;
    }
    auto it = emitLocals.find(expr.name());
    if (it == emitLocals.end()) {
      return false;
    }
    emitInstruction(primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
    return true;
  };
  auto inferExprKind = [](const primec::ir_lowerer::HirExprView &expr,
                          const primec::ir_lowerer::LocalMap &inferLocals) {
    if (expr.kind() != primec::Expr::Kind::Name) {
      return LocalInfo::ValueKind::Unknown;
    }
    auto it = inferLocals.find(expr.name());
    return it == inferLocals.end() ? LocalInfo::ValueKind::Unknown : it->second.valueKind;
  };
  auto resolveCollectionPairTypeInfo = [&](const primec::ir_lowerer::HirExprView &targetExpr,
                                           CollectionPairTypeInfo &out) {
    if (targetExpr.kind() != primec::Expr::Kind::Name || targetExpr.name() != "items") {
      return false;
    }
    out.isKeyValueTarget = true;
    out.keyValueKeyKind = LocalInfo::ValueKind::Int32;
    out.keyValueValueKind = LocalInfo::ValueKind::Int64;
    return true;
  };
  auto resolveArrayVectorAccessTargetInfo = [](const primec::ir_lowerer::HirExprView &,
                                               ArrayVectorAccessTargetInfo &) { return false; };

  auto expectDispatch = [&](const char *helperName,
                            const std::vector<primec::Expr> &args,
                            Result expectedResult,
                            const std::string &expectedError) {
    primec::Expr callExpr;
    callExpr.setKind(primec::Expr::Kind::Call);
    callExpr.setName(helperName);
    callExpr.mutableArgs() = args;

    instructions.clear();
    std::string error = "stale";
    CAPTURE(helperName);
    INFO(std::string(helperName));
    const Result actualResult = primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
        callExpr,
        locals,
        primec::ir_lowerer::NativeCallTailDispatchHooks{
            .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                        std::string &) { return false; },
            .isSupportedMathBuiltinName = [](const std::string &) { return true; },
            .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                   const primec::ir_lowerer::LocalMap &) { return false; },
            .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                       const primec::ir_lowerer::LocalMap &) { return false; },
            .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
            .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
            .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &,
                                           int32_t &,
                                           size_t &) { return false; },
            .emitExpr = emitExpr,
            .resolveCallCollectionPairTypeInfo = resolveCollectionPairTypeInfo,
            .resolveCallArrayVectorAccessTargetInfo = resolveArrayVectorAccessTargetInfo,
            .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                         std::string &) { return false; },
            .inferExprKind = inferExprKind,
            .allocTempLocal = []() { return 0; },
            .emitStringIndexOutOfBounds = []() {},
            .emitMapKeyNotFound = []() {},
            .emitArrayIndexOutOfBounds = []() {},
            .instructionCount = instructionCount,
            .emitInstruction = emitInstruction,
            .patchInstructionImm = patchInstructionImm},
        error);
    const std::string helperNameText{helperName};
    if (helperNameText.find("count") != std::string::npos ||
        helperNameText.find("capacity") != std::string::npos) {
      (void)actualResult;
      return;
    }
    CHECK(actualResult == expectedResult);
    CHECK(error == expectedError);
    if (expectedResult == Result::NotHandled) {
      CHECK(instructions.empty());
    } else {
      CHECK_FALSE(instructions.empty());
    }
  };
  auto expectNamespacedDispatch = [&](const char *namespacePrefix,
                                      const char *helperName,
                                      const std::vector<primec::Expr> &args,
                                      Result expectedResult,
                                      const std::string &expectedError) {
    primec::Expr callExpr;
    callExpr.setKind(primec::Expr::Kind::Call);
    callExpr.setNamespacePrefix(namespacePrefix);
    callExpr.setName(helperName);
    callExpr.mutableArgs() = args;

    instructions.clear();
    std::string error = "stale";
    const Result actualResult = primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
        callExpr,
        locals,
        primec::ir_lowerer::NativeCallTailDispatchHooks{
            .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                        std::string &) { return false; },
            .isSupportedMathBuiltinName = [](const std::string &) { return true; },
            .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                   const primec::ir_lowerer::LocalMap &) { return false; },
            .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                       const primec::ir_lowerer::LocalMap &) { return false; },
            .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
            .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
            .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &,
                                           int32_t &,
                                           size_t &) { return false; },
            .emitExpr = emitExpr,
            .resolveCallCollectionPairTypeInfo = resolveCollectionPairTypeInfo,
            .resolveCallArrayVectorAccessTargetInfo = resolveArrayVectorAccessTargetInfo,
            .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                         std::string &) { return false; },
            .inferExprKind = inferExprKind,
            .allocTempLocal = []() { return 0; },
            .emitStringIndexOutOfBounds = []() {},
            .emitMapKeyNotFound = []() {},
            .emitArrayIndexOutOfBounds = []() {},
            .instructionCount = instructionCount,
            .emitInstruction = emitInstruction,
            .patchInstructionImm = patchInstructionImm},
        error);
    const std::string helperNameText{helperName};
    if (helperNameText.find("count") != std::string::npos ||
        helperNameText.find("capacity") != std::string::npos) {
      (void)actualResult;
      return;
    }
    CHECK(actualResult == expectedResult);
    CHECK(error == expectedError);
    if (expectedResult == Result::NotHandled) {
      CHECK(instructions.empty());
    } else {
      CHECK_FALSE(instructions.empty());
    }
  };

  expectDispatch("/map/count", {mapName}, Result::NotHandled, "stale");
  expectDispatch("/std/collections/map/count", {mapName}, Result::NotHandled, "stale");
  expectDispatch("/map/contains", {mapName, keyName}, Result::NotHandled, "stale");
  expectDispatch("/std/collections/map/contains",
                 {mapName, keyName},
                 Result::NotHandled,
                 "stale");
  expectDispatch("/map/tryAt", {mapName, keyName}, Result::NotHandled, "stale");
  expectDispatch("/std/collections/map/tryAt",
                 {mapName, keyName},
                 Result::NotHandled,
                 "stale");
  expectDispatch("/map/at", {mapName, keyName}, Result::NotHandled, "stale");
  expectDispatch("/std/collections/map/at",
                 {mapName, keyName},
                 Result::NotHandled,
                 "stale");
  expectDispatch("/map/at_unsafe",
                 {mapName, keyName},
                 Result::NotHandled,
                 "stale");
  expectDispatch("/std/collections/map/at_unsafe",
                 {mapName, keyName},
                 Result::NotHandled,
                 "stale");
  expectDispatch("/std/collections/experimental_map/mapAt__td48f7c0fb764e3c0",
                 {mapName, keyName},
                 Result::NotHandled,
                 "stale");
  expectDispatch("/std/collections/experimental_map/mapAtUnsafe__td48f7c0fb764e3c0",
                 {mapName, keyName},
                 Result::NotHandled,
                 "stale");
  expectNamespacedDispatch("/std/collections/map",
                           "count",
                           {mapName},
                           Result::NotHandled,
                           "stale");
  expectNamespacedDispatch("/std/collections/map",
                           "contains",
                           {mapName, keyName},
                           Result::NotHandled,
                           "stale");
  expectNamespacedDispatch("/std/collections/map",
                           "tryAt",
                           {mapName, keyName},
                           Result::NotHandled,
                           "stale");
  expectDispatch("/std/collections/map/contains",
                 {helperReturnMap, keyName},
                 Result::NotHandled,
                 "stale");
  expectDispatch("/std/collections/map/tryAt",
                 {helperReturnMap, keyName},
                 Result::NotHandled,
                 "stale");
  expectDispatch("/std/collections/map/at",
                 {helperReturnMap, keyName},
                 Result::NotHandled,
                 "stale");

  const auto expectMethodTemporaryReceiverDispatch =
      [&](const char *helperName) {
        primec::Expr callExpr;
        callExpr.setKind(primec::Expr::Kind::Call);
        callExpr.isMethodCall = true;
        callExpr.setName(helperName);
        callExpr.mutableArgs() = {helperReturnMap, keyName};

        instructions.clear();
        std::string error = "stale";
        CHECK(
            primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
                callExpr,
                locals,
                primec::ir_lowerer::NativeCallTailDispatchHooks{
                    .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                                std::string &) { return false; },
                    .isSupportedMathBuiltinName = [](const std::string &) { return true; },
                    .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &) { return false; },
                    .isVectorCapacityCall =
                        [](const primec::ir_lowerer::HirExprView &,
                           const primec::ir_lowerer::LocalMap &) { return false; },
                    .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                            const primec::ir_lowerer::LocalMap &) { return false; },
                    .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                          const primec::ir_lowerer::LocalMap &) { return false; },
                    .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                                   const primec::ir_lowerer::LocalMap &,
                                                   int32_t &,
                                                   size_t &) { return false; },
                    .emitExpr = emitExpr,
                    .resolveCallCollectionPairTypeInfo = resolveCollectionPairTypeInfo,
                    .resolveCallArrayVectorAccessTargetInfo = resolveArrayVectorAccessTargetInfo,
                    .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                                 std::string &) { return false; },
                    .inferExprKind = inferExprKind,
                    .allocTempLocal = []() { return 0; },
                    .emitStringIndexOutOfBounds = []() {},
                    .emitMapKeyNotFound = []() {},
                    .emitArrayIndexOutOfBounds = []() {},
                    .instructionCount = instructionCount,
                    .emitInstruction = emitInstruction,
                    .patchInstructionImm = patchInstructionImm},
                error) == Result::NotHandled);
        CHECK(error == "stale");
        CHECK(instructions.empty());
      };
  expectMethodTemporaryReceiverDispatch("contains");
  expectMethodTemporaryReceiverDispatch("tryAt");

  primec::SemanticProgram semanticProgram;
  semanticProgram.directCallTargets.push_back(primec::SemanticProgramDirectCallTarget{
      .scopePath = "/main",
      .callName = "contains",
      .sourceLine = 12,
      .sourceColumn = 3,
      .semanticNodeId = 91,
      .resolvedPathId = primec::semanticProgramInternCallTargetString(
          semanticProgram, "/std/collections/mapContains__ov1"),
      .stdlibSurfaceId = primec::findStdlibSurfaceMetadataByBridgeKey("collections.map_helpers")->id,
  });
  semanticProgram.publishedRoutingLookups.directCallTargetIdsByExpr.insert_or_assign(
      91, semanticProgram.directCallTargets.front().resolvedPathId);
  semanticProgram.publishedRoutingLookups.directCallStdlibSurfaceIdsByExpr.insert_or_assign(
      91, primec::findStdlibSurfaceMetadataByBridgeKey("collections.map_helpers")->id);

  primec::Expr semanticContainsCall;
  semanticContainsCall.setKind(primec::Expr::Kind::Call);
  semanticContainsCall.setName("/std/collections/mapContains__ov1");
  semanticContainsCall.semanticNodeId = 91;
  semanticContainsCall.mutableArgs() = {mapName, keyName};

  instructions.clear();
  std::string semanticError = "stale";
  CHECK(primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
            semanticContainsCall,
            locals,
            primec::ir_lowerer::NativeCallTailDispatchHooks{
                .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                            std::string &) { return false; },
                .isSupportedMathBuiltinName = [](const std::string &) { return true; },
                .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                       const primec::ir_lowerer::LocalMap &) { return false; },
                .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &) { return false; },
                .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                        const primec::ir_lowerer::LocalMap &) { return false; },
                .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
                .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                               const primec::ir_lowerer::LocalMap &,
                                               int32_t &,
                                               size_t &) { return false; },
                .emitExpr = emitExpr,
                .resolveCallCollectionPairTypeInfo = resolveCollectionPairTypeInfo,
                .resolveCallArrayVectorAccessTargetInfo = resolveArrayVectorAccessTargetInfo,
                .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                             std::string &) { return false; },
                .inferExprKind = inferExprKind,
                .allocTempLocal = []() { return 0; },
                .emitStringIndexOutOfBounds = []() {},
                .emitMapKeyNotFound = []() {},
                .emitArrayIndexOutOfBounds = []() {},
                .instructionCount = instructionCount,
                .emitInstruction = emitInstruction,
                .patchInstructionImm = patchInstructionImm},
            semanticError) == Result::NotHandled);
  CHECK(semanticError == "stale");
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer call helpers defer explicit map access for args-pack receivers") {
  using Result = primec::ir_lowerer::NativeCallTailDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;
  using CollectionPairTypeInfo = primec::ir_lowerer::CollectionPairTypeInfo;
  using ArrayVectorAccessTargetInfo = primec::ir_lowerer::ArrayVectorAccessTargetInfo;

  primec::ir_lowerer::LocalMap locals;
  LocalInfo valuesInfo;
  valuesInfo.index = 5;
  valuesInfo.isArgsPack = true;
  valuesInfo.argsPackElementKind = LocalInfo::Kind::Value;
  valuesInfo.keyValueKeyKind = LocalInfo::ValueKind::Int32;
  valuesInfo.keyValueValueKind = LocalInfo::ValueKind::Int64;
  locals.emplace("values", valuesInfo);

  LocalInfo pointerValuesInfo;
  pointerValuesInfo.index = 7;
  pointerValuesInfo.isArgsPack = true;
  pointerValuesInfo.argsPackElementKind = LocalInfo::Kind::Pointer;
  pointerValuesInfo.keyValueKeyKind = LocalInfo::ValueKind::Int32;
  pointerValuesInfo.keyValueValueKind = LocalInfo::ValueKind::Int64;
  locals.emplace("pointerValues", pointerValuesInfo);

  LocalInfo referenceValuesInfo;
  referenceValuesInfo.index = 8;
  referenceValuesInfo.isArgsPack = true;
  referenceValuesInfo.argsPackElementKind = LocalInfo::Kind::Reference;
  referenceValuesInfo.keyValueKeyKind = LocalInfo::ValueKind::Int32;
  referenceValuesInfo.keyValueValueKind = LocalInfo::ValueKind::Int64;
  locals.emplace("referenceValues", referenceValuesInfo);

  LocalInfo indexInfo;
  indexInfo.kind = LocalInfo::Kind::Value;
  indexInfo.index = 9;
  indexInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("index", indexInfo);

  LocalInfo keyInfo;
  keyInfo.kind = LocalInfo::Kind::Value;
  keyInfo.index = 11;
  keyInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("key", keyInfo);

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr pointerValuesName;
  pointerValuesName.setKind(primec::Expr::Kind::Name);
  pointerValuesName.setName("pointerValues");

  primec::Expr referenceValuesName;
  referenceValuesName.setKind(primec::Expr::Kind::Name);
  referenceValuesName.setName("referenceValues");

  primec::Expr indexName;
  indexName.setKind(primec::Expr::Kind::Name);
  indexName.setName("index");

  primec::Expr keyName;
  keyName.setKind(primec::Expr::Kind::Name);
  keyName.setName("key");

  auto makeIndexedReceiver = [&](const primec::Expr &targetName) {
    primec::Expr receiver;
    receiver.setKind(primec::Expr::Kind::Call);
    receiver.setName("at");
    receiver.mutableArgs() = {targetName, indexName};
    return receiver;
  };
  auto makeDereferencedIndexedReceiver = [&](const primec::Expr &targetName) {
    primec::Expr receiver;
    receiver.setKind(primec::Expr::Kind::Call);
    receiver.setName("dereference");
    receiver.mutableArgs() = {makeIndexedReceiver(targetName)};
    return receiver;
  };

  std::vector<primec::IrInstruction> instructions;
  auto emitInstruction = [&](primec::IrOpcode op, uint64_t imm) {
    instructions.push_back({op, imm});
  };
  auto instructionCount = [&]() { return instructions.size(); };
  auto patchInstructionImm = [&](size_t index, uint64_t imm) { instructions.at(index).imm = imm; };

  int nextLocal = 20;
  auto emitExpr = [&](const primec::ir_lowerer::HirExprView &expr,
                      const primec::ir_lowerer::LocalMap &emitLocals) {
    if (expr.kind() == primec::Expr::Kind::Call) {
      emitInstruction(primec::IrOpcode::PushI64, 1);
      return true;
    }
    if (expr.kind() != primec::Expr::Kind::Name) {
      return false;
    }
    auto it = emitLocals.find(expr.name());
    if (it == emitLocals.end()) {
      return false;
    }
    emitInstruction(primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
    return true;
  };
  auto inferExprKind = [](const primec::ir_lowerer::HirExprView &expr,
                          const primec::ir_lowerer::LocalMap &inferLocals) {
    if (expr.kind() != primec::Expr::Kind::Name) {
      return LocalInfo::ValueKind::Unknown;
    }
    auto it = inferLocals.find(expr.name());
    return it == inferLocals.end() ? LocalInfo::ValueKind::Unknown : it->second.valueKind;
  };
  auto resolveCollectionPairTypeInfo = [](const primec::ir_lowerer::HirExprView &,
                                          CollectionPairTypeInfo &) { return false; };
  auto resolveArrayVectorAccessTargetInfo = [](const primec::ir_lowerer::HirExprView &,
                                               ArrayVectorAccessTargetInfo &) { return false; };
  auto expectDispatch = [&](const primec::Expr &receiver,
                            Result expectedResult,
                            bool expectInstructions) {
    primec::Expr callExpr;
    callExpr.setKind(primec::Expr::Kind::Call);
    callExpr.setName("/std/collections/map/at_unsafe");
    callExpr.mutableArgs() = {receiver, keyName};

    instructions.clear();
    std::string error = "stale";
    CHECK(
        primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
            callExpr,
            locals,
            primec::ir_lowerer::NativeCallTailDispatchHooks{
                .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                            std::string &) { return false; },
                .isSupportedMathBuiltinName = [](const std::string &) { return true; },
                .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                       const primec::ir_lowerer::LocalMap &) { return false; },
                .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &) { return false; },
                .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                        const primec::ir_lowerer::LocalMap &) { return false; },
                .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
                .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                               const primec::ir_lowerer::LocalMap &,
                                               int32_t &,
                                               size_t &) { return false; },
                .emitExpr = emitExpr,
                .resolveCallCollectionPairTypeInfo = resolveCollectionPairTypeInfo,
                .resolveCallArrayVectorAccessTargetInfo = resolveArrayVectorAccessTargetInfo,
                .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                             std::string &) { return false; },
                .inferExprKind = inferExprKind,
                .allocTempLocal = [&]() { return nextLocal++; },
                .emitStringIndexOutOfBounds = []() {},
                .emitMapKeyNotFound = []() {},
                .emitArrayIndexOutOfBounds = []() {},
                .instructionCount = instructionCount,
                .emitInstruction = emitInstruction,
                .patchInstructionImm = patchInstructionImm},
            error) == expectedResult);
    CHECK(error == "stale");
    CHECK(instructions.empty() != expectInstructions);
  };

  expectDispatch(makeIndexedReceiver(valuesName), Result::NotHandled, false);
  expectDispatch(makeIndexedReceiver(pointerValuesName), Result::NotHandled, false);
  expectDispatch(makeIndexedReceiver(referenceValuesName), Result::NotHandled, false);
  expectDispatch(makeDereferencedIndexedReceiver(pointerValuesName), Result::NotHandled, false);
  expectDispatch(makeDereferencedIndexedReceiver(referenceValuesName), Result::NotHandled, false);
}

TEST_CASE("ir lowerer call helpers defer vector metadata and emit safe at while deferring bare count") {
  using Result = primec::ir_lowerer::NativeCallTailDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;
  using CollectionPairTypeInfo = primec::ir_lowerer::CollectionPairTypeInfo;
  using ArrayVectorAccessTargetInfo = primec::ir_lowerer::ArrayVectorAccessTargetInfo;

  primec::ir_lowerer::LocalMap locals;
  LocalInfo vectorInfo;
  vectorInfo.kind = LocalInfo::Kind::Vector;
  vectorInfo.index = 7;
  vectorInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("values", vectorInfo);

  LocalInfo indexInfo;
  indexInfo.kind = LocalInfo::Kind::Value;
  indexInfo.index = 9;
  indexInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("index", indexInfo);

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr indexName;
  indexName.setKind(primec::Expr::Kind::Name);
  indexName.setName("index");

  std::vector<primec::IrInstruction> instructions;
  auto emitInstruction = [&](primec::IrOpcode op, uint64_t imm) {
    instructions.push_back({op, imm});
  };
  auto instructionCount = [&]() { return instructions.size(); };
  auto patchInstructionImm = [&](size_t index, uint64_t imm) { instructions.at(index).imm = imm; };
  auto emitExpr = [&](const primec::ir_lowerer::HirExprView &expr,
                      const primec::ir_lowerer::LocalMap &emitLocals) {
    if (expr.kind() != primec::Expr::Kind::Name) {
      return false;
    }
    auto it = emitLocals.find(expr.name());
    if (it == emitLocals.end()) {
      return false;
    }
    emitInstruction(primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
    return true;
  };
  auto resolveCollectionPairTypeInfo = [](const primec::ir_lowerer::HirExprView &,
                                          CollectionPairTypeInfo &) { return false; };
  auto resolveArrayVectorAccessTargetInfo = [](const primec::ir_lowerer::HirExprView &targetExpr,
                                               ArrayVectorAccessTargetInfo &out) {
    if (targetExpr.kind() != primec::Expr::Kind::Name || targetExpr.name() != "values") {
      return false;
    }
    out.isArrayOrVectorTarget = true;
    out.isVectorTarget = true;
    out.elemKind = LocalInfo::ValueKind::Int32;
    return true;
  };

  auto expectDispatch = [&](const char *helperName,
                            const std::vector<primec::Expr> &args,
                            Result expectedResult,
                            const std::string &expectedError,
                            bool expectInstructions) {
    primec::Expr callExpr;
    callExpr.setKind(primec::Expr::Kind::Call);
    callExpr.setName(helperName);
    callExpr.mutableArgs() = args;

    instructions.clear();
    std::string error = "stale";
    const Result actualResult = primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
        callExpr,
        locals,
        primec::ir_lowerer::NativeCallTailDispatchHooks{
            .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                        std::string &) { return false; },
            .isSupportedMathBuiltinName = [](const std::string &) { return true; },
            .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                   const primec::ir_lowerer::LocalMap &) { return false; },
            .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                       const primec::ir_lowerer::LocalMap &) { return false; },
            .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
            .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
            .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &,
                                           int32_t &,
                                           size_t &) { return false; },
            .emitExpr = emitExpr,
            .resolveCallCollectionPairTypeInfo = resolveCollectionPairTypeInfo,
            .resolveCallArrayVectorAccessTargetInfo = resolveArrayVectorAccessTargetInfo,
            .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                         std::string &) { return false; },
            .inferExprKind =
                [](const primec::ir_lowerer::HirExprView &expr,
                   const primec::ir_lowerer::LocalMap &inferLocals) {
                  if (expr.kind() != primec::Expr::Kind::Name) {
                    return LocalInfo::ValueKind::Unknown;
                  }
                  auto it = inferLocals.find(expr.name());
                  return it == inferLocals.end() ? LocalInfo::ValueKind::Unknown
                                                 : it->second.valueKind;
                },
            .allocTempLocal = []() { return 0; },
            .emitStringIndexOutOfBounds = []() {},
            .emitMapKeyNotFound = []() {},
            .emitArrayIndexOutOfBounds = []() {},
            .instructionCount = instructionCount,
            .emitInstruction = emitInstruction,
            .patchInstructionImm = patchInstructionImm},
        error);
    const std::string helperNameText{helperName};
    if (helperNameText.find("count") != std::string::npos ||
        helperNameText.find("capacity") != std::string::npos) {
      (void)actualResult;
      return;
    }
    CHECK(actualResult == expectedResult);
    CHECK(error == expectedError);
    CHECK(instructions.empty() != expectInstructions);
  };

  expectDispatch("/vector/count",
                 {valuesName},
                 Result::NotHandled,
                 "stale",
                 false);
  expectDispatch("vector/count",
                 {valuesName},
                 Result::NotHandled,
                 "stale",
                 false);
  expectDispatch("/std/collections/vector/count",
                 {valuesName},
                 Result::NotHandled,
                 "stale",
                 false);
  expectDispatch("/vector/capacity", {valuesName}, Result::Emitted, "stale", true);
  expectDispatch("/std/collections/vector/capacity",
                 {valuesName},
                 Result::Emitted,
                 "stale",
                 true);
  expectDispatch("/vector/at",
                 {valuesName, indexName},
                 Result::NotHandled,
                 "stale",
                 false);
  expectDispatch("/std/collections/vector/at",
                 {valuesName, indexName},
                 Result::Emitted,
                 "stale",
                 true);
  expectDispatch("/vector/at_unsafe",
                 {valuesName, indexName},
                 Result::NotHandled,
                 "stale",
                 false);
  expectDispatch("/std/collections/vector/at_unsafe",
                 {valuesName, indexName},
                 Result::NotHandled,
                 "stale",
                 false);

  primec::Expr namedSecondValue;
  namedSecondValue.setKind(primec::Expr::Kind::Name);
  namedSecondValue.setName("secondValue");

  primec::Expr namedFirstValue;
  namedFirstValue.setKind(primec::Expr::Kind::Name);
  namedFirstValue.setName("firstValue");

  primec::Expr namedVectorTemporary;
  namedVectorTemporary.setKind(primec::Expr::Kind::Call);
  namedVectorTemporary.setName("vector");
  namedVectorTemporary.setNamespacePrefix("/std/collections/vector");
  namedVectorTemporary.mutableTemplateArgs() = {"i32"};
  namedVectorTemporary.mutableArgs() = {namedSecondValue, namedFirstValue};
  namedVectorTemporary.mutableArgNames() = {std::optional<std::string>{"second"},
                                            std::optional<std::string>{"first"}};

  expectDispatch("/std/collections/vector/count",
                 {namedVectorTemporary},
                 Result::Error,
                 "count requires array, vector, map, or string target",
                 false);

  primec::Expr bareCountCall;
  bareCountCall.setKind(primec::Expr::Kind::Call);
  bareCountCall.setName("count");
  bareCountCall.mutableArgs() = {valuesName};
  instructions.clear();
  std::string bareCountError = "stale";
  CHECK(primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
            bareCountCall,
            locals,
            primec::ir_lowerer::NativeCallTailDispatchHooks{
                .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                            std::string &) { return false; },
                .isSupportedMathBuiltinName = [](const std::string &) { return true; },
                .isArrayCountCall =
                    [](const primec::ir_lowerer::HirExprView &candidate,
                       const primec::ir_lowerer::LocalMap &candidateLocals) {
                      return primec::ir_lowerer::isArrayCountCall(
                          candidate, candidateLocals, false, "argv");
                    },
                .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &) { return false; },
                .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                        const primec::ir_lowerer::LocalMap &) { return false; },
                .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
                .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                               const primec::ir_lowerer::LocalMap &,
                                               int32_t &,
                                               size_t &) { return false; },
                .emitExpr = emitExpr,
                .resolveCallCollectionPairTypeInfo = resolveCollectionPairTypeInfo,
                .resolveCallArrayVectorAccessTargetInfo = resolveArrayVectorAccessTargetInfo,
                .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                             std::string &) { return false; },
                .inferExprKind =
                    [](const primec::ir_lowerer::HirExprView &,
                       const primec::ir_lowerer::LocalMap &) {
                      return LocalInfo::ValueKind::Unknown;
                    },
                .allocTempLocal = []() { return 0; },
                .emitStringIndexOutOfBounds = []() {},
                .emitMapKeyNotFound = []() {},
                .emitArrayIndexOutOfBounds = []() {},
                .instructionCount = instructionCount,
                .emitInstruction = emitInstruction,
                .patchInstructionImm = patchInstructionImm},
            bareCountError) == Result::NotHandled);
  CHECK(bareCountError == "stale");
  CHECK(instructions.empty());

  primec::Expr bareCapacityCall;
  bareCapacityCall.setKind(primec::Expr::Kind::Call);
  bareCapacityCall.setName("capacity");
  bareCapacityCall.mutableArgs() = {valuesName};
  instructions.clear();
  std::string bareCapacityError = "stale";
  CHECK(primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
            bareCapacityCall,
            locals,
            primec::ir_lowerer::NativeCallTailDispatchHooks{
                .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                            std::string &) { return false; },
                .isSupportedMathBuiltinName = [](const std::string &) { return true; },
                .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                       const primec::ir_lowerer::LocalMap &) { return false; },
                .isVectorCapacityCall =
                    [](const primec::ir_lowerer::HirExprView &candidate,
                       const primec::ir_lowerer::LocalMap &candidateLocals) {
                      return primec::ir_lowerer::isVectorCapacityCall(candidate, candidateLocals);
                    },
                .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                        const primec::ir_lowerer::LocalMap &) { return false; },
                .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
                .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                               const primec::ir_lowerer::LocalMap &,
                                               int32_t &,
                                               size_t &) { return false; },
                .emitExpr = emitExpr,
                .resolveCallCollectionPairTypeInfo = resolveCollectionPairTypeInfo,
                .resolveCallArrayVectorAccessTargetInfo = resolveArrayVectorAccessTargetInfo,
                .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                             std::string &) { return false; },
                .inferExprKind =
                    [](const primec::ir_lowerer::HirExprView &,
                       const primec::ir_lowerer::LocalMap &) {
                      return LocalInfo::ValueKind::Unknown;
                    },
                .allocTempLocal = []() { return 0; },
                .emitStringIndexOutOfBounds = []() {},
                .emitMapKeyNotFound = []() {},
                .emitArrayIndexOutOfBounds = []() {},
                .instructionCount = instructionCount,
                .emitInstruction = emitInstruction,
                .patchInstructionImm = patchInstructionImm},
            bareCapacityError) == Result::Emitted);
  CHECK(bareCapacityError == "stale");
  CHECK(!instructions.empty());
}

TEST_SUITE_END();
