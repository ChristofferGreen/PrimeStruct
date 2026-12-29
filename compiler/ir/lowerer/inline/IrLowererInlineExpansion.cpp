#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererInlineExpansion.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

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
#include "inline/IrLowererInlineStructFieldInfo.h"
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

InlineExpansion::InlineExpansion(const InlineCallContext &context,
                                 DiagnosticSinkReport *diagnosticInfo,
                                 const std::optional<uint64_t> &addressAbiCallImmIn)
    : InlineCallContext(context), diagnosticSink(diagnosticInfo),
      addressAbiCallImm(addressAbiCallImmIn),
      realCallReentry(addressAbiCallImmIn.has_value() &&
                      context.inlineStack.count(context.callee.fullPath) != 0) {
}

bool InlineExpansion::run() {
  if (realCallReentry) {
    inlineStack.erase(callee.fullPath);
  }
  if (!prepareCallSetup()) {
    return false;
  }
  callerOnError = currentOnError;
  callerReturnResult = currentReturnResult;
  OnErrorScope onErrorScope(currentOnError, callSetup.scopedOnError);
  ResultReturnScope resultScope(currentReturnResult, callSetup.scopedResult);
  pushFileScope();
  // The scope of this call ends with it: a hidden local of the statement around the call must not go into it.
  struct CallScopeMark {
    std::vector<size_t> &depths;
    explicit CallScopeMark(std::vector<size_t> &depthsIn, size_t depth) : depths(depthsIn) {
      depths.push_back(depth);
    }
    ~CallScopeMark() { depths.pop_back(); }
  } callScopeMark(setupStage.callScopeDepths, setupStage.fileScopeStack.size() - 1);
  if (!orderCallArguments()) {
    return false;
  }
  if (structDef) {
    return emitStructDefinitionArguments();
  }
  claimCallSiteArguments();
  if (!bindParameters() || !registerOwnedParameters()) {
    return false;
  }
  if (addressAbiCallImm.has_value()) {
    return emitAddressAbiCall();
  }
  if (!checkCalleeContracts()) {
    return false;
  }
  if (isGeneratedMapInsertHelper(callee)) {
    const std::function<void()> popEntry = [this]() { popInlineStack(); };
    if (const std::optional<bool> emitted =
            tryEmitGeneratedMapInsert(*this, calleeLocals, orderedArgs, popEntry);
        emitted.has_value()) {
      return *emitted;
    }
  }
  return emitCalleeBody();
}

bool InlineExpansion::prepareCallSetup() {
  if (!ir_lowerer::prepareInlineDefinitionCallContext(
          callee,
          requireValue,
          [&](const std::string &path, ReturnInfo &infoOut) {
            return getReturnInfo(path, infoOut);
          },
          [&](const HirDefinitionView &candidate) { return isStructDefinition(candidate); },
          inlineStack,
          onErrorByDef,
          callSetup,
          error)) {
    // A recursive definition that a real call would take is lowered as a function; one that stays inline reaches
    // here, so name what kept it inline.
    if (error.rfind("native backend does not support recursive calls: ", 0) == 0) {
      ir_lowerer::RealCallShapeContext blockerContext{
          &setupStage.defMap,
          &structNames,
          setupStage.realCallAllowStructs,
          false,
          setupStage.realCallAllowStrings,
          false,
          ir_lowerer::isLifecycleHelperPath(callee.fullPath)};
      blockerContext.inferredNonScalarResults = &setupStage.inferredNonScalarResults;
      const std::string blocker = ir_lowerer::realCallBlockerReason(callee, blockerContext);
      if (!blocker.empty()) {
        error += " (it stays inline because " + blocker + ")";
      }
    }
    return false;
  }
  structDef = callSetup.structDefinition;
  return true;
}

bool InlineExpansion::emitArgumentInCaller(const HirExprView &argExpr, const LocalMap &argLocals) {
  const std::optional<OnErrorHandler> calleeOnError = currentOnError;
  const std::optional<ResultReturnInfo> calleeReturnResult = currentReturnResult;
  currentOnError = callerOnError;
  currentReturnResult = callerReturnResult;
  const bool ok = emitExpr(argExpr, argLocals);
  currentOnError = calleeOnError;
  currentReturnResult = calleeReturnResult;
  return ok;
}

void InlineExpansion::popInlineStack() {
  if (callSetup.insertedInlineStackEntry) {
    inlineStack.erase(callee.fullPath);
  }
  if (realCallReentry) {
    inlineStack.insert(callee.fullPath);
  }
}

bool InlineExpansion::orderCallArguments() {
  if (!ir_lowerer::buildInlineCallOrderedArguments(callExpr,
                                                   callee,
                                                   structNames,
                                                   callerLocals,
                                                   callParams,
                                                   orderedArgs,
                                                   packedArgs,
                                                   packedParamIndex,
                                                   error)) {
    popInlineStack();
    return false;
  }
  return true;
}

bool InlineExpansion::emitStructDefinitionArguments() {
  const ir_lowerer::InlineStructFieldAdapters fieldAdapters{
      .isBindingMutable = isBindingMutable,
      .bindingKind = bindingKind,
      .bindingValueKind = bindingValueKind,
      .inferExprKind = inferExprKind,
      .isFileErrorBinding = isFileErrorBinding,
      .setReferenceArrayInfo = setReferenceArrayInfo,
      .applyStructArrayInfo = applyStructArrayInfo,
      .applyStructValueInfo = applyStructValueInfo,
      .isStringBinding = isStringBinding,
      .resolveMethodCallDefinition =
          [&](const HirExprView &callExpr, const LocalMap &callLocals) {
            return resolveMethodCallDefinition(callExpr, callLocals);
          },
      .resolveDefinitionCall =
          [&](const HirExprView &callExpr) { return resolveDefinitionCall(callExpr); },
      .getReturnInfo =
          [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
            return getReturnInfo(definitionPath, returnInfo);
          },
  };
  if (!ir_lowerer::emitInlineStructDefinitionArguments(
          callee.fullPath,
          callParams,
          orderedArgs,
          callerLocals,
          requireValue,
          nextLocal,
          [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
            return resolveStructSlotLayout(structPath, layoutOut);
          },
          [&](const HirExprView &candidateExpr, const LocalMap &candidateLocals) {
            return inferExprKind(candidateExpr, candidateLocals);
          },
          [&](const HirExprView &candidateExpr, const LocalMap &candidateLocals) {
            return inferStructExprPath(candidateExpr, candidateLocals);
          },
          [&](const HirExprView &candidateExpr, const LocalMap &candidateLocals) {
            return emitArgumentInCaller(candidateExpr, candidateLocals);
          },
          [&](const HirExprView &fieldParam,
              const LocalMap &fieldLocals,
              LocalInfo &infoOut,
              std::string &errorOut) {
            return ir_lowerer::inferInlineStructFieldLocalInfo(
                fieldAdapters, fieldParam, fieldLocals, infoOut, errorOut);
          },
          [&](int32_t destBaseLocal, int32_t srcPtrLocal, int32_t slotCount) {
            return emitStructCopySlots(destBaseLocal, srcPtrLocal, slotCount);
          },
          [&]() { return allocTempLocal(); },
          [&](IrOpcode op, uint64_t imm) {
            IrLowererFunctionEmitter(function.instructions).emit(op, imm);
          },
          error,
          std::nullopt,
          [&](int32_t destPtrLocal, int32_t srcPtrLocal, const StructSlotFieldInfo &field) {
            bool ranCopyHelper = false;
            return ir_lowerer::emitStructFieldCopyHelpersFromPtrs(
                destPtrLocal,
                srcPtrLocal,
                field,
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
                ranCopyHelper,
                error);
          },
          [&](const HirExprView &argExpr, const LocalMap &argLocals) {
            return stateOut.isTemporaryStructCopySource(argExpr, argLocals);
          },
          ir_lowerer::makeReturnedArrayFieldInit(function.instructions,
                                                 allocTempLocal,
                                                 setupStage.returnedArrayResult,
                                                 resolveDefinitionCall))) {
    popFileScope();
    popInlineStack();
    return false;
  }
  // A constructor call has no body scope of its own; leaving it pushed would capture the
  // caller's later locals and skip their block's cleanup.
  emitFileScopeCleanup(fileScopeStack.back());
  popFileScope();
  popInlineStack();
  return true;
}

bool InlineExpansion::writtenAtCallSite(HirExprPtr arg,
                                        const std::vector<HirExprView> &written) const {
  if (arg == nullptr) {
    return true;
  }
  for (const HirExprView &candidate : written) {
    if (arg->sameNode(candidate)) {
      return true;
    }
  }
  return false;
}

void InlineExpansion::claimCallSiteArguments() {
  argumentsFromCallSite = callSetup.insertedInlineStackEntry;
  std::vector<HirExprView> written;
  for (const HirExprView candidate : callExpr.args()) {
    written.push_back(candidate);
  }
  for (HirExprPtr arg : orderedArgs) {
    argumentsFromCallSite = argumentsFromCallSite && writtenAtCallSite(arg, written);
  }
  for (HirExprPtr arg : packedArgs) {
    argumentsFromCallSite = argumentsFromCallSite && writtenAtCallSite(arg, written);
  }
  if (argumentsFromCallSite) {
    inlineStack.erase(callee.fullPath);
  }
}

void InlineExpansion::captureLoweringDiagnosticPrimarySpan(const HirExprView &expr) {
  if (expr.sourceLine <= 0 || expr.sourceColumn <= 0) {
    return;
  }
  DiagnosticSpan span;
  span.line = expr.sourceLine;
  span.column = expr.sourceColumn;
  span.endLine = expr.sourceLine;
  span.endColumn = expr.sourceColumn;
  if (setupStage.expandedSource != nullptr) {
    span = mapDiagnosticSpanToSourceUnit(*setupStage.expandedSource, span);
  }
  diagnosticSink.capturePrimarySpanIfUnset(span);
}

} // namespace primec::ir_lowerer
