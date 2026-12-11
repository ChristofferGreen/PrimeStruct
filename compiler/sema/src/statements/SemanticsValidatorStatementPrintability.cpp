#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"

#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace primec::semantics {
namespace {

ReturnKind returnKindForStatementBinding(const BindingInfo &binding) {
  if (binding.typeName == "Reference") {
    std::string base;
    std::string arg;
    if (splitTemplateTypeName(binding.typeTemplateArg, base, arg) && base == "array") {
      std::vector<std::string> args;
      if (splitTopLevelTemplateArgs(arg, args) && args.size() == 1) {
        return ReturnKind::Array;
      }
    }
    return returnKindForTypeName(binding.typeTemplateArg);
  }
  return returnKindForTypeName(binding.typeName);
}

bool isUnspecializedExperimentalKeyValueBackingBaseForPrintability(std::string base) {
  base = normalizeBindingTypeName(std::move(base));
  if (!base.empty() && base.front() == '/') {
    base.erase(base.begin());
  }
  const size_t leafStart = base.find_last_of('/');
  const std::string leaf =
      leafStart == std::string::npos ? base : base.substr(leafStart + 1);
  return leaf == "Map" && isExperimentalCollectionBackingTypeName("map", "Map", base);
}

bool isCanonicalKeyValueHelperResolvedPath(const std::string &path,
                                           std::string_view helperName) {
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return false;
  }
  std::string resolvedHelperName;
  return resolvePublishedCollectionHelperResolvedPath(
             path, metadata->id, resolvedHelperName) &&
         resolvedHelperName == helperName;
}

} // namespace

bool TypeCheckerStatements::isStringStatementExpr(
    const Expr &arg,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals) {
  BuiltinCollectionDispatchResolverAdapters builtinCollectionDispatchResolverAdapters;
  const auto builtinCollectionDispatchResolvers =
      nameResolver_.makeBuiltinCollectionDispatchResolvers(
          params, locals, builtinCollectionDispatchResolverAdapters);
  std::function<bool(const Expr &, const std::unordered_map<std::string, BindingInfo> &)> isStringExprRef;
  auto resolveArrayTarget = [&](const Expr &target, std::string &elemTypeOut) -> bool {
    elemTypeOut.clear();
    if (target.kind() == Expr::Kind::Name) {
      auto resolveReference = [&](const BindingInfo &binding) -> bool {
        if (binding.typeName != "Reference" || binding.typeTemplateArg.empty()) {
          return false;
        }
        std::string base;
        std::string arg;
        if (!splitTemplateTypeName(binding.typeTemplateArg, base, arg) || base != "array") {
          return false;
        }
        std::vector<std::string> args;
        if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
          return false;
        }
        elemTypeOut = args.front();
        return true;
      };
      if (const BindingInfo *paramBinding = findParamBinding(params, target.name())) {
        if (resolveReference(*paramBinding)) {
          return true;
        }
        if ((paramBinding->typeName != "array" && paramBinding->typeName != "vector") ||
            paramBinding->typeTemplateArg.empty()) {
          return false;
        }
        elemTypeOut = paramBinding->typeTemplateArg;
        return true;
      }
      auto it = locals.find(target.name());
      if (it == locals.end()) {
        return false;
      }
      if (resolveReference(it->second)) {
        return true;
      }
      if ((it->second.typeName != "array" && it->second.typeName != "vector") ||
          it->second.typeTemplateArg.empty()) {
        return false;
      }
      elemTypeOut = it->second.typeTemplateArg;
      return true;
    }
    if (target.kind() == Expr::Kind::Call) {
      std::string collectionTypePath;
      if (nameResolver_.resolveCallCollectionTypePath(target, params, locals, collectionTypePath) &&
          (collection_helpers::isCollectionFamilyRoot(
               collectionTypePath, collection_helpers::CollectionFamily::Array) ||
           collection_helpers::isCollectionFamilyRoot(
               collectionTypePath, collection_helpers::CollectionFamily::Vector))) {
        std::vector<std::string> templateArgs;
        const std::string expectedBase = collection_helpers::isCollectionFamilyRoot(collectionTypePath, collection_helpers::CollectionFamily::Array) ? "array" : "vector";
        if (nameResolver_.resolveCallCollectionTemplateArgs(
                target, expectedBase, params, locals, templateArgs) &&
            templateArgs.size() == 1) {
          elemTypeOut = templateArgs.front();
          return true;
        }
      }
      std::string collection;
      if (state_.defMap.find(nameResolver_.resolveCalleePath(target)) != state_.defMap.end()) {
        return false;
      }
      if (getBuiltinCollectionName(target, collection) &&
          (collection == "array" || collection == "vector") && target.templateArgs().size() == 1) {
        elemTypeOut = target.templateArgs().front();
        return true;
      }
    }
    return false;
  };
  auto resolveKeyValueValueType = [&](const Expr &target, std::string &valueTypeOut) -> bool {
    valueTypeOut.clear();
    if (target.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, target.name())) {
        std::string ignoredKeyType;
        return extractKeyValueCollectionTypes(*paramBinding, ignoredKeyType, valueTypeOut);
      }
      auto it = locals.find(target.name());
      if (it == locals.end()) {
        return false;
      }
      std::string ignoredKeyType;
      return extractKeyValueCollectionTypes(it->second, ignoredKeyType, valueTypeOut);
    }
    if (target.kind() == Expr::Kind::Call) {
      auto defIt = state_.defMap.find(nameResolver_.resolveCalleePath(target));
      if (defIt != state_.defMap.end() && defIt->second) {
        auto extractKeyValueValueTypeFromReturn = [&](const std::string &typeName) -> bool {
          std::string normalizedType = normalizeBindingTypeName(typeName);
          while (true) {
            std::string base;
            std::string arg;
            if (!splitTemplateTypeName(normalizedType, base, arg)) {
              return false;
            }
            const std::string normalizedBase = normalizeBindingTypeName(base);
            if (isUnspecializedExperimentalKeyValueBackingBaseForPrintability(normalizedBase)) {
              return false;
            }
            if (isKeyValueCollectionTypeName(normalizedBase)) {
              std::vector<std::string> args;
              if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 2) {
                return false;
              }
              valueTypeOut = args[1];
              return true;
            }
            if (base == "Reference" || base == "Pointer") {
              std::vector<std::string> args;
              if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
                return false;
              }
              normalizedType = normalizeBindingTypeName(args.front());
              continue;
            }
            return false;
          }
        };
        for (const auto &transform : defIt->second->transforms) {
          if (transform.name != "return" || transform.templateArgs.size() != 1) {
            continue;
          }
          return extractKeyValueValueTypeFromReturn(transform.templateArgs.front());
        }
        return false;
      }
      std::string collection;
      if (!getBuiltinCollectionName(target, collection) || collection != "map" ||
          target.templateArgs().size() != 2) {
        return false;
      }
      valueTypeOut = target.templateArgs()[1];
      return true;
    }
    return false;
  };
  isStringExprRef =
      [&](const Expr &candidate,
          const std::unordered_map<std::string, BindingInfo> &candidateLocals) -> bool {
    if (candidate.kind() == Expr::Kind::StringLiteral) {
      return true;
    }
    if (candidate.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, candidate.name())) {
        return paramBinding->typeName == "string";
      }
      auto it = candidateLocals.find(candidate.name());
      return it != candidateLocals.end() && it->second.typeName == "string";
    }
    if (candidate.kind() == Expr::Kind::Call && isIfCall(candidate) &&
        candidate.args().size() == 3) {
      auto resolveEnvelopeValue = [&](const Expr &branchExpr,
                                      std::unordered_map<std::string, BindingInfo> &branchLocals,
                                      const Expr *&valueOut) -> bool {
        valueOut = nullptr;
        branchLocals = candidateLocals;
        if (branchExpr.kind() != Expr::Kind::Call || branchExpr.isBinding ||
            branchExpr.isMethodCall) {
          return false;
        }
        if (!branchExpr.args().empty() || !branchExpr.templateArgs().empty() ||
            hasNamedArguments(branchExpr.argNames())) {
          return false;
        }
        if (!branchExpr.hasBodyArguments && branchExpr.bodyArguments().empty()) {
          return false;
        }
        for (const auto &bodyExpr : branchExpr.bodyArguments()) {
          if (bodyExpr.isBinding) {
            BindingInfo info;
            std::optional<std::string> restrictType;
            if (!parseBindingInfo(bodyExpr,
                                  bodyExpr.namespacePrefix(),
                                  state_.structNames,
                                  nameResolver_.importAliases(),
                                  info,
                                  restrictType,
                                  diagnostics_.error(),
                                  &state_.sumNames)) {
              return false;
            }
            if (!hasExplicitBindingTypeTransform(bodyExpr) && bodyExpr.args().size() == 1) {
              (void)inference_.inferBindingTypeFromInitializer(
                  bodyExpr.args().front(), params, branchLocals, info, &bodyExpr);
            }
            inference_.insertLocalBinding(branchLocals, bodyExpr.name(), std::move(info));
            continue;
          }
          if (isReturnCall(bodyExpr) && bodyExpr.args().size() == 1) {
            valueOut = &bodyExpr.args().front();
          } else {
            valueOut = &bodyExpr;
          }
        }
        return valueOut != nullptr;
      };
      const Expr *thenValue = nullptr;
      const Expr *elseValue = nullptr;
      std::unordered_map<std::string, BindingInfo> thenLocals;
      std::unordered_map<std::string, BindingInfo> elseLocals;
      return resolveEnvelopeValue(candidate.args()[1], thenLocals, thenValue) &&
             resolveEnvelopeValue(candidate.args()[2], elseLocals, elseValue) &&
             isStringExprRef(*thenValue, thenLocals) && isStringExprRef(*elseValue, elseLocals);
    }
    if (nameResolver_.isStringExprForArgumentValidation(candidate,
                                                        builtinCollectionDispatchResolvers)) {
      return true;
    }
    if (candidate.kind() == Expr::Kind::Call) {
      const std::string resolvedPath = nameResolver_.resolveCalleePath(candidate);
      const bool treatAsBuiltinAccess =
          state_.defMap.find(resolvedPath) == state_.defMap.end() ||
          isStdNamespacedVectorCompatibilityHelperPath(resolvedPath, "at") ||
          isStdNamespacedVectorCompatibilityHelperPath(resolvedPath, "at_unsafe") ||
          isCanonicalKeyValueHelperResolvedPath(resolvedPath, "at") ||
          isCanonicalKeyValueHelperResolvedPath(resolvedPath, "at_unsafe");
      std::string accessName;
      if (treatAsBuiltinAccess && getBuiltinArrayAccessName(candidate, accessName) &&
          candidate.args().size() == 2) {
        std::string elemType;
        if (resolveArrayTarget(candidate.args().front(), elemType) &&
            normalizeBindingTypeName(elemType) == "string") {
          return true;
        }
        std::string keyValueValueType;
        if (resolveKeyValueValueType(candidate.args().front(), keyValueValueType) &&
            normalizeBindingTypeName(keyValueValueType) == "string") {
          return true;
        }
      }
      std::string inferredTypeText;
      if (inference_.inferQueryExprTypeText(candidate, params, candidateLocals, inferredTypeText) &&
          normalizeBindingTypeName(inferredTypeText) == "string") {
        return true;
      }
      if (inference_.inferExprReturnKind(candidate, params, candidateLocals) ==
          ReturnKind::String) {
        return true;
      }
    }
    return false;
  };
  if (arg.kind() == Expr::Kind::StringLiteral) {
    return true;
  }
  if (arg.kind() == Expr::Kind::Name) {
    if (const BindingInfo *paramBinding = findParamBinding(params, arg.name())) {
      return paramBinding->typeName == "string";
    }
    auto it = locals.find(arg.name());
    return it != locals.end() && it->second.typeName == "string";
  }
  return isStringExprRef(arg, locals);
}

bool TypeCheckerStatements::isPrintableStatementExpr(
    const Expr &arg,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals) {
  if (isStringStatementExpr(arg, params, locals)) {
    return true;
  }
  ReturnKind kind = inference_.inferExprReturnKind(arg, params, locals);
  if (kind == ReturnKind::Int || kind == ReturnKind::Int64 || (kind == ReturnKind::UInt64 || kind == ReturnKind::UInt8) || kind == ReturnKind::Bool) {
    return true;
  }
  if (kind == ReturnKind::String) {
    return true;
  }
  if (kind == ReturnKind::Void || kind == ReturnKind::Array) {
    return false;
  }
  // A method of a collection that a struct field holds (`bag.items.count()`) has no return kind above; the type a
  // binding from the same call gets says what it yields.
  if (arg.kind() == Expr::Kind::Call && !isPointerLikeExpr(arg, params, locals)) {
    BindingInfo inferred;
    if (inference_.inferBindingTypeFromInitializer(arg, params, locals, inferred)) {
      const ReturnKind inferredKind = returnKindForStatementBinding(inferred);
      if (inferredKind == ReturnKind::Int || inferredKind == ReturnKind::Int64 ||
          inferredKind == ReturnKind::UInt64 || inferredKind == ReturnKind::UInt8 ||
          inferredKind == ReturnKind::Bool || inferredKind == ReturnKind::String) {
        return true;
      }
    }
  }
  if (arg.kind() == Expr::Kind::Name) {
    if (const BindingInfo *paramBinding = findParamBinding(params, arg.name())) {
      ReturnKind paramKind = returnKindForStatementBinding(*paramBinding);
      return paramKind == ReturnKind::Int || paramKind == ReturnKind::Int64 || (paramKind == ReturnKind::UInt64 || paramKind == ReturnKind::UInt8) ||
             paramKind == ReturnKind::Bool;
    }
    auto it = locals.find(arg.name());
    if (it != locals.end()) {
      ReturnKind localKind = returnKindForStatementBinding(it->second);
      return localKind == ReturnKind::Int || localKind == ReturnKind::Int64 || (localKind == ReturnKind::UInt64 || localKind == ReturnKind::UInt8) ||
             localKind == ReturnKind::Bool;
    }
  }
  if (isPointerLikeExpr(arg, params, locals)) {
    return false;
  }
  if (arg.kind() == Expr::Kind::Call) {
    std::string builtinName;
    if (state_.defMap.find(nameResolver_.resolveCalleePath(arg)) == state_.defMap.end() &&
        getBuiltinCollectionName(arg, builtinName)) {
      return false;
    }
  }
  return false;
}

} // namespace primec::semantics
