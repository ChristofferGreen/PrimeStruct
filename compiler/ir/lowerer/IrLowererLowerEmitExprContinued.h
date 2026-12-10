auto materializePackedResultStructLocal =
    [&](int32_t payloadLocal, const std::string &structType, LocalInfo &paramInfo) -> bool {
  ir_lowerer::PackedResultStructPayloadInfo payloadInfo;
  if (!ir_lowerer::resolvePackedResultStructPayloadInfo(
          structType,
          [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
            return resolveStructSlotLayout(structPath, layoutOut);
          },
          payloadInfo)) {
    return false;
  }
  const int32_t baseLocal = nextLocal;
  nextLocal += payloadInfo.slotCount;
  const int32_t ptrLocal = nextLocal++;
  function.instructions.push_back(
      {IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(payloadInfo.slotCount - 1))});
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal)});
  function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
  if (payloadInfo.isPackedSingleSlot) {
    function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal)});
    function.instructions.push_back(
        {IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + payloadInfo.fieldOffset)});
  } else if (!emitStructCopyFromPtrs(ptrLocal, payloadLocal, payloadInfo.slotCount)) {
    return false;
  }
  paramInfo.index = ptrLocal;
  paramInfo.kind = LocalInfo::Kind::Value;
  paramInfo.valueKind = LocalInfo::ValueKind::Int64;
  paramInfo.structTypeName = structType;
  return true;
};
#include "IrLowererLowerEmitExprResultHelpers.h"
const auto resultOkCallResult = ir_lowerer::tryEmitResultOkCall(
    expr,
    localsIn,
    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
      return inferExprKind(valueExpr, valueLocals);
    },
    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
      return inferStructExprPath(valueExpr, valueLocals);
    },
    [&](const Expr &valueExpr) { return resolveDefinitionCall(valueExpr); },
    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
      return ir_lowerer::isFileHandleExpr(valueExpr, valueLocals);
    },
    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
      return emitExpr(valueExpr, valueLocals);
    },
    [&]() { return allocTempLocal(); },
    [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
      return resolveStructSlotLayout(structPath, layoutOut);
    },
    [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
    error,
    &callResolutionAdapters.semanticProductTargets);
if (resultOkCallResult == ir_lowerer::ResultOkMethodCallEmitResult::Emitted) {
  return true;
}
if (resultOkCallResult == ir_lowerer::ResultOkMethodCallEmitResult::Error) {
  return false;
}
const auto resultErrorCallResult = ir_lowerer::tryEmitResultErrorCall(
    expr,
    localsIn,
    defMap,
    resolveResultExprInfo,
    [&](const Expr &valueExpr) { return resolveDefinitionCall(valueExpr); },
    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
      return emitExpr(valueExpr, valueLocals);
    },
    [&]() { return allocTempLocal(); },
    [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
    &callResolutionAdapters.semanticProductTargets,
    error);
if (resultErrorCallResult == ir_lowerer::ResultErrorMethodCallEmitResult::Emitted) {
  return true;
}
if (resultErrorCallResult == ir_lowerer::ResultErrorMethodCallEmitResult::Error) {
  return false;
}
const auto resultWhyDispatchResult = ir_lowerer::tryEmitResultWhyDispatchCall(
    expr,
    localsIn,
    defMap,
    onErrorTempCounter,
    resolveResultExprInfo,
    [&](const Expr &valueExpr) { return resolveDefinitionCall(valueExpr); },
    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
      return emitExpr(valueExpr, valueLocals);
    },
    [&]() { return allocTempLocal(); },
    [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
    [&](const std::string &value) { return internString(value); },
    [&](const std::string &typeName, const std::string &nsPrefix, std::string &structPathOut) {
      return resolveStructTypeName(typeName, nsPrefix, structPathOut);
    },
    [&](const std::string &definitionPath, ReturnInfo &returnInfoOut) {
      return getReturnInfo && getReturnInfo(definitionPath, returnInfoOut);
    },
    [&](const Expr &bindingExpr) { return bindingKind(bindingExpr); },
    [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
      return resolveStructSlotLayout(structPath, layoutOut);
    },
    [&](const std::string &typeName) { return valueKindFromTypeName(typeName); },
    [&](const Expr &callExpr, const Definition &callee, const LocalMap &callLocals) {
      return emitInlineDefinitionCall(callExpr, callee, callLocals, true);
    },
    emitFileErrorWhy,
    &callResolutionAdapters.semanticProductTargets,
    &function.instructions,
    error);
if (resultWhyDispatchResult == ir_lowerer::ResultWhyDispatchEmitResult::Emitted) {
  return true;
}
if (resultWhyDispatchResult == ir_lowerer::ResultWhyDispatchEmitResult::Error) {
  return false;
}
std::function<void(int32_t)> emitFileErrorWhyThunk;
if (emitFileErrorWhy) {
  emitFileErrorWhyThunk = [&](int32_t errorLocal) { (void)emitFileErrorWhy(errorLocal); };
}
const auto fileErrorWhyCallResult = ir_lowerer::tryEmitFileErrorWhyCall(
    expr,
    localsIn,
    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
      return emitExpr(valueExpr, valueLocals);
    },
    [&]() { return allocTempLocal(); },
    [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
    emitFileErrorWhyThunk,
    error);
if (fileErrorWhyCallResult == ir_lowerer::FileErrorWhyCallEmitResult::Emitted) {
  return true;
}
if (fileErrorWhyCallResult == ir_lowerer::FileErrorWhyCallEmitResult::Error) {
  return false;
}
const auto fileByViewResult = ir_lowerer::tryEmitFileOpenByViewCall(
    expr,
    localsIn,
    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
      return inferStructExprPath(valueExpr, valueLocals);
    },
    [&](int32_t &dataSlotOut, int32_t &lengthSlotOut) {
      StructSlotLayoutInfo viewLayout;
      if (!resolveStructSlotLayout("/std/text/view/StringView", viewLayout)) {
        return false;
      }
      for (const StructSlotFieldInfo &field : viewLayout.fields) {
        if (field.name == "data") {
          dataSlotOut = field.slotOffset;
        } else if (field.name == "fieldLength") {
          lengthSlotOut = field.slotOffset;
        }
      }
      return dataSlotOut >= 0 && lengthSlotOut >= 0;
    },
    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
      return emitExpr(valueExpr, valueLocals);
    },
    [&]() { return allocTempLocal(); },
    [&]() {
      auto &imports = setupStage.outModule->hostImports;
      for (size_t i = 0; i < imports.size(); ++i) {
        if (imports[i].name == ir_lowerer::FileOpenByViewHostName) {
          return static_cast<uint64_t>(i);
        }
      }
      IrHostImport open;
      open.name = ir_lowerer::FileOpenByViewHostName;
      open.parameters = {IrHostValueKind::U64, IrHostValueKind::U64, IrHostValueKind::I32};
      open.returnKind = IrHostValueKind::U64;
      imports.push_back(std::move(open));
      return static_cast<uint64_t>(imports.size() - 1);
    },
    [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
    error);
if (fileByViewResult == ir_lowerer::FileConstructorCallEmitResult::Emitted) {
  return true;
}
if (fileByViewResult == ir_lowerer::FileConstructorCallEmitResult::Error) {
  return false;
}
const auto fileConstructorResult = ir_lowerer::tryEmitFileConstructorCall(
    expr,
    localsIn,
    [&](const Expr &valueExpr,
        const ir_lowerer::LocalMap &localMap,
        int32_t &stringIndexOut,
        size_t &lengthOut) {
      return resolveStringTableTarget(valueExpr, localMap, stringIndexOut, lengthOut);
    },
    [&](const Expr &valueExpr, const ir_lowerer::LocalMap &localMap) {
      return inferExprKind(valueExpr, localMap);
    },
    [&](const Expr &valueExpr, const ir_lowerer::LocalMap &localMap) {
      return emitExpr(valueExpr, localMap);
    },
    [&](const Expr &valueExpr, const ir_lowerer::LocalMap &localMap) {
      return isEntryArgsName(valueExpr, localMap);
    },
    [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
    error);
if (fileConstructorResult == ir_lowerer::FileConstructorCallEmitResult::Emitted) {
  return true;
}
if (fileConstructorResult == ir_lowerer::FileConstructorCallEmitResult::Error) {
  return false;
}
const auto fileHandleCallResult = ir_lowerer::tryEmitFileHandleMethodCall(
    expr,
    localsIn,
    [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
      if (!callExpr.args().empty() && callExpr.args().front().kind() == Expr::Kind::Name &&
          callExpr.args().front().name() == "self" && localMap.find("self") != localMap.end()) {
        return false;
      }
      const Definition *callee = resolveMethodCallDefinition(callExpr, localMap);
      if (callee == nullptr) {
        return false;
      }
      return callee->fullPath.rfind("/File/write", 0) == 0 ||
             callee->fullPath.rfind("/File/write_line", 0) == 0 ||
             callee->fullPath.rfind("/File/close", 0) == 0;
    },
    [&](const Expr &valueExpr,
        const ir_lowerer::LocalMap &localMap,
        int32_t &stringIndexOut,
        size_t &lengthOut) {
      return resolveStringTableTarget(valueExpr, localMap, stringIndexOut, lengthOut);
    },
    [&](const Expr &valueExpr, const ir_lowerer::LocalMap &localMap) {
      return inferExprKind(valueExpr, localMap);
    },
    [&](const Expr &valueExpr, const ir_lowerer::LocalMap &localMap) {
      return emitExpr(valueExpr, localMap);
    },
    [&]() { return allocTempLocal(); },
    [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
    [&]() { return function.instructions.size(); },
    [&](size_t instructionIndex, int32_t imm) {
      function.instructions[instructionIndex].imm = imm;
    },
    error);
if (fileHandleCallResult == ir_lowerer::FileHandleMethodCallEmitResult::Emitted) {
  return true;
}
if (fileHandleCallResult == ir_lowerer::FileHandleMethodCallEmitResult::Error) {
  return false;
}
std::string gpuBuiltin;
if (getBuiltinGpuName(expr, gpuBuiltin)) {
  return ir_lowerer::emitGpuBuiltinLoad(
      gpuBuiltin,
      [&](const char *localName) -> std::optional<int32_t> {
        auto it = localsIn.find(localName);
        if (it == localsIn.end()) {
          return std::nullopt;
        }
        return it->second.index;
      },
      [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
      error);
}
const auto uploadReadbackResult = ir_lowerer::runLowerExprEmitUploadReadbackPassthroughStep(
    expr,
    localsIn,
    emitUploadPassthroughCall,
    emitReadbackPassthroughCall,
    [&](const Expr &argExpr, const LocalMap &argLocals) { return emitExpr(argExpr, argLocals); },
    error);
if (uploadReadbackResult != ir_lowerer::UnaryPassthroughCallResult::NotMatched) {
  return uploadReadbackResult == ir_lowerer::UnaryPassthroughCallResult::Emitted;
}
const auto bufferBuiltinResult = ir_lowerer::tryEmitBufferBuiltinDispatchWithLocals(
    expr,
    localsIn,
    [&](const std::string &typeName) { return valueKindFromTypeName(typeName); },
    [&](const Expr &valueExpr, const ir_lowerer::LocalMap &localMap) {
      return inferExprKind(valueExpr, localMap);
    },
    [&](int32_t localCount) {
      const int32_t baseLocal = nextLocal;
      nextLocal += localCount;
      return baseLocal;
    },
    [&]() { return allocTempLocal(); },
    [&](const Expr &valueExpr, const ir_lowerer::LocalMap &localMap) {
      return emitExpr(valueExpr, localMap);
    },
    [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
    error,
    &callResolutionAdapters.semanticProductTargets);
if (bufferBuiltinResult != ir_lowerer::BufferBuiltinDispatchResult::NotHandled) {
  return bufferBuiltinResult == ir_lowerer::BufferBuiltinDispatchResult::Emitted;
}
if (auto collectionHelpersResult =
        tryLowerEmitExprCollectionHelpers(defMap,
                                          function,
                                          nextLocal,
                                          emitExpr,
                                          allocTempLocal,
                                          emitStructCopySlots,
                                          resolveDefinitionCall,
                                          resolveExprPath,
                                          resolveStructSlotLayout,
                                          inferExprKind,
                                          inferStructExprPath,
                                          emitArrayIndexOutOfBounds,
                                          callResolutionAdapters,
                                          semanticProgram,
                                          expr,
                                          localsIn,
                                          error,
                                          stateOut.isTemporaryStructCopySource);
    collectionHelpersResult.has_value()) {
  return *collectionHelpersResult;
}
if (const std::optional<bool> tailDispatchResult =
        ir_lowerer::emitCallTailDispatch(expr, localsIn, tailCallServices);
    tailDispatchResult.has_value()) {
  return *tailDispatchResult;
}
if (const std::optional<bool> operatorResult =
        ir_lowerer::tryEmitOperatorExpr(operatorExprServices, expr, localsIn);
    operatorResult.has_value()) {
  return *operatorResult;
}
