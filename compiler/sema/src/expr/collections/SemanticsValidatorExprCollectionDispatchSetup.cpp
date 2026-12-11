#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {

namespace {

bool isStdNamespacedCanonicalKeyValueAccessPath(const std::string &path) {
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return false;
  }
  std::string helperName;
  return resolvePublishedCollectionHelperResolvedPath(path, metadata->id, helperName) &&
         isCanonicalKeyValueAccessOrTryAtHelperName(helperName);
}

} // namespace

bool TypeCheckerExprs::prepareExprCollectionDispatchSetup(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const BuiltinCollectionDispatchResolvers &dispatchResolvers,
    const BuiltinCollectionDispatchResolverAdapters &dispatchResolverAdapters,
    std::string &resolved,
    ExprCollectionDispatchSetup &setupOut) {
  setupOut = {};
  auto failCollectionDispatchDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };

  std::string accessHelperName;
  std::string namespacedCollection;
  const bool isNamespacedCollectionHelperCall =
      getNamespacedCollectionHelperName(expr, namespacedCollection, setupOut.namespacedHelper);
  setupOut.isNamespacedVectorHelperCall =
      isNamespacedCollectionHelperCall && namespacedCollection == "vector";
  setupOut.isNamespacedMapHelperCall =
      isNamespacedCollectionHelperCall && namespacedCollection == "map";
  const std::string directRemovedKeyValueCompatibilityPath =
      !expr.isMethodCall ? nameResolver_.directKeyValueHelperCompatibilityPath(
                               expr, params, locals, dispatchResolverAdapters)
                         : std::string();

  auto resolveKeyValueTarget = [&](const Expr &target) -> bool {
    std::string keyType;
    std::string valueType;
    if (dispatchResolvers.resolveMapTarget(target, keyType, valueType) ||
        dispatchResolvers.resolveKeyValueTarget(target, keyType, valueType)) {
      return true;
    }
    if (target.kind() != Expr::Kind::Call) {
      return false;
    }
    auto defIt = state_.defMap.find(nameResolver_.resolveCalleePath(target));
    if ((defIt == state_.defMap.end() || defIt->second == nullptr) && !target.name().empty() &&
        target.name().find('/') == std::string::npos) {
      defIt = state_.defMap.find("/" + target.name());
    }
    if (defIt == state_.defMap.end() || defIt->second == nullptr) {
      return false;
    }
    BindingInfo inferredReturn;
    if (inference_.inferDefinitionReturnBinding(*defIt->second, inferredReturn)) {
      const std::string inferredTypeText =
          inferredReturn.typeTemplateArg.empty()
              ? inferredReturn.typeName
              : inferredReturn.typeName + "<" + inferredReturn.typeTemplateArg + ">";
      if (returnsKeyValueCollectionType(inferredTypeText)) {
        return true;
      }
    }
    for (const auto &transform : defIt->second->transforms) {
      if (transform.name == "return" && transform.templateArgs.size() == 1 &&
          returnsKeyValueCollectionType(transform.templateArgs.front())) {
        return true;
      }
    }
    return false;
  };
  auto hasVisibleCanonicalVectorHelperPath = [&](const std::string &path) {
    const bool isStdlibVectorWrapperDefinition =
        state_.currentValidationState.context.definitionPath.rfind("/std/collections/", 0) == 0 ||
        state_.currentValidationState.context.definitionPath.rfind("/std/image/", 0) == 0 ||
        state_.currentValidationState.context.definitionPath.rfind("/std/ui/", 0) == 0;
    if (nameResolver_.hasImportedDefinitionPath(path)) {
      return true;
    }
    if (state_.defMap.count(path) == 0) {
      return false;
    }
    auto paramsIt = state_.paramsByDef.find(path);
    if (paramsIt != state_.paramsByDef.end() && !paramsIt->second.empty()) {
      std::string experimentalElemType;
      if (nameResolver_.extractCollectionVectorElementType(paramsIt->second.front().binding,
                                                           experimentalElemType)) {
        return isStdlibVectorWrapperDefinition;
      }
    }
    return true;
  };
  const bool callsStdNamespacedVectorCapacityHelper = isStdNamespacedVectorCompatibilityDirectCall(
      expr.isMethodCall, nameResolver_.resolveCalleePath(expr), "capacity");
  const bool callsInvisibleStdNamespacedVectorCapacityHelper =
      isInvisibleStdNamespacedVectorCompatibilityDirectCall(
          expr.isMethodCall,
          nameResolver_.resolveCalleePath(expr),
          "capacity",
          hasVisibleCanonicalVectorHelperPath(
              canonicalVectorCompatibilityHelperPathOrFallback("capacity")));

  setupOut.isNamespacedVectorCapacityCall =
      !expr.isMethodCall && !callsStdNamespacedVectorCapacityHelper &&
      setupOut.isNamespacedVectorHelperCall && setupOut.namespacedHelper == "capacity" &&
      nameResolver_.isUnqualifiedCollectionBuiltinName(expr, "capacity") &&
      expr.args().size() == 1 && !nameResolver_.hasDefinitionPath(resolved);
  const bool hasBuiltinAccessSpelling =
      !expr.isMethodCall && getBuiltinArrayAccessName(expr, accessHelperName);
  setupOut.isStdNamespacedVectorAccessCall =
      hasBuiltinAccessSpelling && !expr.isMethodCall &&
      isStdNamespacedVectorCompatibilityHelperPath(nameResolver_.resolveCalleePath(expr), "at");
  const bool isStdlibVectorAccessWrapperDefinition =
      state_.currentValidationState.context.definitionPath.rfind("/std/collections/", 0) == 0 ||
      state_.currentValidationState.context.definitionPath.rfind("/std/image/", 0) == 0 ||
      state_.currentValidationState.context.definitionPath.rfind("/std/ui/", 0) == 0;
  setupOut.hasStdNamespacedVectorAccessDefinition =
      setupOut.isStdNamespacedVectorAccessCall &&
      (nameResolver_.hasImportedDefinitionPath(nameResolver_.resolveCalleePath(expr)) ||
       nameResolver_.hasDeclaredDefinitionPath(nameResolver_.resolveCalleePath(expr)) ||
       isStdlibVectorAccessWrapperDefinition);
  setupOut.isStdNamespacedMapAccessCall =
      !expr.isMethodCall &&
      isStdNamespacedCanonicalKeyValueAccessPath(nameResolver_.resolveCalleePath(expr));
  setupOut.hasStdNamespacedKeyValueAccessDefinition =
      setupOut.isStdNamespacedMapAccessCall &&
      (nameResolver_.hasImportedDefinitionPath(nameResolver_.resolveCalleePath(expr)) ||
       nameResolver_.hasDeclaredDefinitionPath(nameResolver_.resolveCalleePath(expr)));
  setupOut.shouldAllowStdAccessCompatibilityFallback = false;
  if (setupOut.isStdNamespacedVectorAccessCall && expr.args().size() == 2) {
    size_t receiverIndex = 0;
    if (hasNamedArguments(expr.argNames())) {
      for (size_t i = 0; i < expr.args().size(); ++i) {
        if (i < expr.argNames().size() && expr.argNames()[i].has_value() &&
            *expr.argNames()[i] == "values") {
          receiverIndex = i;
          break;
        }
      }
    }
    if (receiverIndex < expr.args().size()) {
      const Expr &receiverExpr = expr.args()[receiverIndex];
      std::string elemType;
      const bool isNonVectorCompatibilityReceiver =
          (dispatchResolvers.resolveArgsPackAccessTarget != nullptr &&
           dispatchResolvers.resolveArgsPackAccessTarget(receiverExpr, elemType)) ||
          (dispatchResolvers.resolveArrayTarget != nullptr &&
           dispatchResolvers.resolveArrayTarget(receiverExpr, elemType)) ||
          (dispatchResolvers.resolveStringTarget != nullptr &&
           dispatchResolvers.resolveStringTarget(receiverExpr));
      if (isNonVectorCompatibilityReceiver) {
        std::string ignoredElemType;
        const bool isDirectVectorReceiver =
            (dispatchResolvers.resolveVectorTarget != nullptr &&
             dispatchResolvers.resolveVectorTarget(receiverExpr, ignoredElemType)) ||
            (dispatchResolvers.resolveCollectionVectorValueTarget != nullptr &&
             dispatchResolvers.resolveCollectionVectorValueTarget(receiverExpr, ignoredElemType));
        setupOut.shouldAllowStdAccessCompatibilityFallback =
            !isDirectVectorReceiver;
      }
    }
  }
  setupOut.isDirectStdNamespacedVectorCountWrapperKeyValueTarget =
      isStdNamespacedVectorCompatibilityDirectCall(
          expr.isMethodCall, nameResolver_.resolveCalleePath(expr), "count") &&
      expr.args().size() == 1 && expr.args().front().kind() == Expr::Kind::Call &&
      resolveKeyValueTarget(expr.args().front());
  const bool probesNamedStdNamespacedVectorUserReceiver =
      !expr.isMethodCall && hasNamedArguments(expr.argNames()) && expr.args().size() == 1 &&
      setupOut.isNamespacedVectorHelperCall &&
      (setupOut.namespacedHelper == "count" || setupOut.namespacedHelper == "capacity");

  if (!probesNamedStdNamespacedVectorUserReceiver) {
    if (const std::string stdNamespacedVectorCountDiagnosticMessage =
            classifyStdNamespacedVectorCountDiagnosticMessage(
                isInvisibleStdNamespacedVectorCompatibilityDirectCall(
                    expr.isMethodCall,
                    nameResolver_.resolveCalleePath(expr),
                    "count",
                    hasVisibleCanonicalVectorHelperPath(
                        canonicalVectorCompatibilityHelperPathOrFallback("count"))),
                false,
                false,
                false,
                false);
        !stdNamespacedVectorCountDiagnosticMessage.empty()) {
      return failCollectionDispatchDiagnostic(
          stdNamespacedVectorCountDiagnosticMessage);
    }
  }
  if (callsInvisibleStdNamespacedVectorCapacityHelper &&
      !probesNamedStdNamespacedVectorUserReceiver) {
    return failCollectionDispatchDiagnostic(
        vectorCompatibilityUnknownCallTargetDiagnostic("capacity"));
  }
  if (!expr.isMethodCall && expr.args().size() > 1 && !hasNamedArguments(expr.argNames()) &&
      (isSimpleCallName(expr, "at") || isSimpleCallName(expr, collection_helpers::kAtRef) ||
       isSimpleCallName(expr, "at_unsafe") ||
       isSimpleCallName(expr, collection_helpers::kAtUnsafeRef)) &&
      isCanonicalKeyValueAccessOrTryAtHelperName(expr.name()) &&
      state_.defMap.find("/" + expr.name()) == state_.defMap.end()) {
    std::string shadowedReceiverPath;
    if (nameResolver_.resolveDirectCallTemporaryAccessReceiverPath(
            expr.args().front(), expr.name(), shadowedReceiverPath) ||
        nameResolver_.resolveLeadingNonCollectionAccessReceiverPath(params,
                                                                    locals,
                                                                    expr.args().front(),
                                                                    expr.name(),
                                                                    dispatchResolvers,
                                                                    shadowedReceiverPath)) {
      return failCollectionDispatchDiagnostic("unknown method: " +
                                              shadowedReceiverPath);
    }
  }

  return true;
}

} // namespace primec::semantics
