#include "typecheck/TypeCheckerInference.h"

#include "ownership/BorrowChecker.h"

#include <utility>

namespace primec::semantics {

TypeCheckerInference::TypeCheckerInference(SemanticValidatorState &state,
                                           SemanticDiagnostics &diagnostics,
                                           NameResolver &nameResolver,
                                           EffectChecker &effectChecker,
                                           BorrowChecker &borrowChecker,
                                           TypeCheckerInferenceHost host)
    : state_(state), diagnostics_(diagnostics), nameResolver_(nameResolver),
      effectChecker_(effectChecker), borrowChecker_(borrowChecker), host_(std::move(host)) {
}

void TypeCheckerInference::resetForBuild() {
  graphLocalAutoFacts_.clear();
  graphLocalAutoScopePathInterner_.clear();
  if (graphLocalAutoBenchmarkShadow_ != nullptr) {
    graphLocalAutoBenchmarkShadow_->clear();
  }
  inferExprReturnKindMemo_.clear();
  inferStructReturnMemo_.clear();
  structFieldReturnKindMemo_.clear();
  inferBindingTypeMemo_.clear();
}

void TypeCheckerInference::releaseTransientCaches() {
  inferExprReturnKindMemo_.clear();
  inferExprReturnKindMemo_.rehash(0);
  inferStructReturnMemo_.clear();
  inferStructReturnMemo_.rehash(0);
  structFieldReturnKindMemo_.clear();
  structFieldReturnKindMemo_.rehash(0);
  inferBindingTypeMemo_.clear();
  inferBindingTypeMemo_.rehash(0);
}

void TypeCheckerInference::resetPostMutationCaches() {
  releaseTransientCaches();
  returnBindingMemo_.clear();
  returnBindingMemo_.rehash(0);
  queryTextMemo_.clear();
  queryTextMemo_.rehash(0);
  structFieldBindingMemo_.clear();
  structFieldBindingMemo_.rehash(0);
  queryTypeInferenceExprStack_.clear();
  queryTypeInferenceDefinitionStack_.clear();
}

void TypeCheckerInference::resetDefinitionCaches() {
  releaseTransientCaches();
  queryTypeInferenceDefinitionStack_.clear();
  queryTypeInferenceDefinitionStack_.rehash(0);
  queryTypeInferenceExprStack_.clear();
  queryTypeInferenceExprStack_.rehash(0);
}

void TypeCheckerInference::setGraphLocalAutoBenchmarkShadow(
    std::unique_ptr<GraphLocalAutoBenchmarkShadow> shadow) {
  graphLocalAutoBenchmarkShadow_ = std::move(shadow);
}

void TypeCheckerInference::insertLocalBinding(std::unordered_map<std::string, BindingInfo> &locals,
                                              const std::string &name,
                                              BindingInfo info) {
  auto [it, inserted] = locals.emplace(name, std::move(info));
  if (!inserted) {
    return;
  }
  state_.bumpLocalBindingMemoRevision(&locals);
  if (state_.currentValidationState.borrowState.taskHandleRecordingSuppressionDepth == 0) {
    borrowChecker_.recordTaskHandleBinding(
        name, it->second, state_.currentValidationState.borrowState);
  }
  if (state_.activeLocalBindingScopes.empty()) {
    return;
  }
  for (auto scopeIt = state_.activeLocalBindingScopes.rbegin();
       scopeIt != state_.activeLocalBindingScopes.rend();
       ++scopeIt) {
    if (&((*scopeIt)->locals) != &locals) {
      continue;
    }
    (*scopeIt)->insertedNames.push_back(it->first);
    return;
  }
}

GraphLocalAutoKey TypeCheckerInference::graphLocalAutoBindingKey(std::string_view scopePath,
                                                                 int sourceLine,
                                                                 int sourceColumn) const {
  if (graphLocalAutoBenchmarkShadow_ != nullptr) {
    graphLocalAutoBenchmarkShadow_->noteLegacyKey(scopePath, sourceLine, sourceColumn);
  }
  const SymbolId scopePathId = graphLocalAutoScopePathInterner_.intern(scopePath);
  return GraphLocalAutoKey{scopePathId, sourceLine, sourceColumn};
}

std::pair<int, int> TypeCheckerInference::graphLocalAutoSourceLocation(const Expr &expr) {
  if (expr.sourceLine > 0 && expr.sourceColumn > 0) {
    return {expr.sourceLine, expr.sourceColumn};
  }
  if (!expr.args().empty() && expr.args().front().sourceLine > 0 &&
      expr.args().front().sourceColumn > 0) {
    return {expr.args().front().sourceLine, expr.args().front().sourceColumn};
  }
  return {expr.sourceLine, expr.sourceColumn};
}

bool TypeCheckerInference::lookupGraphLocalAutoBinding(const std::string &scopePath,
                                                       const Expr &bindingExpr,
                                                       BindingInfo &bindingOut) const {
  if (scopePath.empty()) {
    return false;
  }
  const auto [sourceLine, sourceColumn] = graphLocalAutoSourceLocation(bindingExpr);
  const auto it =
      graphLocalAutoFacts_.find(graphLocalAutoBindingKey(scopePath, sourceLine, sourceColumn));
  if (it == graphLocalAutoFacts_.end() || !it->second.hasBinding) {
    return false;
  }
  bindingOut = it->second.binding;
  return true;
}

bool TypeCheckerInference::lookupGraphLocalAutoBinding(const Expr &bindingExpr,
                                                       BindingInfo &bindingOut) const {
  return lookupGraphLocalAutoBinding(
      state_.currentValidationState.context.definitionPath, bindingExpr, bindingOut);
}

bool TypeCheckerInference::lookupGraphLocalAutoDirectCallFact(const std::string &scopePath,
                                                              const Expr &bindingExpr,
                                                              std::string &resolvedPathOut,
                                                              ReturnKind &returnKindOut) const {
  resolvedPathOut.clear();
  returnKindOut = ReturnKind::Unknown;
  if (scopePath.empty()) {
    return false;
  }
  const auto [sourceLine, sourceColumn] = graphLocalAutoSourceLocation(bindingExpr);
  const GraphLocalAutoKey bindingKey =
      graphLocalAutoBindingKey(scopePath, sourceLine, sourceColumn);
  const auto it = graphLocalAutoFacts_.find(bindingKey);
  if (it == graphLocalAutoFacts_.end()) {
    return false;
  }
  const GraphLocalAutoFacts &fact = it->second;
  bool found = false;
  if (!fact.directCallResolvedPath.empty()) {
    resolvedPathOut = fact.directCallResolvedPath;
    found = true;
  } else if (!fact.initializerResolvedPath.empty()) {
    resolvedPathOut = fact.initializerResolvedPath;
    found = true;
  }
  if (fact.hasDirectCallReturnKind) {
    returnKindOut = fact.directCallReturnKind;
    found = true;
  } else if (fact.hasInitializerBinding) {
    const ReturnKind initializerKind =
        returnKindForTypeName(normalizeBindingTypeName(fact.initializerBinding.typeName));
    if (initializerKind != ReturnKind::Unknown) {
      returnKindOut = initializerKind;
      found = true;
    }
  }
  return found;
}

bool TypeCheckerInference::lookupGraphLocalAutoDirectCallFact(const Expr &bindingExpr,
                                                              std::string &resolvedPathOut,
                                                              ReturnKind &returnKindOut) const {
  return lookupGraphLocalAutoDirectCallFact(state_.currentValidationState.context.definitionPath,
                                            bindingExpr,
                                            resolvedPathOut,
                                            returnKindOut);
}

bool TypeCheckerInference::lookupGraphLocalAutoMethodCallFact(const std::string &scopePath,
                                                              const Expr &bindingExpr,
                                                              std::string &resolvedPathOut,
                                                              ReturnKind &returnKindOut) const {
  resolvedPathOut.clear();
  returnKindOut = ReturnKind::Unknown;
  if (scopePath.empty()) {
    return false;
  }
  const auto [sourceLine, sourceColumn] = graphLocalAutoSourceLocation(bindingExpr);
  const GraphLocalAutoKey bindingKey =
      graphLocalAutoBindingKey(scopePath, sourceLine, sourceColumn);
  const auto it = graphLocalAutoFacts_.find(bindingKey);
  if (it == graphLocalAutoFacts_.end()) {
    return false;
  }
  const GraphLocalAutoFacts &fact = it->second;
  bool found = false;
  if (!fact.methodCallResolvedPath.empty()) {
    resolvedPathOut = fact.methodCallResolvedPath;
    found = true;
  } else if (!fact.initializerResolvedPath.empty()) {
    resolvedPathOut = fact.initializerResolvedPath;
    found = true;
  }
  if (fact.hasMethodCallReturnKind) {
    returnKindOut = fact.methodCallReturnKind;
    found = true;
  } else if (fact.hasInitializerBinding) {
    const ReturnKind initializerKind =
        returnKindForTypeName(normalizeBindingTypeName(fact.initializerBinding.typeName));
    if (initializerKind != ReturnKind::Unknown) {
      returnKindOut = initializerKind;
      found = true;
    }
  }
  return found;
}

bool TypeCheckerInference::lookupGraphLocalAutoMethodCallFact(const Expr &bindingExpr,
                                                              std::string &resolvedPathOut,
                                                              ReturnKind &returnKindOut) const {
  return lookupGraphLocalAutoMethodCallFact(state_.currentValidationState.context.definitionPath,
                                            bindingExpr,
                                            resolvedPathOut,
                                            returnKindOut);
}

} // namespace primec::semantics
