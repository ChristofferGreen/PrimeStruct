#include "emit/IrLowererEmitHelpers.h"
#include "core/IrLowererSemanticProductCoverage.h"

#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "access/IrLowererIndexKindHelpers.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "flow/IrLowererScopeCleanup.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "strings/IrLowererStringLiteralHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

void installEmitHelpers(const EmitHelperServices &services) {
  LowerSetupStageState &setupStage = services.setupStage;
  LowerReturnEmitStageState &stateOut = services.state;
  std::string &error = services.error;
  const CallResolutionAdapters &callResolutionAdapters = services.callResolutionAdapters;
  const ScopeCleanupServices &scopeCleanupServices = services.scopeCleanup;
  IrFunction &function = setupStage.function;
  auto &defMap = setupStage.defMap;
  int32_t &nextLocal = setupStage.nextLocal;
  auto &fileScopeStack = setupStage.fileScopeStack;
  const auto &setupLocalsOrchestration = setupStage.setupLocalsOrchestration;
  const auto &runtimeErrorAndStringLiteralSetup =
      setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup;
  auto &internString = runtimeErrorAndStringLiteralSetup.stringLiteralHelpers.internString;
  auto &emitArrayIndexOutOfBounds =
      runtimeErrorAndStringLiteralSetup.runtimeErrorEmitters.emitArrayIndexOutOfBounds;
  auto &isEntryArgsName =
      setupLocalsOrchestration.entryCountAccessSetup.classifiers.isEntryArgsName;
  auto &resolveStructSlotLayout =
      setupLocalsOrchestration.structSlotResolutionAdapters.resolveStructSlotLayout;
  auto &resolveExprPath = callResolutionAdapters.resolveExprPath;
  auto &getReturnInfo = setupStage.inferenceSetupBootstrap.getReturnInfo;
  auto &inferExprKind = setupStage.inferenceSetupBootstrap.inferExprKind;
  auto &resolveMethodCallDefinition =
      setupStage.inferenceSetupBootstrap.resolveMethodCallDefinition;
  auto &allocTempLocal = stateOut.allocTempLocal;
  auto &emitStructCopyFromPtrs = stateOut.emitStructCopyFromPtrs;
  auto &emitStructCopySlots = stateOut.emitStructCopySlots;
  auto &emitInlineDefinitionCall = stateOut.emitInlineDefinitionCall;
  auto &emitFileScopeCleanup = stateOut.emitFileScopeCleanup;
  auto &emitFileScopeCleanupAll = stateOut.emitFileScopeCleanupAll;
  auto &pushFileScope = stateOut.pushFileScope;
  auto &popFileScope = stateOut.popFileScope;
  auto &emitBlock = stateOut.emitBlock;
  auto &emitFloatLiteral = stateOut.emitFloatLiteral;
  auto &emitCompareToZero = stateOut.emitCompareToZero;
  auto &resolveDefinitionCall = stateOut.resolveDefinitionCall;
  auto &resolveResultExprInfo = stateOut.resolveResultExprInfo;
  auto &emitStringValueForCall = stateOut.emitStringValueForCall;
  auto &emitExpr = stateOut.emitExpr;
  auto &emitStatement = stateOut.emitStatement;

  allocTempLocal = [&]() -> int32_t { return nextLocal++; };
  emitStructCopyFromPtrs =
      [&](int32_t destPtrLocal, int32_t srcPtrLocal, int32_t slotCount) -> bool {
    return ir_lowerer::emitStructCopyFromPtrs(
        function.instructions, destPtrLocal, srcPtrLocal, slotCount, [&]() {
          return allocTempLocal();
        });
  };
  setupStage.ownedArrayElementHelpers = [&](const std::string &elementPath,
                                            const LocalMap &locals) {
    return ir_lowerer::makeOwnedArrayElementHelpers(
        elementPath,
        defMap,
        [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
          return resolveStructSlotLayout(path, layoutOut);
        },
        [&]() { return allocTempLocal(); },
        function.instructions,
        locals,
        [&](const Expr &callExpr,
            const Definition &callee,
            const LocalMap &callLocals,
            bool requireValue) {
          return emitInlineDefinitionCall(callExpr, callee, callLocals, requireValue);
        },
        error);
  };
  emitStructCopySlots = [&](int32_t destBaseLocal, int32_t srcPtrLocal, int32_t slotCount) -> bool {
    return ir_lowerer::emitStructCopySlots(
        function.instructions, destBaseLocal, srcPtrLocal, slotCount, [&]() {
          return allocTempLocal();
        });
  };
  emitFileScopeCleanup = [&](const std::vector<int32_t> &scopeRef) {
    ir_lowerer::emitScopeCleanup(scopeRef, scopeCleanupServices);
  };
  emitFileScopeCleanupAll = [&]() { ir_lowerer::emitAllScopesCleanup(scopeCleanupServices); };
  // The live scope entries, outermost scope first and each scope in declaration order.
  const auto liveScopeEntries = [&]() {
    std::vector<int32_t> entries;
    for (const std::vector<int32_t> &scope : fileScopeStack) {
      entries.insert(entries.end(), scope.begin(), scope.end());
    }
    return entries;
  };
  auto &sharedReturnExits = stateOut.sharedReturnExits;
  stateOut.beginSharedReturnExits = [&](bool enabled) { sharedReturnExits.begin(enabled); };
  // `valueLocal >= 0`: the value to return is that local, not on the operand stack yet.
  stateOut.emitSharedReturn = [&, liveScopeEntries](IrOpcode returnOp, int32_t valueLocal) -> bool {
    const std::vector<int32_t> entries = liveScopeEntries();
    if (!sharedReturnExits.shouldShare(entries)) {
      return false;
    }
    if (valueLocal >= 0) {
      function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(valueLocal)});
    }
    sharedReturnExits.emitExit(
        function.instructions, returnOp, entries, [&]() { return allocTempLocal(); });
    return true;
  };
  stateOut.endsWithSharedReturnExit = [&]() {
    return sharedReturnExits.endsWithSharedExit(function.instructions.size());
  };
  stateOut.finishSharedReturnExits = [&]() {
    // Destroy helpers lower inline calls, which push scopes of their own: give them a scope to push onto.
    fileScopeStack.emplace_back();
    const bool finished = sharedReturnExits.finish(function.instructions, [&](int32_t scopeEntry) {
      if (scopeEntry >= 0) {
        ir_lowerer::emitFileScopeCleanup(function.instructions, std::vector<int32_t>{scopeEntry});
        return true;
      }
      const LowerSetupStageState::DropEntry entry =
          setupStage.dropEntries[static_cast<size_t>(-scopeEntry - 1)];
      return ir_lowerer::emitDropEntryCleanup(entry, scopeCleanupServices);
    });
    fileScopeStack.pop_back();
    return finished;
  };
  pushFileScope = [&]() { fileScopeStack.emplace_back(); };
  popFileScope = [&]() { fileScopeStack.pop_back(); };

  emitBlock = [&](const Expr &blockExpr, LocalMap &blockLocals) -> bool {
    if (blockExpr.kind() != Expr::Kind::Call) {
      error = "native backend expects if branch blocks to be calls";
      return false;
    }
    if (!blockExpr.args().empty()) {
      error = "native backend does not support arguments on if branch blocks";
      return false;
    }
    pushFileScope();
    for (const auto &stmt : blockExpr.bodyArguments()) {
      if (!emitStatement(stmt, blockLocals)) {
        return false;
      }
    }
    emitFileScopeCleanup(fileScopeStack.back());
    popFileScope();
    return true;
  };

  emitFloatLiteral = [&](const Expr &expr) -> bool {
    return ir_lowerer::emitFloatLiteral(function.instructions, expr, error);
  };

  emitCompareToZero = [&](LocalInfo::ValueKind kind, bool equals) -> bool {
    return ir_lowerer::emitCompareToZero(function.instructions, kind, equals, error);
  };

  resolveDefinitionCall = ir_lowerer::makeResolveDefinitionCall(
      defMap, resolveExprPath, callResolutionAdapters.semanticProgram);
  resolveResultExprInfo = ir_lowerer::makeResolveResultExprInfoFromLocals(
      [&](const Expr &callExpr, const LocalMap &localsForCall) -> const Definition * {
        return resolveMethodCallDefinition(callExpr, localsForCall);
      },
      resolveDefinitionCall,
      [&](const std::string &path, ReturnInfo &info) -> bool {
        return getReturnInfo && getReturnInfo(path, info);
      },
      [&](const Expr &expr, const LocalMap &localsForKind) -> LocalInfo::ValueKind {
        return inferExprKind(expr, localsForKind);
      },
      callResolutionAdapters.semanticProgram,
      &callResolutionAdapters.semanticProductTargets.semanticIndex,
      &error);

  emitStringValueForCall = [&](const Expr &arg,
                               const LocalMap &callerLocals,
                               LocalInfo::StringSource &sourceOut,
                               int32_t &stringIndexOut,
                               bool &argvCheckedOut) -> bool {
    return ir_lowerer::emitStringValueForCallFromLocals(
        arg,
        callerLocals,
        internString,
        [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
        [&](const Expr &callExpr, std::string &accessName) {
          if (getBuiltinArrayAccessName(callExpr, accessName)) {
            return true;
          }
          if (callExpr.name() == "at" || callExpr.name() == "/at") {
            accessName = "at";
            return true;
          }
          if (callExpr.name() == "at_unsafe" || callExpr.name() == "/at_unsafe") {
            accessName = "at_unsafe";
            return true;
          }
          return false;
        },
        [&](const Expr &targetExpr) { return isEntryArgsName(targetExpr, callerLocals); },
        [&](const Expr &indexExpr,
            const std::string &accessName,
            ir_lowerer::StringIndexOps &ops,
            std::string &helperError) -> bool {
          LocalInfo::ValueKind indexKind =
              normalizeIndexKind(inferExprKind(indexExpr, callerLocals));
          if (!isSupportedIndexKind(indexKind)) {
            helperError = "native backend requires integer indices for " + accessName;
            return false;
          }
          ops.pushZero = pushZeroForIndex(indexKind);
          ops.cmpLt = cmpLtForIndex(indexKind);
          ops.cmpGe = cmpGeForIndex(indexKind);
          ops.skipNegativeCheck = ((indexKind == LocalInfo::ValueKind::UInt64 ||
                                    indexKind == LocalInfo::ValueKind::UInt8));
          return true;
        },
        [&](const Expr &exprToEmit) { return emitExpr(exprToEmit, callerLocals); },
        [&](const Expr &callExpr) {
          if (inferExprKind(callExpr, callerLocals) == LocalInfo::ValueKind::String) {
            return true;
          }
          if (callResolutionAdapters.semanticProgram == nullptr) {
            return false;
          }
          const auto *queryFact = ir_lowerer::findSemanticProductQueryFact(
              callResolutionAdapters.semanticProgram,
              callResolutionAdapters.semanticProductTargets.semanticIndex,
              callExpr);
          if (queryFact == nullptr) {
            return false;
          }
          const std::string queryType =
              resolveSemanticProductTypeText(callResolutionAdapters.semanticProgram,
                                             queryFact->queryTypeText,
                                             queryFact->queryTypeTextId);
          const std::string bindingType =
              resolveSemanticProductTypeText(callResolutionAdapters.semanticProgram,
                                             queryFact->bindingTypeText,
                                             queryFact->bindingTypeTextId);
          return queryType == "string" || queryType == primec::collection_helpers::kRootedString ||
                 bindingType == "string" ||
                 bindingType == primec::collection_helpers::kRootedString;
        },
        [&](const Expr &valueExpr) { return inferExprKind(valueExpr, callerLocals); },
        [&]() { return allocTempLocal(); },
        [&]() { return function.instructions.size(); },
        [&](size_t index, int32_t imm) { function.instructions.at(index).imm = imm; },
        [&]() { emitArrayIndexOutOfBounds(); },
        sourceOut,
        stringIndexOut,
        argvCheckedOut,
        error);
  };
}

} // namespace primec::ir_lowerer
