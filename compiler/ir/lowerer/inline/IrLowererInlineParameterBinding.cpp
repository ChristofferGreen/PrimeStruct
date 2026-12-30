#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererInlineExpansion.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "collections/IrLowererCollectionTypeNames.h"

#include "calls/IrLowererFunctionAddress.h"
#include "strings/IrLowererStringPushMarks.h"
#include "collections/IrLowererCollectionRecordShapes.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inline/IrLowererInlineCallContextHelpers.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "inline/IrLowererInlineStructArgHelpers.h"
#include "structs/IrLowererCLayoutStruct.h"
#include "inline/IrLowererLowerInlineCallActiveContextStep.h"
#include "inline/IrLowererLowerInlineCallCleanupStep.h"
#include "inline/IrLowererLowerInlineCallContextSetupStep.h"
#include "inline/IrLowererLowerInlineCallGpuLocalsStep.h"
#include "inline/IrLowererLowerInlineCallReturnValueStep.h"
#include "inline/IrLowererLowerInlineCallStatementStep.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "collections/IrLowererVectorRecordLayoutHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/semantics/HostDefinitions.h"
#include "primec/semantics/ImportedDefinitions.h"
#include "core/IrLowererLocalDebugNames.h"
#include "primec/support/SourceLocationMapper.h"

#include <limits>
#include <optional>
#include "inline/IrLowererInlineMapInsert.h"

namespace primec::ir_lowerer {

bool InlineExpansion::bindParameters() {
  const int32_t firstParameterSlot = nextLocal;
  if (!ir_lowerer::emitInlineDefinitionCallParameters(ir_lowerer::InlineDefinitionCallParameters{
          .callParams = callParams,
          .orderedArgs = orderedArgs,
          .packedArgs = packedArgs,
          .packedParamIndex = packedParamIndex,
          .calleePath = callee.fullPath,
          .callerLocals = callerLocals,
          .nextLocal = nextLocal,
          .calleeLocals = calleeLocals,
          .inferCallParameterLocalInfo =
              [&](const HirExprView &param, LocalInfo &infoOut, std::string &errorOut) {
                return ir_lowerer::inferCallParameterLocalInfo(
                    param,
                    callerLocals,
                    isBindingMutable,
                    bindingKind,
                    bindingValueKind,
                    inferExprKind,
                    isFileErrorBinding,
                    setReferenceArrayInfo,
                    applyStructArrayInfo,
                    applyStructValueInfo,
                    isStringBinding,
                    infoOut,
                    errorOut,
                    [&](const HirExprView &callExpr, const LocalMap &callLocals) {
                      return resolveMethodCallDefinition(callExpr, callLocals);
                    },
                    [&](const HirExprView &callExpr) { return resolveDefinitionCall(callExpr); },
                    [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
                      return getReturnInfo(definitionPath, returnInfo);
                    });
              },
          .isStringBinding = [&](const HirExprView &param) { return isStringBinding(param); },
          .emitStringValueForCall =
              [&](const HirExprView &argExpr,
                  const LocalMap &locals,
                  LocalInfo::StringSource &sourceOut,
                  int32_t &indexOut,
                  bool &argvCheckedOut) {
                return emitStringValueForCall(argExpr, locals, sourceOut, indexOut, argvCheckedOut);
              },
          .inferStructExprPath =
              [&](const HirExprView &argExpr, const LocalMap &locals) {
                return inferStructExprPath(argExpr, locals);
              },
          .inferExprKind = [&](const HirExprView &argExpr,
                               const LocalMap &locals) { return inferExprKind(argExpr, locals); },
          .resolveDefinitionCall =
              [&](const HirExprView &argExpr) { return resolveDefinitionCall(argExpr); },
          .resolveMethodCallDefinition =
              [&](const HirExprView &argExpr, const LocalMap &argLocals) {
                return resolveMethodCallDefinition(argExpr, argLocals);
              },
          .isBuiltinVectorElementPlace =
              [&](const HirExprView &argExpr) {
                return stateOut.isBuiltinVectorElementPlace(argExpr, callerLocals);
              },
          .isTemporaryCopySource =
              [&](const HirExprView &argExpr) {
                return stateOut.isTemporaryStructCopySource(argExpr, callerLocals);
              },
          .resolveStructSlotLayout =
              [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
                return resolveStructSlotLayout(structPath, layoutOut);
              },
          .emitExpr = [&](const HirExprView &argExpr,
                          const LocalMap &locals) { return emitArgumentInCaller(argExpr, locals); },
          .emitStructCopySlots =
              [&](int32_t destBaseLocal, int32_t srcPtrLocal, int32_t slotCount) {
                return emitStructCopySlots(destBaseLocal, srcPtrLocal, slotCount);
              },
          .allocTempLocal = [&]() { return allocTempLocal(); },
          .emitInstruction =
              [&](IrOpcode op, uint64_t imm) {
                IrLowererFunctionEmitter(function.instructions).emit(op, imm);
              },
          .trackFileHandleLocal =
              [&](int32_t localIndex) { fileScopeStack.back().push_back(localIndex); },
          .error = error,
          .inferExprLocalInfo = [&](const HirExprView &argExpr,
                                    const LocalMap &localsForInference,
                                    LocalInfo &infoOut,
                                    std::string &infoError) -> bool {
            HirExprPtr targetExpr = HirExprPtr(argExpr);
            for (size_t peelSteps = 0; peelSteps < 8; ++peelSteps) {
              if (targetExpr->kind() != HirExprKind::Call || targetExpr->args().size() != 1 ||
                  (!isSimpleCallName(*targetExpr, "location") &&
                   !isSimpleCallName(*targetExpr, "dereference"))) {
                break;
              }
              targetExpr = HirExprPtr(targetExpr->args().front());
            }

            if (targetExpr->kind() == HirExprKind::Name) {
              auto existingIt = localsForInference.find(targetExpr->name());
              if (existingIt != localsForInference.end()) {
                infoOut = existingIt->second;
                return true;
              }
            }

            infoOut = {};
            infoOut.kind = LocalInfo::Kind::Value;
            infoOut.valueKind = inferExprKind(*targetExpr, localsForInference);
            infoOut.structTypeName = inferStructExprPath(*targetExpr, localsForInference);
            infoError.clear();
            return true;
          },
          .instructionCount =
              [&]() { return IrLowererFunctionEmitter(function.instructions).currentPosition(); },
          .patchInstructionImm =
              [&](size_t index, uint64_t target) {
                patchJumpTarget(function, index, static_cast<uint64_t>(target));
              },
          .emitArrayIndexOutOfBounds = emitArrayIndexOutOfBounds,
          .emitStructCopyHelper =
              [&](int32_t destPtrLocal,
                  int32_t srcPtrLocal,
                  const std::string &structPath,
                  bool &ranHelper) {
                return ir_lowerer::emitStructCopyHelpersFromPtrs(
                    destPtrLocal,
                    srcPtrLocal,
                    structPath,
                    [&](const std::string &path) -> HirDefinitionPtr {
                      auto copyIt = setupStage.defMap.find(path + "/Copy");
                      return copyIt == setupStage.defMap.end() ? nullptr : copyIt->second;
                    },
                    [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                      return resolveStructSlotLayout(path, layoutOut);
                    },
                    [&]() { return allocTempLocal(); },
                    function.instructions,
                    callerLocals,
                    stateOut.emitInlineDefinitionCall,
                    ranHelper,
                    error);
              },
          .structOwnsResources =
              [&](const std::string &structPath) {
                return ir_lowerer::structNeedsDestroyHelpers(
                    structPath,
                    [&](const std::string &path) {
                      return ir_lowerer::findStackDestroyHelper(setupStage.defMap, path);
                    },
                    [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                      return resolveStructSlotLayout(path, layoutOut);
                    });
              },
          .emitResultOkArgument = [&](const HirExprView &okArg,
                                      const std::string &structPath,
                                      const LocalMap &argLocals) -> std::optional<bool> {
            SumHelpersContext argSumHelpers(setupStage, stateOut, callResolutionAdapters, error);
            return argSumHelpers.emitLegacyResultOkAsSumPointer(okArg, structPath, argLocals);
          },
          .cLayoutOf = [&](const std::string &path) { return flatCLayoutStruct(setupStage, path); },
          .instructions = &function.instructions,
          .structNames = &structNames})) {
    if (std::string_view(error) == VariadicArgsReferenceForwardingDiagnosticMessage) {
      HirExprPtr diagnosticAnchor = HirExprPtr(callExpr);
      for (HirExprPtr packedArg : packedArgs) {
        if (packedArg != nullptr) {
          diagnosticAnchor = packedArg;
          break;
        }
      }
      captureLoweringDiagnosticPrimarySpan(*diagnosticAnchor);
    }
    popInlineStack();
    return false;
  }
  if (argumentsFromCallSite) {
    inlineStack.insert(callee.fullPath);
  }
  if (setupStage.userSourceColumns && setupStage.inlineDebugDepth == 1) {
    ir_lowerer::recordInlinedParameterSlots(
        function, callee.fullPath, callParams, calleeLocals, firstParameterSlot);
  }
  return true;
}

InlineExpansion::ParameterOwnership InlineExpansion::registerArrayParameter(
    const HirExprView &param, HirExprPtr argExpr, bool temporaryArg) {
  // An `array<T>` parameter reads struct elements by their slots; a `copy` one owns a copy of the caller's array.
  if (const auto arrayIt = calleeLocals.find(param.name());
      arrayIt != calleeLocals.end() && arrayIt->second.kind == LocalInfo::Kind::Array &&
      !arrayIt->second.isArgsPack) {
    ir_lowerer::applyArrayParameterElementInfo(
        arrayIt->second,
        param,
        [&](const std::string &typeName, const std::string &namespacePrefix, std::string &pathOut) {
          return resolveStructTypeName(typeName, namespacePrefix, pathOut);
        },
        [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
          return resolveStructSlotLayout(path, layoutOut);
        },
        [&](const std::string &path) { return setupStage.defMap.count(path) != 0; });
    if (argExpr != nullptr && !fileScopeStack.empty() &&
        ir_lowerer::parameterHasTransform(param, "copy")) {
      ir_lowerer::bindArrayCopyParameter(
          arrayIt->second,
          *argExpr,
          callerLocals,
          temporaryArg,
          resolveDefinitionCall,
          function.instructions,
          [&]() { return allocTempLocal(); },
          setupStage);
      return ParameterOwnership::Handled;
    }
  }
  return ParameterOwnership::Pass;
}

InlineExpansion::ParameterOwnership InlineExpansion::registerBuiltinVectorParameter(
    const HirExprView &param, HirExprPtr argExpr, bool /*temporaryArg*/) {
  // A builtin `vector<T>` `copy` parameter gets a buffer of its own, except from a fresh vector
  // (a constructor or a call returning one) or `move(x)`, which the callee takes over; a fresh vector passed
  // to a read-only parameter belongs to the callee too. The callee's scope frees it
  // (docs/spec/value-lifecycle.md, Ownership).
  if (const auto vectorIt = calleeLocals.find(param.name());
      !fileScopeStack.empty() && argExpr != nullptr && vectorIt != calleeLocals.end() &&
      vectorIt->second.kind == LocalInfo::Kind::Vector && !vectorIt->second.isSoaVector) {
    // `block() { seed }` given to a `move` parameter is a copy of the place `seed`, not a hand-over.
    const bool movesBlockPlace =
        ir_lowerer::parameterHasTransform(param, "move") &&
        ir_lowerer::isBlockPlaceArgumentExpr(
            *argExpr,
            ir_lowerer::makeCallOrMethodResolver(
                resolveDefinitionCall, resolveMethodCallDefinition, callerLocals),
            [&](const HirExprView &candidate) {
              return stateOut.isBuiltinVectorElementPlace(candidate, callerLocals);
            });
    const bool moveParam = ir_lowerer::parameterHasTransform(param, "move") && !movesBlockPlace;
    const bool copyParam =
        !moveParam && (movesBlockPlace || ir_lowerer::parameterHasTransform(param, "copy"));
    const bool mutParam = ir_lowerer::parameterHasTransform(param, "mut");
    // `move(x)` or a `move` parameter hands the caller's vector over (its drop flag is released): no copy.
    const bool freshArg = moveParam || (copyParam && isSimpleCallName(*argExpr, "move")) ||
                          ir_lowerer::isFreshBuiltinVectorExpr(
                              *argExpr,
                              ir_lowerer::makeCallOrMethodResolver(
                                  resolveDefinitionCall, resolveMethodCallDefinition, callerLocals),
                              &setupStage.inferredVectorResults);
    std::string elementStructPath;
    bool elementKnown = false;
    bool elementPackedBytes = vectorIt->second.valueKind == LocalInfo::ValueKind::UInt8;
    for (const auto &transform : param.transforms()) {
      if (transform.templateArgs.size() != 1 ||
          normalizeCollectionBindingTypeName(transform.name) != "vector") {
        continue;
      }
      // A struct, a builtin vector ("/vector<E>") or a scalar element.
      elementPackedBytes =
          elementPackedBytes || trimTemplateTypeText(transform.templateArgs.front()) == "u8";
      elementKnown = ir_lowerer::resolveBuiltinVectorElementStructPath(
          transform.templateArgs.front(),
          param.namespacePrefix(),
          [&](const std::string &typeName,
              const std::string &namespacePrefix,
              std::string &pathOut) {
            return resolveStructTypeName(typeName, namespacePrefix, pathOut);
          },
          elementStructPath);
      break;
    }
    // The slots of an inline element: a temporary argument carries no local to take them from.
    if (StructSlotLayoutInfo elementLayout;
        elementKnown && !elementStructPath.empty() &&
        vectorIt->second.vectorStructElementSlotCount == 0 &&
        resolveStructSlotLayout(elementStructPath, elementLayout)) {
      vectorIt->second.vectorStructElementSlotCount = elementLayout.totalSlots;
    }
    if (elementKnown && mutParam && !copyParam && !freshArg) {
      // A mutable borrow of the caller's vector: assigning to it replaces the caller's record in
      // place, and the caller stays the owner.
      vectorIt->second.vectorElementLifecyclePath = elementStructPath;
    }
    if (elementKnown && (copyParam || freshArg)) {
      LocalInfo &vectorInfo = vectorIt->second;
      if (mutParam) {
        vectorInfo.vectorElementLifecyclePath = elementStructPath;
      }
      if (!freshArg) {
        constexpr int32_t VectorRecordSlots = 5;
        const int32_t recordBaseLocal = nextLocal;
        nextLocal += VectorRecordSlots;
        if (!emitStructCopySlots(recordBaseLocal, vectorInfo.index, VectorRecordSlots)) {
          return ParameterOwnership::Failed;
        }
        const int32_t recordPtrLocal = allocTempLocal();
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(recordBaseLocal));
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(recordPtrLocal));
        if (!ir_lowerer::emitBuiltinVectorCopyFromPtrs(
                recordPtrLocal,
                vectorInfo.index,
                elementStructPath,
                [&](const std::string &path) -> HirDefinitionPtr {
                  auto copyIt = setupStage.defMap.find(path + "/Copy");
                  return copyIt == setupStage.defMap.end() ? nullptr : copyIt->second;
                },
                [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                  return resolveStructSlotLayout(path, layoutOut);
                },
                [&]() { return allocTempLocal(); },
                function.instructions,
                callerLocals,
                stateOut.emitInlineDefinitionCall,
                error,
                elementPackedBytes)) {
          return ParameterOwnership::Failed;
        }
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(recordPtrLocal));
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(vectorInfo.index));
      }
      std::string destroyElementPath;
      if (!elementStructPath.empty() &&
          ir_lowerer::structNeedsDestroyHelpers(
              elementStructPath,
              [&](const std::string &path) {
                return ir_lowerer::findStackDestroyHelper(setupStage.defMap, path);
              },
              [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                return resolveStructSlotLayout(path, layoutOut);
              })) {
        destroyElementPath = elementStructPath;
      }
      // A real call's body owns its `copy` or `move` vector (a drop flag and a drop entry, see
      // registerRealCallOwnedParameters): the call site binds the copy or the handed-over vector and leaves
      // the destruction to the callee, or the buffer would be freed twice.
      if (addressAbiCallImm.has_value() && (copyParam || moveParam)) {
        return ParameterOwnership::Handled;
      }
      vectorInfo.dropFlagLocal = allocTempLocal();
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 1);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(vectorInfo.dropFlagLocal));
      LowerSetupStageState::DropEntry entry{
          vectorInfo.index, vectorInfo.dropFlagLocal, destroyElementPath};
      entry.builtinVectorElementSlots =
          std::max<int32_t>(1, vectorInfo.vectorStructElementSlotCount);
      setupStage.dropEntries.push_back(std::move(entry));
      fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
      return ParameterOwnership::Handled;
    }
  }
  return ParameterOwnership::Pass;
}

InlineExpansion::ParameterOwnership InlineExpansion::registerArgsPackParameter(
    const HirExprView &param, HirExprPtr /*argExpr*/, bool /*temporaryArg*/) {
  // An `args<T>` pack of a struct with a `Destroy` helper owns its elements (the call site copied places into
  // it and took temporaries over): the callee's body destroys them, first element first, when it ends.
  if (const auto packIt = calleeLocals.find(param.name());
      !fileScopeStack.empty() && packIt != calleeLocals.end() && packIt->second.isArgsPack &&
      packIt->second.argsPackElementKind == LocalInfo::Kind::Value &&
      !packIt->second.structTypeName.empty() && packIt->second.argsPackElementCount > 0 &&
      packIt->second.structSlotCount > 0 &&
      ir_lowerer::structNeedsDestroyHelpers(
          packIt->second.structTypeName,
          [&](const std::string &path) {
            return ir_lowerer::findStackDestroyHelper(setupStage.defMap, path);
          },
          [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
            return resolveStructSlotLayout(path, layoutOut);
          })) {
    const LocalInfo packInfo = packIt->second;
    for (int32_t element = packInfo.argsPackElementCount - 1; element >= 0; --element) {
      const int32_t elementPtrLocal = allocTempLocal();
      const int32_t flagLocal = allocTempLocal();
      const uint64_t offsetBytes =
          static_cast<uint64_t>(1 + element * packInfo.structSlotCount) * IrSlotBytes;
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(packInfo.index));
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI64, offsetBytes);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(elementPtrLocal));
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 1);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(flagLocal));
      setupStage.dropEntries.push_back({elementPtrLocal, flagLocal, packInfo.structTypeName});
      fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
    }
    return ParameterOwnership::Handled;
  }
  return ParameterOwnership::Pass;
}

InlineExpansion::ParameterOwnership InlineExpansion::registerOwnedValueParameter(
    const HirExprView &param, HirExprPtr /*argExpr*/, bool temporaryArg) {
  const bool ownedParam = ir_lowerer::parameterHasTransform(param, "copy") ||
                          ir_lowerer::parameterHasTransform(param, "move");
  if (fileScopeStack.empty() || (!ownedParam && !temporaryArg)) {
    return ParameterOwnership::Handled;
  }
  // A real call's body owns its `copy` and `move` parameters and destroys them itself (it may move them on);
  // the call site only binds them.
  if (ownedParam && addressAbiCallImm.has_value()) {
    return ParameterOwnership::Handled;
  }
  auto ownedIt = calleeLocals.find(param.name());
  // A sum nobody else owns (a call result or a constructor) or one handed to a `move` parameter is the
  // callee's: its active payload is destroyed when the callee's body ends.
  if ((temporaryArg || ir_lowerer::parameterHasTransform(param, "move")) &&
      ownedIt != calleeLocals.end() && ownedIt->second.kind == LocalInfo::Kind::Value) {
    SumHelpersContext sumHelpers(setupStage, stateOut, callResolutionAdapters, error);
    if (HirDefinitionPtr sumDef =
            sumHelpers.resolveSumDefinitionByPath(ownedIt->second.structTypeName);
        sumDef != nullptr && sumHelpers.sumPayloadsNeedDestroy(*sumDef)) {
      LocalInfo &sumInfo = ownedIt->second;
      sumInfo.dropFlagLocal = allocTempLocal();
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 1);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(sumInfo.dropFlagLocal));
      LowerSetupStageState::DropEntry entry{sumInfo.index, sumInfo.dropFlagLocal, sumDef->fullPath};
      entry.sumDef = sumDef;
      setupStage.dropEntries.push_back(std::move(entry));
      fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
      return ParameterOwnership::Handled;
    }
  }
  if (ownedIt == calleeLocals.end() || ownedIt->second.structTypeName.empty() ||
      (ownedIt->second.kind != LocalInfo::Kind::Value &&
       ownedIt->second.kind != LocalInfo::Kind::Reference) ||
      !ir_lowerer::structNeedsDestroyHelpers(
          ownedIt->second.structTypeName,
          [&](const std::string &path) {
            return ir_lowerer::findStackDestroyHelper(setupStage.defMap, path);
          },
          [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
            return resolveStructSlotLayout(path, layoutOut);
          })) {
    return ParameterOwnership::Handled;
  }
  LocalInfo &ownedInfo = ownedIt->second;
  ownedInfo.dropFlagLocal = allocTempLocal();
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 1);
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ownedInfo.dropFlagLocal));
  setupStage.dropEntries.push_back(
      {ownedInfo.index, ownedInfo.dropFlagLocal, ownedInfo.structTypeName});
  fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
  return ParameterOwnership::Handled;
}

bool InlineExpansion::registerOwnedParameters() {
  for (size_t paramIndex = 0; paramIndex < callParams.size(); ++paramIndex) {
    const HirExprView param = callParams[paramIndex];
    HirExprPtr argExpr = paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
    const bool temporaryArg =
        argExpr != nullptr &&
        ir_lowerer::isOwnedTemporaryArgumentExpr(
            *argExpr,
            ir_lowerer::makeCallOrMethodResolver(
                resolveDefinitionCall, resolveMethodCallDefinition, callerLocals),
            [&](const HirExprView &candidate) {
              return stateOut.isBuiltinVectorElementPlace(candidate, callerLocals);
            });
    using Rule = ParameterOwnership (InlineExpansion::*)(
        const HirExprView &param, HirExprPtr argExpr, bool temporaryArg);
    static const Rule Rules[] = {&InlineExpansion::registerArrayParameter,
                                 &InlineExpansion::registerBuiltinVectorParameter,
                                 &InlineExpansion::registerArgsPackParameter,
                                 &InlineExpansion::registerOwnedValueParameter};
    for (const Rule rule : Rules) {
      const ParameterOwnership result = (this->*rule)(param, argExpr, temporaryArg);
      if (result == ParameterOwnership::Failed) {
        return false;
      }
      if (result == ParameterOwnership::Handled) {
        break;
      }
    }
  }
  return true;
}

} // namespace primec::ir_lowerer
