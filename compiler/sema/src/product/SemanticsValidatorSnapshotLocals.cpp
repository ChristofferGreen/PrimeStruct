#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CompileContext.h"
#include "typecheck/TypeChecker.h"
#include "typecheck/NameResolver.h"
#include "product/SemanticsValidatorPublicationFactTraits.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/BuiltinGenericTypes.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string_view>

namespace primec::semantics {

void TypeChecker::forEachLocalAwareSnapshotCall(
    const std::function<void(const Definition &,
                             const std::vector<ParameterInfo> &,
                             const Expr &,
                             const std::unordered_map<std::string, BindingInfo> &)> &visitor) {
  using ActiveLocalBindings = std::unordered_map<std::string, BindingInfo>;

  auto withPreservedError = [&](const std::function<bool()> &fn) {
    return diagnostics_.runWithPreservedDiagnostic(fn);
  };

  auto inferBindingForLocals = [&](const Definition &def,
                                   const std::vector<ParameterInfo> &defParams,
                                   const ActiveLocalBindings &activeLocals,
                                   const Expr &bindingExpr,
                                   BindingInfo &bindingOut) {
    const std::string namespacePrefix =
        bindingExpr.namespacePrefix().empty() ? def.namespacePrefix : bindingExpr.namespacePrefix();
    std::optional<std::string> restrictType;
    if (!withPreservedError([&]() {
          return parseBindingInfo(bindingExpr,
                                  namespacePrefix,
                                  state_.structNames,
                                  nameResolver_.importAliases(),
                                  bindingOut,
                                  restrictType,
                                  diagnostics_.error(),
                                  &state_.sumNames,
                                  nullptr,
                                  /*allowCapabilityArg=*/true);
        })) {
      return false;
    }
    const bool hasExplicitType = hasExplicitBindingTypeTransform(bindingExpr);
    const bool explicitAutoType =
        hasExplicitType && normalizeBindingTypeName(bindingOut.typeName) == "auto";
    if (bindingExpr.args().size() == 1 && (!hasExplicitType || explicitAutoType)) {
      BindingInfo inferred = bindingOut;
      if (withPreservedError([&]() {
            return inference_.inferBindingTypeFromInitializer(
                bindingExpr.args().front(), defParams, activeLocals, inferred, &bindingExpr);
          })) {
        bindingOut = std::move(inferred);
      }
    }
    if (!restrictType.has_value()) {
      return true;
    }
    const bool hasTemplate = !bindingOut.typeTemplateArg.empty();
    return restrictMatchesBinding(*restrictType,
                                  bindingOut.typeName,
                                  bindingOut.typeTemplateArg,
                                  hasTemplate,
                                  namespacePrefix);
  };

  std::function<void(const Definition &,
                     const std::vector<ParameterInfo> &,
                     const Expr &,
                     ActiveLocalBindings &,
                     LocalBindingScope &)>
      visitExpr;
  std::function<void(const Definition &,
                     const std::vector<ParameterInfo> &,
                     const std::vector<Expr> &,
                     ActiveLocalBindings &,
                     LocalBindingScope &)>
      visitExprSequence;

  visitExprSequence = [&](const Definition &def,
                          const std::vector<ParameterInfo> &defParams,
                          const std::vector<Expr> &exprs,
                          ActiveLocalBindings &activeLocals,
                          LocalBindingScope &scope) {
    for (const auto &expr : exprs) {
      visitExpr(def, defParams, expr, activeLocals, scope);
    }
  };

  visitExpr = [&](const Definition &def,
                  const std::vector<ParameterInfo> &defParams,
                  const Expr &expr,
                  ActiveLocalBindings &activeLocals,
                  LocalBindingScope &scope) {
    (void)scope;
    if (expr.isBinding) {
      for (const auto &arg : expr.args()) {
        LocalBindingScope argScope(state_, activeLocals);
        visitExpr(def, defParams, arg, activeLocals, argScope);
      }
      if (!expr.bodyArguments().empty()) {
        LocalBindingScope bodyScope(state_, activeLocals);
        visitExprSequence(def, defParams, expr.bodyArguments(), activeLocals, bodyScope);
      }

      BindingInfo binding;
      if (inferBindingForLocals(def, defParams, activeLocals, expr, binding)) {
        inference_.insertLocalBinding(activeLocals, expr.name(), std::move(binding));
      }
      return;
    }

    if (expr.kind() == Expr::Kind::Call) {
      visitor(def, defParams, expr, activeLocals);
    }

    for (const auto &arg : expr.args()) {
      LocalBindingScope argScope(state_, activeLocals);
      visitExpr(def, defParams, arg, activeLocals, argScope);
    }
    if (isPickCall(expr) && !expr.bodyArguments().empty()) {
      // Each arm sees its own payload binding, as the arm's validation does.
      std::vector<std::pair<std::string, BindingInfo>> payloadBindings;
      withPreservedError([&]() {
        payloadBindings = exprs_.pickArmPayloadBindings(
            expr,
            defParams,
            activeLocals,
            expr.namespacePrefix().empty() ? def.namespacePrefix : expr.namespacePrefix());
        return true;
      });
      for (size_t armIndex = 0; armIndex < expr.bodyArguments().size(); ++armIndex) {
        LocalBindingScope armScope(state_, activeLocals);
        if (armIndex < payloadBindings.size() && !payloadBindings[armIndex].first.empty()) {
          inference_.insertLocalBinding(activeLocals,
                                        payloadBindings[armIndex].first,
                                        std::move(payloadBindings[armIndex].second));
        }
        visitExpr(def, defParams, expr.bodyArguments()[armIndex], activeLocals, armScope);
      }
      return;
    }
    if (!expr.bodyArguments().empty()) {
      LocalBindingScope bodyScope(state_, activeLocals);
      visitExprSequence(def, defParams, expr.bodyArguments(), activeLocals, bodyScope);
    }
  };

  auto resetSnapshotInferenceCaches = [&]() {
    nameResolver_.resetCallTargetResolutionScratch();
    inference_.resetDefinitionCaches();
    state_.localBindingMemoRevisionByIdentity.clear();
    state_.localBindingMemoRevisionByIdentity.rehash(0);
  };

  const auto *onlyDefs = CompileContext::current().onlyValidateDefinitions;
  for (const auto &def : state_.program.definitions) {
    if (onlyDefs != nullptr && onlyDefs->count(def.fullPath) == 0) {
      continue;
    }
    SemanticDiagnostics::DefinitionContextScope definitionScope(diagnostics_, def);
    ValidationStateScope validationContextScope(state_.currentValidationState,
                                                inference_.buildDefinitionValidationState(def));
    const auto paramsIt = state_.paramsByDef.find(def.fullPath);
    if (paramsIt == state_.paramsByDef.end()) {
      resetSnapshotInferenceCaches();
      continue;
    }
    const auto &defParams = paramsIt->second;

    for (const auto &param : def.parameters) {
      for (const auto &arg : param.args()) {
        ActiveLocalBindings paramLocals;
        LocalBindingScope paramScope(state_, paramLocals);
        visitExpr(def, defParams, arg, paramLocals, paramScope);
      }
      if (!param.bodyArguments().empty()) {
        ActiveLocalBindings paramLocals;
        LocalBindingScope paramScope(state_, paramLocals);
        visitExprSequence(def, defParams, param.bodyArguments(), paramLocals, paramScope);
      }
    }

    ActiveLocalBindings definitionLocals;
    LocalBindingScope definitionScopeLocals(state_, definitionLocals);
    visitExprSequence(def, defParams, def.statements, definitionLocals, definitionScopeLocals);
    if (def.returnExpr.has_value()) {
      LocalBindingScope returnScope(state_, definitionLocals);
      visitExpr(def, defParams, *def.returnExpr, definitionLocals, returnScope);
    }
    resetSnapshotInferenceCaches();
  }
}

void TypeChecker::forEachInferredQuerySnapshot(
    const std::function<void(const Definition &, const Expr &, QuerySnapshotData &&)> &visitor) {
  forEachLocalAwareSnapshotCall(
      [&](const Definition &def,
          const std::vector<ParameterInfo> &defParams,
          const Expr &expr,
          const std::unordered_map<std::string, BindingInfo> &activeLocals) {
        QuerySnapshotData queryData;
        if (!inference_.inferQuerySnapshotData(defParams, activeLocals, expr, queryData)) {
          return;
        }
        visitor(def, expr, std::move(queryData));
      });
}

void TypeChecker::ensureQuerySnapshotFactCaches() {
  if (queryFactSnapshotCacheValid_) {
    return;
  }

  queryFactSnapshotCache_.clear();

  forEachInferredQuerySnapshot(
      [&](const Definition &def, const Expr &expr, QuerySnapshotData &&queryData) {
        if (queryData.resolvedPath.empty()) {
          return;
        }
        QueryFactSnapshotEntry factEntry{
            def.fullPath,
            expr.name(),
            queryData.resolvedPath,
            expr.sourceLine,
            expr.sourceColumn,
            queryData.typeText,
            queryData.binding,
            queryData.receiverBinding,
            queryData.resultInfo.isResult,
            queryData.resultInfo.isResult && queryData.resultInfo.hasValue,
            queryData.resultInfo.valueType,
            queryData.resultInfo.errorType,
            expr.semanticNodeId,
        };
        queryFactSnapshotCache_.push_back(std::move(factEntry));
      });

  auto hasQueryFactSnapshot = [&](const QueryFactSnapshotEntry &candidate) {
    return std::any_of(queryFactSnapshotCache_.begin(),
                       queryFactSnapshotCache_.end(),
                       [&](const QueryFactSnapshotEntry &entry) {
                         return entry.scopePath == candidate.scopePath &&
                                entry.callName == candidate.callName &&
                                entry.sourceLine == candidate.sourceLine &&
                                entry.sourceColumn == candidate.sourceColumn &&
                                entry.resolvedPath == candidate.resolvedPath &&
                                entry.semanticNodeId == candidate.semanticNodeId;
                       });
  };
  auto appendQueryFactSnapshotIfMissing = [&](QueryFactSnapshotEntry factEntry) {
    if (!hasQueryFactSnapshot(factEntry)) {
      queryFactSnapshotCache_.push_back(std::move(factEntry));
    }
  };

  forEachLocalAwareSnapshotCall(
      [&](const Definition &def,
          const std::vector<ParameterInfo> &defParams,
          const Expr &expr,
          const std::unordered_map<std::string, BindingInfo> &activeLocals) {
        if (!isSimpleCallName(expr, "pick") || expr.args().size() != 1 ||
            (!expr.hasBodyArguments && expr.bodyArguments().empty())) {
          return;
        }
        const Expr &target = expr.args().front();
        if (target.kind() != Expr::Kind::Call) {
          return;
        }
        QuerySnapshotData queryData;
        if (!inference_.inferQuerySnapshotData(defParams, activeLocals, target, queryData)) {
          return;
        }
        if (queryData.resolvedPath.empty()) {
          return;
        }
        appendQueryFactSnapshotIfMissing(QueryFactSnapshotEntry{
            def.fullPath,
            target.name(),
            queryData.resolvedPath,
            target.sourceLine,
            target.sourceColumn,
            queryData.typeText,
            queryData.binding,
            queryData.receiverBinding,
            queryData.resultInfo.isResult,
            queryData.resultInfo.isResult && queryData.resultInfo.hasValue,
            queryData.resultInfo.valueType,
            queryData.resultInfo.errorType,
            target.semanticNodeId,
        });
      });

  snapshot_detail::sortSnapshotEntries<snapshot_detail::QueryFactTraits>(queryFactSnapshotCache_);
  queryFactSnapshotCacheValid_ = true;
}

void TypeChecker::ensureCallAndTrySnapshotFactCaches(bool includeTryValues,
                                                     bool includeCallBindings) {
  const bool buildTryValues = includeTryValues && !tryValueSnapshotCacheValid_;
  const bool buildCallBindings = includeCallBindings && !callBindingSnapshotCacheValid_;
  if (!buildTryValues && !buildCallBindings) {
    return;
  }

  if (buildCallBindings) {
    callBindingSnapshotCache_.clear();
  }
  if (buildTryValues) {
    tryValueSnapshotCache_.clear();
  }

  forEachLocalAwareSnapshotCall(
      [&](const Definition &def,
          const std::vector<ParameterInfo> &defParams,
          const Expr &expr,
          const std::unordered_map<std::string, BindingInfo> &activeLocals) {
        if (buildCallBindings) {
          CallSnapshotData callData;
          if (inference_.inferCallSnapshotData(defParams, activeLocals, expr, callData) &&
              !callData.resolvedPath.empty() && !callData.binding.typeName.empty()) {
            callBindingSnapshotCache_.push_back(CallBindingSnapshotEntry{
                def.fullPath,
                expr.name(),
                std::move(callData.resolvedPath),
                expr.sourceLine,
                expr.sourceColumn,
                std::move(callData.binding),
            });
          }
        }

        if (buildTryValues) {
          LocalAutoTrySnapshotData tryData;
          if (!inference_.inferTrySnapshotData(def, defParams, activeLocals, expr, tryData)) {
            return;
          }
          tryValueSnapshotCache_.push_back(TryValueSnapshotEntry{
              def.fullPath,
              std::move(tryData.operandResolvedPath),
              expr.sourceLine,
              expr.sourceColumn,
              std::move(tryData.operandBinding),
              std::move(tryData.operandReceiverBinding),
              std::move(tryData.operandQueryTypeText),
              std::move(tryData.valueType),
              std::move(tryData.errorType),
              tryData.contextReturnKind,
              std::move(tryData.onErrorHandlerPath),
              std::move(tryData.onErrorErrorType),
              tryData.onErrorBoundArgCount,
              expr.semanticNodeId,
          });
        }
      });

  if (buildCallBindings) {
    snapshot_detail::sortSnapshotEntries<snapshot_detail::CallBindingFactTraits>(
        callBindingSnapshotCache_);
    callBindingSnapshotCacheValid_ = true;
  }

  if (buildTryValues) {
    snapshot_detail::sortSnapshotEntries<snapshot_detail::TryFactTraits>(tryValueSnapshotCache_);
    tryValueSnapshotCacheValid_ = true;
  }
}

} // namespace primec::semantics
