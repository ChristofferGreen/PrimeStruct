#include "core/IrLowererFunctionEmitter.h"
#include <algorithm>
#include "statements/IrLowererStatementTemporaryReads.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <string>
#include <utility>

#include "core/IrLowererSharedTypes.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererMadeStructNames.h"
#include "statements/IrLowererReturnShapes.h"
#include "collections/IrLowererReturnedArray.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

HirBuiltExpr makeTemporaryReceiverBinding(const HirExprView &receiver, int32_t tempLocal) {
  HirBuiltExpr hiddenBinding;
  hiddenBinding.setKind(HirExprKind::Call);
  hiddenBinding.isBinding = true;
  hiddenBinding.setName("__temporary_receiver_" + std::to_string(tempLocal));
  hiddenBinding.setNamespacePrefix(receiver.namespacePrefix());
  hiddenBinding.sourceLine = receiver.sourceLine;
  hiddenBinding.sourceColumn = receiver.sourceColumn;
  hiddenBinding.mutableArgs().push_back(receiver.toExpr());
  // The binding holds the value of `receiver`: its type is the HIR type of that expression.
  hiddenBinding.rewrittenFromNodeId = receiver.hirNodeId();
  return hiddenBinding;
}

void replaceWithHiddenLocalName(HirBuiltExpr &target,
                                const std::string &name,
                                const std::string &namespacePrefix) {
  target = HirBuiltExpr{};
  target.setKind(HirExprKind::Name);
  target.setName(name);
  target.setNamespacePrefix(namespacePrefix);
}

bool emitStatementLifetimeBinding(LowerSetupStageState &setupStage,
                                  const LowerReturnEmitStatementFn &emitStatement,
                                  const HirExprView &hiddenBinding,
                                  LocalMap &readLocals) {
  const size_t scopeDepth = setupStage.fileScopeStack.size() - 1;
  const size_t entriesBefore = setupStage.fileScopeStack[scopeDepth].size();
  if (!emitStatement(hiddenBinding, readLocals)) {
    return false;
  }
  // The hidden local belongs to the statement, not to the call whose argument it is read in: the scope of that
  // call ends with the call, which would destroy the temporary while a view of it is still read by the rest of
  // the expression (`make().view().trim().toOwned()`). Home it in the scope of the statement's block.
  size_t homeDepth = scopeDepth;
  while (homeDepth > setupStage.statementScopeFloor &&
         std::find(setupStage.callScopeDepths.begin(), setupStage.callScopeDepths.end(), homeDepth) !=
             setupStage.callScopeDepths.end()) {
    --homeDepth;
  }
  auto &scope = setupStage.fileScopeStack[scopeDepth];
  for (size_t entry = entriesBefore; entry < scope.size();) {
    if (scope[entry] < 0) {
      setupStage.statementTemporaryDrops.push_back(scope[entry]);
      if (homeDepth != scopeDepth) {
        setupStage.fileScopeStack[homeDepth].push_back(scope[entry]);
        scope.erase(scope.begin() + static_cast<std::ptrdiff_t>(entry));
        continue;
      }
    }
    ++entry;
  }
  return true;
}

bool readsStatementVectorTemporary(const StatementTemporaryServices &s,
                                   const HirExprView &candidate,
                                   const LocalMap &localsIn) {
  return candidate.kind() == HirExprKind::Call && candidate.args().size() == 2 &&
         !s.setupStage.fileScopeStack.empty() && s.setupStage.statementNesting > 0 &&
         isFreshBuiltinVectorExpr(candidate.args().front(),
                                  makeCallOrMethodResolver(s.resolveDefinitionCall,
                                                           s.resolveMethodCallDefinition,
                                                           localsIn),
                                  &s.setupStage.inferredVectorResults);
}

bool isPlaceInStatementVectorTemporary(const StatementTemporaryServices &s,
                                       const HirExprView &place,
                                       const LocalMap &localsIn) {
  HirExprPtr current = HirExprPtr(place);
  while (current->kind() == HirExprKind::Call && !current->args().empty()) {
    if (readsStatementVectorTemporary(s, *current, localsIn)) {
      return true;
    }
    if (!(current->isFieldAccess && current->args().size() == 1) &&
        !isElementAccessCopySourceExpr(*current)) {
      return false;
    }
    current = HirExprPtr(current->args().front());
  }
  return false;
}

namespace {

using RuleResult = std::optional<bool>;

// `at(items, i)` and `at_unsafe(items, i)` spelled as a call or a method.
bool isSimpleElementReadName(const HirExprView &expr) {
  return isSimpleCallName(expr, "at") || isSimpleCallName(expr, "at_unsafe");
}

// A returned array that is an argument of this call (IrLowererReturnedArrayHoist.h).
RuleResult tryHoistReturnedArrayArguments(const StatementTemporaryServices &s,
                                          const HirExprView &expr,
                                          const LocalMap &localsIn) {
  if (!mayHoistReturnedArrayArguments(s.setupStage, expr)) {
    return std::nullopt;
  }
  ReturnedArrayHoistResult hoist;
  if (!hoistReturnedArrayArguments(s.returnedArrayHoist, localsIn, expr, hoist)) {
    return std::nullopt;
  }
  if (hoist.failed || !s.error.empty() || !s.emitExpr(hoist.rewritten, hoist.locals)) {
    return false;
  }
  emitReturnedArrayAliasHandoff(
      s.setupStage.function.instructions,
      [&]() { return s.allocTempLocal(); },
      hoist.hoisted,
      hoist.arrayCallee != nullptr
          ? returnedArrayOwnedFlag(s.setupStage.returnedArrayResult, hoist.arrayCallee)
          : -1,
      s.activeInlineContext != nullptr && hoist.arrayCallee != nullptr &&
              s.activeInlineContext->forwardDefPath == hoist.arrayCallee->fullPath
          ? s.activeInlineContext->ownedResultFlagLocal
          : -1);
  return true;
}

// The declared type of the hidden local that holds a fresh vector: the constructor's element, the element type of
// the task handle a `wait` reads, or the callee's declared or inferred return type.
void declareHiddenVectorType(const StatementTemporaryServices &s,
                             HirBuiltExpr &hiddenBinding,
                             const HirExprView &receiver,
                             const LocalMap &localsIn) {
  HirBuiltTransform vectorType;
  vectorType.name = "vector";
  std::string collectionName;
  if (getBuiltinCollectionName(receiver, collectionName)) {
    vectorType.templateArgs = receiver.templateArgs().toVector();
  } else if (isSimpleCallName(receiver, "wait") && receiver.args().size() == 1 &&
             receiver.args().front().kind() == HirExprKind::Name) {
    // The vector a task returned: its element type is on the handle.
    const auto handleIt = localsIn.find(receiver.args().front().name());
    if (handleIt != localsIn.end() && !handleIt->second.taskResultVectorElementText.empty()) {
      vectorType.templateArgs.push_back(handleIt->second.taskResultVectorElementText);
    }
  } else if (HirDefinitionPtr maker = makeCallOrMethodResolver(
                 s.resolveDefinitionCall, s.resolveMethodCallDefinition, localsIn)(receiver);
             maker != nullptr) {
    hiddenBinding.setNamespacePrefix(maker->namespacePrefix);
    for (const auto &transform : maker->transforms) {
      std::string base;
      std::string elementText;
      if (transform.name == "return" && transform.templateArgs.size() == 1 &&
          splitTemplateTypeName(
              trimTemplateTypeText(transform.templateArgs.front()), base, elementText)) {
        vectorType.templateArgs.push_back(trimTemplateTypeText(elementText));
        break;
      }
    }
    if (vectorType.templateArgs.empty()) {
      if (std::string inferredElement =
              builtinVectorResultElementText(*maker, &s.setupStage.inferredVectorResults);
          !inferredElement.empty()) {
        vectorType.templateArgs.push_back(std::move(inferredElement));
      }
    }
  }
  if (vectorType.templateArgs.size() == 1) {
    hiddenBinding.mutableTransforms().push_back(std::move(vectorType));
  }
}

// A fresh builtin vector that is only read (`make_values().count()`, `make_rows()[1i32].id`) is a hidden local of a
// scope that spans the read: it is lowered like any named vector and destroyed once the scalar result is loaded
// (docs/spec/value-lifecycle.md, Ownership).
RuleResult tryEmitFreshVectorRead(const StatementTemporaryServices &s,
                                  const HirExprView &expr,
                                  const LocalMap &localsIn) {
  auto &function = s.setupStage.function;
  if (expr.kind() != HirExprKind::Call || expr.isBinding || s.setupStage.fileScopeStack.empty()) {
    return std::nullopt;
  }
  size_t fieldDepth = 0;
  HirExprPtr read = HirExprPtr(expr);
  while (read->isFieldAccess && read->args().size() == 1 &&
         read->args().front().kind() == HirExprKind::Call) {
    read = HirExprPtr(read->args().front());
    ++fieldDepth;
  }
  const bool countRead = read->args().size() == 1 && fieldDepth == 0 &&
                         (isSimpleCallName(*read, "count") || isSimpleCallName(*read, "capacity"));
  const bool elementRead = read->args().size() == 2 && isSimpleElementReadName(*read);
  if (!((countRead || elementRead) && !read->isFieldAccess && !read->isBinding &&
        read->bodyArguments().empty() &&
        (isTaskVectorWait(read->args().front(), localsIn) ||
         isFreshBuiltinVectorExpr(read->args().front(),
                                  makeCallOrMethodResolver(s.resolveDefinitionCall,
                                                           s.resolveMethodCallDefinition,
                                                           localsIn),
                                  &s.setupStage.inferredVectorResults)))) {
    return std::nullopt;
  }
  HirDefinitionPtr reader = read->isMethodCall ? s.resolveMethodCallDefinition(*read, localsIn)
                                               : s.resolveDefinitionCall(*read);
  const auto resultKind = countRead ? LocalInfo::ValueKind::Int32 : s.inferExprKind(expr, localsIn);
  const bool scalarResult = resultKind != LocalInfo::ValueKind::Unknown &&
                            resultKind != LocalInfo::ValueKind::String &&
                            (countRead || s.inferStructExprPath(expr, localsIn).empty());
  // An element read as a struct, a `String` or a vector stays a place inside the hidden local, which
  // then lives to the end of the statement: every consumer copies out of it like out of a named vector.
  const bool statementLifetime =
      !scalarResult && elementRead && fieldDepth == 0 && s.setupStage.statementNesting > 0;
  if (!((reader == nullptr || reader->fullPath.rfind("/std/", 0) == 0) &&
        (scalarResult || statementLifetime))) {
    return std::nullopt;
  }
  const HirExprView receiver = read->args().front();
  HirBuiltExpr hiddenBinding;
  hiddenBinding.setKind(HirExprKind::Call);
  hiddenBinding.isBinding = true;
  hiddenBinding.setName("__vector_read_" + std::to_string(s.allocTempLocal()));
  hiddenBinding.setNamespacePrefix(receiver.namespacePrefix());
  hiddenBinding.sourceLine = receiver.sourceLine;
  hiddenBinding.sourceColumn = receiver.sourceColumn;
  hiddenBinding.mutableArgs().push_back(receiver.toExpr());
  // The binding holds the vector the read goes through: its type is the HIR type of that expression.
  hiddenBinding.rewrittenFromNodeId = receiver.hirNodeId();
  declareHiddenVectorType(s, hiddenBinding, receiver, localsIn);
  HirBuiltExpr readExpr = expr.toExpr();
  HirBuiltExpr *readCopy = &readExpr;
  for (size_t depth = 0; depth < fieldDepth; ++depth) {
    readCopy = &readCopy->mutableArgs().front();
  }
  replaceWithHiddenLocalName(
      readCopy->mutableArgs().front(), hiddenBinding.name(), receiver.namespacePrefix());
  if (statementLifetime) {
    LocalMap readLocals = localsIn;
    if (!emitStatementLifetimeBinding(s.setupStage, s.emitStatement, hiddenBinding, readLocals)) {
      return false;
    }
    markLowererMadeLocalName(readCopy->mutableArgs().front(), readLocals);
    return s.emitExpr(readExpr, readLocals);
  }
  s.pushFileScope();
  LocalMap readLocals = localsIn;
  if (!s.emitStatement(hiddenBinding, readLocals)) {
    return false;
  }
  markLowererMadeLocalName(readCopy->mutableArgs().front(), readLocals);
  if (!s.emitExpr(readExpr, readLocals)) {
    return false;
  }
  const int32_t resultLocal = s.allocTempLocal();
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
  s.emitFileScopeCleanup(s.setupStage.fileScopeStack.back());
  s.popFileScope();
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
  return true;
}

// A method call or element read on a call result that owns resources (`make_values().count()`) binds the receiver to
// a hidden local that lives to the end of the statement and is destroyed there, so the receiver is evaluated once and
// is still alive while the method reads it (docs/spec/value-lifecycle.md).
RuleResult tryEmitReadOfCallResult(const StatementTemporaryServices &s,
                                   const HirExprView &expr,
                                   const LocalMap &localsIn) {
  const bool receiverReadForm =
      expr.isMethodCall ||
      // A stdlib reader (`at`, `count`, `capacity`) of a stdlib vector record a call returns (the builtin vector
      // keeps its own path). `count(make())` keeps its plain name until the call is emitted, so the name is
      // matched as spelled as well as by the path of the resolved helper.
      (expr.kind() == HirExprKind::Call && !expr.isBinding && !expr.args().empty() &&
       (isStdlibVectorValueReaderPath(expr.name(), expr.args().size()) ||
        (expr.args().size() == 1 &&
         (isSimpleCallName(expr, "count") || isSimpleCallName(expr, "capacity")))) &&
       expr.args().front().kind() == HirExprKind::Call &&
       isCollectionVectorRecordPath(s.inferStructExprPath(expr.args().front(), localsIn))) ||
      (expr.args().size() == 2 && isSimpleElementReadName(expr));
  if (!(expr.kind() == HirExprKind::Call && receiverReadForm && !expr.isBinding &&
        !expr.isFieldAccess && !expr.args().empty() &&
        expr.args().front().kind() == HirExprKind::Call && !s.setupStage.fileScopeStack.empty() &&
        s.setupStage.statementNesting > 0 &&
        // A call shaped like an element access (`bag.at(i)`) is a temporary when it resolves to a user definition
        // that returns the value; a builtin vector's element read is a place (`isTemporaryStructCopySource`).
        ((!s.ownedTemporaryStructPath(expr.args().front(), localsIn).empty() &&
          s.isTemporaryStructCopySource(expr.args().front(), localsIn)) ||
         (isSimpleCallName(expr.args().front(), "wait") && expr.args().front().args().size() == 1 &&
          expr.args().front().args().front().kind() == HirExprKind::Name &&
          !s.inferStructExprPath(expr.args().front(), localsIn).empty())))) {
    return std::nullopt;
  }
  const HirExprView receiver = expr.args().front();
  HirBuiltExpr hiddenBinding = makeTemporaryReceiverBinding(receiver, s.allocTempLocal());
  HirBuiltExpr methodExpr = expr.toExpr();
  replaceWithHiddenLocalName(
      methodExpr.mutableArgs().front(), hiddenBinding.name(), receiver.namespacePrefix());
  LocalMap readLocals = localsIn;
  if (!emitStatementLifetimeBinding(s.setupStage, s.emitStatement, hiddenBinding, readLocals)) {
    return false;
  }
  markLowererMadeLocalName(methodExpr.mutableArgs().front(), readLocals);
  return s.emitExpr(methodExpr, readLocals);
}

// A method call on a field of a call result (`make().text.view()`): the view is a loan on the field, which is a
// place inside the temporary, so the temporary becomes a hidden local that lives to the end of the statement and is
// destroyed there, after the view was read (docs/spec/value-lifecycle.md, Ownership).
RuleResult tryEmitMethodOnFieldOfCallResult(const StatementTemporaryServices &s,
                                            const HirExprView &expr,
                                            const LocalMap &localsIn) {
  if (!(expr.kind() == HirExprKind::Call && expr.isMethodCall && !expr.isBinding &&
        !expr.isFieldAccess && !expr.args().empty() && expr.args().front().isFieldAccess &&
        !s.setupStage.fileScopeStack.empty() && s.setupStage.statementNesting > 0)) {
    return std::nullopt;
  }
  HirExprPtr base = HirExprPtr(expr.args().front());
  while (base->isFieldAccess && base->args().size() == 1) {
    base = HirExprPtr(base->args().front());
  }
  if (!(base->kind() == HirExprKind::Call && !base->isFieldAccess && !base->isBinding &&
        !s.ownedTemporaryStructPath(*base, localsIn).empty() &&
        s.isTemporaryStructCopySource(*base, localsIn))) {
    return std::nullopt;
  }
  HirBuiltExpr hiddenBinding = makeTemporaryReceiverBinding(*base, s.allocTempLocal());
  HirBuiltExpr methodExpr = expr.toExpr();
  HirBuiltExpr *rewrite = &methodExpr.mutableArgs().front();
  while (rewrite->isFieldAccess && rewrite->args().size() == 1 &&
         rewrite->args().front().isFieldAccess) {
    rewrite = &rewrite->mutableArgs().front();
  }
  replaceWithHiddenLocalName(
      rewrite->mutableArgs().front(), hiddenBinding.name(), base->namespacePrefix());
  LocalMap readLocals = localsIn;
  if (!emitStatementLifetimeBinding(s.setupStage, s.emitStatement, hiddenBinding, readLocals)) {
    return false;
  }
  markLowererMadeLocalName(rewrite->mutableArgs().front(), readLocals);
  return s.emitExpr(methodExpr, readLocals);
}

} // namespace

std::optional<bool> tryEmitStatementTemporaryRead(const StatementTemporaryServices &services,
                                                  const HirExprView &expr,
                                                  const LocalMap &localsIn) {
  if (const RuleResult result = tryHoistReturnedArrayArguments(services, expr, localsIn);
      result.has_value()) {
    return result;
  }
  if (const RuleResult result = tryEmitFreshVectorRead(services, expr, localsIn);
      result.has_value()) {
    return result;
  }
  if (const RuleResult result = tryEmitReadOfCallResult(services, expr, localsIn);
      result.has_value()) {
    return result;
  }
  return tryEmitMethodOnFieldOfCallResult(services, expr, localsIn);
}

} // namespace primec::ir_lowerer
