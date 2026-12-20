#include "statements/IrLowererExprStatements.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererSharedTypes.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "flow/IrLowererOnErrorHelpers.h"
#include "collections/IrLowererReturnedArray.h"
#include "flow/IrLowererScopeCleanup.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "statements/IrLowererStatementCallHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;

std::vector<IrInstruction> &instructionsOf(const ExprStatementServices &s) {
  return s.setupStage.function.instructions;
}

// Emits `bodyStmts` in a scope of their own, whose hidden locals are destroyed when it ends.
bool emitScopedBody(const ExprStatementServices &s,
                    const HirExprViewRange &bodyStmts,
                    const LocalMap &localsIn) {
  s.pushFileScope();
  LocalMap blockLocals = localsIn;
  for (const auto &bodyStmt : bodyStmts) {
    if (!s.emitStatement(bodyStmt, blockLocals)) {
      return false;
    }
  }
  s.emitFileScopeCleanup(s.setupStage.fileScopeStack.back());
  s.popFileScope();
  return true;
}

// A block statement `name() { ... }` that is not a definition: it inherits the `on_error` handler in force, and its
// own `on_error` overrides it for the block and what is nested in it.
RuleResult tryBlock(const ExprStatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
  if (stmt.kind() != HirExprKind::Call || !isBlockCall(stmt) || !stmt.hasBodyArguments ||
      s.resolveDefinitionCall(stmt) != nullptr) {
    return std::nullopt;
  }
  if (!stmt.args().empty() || !stmt.templateArgs().empty() || hasNamedArguments(stmt.argNames())) {
    s.error = "block does not accept arguments";
    return false;
  }
  std::optional<OnErrorHandler> blockOnError;
  auto definitionExists = [&](const std::string &path) {
    return s.setupStage.defMap.find(path) != s.setupStage.defMap.end();
  };
  if (!parseOnErrorTransform(stmt.transforms(),
                             stmt.namespacePrefix(),
                             "block",
                             s.resolveExprPath,
                             definitionExists,
                             blockOnError,
                             s.error)) {
    return false;
  }
  auto &currentOnError = s.setupStage.currentOnError;
  OnErrorScope onErrorScope(currentOnError,
                            blockOnError.has_value() ? blockOnError : currentOnError);
  return emitScopedBody(s, stmt.bodyArguments(), localsIn);
}

// A call that carries a body (`f(x) { ... }` that is not a block): the call is emitted without it, its result
// dropped, and the body's statements run in a scope of their own.
RuleResult
tryCallWithBody(const ExprStatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
  if (stmt.kind() != HirExprKind::Call ||
      !((stmt.hasBodyArguments || !stmt.bodyArguments().empty()) && !isBlockCall(stmt))) {
    return std::nullopt;
  }
  HirBuiltExpr callExpr = stmt.toExpr();
  callExpr.mutableBodyArguments().clear();
  callExpr.hasBodyArguments = false;
  HirDefinitionPtr callee = nullptr;
  if (callExpr.isMethodCall && !s.isArrayCountCall(callExpr, localsIn) &&
      !s.isStringCountCall(callExpr, localsIn) && !s.isVectorCapacityCall(callExpr, localsIn)) {
    callee = s.resolveMethodCallDefinition(callExpr, localsIn);
    if (!callee) {
      return false;
    }
  } else {
    callee = s.resolveDefinitionCall(callExpr);
    if (!callee) {
      s.error = "block arguments require a definition target: " + s.resolveExprPath(callExpr);
      return false;
    }
  }
  ReturnInfo info;
  if (!s.getReturnInfo(callee->fullPath, info)) {
    return false;
  }
  if (!s.emitInlineDefinitionCall(callExpr, *callee, localsIn, false)) {
    return false;
  }
  dropInlinedStatementResult(instructionsOf(s), info.returnsVoid);
  return emitScopedBody(s, stmt.bodyArguments(), localsIn);
}

// A call to a member of the vector backing record is emitted inline and its result dropped.
RuleResult
tryVectorBackingCall(const ExprStatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
  if (stmt.kind() != HirExprKind::Call || stmt.isMethodCall ||
      stmt.name().rfind(vectorBackingMemberRoot(), 0) != 0) {
    return std::nullopt;
  }
  HirDefinitionPtr callee = s.resolveDefinitionCall(stmt);
  if (callee == nullptr) {
    return std::nullopt;
  }
  ReturnInfo info;
  if (!s.getReturnInfo(callee->fullPath, info)) {
    return false;
  }
  if (!s.emitInlineDefinitionCall(stmt, *callee, localsIn, false)) {
    return false;
  }
  dropInlinedStatementResult(instructionsOf(s), info.returnsVoid);
  return true;
}

// A discarded returned array is freed at the end of its statement.
RuleResult tryDiscardedReturnedArray(const ExprStatementServices &s,
                                     const HirExprView &stmt,
                                     LocalMap &localsIn) {
  bool lowered = false;
  if (stmt.kind() == HirExprKind::Call && !stmt.isMethodCall && !stmt.isFieldAccess &&
      bindDiscardedReturnedArray(s.returnedArrayHoistInput, localsIn, stmt, lowered)) {
    return lowered;
  }
  return std::nullopt;
}

// A discarded owning struct result (a call whose value nobody binds) is destroyed at the end of its statement.
RuleResult
tryDiscardedStruct(const ExprStatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
  if (stmt.kind() != HirExprKind::Call) {
    return std::nullopt;
  }
  const std::string discardedStruct = s.discardedTemporaryStructPath(stmt, localsIn);
  if (discardedStruct.empty()) {
    return std::nullopt;
  }
  if (!s.emitExpr(stmt, localsIn)) {
    return false;
  }
  const int32_t resultPtrLocal = s.allocTempLocal();
  instructionsOf(s).push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(resultPtrLocal)});
  return emitStructDestroyHelpersFromPtr(
      resultPtrLocal,
      discardedStruct,
      [&](const std::string &path) { return findStackDestroyHelper(s.setupStage.defMap, path); },
      [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
        return s.resolveStructSlotLayout(path, layoutOut);
      },
      [&]() { return s.allocTempLocal(); },
      instructionsOf(s),
      localsIn,
      s.emitInlineDefinitionCall,
      s.error);
}

// A discarded sum result destroys its active payload at the end of its statement.
RuleResult
tryDiscardedSum(const ExprStatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
  if (stmt.kind() != HirExprKind::Call) {
    return std::nullopt;
  }
  const std::string discardedSum = s.discardedTemporarySumPath(stmt, localsIn);
  if (discardedSum.empty()) {
    return std::nullopt;
  }
  HirDefinitionPtr sumDef = s.sumHelpers.resolveSumDefinitionByPath(discardedSum);
  if (sumDef == nullptr || !s.emitExpr(stmt, localsIn)) {
    return false;
  }
  const int32_t resultPtrLocal = s.allocTempLocal();
  instructionsOf(s).push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(resultPtrLocal)});
  return s.sumHelpers.emitActiveSumPayloadDestroyFromSumPtr(*sumDef, resultPtrLocal, localsIn);
}

// The element type text and its namespace of the fresh builtin vector `stmt` makes (`vector<T>(...)`, or a
// definition or method returning one).
void discardedVectorElement(
    const ExprStatementServices &s,
    const HirExprView &stmt,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveCallee,
    HirDefinitionPtr vectorMethod,
    std::string &elementTextOut,
    std::string &elementNamespaceOut) {
  elementNamespaceOut = stmt.namespacePrefix();
  std::string collectionName;
  if (vectorMethod == nullptr && getBuiltinCollectionName(stmt, collectionName) &&
      !isUserShadowedCollectionCall(stmt, resolveCallee)) {
    if (stmt.templateArgs().size() == 1) {
      elementTextOut = trimTemplateTypeText(stmt.templateArgs().front());
    }
    return;
  }
  HirDefinitionPtr callee = vectorMethod != nullptr ? vectorMethod : s.resolveDefinitionCall(stmt);
  if (callee == nullptr) {
    return;
  }
  elementNamespaceOut = callee->namespacePrefix;
  for (const auto &transform : callee->transforms) {
    std::string base;
    if (transform.name == "return" && transform.templateArgs.size() == 1 &&
        splitTemplateTypeName(
            trimTemplateTypeText(transform.templateArgs.front()), base, elementTextOut)) {
      elementTextOut = trimTemplateTypeText(elementTextOut);
      break;
    }
  }
  if (elementTextOut.empty()) {
    elementTextOut = builtinVectorResultElementText(*callee, &s.setupStage.inferredVectorResults);
  }
}

// The struct path of the vector's elements when they need destroying (empty otherwise), and the slots of one
// element.
void discardedVectorElementStruct(const ExprStatementServices &s,
                                  const std::string &elementText,
                                  const std::string &elementNamespace,
                                  std::string &elementStructPath,
                                  int32_t &elementSlots) {
  elementSlots = 1;
  if (elementText.empty() ||
      !resolveBuiltinVectorElementStructPath(
          elementText,
          elementNamespace,
          [&](const std::string &typeName,
              const std::string &namespacePrefix,
              std::string &pathOut) {
            return s.resolveStructTypeName(typeName, namespacePrefix, pathOut);
          },
          elementStructPath) ||
      elementStructPath.empty()) {
    return;
  }
  StructSlotLayoutInfo elementLayout;
  if (s.resolveStructSlotLayout(elementStructPath, elementLayout) && elementLayout.totalSlots > 0) {
    elementSlots = elementLayout.totalSlots;
  }
  if (!structNeedsDestroyHelpers(
          elementStructPath,
          [&](const std::string &path) {
            return findStackDestroyHelper(s.setupStage.defMap, path);
          },
          [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
            return s.resolveStructSlotLayout(path, layoutOut);
          })) {
    elementStructPath.clear();
  }
}

// A discarded fresh builtin vector frees its buffer and destroys its elements at the end of its statement.
RuleResult
tryDiscardedVector(const ExprStatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
  if (stmt.kind() != HirExprKind::Call) {
    return std::nullopt;
  }
  const auto resolveDiscardedCallee =
      makeCallOrMethodResolver(s.resolveDefinitionCall, s.resolveMethodCallDefinition, localsIn);
  HirDefinitionPtr discardedVectorMethod = nullptr;
  if (stmt.isMethodCall &&
      isFreshBuiltinVectorExpr(stmt, resolveDiscardedCallee, &s.setupStage.inferredVectorResults)) {
    discardedVectorMethod = resolveDiscardedCallee(stmt);
  }
  if (discardedVectorMethod == nullptr &&
      !isFreshBuiltinVectorExpr(
          stmt, resolveDiscardedCallee, &s.setupStage.inferredVectorResults)) {
    return std::nullopt;
  }
  std::string elementText;
  std::string elementNamespace;
  discardedVectorElement(
      s, stmt, resolveDiscardedCallee, discardedVectorMethod, elementText, elementNamespace);
  std::string elementStructPath;
  int32_t elementSlots = 1;
  discardedVectorElementStruct(s, elementText, elementNamespace, elementStructPath, elementSlots);
  if (!s.emitExpr(stmt, localsIn)) {
    return false;
  }
  const int32_t recordPtrLocal = s.allocTempLocal();
  instructionsOf(s).push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(recordPtrLocal)});
  LowerSetupStageState::DropEntry entry{recordPtrLocal, -1, elementStructPath};
  entry.builtinVectorElementSlots = elementSlots;
  return s.emitBuiltinVectorDrop(entry);
}

using Rule = RuleResult (*)(const ExprStatementServices &, const HirExprView &, LocalMap &);

constexpr Rule Rules[] = {tryBlock,
                          tryCallWithBody,
                          tryVectorBackingCall,
                          tryDiscardedReturnedArray,
                          tryDiscardedStruct,
                          tryDiscardedSum,
                          tryDiscardedVector};

} // namespace

std::optional<bool> tryEmitExprStatement(const ExprStatementServices &services,
                                         const HirExprView &stmt,
                                         LocalMap &localsIn) {
  for (const Rule rule : Rules) {
    if (const RuleResult result = rule(services, stmt, localsIn); result.has_value()) {
      return result;
    }
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
