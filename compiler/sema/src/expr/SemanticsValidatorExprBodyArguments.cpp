#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"

#include <algorithm>
#include <string>
#include <vector>

namespace primec::semantics {

bool TypeCheckerExprs::validateExprBodyArguments(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    std::string &resolved,
    bool &resolvedMethod,
    const BuiltinCollectionDispatchResolverAdapters &builtinCollectionDispatchResolverAdapters,
    const std::vector<Expr> *enclosingStatements,
    size_t statementIndex) {
  auto failExprBodyArgumentDiagnostic = [&](const Expr &diagnosticExpr,
                                            std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(diagnosticExpr, std::move(message));
  };
  if (!(expr.hasBodyArguments || !expr.bodyArguments().empty()) ||
      nameResolver_.isBuiltinBlockCall(expr)) {
    return true;
  }

  std::string remappedRemovedKeyValueBodyArgumentTarget;
  const bool remappedRemovedKeyValueTarget =
      nameResolver_.resolveRemovedMapBodyArgumentTarget(expr,
                                                        resolved,
                                                        params,
                                                        locals,
                                                        builtinCollectionDispatchResolverAdapters,
                                                        remappedRemovedKeyValueBodyArgumentTarget);
  if (remappedRemovedKeyValueTarget) {
    resolved = remappedRemovedKeyValueBodyArgumentTarget;
    resolvedMethod = false;
  } else if (!resolvedMethod &&
             !nameResolver_.shouldPreserveRemovedCollectionHelperPath(resolved)) {
    resolved = nameResolver_.preferVectorStdlibHelperPath(resolved);
  }

  auto bindingTypeText = [](const BindingInfo &binding) {
    if (binding.typeTemplateArg.empty()) {
      return binding.typeName;
    }
    return binding.typeName + "<" + binding.typeTemplateArg + ">";
  };
  auto inferPointerLikeTargetTypeText = [&](const Expr &receiverExpr) -> std::string {
    if (receiverExpr.kind() == Expr::Kind::Name) {
      if (const BindingInfo *binding = findBinding(params, locals, receiverExpr.name());
          binding != nullptr &&
          (binding->typeName == "Pointer" || binding->typeName == "Reference") &&
          !binding->typeTemplateArg.empty()) {
        return binding->typeTemplateArg;
      }
      return "";
    }

    if (receiverExpr.kind() != Expr::Kind::Call) {
      return "";
    }

    std::string builtinName;
    if (getBuiltinPointerName(receiverExpr, builtinName) && builtinName == "location" &&
        receiverExpr.args().size() == 1) {
      const Expr &target = receiverExpr.args().front();
      if (target.kind() == Expr::Kind::Name) {
        if (const BindingInfo *binding = findBinding(params, locals, target.name())) {
          return bindingTypeText(*binding);
        }
      }
      const ReturnKind targetKind = inference_.inferExprReturnKind(target, params, locals);
      return typeNameForReturnKind(targetKind);
    }

    const std::string receiverPath = nameResolver_.resolveCalleePath(receiverExpr);
    auto defIt = state_.defMap.find(receiverPath);
    if (defIt == state_.defMap.end() || defIt->second == nullptr) {
      return "";
    }
    for (const auto &transform : defIt->second->transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      std::string base;
      std::string arg;
      if (!splitTemplateTypeName(transform.templateArgs.front(), base, arg)) {
        continue;
      }
      base = normalizeBindingTypeName(base);
      if ((base == "Pointer" || base == "Reference") && !arg.empty()) {
        return arg;
      }
    }
    return "";
  };
  if (expr.isMethodCall && !expr.args().empty()) {
    std::string namespacedCollection;
    std::string namespacedHelper;
    if (getNamespacedCollectionHelperName(expr, namespacedCollection, namespacedHelper) &&
        namespacedCollection == "vector" &&
        (namespacedHelper == "count" || namespacedHelper == "capacity")) {
      const std::string targetTypeText = inferPointerLikeTargetTypeText(expr.args().front());
      if (!targetTypeText.empty()) {
        resolved = "/" + normalizeBindingTypeName(targetTypeText) + "/" + namespacedHelper;
        resolvedMethod = false;
      }
    }
  }

  if (resolvedMethod || (!nameResolver_.hasDeclaredDefinitionPath(resolved) &&
                         !nameResolver_.hasImportedDefinitionPath(resolved))) {
    return failExprBodyArgumentDiagnostic(
        expr, "block arguments require a definition target: " + resolved);
  }

  std::unordered_map<std::string, BindingInfo> blockLocals = locals;
  const std::vector<Expr> *postMergeStatements = enclosingStatements;
  const size_t postMergeStartIndex = enclosingStatements == nullptr
                                         ? 0
                                         : std::min(statementIndex + 1, enclosingStatements->size());
  BorrowEndScope borrowScope(state_.currentValidationState.borrowState,
                             state_.currentValidationState.borrowState.endedReferenceBorrows);
  for (size_t bodyIndex = 0; bodyIndex < expr.bodyArguments().size(); ++bodyIndex) {
    const Expr &bodyExpr = expr.bodyArguments()[bodyIndex];
    BorrowContinuationScope continuationScope(state_.currentValidationState.borrowState, &bodyExpr);
    continuationScope.push(&expr.bodyArguments(), bodyIndex + 1);
    continuationScope.push(postMergeStatements, postMergeStartIndex);
    if (!host_.validateStatement(params,
                                 blockLocals,
                                 bodyExpr,
                                 ReturnKind::Unknown,
                                 false,
                                 true,
                                 nullptr,
                                 expr.namespacePrefix(),
                                 &expr.bodyArguments(),
                                 bodyIndex,
                                 false)) {
      return false;
    }
    borrowChecker_.expireReferenceBorrowsForRanges(
        params,
        blockLocals,
        state_.currentValidationState.borrowState.tailLivenessRanges,
        state_.currentValidationState.borrowState);
  }
  return true;
}

} // namespace primec::semantics
