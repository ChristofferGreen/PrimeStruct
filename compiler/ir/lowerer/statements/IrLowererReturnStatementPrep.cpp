#include "core/IrLowererFunctionEmitter.h"
#include "statements/IrLowererReturnStatementPrep.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererMadeStructNames.h"

#include "statements/IrLowererReturnShapes.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

void releaseReturnedLocals(const HirExprView &returnedExpr,
                           LocalMap &locals,
                           std::vector<IrInstruction> &instructions,
                           SumHelpersContext &sumHelpers) {
  if (returnedExpr.kind() == HirExprKind::Name) {
    emitReleaseDropFlag(locals, returnedExpr.name(), [&](IrOpcode op, uint64_t imm) {
      IrLowererFunctionEmitter(instructions).emit(op, imm);
    });
    return;
  }
  if (returnedExpr.kind() != HirExprKind::Call) {
    return;
  }
  if (sumHelpers.isLegacyResultOkCall(returnedExpr) ||
      sumHelpers.isStdlibResultVariantHelperCall(returnedExpr, "ok") ||
      sumHelpers.isStdlibResultVariantHelperCall(returnedExpr, "error")) {
    for (const HirExprView arg : returnedExpr.args()) {
      releaseReturnedLocals(arg, locals, instructions, sumHelpers);
    }
    return;
  }
  if (isIfCall(returnedExpr) && returnedExpr.args().size() == 3) {
    releaseReturnedLocals(returnedExpr.args()[1], locals, instructions, sumHelpers);
    releaseReturnedLocals(returnedExpr.args()[2], locals, instructions, sumHelpers);
    return;
  }
  // An if branch's block envelope yields its last statement.
  if (returnedExpr.args().empty() && !returnedExpr.bodyArguments().empty()) {
    releaseReturnedLocals(returnedExpr.bodyArguments().back(), locals, instructions, sumHelpers);
  }
}

bool rewriteReturnedVectorPlace(const HirExprView &stmt,
                                const LocalMap &locals,
                                const std::string &definitionPath,
                                LowerSetupStageState &setupStage,
                                const ReturnPrepServices &services,
                                ReturnRewrite &rewrite,
                                bool &rewritten,
                                std::string &error) {
  rewritten = false;
  std::vector<IrInstruction> &instructions = setupStage.function.instructions;
  int32_t &nextLocal = setupStage.nextLocal;
  const auto defIt = services.defMap.find(definitionPath);
  const std::string elementText =
      defIt != services.defMap.end() && defIt->second != nullptr
          ? builtinVectorResultElementText(*defIt->second, &setupStage.inferredVectorResults)
          : std::string{};
  std::string elementStructPath;
  if (elementText.empty() || !resolveBuiltinVectorElementStructPath(elementText,
                                                                    defIt->second->namespacePrefix,
                                                                    services.resolveStructTypeName,
                                                                    elementStructPath)) {
    return true;
  }
  constexpr int32_t VectorRecordSlots = 5;
  const int32_t sourceRecordLocal = services.allocTempLocal();
  if (!services.emitExpr(stmt.args().front(), locals)) {
    return false;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(sourceRecordLocal));
  const int32_t recordBaseLocal = nextLocal;
  nextLocal += VectorRecordSlots;
  if (!services.emitStructCopySlots(recordBaseLocal, sourceRecordLocal, VectorRecordSlots)) {
    return false;
  }
  const int32_t recordPtrLocal = services.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(recordBaseLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(recordPtrLocal));
  if (!emitBuiltinVectorCopyFromPtrs(
          recordPtrLocal,
          sourceRecordLocal,
          elementStructPath,
          [&](const std::string &path) -> HirDefinitionPtr {
            auto copyIt = services.defMap.find(path + "/Copy");
            return copyIt == services.defMap.end() ? nullptr : copyIt->second;
          },
          services.resolveStructSlotLayout,
          services.allocTempLocal,
          instructions,
          locals,
          services.emitInlineDefinitionCall,
          error,
          trimTemplateTypeText(elementText) == "u8")) {
    return false;
  }
  rewrite.locals = locals;
  LocalInfo copiedVectorInfo;
  copiedVectorInfo.kind = LocalInfo::Kind::Vector;
  copiedVectorInfo.index = recordPtrLocal;
  const std::string copiedVectorName = "__native_return_vector_" + std::to_string(recordPtrLocal);
  rewrite.locals.emplace(copiedVectorName, copiedVectorInfo);
  rewrite.stmt = stmt.toExpr();
  HirBuiltExpr copiedVectorExpr;
  copiedVectorExpr.setKind(HirExprKind::Name);
  copiedVectorExpr.setName(copiedVectorName);
  markLowererMadeLocalName(copiedVectorExpr, rewrite.locals);
  rewrite.stmt.mutableArgs().front() = std::move(copiedVectorExpr);
  rewritten = true;
  return true;
}

SumReturnResult
tryEmitResultSumReturn(const HirExprView &returnValueExpr,
                       const LocalMap &locals,
                       HirDefinitionPtr returnSumDef,
                       bool returnsStdlibResultSum,
                       const std::function<bool(const HirExprView &)> &returnValueIsPackedResult,
                       const std::function<bool(int32_t, int32_t)> &emitReturnSumStorage,
                       LowerSetupStageState &setupStage,
                       const ReturnPrepServices &services,
                       std::string &error) {
  SumHelpersContext &sumHelpers = services.sumHelpers;
  std::vector<IrInstruction> &instructions = setupStage.function.instructions;
  int32_t &nextLocal = setupStage.nextLocal;
  if (returnSumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*returnSumDef) &&
      (sumHelpers.isLegacyResultOkCall(returnValueExpr) ||
       sumHelpers.isStdlibResultVariantHelperCall(returnValueExpr, "ok") ||
       sumHelpers.isStdlibResultVariantHelperCall(returnValueExpr, "error") ||
       sumHelpers.isLegacyResultMapCall(returnValueExpr) ||
       sumHelpers.isLegacyResultAndThenCall(returnValueExpr) ||
       sumHelpers.isLegacyResultMap2Call(returnValueExpr))) {
    int32_t totalSlots = 0;
    if (!sumHelpers.loweredSumSlotCount(*returnSumDef, totalSlots)) {
      if (error.empty()) {
        error = "native backend does not support sum payload type on " + returnSumDef->fullPath;
      }
      return SumReturnResult::Failed;
    }
    const int32_t baseLocal = nextLocal;
    nextLocal += totalSlots;
    const int32_t ptrLocal = nextLocal++;
    sumHelpers.emitLoweredSumHeader(baseLocal, totalSlots);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
    if (!sumHelpers.emitLoweredSumConstructionIntoLocal(
            baseLocal, *returnSumDef, returnValueExpr, locals)) {
      return SumReturnResult::Failed;
    }
    return emitReturnSumStorage(ptrLocal, totalSlots) ? SumReturnResult::Emitted
                                                      : SumReturnResult::Failed;
  }
  if (returnsStdlibResultSum && returnValueIsPackedResult(returnValueExpr)) {
    // A hand-packed Result (the stdlib error helpers, legacy producers) is decoded into sum
    // storage so callers still read one representation.
    int32_t totalSlots = 0;
    if (!sumHelpers.loweredSumSlotCount(*returnSumDef, totalSlots)) {
      if (error.empty()) {
        error = "native backend does not support sum payload type on " + returnSumDef->fullPath;
      }
      return SumReturnResult::Failed;
    }
    const int32_t baseLocal = nextLocal;
    const std::optional<bool> decoded =
        sumHelpers.emitPackedResultIntoSum(*returnSumDef, baseLocal, [&]() {
          nextLocal += totalSlots;
          sumHelpers.emitLoweredSumHeader(baseLocal, totalSlots);
          return services.emitExpr(returnValueExpr, locals);
        });
    if (decoded.has_value()) {
      if (!*decoded) {
        return SumReturnResult::Failed;
      }
      const int32_t ptrLocal = nextLocal++;
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
      return emitReturnSumStorage(ptrLocal, totalSlots) ? SumReturnResult::Emitted
                                                        : SumReturnResult::Failed;
    }
  }
  return SumReturnResult::NotThisKind;
}

bool stabilizeAggregateReturn(const LocalMap &localsIn,
                              const AggregateReturnInputs &inputs,
                              LowerSetupStageState &setupStage,
                              const ReturnPrepServices &services,
                              ReturnRewrite &rewrite,
                              HirExprPtr &emittedStmt,
                              const LocalMap *&emittedLocals,
                              std::string &error) {
  SumHelpersContext &sumHelpers = services.sumHelpers;
  std::vector<IrInstruction> &instructions = setupStage.function.instructions;
  int32_t &nextLocal = setupStage.nextLocal;
  const HirExprView stableReturnValueExpr = emittedStmt->args().front();
  const bool stableReturnValueIsPackedResult =
      stableReturnValueExpr.kind() == HirExprKind::Name && [&]() {
        auto localIt = emittedLocals->find(stableReturnValueExpr.name());
        return localIt != emittedLocals->end() && localIt->second.isResult &&
               localIt->second.structTypeName.empty();
      }();
  StructSlotLayoutInfo layout;
  std::string aggregateStructPath;
  const std::string inferredStructPath =
      services.inferStructExprPath(stableReturnValueExpr, *emittedLocals);
  if (!inferredStructPath.empty() && services.resolveStructSlotLayout(inferredStructPath, layout)) {
    aggregateStructPath = inferredStructPath;
  }
  if (aggregateStructPath.empty() && !stableReturnValueIsPackedResult) {
    const std::string declaredStructPath = inputs.declaredStructReturnPath();
    if (!declaredStructPath.empty() &&
        services.resolveStructSlotLayout(declaredStructPath, layout)) {
      aggregateStructPath = declaredStructPath;
    }
  }
  const bool shouldStabilizeAggregateReturn = !aggregateStructPath.empty() &&
                                              !inputs.declaredReturnIsPointerLikeHandle &&
                                              (stableReturnValueExpr.kind() == HirExprKind::Call ||
                                               stableReturnValueExpr.kind() == HirExprKind::Name);
  const bool inRealCall = inputs.realCallStructReturnLocal >= 0 && !inputs.inInlinedCall;
  if (inRealCall && definitionReturnsBuiltinVector(services.defMap, inputs.functionName)) {
    if (!emitRealCallVectorReturn(*emittedStmt,
                                  *emittedLocals,
                                  inputs.realCallStructReturnLocal,
                                  services.emitExpr,
                                  services.allocTempLocal,
                                  instructions,
                                  rewrite.stmt,
                                  rewrite.locals,
                                  error)) {
      return false;
    }
    emittedStmt = &rewrite.stmt;
    emittedLocals = &rewrite.locals;
  } else if (inRealCall && !shouldStabilizeAggregateReturn && inputs.packedResultBlockSlots == 0) {
    error =
        "a real call that returns a struct needs a struct value to return: " + inputs.functionName;
    return false;
  }
  if (!shouldStabilizeAggregateReturn) {
    return true;
  }
  // A real call copies the struct straight into the caller's result block, its last parameter.
  const bool intoCallerBlock = inRealCall;
  int32_t baseLocal = -1;
  int32_t ptrLocal = inputs.realCallStructReturnLocal;
  if (!intoCallerBlock) {
    baseLocal = nextLocal;
    nextLocal += layout.totalSlots;
    ptrLocal = nextLocal++;
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI32,
              static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1)));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  }
  const int32_t srcPtrLocal = services.allocTempLocal();
  if (!services.emitExpr(stableReturnValueExpr, *emittedLocals)) {
    return false;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
  sumHelpers.emitKeepSumBlockInFrame(intoCallerBlock ? aggregateStructPath : std::string());
  if (intoCallerBlock ? !services.emitStructCopyFromPtrs(ptrLocal, srcPtrLocal, layout.totalSlots)
                      : !services.emitStructCopySlots(baseLocal, srcPtrLocal, layout.totalSlots)) {
    return false;
  }
  if (stableReturnValueExpr.kind() == HirExprKind::Name ||
      services.isTemporaryStructCopySource(stableReturnValueExpr, *emittedLocals)) {
    emitDisarmTemporaryStructAfterCopy(
        [&](IrOpcode op, uint64_t imm) { IrLowererFunctionEmitter(instructions).emit(op, imm); },
        srcPtrLocal,
        aggregateStructPath);
  } else {
    // A value returned from a place (a field, an element) is the caller's own copy; the
    // place keeps owning its value.
    bool ranCopyHelper = false;
    if (!emitStructCopyHelpersFromPtrs(
            ptrLocal,
            srcPtrLocal,
            aggregateStructPath,
            [&](const std::string &path) -> HirDefinitionPtr {
              auto copyIt = services.defMap.find(path + "/Copy");
              return copyIt == services.defMap.end() ? nullptr : copyIt->second;
            },
            services.resolveStructSlotLayout,
            services.allocTempLocal,
            instructions,
            *emittedLocals,
            services.emitInlineDefinitionCall,
            ranCopyHelper,
            error)) {
      return false;
    }
  }
  rewrite.locals = localsIn;
  LocalInfo returnInfo;
  returnInfo.kind = LocalInfo::Kind::Value;
  returnInfo.valueKind = LocalInfo::ValueKind::Int64;
  returnInfo.structTypeName = aggregateStructPath;
  returnInfo.index = ptrLocal;
  if (HirDefinitionPtr returnSumDef = sumHelpers.resolveSumDefinitionByPath(aggregateStructPath);
      returnSumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*returnSumDef)) {
    sumHelpers.applyStdlibResultSumInfoToLocal(*returnSumDef, returnInfo);
  }
  const std::string tempReturnName = "__native_return_struct_" + std::to_string(ptrLocal);
  rewrite.locals.emplace(tempReturnName, returnInfo);
  rewrite.stmt = emittedStmt->toExpr();
  HirBuiltExpr stableNameExpr;
  stableNameExpr.setKind(HirExprKind::Name);
  stableNameExpr.setName(tempReturnName);
  rewrite.stmt.mutableArgs().front() = std::move(stableNameExpr);
  emittedStmt = &rewrite.stmt;
  emittedLocals = &rewrite.locals;
  return true;
}

void cleanNestedScopesBeforeInlineReturn(
    LowerSetupStageState &setupStage,
    size_t bodyScopeDepth,
    std::vector<size_t> &returnJumps,
    const std::function<void(const std::vector<int32_t> &)> &cleanupScope) {
  IrLowererFunctionEmitter emitter(setupStage.function);
  auto &fileScopeStack = setupStage.fileScopeStack;
  if (fileScopeStack.size() > bodyScopeDepth && !returnJumps.empty()) {
    if (const auto returnJump =
            emitter.takeTrailingJumpIfMatches(IrOpcode::Jump, returnJumps.back())) {
      for (size_t depth = fileScopeStack.size(); depth > bodyScopeDepth; --depth) {
        cleanupScope(fileScopeStack[depth - 1]);
      }
      returnJumps.back() = emitter.currentPosition();
      emitter.emit(returnJump->op, returnJump->imm);
    }
  }
}

} // namespace primec::ir_lowerer
