#include "inline/IrLowererInlineParamHelpers.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "structs/IrLowererCLayoutStruct.h"
#include "calls/IrLowererReferenceCallAddress.h"
#include "inline/IrLowererInlinePackedArgs.h"
#include "inline/IrLowererInlineParamArgumentInfo.h"

#include "calls/IrLowererCallHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "collections/IrLowererKeyValueConstructorRewrite.h"

#include <string_view>

namespace primec::ir_lowerer {

bool isBlockPlaceArgumentExpr(
    const HirExprView &expr,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const HirExprView &)> &isElementPlace) {
  return isSimpleCallName(expr, "block") && expr.args().empty() && !expr.bodyArguments().empty() &&
         !expr.bodyArguments().back().isBinding &&
         !isOwnedTemporaryArgumentExpr(expr, resolveDefinitionCall, isElementPlace);
}

// Whether `callee` is declared `return<Reference<T>>`; `referentTypeOut` is the text of T.
bool definitionReturnsReference(const HirDefinitionView &callee, std::string &referentTypeOut) {
  for (const HirExprTransformView transform : callee.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    std::string base;
    std::string argList;
    if (splitTemplateTypeName(
            trimTemplateTypeText(transform.templateArgs.front()), base, argList)) {
      if (normalizeCollectionBindingTypeName(base) != "Reference") {
        return false;
      }
      referentTypeOut = trimTemplateTypeText(argList);
      return true;
    }
  }
  return false;
}

bool callReturnsReference(const HirExprView &call,
                          const ResolveInlineParameterDefinitionCallFn &resolveDefinitionCall,
                          const ResolveInlineParameterDefinitionCallFn &resolveMethodCall,
                          std::string &error) {
  if (call.kind() != HirExprKind::Call || call.isBinding) {
    return false;
  }
  // A builtin method has no definition: probe without leaking a resolution error.
  const std::string priorError = error;
  HirDefinitionPtr callee =
      call.isMethodCall ? resolveMethodCall(call) : resolveDefinitionCall(call);
  error = priorError;
  std::string referentType;
  return callee != nullptr && definitionReturnsReference(*callee, referentType);
}

namespace {

// Whether no parameter of the callee besides `borrowedIndex` can be used to write the borrowed argument: each is a
// plain scalar or another borrowed collection record. A `mut`, `Reference` or `Pointer` parameter, a closure or an
// argument pack could reach the argument's storage, so a callee that has one keeps its copy.
bool otherParametersCannotWriteBorrowedArgument(
    const HirExprViewRange &callParams,
    size_t borrowedIndex,
    const InferInlineParameterLocalInfoFn &inferCallParameterLocalInfo) {
  for (size_t i = 0; i < callParams.size(); ++i) {
    if (i == borrowedIndex) {
      continue;
    }
    LocalInfo other;
    std::string ignoredError;
    if (!inferCallParameterLocalInfo(callParams[i], other, ignoredError)) {
      return false;
    }
    const bool scalar = other.structTypeName.empty() &&
                        other.valueKind != LocalInfo::ValueKind::Unknown &&
                        other.valueKind != LocalInfo::ValueKind::String;
    const bool borrowedRecord =
        !other.structTypeName.empty() && isCollectionVectorRecordPath(other.structTypeName);
    if (other.kind != LocalInfo::Kind::Value || other.isMutable || other.isArgsPack ||
        other.isFileHandle || other.isFileError || other.isResult || !(scalar || borrowedRecord) ||
        parameterHasTransform(callParams[i], "mut") ||
        parameterHasTransform(callParams[i], "move")) {
      return false;
    }
  }
  return true;
}

bool isCanonicalBuiltinSoaBridgePath(const std::string &calleePath) {
  auto matchesPath = [&](std::string_view path) {
    return calleePath == path || calleePath.rfind(std::string(path) + "__", 0) == 0;
  };
  return matchesPath(collection_helpers::kCanonicalSoaCount) ||
         matchesPath(collection_helpers::kCanonicalSoaCount) ||
         matchesPath(collection_helpers::kCanonicalSoaCountRef) ||
         matchesPath(collection_helpers::kCanonicalSoaGet) ||
         matchesPath(collection_helpers::kCanonicalSoaGetRef) ||
         matchesPath(collection_helpers::kCanonicalSoaRef) ||
         matchesPath(collection_helpers::kCanonicalSoaRefRef) ||
         matchesPath(collection_helpers::kCanonicalSoaPush) ||
         matchesPath(collection_helpers::kCanonicalSoaReserve) ||
         matchesPath(collection_helpers::kCanonicalSoaFieldView) ||
         matchesPath(collection_helpers::kCanonicalSoaToAos) ||
         matchesPath(collection_helpers::kCanonicalSoaToAosRef);
}

bool isExperimentalSoaVectorStructPath(const std::string &structPath) {
  return soa_paths::isExperimentalColumnarVectorSpecializedTypePath(structPath);
}

bool isBuiltinVectorStructMatch(const std::string &expectedStruct, const std::string &argStruct) {
  return isCollectionVectorRecordPath(expectedStruct) &&
         normalizeCollectionBindingTypeName(argStruct) == "vector";
}

bool isBuiltinSoaToAosStructMatch(const std::string &calleePath,
                                  const std::string &expectedStruct,
                                  const std::string &argStruct) {
  if (!isExperimentalSoaVectorStructPath(expectedStruct) ||
      isExperimentalSoaVectorStructPath(argStruct)) {
    return false;
  }
  if (normalizeCollectionBindingTypeName(argStruct) != "soa") {
    return false;
  }
  return isCanonicalBuiltinSoaBridgePath(calleePath);
}

bool isKnownStdGfxStructAlias(std::string_view bareName) {
  return bareName == "GraphicsSubstrate" || bareName == "SubstrateWindowConfig" ||
         bareName == "SubstrateDeviceConfig" || bareName == "SubstrateSwapchainConfig" ||
         bareName == "SubstrateMeshConfig" || bareName == "SubstratePipelineConfig" ||
         bareName == "SubstrateFrameConfig" || bareName == "SubstrateRenderPassConfig" ||
         bareName == "SubstrateDrawMeshConfig" || bareName == "SubstrateRenderPassEndConfig";
}

bool isStdGfxStructAliasMatch(const std::string &expectedStruct, const std::string &argStruct) {
  auto matchesBareToQualified = [](const std::string &bare, const std::string &qualified) {
    if (bare.find('/') != std::string::npos || !isKnownStdGfxStructAlias(bare)) {
      return false;
    }
    return qualified == std::string("/std/gfx/") + bare ||
           qualified == std::string("/std/gfx/experimental/") + bare;
  };
  return matchesBareToQualified(expectedStruct, argStruct) ||
         matchesBareToQualified(argStruct, expectedStruct);
}

// `[String] text` after `import /std/text/*` against the argument's /std/text/String.
bool isStdTextStructAliasMatch(const std::string &expected, const std::string &arg) {
  return (expected == "String" && arg == "/std/text/String") ||
         (expected == "/std/text/String" && arg == "String");
}

// A struct parameter declared with a bare type name (e.g. a nested-namespace helper's
// `[SubstrateDeviceConfig] config`) whose argument resolves to that struct's qualified path
// matches in isStructParamMatch, but the parameter's stored structTypeName stays bare and a
// layout lookup keyed on it fails; canonicalize to the qualified spelling before storing it.
// Only the rooted-slash and std-gfx/std-text alias matches: the builtin vector-to-soa
// bridges keep the collection's generic backing-type spelling.
std::string canonicalStructTypeName(const std::string &expectedStruct,
                                    const std::string &argStruct) {
  if (expectedStruct == argStruct) {
    return expectedStruct;
  }
  if (!expectedStruct.empty() && expectedStruct.front() != '/' && !argStruct.empty() &&
      argStruct.front() == '/' &&
      (argStruct.substr(1) == expectedStruct ||
       isStdTextStructAliasMatch(expectedStruct, argStruct) ||
       isStdGfxStructAliasMatch(expectedStruct, argStruct))) {
    return argStruct;
  }
  return expectedStruct;
}

bool isStructParamMatch(const std::string &calleePath,
                        const std::string &expectedStruct,
                        const std::string &argStruct) {
  auto matchesOptionalRootSlash = [](const std::string &left, const std::string &right) {
    if (left == right) {
      return true;
    }
    if (!left.empty() && left.front() == '/' && left.substr(1) == right) {
      return true;
    }
    return !right.empty() && right.front() == '/' && right.substr(1) == left;
  };
  return matchesOptionalRootSlash(expectedStruct, argStruct) ||
         isBuiltinVectorStructMatch(expectedStruct, argStruct) ||
         isBuiltinSoaToAosStructMatch(calleePath, expectedStruct, argStruct) ||
         isStdTextStructAliasMatch(expectedStruct, argStruct) ||
         isStdGfxStructAliasMatch(expectedStruct, argStruct);
}

bool resolveBuiltinSoaToAosStorageField(const StructSlotLayoutInfo &layout,
                                        StructSlotFieldInfo &fieldOut) {
  if (resolveStructSlotFieldByName(layout.fields, "storage", fieldOut)) {
    return true;
  }
  if (layout.fields.size() == 1 && layout.fields.front().slotCount >= 5) {
    fieldOut = layout.fields.front();
    return true;
  }
  return false;
}

void emitCopyBuiltinSoaToAosSlotToLocal(int32_t destLocal,
                                        int32_t srcPtrLocal,
                                        int32_t srcSlotOffset,
                                        const EmitInstructionFn &emitInstruction) {
  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(srcPtrLocal));
  if (srcSlotOffset != 0) {
    emitInstruction(IrOpcode::PushI64, static_cast<uint64_t>(srcSlotOffset) * IrSlotBytes);
    emitInstruction(IrOpcode::AddI64, 0);
  }
  emitInstruction(IrOpcode::LoadIndirect, 0);
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destLocal));
}

bool emitBuiltinSoaToAosStructBridge(int32_t destBaseLocal,
                                     int32_t srcPtrLocal,
                                     const StructSlotLayoutInfo &layout,
                                     const EmitInstructionFn &emitInstruction,
                                     std::string &error) {
  StructSlotFieldInfo storageField;
  if (!resolveBuiltinSoaToAosStorageField(layout, storageField) || storageField.slotCount < 5) {
    error = std::string("internal error: builtin soa ") + collection_helpers::kToAos +
            " bridge requires " + std::string(collection_paths::kSoaVectorTypeName) +
            " storage layout";
    return false;
  }

  // Struct locals store their payload-slot count in the leading header slot.
  // The experimental wrapper path expects a concrete columnar-vector header first,
  // then the flattened nested SoaColumn<T> field starting at its slot offset.
  emitInstruction(IrOpcode::PushI32,
                  static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1)));
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destBaseLocal));

  const int32_t storageBaseLocal = destBaseLocal + storageField.slotOffset;
  // Nested struct fields include their own leading slot-count header. Seed that
  // header explicitly, then copy the builtin columnar-vector payload slots after the
  // builtin vector's own header.
  emitInstruction(IrOpcode::PushI32,
                  static_cast<uint64_t>(static_cast<int32_t>(storageField.slotCount - 1)));
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(storageBaseLocal));
  emitCopyBuiltinSoaToAosSlotToLocal(storageBaseLocal + 1, srcPtrLocal, 1, emitInstruction);
  emitCopyBuiltinSoaToAosSlotToLocal(storageBaseLocal + 2, srcPtrLocal, 2, emitInstruction);
  emitCopyBuiltinSoaToAosSlotToLocal(storageBaseLocal + 3, srcPtrLocal, 3, emitInstruction);
  emitInstruction(IrOpcode::PushI32, 0);
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(storageBaseLocal + 4));
  return true;
}

// Whether `arg` calls a definition declared `return<Reference<T>>`: the call yields the address of its referent, which
// a `Reference<T>` or `[T mut]` scalar parameter takes as it is instead of borrowing a temporary copy of it.
bool isReferenceReturningCallExpr(
    const HirExprView &arg, const ResolveInlineParameterDefinitionCallFn &resolveDefinitionCall) {
  if (arg.kind() != HirExprKind::Call || arg.isMethodCall || arg.isBinding ||
      !resolveDefinitionCall) {
    return false;
  }
  HirDefinitionPtr callee = resolveDefinitionCall(arg);
  std::string referentType;
  return callee != nullptr && definitionReturnsReference(*callee, referentType);
}

bool resolveIdentityReferenceForwardParamIndex(const HirDefinitionView &callee, size_t &indexOut) {
  indexOut = 0;
  if (!callee.returnExpr.has_value() || !callee.statements.empty()) {
    return false;
  }
  const HirExprView returnExpr = *callee.returnExpr;
  if (returnExpr.kind() != HirExprKind::Name) {
    return false;
  }
  for (size_t i = 0; i < callee.parameters.size(); ++i) {
    if (callee.parameters[i].name() == returnExpr.name()) {
      indexOut = i;
      return true;
    }
  }
  return false;
}

bool peelMapReferenceReceiverExpr(
    const HirExprView &receiverExpr,
    const ResolveInlineParameterDefinitionCallFn &resolveDefinitionCall,
    HirBuiltExpr &peeledOut) {
  HirExprPtr current = HirExprPtr(receiverExpr);
  bool changed = false;
  for (size_t peelSteps = 0; peelSteps < 8; ++peelSteps) {
    if (current->kind() != HirExprKind::Call) {
      break;
    }
    if ((isSimpleCallName(*current, "location") || isSimpleCallName(*current, "dereference")) &&
        current->args().size() == 1) {
      current = HirExprPtr(current->args().front());
      changed = true;
      continue;
    }
    if (current->isMethodCall || !resolveDefinitionCall) {
      break;
    }
    HirDefinitionPtr callee = resolveDefinitionCall(*current);
    size_t forwardedParamIndex = 0;
    if (callee == nullptr ||
        !resolveIdentityReferenceForwardParamIndex(*callee, forwardedParamIndex) ||
        forwardedParamIndex >= current->args().size()) {
      break;
    }
    current = HirExprPtr(current->args()[forwardedParamIndex]);
    changed = true;
  }
  if (!changed) {
    return false;
  }
  peeledOut = current->toExpr();
  return true;
}

bool rewriteMapReferenceFieldAccessReceiverExpr(
    const HirExprView &argExpr,
    const ResolveInlineParameterDefinitionCallFn &resolveDefinitionCall,
    HirBuiltExpr &rewrittenExpr) {
  if (argExpr.kind() != HirExprKind::Call || !argExpr.isFieldAccess || argExpr.args().size() != 1) {
    return false;
  }
  HirBuiltExpr peeledReceiver;
  if (!peelMapReferenceReceiverExpr(
          argExpr.args().front(), resolveDefinitionCall, peeledReceiver)) {
    return false;
  }
  rewrittenExpr = argExpr.toExpr();
  rewrittenExpr.mutableArgs().front() = std::move(peeledReceiver);
  return true;
}

bool isMapLikeStructTypeName(const std::string &structTypeName) {
  if (structTypeName.empty()) {
    return false;
  }
  const std::string experimentalKeyValueType = keyValueStorageStructRootPath();
  return normalizeCollectionBindingTypeName(structTypeName) == "map" ||
         structTypeName == experimentalKeyValueType ||
         structTypeName.rfind(experimentalKeyValueType + "__", 0) == 0;
}

bool shouldRewriteMapReferenceReceiverForParam(const LocalInfo &paramInfo) {
  const bool hasKeyValueKinds = paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
                                paramInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown;
  if (paramInfo.structTypeName.empty()) {
    return hasKeyValueKinds && (paramInfo.kind == LocalInfo::Kind::Value ||
                                paramInfo.kind == LocalInfo::Kind::Reference ||
                                paramInfo.kind == LocalInfo::Kind::Pointer);
  }
  if (paramInfo.kind == LocalInfo::Kind::Value || paramInfo.kind == LocalInfo::Kind::Reference ||
      paramInfo.kind == LocalInfo::Kind::Pointer) {
    return isMapLikeStructTypeName(paramInfo.structTypeName);
  }
  return false;
}

} // namespace

bool emitInlineDefinitionCallParameters(const InlineDefinitionCallParameters &parameters) {
  const HirParameterList &callParams = parameters.callParams;
  const std::vector<HirExprPtr> &orderedArgs = parameters.orderedArgs;
  const std::vector<HirExprPtr> &packedArgs = parameters.packedArgs;
  const size_t packedParamIndex = parameters.packedParamIndex;
  const std::string &calleePath = parameters.calleePath;
  const LocalMap &callerLocals = parameters.callerLocals;
  int32_t &nextLocal = parameters.nextLocal;
  LocalMap &calleeLocals = parameters.calleeLocals;
  const InferInlineParameterLocalInfoFn &inferCallParameterLocalInfo =
      parameters.inferCallParameterLocalInfo;
  const ExprPredicateFn &isStringBinding = parameters.isStringBinding;
  const EmitInlineParameterStringValueFn &emitStringValueForCall =
      parameters.emitStringValueForCall;
  const InferInlineParameterStructExprPathFn &inferStructExprPath = parameters.inferStructExprPath;
  const InferInlineParameterExprKindFn &inferExprKind = parameters.inferExprKind;
  const ResolveInlineParameterDefinitionCallFn &resolveDefinitionCall =
      parameters.resolveDefinitionCall;
  const ExprPredicateFn &isBuiltinVectorElementPlace = parameters.isBuiltinVectorElementPlace;
  const ExprPredicateFn &isTemporaryCopySource = parameters.isTemporaryCopySource;
  const ResolveInlineParameterStructSlotLayoutFn &resolveStructSlotLayout =
      parameters.resolveStructSlotLayout;
  const ExprLocalsPredicateFn &emitExpr = parameters.emitExpr;
  const EmitInlineParameterStructCopySlotsFn &emitStructCopySlots = parameters.emitStructCopySlots;
  const Int32ProviderFn &allocTempLocal = parameters.allocTempLocal;
  const EmitInstructionFn &emitInstruction = parameters.emitInstruction;
  const TrackInlineParameterFileHandleFn &trackFileHandleLocal = parameters.trackFileHandleLocal;
  std::string &error = parameters.error;
  const InferInlineParameterExprLocalInfoFn &inferExprLocalInfo = parameters.inferExprLocalInfo;
  const SizeProviderFn &instructionCount = parameters.instructionCount;
  const PatchInstructionImmFn &patchInstructionImm = parameters.patchInstructionImm;
  const ActionFn &emitArrayIndexOutOfBounds = parameters.emitArrayIndexOutOfBounds;
  const EmitInlineParameterStructCopyHelperFn &emitStructCopyHelper =
      parameters.emitStructCopyHelper;
  const EmitInlineParameterResultOkArgumentFn &emitResultOkArgument =
      parameters.emitResultOkArgument;
  const std::function<bool(const std::string &)> &structOwnsResources =
      parameters.structOwnsResources;
  for (size_t i = 0; i < callParams.size(); ++i) {
    const HirExprView param = callParams[i];
    HirExprPtr orderedArg = (i < orderedArgs.size()) ? orderedArgs[i] : nullptr;
    // `[T copy]` (docs/spec/value-lifecycle.md, Parameter Passing): the callee gets its own copy
    // instead of a borrow, except of a `move(x)` argument or a temporary, handed over as is.
    // A `move` parameter given `block() { seed }` gets a copy of the place `seed`, which its owner keeps destroying.
    const bool movesBlockPlace =
        orderedArg != nullptr && parameterHasTransform(param, "move") &&
        isBlockPlaceArgumentExpr(*orderedArg,
                                 makeCallOrMethodResolver(resolveDefinitionCall,
                                                          parameters.resolveMethodCallDefinition,
                                                          callerLocals),
                                 isBuiltinVectorElementPlace);
    const bool isCopyParam =
        (parameterHasTransform(param, "copy") || movesBlockPlace) &&
        (orderedArg == nullptr ||
         (!isOwnedTemporaryArgumentExpr(
              *orderedArg,
              makeCallOrMethodResolver(
                  resolveDefinitionCall, parameters.resolveMethodCallDefinition, callerLocals),
              isBuiltinVectorElementPlace) &&
          !isSimpleCallName(*orderedArg, "move")));
    // A binding passed to a `move` parameter is the callee's now.
    if (orderedArg != nullptr && orderedArg->kind() == HirExprKind::Name &&
        parameterHasTransform(param, "move")) {
      emitReleaseDropFlag(callerLocals, orderedArg->name(), emitInstruction);
    }
    LocalInfo paramInfo;
    if (!inferCallParameterLocalInfo(param, paramInfo, error)) {
      return false;
    }
    if (paramInfo.isFileHandle) {
      paramInfo.structTypeName.clear();
    }
    // A `vector<T>` parameter of struct elements reads them inline: take the element slot count from the
    // argument (a vector local, or a `Reference`/`Pointer` to one such as a `[ref]` capture).
    const bool paramIsVectorish =
        paramInfo.kind == LocalInfo::Kind::Vector ||
        (paramInfo.kind == LocalInfo::Kind::Reference && paramInfo.referenceToVector) ||
        (paramInfo.kind == LocalInfo::Kind::Pointer && paramInfo.pointerToVector);
    if (orderedArg != nullptr && inferExprLocalInfo && paramIsVectorish &&
        paramInfo.valueKind == LocalInfo::ValueKind::Unknown &&
        paramInfo.vectorStructElementSlotCount == 0) {
      LocalInfo inferredArgInfo;
      std::string inferredArgError;
      if (inferExprLocalInfo(*orderedArg, callerLocals, inferredArgInfo, inferredArgError) &&
          inferredArgInfo.valueKind == LocalInfo::ValueKind::Unknown) {
        paramInfo.vectorStructElementSlotCount = inferredArgInfo.vectorStructElementSlotCount;
      }
    }
    if (orderedArg != nullptr && inferExprLocalInfo && paramInfo.kind == LocalInfo::Kind::Value &&
        paramInfo.valueKind == LocalInfo::ValueKind::Unknown && paramInfo.structTypeName.empty() &&
        !paramInfo.isFileHandle && !paramInfo.isFileError && !paramInfo.isResult) {
      LocalInfo inferredArgInfo;
      std::string inferredArgError;
      if (!inferExprLocalInfo(*orderedArg, callerLocals, inferredArgInfo, inferredArgError)) {
        error = inferredArgError;
        return false;
      }
      if (inferredArgInfo.kind != LocalInfo::Kind::Value ||
          !inferredArgInfo.structTypeName.empty() || inferredArgInfo.isFileHandle ||
          inferredArgInfo.isFileError || inferredArgInfo.isResult) {
        const bool paramIsMutable = paramInfo.isMutable;
        const bool paramIsArgsPack = paramInfo.isArgsPack;
        const int32_t paramArgsPackElementCount = paramInfo.argsPackElementCount;
        paramInfo = inferredArgInfo;
        paramInfo.index = 0;
        paramInfo.isMutable = paramIsMutable;
        paramInfo.isArgsPack = paramIsArgsPack;
        paramInfo.argsPackElementCount = paramArgsPackElementCount;
      }
    }
    if (orderedArg != nullptr && inferExprLocalInfo &&
        (paramInfo.isSoaVector ||
         (paramInfo.kind == LocalInfo::Kind::Reference && paramInfo.referenceToVector) ||
         (paramInfo.kind == LocalInfo::Kind::Pointer && paramInfo.pointerToVector))) {
      LocalInfo inferredArgInfo;
      std::string inferredArgError;
      if (!inferExprLocalInfo(*orderedArg, callerLocals, inferredArgInfo, inferredArgError)) {
        error = inferredArgError;
        return false;
      }
      if (inferredArgInfo.usesBuiltinCollectionLayout && inferredArgInfo.isSoaVector) {
        paramInfo.usesBuiltinCollectionLayout = true;
      }
    }
    const bool isPackedParam =
        i == packedParamIndex &&
        (paramInfo.isArgsPack || !packedArgs.empty() || orderedArg == nullptr);
    const bool reserveIndexEarly = isPackedParam || !paramInfo.structTypeName.empty() ||
                                   paramInfo.keyValueKeyKind == LocalInfo::ValueKind::Unknown ||
                                   paramInfo.keyValueValueKind == LocalInfo::ValueKind::Unknown;
    if (reserveIndexEarly) {
      paramInfo.index = nextLocal++;
    } else {
      paramInfo.index = -1;
    }

    if (isPackedParam) {
      if (!emitInlinePackedCallParameter(param,
                                         paramInfo,
                                         packedArgs,
                                         callerLocals,
                                         nextLocal,
                                         calleeLocals,
                                         emitStringValueForCall,
                                         inferStructExprPath,
                                         inferExprKind,
                                         resolveDefinitionCall,
                                         resolveStructSlotLayout,
                                         emitExpr,
                                         emitStructCopySlots,
                                         allocTempLocal,
                                         emitInstruction,
                                         error,
                                         inferExprLocalInfo,
                                         isTemporaryCopySource,
                                         emitStructCopyHelper,
                                         structOwnsResources)) {
        return false;
      }
      continue;
    }

    if (orderedArg != nullptr) {
      bool boundCLayout = false;
      std::vector<IrInstruction> cLayoutInstructions;
      int32_t callAddressLocal = -1;
      if (parameters.cLayoutOf && parameters.instructions != nullptr &&
          parameters.structNames != nullptr && isStructValueKind(paramInfo)) {
        if (const auto layout = parameters.cLayoutOf(paramInfo.structTypeName)) {
          bool builtFromConstructor = false;
          const CLayoutBuildServices build{*parameters.structNames,
                                           resolveDefinitionCall,
                                           emitExpr,
                                           allocTempLocal,
                                           inferStructExprPath,
                                           *parameters.instructions,
                                           error};
          if (!bindCLayoutParameterFromConstructor(build,
                                                   param,
                                                   paramInfo,
                                                   *orderedArg,
                                                   callerLocals,
                                                   nextLocal,
                                                   calleeLocals,
                                                   layout,
                                                   builtFromConstructor)) {
            return false;
          }
          if (builtFromConstructor) {
            continue;
          }
        }
      }
      const bool slotElementArg =
          parameters.cLayoutOf && isStructValueKind(paramInfo) &&
          paramInfo.kind != LocalInfo::Kind::Reference && isCLayoutSlotElementExpr(*orderedArg) &&
          inferStructExprPath(*orderedArg, callerLocals) == paramInfo.structTypeName &&
          parameters.cLayoutOf(paramInfo.structTypeName) != nullptr;
      const CLayoutSlotLayout slotLayout = cLayoutSlotLayoutOf(resolveStructSlotLayout);
      if (slotElementArg ||
          (parameters.cLayoutOf && isStructValueKind(paramInfo) &&
           paramInfo.kind != LocalInfo::Kind::Reference &&
           isCLayoutCallExpr(
               *orderedArg, paramInfo.structTypeName, callerLocals, inferStructExprPath) &&
           parameters.cLayoutOf(paramInfo.structTypeName) != nullptr)) {
        // A call result is the address of its bytes: evaluate it, then copy it into the parameter.
        if (!emitExpr(*orderedArg, callerLocals)) {
          return false;
        }
        callAddressLocal = allocTempLocal();
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(callAddressLocal));
      }
      if (!bindCLayoutInlineParameter(
              param,
              paramInfo,
              *orderedArg,
              callerLocals,
              nextLocal,
              calleeLocals,
              cLayoutInstructions,
              callAddressLocal,
              parameters.cLayoutOf ? parameters.cLayoutOf(paramInfo.structTypeName) : nullptr,
              boundCLayout,
              error,
              slotElementArg ? &slotLayout : nullptr)) {
        return false;
      }
      if (boundCLayout) {
        for (const IrInstruction &instruction : cLayoutInstructions) {
          emitInstruction(instruction.op, instruction.imm);
        }
        continue;
      }
    }

    if (parameters.cLayoutOf && paramInfo.kind == LocalInfo::Kind::Reference &&
        !paramInfo.structTypeName.empty()) {
      // A `Reference<S>` of a C-layout struct holds the machine address of the bytes, as a C-layout local does.
      paramInfo.cLayout = parameters.cLayoutOf(paramInfo.structTypeName);
    }

    // Uniform-field structs lower as array handles; a copy parameter still gets struct storage.
    // An `array<T>` of structs names the collection record of its element type, not a struct: it binds like any array
    // (the callee's body copies a `copy` parameter, `bindArrayCopyParameter`).
    const bool isCopiedStructArray = isCopyParam && paramInfo.kind == LocalInfo::Kind::Array &&
                                     !paramInfo.structTypeName.empty() &&
                                     !isCollectionVectorTypeText(paramInfo.structTypeName);
    if (orderedArg != nullptr && orderedArg->kind() == HirExprKind::Name && !isCopiedStructArray &&
        isDirectSequentialHandle(paramInfo)) {
      auto argIt = callerLocals.find(orderedArg->name());
      if (argIt != callerLocals.end() &&
          sequentialHandleKindsCompatible(paramInfo, argIt->second)) {
        preserveSequentialHandleArgumentInfo(paramInfo, argIt->second);
        emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(argIt->second.index));
        calleeLocals.emplace(param.name(), paramInfo);
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(paramInfo.index));
        continue;
      }
    }
    if (orderedArg != nullptr && inferExprLocalInfo && paramInfo.kind == LocalInfo::Kind::Pointer) {
      LocalInfo inferredArgInfo;
      std::string inferredArgError;
      if (!inferExprLocalInfo(*orderedArg, callerLocals, inferredArgInfo, inferredArgError)) {
        error = inferredArgError;
        return false;
      }
      preservePointerTargetArgumentInfo(paramInfo, inferredArgInfo);
    }

    if (isStringBinding(param)) {
      if (!orderedArg) {
        error = "argument count mismatch";
        return false;
      }
      LocalInfo::StringSource source = LocalInfo::StringSource::None;
      int32_t index = -1;
      bool argvChecked = true;
      if (!emitStringValueForCall(*orderedArg, callerLocals, source, index, argvChecked)) {
        return false;
      }
      paramInfo.valueKind = LocalInfo::ValueKind::String;
      paramInfo.stringSource = source;
      paramInfo.stringIndex = index;
      paramInfo.argvChecked = argvChecked;
      calleeLocals.emplace(param.name(), paramInfo);
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(paramInfo.index));
      continue;
    }

    // `box.number` names a place inside a struct local: a scalar reference parameter takes its address (as
    // `location(box.number)` does) instead of borrowing a temporary copy, so a write reaches the field.
    auto isStructFieldPlaceExpr = [&](const HirExprView &arg, const auto &locals) -> bool {
      return arg.kind() == HirExprKind::Call && arg.isFieldAccess && arg.args().size() == 1 &&
             !inferStructExprPath(arg.args().front(), locals).empty();
    };
    auto emitFieldPlaceAddress = [&](const HirExprView &arg, const auto &locals) -> bool {
      HirBuiltExpr locationCall;
      locationCall.setKind(HirExprKind::Call);
      locationCall.setName("location");
      locationCall.sourceLine = arg.sourceLine;
      locationCall.sourceColumn = arg.sourceColumn;
      locationCall.mutableArgs().push_back(arg.toExpr());
      return emitExpr(locationCall, locals);
    };

    if (paramInfo.kind == LocalInfo::Kind::Value && paramInfo.isMutable && !isCopyParam &&
        paramInfo.structTypeName.empty() && !paramInfo.isFileHandle && !paramInfo.isFileError &&
        !paramInfo.isResult && paramInfo.valueKind != LocalInfo::ValueKind::Unknown &&
        paramInfo.valueKind != LocalInfo::ValueKind::String) {
      if (!orderedArg) {
        error = "argument count mismatch";
        return false;
      }
      const HirExprView argExpr = *orderedArg;
      auto emitMutableScalarReference = [&](const HirExprView &arg) -> bool {
        if (arg.kind() == HirExprKind::Name) {
          auto it = callerLocals.find(arg.name());
          if (it != callerLocals.end() && it->second.structTypeName.empty() &&
              it->second.valueKind == paramInfo.valueKind && !it->second.isFileHandle &&
              !it->second.isFileError && !it->second.isResult) {
            if (it->second.kind == LocalInfo::Kind::Reference && !it->second.referenceToArray &&
                !it->second.referenceToVector && !it->second.referenceToBuffer) {
              emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
              return true;
            }
            if (it->second.kind == LocalInfo::Kind::Value) {
              emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(it->second.index));
              return true;
            }
          }
        }

        if (isReferenceReturningCallExpr(arg, resolveDefinitionCall)) {
          ReferenceCallAddressScope addressScope;
          return emitExpr(arg, callerLocals);
        }
        if (isStructFieldPlaceExpr(arg, callerLocals)) {
          return emitFieldPlaceAddress(arg, callerLocals);
        }

        if (!emitExpr(arg, callerLocals)) {
          return false;
        }
        const int32_t tempLocal = allocTempLocal();
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(tempLocal));
        emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(tempLocal));
        return true;
      };

      if (!emitMutableScalarReference(argExpr)) {
        return false;
      }
      LocalInfo aliasedParamInfo = paramInfo;
      aliasedParamInfo.kind = LocalInfo::Kind::Reference;
      calleeLocals.emplace(param.name(), aliasedParamInfo);
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(aliasedParamInfo.index));
      continue;
    }

    if (paramInfo.kind == LocalInfo::Kind::Value && paramInfo.isMutable && !isCopyParam &&
        !paramInfo.isFileHandle && !paramInfo.structTypeName.empty()) {
      if (!orderedArg) {
        error = "argument count mismatch";
        return false;
      }
      HirBuiltExpr rewrittenMapReferenceArgExpr;
      HirExprPtr argExprPtr = orderedArg;
      if (shouldRewriteMapReferenceReceiverForParam(paramInfo) &&
          orderedArg->kind() == HirExprKind::Call &&
          rewriteMapReferenceFieldAccessReceiverExpr(
              *orderedArg, resolveDefinitionCall, rewrittenMapReferenceArgExpr)) {
        argExprPtr = &rewrittenMapReferenceArgExpr;
      }
      std::string argStruct = inferStructExprPath(*argExprPtr, callerLocals);
      if (argStruct.empty() ||
          !isStructParamMatch(calleePath, paramInfo.structTypeName, argStruct)) {
        error = "struct parameter type mismatch: expected " + paramInfo.structTypeName + ", got " +
                (argStruct.empty() ? std::string("<unknown>") : argStruct);
        return false;
      }
      const HirExprView argExpr = *argExprPtr;
      auto emitStructPointer = [&](const HirExprView &arg) -> bool {
        if (arg.kind() == HirExprKind::Name) {
          auto it = callerLocals.find(arg.name());
          if (it != callerLocals.end()) {
            if (it->second.kind == LocalInfo::Kind::Reference) {
              emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
              return true;
            }
            if (it->second.kind == LocalInfo::Kind::Value && !it->second.structTypeName.empty()) {
              emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
              return true;
            }
          }
        }
        return emitExpr(arg, callerLocals);
      };
      if (!emitStructPointer(argExpr)) {
        return false;
      }
      LocalInfo aliasedParamInfo = paramInfo;
      aliasedParamInfo.kind = LocalInfo::Kind::Reference;
      calleeLocals.emplace(param.name(), aliasedParamInfo);
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(aliasedParamInfo.index));
      continue;
    }

    if (paramInfo.kind == LocalInfo::Kind::Value && !paramInfo.isMutable && !isCopyParam &&
        !paramInfo.isFileHandle && !paramInfo.structTypeName.empty() && orderedArg != nullptr &&
        orderedArg->kind() == HirExprKind::Name) {
      auto argIt = callerLocals.find(orderedArg->name());
      if (argIt != callerLocals.end() && argIt->second.kind == LocalInfo::Kind::Value &&
          isStructParamMatch(calleePath, paramInfo.structTypeName, argIt->second.structTypeName) &&
          (paramInfo.keyValueKeyKind == LocalInfo::ValueKind::Unknown ||
           paramInfo.keyValueKeyKind == argIt->second.keyValueKeyKind) &&
          (paramInfo.keyValueValueKind == LocalInfo::ValueKind::Unknown ||
           paramInfo.keyValueValueKind == argIt->second.keyValueValueKind)) {
        emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(argIt->second.index));
        calleeLocals.emplace(param.name(), paramInfo);
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(paramInfo.index));
        continue;
      }
    }

    // A borrowed stdlib collection record (a parameter that is not `mut`, `copy` or `move`) named by a local or a
    // `Reference` is the callee's parameter as is: the callee reads the argument's storage in place, as its field
    // accessors do, instead of a copy of every slot, when nothing in the callee can write that storage.
    if (paramInfo.kind == LocalInfo::Kind::Value && !paramInfo.isMutable && !isCopyParam &&
        !paramInfo.isFileHandle && !parameterHasTransform(param, "move") &&
        !paramInfo.structTypeName.empty() &&
        isCollectionVectorRecordPath(paramInfo.structTypeName) && orderedArg != nullptr &&
        orderedArg->kind() == HirExprKind::Name) {
      auto argIt = callerLocals.find(orderedArg->name());
      const std::string argStruct = inferStructExprPath(*orderedArg, callerLocals);
      if (argIt != callerLocals.end() &&
          (argIt->second.kind == LocalInfo::Kind::Value ||
           argIt->second.kind == LocalInfo::Kind::Reference ||
           argIt->second.kind == LocalInfo::Kind::Vector) &&
          !argIt->second.isSoaVector && !argStruct.empty() &&
          isCollectionVectorRecordPath(argStruct) &&
          isStructParamMatch(calleePath, paramInfo.structTypeName, argStruct) &&
          otherParametersCannotWriteBorrowedArgument(callParams, i, inferCallParameterLocalInfo)) {
        LocalInfo borrowedParamInfo = paramInfo;
        borrowedParamInfo.structTypeName =
            canonicalStructTypeName(paramInfo.structTypeName, argStruct);
        if (!emitExpr(*orderedArg, callerLocals)) {
          return false;
        }
        calleeLocals.emplace(param.name(), borrowedParamInfo);
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(paramInfo.index));
        continue;
      }
    }

    if ((paramInfo.kind == LocalInfo::Kind::Value || isCopiedStructArray) &&
        !paramInfo.isFileHandle && !paramInfo.structTypeName.empty()) {
      if (!orderedArg) {
        error = "argument count mismatch";
        return false;
      }
      bool emittedResultOkArgument = false;
      if (emitResultOkArgument && !isCopiedStructArray) {
        const std::optional<bool> emitted =
            emitResultOkArgument(*orderedArg, paramInfo.structTypeName, callerLocals);
        if (emitted.has_value()) {
          if (!*emitted) {
            return false;
          }
          emittedResultOkArgument = true;
        }
      }
      std::string argStruct = emittedResultOkArgument
                                  ? paramInfo.structTypeName
                                  : inferStructExprPath(*orderedArg, callerLocals);
      const bool builtinSoaToAosStructBridge =
          isBuiltinSoaToAosStructMatch(calleePath, paramInfo.structTypeName, argStruct);
      if (argStruct.empty() ||
          !isStructParamMatch(calleePath, paramInfo.structTypeName, argStruct)) {
        error = "struct parameter type mismatch: expected " + paramInfo.structTypeName + ", got " +
                (argStruct.empty() ? std::string("<unknown>") : argStruct);
        return false;
      }
      LocalInfo copiedParamInfo = paramInfo;
      copiedParamInfo.structTypeName = canonicalStructTypeName(paramInfo.structTypeName, argStruct);
      // A builtin map `copy` parameter takes the copy path below like any other struct; a `move`, borrowed or
      // temporary map argument is the callee's as it is.
      if ((paramInfo.isMutable || isMapLikeStructTypeName(copiedParamInfo.structTypeName)) &&
          !isCopyParam) {
        if (!emitExpr(*orderedArg, callerLocals)) {
          return false;
        }
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(copiedParamInfo.index));
        calleeLocals.emplace(param.name(), copiedParamInfo);
        continue;
      }

      StructSlotLayoutInfo layout;
      if (!resolveStructSlotLayout(copiedParamInfo.structTypeName, layout)) {
        return false;
      }
      const int32_t baseLocal = nextLocal;
      nextLocal += layout.totalSlots;
      emitInstruction(IrOpcode::PushI32,
                      static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1)));
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
      emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(paramInfo.index));
      const int32_t srcPtrLocal = allocTempLocal();
      bool emittedStructArgsPackAccessArg = false;
      std::string accessName;
      if (orderedArg->kind() == HirExprKind::Call &&
          getBuiltinArrayAccessName(*orderedArg, accessName) && orderedArg->args().size() == 2) {
        const auto targetInfo = ir_lowerer::resolveArrayVectorAccessTargetInfo(
            orderedArg->args().front(), callerLocals);
        const bool isStructArgsPackAccess =
            targetInfo.isArgsPackTarget && !targetInfo.isVectorTarget &&
            !targetInfo.structTypeName.empty() && targetInfo.elemSlotCount > 0;
        if (isStructArgsPackAccess) {
          if (!ir_lowerer::emitArrayVectorIndexedAccess(
                  accessName,
                  orderedArg->args().front(),
                  orderedArg->args()[1],
                  callerLocals,
                  [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
                    return inferExprKind(valueExpr, valueLocals);
                  },
                  [&]() { return allocTempLocal(); },
                  [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
                    return emitExpr(valueExpr, valueLocals);
                  },
                  // TODO-5300 round 6: these three callbacks used to be
                  // hardcoded no-ops (emitArrayIndexOutOfBounds doing
                  // nothing, instructionCount always returning 0, and
                  // patchInstructionImm discarding every patch). That left
                  // emitArrayVectorIndexedAccess's bounds-check JumpIfZero
                  // placeholders permanently at imm=0, so an in-bounds
                  // access (the normal case) jumped to instruction 0 and
                  // restarted the whole function forever - the root cause
                  // of the std::bad_alloc crash on a struct args-pack
                  // element (e.g. args<Entry<K,V>>) passed directly as a
                  // struct-typed call argument. Forward the real callbacks
                  // when the caller bound them (the production ir_lowerer
                  // pipeline always does); fall back to the previous no-op
                  // behavior only if a caller left them unbound.
                  [&]() {
                    if (emitArrayIndexOutOfBounds) {
                      emitArrayIndexOutOfBounds();
                    }
                  },
                  [&]() -> size_t { return instructionCount ? instructionCount() : 0; },
                  emitInstruction,
                  [&](size_t index, uint64_t target) {
                    if (patchInstructionImm) {
                      patchInstructionImm(index, target);
                    }
                  },
                  error)) {
            return false;
          }
          emittedStructArgsPackAccessArg = true;
        }
      }
      if (!emittedStructArgsPackAccessArg && !emittedResultOkArgument &&
          !emitExpr(*orderedArg, callerLocals)) {
        return false;
      }
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
      if (builtinSoaToAosStructBridge) {
        if (!emitBuiltinSoaToAosStructBridge(
                baseLocal, srcPtrLocal, layout, emitInstruction, error)) {
          return false;
        }
      } else if (!emitStructCopySlots(baseLocal, srcPtrLocal, layout.totalSlots)) {
        return false;
      }
      if (isCopyParam && !builtinSoaToAosStructBridge && emitStructCopyHelper) {
        const int32_t destPtrLocal = allocTempLocal();
        emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
        bool ranHelper = false;
        if (!emitStructCopyHelper(
                destPtrLocal, srcPtrLocal, copiedParamInfo.structTypeName, ranHelper)) {
          return false;
        }
      }
      if (!builtinSoaToAosStructBridge && !emittedResultOkArgument &&
          (isTemporaryCopySource
               ? isTemporaryCopySource(*orderedArg)
               : shouldDisarmStructCopySourceExpr(*orderedArg, isBuiltinVectorElementPlace))) {
        emitDisarmTemporaryStructAfterCopy(
            emitInstruction, srcPtrLocal, copiedParamInfo.structTypeName);
      }
      calleeLocals.emplace(param.name(), copiedParamInfo);
      continue;
    }

    if (paramInfo.kind == LocalInfo::Kind::Reference && !paramInfo.structTypeName.empty()) {
      if (!orderedArg) {
        error = "argument count mismatch";
        return false;
      }
      std::string argStruct = inferStructExprPath(*orderedArg, callerLocals);
      // TODO-5380: a `Reference<vector<T>>` parameter is typed as the builtin
      // vector spelling; bind it to the argument's canonical Vector record.
      const bool borrowedVectorParam =
          paramInfo.referenceToVector && !paramInfo.isSoaVector &&
          normalizeCollectionBindingTypeName(paramInfo.structTypeName) == "vector" &&
          isCollectionVectorRecordPath(argStruct);
      if (argStruct.empty() ||
          (!borrowedVectorParam &&
           !isStructParamMatch(calleePath, paramInfo.structTypeName, argStruct))) {
        error = "struct parameter type mismatch: expected " + paramInfo.structTypeName + ", got " +
                (argStruct.empty() ? std::string("<unknown>") : argStruct);
        return false;
      }
      if (borrowedVectorParam) {
        paramInfo.structTypeName = argStruct;
      }
      const HirExprView argExpr = *orderedArg;
      auto emitStructReference = [&](const HirExprView &arg) -> bool {
        if (arg.kind() == HirExprKind::Name) {
          auto it = callerLocals.find(arg.name());
          if (it != callerLocals.end()) {
            if (it->second.kind == LocalInfo::Kind::Reference) {
              emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
              return true;
            }
            if (it->second.kind == LocalInfo::Kind::Value && !it->second.structTypeName.empty()) {
              emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
              return true;
            }
          }
        }
        // Struct-valued expressions already lower to a pointer to their storage.
        return emitExpr(arg, callerLocals);
      };
      if (!emitStructReference(argExpr)) {
        return false;
      }
      calleeLocals.emplace(param.name(), paramInfo);
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(paramInfo.index));
      continue;
    }

    if (paramInfo.kind == LocalInfo::Kind::Reference && paramInfo.structTypeName.empty() &&
        !paramInfo.referenceToArray && !paramInfo.referenceToVector &&
        !paramInfo.referenceToBuffer && !paramInfo.isFileHandle && !paramInfo.isFileError &&
        !paramInfo.isResult && paramInfo.valueKind != LocalInfo::ValueKind::Unknown &&
        paramInfo.valueKind != LocalInfo::ValueKind::String) {
      if (!orderedArg) {
        error = "argument count mismatch";
        return false;
      }
      const HirExprView argExpr = *orderedArg;
      auto emitScalarReference = [&](const HirExprView &arg) -> bool {
        if (arg.kind() == HirExprKind::Name) {
          auto it = callerLocals.find(arg.name());
          if (it != callerLocals.end() && it->second.structTypeName.empty() &&
              it->second.valueKind == paramInfo.valueKind && !it->second.isFileHandle &&
              !it->second.isFileError && !it->second.isResult) {
            if (it->second.kind == LocalInfo::Kind::Reference && !it->second.referenceToArray &&
                !it->second.referenceToVector && !it->second.referenceToBuffer) {
              emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
              return true;
            }
            if (it->second.kind == LocalInfo::Kind::Value) {
              emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(it->second.index));
              return true;
            }
          }
        }

        if ((isSimpleCallName(arg, "location") && arg.args().size() == 1) ||
            isReferenceReturningCallExpr(arg, resolveDefinitionCall)) {
          ReferenceCallAddressScope addressScope;
          return emitExpr(arg, callerLocals);
        }
        if (isStructFieldPlaceExpr(arg, callerLocals)) {
          return emitFieldPlaceAddress(arg, callerLocals);
        }

        if (!emitExpr(arg, callerLocals)) {
          return false;
        }
        const int32_t tempLocal = allocTempLocal();
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(tempLocal));
        emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(tempLocal));
        return true;
      };

      if (!emitScalarReference(argExpr)) {
        return false;
      }
      calleeLocals.emplace(param.name(), paramInfo);
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(paramInfo.index));
      continue;
    }

    if (paramInfo.isFileHandle) {
      if (!orderedArg) {
        error = "argument count mismatch";
        return false;
      }
      if (orderedArg->kind() == HirExprKind::Name) {
        auto it = callerLocals.find(orderedArg->name());
        if (it != callerLocals.end() && it->second.isFileHandle) {
          LocalInfo aliasedParamInfo = paramInfo;
          aliasedParamInfo.index = it->second.index;
          calleeLocals.emplace(param.name(), aliasedParamInfo);
          continue;
        }
      }
    }

    if (paramInfo.kind == LocalInfo::Kind::Value &&
        (paramInfo.valueKind == LocalInfo::ValueKind::Unknown ||
         paramInfo.valueKind == LocalInfo::ValueKind::String)) {
      error = "native backend only supports numeric/bool, string, or struct parameters";
      return false;
    }

    if (!orderedArg) {
      error = "argument count mismatch";
      return false;
    }
    HirBuiltExpr rewrittenKeyValueArgExpr;
    HirExprPtr emittedArgExpr = orderedArg;
    HirBuiltExpr rewrittenMapReferenceArgExpr;
    if (paramInfo.kind == LocalInfo::Kind::Value &&
        paramInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
        paramInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown &&
        paramInfo.structTypeName.empty() && orderedArg->kind() == HirExprKind::Call &&
        rewritePublishedKeyValueConstructorExpr(*orderedArg,
                                                paramInfo.keyValueKeyKind,
                                                paramInfo.keyValueValueKind,
                                                resolveDefinitionCall,
                                                rewrittenKeyValueArgExpr,
                                                KeyValueConstructorRewriteOptions{true, false})) {
      emittedArgExpr = &rewrittenKeyValueArgExpr;
    } else if (shouldRewriteMapReferenceReceiverForParam(paramInfo) &&
               orderedArg->kind() == HirExprKind::Call &&
               rewriteMapReferenceFieldAccessReceiverExpr(
                   *orderedArg, resolveDefinitionCall, rewrittenMapReferenceArgExpr)) {
      emittedArgExpr = &rewrittenMapReferenceArgExpr;
    }
    if (!emitExpr(*emittedArgExpr, callerLocals)) {
      return false;
    }
    if (paramInfo.index < 0) {
      paramInfo.index = nextLocal++;
    }
    calleeLocals.emplace(param.name(), paramInfo);
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(paramInfo.index));
    if (paramInfo.isFileHandle) {
      trackFileHandleLocal(paramInfo.index);
    }
  }
  return true;
}

} // namespace primec::ir_lowerer
