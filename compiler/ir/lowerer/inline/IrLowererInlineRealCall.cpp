#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererInlineRealCall.h"
#include "statements/IrLowererComputeLowerContext.h"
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

namespace primec::ir_lowerer {

bool prepareRealCall(const InlineCallContext &context, std::optional<uint64_t> &addressAbiCallImm) {
  // Always inline helper calls inside standalone `[compute]` kernels so the
  // MSL translator receives one self-contained kernel body with zero real calls.
  if (ComputeLowerContext *ctx = ComputeLowerContext::active();
      ctx != nullptr && (ctx->insideComputeKernel || ctx->insideDispatchWrapper)) {
    return true;
  }
  const HirDefinitionView &callee = context.callee;
  auto &setupStage = context.setupStage;
  auto &error = context.error;
  auto &inlineStack = context.inlineStack;
  auto &realCallReservationIndex = context.realCallReservationIndex;
  // A lifecycle helper reached from inside its own expansion cannot be expanded again: it becomes a function. One
  // that is not a tiny leaf is a function too, so a copy or destroy of a struct is one call instead of its body.
  const bool lifecycleHelper = ir_lowerer::isLifecycleHelperPath(callee.fullPath);
  const bool lifecycleReentry = inlineStack.count(callee.fullPath) != 0 && lifecycleHelper;
  if (setupStage.realCallAllowStructs && realCallReservationIndex.count(callee.fullPath) == 0 &&
      HirDefinitionPtr(callee) != setupStage.entryDef &&
      (lifecycleReentry || !ir_lowerer::isTinyInlineLeaf(callee) || isImportedDefinition(callee) ||
       isIndirectCallDefinition(callee) || callee.fullPath == "/std/gfx/Texture/sample") &&
      ir_lowerer::isRealCallShapeEligible(
          callee, ir_lowerer::callSiteRealCallContext(setupStage, callee, lifecycleHelper))) {
    // The first call of a definition with a real-call shape reserves it; its body is lowered once, after the entry.
    realCallReservationIndex.emplace(
        callee.fullPath, static_cast<uint64_t>(setupStage.realCallEligibleOrder.size()));
    setupStage.realCallEligibleOrder.push_back(callee.fullPath);
  }
  // A function a library defines has no body to inline: a call that is not a real call would run nothing and
  // yield a zero value.
  // (An indirect call is the opcode CallIndirect, which takes the parameters of a real call.)
  if ((isImportedDefinition(callee) || isIndirectCallDefinition(callee)) &&
      realCallReservationIndex.count(callee.fullPath) == 0) {
    error = std::string(isImportedDefinition(callee) ? "imported function " : "indirect call ") +
            callee.fullPath + " cannot be called on this target";
    return false;
  }
  // The address ABI (the VM and the optimizing C++ emitters): the call site binds the parameters exactly as an
  // inlined call would, in its own frame, and passes each parameter local's value - a scalar, or the address of a
  // struct, a `mut` place or a referenced value. A local address names the same slot in every frame, so the callee
  // reads and writes the caller's places through it. The call itself is emitted after that binding, below.
  if (const auto realCallIt = realCallReservationIndex.find(callee.fullPath);
      realCallIt != realCallReservationIndex.end() && setupStage.realCallAllowStructs) {
    addressAbiCallImm = (uint64_t(1) << 32) | realCallIt->second;
  }
  return true;
}

std::optional<bool> tryEmitScalarAbiRealCall(const InlineCallContext &context,
                                             const std::optional<uint64_t> &addressAbiCallImm) {
  const HirDefinitionView &callee = context.callee;
  auto &setupStage = context.setupStage;
  const auto &callExpr = context.callExpr;
  const auto &callerLocals = context.callerLocals;
  const bool requireValue = context.requireValue;
  auto &error = context.error;
  auto &function = context.function;
  auto &structNames = context.structNames;
  auto &realCallReservationIndex = context.realCallReservationIndex;
  auto &getReturnInfo = context.getReturnInfo;
  auto &resolveStructSlotLayout = context.resolveStructSlotLayout;
  auto &emitExpr = context.emitExpr;
  auto &allocTempLocal = context.allocTempLocal;
  // A `string` parameter of a real call is the string's module-table index, which the body reads as a runtime
  // string (semantics rejects an entry argument string as a call argument, so none is passed here).
  if (const auto realCallIt = realCallReservationIndex.find(callee.fullPath);
      realCallIt != realCallReservationIndex.end() && !addressAbiCallImm.has_value()) {
    ReturnInfo calleeReturnInfo;
    if (!getReturnInfo(callee.fullPath, calleeReturnInfo)) {
      error = "internal error: missing return info for real-call target " + callee.fullPath;
      return false;
    }
    HirParameterList realCallParams;
    std::vector<HirExprPtr> realCallOrderedArgs;
    std::vector<HirExprPtr> realCallPackedArgs;
    size_t realCallPackedParamIndex = 0;
    if (!ir_lowerer::buildInlineCallOrderedArguments(callExpr,
                                                     callee,
                                                     structNames,
                                                     callerLocals,
                                                     realCallParams,
                                                     realCallOrderedArgs,
                                                     realCallPackedArgs,
                                                     realCallPackedParamIndex,
                                                     error)) {
      return false;
    }
    if (!realCallPackedArgs.empty()) {
      // Eligibility excludes args-pack parameters, so a real-call target
      // should never produce packed arguments here - fail loudly instead
      // of silently dropping them.
      error = "internal error: unexpected packed arguments for real-call target " + callee.fullPath;
      return false;
    }
    // The scalar ABI (the other targets): the receiver of a read-only method is its slots, rebuilt in a block of
    // the callee's frame, and every parameter is a scalar. Phase 1 evaluates the receiver (first among the ordered
    // arguments) and the arguments into temporaries; phase 2 pushes them in parameter order, so an argument that
    // changes the receiver is seen by the callee.
    const bool calleeTakesThis = realCallParams.size() == callee.parameters.size() + 1;
    std::vector<int32_t> argLocals;
    argLocals.reserve(realCallOrderedArgs.size());
    int32_t receiverSlots = 0;
    for (size_t argIndex = 0; argIndex < realCallOrderedArgs.size(); ++argIndex) {
      HirExprPtr argExpr = realCallOrderedArgs[argIndex];
      if (argExpr == nullptr) {
        error = "internal error: missing argument for real-call target " + callee.fullPath;
        return false;
      }
      bool pushedAddress = false;
      if (calleeTakesThis && argIndex == 0) {
        std::string structPath;
        StructSlotLayoutInfo layout;
        if (!isStructHelperDefinition(callee, structNames, structPath) ||
            !resolveStructSlotLayout(structPath, layout) || layout.totalSlots <= 0) {
          error = "internal error: no receiver layout for real-call target " + callee.fullPath;
          return false;
        }
        receiverSlots = layout.totalSlots;
        if (argExpr->kind() == HirExprKind::Name) {
          const auto localIt = callerLocals.find(argExpr->name());
          if (localIt != callerLocals.end() &&
              (localIt->second.kind == LocalInfo::Kind::Reference ||
               (localIt->second.kind == LocalInfo::Kind::Value &&
                !localIt->second.structTypeName.empty()))) {
            IrLowererFunctionEmitter(function.instructions)
                .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIt->second.index));
            pushedAddress = true;
          }
        }
      }
      if (!pushedAddress && !emitExpr(*argExpr, callerLocals)) {
        return false;
      }
      argLocals.push_back(allocTempLocal());
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(argLocals.back()));
    }
    uint32_t pushedArgSlots = 0;
    for (size_t argIndex = 0; argIndex < argLocals.size(); ++argIndex) {
      if (calleeTakesThis && argIndex == 0) {
        for (int32_t slot = 0; slot < receiverSlots; ++slot) {
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(argLocals[argIndex]));
          if (slot != 0) {
            IrLowererFunctionEmitter(function.instructions)
                .emit(IrOpcode::PushI64, static_cast<uint64_t>(slot) * IrSlotBytes);
            IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
          }
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::LoadIndirect, 0);
        }
        pushedArgSlots += static_cast<uint32_t>(receiverSlots);
      } else {
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(argLocals[argIndex]));
        pushedArgSlots += 1;
      }
    }
    const uint64_t placeholderImm = (uint64_t(1) << 32) | realCallIt->second;
    setupStage.placeholderCallPopsByInstruction[IrLowererFunctionEmitter(function.instructions)
                                                    .currentPosition()] = pushedArgSlots;
    IrLowererFunctionEmitter(function.instructions)
        .emit(calleeReturnInfo.returnsVoid ? IrOpcode::CallVoid : IrOpcode::Call, placeholderImm);
    if (!calleeReturnInfo.returnsVoid && !requireValue) {
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Pop, 0);
    }
    return true;
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
