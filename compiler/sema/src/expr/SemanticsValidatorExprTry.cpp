#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {

bool TypeCheckerExprs::validateExprTryBuiltin(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const ExprTryBuiltinContext &context,
    bool &handledOut) {
  auto failTryDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  handledOut = false;

  if (expr.isMethodCall || !isSimpleCallName(expr, "try")) {
    return true;
  }

  handledOut = true;
  if (hasNamedArguments(expr.argNames())) {
    return failTryDiagnostic("named arguments not supported for builtin calls");
  }
  if (!expr.templateArgs().empty()) {
    return failTryDiagnostic("try does not accept template arguments");
  }
  if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return failTryDiagnostic("try does not accept block arguments");
  }
  if (expr.args().size() != 1) {
    return failTryDiagnostic("try requires exactly one argument");
  }
  if (expr.args().front().kind() == Expr::Kind::Call) {
    const Expr &tryTargetExpr = expr.args().front();
    const std::string removedKeyValueCompatibilityPath =
        context.getDirectKeyValueHelperCompatibilityPath != nullptr
            ? context.getDirectKeyValueHelperCompatibilityPath(tryTargetExpr)
            : std::string{};
    if (!removedKeyValueCompatibilityPath.empty()) {
      return failTryDiagnostic("unknown call target: " + removedKeyValueCompatibilityPath);
    }
    const std::string tryTargetPath = nameResolver_.resolveCalleePath(tryTargetExpr);
    bool isBareKeyValueTryAtFallback = false;
    if (isSimpleCallName(tryTargetExpr, "tryAt") &&
        state_.defMap.find("/tryAt") == state_.defMap.end() && tryTargetExpr.args().size() == 2) {
      for (const auto &tryArg : tryTargetExpr.args()) {
        std::string inferredTypeText;
        if (inference_.inferQueryExprTypeText(tryArg, params, locals, inferredTypeText) &&
            returnsKeyValueCollectionType(inferredTypeText)) {
          isBareKeyValueTryAtFallback = true;
          break;
        }
      }
    }
    const bool allowCurrentKeyValueWrapperTryAt =
        nameResolver_.shouldBuiltinValidateCurrentMapWrapperHelper("tryAt") ||
        nameResolver_.shouldBuiltinValidateCurrentMapWrapperHelper("at") ||
        nameResolver_.shouldBuiltinValidateCurrentMapWrapperHelper(collection_helpers::kAtRef) ||
        nameResolver_.shouldBuiltinValidateCurrentMapWrapperHelper("at_unsafe") ||
        nameResolver_.shouldBuiltinValidateCurrentMapWrapperHelper(
            collection_helpers::kAtUnsafeRef);
    const std::string canonicalTryAtPath =
        metadataBackedCanonicalKeyValueHelperPath("tryAt");
    const std::string canonicalTryAtRefPath =
        metadataBackedCanonicalKeyValueHelperPath(collection_helpers::kTryAtRef);
    const bool isCanonicalTryAtTarget =
        tryTargetPath == canonicalTryAtPath || tryTargetPath == canonicalTryAtRefPath;
    const std::string canonicalTryAtDiagnosticPath =
        tryTargetPath == canonicalTryAtRefPath ? canonicalTryAtRefPath : canonicalTryAtPath;
    if ((isCanonicalTryAtTarget || isBareKeyValueTryAtFallback) &&
        !allowCurrentKeyValueWrapperTryAt &&
        !nameResolver_.hasImportedDefinitionPath(canonicalTryAtDiagnosticPath) &&
        !nameResolver_.hasDeclaredDefinitionPath(canonicalTryAtDiagnosticPath) &&
        !nameResolver_.hasImportedDefinitionPath("/tryAt") &&
        !nameResolver_.hasDeclaredDefinitionPath("/tryAt") &&
        !(context.isIndexedArgsPackKeyValueReceiverTarget != nullptr &&
          !tryTargetExpr.args().empty() &&
          context.isIndexedArgsPackKeyValueReceiverTarget(tryTargetExpr.args().front()))) {
      return failTryDiagnostic(
          "unknown call target: " + canonicalTryAtDiagnosticPath);
    }
  }

  ReturnKind enclosingReturnKind = ReturnKind::Unknown;
  if (!state_.currentValidationState.context.definitionPath.empty()) {
    auto enclosingReturnIt =
        state_.returnKinds.find(state_.currentValidationState.context.definitionPath);
    if (enclosingReturnIt != state_.returnKinds.end()) {
      enclosingReturnKind = enclosingReturnIt->second;
    }
  }

  const bool returnsResult = state_.currentValidationState.context.resultType.has_value() &&
                             state_.currentValidationState.context.resultType->isResult;
  if (!state_.currentValidationState.context.onError.has_value()) {
    return failTryDiagnostic("missing on_error for ? usage");
  }
  if (!returnsResult && enclosingReturnKind != ReturnKind::Int) {
    return failTryDiagnostic("try requires Result or int return type");
  }
  if (returnsResult &&
      !inference_.errorTypesMatch(state_.currentValidationState.context.resultType->errorType,
                                  state_.currentValidationState.context.onError->errorType,
                                  expr.namespacePrefix())) {
    return failTryDiagnostic("on_error error type mismatch");
  }
  if (!validateExpr(params, locals, expr.args().front())) {
    return false;
  }
  ResultTypeInfo argResult;
  if (!inference_.resolveResultTypeForExpr(expr.args().front(), params, locals, argResult) ||
      !argResult.isResult) {
    return failTryDiagnostic("try requires Result argument");
  }
  if (state_.currentValidationState.context.onError.has_value() &&
      !inference_.errorTypesMatch(argResult.errorType,
                                  state_.currentValidationState.context.onError->errorType,
                                  expr.namespacePrefix())) {
    return failTryDiagnostic("try error type mismatch");
  }

  return true;
}

} // namespace primec::semantics
