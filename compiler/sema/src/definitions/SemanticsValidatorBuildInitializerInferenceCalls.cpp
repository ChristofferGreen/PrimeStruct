#include "typecheck/TypeCheckerInference.h"
#include "typecheck/NameResolver.h"
#include "ownership/BorrowChecker.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <functional>
#include <optional>

namespace primec::semantics {
namespace {
bool extractBuiltinSoaVectorElementTypeFromTypeText(const std::string &typeText,
                                                    std::string &elemTypeOut) {
  elemTypeOut.clear();
  const std::string normalizedType = normalizeBindingTypeName(typeText);
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(normalizedType, base, argText)) {
    return false;
  }
  base = normalizeBindingTypeName(base);
  if (base == "soa" && !argText.empty()) {
    elemTypeOut = argText;
    return true;
  }
  if ((base != "Reference" && base != "Pointer") || argText.empty()) {
    return false;
  }
  std::string wrappedBase;
  std::string wrappedArgText;
  if (!splitTemplateTypeName(argText, wrappedBase, wrappedArgText)) {
    return false;
  }
  wrappedBase = normalizeBindingTypeName(wrappedBase);
  if (wrappedBase != "soa" || wrappedArgText.empty()) {
    return false;
  }
  elemTypeOut = wrappedArgText;
  return true;
}
} // namespace
bool TypeCheckerInference::inferCollectionBindingFromExpr(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    BindingInfo &bindingOut) {
  auto canonicalizeResolvedPath = [](std::string path) {
    const size_t suffix = path.find("__t");
    if (suffix != std::string::npos) {
      path.erase(suffix);
    }
    return path;
  };
  auto isImportedExperimentalVectorConstructorPath =
      [&](std::string resolvedPath) {
        resolvedPath = canonicalizeResolvedPath(std::move(resolvedPath));
        return isResolvedExperimentalVectorConstructorPath(resolvedPath) ||
               (collection_helpers::isCollectionFamilyRoot(
                    resolvedPath, collection_helpers::CollectionFamily::Vector) &&
                nameResolver_.hasDirectExperimentalVectorImport());
      };
  auto copyNamedBinding = [&](const std::string &name) -> bool {
    if (const BindingInfo *paramBinding = findParamBinding(params, name)) {
      bindingOut = *paramBinding;
      return true;
    }
    auto it = locals.find(name);
    if (it == locals.end()) {
      return false;
    }
    bindingOut = it->second;
    return true;
  };
  if (expr.kind() == Expr::Kind::Name) {
    return copyNamedBinding(expr.name());
  }
  if (expr.kind() != Expr::Kind::Call)
    return false;
  // A field that holds a collection (`bag.items`) has the collection type its declaration gives it.
  if (expr.isFieldAccess && expr.args().size() == 1) {
    return diagnostics_.runWithPreservedDiagnostic([&]() {
      return nameResolver_.resolveStructFieldBinding(
          params, locals, expr.args().front(), expr.name(), bindingOut);
    });
  }
  std::string resolvedCollectionPath = nameResolver_.preferredCollectionHelperResolvedPath(expr);
  if (resolvedCollectionPath.empty()) {
    resolvedCollectionPath = nameResolver_.resolveCalleePath(expr);
  }
  if (!resolvedCollectionPath.empty()) {
    const std::string concreteResolvedCollectionPath =
        nameResolver_.resolveExprConcreteCallPath(params, locals, expr, resolvedCollectionPath);
    if (!concreteResolvedCollectionPath.empty()) {
      resolvedCollectionPath = concreteResolvedCollectionPath;
    }
  }
  if (expr.templateArgs().size() == 1 &&
      (isImportedExperimentalVectorConstructorPath(resolvedCollectionPath) ||
       (expr.name() == "vector" && expr.namespacePrefix().empty() &&
        nameResolver_.hasDirectExperimentalVectorImport()))) {
    bindingOut.typeName = "Vector";
    bindingOut.typeTemplateArg = expr.templateArgs().front();
    return true;
  }
  std::string collection;
  if (getBuiltinCollectionName(expr, collection)) {
    if ((collection == "array" || collection == "vector" || collection == "soa") &&
        expr.templateArgs().size() == 1) {
      bindingOut.typeName = collection;
      bindingOut.typeTemplateArg = expr.templateArgs().front();
      return true;
    }
    if (isKeyValueSurfaceTypeName(collection) && expr.templateArgs().size() == 2) {
      const std::string keyValueAlias = mapCollectionAliasToken();
      if (keyValueAlias.empty()) {
        return false;
      }
      bindingOut.typeName = keyValueAlias;
      bindingOut.typeTemplateArg = joinTemplateArgs(expr.templateArgs());
      return true;
    }
  }
  auto defIt = state_.defMap.find(resolvedCollectionPath);
  if (defIt == state_.defMap.end() || defIt->second == nullptr) {
    return false;
  }
  for (const auto &transform : defIt->second->transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    const std::string normalizedReturnType = normalizeBindingTypeName(transform.templateArgs.front());
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(normalizedReturnType, base, argText)) {
      return false;
    }
    base = normalizeBindingTypeName(base);
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(argText, args)) {
      return false;
    }
    if ((base == "array" || base == "vector" || base == "soa") && args.size() == 1) {
      bindingOut.typeName = base;
      bindingOut.typeTemplateArg = argText;
      return true;
    }
    if (isKeyValueSurfaceTypeName(base) && args.size() == 2) {
      bindingOut.typeName = base;
      bindingOut.typeTemplateArg = argText;
      return true;
    }
    if ((base == "Reference" || base == "Pointer") && args.size() == 1) {
      bindingOut.typeName = base;
      bindingOut.typeTemplateArg = args.front();
      return true;
    }
    return false;
  }
  return false;
}
bool TypeCheckerInference::inferBuiltinCollectionValueBinding(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    BindingInfo &bindingOut) {
  auto inferArrayElementType = [&](const BindingInfo &binding, std::string &elemTypeOut) {
    elemTypeOut.clear();
    if (nameResolver_.extractCollectionVectorElementType(binding, elemTypeOut)) {
      return true;
    }
    const std::string normalizedTypeName = normalizeBindingTypeName(binding.typeName);
    const bool isBuiltinOrExperimentalVector =
        normalizedTypeName == "array" ||
        normalizedTypeName == "vector" ||
        normalizedTypeName == "soa" ||
        normalizedTypeName == "Vector" ||
        isLegacyExperimentalVectorCompatibilityPath(normalizedTypeName) ||
        isLegacyExperimentalVectorCompatibilityPath("/" + normalizedTypeName);
    if (isBuiltinOrExperimentalVector && !binding.typeTemplateArg.empty()) {
      elemTypeOut = binding.typeTemplateArg;
      return true;
    }
    if ((binding.typeName == "Reference" || binding.typeName == "Pointer") &&
        !binding.typeTemplateArg.empty()) {
      std::string base;
      std::string argText;
      if (!splitTemplateTypeName(binding.typeTemplateArg, base, argText)) {
        return false;
      }
      base = normalizeBindingTypeName(base);
      const bool isWrappedBuiltinOrExperimentalVector =
          base == "array" ||
          base == "vector" ||
          base == "soa" ||
          base == "Vector" ||
          isLegacyExperimentalVectorCompatibilityPath(base) ||
          isLegacyExperimentalVectorCompatibilityPath("/" + base);
      if (isWrappedBuiltinOrExperimentalVector && !argText.empty()) {
        elemTypeOut = argText;
        return true;
      }
    }
    return false;
  };
  if (expr.kind() != Expr::Kind::Call)
    return false;
  std::string builtinAccessName;
  if (getBuiltinArrayAccessName(expr, builtinAccessName) && expr.args().size() == 2) {
    BindingInfo collectionBinding;
    if (!inferCollectionBindingFromExpr(expr.args().front(), params, locals, bindingOut)) {
      return false;
    }
    collectionBinding = bindingOut;
    std::string keyType;
    std::string valueType;
    if (extractKeyValueCollectionTypes(collectionBinding, keyType, valueType)) {
      bindingOut.typeName = normalizeBindingTypeName(valueType);
      bindingOut.typeTemplateArg.clear();
      return true;
    }
    std::string elemType;
    if (inferArrayElementType(collectionBinding, elemType)) {
      bindingOut.typeName = normalizeBindingTypeName(elemType);
      bindingOut.typeTemplateArg.clear();
      return true;
    }
    return false;
  }
  std::string resolvedCallPath = nameResolver_.preferredCollectionHelperResolvedPath(expr);
  if (resolvedCallPath.empty()) {
    resolvedCallPath = nameResolver_.resolveCalleePath(expr);
  }
  if (!resolvedCallPath.empty()) {
    const std::string concreteResolvedCallPath =
        nameResolver_.resolveExprConcreteCallPath(params, locals, expr, resolvedCallPath);
    if (!concreteResolvedCallPath.empty()) {
      resolvedCallPath = concreteResolvedCallPath;
    }
  }
  auto canonicalizeResolvedPath = [](std::string path) {
    const size_t suffix = path.find("__t");
    if (suffix != std::string::npos) {
      path.erase(suffix);
    }
    return path;
  };
  const std::string canonicalResolvedCallPath =
      canonicalizeResolvedPath(resolvedCallPath);
  std::string vectorCompatibilityHelperName;
  const bool isVectorCompatibilityResolvedCall =
      resolveVectorCompatibilityHelperNameFromResolvedPath(
          canonicalResolvedCallPath, vectorCompatibilityHelperName);
  const bool isVectorAccessLike =
      expr.args().size() == 2 &&
      (isSimpleCallName(expr, "at") || isSimpleCallName(expr, "at_unsafe") ||
       (isVectorCompatibilityResolvedCall &&
        (vectorCompatibilityHelperName == "at" || vectorCompatibilityHelperName == "at_unsafe")));
  if (isVectorAccessLike) {
    BindingInfo collectionBinding;
    if (!inferCollectionBindingFromExpr(expr.args().front(), params, locals, collectionBinding)) {
      return false;
    }
    std::string keyType;
    std::string valueType;
    if (extractKeyValueCollectionTypes(collectionBinding, keyType, valueType)) {
      bindingOut.typeName = normalizeBindingTypeName(valueType);
      bindingOut.typeTemplateArg.clear();
      return true;
    }
    std::string elemType;
    if (inferArrayElementType(collectionBinding, elemType)) {
      bindingOut.typeName = normalizeBindingTypeName(elemType);
      bindingOut.typeTemplateArg.clear();
      return true;
    }
    return false;
  }
  const bool isCountLike =
      expr.args().size() == 1 &&
      (isSimpleCallName(expr, "count") || isSimpleCallName(expr, collection_helpers::kCountRef) ||
       isSimpleCallName(expr, "capacity") ||
       isLegacyOrCanonicalSoaHelperPath(resolvedCallPath, "count") ||
       isLegacyOrCanonicalSoaHelperPath(resolvedCallPath, collection_helpers::kCountRef) ||
       (isVectorCompatibilityResolvedCall &&
        (vectorCompatibilityHelperName == "count" || vectorCompatibilityHelperName == "capacity")));
  if (!isCountLike) {
    return false;
  }
  BindingInfo collectionBinding;
  if (!inferCollectionBindingFromExpr(expr.args().front(), params, locals, bindingOut)) {
    return false;
  }
  collectionBinding = bindingOut;
  std::string keyType;
  std::string valueType;
  std::string elemType;
  if (extractKeyValueCollectionTypes(collectionBinding, keyType, valueType) ||
      inferArrayElementType(collectionBinding, elemType) ||
      collectionBinding.typeName == "string") {
    bindingOut.typeName = "i32";
    bindingOut.typeTemplateArg.clear();
    return true;
  }
  return false;
}
bool TypeCheckerInference::inferBuiltinPointerBinding(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    BindingInfo &bindingOut) {
  std::function<bool(const Expr &, std::string &)> resolvePointerTargetType;
  resolvePointerTargetType = [&](const Expr &candidate, std::string &targetOut) -> bool {
    auto formatBindingType = [](const BindingInfo &binding) -> std::string {
      if (binding.typeTemplateArg.empty()) {
        return binding.typeName;
      }
      return binding.typeName + "<" + binding.typeTemplateArg + ">";
    };
    if (candidate.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, candidate.name())) {
        if ((paramBinding->typeName == "Pointer" || paramBinding->typeName == "Reference") &&
            !paramBinding->typeTemplateArg.empty()) {
          targetOut = paramBinding->typeTemplateArg;
          return true;
        }
        return false;
      }
      auto it = locals.find(candidate.name());
      if (it == locals.end()) {
        return false;
      }
      if ((it->second.typeName == "Pointer" || it->second.typeName == "Reference") &&
          !it->second.typeTemplateArg.empty()) {
        targetOut = it->second.typeTemplateArg;
        return true;
      }
      return false;
    }
    if (candidate.kind() != Expr::Kind::Call) {
      return false;
    }
    std::string builtinName;
    if (getBuiltinPointerName(candidate, builtinName) && builtinName == "location" &&
        candidate.args().size() == 1) {
      const Expr &target = candidate.args().front();
      if (target.kind() == Expr::Kind::Call && target.isFieldAccess && target.args().size() == 1) {
        // `location(this.state)`: the pointee is the field's declared type.
        BindingInfo fieldBinding;
        if (!nameResolver_.resolveStructFieldBinding(
                params, locals, target.args().front(), target.name(), fieldBinding)) {
          return false;
        }
        targetOut = formatBindingType(fieldBinding);
        return !targetOut.empty();
      }
      if (target.kind() != Expr::Kind::Name) {
        return false;
      }
      if (const BindingInfo *paramBinding = findParamBinding(params, target.name())) {
        if (paramBinding->typeName == "Reference" && !paramBinding->typeTemplateArg.empty()) {
          targetOut = paramBinding->typeTemplateArg;
        } else {
          targetOut = formatBindingType(*paramBinding);
        }
        return true;
      }
      auto it = locals.find(target.name());
      if (it == locals.end()) {
        return false;
      }
      if (it->second.typeName == "Reference" && !it->second.typeTemplateArg.empty()) {
        targetOut = it->second.typeTemplateArg;
      } else {
        targetOut = formatBindingType(it->second);
      }
      return true;
    }
    if (getBuiltinMemoryName(candidate, builtinName)) {
      if (builtinName == "alloc" && candidate.templateArgs().size() == 1 &&
          candidate.args().size() == 1) {
        targetOut = candidate.templateArgs().front();
        return true;
      }
      if (builtinName == "realloc" && candidate.args().size() == 2) {
        return resolvePointerTargetType(candidate.args().front(), targetOut);
      }
      if (builtinName == "at" && candidate.templateArgs().empty() && candidate.args().size() == 3) {
        return resolvePointerTargetType(candidate.args().front(), targetOut);
      }
      if (builtinName == "at_unsafe" && candidate.templateArgs().empty() &&
          candidate.args().size() == 2) {
        return resolvePointerTargetType(candidate.args().front(), targetOut);
      }
      if (builtinName == "reinterpret" && candidate.templateArgs().size() == 1 &&
          candidate.args().size() == 1) {
        targetOut = candidate.templateArgs().front();
        return true;
      }
    }
    std::string opName;
    if (getBuiltinOperatorName(candidate, opName) && (opName == "plus" || opName == "minus") &&
        candidate.args().size() == 2) {
      if (!isPointerExpr(candidate.args().front(), params, locals) ||
          isPointerLikeExpr(candidate.args()[1], params, locals)) {
        return false;
      }
      return resolvePointerTargetType(candidate.args().front(), targetOut);
    }
    return false;
  };
  if (expr.kind() != Expr::Kind::Call)
    return false;
  std::string builtinName;
  std::string targetType;
  if (getBuiltinPointerName(expr, builtinName) && builtinName == "location") {
    if (expr.args().size() != 1 || !resolvePointerTargetType(expr, targetType)) {
      return false;
    }
  } else if (getBuiltinMemoryName(expr, builtinName)) {
    if (builtinName == "alloc") {
      if (expr.templateArgs().size() != 1 || expr.args().size() != 1) {
        return false;
      }
      targetType = expr.templateArgs().front();
    } else if (builtinName == "realloc") {
      if (expr.args().size() != 2 || !resolvePointerTargetType(expr.args().front(), targetType)) {
        return false;
      }
    } else if (builtinName == "at") {
      if (!expr.templateArgs().empty() || expr.args().size() != 3 ||
          !resolvePointerTargetType(expr.args().front(), targetType)) {
        return false;
      }
    } else if (builtinName == "at_unsafe") {
      if (!expr.templateArgs().empty() || expr.args().size() != 2 ||
          !resolvePointerTargetType(expr.args().front(), targetType)) {
        return false;
      }
    } else if (builtinName == "reinterpret") {
      if (expr.templateArgs().size() != 1 || expr.args().size() != 1) {
        return false;
      }
      targetType = expr.templateArgs().front();
    } else {
      return false;
    }
  } else {
    std::string opName;
    if (!getBuiltinOperatorName(expr, opName) || (opName != "plus" && opName != "minus") ||
        expr.args().size() != 2) {
      return false;
    }
    if (!isPointerExpr(expr.args().front(), params, locals) ||
        isPointerLikeExpr(expr.args()[1], params, locals)) {
      return false;
    }
    if (!resolvePointerTargetType(expr.args().front(), targetType)) {
      return false;
    }
  }
  if (targetType.empty()) {
    return false;
  }
  bindingOut.typeName = "Pointer";
  bindingOut.typeTemplateArg = targetType;
  return true;
}
bool TypeCheckerInference::inferCallInitializerBinding(
    const Expr &initializer,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    BindingInfo &bindingOut,
    const Expr *bindingExpr) {
  if (initializer.kind() != Expr::Kind::Call)
    return false;
  const Expr *initializerExprForInference = &initializer;
  auto isResolvedKeyValueConstructorPath = [](std::string resolvedPath) {
    return ::isResolvedPublishedKeyValueConstructorPath(std::move(resolvedPath));
  };
  auto substituteCallTemplateArgsInBinding =
      [&](const std::string &resolvedPath, BindingInfo &binding) {
        if (initializer.templateArgs().empty()) {
          return;
        }
        const auto defIt = state_.defMap.find(resolvedPath);
        if (defIt == state_.defMap.end() || defIt->second == nullptr ||
            defIt->second->templateArgs.empty()) {
          return;
        }
        const Definition &definition = *defIt->second;
        std::function<std::string(const std::string &)> substitute =
            [&](const std::string &typeText) -> std::string {
          const std::string normalized = normalizeBindingTypeName(typeText);
          if (normalized.empty()) {
            return typeText;
          }
          for (size_t i = 0;
               i < definition.templateArgs.size() && i < initializer.templateArgs().size();
               ++i) {
            if (normalizeBindingTypeName(definition.templateArgs[i]) ==
                normalized) {
              return initializer.templateArgs()[i];
            }
          }
          std::string base;
          std::string argText;
          if (!splitTemplateTypeName(normalized, base, argText)) {
            return normalized;
          }
          std::vector<std::string> args;
          if (!splitTopLevelTemplateArgs(argText, args) || args.empty()) {
            return normalized;
          }
          std::string substitutedBase = substitute(base);
          for (auto &arg : args) {
            arg = substitute(arg);
          }
          return substitutedBase + "<" + joinTemplateArgs(args) + ">";
        };
        binding.typeName = substitute(binding.typeName);
        binding.typeTemplateArg = substitute(binding.typeTemplateArg);
      };
  auto inferResolvedCallBinding = [&](const std::string &resolvedPath,
                                      BindingInfo &targetBinding) -> bool {
    if (!inferResolvedDirectCallBindingType(resolvedPath, targetBinding)) {
      return false;
    }
    substituteCallTemplateArgsInBinding(resolvedPath, targetBinding);
    return true;
  };
  auto inferDeclaredDirectCallBinding = [&](const std::string &resolvedPath) -> bool {
    const auto defIt = state_.defMap.find(resolvedPath);
    if (defIt == state_.defMap.end() || defIt->second == nullptr) {
      return false;
    }
    auto finish = [&]() {
      substituteCallTemplateArgsInBinding(resolvedPath, bindingOut);
      return true;
    };
    for (const auto &transform : defIt->second->transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      const std::string normalizedReturnType = normalizeBindingTypeName(transform.templateArgs.front());
      if (normalizedReturnType.empty() || normalizedReturnType == "auto") {
        return false;
      }
      if (isSpecializedExperimentalKeyValueBackingPath(normalizedReturnType)) {
        bindingOut.typeName = normalizedReturnType;
        if (!bindingOut.typeName.empty() && bindingOut.typeName.front() != '/') {
          bindingOut.typeName.insert(bindingOut.typeName.begin(), '/');
        }
        bindingOut.typeTemplateArg.clear();
        return finish();
      }
      const std::string resolvedStructPath = resolveStructTypePath(
          normalizedReturnType, defIt->second->namespacePrefix, state_.structNames);
      if (!resolvedStructPath.empty()) {
        bindingOut.typeName = resolvedStructPath;
        bindingOut.typeTemplateArg.clear();
        return finish();
      }
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizedReturnType, base, argText)) {
        bindingOut.typeName = normalizeBindingTypeName(base);
        bindingOut.typeTemplateArg = argText;
        return finish();
      }
      bindingOut.typeName = normalizedReturnType;
      bindingOut.typeTemplateArg.clear();
      return finish();
    }
    return false;
  };
  auto inferRawBuiltinSoaCanonicalToAosBinding = [&](const Expr &candidate) -> bool {
    if (candidate.kind() != Expr::Kind::Call || candidate.args().size() != 1) {
      return false;
    }
    std::string resolvedPath = nameResolver_.preferredCollectionHelperResolvedPath(candidate);
    if (resolvedPath.empty()) {
      resolvedPath = nameResolver_.resolveCalleePath(candidate);
    }
    if (!resolvedPath.empty()) {
      const std::string concreteResolvedPath =
          nameResolver_.resolveExprConcreteCallPath(params, locals, candidate, resolvedPath);
      if (!concreteResolvedPath.empty()) {
        resolvedPath = concreteResolvedPath;
      }
    }
    if (resolvedPath == "/to_aos" || resolvedPath == "/to_aos_ref") {
      return false;
    }
    const std::string resolvedCanonical =
        canonicalizeLegacySoaToAosHelperPath(resolvedPath);
    if (!isLegacyOrCanonicalSoaHelperPath(resolvedCanonical, "to_aos") &&
        !isLegacyOrCanonicalSoaHelperPath(resolvedCanonical, collection_helpers::kToAosRef)) {
      return false;
    }
    std::string receiverTypeText;
    if (!inferQueryExprTypeText(candidate.args().front(), params, locals, receiverTypeText)) {
      return false;
    }
    std::string elemType;
    if (!extractBuiltinSoaVectorElementTypeFromTypeText(receiverTypeText, elemType) ||
        elemType.empty()) {
      return false;
    }
    bindingOut.typeName = canonicalVectorTypeIdentityPrefix() + "Vector";
    bindingOut.typeTemplateArg = elemType;
    return true;
  };
  auto isUnresolvedActiveInferenceCall = [&](const Expr &candidate) {
    if (candidate.kind() != Expr::Kind::Call) {
      return false;
    }
    std::string resolvedPath = nameResolver_.preferredCollectionHelperResolvedPath(candidate);
    if (resolvedPath.empty()) {
      resolvedPath = nameResolver_.resolveCalleePath(candidate);
    }
    if (!resolvedPath.empty()) {
      const std::string concreteResolvedPath =
          nameResolver_.resolveExprConcreteCallPath(params, locals, candidate, resolvedPath);
      if (!concreteResolvedPath.empty()) {
        resolvedPath = concreteResolvedPath;
      }
    }
    if (resolvedPath.empty()) {
      return false;
    }
    BindingInfo resolvedBinding;
    if (inferResolvedDirectCallBindingType(resolvedPath, resolvedBinding)) {
      return false;
    }
    return returnBindingInferenceStack_.contains(resolvedPath) ||
           inferenceStack_.contains(resolvedPath) ||
           queryTypeInferenceDefinitionStack_.contains(resolvedPath);
  };
  auto inferBuiltinSoaFieldViewBinding = [&](const Expr &candidate) -> bool {
    std::string fieldName;
    if (!nameResolver_.isBuiltinSoaFieldViewExpr(candidate, params, locals, &fieldName) ||
        fieldName.empty() || candidate.args().empty()) {
      return false;
    }

    auto assignBindingTypeFromText = [](const std::string &typeText,
                                        BindingInfo &targetBinding) -> bool {
      const std::string normalizedType = normalizeBindingTypeName(typeText);
      if (normalizedType.empty()) {
        return false;
      }
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizedType, base, argText)) {
        targetBinding.typeName = normalizeBindingTypeName(base);
        targetBinding.typeTemplateArg = argText;
        return true;
      }
      targetBinding.typeName = normalizedType;
      targetBinding.typeTemplateArg.clear();
      return true;
    };
    auto inferReceiverBinding = [&](const Expr &receiver, BindingInfo &receiverBinding) -> bool {
      if (receiver.kind() == Expr::Kind::Name) {
        if (const BindingInfo *paramBinding = findParamBinding(params, receiver.name())) {
          receiverBinding = *paramBinding;
          return true;
        }
        auto localIt = locals.find(receiver.name());
        if (localIt != locals.end()) {
          receiverBinding = localIt->second;
          return true;
        }
      }
      if (inferBindingTypeFromInitializer(receiver, params, locals,
                                          receiverBinding)) {
        return true;
      }
      std::string receiverTypeText;
      return inferQueryExprTypeText(receiver, params, locals, receiverTypeText) &&
             assignBindingTypeFromText(receiverTypeText, receiverBinding);
    };
    auto resolveDirectReceiver = [&](const Expr &receiver,
                                     std::string &elemTypeOut) -> bool {
      BindingInfo receiverBinding;
      if (!inferReceiverBinding(receiver, receiverBinding)) {
        return false;
      }
      if (normalizeBindingTypeName(receiverBinding.typeName) == "soa" &&
          !receiverBinding.typeTemplateArg.empty()) {
        elemTypeOut = receiverBinding.typeTemplateArg;
        return true;
      }
      return nameResolver_.extractExperimentalSoaVectorElementType(receiverBinding, elemTypeOut) &&
             !elemTypeOut.empty();
    };

    std::string elemType;
    if (!nameResolver_.resolveSoaVectorOrExperimentalBorrowedReceiver(
            candidate.args().front(), params, locals, resolveDirectReceiver, elemType) ||
        elemType.empty()) {
      return false;
    }

    std::string currentNamespace;
    if (!state_.currentValidationState.context.definitionPath.empty()) {
      const size_t slash = state_.currentValidationState.context.definitionPath.find_last_of('/');
      if (slash != std::string::npos && slash > 0) {
        currentNamespace = state_.currentValidationState.context.definitionPath.substr(0, slash);
      }
    }
    const std::string lookupNamespace = !candidate.args().front().namespacePrefix().empty()
                                            ? candidate.args().front().namespacePrefix()
                                            : currentNamespace;
    const std::string elementStructPath = resolveStructTypePath(
        normalizeBindingTypeName(elemType), lookupNamespace, state_.structNames);
    auto structIt = state_.defMap.find(elementStructPath);
    if (elementStructPath.empty() || structIt == state_.defMap.end() ||
        structIt->second == nullptr) {
      return false;
    }

    for (const auto &fieldStmt : structIt->second->statements) {
      bool isStaticField = false;
      for (const auto &transform : fieldStmt.transforms()) {
        if (transform.name == "static" || transform.name == "ctor_only") {
          isStaticField = true;
          break;
        }
      }
      if (!fieldStmt.isBinding || isStaticField || fieldStmt.name() != fieldName) {
        continue;
      }
      BindingInfo fieldBinding;
      std::optional<std::string> restrictType;
      std::string fieldError;
      if (!parseBindingInfo(fieldStmt,
                            structIt->second->namespacePrefix,
                            state_.structNames,
                            nameResolver_.importAliases(),
                            fieldBinding,
                            restrictType,
                            fieldError)) {
        return false;
      }
      bindingOut.typeName = "SoaFieldView";
      bindingOut.typeTemplateArg = bindingTypeText(fieldBinding);
      return true;
    }
    return false;
  };
  if (inferBuiltinSoaFieldViewBinding(initializer)) {
    return true;
  }
  std::string graphPreferredResolvedInitializer;
  ReturnKind graphPreferredDirectCallReturnKind = ReturnKind::Unknown;
  const bool graphDirectCallFactAvailable =
      bindingExpr != nullptr &&
      lookupGraphLocalAutoDirectCallFact(
          *bindingExpr, graphPreferredResolvedInitializer, graphPreferredDirectCallReturnKind);
  const bool hasGraphPreferredResolvedInitializer =
      graphDirectCallFactAvailable && !graphPreferredResolvedInitializer.empty();
  std::string graphPreferredMethodResolvedInitializer;
  ReturnKind graphPreferredMethodCallReturnKind = ReturnKind::Unknown;
  const bool graphMethodCallFactAvailable =
      bindingExpr != nullptr &&
      !shouldBypassGraphBindingLookup(*bindingExpr) &&
      lookupGraphLocalAutoMethodCallFact(
          *bindingExpr, graphPreferredMethodResolvedInitializer, graphPreferredMethodCallReturnKind);
  const bool hasGraphPreferredMethodResolvedInitializer =
      graphMethodCallFactAvailable && !graphPreferredMethodResolvedInitializer.empty();
  std::string preferredResolvedInitializer =
      hasGraphPreferredMethodResolvedInitializer ? graphPreferredMethodResolvedInitializer
      : hasGraphPreferredResolvedInitializer
          ? graphPreferredResolvedInitializer
          : nameResolver_.preferredCollectionHelperResolvedPath(initializer);
  if (!preferredResolvedInitializer.empty()) {
    const std::string concretePreferredResolvedInitializer =
        nameResolver_.resolveExprConcreteCallPath(
            params, locals, initializer, preferredResolvedInitializer);
    if (!concretePreferredResolvedInitializer.empty()) {
      preferredResolvedInitializer = concretePreferredResolvedInitializer;
    }
    if (inferRawBuiltinSoaCanonicalToAosBinding(initializer)) {
      return true;
    }
    if (inferResolvedCallBinding(preferredResolvedInitializer, bindingOut)) {
      return true;
    }
    if (inferDeclaredDirectCallBinding(preferredResolvedInitializer)) {
      return true;
    }
  }
  if (initializer.isMethodCall && !initializer.args().empty() && !initializer.name().empty()) {
    if (hasGraphPreferredMethodResolvedInitializer) {
      if (inferResolvedCallBinding(graphPreferredMethodResolvedInitializer, bindingOut)) {
        return true;
      }
      if (inferDeclaredDirectCallBinding(graphPreferredMethodResolvedInitializer)) {
        return true;
      }
    }
    std::string resolvedMethodInitializer;
    bool methodBuiltin = false;
    if (nameResolver_.resolveMethodTarget(params,
                                          locals,
                                          initializer.namespacePrefix(),
                                          initializer.args().front(),
                                          initializer.name(),
                                          resolvedMethodInitializer,
                                          methodBuiltin) &&
        !resolvedMethodInitializer.empty()) {
      const std::string concreteResolvedMethodInitializer =
          nameResolver_.resolveExprConcreteCallPath(
              params, locals, initializer, resolvedMethodInitializer);
      if (!concreteResolvedMethodInitializer.empty()) {
        resolvedMethodInitializer = concreteResolvedMethodInitializer;
      }
      if (inferResolvedCallBinding(resolvedMethodInitializer, bindingOut)) {
        return true;
      }
      if (inferDeclaredDirectCallBinding(resolvedMethodInitializer)) {
        return true;
      }
    }
    if (graphMethodCallFactAvailable &&
        graphPreferredMethodCallReturnKind != ReturnKind::Unknown &&
        graphPreferredMethodCallReturnKind != ReturnKind::Void &&
        graphPreferredMethodCallReturnKind != ReturnKind::Array) {
      const std::string inferredType = typeNameForReturnKind(graphPreferredMethodCallReturnKind);
      if (!inferredType.empty()) {
        bindingOut.typeName = inferredType;
        bindingOut.typeTemplateArg.clear();
        return true;
      }
    }
  }

  std::string preferredResolvedInferencePath;
  if (initializerExprForInference != nullptr) {
    preferredResolvedInferencePath =
        nameResolver_.preferredCollectionHelperResolvedPath(*initializerExprForInference);
    if (preferredResolvedInferencePath.empty()) {
      preferredResolvedInferencePath =
          nameResolver_.resolveCalleePath(*initializerExprForInference);
    }
    if (!preferredResolvedInferencePath.empty()) {
      const std::string concreteResolvedInferencePath = nameResolver_.resolveExprConcreteCallPath(
          params, locals, *initializerExprForInference, preferredResolvedInferencePath);
      if (!concreteResolvedInferencePath.empty()) {
        preferredResolvedInferencePath = concreteResolvedInferencePath;
      }
    }
  }
  if (initializerExprForInference != nullptr &&
      !isUnresolvedActiveInferenceCall(*initializerExprForInference)) {
    if (inferRawBuiltinSoaCanonicalToAosBinding(*initializerExprForInference)) {
      return true;
    }
    std::string builtinCollectionName;
    const bool isBuiltinCollectionCall =
        getBuiltinCollectionName(*initializerExprForInference, builtinCollectionName);
    std::string resolvedInferencePath = preferredResolvedInferencePath;
    const size_t suffix = resolvedInferencePath.find("__t");
    if (suffix != std::string::npos) {
      resolvedInferencePath.erase(suffix);
    }
    if (!isBuiltinCollectionCall && !resolvedInferencePath.empty()) {
      BindingInfo resolvedCollectionBinding;
      if (inferResolvedCallBinding(resolvedInferencePath, resolvedCollectionBinding) &&
          !nameResolver_.normalizeCollectionTypePath(bindingTypeText(resolvedCollectionBinding))
               .empty()) {
        bindingOut = std::move(resolvedCollectionBinding);
        return true;
      }
    }
    std::string directStructReturn = inferStructReturnPath(*initializerExprForInference, params, locals);
    if (!directStructReturn.empty() &&
        nameResolver_.normalizeCollectionTypePath(directStructReturn).empty()) {
      bindingOut.typeName = directStructReturn;
      bindingOut.typeTemplateArg.clear();
      return true;
    }
  }
  std::string inferredTypeText;
  auto assignBindingTypeFromText = [&](const std::string &typeText) -> bool {
    const std::string normalizedType = normalizeBindingTypeName(typeText);
    if (normalizedType.empty()) {
      return false;
    }
    std::string base;
    std::string argText;
    if (splitTemplateTypeName(normalizedType, base, argText)) {
      bindingOut.typeName = normalizeBindingTypeName(base);
      bindingOut.typeTemplateArg = argText;
      return true;
    }
    bindingOut.typeName = normalizedType;
    bindingOut.typeTemplateArg.clear();
    return true;
  };
  if (initializerExprForInference != nullptr &&
      !isUnresolvedActiveInferenceCall(*initializerExprForInference) &&
      inferQueryExprTypeText(*initializerExprForInference, params, locals, inferredTypeText) &&
      assignBindingTypeFromText(inferredTypeText)) {
    std::string resolvedInferencePath = preferredResolvedInferencePath;
    if (isResolvedKeyValueConstructorPath(resolvedInferencePath)) {
      BindingInfo resolvedCallBinding;
      if (inferResolvedCallBinding(resolvedInferencePath, resolvedCallBinding)) {
        bindingOut = std::move(resolvedCallBinding);
        return true;
      }
      std::vector<std::string> keyValueArgs;
      const std::string keyValueAlias = mapCollectionAliasToken();
      if (!keyValueAlias.empty() &&
          nameResolver_.resolveCallCollectionTemplateArgs(
              *initializerExprForInference, keyValueAlias, params, locals, keyValueArgs) &&
          keyValueArgs.size() == 2) {
        bindingOut.typeName = "map";
        bindingOut.isInferredKeyValueConstructorResult = true;
        bindingOut.typeTemplateArg = joinTemplateArgs(keyValueArgs);
        return true;
      }
    }
    if (!resolvedInferencePath.empty()) {
      substituteCallTemplateArgsInBinding(resolvedInferencePath, bindingOut);
    }
    const std::string normalizedBindingType = normalizeBindingTypeName(bindingOut.typeName);
    const bool shouldPreferResolvedDirectCallBinding =
        ((!bindingOut.typeTemplateArg.empty() && isKeyValueSurfaceTypeName(normalizedBindingType)) ||
         (bindingOut.typeTemplateArg.empty() &&
          !normalizedBindingType.empty() &&
          normalizedBindingType.front() != '/' &&
          returnKindForTypeName(normalizedBindingType) == ReturnKind::Unknown));
    if (shouldPreferResolvedDirectCallBinding) {
      BindingInfo resolvedCallBinding;
      if (!resolvedInferencePath.empty() &&
          inferResolvedCallBinding(resolvedInferencePath, resolvedCallBinding)) {
        bindingOut = std::move(resolvedCallBinding);
      }
    }
    return true;
  }
  ReturnKind resolvedKind = inferExprReturnKind(*initializerExprForInference, params, locals);
  if (resolvedKind != ReturnKind::Unknown && resolvedKind != ReturnKind::Void) {
    if (resolvedKind == ReturnKind::Array) {
      if (!hasGraphPreferredResolvedInitializer) {
        if (!preferredResolvedInferencePath.empty() &&
            inferResolvedCallBinding(preferredResolvedInferencePath, bindingOut)) {
          return true;
        }
        if (!preferredResolvedInferencePath.empty() &&
            inferDeclaredDirectCallBinding(preferredResolvedInferencePath)) {
          return true;
        }
      }
    }
    if (!hasGraphPreferredResolvedInitializer) {
      std::string fallbackPreferredResolvedInitializerPath =
          nameResolver_.preferredCollectionHelperResolvedPath(initializer);
      if (fallbackPreferredResolvedInitializerPath.empty()) {
        fallbackPreferredResolvedInitializerPath = nameResolver_.resolveCalleePath(initializer);
      }
      if (!fallbackPreferredResolvedInitializerPath.empty()) {
        const std::string concreteFallbackPreferredResolvedInitializerPath =
            nameResolver_.resolveExprConcreteCallPath(
                params, locals, initializer, fallbackPreferredResolvedInitializerPath);
        if (!concreteFallbackPreferredResolvedInitializerPath.empty()) {
          fallbackPreferredResolvedInitializerPath =
              concreteFallbackPreferredResolvedInitializerPath;
        }
      }
      const std::string &preferredResolvedInitializerPath =
          !preferredResolvedInferencePath.empty()
              ? preferredResolvedInferencePath
              : fallbackPreferredResolvedInitializerPath;
      if (!preferredResolvedInitializerPath.empty() &&
          inferResolvedCallBinding(preferredResolvedInitializerPath, bindingOut)) {
        return true;
      }
      if (!preferredResolvedInitializerPath.empty() &&
          inferDeclaredDirectCallBinding(preferredResolvedInitializerPath)) {
        return true;
      }
    }
    std::string inferredStruct = inferStructReturnPath(initializer, params, locals);
    if (!inferredStruct.empty()) {
      const std::string normalizedCollectionType =
          nameResolver_.normalizeCollectionTypePath(inferredStruct);
      if (!normalizedCollectionType.empty()) {
        const bool keepExperimentalCollectionPath =
            isLegacyExperimentalVectorCompatibilityPath(inferredStruct) ||
            isLegacyExperimentalVectorCompatibilityTypePath(inferredStruct) ||
            isSpecializedExperimentalKeyValueBackingPath(inferredStruct);
        if (keepExperimentalCollectionPath) {
          bindingOut.typeName = inferredStruct;
          bindingOut.typeTemplateArg.clear();
          return true;
        }
        if (initializerExprForInference != nullptr &&
            !isUnresolvedActiveInferenceCall(*initializerExprForInference)) {
          std::string recoveredTypeText;
          if (inferQueryExprTypeText(*initializerExprForInference, params, locals, recoveredTypeText) &&
              assignBindingTypeFromText(recoveredTypeText)) {
            return true;
          }
        }
        bindingOut.typeName = normalizedCollectionType.substr(1);
        bindingOut.typeTemplateArg.clear();
        if (initializerExprForInference != nullptr) {
          std::vector<std::string> collectionArgs;
          if (nameResolver_.resolveCallCollectionTemplateArgs(*initializerExprForInference,
                                                              bindingOut.typeName,
                                                              params,
                                                              locals,
                                                              collectionArgs) &&
              !collectionArgs.empty()) {
            bindingOut.typeTemplateArg = joinTemplateArgs(collectionArgs);
            return true;
          }
        }
        std::string collectionName;
        if (initializerExprForInference != nullptr &&
            getBuiltinCollectionName(*initializerExprForInference, collectionName)) {
          if ((collectionName == "array" || collectionName == "vector" ||
               collectionName == "soa") &&
              initializerExprForInference->templateArgs().size() == 1) {
            bindingOut.typeName = collectionName;
            bindingOut.typeTemplateArg = initializerExprForInference->templateArgs().front();
          } else if (isKeyValueSurfaceTypeName(collectionName) &&
                     initializerExprForInference->templateArgs().size() == 2) {
            std::vector<std::string> collectionArgs;
            if (!nameResolver_.resolveCallCollectionTemplateArgs(
                    *initializerExprForInference, "map", params, locals, collectionArgs) ||
                collectionArgs.size() != 2) {
              return false;
            }
            const std::string keyValueAlias = mapCollectionAliasToken();
            if (keyValueAlias.empty()) {
              return false;
            }
            bindingOut.typeName = keyValueAlias;
            bindingOut.typeTemplateArg =
                joinTemplateArgs(initializerExprForInference->templateArgs());
          }
        }
        return true;
      }
      bindingOut.typeName = inferredStruct;
      bindingOut.typeTemplateArg.clear();
      return true;
    }
    if (resolvedKind == ReturnKind::Array) {
      return false;
    }
    std::string inferredType = typeNameForReturnKind(resolvedKind);
    if (inferredType.empty()) {
      return false;
    }
    bindingOut.typeName = inferredType;
    bindingOut.typeTemplateArg.clear();
    return true;
  }
  if (!hasGraphPreferredResolvedInitializer &&
      !preferredResolvedInferencePath.empty() &&
      inferResolvedCallBinding(preferredResolvedInferencePath, bindingOut)) {
    return true;
  }
  if (graphDirectCallFactAvailable &&
      graphPreferredDirectCallReturnKind != ReturnKind::Unknown &&
      graphPreferredDirectCallReturnKind != ReturnKind::Void &&
      graphPreferredDirectCallReturnKind != ReturnKind::Array) {
    const std::string inferredType = typeNameForReturnKind(graphPreferredDirectCallReturnKind);
    if (!inferredType.empty()) {
      bindingOut.typeName = inferredType;
      bindingOut.typeTemplateArg.clear();
      return true;
    }
  }
  if (!hasGraphPreferredResolvedInitializer &&
      !preferredResolvedInferencePath.empty() &&
      inferDeclaredDirectCallBinding(preferredResolvedInferencePath)) {
    return true;
  }
  return false;
}

} // namespace primec::semantics
