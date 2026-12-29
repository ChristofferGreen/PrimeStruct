#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererInlineExpansion.h"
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
#include "structs/IrLowererCLayoutStruct.h"

namespace primec::ir_lowerer {

bool InlineExpansion::emitAddressAbiCall() {
  const ReturnInfo &returnInfo = callSetup.returnInfo;
  for (const HirExprView &param : callParams) {
    const auto paramIt = calleeLocals.find(param.name());
    if (paramIt == calleeLocals.end() || paramIt->second.index < 0) {
      error = "internal error: real-call parameter is not bound: " + param.name() + " of " +
              callee.fullPath;
      popInlineStack();
      return false;
    }
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(paramIt->second.index));
  }
  // A struct result is written into a block of this frame, whose address is the last argument; the callee
  // returns that address, the value an inlined call leaves. A builtin vector is a 5-slot record the same way.
  constexpr int32_t VectorRecordSlots = 5;
  int32_t resultSlots = 0;
  bool resultInCLayout = false;
  if (const std::string resultStructPath =
          returnInfo.returnsVoid
              ? std::string{}
              : ir_lowerer::realCallStructReturnPath(callee, structNames, setupStage.defMap, true);
      !resultStructPath.empty()) {
    StructSlotLayoutInfo resultLayout;
    if (!resolveStructSlotLayout(resultStructPath, resultLayout) || resultLayout.totalSlots <= 0) {
      error =
          "internal error: no struct layout for the result of real-call target " + callee.fullPath;
      popInlineStack();
      return false;
    }
    resultSlots = resultLayout.totalSlots;
    // A flat layout(c) struct is returned as C bytes: the block's address is a machine address.
    resultInCLayout = flatCLayoutStruct(setupStage, resultStructPath) != nullptr;
  } else if (!returnInfo.returnsVoid &&
             !ir_lowerer::declaredBuiltinVectorReturnElementText(callee).empty()) {
    resultSlots = VectorRecordSlots;
  }
  if (resultSlots == 0 && !returnInfo.returnsVoid) {
    resultSlots =
        ir_lowerer::realCallPackedResultSlots(callee, structNames, resolveStructSlotLayout);
  }
  const bool structResult = resultSlots > 0;
  if (structResult) {
    const int32_t blockBase = nextLocal;
    nextLocal += resultSlots;
    IrLowererFunctionEmitter(function.instructions)
        .emit(resultInCLayout ? IrOpcode::AddressOfLocalBytes : IrOpcode::AddressOfLocal,
              static_cast<uint64_t>(blockBase));
  }
  const uint32_t pushedArgSlots =
      static_cast<uint32_t>(callParams.size()) + (structResult ? 1u : 0u);
  setupStage.placeholderCallPopsByInstruction[IrLowererFunctionEmitter(function.instructions)
                                                  .currentPosition()] = pushedArgSlots;
  IrLowererFunctionEmitter(function.instructions)
      .emit(returnInfo.returnsVoid ? IrOpcode::CallVoid : IrOpcode::Call, *addressAbiCallImm);
  // Temporaries the parameters own (a call result or constructor passed as an argument) end with the call; the
  // result waits in a local while they are destroyed. A frame's size is its highest local index, so the address of
  // a result block (a discarded one too) goes into a local allocated after it, which keeps the block in the frame.
  const bool ownsTemporaries = !fileScopeStack.back().empty();
  int32_t resultLocal = -1;
  if (!returnInfo.returnsVoid && (ownsTemporaries || !requireValue || structResult)) {
    if (requireValue || structResult) {
      resultLocal = allocTempLocal();
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
    } else {
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Pop, 0);
    }
  }
  emitFileScopeCleanup(fileScopeStack.back());
  popFileScope();
  popInlineStack();
  if (resultLocal >= 0 && requireValue) {
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
  }
  return true;
}

bool InlineExpansion::checkCalleeContracts() {
  if (!ir_lowerer::runLowerInlineCallGpuLocalsStep(
          {
              .callerLocals = &callerLocals,
              .calleeLocals = &calleeLocals,
          },
          error)) {
    popInlineStack();
    return false;
  }
  if (!ir_lowerer::emitRequirementContractChecks(
          callee,
          function,
          [&](const HirExprView &predicateExpr) { return emitExpr(predicateExpr, calleeLocals); },
          internString,
          error)) {
    popInlineStack();
    return false;
  }

  return true;
}

bool InlineExpansion::emitCalleeBody() {
  const ReturnInfo &returnInfo = callSetup.returnInfo;
  InlineContext context;
  context.defPath = callee.fullPath;
  // An array literal returned with elements that need copy or destroy code hands those elements to the caller.
  context.resultOwnsLiteralElements =
      returnInfo.returnsArray &&
      !ir_lowerer::returnedArrayLifecycleElement(
           callee,
           resolveStructTypeName,
           resolveStructSlotLayout,
           [&](const std::string &path) { return setupStage.defMap.count(path) > 0; })
           .empty();
  ir_lowerer::LowerInlineCallContextSetupStepOutput contextSetup;
  if (!ir_lowerer::runLowerInlineCallContextSetupStep(
          {
              .function = &function,
              .returnInfo = &returnInfo,
              .allocTempLocal = [&]() { return allocTempLocal(); },
              .allocateOwnedResultFlag = mayReturnOwnedArray(
                  callee, returnInfo, resolveDefinitionCall, setupStage.returnedArrayResult),
          },
          contextSetup,
          error)) {
    popInlineStack();
    return false;
  }
  context.returnsVoid = contextSetup.returnsVoid;
  context.returnsArray = contextSetup.returnsArray;
  context.returnKind = contextSetup.returnKind;
  context.returnLocal = contextSetup.returnLocal;
  context.ownedResultFlagLocal = contextSetup.ownedResultFlagLocal;
  context.bodyScopeDepth = fileScopeStack.size();

  InlineContext *prevContext = activeInlineContext;
  if (!ir_lowerer::runLowerInlineCallActiveContextStep(
          {
              .callee = HirDefinitionPtr(callee),
              .structDefinition = structDef,
              .definitionReturnsVoid = context.returnsVoid,
              .activateInlineContext =
                  [&]() {
                    context.bodyStartInstructionIndex =
                        IrLowererFunctionEmitter(function.instructions).currentPosition();
                    activeInlineContext = &context;
                  },
              .restoreInlineContext = [&]() { activeInlineContext = prevContext; },
              .emitInlineStatement =
                  [&](const HirExprView &stmt) {
                    return ir_lowerer::runLowerInlineCallStatementStep(
                        {
                            .function = &function,
                            .emitStatement =
                                [&](const HirExprView &inlineStmt) {
                                  return emitStatement(inlineStmt, calleeLocals);
                                },
                            .appendInstructionSourceRange =
                                [&](const std::string &functionName,
                                    const HirExprView &inlineStmt,
                                    size_t beginIndex,
                                    size_t endIndex) {
                                  appendInstructionSourceRange(
                                      functionName, inlineStmt, beginIndex, endIndex);
                                },
                        },
                        stmt,
                        error);
                  },
              .runInlineCleanup =
                  [&]() {
                    return ir_lowerer::runLowerInlineCallCleanupStep(
                        {
                            .function = &function,
                            .returnJumps = &context.returnJumps,
                            .emitCurrentFileScopeCleanup =
                                [&]() { emitFileScopeCleanup(fileScopeStack.back()); },
                            .popFileScope = [&]() { popFileScope(); },
                        },
                        error);
                  },
          },
          error)) {
    popInlineStack();
    return false;
  }
  if (!ir_lowerer::lowerEnsureContracts(
          callee,
          calleeLocals,
          context.returnsVoid ? -1 : context.returnLocal,
          context.returnKind,
          function,
          [&](const HirExprView &predicateExpr) { return emitExpr(predicateExpr, calleeLocals); },
          internString,
          error)) {
    popInlineStack();
    return false;
  }
  if (!ir_lowerer::runLowerInlineCallReturnValueStep(
          {
              .function = &function,
              .returnsVoid = context.returnsVoid,
              .returnLocal = context.returnLocal,
              .structDefinition = structDef,
              .requireValue = requireValue,
          },
          error)) {
    popInlineStack();
    return false;
  }
  if (requireValue && context.returnsVoid && !structDef && isGeneratedMapInsertHelper(callee)) {
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
  }
  publishReturnedArrayResult(
      function.instructions, setupStage.returnedArrayResult, context, prevContext);
  popInlineStack();
  return true;
}

} // namespace primec::ir_lowerer
