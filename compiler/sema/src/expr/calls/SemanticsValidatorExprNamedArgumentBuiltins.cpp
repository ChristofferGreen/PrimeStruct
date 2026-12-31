#include "primec/support/GpuMathOps.h"
#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <string>
#include <string_view>
#include <vector>

namespace primec::semantics {
namespace {

bool isCanonicalKeyValueAccessHelperResolvedPath(std::string_view resolvedPath) {
  const auto *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return false;
  }
  const auto *resolvedMetadata = findStdlibSurfaceMetadataByResolvedPath(resolvedPath);
  if (resolvedMetadata == nullptr || resolvedMetadata->id != metadata->id) {
    return false;
  }
  const std::string_view helperName = resolveStdlibSurfaceMemberName(*metadata, resolvedPath);
  return helperName == "at" || helperName == "at_unsafe";
}

} // namespace

bool TypeCheckerExprs::validateExprNamedArguments(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const std::string &resolved,
    bool resolvedMethod,
    const ExprNamedArgumentBuiltinContext &context) {
  auto failNamedArgumentDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  if (hasNamedArguments(expr.argNames())) {
    auto resolveVectorMutatorName = [&](const std::string &name, std::string &helperOut) -> bool {
      std::string normalized = name;
      if (!normalized.empty() && normalized.front() == '/') {
        normalized.erase(normalized.begin());
      }
      if (normalized.rfind("array/", 0) == 0) {
        const std::string helperName = normalized.substr(std::string("array/").size());
        const std::string canonicalPath = canonicalVectorCompatibilityHelperPath(helperName);
        if (!canonicalPath.empty() && (nameResolver_.hasDefinitionPath(canonicalPath) ||
                                       nameResolver_.hasImportedDefinitionPath(canonicalPath))) {
          return false;
        }
        normalized = helperName;
      } else {
        std::string helperName;
        if (resolveCanonicalVectorHelperNameFromResolvedPath("/" + normalized, helperName)) {
          normalized = helperName;
        }
      }
      if (normalized == "push" || normalized == "pop" || normalized == "reserve" ||
          normalized == "clear" || normalized == "remove_at" || normalized == "remove_swap") {
        helperOut = normalized;
        return true;
      }
      return false;
    };

    std::string vectorHelperName;
    if (resolveVectorMutatorName(expr.name(), vectorHelperName) &&
        (resolvedMethod || !context.hasVectorHelperCallResolution) &&
        !nameResolver_.hasDeclaredDefinitionPath(resolved) &&
        !nameResolver_.hasImportedDefinitionPath(resolved)) {
      return failNamedArgumentDiagnostic(vectorHelperName + " is only supported as a statement");
    }
  }

  if (!validateNamedArguments(expr.args(), expr.argNames(), resolved, diagnostics_.error())) {
    return false;
  }
  std::string resolvedWithoutSpecialization = resolved;
  if (const size_t suffix = resolvedWithoutSpecialization.find("__"); suffix != std::string::npos) {
    resolvedWithoutSpecialization.erase(suffix);
  }
  const std::string resolvedSoaGetCanonical =
      canonicalizeLegacySoaGetHelperPath(resolvedWithoutSpecialization);
  const std::string resolvedSoaRefCanonical =
      canonicalizeLegacySoaRefHelperPath(resolvedWithoutSpecialization);
  const std::string resolvedSoaToAosCanonical =
      canonicalizeLegacySoaToAosHelperPath(resolvedWithoutSpecialization);
  const bool resolvedIsSoaAccess =
      isLegacyOrCanonicalSoaHelperPath(resolvedSoaGetCanonical, "get") ||
      isLegacyOrCanonicalSoaHelperPath(resolvedSoaGetCanonical, collection_helpers::kGetRef) ||
      isCanonicalSoaRefLikeHelperPath(resolvedSoaRefCanonical) ||
      isExperimentalSoaGetLikeHelperPath(resolvedWithoutSpecialization) ||
      isExperimentalSoaRefLikeHelperPath(resolvedWithoutSpecialization);
  const bool resolvedIsSoaConversion =
      resolvedWithoutSpecialization == "/to_soa" ||
      isLegacyOrCanonicalSoaHelperPath(resolvedSoaToAosCanonical, collection_helpers::kToAos) ||
      isLegacyOrCanonicalSoaHelperPath(resolvedSoaToAosCanonical, collection_helpers::kToAosRef) ||
      isExperimentalSoaVectorConversionFamilyPath(resolvedWithoutSpecialization);
  const bool shouldValidateDirectSoaSurface =
      ((isSimpleCallName(expr, "get") || isSimpleCallName(expr, collection_helpers::kGetRef) ||
        isSimpleCallName(expr, "ref") || isSimpleCallName(expr, collection_helpers::kRefRef)) &&
       resolvedIsSoaAccess) ||
      ((isSimpleCallName(expr, "to_soa") || isSimpleCallName(expr, collection_helpers::kToAos) ||
        isSimpleCallName(expr, collection_helpers::kToAosRef)) &&
       resolvedIsSoaConversion);
  if (state_.defMap.find(resolved) == state_.defMap.end() || resolvedMethod ||
      shouldValidateDirectSoaSurface) {
    return validateExprNamedArgumentBuiltins(
        params, locals, expr, resolved, resolvedMethod, context);
  }
  return true;
}

bool TypeCheckerExprs::validateExprNamedArgumentBuiltins(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const std::string &resolved,
    bool resolvedMethod,
    const ExprNamedArgumentBuiltinContext &context) {
  auto failNamedArgumentDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  const bool allowsNamedArgsPackBuiltinLabels =
      (context.isNamedArgsPackMethodAccessCall != nullptr &&
       context.isNamedArgsPackMethodAccessCall(expr)) ||
      (context.isNamedArgsPackWrappedFileBuiltinAccessCall != nullptr &&
       context.isNamedArgsPackWrappedFileBuiltinAccessCall(expr));
  if (hasNamedArguments(expr.argNames()) && resolvedMethod && !allowsNamedArgsPackBuiltinLabels) {
    std::string vectorHelperName;
    if (nameResolver_.getVectorMutatorHelperName(expr, vectorHelperName)) {
      return failNamedArgumentDiagnostic(vectorHelperName + " is only supported as a statement");
    }
    return failNamedArgumentDiagnostic("named arguments not supported for builtin calls");
  }
  if (!hasNamedArguments(expr.argNames()) || allowsNamedArgsPackBuiltinLabels) {
    return true;
  }

  std::string builtinName;
  std::string resolvedWithoutSpecialization = resolved;
  if (const size_t suffix = resolvedWithoutSpecialization.find("__"); suffix != std::string::npos) {
    resolvedWithoutSpecialization.erase(suffix);
  }
  const std::string resolvedSoaGetCanonical =
      canonicalizeLegacySoaGetHelperPath(resolvedWithoutSpecialization);
  const std::string resolvedSoaRefCanonical =
      canonicalizeLegacySoaRefHelperPath(resolvedWithoutSpecialization);
  const bool resolvedIsSoaAccess =
      isLegacyOrCanonicalSoaHelperPath(resolvedSoaGetCanonical, "get") ||
      isLegacyOrCanonicalSoaHelperPath(resolvedSoaGetCanonical, collection_helpers::kGetRef) ||
      isCanonicalSoaRefLikeHelperPath(resolvedSoaRefCanonical) ||
      isExperimentalSoaGetLikeHelperPath(resolvedWithoutSpecialization) ||
      isExperimentalSoaRefLikeHelperPath(resolvedWithoutSpecialization);
  auto isLegacyCollectionBuiltinCall = [&]() {
    std::string collectionName;
    if (!getBuiltinCollectionName(expr, collectionName)) {
      return false;
    }
    return state_.defMap.find(resolved) == state_.defMap.end();
  };
  auto isLegacyArrayAccessBuiltinCall = [&]() {
    std::string arrayAccessName;
    if (!getBuiltinArrayAccessName(expr, arrayAccessName)) {
      return false;
    }
    const std::string resolvedPath = nameResolver_.resolveCalleePath(expr);
    if (isStdNamespacedVectorCompatibilityHelperPath(resolvedPath, "at") ||
        isStdNamespacedVectorCompatibilityHelperPath(resolvedPath, "at_unsafe") ||
        isCanonicalKeyValueAccessHelperResolvedPath(resolvedPath)) {
      return false;
    }
    if (state_.defMap.find(resolved) == state_.defMap.end() && !expr.args().empty()) {
      for (const auto &receiverCandidate : expr.args()) {
        bool isBuiltinMethod = false;
        std::string methodResolved;
        if (nameResolver_.resolveMethodTarget(params,
                                              locals,
                                              expr.namespacePrefix(),
                                              receiverCandidate,
                                              expr.name(),
                                              methodResolved,
                                              isBuiltinMethod) &&
            !isBuiltinMethod && state_.defMap.find(methodResolved) != state_.defMap.end()) {
          return false;
        }
      }
    }
    return state_.defMap.find(resolved) == state_.defMap.end();
  };
  auto isLegacyCountLikeBuiltinCall = [&](const char *helperName) {
    if (!nameResolver_.isUnqualifiedCollectionBuiltinName(expr, helperName)) {
      return false;
    }
    const std::string resolvedPath = nameResolver_.resolveCalleePath(expr);
    if (isStdNamespacedVectorCompatibilityHelperPath(resolvedPath, "count")) {
      return false;
    }
    if (isStdNamespacedVectorCompatibilityHelperPath(resolvedPath, "capacity")) {
      return false;
    }
    if (std::string(helperName) == "count" &&
        context.isArrayNamespacedVectorCountCompatibilityCall != nullptr &&
        context.isArrayNamespacedVectorCountCompatibilityCall(expr)) {
      return false;
    }
    if (state_.defMap.find(resolved) == state_.defMap.end() && !expr.args().empty()) {
      for (const auto &receiverCandidate : expr.args()) {
        bool isBuiltinMethod = false;
        std::string methodResolved;
        if (nameResolver_.resolveMethodTarget(params,
                                              locals,
                                              expr.namespacePrefix(),
                                              receiverCandidate,
                                              helperName,
                                              methodResolved,
                                              isBuiltinMethod) &&
            !isBuiltinMethod && state_.defMap.find(methodResolved) != state_.defMap.end()) {
          return false;
        }
      }
    }
    return state_.defMap.find(resolved) == state_.defMap.end();
  };
  auto isLegacyCountBuiltinCall = [&]() { return isLegacyCountLikeBuiltinCall("count"); };
  auto isLegacyCountRefBuiltinCall = [&]() {
    return isLegacyCountLikeBuiltinCall(collection_helpers::kCountRef);
  };
  auto isLegacyCapacityBuiltinCall = [&]() { return isLegacyCountLikeBuiltinCall("capacity"); };
  auto isLegacySoaAccessBuiltinCall = [&]() {
    if (!(collection_helpers::isGetHelperName(expr.name()) ||
          collection_helpers::isRefHelperName(expr.name()))) {
      return false;
    }
    if (state_.defMap.find(resolved) == state_.defMap.end() && !expr.args().empty()) {
      auto tryResolveReceiverIndex = [&](size_t index) {
        if (index >= expr.args().size()) {
          return false;
        }
        const Expr &receiverCandidate = expr.args()[index];
        bool isBuiltinMethod = false;
        std::string methodResolved;
        return nameResolver_.resolveMethodTarget(params,
                                                 locals,
                                                 expr.namespacePrefix(),
                                                 receiverCandidate,
                                                 expr.name(),
                                                 methodResolved,
                                                 isBuiltinMethod) &&
               !isBuiltinMethod && state_.defMap.find(methodResolved) != state_.defMap.end();
      };
      const bool hasNamedArgs = hasNamedArguments(expr.argNames());
      if (hasNamedArgs) {
        bool hasValuesNamedReceiver = false;
        for (size_t i = 0; i < expr.args().size(); ++i) {
          if (i < expr.argNames().size() && expr.argNames()[i].has_value() &&
              *expr.argNames()[i] == "values") {
            hasValuesNamedReceiver = true;
            if (tryResolveReceiverIndex(i)) {
              return false;
            }
          }
        }
        if (!hasValuesNamedReceiver) {
          for (size_t i = 0; i < expr.args().size(); ++i) {
            if (tryResolveReceiverIndex(i)) {
              return false;
            }
          }
        }
      } else {
        for (size_t i = 0; i < expr.args().size(); ++i) {
          if (tryResolveReceiverIndex(i)) {
            return false;
          }
        }
      }
    }
    return ((collection_helpers::isGetHelperName(expr.name()) ||
             collection_helpers::isRefHelperName(expr.name())) &&
            resolvedIsSoaAccess) ||
           state_.defMap.find(resolved) == state_.defMap.end();
  };
  auto resolveLegacyVectorHelperName = [&](std::string &nameOut) -> bool {
    if (isSimpleCallName(expr, "push")) {
      nameOut = "push";
      return true;
    }
    if (isSimpleCallName(expr, "pop")) {
      nameOut = "pop";
      return true;
    }
    if (isSimpleCallName(expr, "reserve")) {
      nameOut = "reserve";
      return true;
    }
    if (isSimpleCallName(expr, "clear")) {
      nameOut = "clear";
      return true;
    }
    if (isSimpleCallName(expr, "remove_at")) {
      nameOut = "remove_at";
      return true;
    }
    if (isSimpleCallName(expr, "remove_swap")) {
      nameOut = "remove_swap";
      return true;
    }
    if (expr.name().empty()) {
      return false;
    }
    std::string normalized = expr.name();
    if (!normalized.empty() && normalized.front() == '/') {
      normalized.erase(normalized.begin());
    }
    if (normalized.rfind("array/", 0) == 0) {
      normalized = normalized.substr(std::string("array/").size());
    } else {
      std::string helperName;
      if (!resolveCanonicalVectorHelperNameFromResolvedPath("/" + normalized, helperName)) {
        return false;
      }
      normalized = helperName;
    }
    if (normalized == "push" || normalized == "pop" || normalized == "reserve" ||
        normalized == "clear" || normalized == "remove_at" || normalized == "remove_swap") {
      nameOut = normalized;
      return true;
    }
    return false;
  };
  auto isLegacyVectorHelperBuiltinCall = [&]() {
    std::string helperName;
    if (!resolveLegacyVectorHelperName(helperName)) {
      return false;
    }
    if (state_.defMap.find(resolved) == state_.defMap.end() && !expr.args().empty()) {
      for (const auto &receiverCandidate : expr.args()) {
        bool isBuiltinMethod = false;
        std::string methodResolved;
        if (nameResolver_.resolveMethodTarget(params,
                                              locals,
                                              expr.namespacePrefix(),
                                              receiverCandidate,
                                              expr.name(),
                                              methodResolved,
                                              isBuiltinMethod) &&
            !isBuiltinMethod && state_.defMap.find(methodResolved) != state_.defMap.end()) {
          return false;
        }
      }
    }
    return state_.defMap.find(resolved) == state_.defMap.end();
  };
  const bool isLegacyVectorHelperBuiltin = isLegacyVectorHelperBuiltinCall();
  std::string vectorHelperName;
  if (isLegacyVectorHelperBuiltin && resolveLegacyVectorHelperName(vectorHelperName)) {
    return failNamedArgumentDiagnostic(vectorHelperName + " is only supported as a statement");
  }

  bool isBuiltin = false;
  if (getBuiltinOperatorName(expr, builtinName) || getBuiltinComparisonName(expr, builtinName) ||
      getBuiltinMutationName(expr, builtinName) ||
      getBuiltinClampName(expr, builtinName, nameResolver_.allowMathBareName(expr.name())) ||
      getBuiltinMinMaxName(expr, builtinName, nameResolver_.allowMathBareName(expr.name())) ||
      getBuiltinAbsSignName(expr, builtinName, nameResolver_.allowMathBareName(expr.name())) ||
      getBuiltinSaturateName(expr, builtinName, nameResolver_.allowMathBareName(expr.name())) ||
      getBuiltinMathName(expr, builtinName, nameResolver_.allowMathBareName(expr.name())) ||
      getBuiltinGpuName(expr, builtinName) || getBuiltinPointerName(expr, builtinName) ||
      getBuiltinMemoryName(expr, builtinName) || getBuiltinConvertName(expr, builtinName) ||
      isLegacyCollectionBuiltinCall() || isLegacyArrayAccessBuiltinCall() || isAssignCall(expr) ||
      isIfCall(expr) || isMatchCall(expr) || isLoopCall(expr) || isWhileCall(expr) ||
      isForCall(expr) || isRepeatCall(expr) || isLegacyCountBuiltinCall() ||
      expr.name() == "File" || expr.name() == "try" || isLegacyCountRefBuiltinCall() ||
      isLegacyCapacityBuiltinCall() || isLegacySoaAccessBuiltinCall() ||
      isLegacyVectorHelperBuiltin || isSimpleCallName(expr, "to_soa") ||
      isSimpleCallName(expr, collection_helpers::kToAos) ||
      isSimpleCallName(expr, collection_helpers::kToAosRef) || isSimpleCallName(expr, "dispatch") ||
      isSimpleCallName(expr, "buffer") || isSimpleCallName(expr, "upload") ||
      isSimpleCallName(expr, "readback") || isSimpleCallName(expr, "readback_vector") ||
      isSimpleCallName(expr, "buffer_load") || isSimpleCallName(expr, "buffer_store") ||
      isSimpleCallName(expr, "atomic_add_f32") || isSimpleCallName(expr, "atomic_add_i32") ||
      isSimpleCallName(expr, "has_raytracing") ||
      isSimpleCallName(expr, "accel_intersect_triangles") ||
      matchGpuMathCallName(expr.name(), expr.namespacePrefix()).has_value()) {
    isBuiltin = true;
  }

  if (isBuiltin) {
    return failNamedArgumentDiagnostic("named arguments not supported for builtin calls");
  }
  return true;
}

} // namespace primec::semantics
