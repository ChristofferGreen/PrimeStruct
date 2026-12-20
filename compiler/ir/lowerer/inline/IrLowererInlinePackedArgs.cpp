#include "inline/IrLowererInlinePackedArgs.h"
#include "core/IrLowererHirExprView.h"

#include "primec/support/Diagnostics.h"

#include "core/IrLowererSharedTypes.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "collections/IrLowererKeyValueConstructorRewrite.h"

namespace primec::ir_lowerer {

namespace {

bool extractArgsPackElementTypeName(const HirExprView &paramExpr, std::string &typeNameOut) {
  typeNameOut.clear();
  for (const auto &transform : paramExpr.transforms()) {
    if (transform.name == "mut" || transform.name == "public" || transform.name == "private" ||
        transform.name == "static" || transform.name == "ctor_only" || transform.name == "shared" ||
        transform.name == "placement" || transform.name == "align" || transform.name == "packed" ||
        transform.name == "reflection" || transform.name == "effects" ||
        transform.name == "capabilities") {
      continue;
    }
    if (!transform.arguments.empty()) {
      continue;
    }
    if (transform.name != "args" || transform.templateArgs.size() != 1) {
      return false;
    }
    typeNameOut = trimTemplateTypeText(transform.templateArgs.front());
    return !typeNameOut.empty();
  }
  return false;
}

bool namesExplicitExperimentalKeyValueType(const std::string &typeText) {
  std::string base;
  std::string argList;
  if (splitTemplateTypeName(typeText, base, argList)) {
    base = trimTemplateTypeText(base);
  } else {
    base = trimTemplateTypeText(typeText);
  }
  if (!base.empty() && base.front() == '/') {
    base.erase(base.begin());
  }
  const std::string experimentalKeyValueType =
      keyValueStorageStructRootPath(false);
  return base == experimentalKeyValueType ||
         base.rfind(experimentalKeyValueType + "__", 0) == 0;
}

} // namespace

bool emitInlinePackedCallParameter(
    const HirExprView &param,
    LocalInfo &paramInfo,
    const std::vector<HirExprPtr> &packedArgs,
    const LocalMap &callerLocals,
    int32_t &nextLocal,
    LocalMap &calleeLocals,
    const EmitInlineParameterStringValueFn &emitStringValueForCall,
    const InferInlineParameterStructExprPathFn &inferStructExprPath,
    const InferInlineParameterExprKindFn &inferExprKind,
    const ResolveInlineParameterDefinitionCallFn &resolveDefinitionCall,
    const ResolveInlineParameterStructSlotLayoutFn &resolveStructSlotLayout,
    const ExprLocalsPredicateFn &emitExpr,
    const EmitInlineParameterStructCopySlotsFn &emitStructCopySlots,
    const Int32ProviderFn &allocTempLocal,
    const EmitInstructionFn &emitInstruction,
    std::string &error,
    const InferInlineParameterExprLocalInfoFn &inferExprLocalInfo,
    const ExprPredicateFn &isTemporaryCopySource,
    const EmitInlineParameterStructCopyHelperFn &emitStructCopyHelper,
    const std::function<bool(const std::string &)> &structOwnsResources) {
  StructSlotLayoutInfo structLayout;
  const bool isUnsupportedStringPointerReferenceArgsPack =
      ((paramInfo.argsPackElementKind == LocalInfo::Kind::Reference &&
        !paramInfo.referenceToArray &&
        !paramInfo.referenceToVector &&
        !paramInfo.referenceToBuffer) ||
       (paramInfo.argsPackElementKind == LocalInfo::Kind::Pointer &&
        !paramInfo.pointerToArray &&
        !paramInfo.pointerToVector &&
        !paramInfo.pointerToBuffer)) &&
      paramInfo.valueKind == LocalInfo::ValueKind::String;
  if (isUnsupportedStringPointerReferenceArgsPack) {
    error = "variadic args<T> does not support string pointers or references";
    return false;
  }

  auto inferDirectLocationTargetInfo = [&](const HirExprView &argExpr,
                                           LocalInfo &targetInfoOut) -> bool {
    targetInfoOut = LocalInfo{};
    if (!isSimpleCallName(argExpr, "location") || argExpr.args().size() != 1) {
      return false;
    }
    const HirExprView targetExpr = argExpr.args().front();
    if (targetExpr.kind() == HirExprKind::Name) {
      auto it = callerLocals.find(targetExpr.name());
      if (it == callerLocals.end()) {
        return false;
      }
      targetInfoOut = it->second;
      return true;
    }
    if (!inferExprLocalInfo) {
      return false;
    }
    return inferExprLocalInfo(targetExpr, callerLocals, targetInfoOut, error);
  };

  const auto matchesWrappedScalarOrStructValueKind = [&](const LocalInfo &info) {
    if (!paramInfo.structTypeName.empty() || !info.structTypeName.empty()) {
      return true;
    }
    return info.valueKind == paramInfo.valueKind;
  };

  const auto requiresWrappedStructTypeMatch = [&]() {
    if (paramInfo.isResult) {
      return false;
    }
    if (paramInfo.argsPackElementKind == LocalInfo::Kind::Reference) {
      return !(paramInfo.referenceToArray || paramInfo.referenceToVector ||
               paramInfo.referenceToBuffer);
    }
    if (paramInfo.argsPackElementKind == LocalInfo::Kind::Pointer) {
      return !(paramInfo.pointerToArray || paramInfo.pointerToVector ||
               paramInfo.pointerToBuffer);
    }
    return true;
  };

  const auto matchesResultMetadata = [&](const LocalInfo &info) {
    return info.isResult == paramInfo.isResult &&
           info.resultHasValue == paramInfo.resultHasValue &&
           info.resultValueKind == paramInfo.resultValueKind &&
           info.resultValueCollectionKind == paramInfo.resultValueCollectionKind &&
           info.resultValueMapKeyKind == paramInfo.resultValueMapKeyKind &&
           info.resultValueIsFileHandle == paramInfo.resultValueIsFileHandle &&
           info.resultErrorType == paramInfo.resultErrorType;
  };

  auto matchesWrappedLocationTarget = [&](const LocalInfo &targetInfo,
                                          LocalInfo::Kind expectedKind) -> bool {
    const bool expectsArray =
        expectedKind == LocalInfo::Kind::Reference ? paramInfo.referenceToArray : paramInfo.pointerToArray;
    const bool expectsVector =
        expectedKind == LocalInfo::Kind::Reference ? paramInfo.referenceToVector : paramInfo.pointerToVector;
    const bool expectsKeyValue =
        paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
        paramInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown;
    const bool expectsBuffer =
        expectedKind == LocalInfo::Kind::Reference ? paramInfo.referenceToBuffer : paramInfo.pointerToBuffer;
    const bool expectsAggregate = expectsArray || expectsVector || expectsKeyValue || expectsBuffer;
    const auto matchesDirectStorageFlag = [&](const LocalInfo &info) {
      return info.isUninitializedStorage == paramInfo.targetsUninitializedStorage;
    };

    if (targetInfo.kind == LocalInfo::Kind::Pointer) {
      return false;
    }
    if (targetInfo.kind == LocalInfo::Kind::Reference) {
      if (expectsArray) {
        return targetInfo.referenceToArray && targetInfo.valueKind == paramInfo.valueKind;
      }
      if (expectsVector) {
        return targetInfo.referenceToVector && targetInfo.valueKind == paramInfo.valueKind &&
               targetInfo.structTypeName == paramInfo.structTypeName &&
               targetInfo.isSoaVector == paramInfo.isSoaVector;
      }
      if (expectsKeyValue) {
        return targetInfo.keyValueKeyKind == paramInfo.keyValueKeyKind &&
               targetInfo.keyValueValueKind == paramInfo.keyValueValueKind;
      }
      if (expectsBuffer) {
        return targetInfo.referenceToBuffer && targetInfo.valueKind == paramInfo.valueKind;
      }
      if (expectsAggregate) {
        return false;
      }
      return !targetInfo.referenceToArray &&
             !targetInfo.referenceToVector &&
             !targetInfo.referenceToBuffer &&
             targetInfo.referenceToBuffer == paramInfo.referenceToBuffer &&
             targetInfo.targetsUninitializedStorage == paramInfo.targetsUninitializedStorage &&
             targetInfo.isFileHandle == paramInfo.isFileHandle &&
             targetInfo.isFileError == paramInfo.isFileError &&
             matchesResultMetadata(targetInfo) &&
             matchesWrappedScalarOrStructValueKind(targetInfo) &&
             targetInfo.structTypeName == paramInfo.structTypeName;
    }
    if (expectsArray) {
      return targetInfo.kind == LocalInfo::Kind::Array &&
             matchesDirectStorageFlag(targetInfo) &&
             targetInfo.valueKind == paramInfo.valueKind;
    }
    if (expectsVector) {
      return targetInfo.kind == LocalInfo::Kind::Vector &&
             matchesDirectStorageFlag(targetInfo) &&
             targetInfo.valueKind == paramInfo.valueKind &&
             targetInfo.structTypeName == paramInfo.structTypeName &&
             targetInfo.isSoaVector == paramInfo.isSoaVector;
    }
    if (expectsKeyValue) {
      return targetInfo.kind == LocalInfo::Kind::Value &&
             matchesDirectStorageFlag(targetInfo) &&
             targetInfo.keyValueKeyKind == paramInfo.keyValueKeyKind &&
             targetInfo.keyValueValueKind == paramInfo.keyValueValueKind;
    }
    if (expectsBuffer) {
      return targetInfo.kind == LocalInfo::Kind::Buffer &&
             matchesDirectStorageFlag(targetInfo) &&
             targetInfo.valueKind == paramInfo.valueKind;
    }
    if (expectsAggregate) {
      return false;
    }
    return targetInfo.kind == LocalInfo::Kind::Value &&
           matchesDirectStorageFlag(targetInfo) &&
           targetInfo.isFileHandle == paramInfo.isFileHandle &&
           targetInfo.isFileError == paramInfo.isFileError &&
           matchesResultMetadata(targetInfo) &&
           matchesWrappedScalarOrStructValueKind(targetInfo) &&
           targetInfo.structTypeName == paramInfo.structTypeName;
  };

  const auto wrappedArgsForwardingError = [&](LocalInfo::Kind wrappedKind) -> std::string {
    if (wrappedKind == LocalInfo::Kind::Reference) {
      return std::string(VariadicArgsReferenceForwardingDiagnosticMessage);
    }
    return "variadic args<Pointer<T>> requires pointer values or location(...) forwarding";
  };

  auto preserveBuiltinCollectionLayout = [&](const LocalInfo &sourceInfo) {
    if (sourceInfo.isSoaVector && sourceInfo.usesBuiltinCollectionLayout) {
      paramInfo.usesBuiltinCollectionLayout = true;
    }
  };

  auto emitPackedValueToLocal = [&](const HirExprView &argExpr, int32_t destLocal) -> bool {
    HirBuiltExpr rewrittenKeyValueArgExpr;
    HirExprPtr emittedArgExpr = HirExprPtr(argExpr);
    if (paramInfo.argsPackElementKind == LocalInfo::Kind::Value &&
        paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
        paramInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown &&
        paramInfo.structTypeName.empty() && argExpr.kind() == HirExprKind::Call &&
        rewritePublishedKeyValueConstructorExpr(argExpr,
                                                paramInfo.keyValueKeyKind,
                                                paramInfo.keyValueValueKind,
                                                resolveDefinitionCall,
                                                rewrittenKeyValueArgExpr,
                                                KeyValueConstructorRewriteOptions{false, true})) {
      emittedArgExpr = &rewrittenKeyValueArgExpr;
    }
    if (paramInfo.argsPackElementKind == LocalInfo::Kind::Array ||
        paramInfo.argsPackElementKind == LocalInfo::Kind::Vector ||
        paramInfo.argsPackElementKind == LocalInfo::Kind::Buffer ||
        (paramInfo.argsPackElementKind == LocalInfo::Kind::Reference &&
         (paramInfo.referenceToArray || paramInfo.referenceToVector ||
          (paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
           paramInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown))) ||
        (paramInfo.argsPackElementKind == LocalInfo::Kind::Value &&
         paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
         paramInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown)) {
      if (!emitExpr(*emittedArgExpr, callerLocals)) {
        return false;
      }
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destLocal));
      return true;
    }
    if (paramInfo.argsPackElementKind == LocalInfo::Kind::Reference &&
        !paramInfo.referenceToArray && !paramInfo.referenceToVector) {
      if (argExpr.kind() == HirExprKind::Name) {
        auto it = callerLocals.find(argExpr.name());
        if (it == callerLocals.end() || it->second.kind != LocalInfo::Kind::Reference ||
            it->second.referenceToArray || it->second.referenceToVector ||
            it->second.referenceToBuffer != paramInfo.referenceToBuffer ||
            it->second.targetsUninitializedStorage != paramInfo.targetsUninitializedStorage ||
            it->second.isFileHandle != paramInfo.isFileHandle ||
            it->second.isFileError != paramInfo.isFileError ||
            !matchesResultMetadata(it->second) ||
            !matchesWrappedScalarOrStructValueKind(it->second) ||
            (requiresWrappedStructTypeMatch() &&
             it->second.structTypeName != paramInfo.structTypeName)) {
          error = "variadic parameter type mismatch";
          return false;
        }
        emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destLocal));
        return true;
      }
      LocalInfo locationTargetInfo;
      if (inferDirectLocationTargetInfo(argExpr, locationTargetInfo) &&
          matchesWrappedLocationTarget(locationTargetInfo, LocalInfo::Kind::Reference)) {
        if (!emitExpr(argExpr, callerLocals)) {
          return false;
        }
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destLocal));
        return true;
      }
      if (isSimpleCallName(argExpr, "location") && argExpr.args().size() == 1) {
        if (!emitExpr(argExpr, callerLocals)) {
          return false;
        }
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destLocal));
        return true;
      }
      error = wrappedArgsForwardingError(LocalInfo::Kind::Reference);
      return false;
    }
    if (paramInfo.argsPackElementKind == LocalInfo::Kind::Pointer) {
      if (argExpr.kind() == HirExprKind::Name) {
        auto it = callerLocals.find(argExpr.name());
        if (it == callerLocals.end() || it->second.kind != LocalInfo::Kind::Pointer ||
            it->second.pointerToArray != paramInfo.pointerToArray ||
            it->second.pointerToBuffer != paramInfo.pointerToBuffer ||
            it->second.isSoaVector != paramInfo.isSoaVector ||
            it->second.pointerToVector != paramInfo.pointerToVector ||
            it->second.targetsUninitializedStorage != paramInfo.targetsUninitializedStorage ||
            it->second.isFileHandle != paramInfo.isFileHandle ||
            it->second.isFileError != paramInfo.isFileError ||
            !matchesResultMetadata(it->second) ||
            (paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
             (it->second.keyValueKeyKind != paramInfo.keyValueKeyKind ||
              it->second.keyValueValueKind != paramInfo.keyValueValueKind)) ||
            !matchesWrappedScalarOrStructValueKind(it->second) ||
            (requiresWrappedStructTypeMatch() &&
             it->second.structTypeName != paramInfo.structTypeName)) {
          error = "variadic parameter type mismatch";
          return false;
        }
        if (!emitExpr(argExpr, callerLocals)) {
          return false;
        }
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destLocal));
        return true;
      }
      LocalInfo locationTargetInfo;
      if (inferDirectLocationTargetInfo(argExpr, locationTargetInfo) &&
          matchesWrappedLocationTarget(locationTargetInfo, LocalInfo::Kind::Pointer)) {
        if (!emitExpr(argExpr, callerLocals)) {
          return false;
        }
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destLocal));
        return true;
      }
      if (isSimpleCallName(argExpr, "location") && argExpr.args().size() == 1) {
        if (!emitExpr(argExpr, callerLocals)) {
          return false;
        }
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destLocal));
        return true;
      }
      error = wrappedArgsForwardingError(LocalInfo::Kind::Pointer);
      return false;
    }
    if (paramInfo.valueKind == LocalInfo::ValueKind::String) {
      LocalInfo::StringSource source = LocalInfo::StringSource::None;
      int32_t index = -1;
      bool argvChecked = true;
      if (!emitStringValueForCall(argExpr, callerLocals, source, index, argvChecked)) {
        return false;
      }
    } else {
      LocalInfo::ValueKind argKind = inferExprKind(argExpr, callerLocals);
      if (argKind == LocalInfo::ValueKind::Unknown || argKind == LocalInfo::ValueKind::String ||
          argKind != paramInfo.valueKind) {
        error = "variadic parameter type mismatch";
        return false;
      }
      if (!emitExpr(argExpr, callerLocals)) {
        return false;
      }
    }
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destLocal));
    return true;
  };

  auto validatePackedValueExpr = [&](const HirExprView &argExpr) -> bool {
    if (paramInfo.argsPackElementKind == LocalInfo::Kind::Array ||
        paramInfo.argsPackElementKind == LocalInfo::Kind::Vector ||
        paramInfo.argsPackElementKind == LocalInfo::Kind::Buffer ||
        (paramInfo.argsPackElementKind == LocalInfo::Kind::Reference &&
         (paramInfo.referenceToArray || paramInfo.referenceToVector ||
          (paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
           paramInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown))) ||
        (paramInfo.argsPackElementKind == LocalInfo::Kind::Value &&
         paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
         paramInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown)) {
      return true;
    }
    if (paramInfo.argsPackElementKind == LocalInfo::Kind::Reference &&
        !paramInfo.referenceToArray && !paramInfo.referenceToVector) {
      if (argExpr.kind() == HirExprKind::Name) {
        auto it = callerLocals.find(argExpr.name());
        if (it == callerLocals.end() || it->second.kind != LocalInfo::Kind::Reference ||
            it->second.referenceToArray || it->second.referenceToVector ||
            it->second.referenceToBuffer != paramInfo.referenceToBuffer ||
            it->second.targetsUninitializedStorage != paramInfo.targetsUninitializedStorage ||
            it->second.isFileHandle != paramInfo.isFileHandle ||
            it->second.isFileError != paramInfo.isFileError ||
            !matchesResultMetadata(it->second) ||
            !matchesWrappedScalarOrStructValueKind(it->second) ||
            (requiresWrappedStructTypeMatch() &&
             it->second.structTypeName != paramInfo.structTypeName)) {
          error = "variadic parameter type mismatch";
          return false;
        }
        return true;
      }
      LocalInfo locationTargetInfo;
      if (inferDirectLocationTargetInfo(argExpr, locationTargetInfo) &&
          matchesWrappedLocationTarget(locationTargetInfo, LocalInfo::Kind::Reference)) {
        return true;
      }
      if (isSimpleCallName(argExpr, "location") && argExpr.args().size() == 1) {
        return true;
      }
      error = wrappedArgsForwardingError(LocalInfo::Kind::Reference);
      return false;
    }
    if (paramInfo.argsPackElementKind == LocalInfo::Kind::Pointer) {
      if (argExpr.kind() == HirExprKind::Name) {
        auto it = callerLocals.find(argExpr.name());
        if (it == callerLocals.end() || it->second.kind != LocalInfo::Kind::Pointer ||
            it->second.pointerToArray != paramInfo.pointerToArray ||
            it->second.pointerToBuffer != paramInfo.pointerToBuffer ||
            it->second.isSoaVector != paramInfo.isSoaVector ||
            it->second.pointerToVector != paramInfo.pointerToVector ||
            it->second.targetsUninitializedStorage != paramInfo.targetsUninitializedStorage ||
            it->second.isFileHandle != paramInfo.isFileHandle ||
            it->second.isFileError != paramInfo.isFileError ||
            !matchesResultMetadata(it->second) ||
            (paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
             (it->second.keyValueKeyKind != paramInfo.keyValueKeyKind ||
              it->second.keyValueValueKind != paramInfo.keyValueValueKind)) ||
            !matchesWrappedScalarOrStructValueKind(it->second) ||
            (requiresWrappedStructTypeMatch() &&
             it->second.structTypeName != paramInfo.structTypeName)) {
          error = "variadic parameter type mismatch";
          return false;
        }
        return true;
      }
      LocalInfo locationTargetInfo;
      if (inferDirectLocationTargetInfo(argExpr, locationTargetInfo) &&
          matchesWrappedLocationTarget(locationTargetInfo, LocalInfo::Kind::Pointer)) {
        return true;
      }
      if (isSimpleCallName(argExpr, "location") && argExpr.args().size() == 1) {
        return true;
      }
      error = wrappedArgsForwardingError(LocalInfo::Kind::Pointer);
      return false;
    }
    if (paramInfo.valueKind == LocalInfo::ValueKind::String) {
      return true;
    }
    LocalInfo::ValueKind argKind = inferExprKind(argExpr, callerLocals);
    if (argKind == LocalInfo::ValueKind::Unknown || argKind == LocalInfo::ValueKind::String ||
        argKind != paramInfo.valueKind) {
      error = "variadic parameter type mismatch";
      return false;
    }
    return true;
  };

  // A pack owns its elements (the callee destroys them): a place is copied into its slot through the struct's
  // `Copy` helpers after the slot copy, like a vector push; a temporary was taken over by the slot copy.
  auto emitPackElementCopyHelper = [&](int32_t destBaseLocal, int32_t srcPtrLocal) -> bool {
    if (!emitStructCopyHelper || !structOwnsResources ||
        !structOwnsResources(paramInfo.structTypeName)) {
      return true;
    }
    const int32_t destPtrLocal = allocTempLocal();
    emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(destBaseLocal));
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
    bool ranHelper = false;
    return emitStructCopyHelper(destPtrLocal, srcPtrLocal, paramInfo.structTypeName, ranHelper);
  };

  auto emitStructPackedValueToSlots = [&](const HirExprView &argExpr,
                                          int32_t destBaseLocal) -> bool {
    const std::string argStruct = inferStructExprPath(argExpr, callerLocals);
    if (argStruct.empty() || argStruct != paramInfo.structTypeName) {
      error = "variadic parameter type mismatch";
      return false;
    }
    if (!emitExpr(argExpr, callerLocals)) {
      return false;
    }
    const int32_t srcPtrLocal = allocTempLocal();
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
    if (!emitStructCopySlots(destBaseLocal, srcPtrLocal, structLayout.totalSlots)) {
      return false;
    }
    if (isTemporaryCopySource ? isTemporaryCopySource(argExpr)
                              : shouldDisarmStructCopySourceExpr(argExpr)) {
      emitDisarmTemporaryStructAfterCopy(emitInstruction, srcPtrLocal, paramInfo.structTypeName);
    } else if (!emitPackElementCopyHelper(destBaseLocal, srcPtrLocal)) {
      return false;
    }
    return true;
  };

  auto emitArgsPackAlias = [&](const HirExprView &argExpr,
                               bool emitAliasInstructions,
                               LocalInfo *sourceInfoOut = nullptr) -> bool {
    if (argExpr.kind() != HirExprKind::Name) {
      return false;
    }
    auto callerIt = callerLocals.find(argExpr.name());
    if (callerIt == callerLocals.end() || !callerIt->second.isArgsPack) {
      return false;
    }
    if (callerIt->second.valueKind != paramInfo.valueKind ||
        ((requiresWrappedStructTypeMatch() ||
          (paramInfo.argsPackElementKind != LocalInfo::Kind::Pointer &&
           paramInfo.argsPackElementKind != LocalInfo::Kind::Reference)) &&
         callerIt->second.structTypeName != paramInfo.structTypeName) ||
        callerIt->second.argsPackElementKind != paramInfo.argsPackElementKind) {
      error = "variadic parameter type mismatch";
      return false;
    }
    if (callerIt->second.isSoaVector != paramInfo.isSoaVector) {
      error = "variadic parameter type mismatch";
      return false;
    }
    if (callerIt->second.isFileHandle != paramInfo.isFileHandle) {
      error = "variadic parameter type mismatch";
      return false;
    }
    if (callerIt->second.isFileError != paramInfo.isFileError) {
      error = "variadic parameter type mismatch";
      return false;
    }
    if (callerIt->second.isResult != paramInfo.isResult ||
        callerIt->second.resultHasValue != paramInfo.resultHasValue ||
        callerIt->second.resultValueKind != paramInfo.resultValueKind ||
        callerIt->second.resultValueCollectionKind != paramInfo.resultValueCollectionKind ||
        callerIt->second.resultValueMapKeyKind != paramInfo.resultValueMapKeyKind ||
        callerIt->second.resultValueIsFileHandle != paramInfo.resultValueIsFileHandle ||
        callerIt->second.resultErrorType != paramInfo.resultErrorType) {
      error = "variadic parameter type mismatch";
      return false;
    }
    if (callerIt->second.targetsUninitializedStorage != paramInfo.targetsUninitializedStorage) {
      error = "variadic parameter type mismatch";
      return false;
    }
    if (callerIt->second.referenceToArray != paramInfo.referenceToArray ||
        callerIt->second.pointerToArray != paramInfo.pointerToArray ||
        callerIt->second.referenceToVector != paramInfo.referenceToVector ||
        callerIt->second.pointerToVector != paramInfo.pointerToVector ||
        callerIt->second.referenceToBuffer != paramInfo.referenceToBuffer ||
        callerIt->second.pointerToBuffer != paramInfo.pointerToBuffer) {
      error = "variadic parameter type mismatch";
      return false;
    }
    if (paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
        (callerIt->second.keyValueKeyKind != paramInfo.keyValueKeyKind ||
         callerIt->second.keyValueValueKind != paramInfo.keyValueValueKind)) {
      error = "variadic parameter type mismatch";
      return false;
    }
    if (sourceInfoOut != nullptr) {
      *sourceInfoOut = callerIt->second;
    }
    if (!emitAliasInstructions) {
      return true;
    }
    paramInfo.argsPackElementCount = callerIt->second.argsPackElementCount;
    paramInfo.argsPackElementKind = callerIt->second.argsPackElementKind;
    paramInfo.valueKind = callerIt->second.valueKind;
    if (!callerIt->second.structTypeName.empty()) {
      paramInfo.structTypeName = callerIt->second.structTypeName;
    }
    paramInfo.structSlotCount = callerIt->second.structSlotCount;
    paramInfo.keyValueKeyKind = callerIt->second.keyValueKeyKind;
    paramInfo.keyValueValueKind = callerIt->second.keyValueValueKind;
    paramInfo.referenceToArray = callerIt->second.referenceToArray;
    paramInfo.pointerToArray = callerIt->second.pointerToArray;
    paramInfo.referenceToVector = callerIt->second.referenceToVector;
    paramInfo.pointerToVector = callerIt->second.pointerToVector;
    paramInfo.referenceToBuffer = callerIt->second.referenceToBuffer;
    paramInfo.pointerToBuffer = callerIt->second.pointerToBuffer;
    paramInfo.isSoaVector = callerIt->second.isSoaVector;
    paramInfo.usesBuiltinCollectionLayout = callerIt->second.usesBuiltinCollectionLayout;
    paramInfo.isFileHandle = callerIt->second.isFileHandle;
    paramInfo.isFileError = callerIt->second.isFileError;
    paramInfo.isResult = callerIt->second.isResult;
    paramInfo.resultHasValue = callerIt->second.resultHasValue;
    paramInfo.resultValueKind = callerIt->second.resultValueKind;
    paramInfo.resultValueCollectionKind = callerIt->second.resultValueCollectionKind;
    paramInfo.resultValueMapKeyKind = callerIt->second.resultValueMapKeyKind;
    paramInfo.resultValueIsFileHandle = callerIt->second.resultValueIsFileHandle;
    paramInfo.resultErrorType = callerIt->second.resultErrorType;
    paramInfo.targetsUninitializedStorage = callerIt->second.targetsUninitializedStorage;
    calleeLocals.emplace(param.name(), paramInfo);
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(callerIt->second.index));
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(paramInfo.index));
    return true;
  };

  auto recoverStructPackTypeFromArguments = [&]() -> bool {
    if (paramInfo.argsPackElementKind != LocalInfo::Kind::Value ||
        paramInfo.keyValueKeyKind == LocalInfo::ValueKind::Unknown ||
        paramInfo.keyValueValueKind == LocalInfo::ValueKind::Unknown ||
        !paramInfo.structTypeName.empty()) {
      return true;
    }
    std::string declaredElementType;
    if (!extractArgsPackElementTypeName(param, declaredElementType) ||
        !namesExplicitExperimentalKeyValueType(declaredElementType)) {
      return true;
    }

    std::string inferredStructType;
    auto observeStructType = [&](const std::string &candidateStructType) -> bool {
      if (candidateStructType.empty()) {
        return true;
      }
      if (inferredStructType.empty()) {
        inferredStructType = candidateStructType;
        return true;
      }
      if (candidateStructType != inferredStructType) {
        error = "variadic parameter type mismatch";
        return false;
      }
      return true;
    };

    for (HirExprPtr packedArg : packedArgs) {
      if (packedArg == nullptr) {
        continue;
      }
      if (packedArg->isSpread) {
        if (packedArg->kind() != HirExprKind::Name) {
          continue;
        }
        auto callerIt = callerLocals.find(packedArg->name());
        if (callerIt == callerLocals.end() || !callerIt->second.isArgsPack) {
          continue;
        }
        if (!observeStructType(callerIt->second.structTypeName)) {
          return false;
        }
        continue;
      }
      if (!observeStructType(inferStructExprPath(*packedArg, callerLocals))) {
        return false;
      }
    }

    if (!inferredStructType.empty()) {
      paramInfo.structTypeName = std::move(inferredStructType);
    }
    return true;
  };

  if (!recoverStructPackTypeFromArguments()) {
    return false;
  }

  const bool isStructPack =
      !paramInfo.structTypeName.empty() &&
      paramInfo.argsPackElementKind == LocalInfo::Kind::Value;
  const bool isWrappedStructPack =
      !paramInfo.structTypeName.empty() &&
      (paramInfo.argsPackElementKind == LocalInfo::Kind::Pointer ||
       paramInfo.argsPackElementKind == LocalInfo::Kind::Reference);

  // A pack of an owning struct owns its elements, so a forwarded pack is copied element by element, not aliased.
  const bool packOwnsElements =
      isStructPack && structOwnsResources && structOwnsResources(paramInfo.structTypeName);
  if (packedArgs.size() == 1) {
    const HirExprView packedArg = *packedArgs.front();
    if (!packOwnsElements && emitArgsPackAlias(packedArg, true)) {
      return true;
    }
    if (packedArg.isSpread && !packOwnsElements) {
      if (error.empty()) {
        error = "native backend requires spread variadic forwarding to use an args<T> parameter";
      }
      return false;
    }
  }
  if (isStructPack) {
    if (!resolveStructSlotLayout(paramInfo.structTypeName, structLayout)) {
      return false;
    }
    paramInfo.structSlotCount = structLayout.totalSlots;
  } else if (paramInfo.valueKind == LocalInfo::ValueKind::Unknown &&
             !paramInfo.isSoaVector &&
             !isWrappedStructPack) {
    error = "native backend only supports numeric/bool/string variadic args parameters";
    return false;
  }

  const int32_t baseLocal = nextLocal;
  int32_t totalPackedCount = 0;
  std::vector<LocalInfo> spreadSourceInfos;
  spreadSourceInfos.reserve(packedArgs.size());
  for (HirExprPtr packedArg : packedArgs) {
    if (packedArg == nullptr) {
      continue;
    }
    if (!packedArg->isSpread) {
      if (isStructPack) {
        if (inferStructExprPath(*packedArg, callerLocals) != paramInfo.structTypeName) {
          error = "variadic parameter type mismatch";
          return false;
        }
      } else if (!validatePackedValueExpr(*packedArg)) {
        return false;
      }
      if (packedArg->kind() == HirExprKind::Name) {
        auto callerIt = callerLocals.find(packedArg->name());
        if (callerIt != callerLocals.end()) {
          preserveBuiltinCollectionLayout(callerIt->second);
        }
      }
      ++totalPackedCount;
      continue;
    }

    LocalInfo spreadSourceInfo;
    if (!emitArgsPackAlias(*packedArg, false, &spreadSourceInfo)) {
      if (error.empty()) {
        error = "native backend requires spread variadic forwarding to use an args<T> parameter";
      }
      return false;
    }
    if (spreadSourceInfo.argsPackElementCount < 0) {
      error = "native backend requires known-size args<T> packs for mixed variadic forwarding";
      return false;
    }
    totalPackedCount += spreadSourceInfo.argsPackElementCount;
    preserveBuiltinCollectionLayout(spreadSourceInfo);
    spreadSourceInfos.push_back(spreadSourceInfo);
  }
  const int32_t elementSlotCount = isStructPack ? structLayout.totalSlots : 1;
  nextLocal += 1 + totalPackedCount * elementSlotCount;
  emitInstruction(IrOpcode::PushI32, static_cast<uint64_t>(totalPackedCount));
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));

  size_t spreadInfoIndex = 0;
  int32_t destElementIndex = 0;
  for (HirExprPtr packedArg : packedArgs) {
    if (packedArg == nullptr) {
      continue;
    }

    if (!packedArg->isSpread) {
      const int32_t destLocal = baseLocal + 1 + destElementIndex * elementSlotCount;
      if (isStructPack) {
        if (!emitStructPackedValueToSlots(*packedArg, destLocal)) {
          return false;
        }
      } else {
        if (!emitPackedValueToLocal(*packedArg, destLocal)) {
          return false;
        }
      }
      ++destElementIndex;
      continue;
    }

    const LocalInfo &spreadSourceInfo = spreadSourceInfos[spreadInfoIndex++];
    const int32_t sourcePtrLocal = allocTempLocal();
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(spreadSourceInfo.index));
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(sourcePtrLocal));
    for (int32_t spreadIndex = 0; spreadIndex < spreadSourceInfo.argsPackElementCount; ++spreadIndex) {
      const int32_t destLocal = baseLocal + 1 + destElementIndex * elementSlotCount;
      const uint64_t offsetBytes =
          static_cast<uint64_t>(1 + spreadIndex * elementSlotCount) * IrSlotBytes;
      if (isStructPack) {
        const int32_t srcElementPtrLocal = allocTempLocal();
        emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(sourcePtrLocal));
        if (offsetBytes != 0) {
          emitInstruction(IrOpcode::PushI64, offsetBytes);
          emitInstruction(IrOpcode::AddI64, 0);
        }
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(srcElementPtrLocal));
        if (!emitStructCopySlots(destLocal, srcElementPtrLocal, structLayout.totalSlots) ||
            !emitPackElementCopyHelper(destLocal, srcElementPtrLocal)) {
          return false;
        }
      } else {
        emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(sourcePtrLocal));
        if (offsetBytes != 0) {
          emitInstruction(IrOpcode::PushI64, offsetBytes);
          emitInstruction(IrOpcode::AddI64, 0);
        }
        emitInstruction(IrOpcode::LoadIndirect, 0);
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destLocal));
      }
      ++destElementIndex;
    }
  }

  paramInfo.argsPackElementCount = totalPackedCount;
  calleeLocals.emplace(param.name(), paramInfo);
  emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(paramInfo.index));
  return true;
}

} // namespace primec::ir_lowerer
