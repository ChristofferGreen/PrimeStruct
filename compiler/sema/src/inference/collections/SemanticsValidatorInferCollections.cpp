#include "typecheck/NameResolver.h"

#include <array>
#include <cctype>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string_view>
#include <unordered_set>
#include <utility>

#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {

BuiltinCollectionDispatchResolvers NameResolver::makeBuiltinCollectionDispatchResolvers(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const BuiltinCollectionDispatchResolverAdapters &adapters) {
  // The resolvers outlive this call (and a defaulted `adapters` argument does not), but many closures below need
  // the adapters: they share one copy instead of each closure cloning the adapters' std::function members.
  const std::shared_ptr<const BuiltinCollectionDispatchResolverAdapters> sharedAdapters =
      std::make_shared<const BuiltinCollectionDispatchResolverAdapters>(adapters);
  auto extractWrappedPointeeType = [&](const std::string &typeText,
                                       std::string &pointeeTypeOut) -> bool {
    pointeeTypeOut.clear();
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(normalizeBindingTypeName(typeText), base, argText)) {
      return false;
    }
    base = normalizeBindingTypeName(base);
    if (base != "Reference" && base != "Pointer") {
      return false;
    }
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
      return false;
    }
    pointeeTypeOut = args.front();
    return !pointeeTypeOut.empty();
  };
  auto extractCollectionElementType = [&](const std::string &typeText,
                                          const std::string &expectedBase,
                                          std::string &elemTypeOut) -> bool {
    elemTypeOut.clear();
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(normalizeBindingTypeName(typeText), base, argText)) {
      return false;
    }
    base = normalizeBindingTypeName(base);
    if (base != expectedBase) {
      return false;
    }
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
      return false;
    }
    elemTypeOut = args.front();
    return true;
  };
  auto extractExperimentalKeyValueFieldTypes = [this](const BindingInfo &binding,
                                                      std::string &keyTypeOut,
                                                      std::string &valueTypeOut) -> bool {
    auto extractFromTypeText = [&](std::string normalizedType) -> bool {
      while (true) {
        std::string base;
        std::string argText;
        if (splitTemplateTypeName(normalizedType, base, argText) && !base.empty()) {
          base = normalizeBindingTypeName(base);
          if (base == "Reference" || base == "Pointer") {
            std::vector<std::string> args;
            if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
              return false;
            }
            normalizedType = normalizeBindingTypeName(args.front());
            continue;
          }
          if (isUnspecializedExperimentalKeyValueBackingTypeName(base)) {
            std::vector<std::string> args;
            if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 2) {
              return false;
            }
            keyTypeOut = args[0];
            valueTypeOut = args[1];
            return true;
          }
        }

        std::string resolvedPath = normalizedType;
        if (!resolvedPath.empty() && resolvedPath.front() != '/') {
          resolvedPath.insert(resolvedPath.begin(), '/');
        }
        std::string normalizedResolvedPath = normalizeBindingTypeName(resolvedPath);
        if (!normalizedResolvedPath.empty() && normalizedResolvedPath.front() == '/') {
          normalizedResolvedPath.erase(normalizedResolvedPath.begin());
        }
        if (!isQualifiedExperimentalKeyValueBackingTypeName(normalizedResolvedPath)) {
          return false;
        }
        auto defIt = state_.defMap.find(resolvedPath);
        if (defIt == state_.defMap.end() || !defIt->second) {
          return false;
        }
        std::string keysElementType;
        std::string payloadsElementType;
        for (const auto &fieldExpr : defIt->second->statements) {
          if (!fieldExpr.isBinding) {
            continue;
          }
          BindingInfo fieldBinding;
          std::optional<std::string> restrictType;
          std::string parseError;
          if (!parseBindingInfo(fieldExpr,
                                defIt->second->namespacePrefix,
                                state_.structNames,
                                importAliases_,
                                fieldBinding,
                                restrictType,
                                parseError)) {
            continue;
          }
          std::string vectorElementType;
          if (normalizeBindingTypeName(fieldBinding.typeName) == "vector" &&
              !fieldBinding.typeTemplateArg.empty()) {
            std::vector<std::string> fieldArgs;
            if (!splitTopLevelTemplateArgs(fieldBinding.typeTemplateArg, fieldArgs) ||
                fieldArgs.size() != 1) {
              continue;
            }
            vectorElementType = fieldArgs.front();
          } else if (!extractCollectionVectorElementType(fieldBinding, vectorElementType)) {
            continue;
          }
          if (fieldExpr.name() == "keys") {
            keysElementType = vectorElementType;
          } else if (fieldExpr.name() == "payloads") {
            payloadsElementType = vectorElementType;
          }
        }
        if (keysElementType.empty() || payloadsElementType.empty()) {
          return false;
        }
        keyTypeOut = keysElementType;
        valueTypeOut = payloadsElementType;
        return true;
      }
    };

    keyTypeOut.clear();
    valueTypeOut.clear();
    if (extractInferredKeyValueConstructorResultTypes(binding, keyTypeOut, valueTypeOut)) {
      return true;
    }
    if (binding.typeTemplateArg.empty()) {
      return extractFromTypeText(normalizeBindingTypeName(binding.typeName));
    }
    return extractFromTypeText(
        normalizeBindingTypeName(binding.typeName + "<" + binding.typeTemplateArg + ">"));
  };
  auto extractAnyKeyValueTypes =
      [extractExperimentalKeyValueFieldTypes](
          const BindingInfo &binding, std::string &keyTypeOut, std::string &valueTypeOut) -> bool {
    return extractKeyValueCollectionTypes(binding, keyTypeOut, valueTypeOut) ||
           extractExperimentalKeyValueFieldTypes(binding, keyTypeOut, valueTypeOut);
  };
  auto resolveBindingTarget = [=, &params, &locals](const Expr &target,
                                                    BindingInfo &bindingOut) -> bool {
    if (target.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, target.name())) {
        bindingOut = *paramBinding;
        return true;
      }
      auto it = locals.find(target.name());
      if (it != locals.end()) {
        bindingOut = it->second;
        return true;
      }
    }
    return sharedAdapters->resolveBindingTarget != nullptr &&
           sharedAdapters->resolveBindingTarget(target, bindingOut);
  };
  auto resolveMethodOwnerPath = [=, this](const std::string &typeText,
                                          const std::string &typeNamespace) -> std::string {
    std::string normalizedType = normalizeBindingTypeName(unwrapReferencePointerTypeText(typeText));
    if (normalizedType.empty()) {
      return {};
    }
    std::string base;
    std::string argText;
    if (splitTemplateTypeName(normalizedType, base, argText)) {
      const std::string normalizedBase = normalizeBindingTypeName(base);
      if (!normalizedBase.empty()) {
        normalizedType = normalizedBase;
      }
    }
    if (normalizedType.empty() || !normalizeCollectionTypePath(normalizedType).empty()) {
      return {};
    }
    if (normalizedType.front() == '/') {
      if (state_.structNames.count(normalizedType) > 0 || state_.defMap.count(normalizedType) > 0) {
        return normalizedType;
      }
    } else {
      const std::string rootPath = "/" + normalizedType;
      if (state_.structNames.count(rootPath) > 0 || state_.defMap.count(rootPath) > 0) {
        return rootPath;
      }
      auto importIt = importAliases_.find(normalizedType);
      if (importIt != importAliases_.end()) {
        return importIt->second;
      }
    }
    std::string resolvedType =
        resolveStructTypePath(normalizedType, typeNamespace, state_.structNames);
    if (resolvedType.empty()) {
      resolvedType = resolveTypePath(normalizedType, typeNamespace);
    }
    return resolvedType;
  };
  auto inferCallBinding = [=, &params, &locals, this](const Expr &target,
                                                      BindingInfo &bindingOut) -> bool {
    if (target.kind() != Expr::Kind::Call) {
      return false;
    }
    if (sharedAdapters->inferCallBinding != nullptr &&
        sharedAdapters->inferCallBinding(target, bindingOut)) {
      return true;
    }
    auto inferResolvedDefinitionBinding = [&](const std::string &resolvedPath) -> bool {
      auto defIt = state_.defMap.find(resolvedPath);
      return defIt != state_.defMap.end() && defIt->second != nullptr &&
             host_.inferDefinitionReturnBinding(*defIt->second, bindingOut);
    };
    if (inferResolvedDefinitionBinding(resolveCalleePath(target))) {
      return true;
    }
    if (!target.isMethodCall || target.args().empty() || target.name().empty()) {
      return false;
    }
    BindingInfo receiverBinding;
    if (!resolveBindingTarget(target.args().front(), receiverBinding)) {
      return false;
    }
    std::string methodName = target.name();
    if (!methodName.empty() && methodName.front() == '/') {
      methodName.erase(methodName.begin());
    }
    if (methodName.empty()) {
      return false;
    }
    std::string resolvedMethodTarget;
    bool isBuiltinMethod = false;
    if (resolveMethodTarget(params,
                            locals,
                            target.namespacePrefix(),
                            target.args().front(),
                            target.name(),
                            resolvedMethodTarget,
                            isBuiltinMethod) &&
        inferResolvedDefinitionBinding(resolvedMethodTarget)) {
      return true;
    }
    const std::string ownerPath = resolveMethodOwnerPath(bindingTypeText(receiverBinding),
                                                         target.args().front().namespacePrefix());
    return !ownerPath.empty() && inferResolvedDefinitionBinding(ownerPath + "/" + methodName);
  };
  auto resolveArrayLikeBinding = [](const BindingInfo &binding, std::string &elemTypeOut) -> bool {
    elemTypeOut.clear();
    auto resolveReference = [&](const BindingInfo &candidate) -> bool {
      if (candidate.typeName != "Reference" || candidate.typeTemplateArg.empty()) {
        return false;
      }
      std::string base;
      std::string arg;
      if (!splitTemplateTypeName(candidate.typeTemplateArg, base, arg) ||
          normalizeBindingTypeName(base) != "array") {
        return false;
      }
      std::vector<std::string> args;
      if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
        return false;
      }
      elemTypeOut = args.front();
      return true;
    };
    if (resolveReference(binding)) {
      return true;
    }
    if ((binding.typeName != "array" && binding.typeName != "vector") ||
        binding.typeTemplateArg.empty()) {
      return false;
    }
    elemTypeOut = binding.typeTemplateArg;
    return true;
  };
  auto resolveVectorBinding = [this](const BindingInfo &binding, std::string &elemTypeOut) -> bool {
    elemTypeOut.clear();
    if (binding.typeName != "vector" || binding.typeTemplateArg.empty()) {
      const std::string normalizedType = normalizeBindingTypeName(binding.typeName);
      if (normalizedType == "Reference" || normalizedType == "Pointer") {
        return false;
      }
      return extractCollectionVectorElementType(binding, elemTypeOut);
    }
    elemTypeOut = binding.typeTemplateArg;
    return true;
  };
  auto resolveSoaVectorBinding = [this](const BindingInfo &binding,
                                        std::string &elemTypeOut) -> bool {
    elemTypeOut.clear();
    if (binding.typeName != "soa" || binding.typeTemplateArg.empty()) {
      const std::string normalizedType = normalizeBindingTypeName(binding.typeName);
      if (normalizedType == "Reference" || normalizedType == "Pointer") {
        return false;
      }
      return extractExperimentalSoaVectorElementType(binding, elemTypeOut);
    }
    elemTypeOut = binding.typeTemplateArg;
    return true;
  };
  auto resolveKeyValueBinding = [extractAnyKeyValueTypes](const BindingInfo &binding,
                                                          std::string &keyTypeOut,
                                                          std::string &valueTypeOut) -> bool {
    return extractAnyKeyValueTypes(binding, keyTypeOut, valueTypeOut);
  };
  auto isDirectKeyValueConstructorCall = [this](const Expr &candidate) {
    if (candidate.kind() != Expr::Kind::Call || candidate.isBinding || candidate.isMethodCall) {
      return false;
    }
    return isResolvedPublishedKeyValueConstructorPath(resolveCalleePath(candidate));
  };

  auto state = std::make_shared<BuiltinCollectionDispatchResolvers>();
  const std::weak_ptr<BuiltinCollectionDispatchResolvers> weakState = state;

  state->resolveArgsPackAccessTarget = [=, &params, &locals](const Expr &target,
                                                             std::string &elemType) -> bool {
    elemType.clear();
    auto resolveBinding = [&](const BindingInfo &binding) {
      return getArgsPackElementType(binding, elemType);
    };
    if (target.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, target.name())) {
        return resolveBinding(*paramBinding);
      }
      auto it = locals.find(target.name());
      if (it != locals.end()) {
        return resolveBinding(it->second);
      }
    }
    return false;
  };
  state->resolveIndexedArgsPackElementType =
      [=, &params, &locals, this](const Expr &target, std::string &elemTypeOut) -> bool {
    elemTypeOut.clear();
    std::string accessName;
    if (target.kind() != Expr::Kind::Call || !getBuiltinArrayAccessName(target, accessName) ||
        target.args().size() != 2) {
      return false;
    }
    const Expr *accessReceiver = resolveBuiltinAccessReceiverExpr(target);
    if (accessReceiver == nullptr || accessReceiver->kind() != Expr::Kind::Name) {
      return false;
    }
    auto resolveBinding = [&](const BindingInfo &binding) {
      return getArgsPackElementType(binding, elemTypeOut);
    };
    if (const BindingInfo *paramBinding = findParamBinding(params, accessReceiver->name())) {
      return resolveBinding(*paramBinding);
    }
    auto it = locals.find(accessReceiver->name());
    return it != locals.end() && resolveBinding(it->second);
  };
  state->resolveDereferencedIndexedArgsPackElementType = [=](const Expr &target,
                                                             std::string &elemTypeOut) -> bool {
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> lockedState = weakState.lock();
    if (!lockedState) {
      return false;
    }
    elemTypeOut.clear();
    if (!isSimpleCallName(target, "dereference") || target.args().size() != 1) {
      return false;
    }
    std::string wrappedType;
    if (!lockedState->resolveIndexedArgsPackElementType(target.args().front(), wrappedType)) {
      return false;
    }
    return extractWrappedPointeeType(wrappedType, elemTypeOut);
  };
  state->resolveWrappedIndexedArgsPackElementType = [=](const Expr &target,
                                                        std::string &elemTypeOut) -> bool {
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> lockedState = weakState.lock();
    if (!lockedState) {
      return false;
    }
    elemTypeOut.clear();
    std::string wrappedType;
    if (!lockedState->resolveIndexedArgsPackElementType(target, wrappedType)) {
      return false;
    }
    return extractWrappedPointeeType(wrappedType, elemTypeOut);
  };
  state->resolveArrayTarget = [=, &params, &locals, this](const Expr &target,
                                                          std::string &elemType) -> bool {
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> lockedState = weakState.lock();
    if (!lockedState) {
      return false;
    }
    BindingInfo binding;
    if (resolveBindingTarget(target, binding)) {
      return resolveArrayLikeBinding(binding, elemType);
    }
    if (target.kind() == Expr::Kind::Call) {
      std::string indexedElemType;
      if (lockedState->resolveIndexedArgsPackElementType(target, indexedElemType) &&
          (extractCollectionElementType(indexedElemType, "array", elemType) ||
           extractCollectionElementType(indexedElemType, "vector", elemType))) {
        return true;
      }
      if (lockedState->resolveWrappedIndexedArgsPackElementType(target, indexedElemType) &&
          (extractCollectionElementType(indexedElemType, "array", elemType) ||
           extractCollectionElementType(indexedElemType, "vector", elemType))) {
        return true;
      }
      if (lockedState->resolveDereferencedIndexedArgsPackElementType(target, indexedElemType) &&
          (extractCollectionElementType(indexedElemType, "array", elemType) ||
           extractCollectionElementType(indexedElemType, "vector", elemType))) {
        return true;
      }
      std::string collectionTypePath;
      if (resolveCallCollectionTypePath(target, params, locals, collectionTypePath) &&
          (collection_helpers::isCollectionFamilyRoot(
               collectionTypePath, collection_helpers::CollectionFamily::Array) ||
           collection_helpers::isCollectionFamilyRoot(
               collectionTypePath, collection_helpers::CollectionFamily::Vector))) {
        std::vector<std::string> args;
        const std::string expectedBase =
            collection_helpers::isCollectionFamilyRoot(collectionTypePath,
                                                       collection_helpers::CollectionFamily::Vector)
                ? "vector"
                : "array";
        if (resolveCallCollectionTemplateArgs(target, expectedBase, params, locals, args) &&
            args.size() == 1) {
          elemType = args.front();
          return true;
        }
        std::string collectionName;
        if (getBuiltinCollectionName(target, collectionName) &&
            (collectionName == "array" || collectionName == "vector") &&
            target.templateArgs().size() == 1) {
          elemType = target.templateArgs().front();
          return true;
        }
        return false;
      }
    }
    return false;
  };
  state->resolveVectorTarget = [=, &params, &locals, this](const Expr &target,
                                                           std::string &elemType) -> bool {
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> lockedState = weakState.lock();
    if (!lockedState) {
      return false;
    }
    auto extractBindingFromTypeText = [&](const std::string &typeText, BindingInfo &bindingOut) {
      const std::string normalizedType = normalizeBindingTypeName(typeText);
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizedType, base, argText)) {
        bindingOut.typeName = normalizeBindingTypeName(base);
        bindingOut.typeTemplateArg = argText;
      } else {
        bindingOut.typeName = normalizedType;
        bindingOut.typeTemplateArg.clear();
      }
    };
    BindingInfo binding;
    if (resolveBindingTarget(target, binding)) {
      return resolveVectorBinding(binding, elemType);
    }
    if (target.kind() == Expr::Kind::Call) {
      std::string indexedElemType;
      if (lockedState->resolveIndexedArgsPackElementType(target, indexedElemType) &&
          extractCollectionElementType(indexedElemType, "vector", elemType)) {
        return true;
      }
      if (lockedState->resolveWrappedIndexedArgsPackElementType(target, indexedElemType) &&
          extractCollectionElementType(indexedElemType, "vector", elemType)) {
        return true;
      }
      if (lockedState->resolveDereferencedIndexedArgsPackElementType(target, indexedElemType) &&
          extractCollectionElementType(indexedElemType, "vector", elemType)) {
        return true;
      }
      std::string collectionTypePath;
      if (resolveCallCollectionTypePath(target, params, locals, collectionTypePath) &&
          collection_helpers::isCollectionFamilyRoot(
              collectionTypePath, collection_helpers::CollectionFamily::Vector)) {
        std::vector<std::string> args;
        if (resolveCallCollectionTemplateArgs(target, "vector", params, locals, args) &&
            args.size() == 1) {
          elemType = args.front();
          return true;
        }
        std::string collectionName;
        if (getBuiltinCollectionName(target, collectionName) && collectionName == "vector" &&
            target.templateArgs().size() == 1) {
          elemType = target.templateArgs().front();
          return true;
        }
        return false;
      }
      const std::string resolvedTarget = resolveCalleePath(target);
      const bool matchesSoaToAosTarget =
          ((target.isMethodCall && target.name() == collection_helpers::kToAos) ||
           (!target.isMethodCall && isSimpleCallName(target, collection_helpers::kToAos))) ||
          isCanonicalStdlibSoaHelperPath(resolvedTarget, collection_helpers::kToAos);
      const bool matchesBorrowedSoaToAosTarget =
          ((target.isMethodCall && target.name() == collection_helpers::kToAosRef) ||
           (!target.isMethodCall && isSimpleCallName(target, collection_helpers::kToAosRef))) ||
          isCanonicalStdlibSoaHelperPath(resolvedTarget, collection_helpers::kToAosRef);
      if ((matchesSoaToAosTarget || matchesBorrowedSoaToAosTarget) && target.args().size() == 1) {
        return lockedState->resolveSoaVectorTarget(target.args().front(), elemType);
      }
    }
    if (inferCallBinding(target, binding)) {
      return resolveVectorBinding(binding, elemType);
    }
    std::string inferredTypeText;
    if (!host_.inferQueryExprTypeText(target, params, locals, inferredTypeText)) {
      return false;
    }
    BindingInfo inferredBinding;
    extractBindingFromTypeText(inferredTypeText, inferredBinding);
    return resolveVectorBinding(inferredBinding, elemType);
  };
  state->resolveCollectionVectorTarget =
      [=, &params, &locals, this](const Expr &target, std::string &elemTypeOut) -> bool {
    elemTypeOut.clear();
    auto extractBindingFromTypeText = [&](const std::string &typeText, BindingInfo &bindingOut) {
      const std::string normalizedType = normalizeBindingTypeName(typeText);
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizedType, base, argText)) {
        bindingOut.typeName = normalizeBindingTypeName(base);
        bindingOut.typeTemplateArg = argText;
      } else {
        bindingOut.typeName = normalizedType;
        bindingOut.typeTemplateArg.clear();
      }
    };
    BindingInfo binding;
    if (resolveBindingTarget(target, binding)) {
      return extractCollectionVectorElementType(binding, elemTypeOut);
    }
    if (target.kind() != Expr::Kind::Call) {
      return false;
    }
    if (inferCallBinding(target, binding) &&
        extractCollectionVectorElementType(binding, elemTypeOut)) {
      return true;
    }
    std::string inferredTypeText;
    if (!host_.inferQueryExprTypeText(target, params, locals, inferredTypeText)) {
      return false;
    }
    BindingInfo inferredBinding;
    extractBindingFromTypeText(inferredTypeText, inferredBinding);
    return extractCollectionVectorElementType(inferredBinding, elemTypeOut);
  };
  state->resolveCollectionVectorValueTarget =
      [=, &params, &locals, this](const Expr &target, std::string &elemTypeOut) -> bool {
    auto extractValueBinding = [&](const BindingInfo &binding) {
      const std::string normalizedType = normalizeBindingTypeName(binding.typeName);
      if (normalizedType == "Reference" || normalizedType == "Pointer") {
        return false;
      }
      return extractCollectionVectorElementType(binding, elemTypeOut);
    };
    auto extractBindingFromTypeText = [&](const std::string &typeText, BindingInfo &bindingOut) {
      const std::string normalizedType = normalizeBindingTypeName(typeText);
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizedType, base, argText)) {
        bindingOut.typeName = normalizeBindingTypeName(base);
        bindingOut.typeTemplateArg = argText;
      } else {
        bindingOut.typeName = normalizedType;
        bindingOut.typeTemplateArg.clear();
      }
    };
    elemTypeOut.clear();
    BindingInfo binding;
    if (resolveBindingTarget(target, binding)) {
      return extractValueBinding(binding);
    }
    if (target.kind() != Expr::Kind::Call) {
      return false;
    }
    if (inferCallBinding(target, binding) && extractValueBinding(binding)) {
      return true;
    }
    std::string inferredTypeText;
    if (!host_.inferQueryExprTypeText(target, params, locals, inferredTypeText)) {
      return false;
    }
    BindingInfo inferredBinding;
    extractBindingFromTypeText(inferredTypeText, inferredBinding);
    return extractValueBinding(inferredBinding);
  };
  state->resolveSoaVectorTarget = [=, &params, &locals, this](const Expr &target,
                                                              std::string &elemType) -> bool {
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> lockedState = weakState.lock();
    if (!lockedState) {
      return false;
    }
    auto extractBindingFromTypeText = [&](const std::string &typeText, BindingInfo &bindingOut) {
      const std::string normalizedType = normalizeBindingTypeName(typeText);
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizedType, base, argText)) {
        bindingOut.typeName = normalizeBindingTypeName(base);
        bindingOut.typeTemplateArg = argText;
      } else {
        bindingOut.typeName = normalizedType;
        bindingOut.typeTemplateArg.clear();
      }
    };
    auto resolveDirectReceiver = [&](const Expr &candidate, std::string &elemTypeOut) -> bool {
      BindingInfo binding;
      return resolveBindingTarget(candidate, binding) &&
             resolveSoaVectorBinding(binding, elemTypeOut);
    };
    if (resolveSoaVectorOrExperimentalBorrowedReceiver(
            target, params, locals, resolveDirectReceiver, elemType)) {
      return true;
    }
    if (target.kind() == Expr::Kind::Call) {
      std::string indexedElemType;
      if (lockedState->resolveIndexedArgsPackElementType(target, indexedElemType) &&
          extractCollectionElementType(indexedElemType, "soa", elemType)) {
        return true;
      }
      if (lockedState->resolveWrappedIndexedArgsPackElementType(target, indexedElemType) &&
          extractCollectionElementType(indexedElemType, "soa", elemType)) {
        return true;
      }
      if (lockedState->resolveDereferencedIndexedArgsPackElementType(target, indexedElemType) &&
          extractCollectionElementType(indexedElemType, "soa", elemType)) {
        return true;
      }
      std::string collectionTypePath;
      if (resolveCallCollectionTypePath(target, params, locals, collectionTypePath) &&
          collection_helpers::isCollectionFamilyRoot(collectionTypePath,
                                                     collection_helpers::CollectionFamily::Soa)) {
        std::vector<std::string> args;
        if (resolveCallCollectionTemplateArgs(target, "soa", params, locals, args) &&
            args.size() == 1) {
          elemType = args.front();
          return true;
        }
      }
      if (((!target.isMethodCall && isSimpleCallName(target, "to_soa")) ||
           resolveCalleePath(target) == "/to_soa") &&
          target.args().size() == 1) {
        return lockedState->resolveVectorTarget(target.args().front(), elemType);
      }
    }
    std::string inferredTypeText;
    if (!host_.inferQueryExprTypeText(target, params, locals, inferredTypeText)) {
      return false;
    }
    BindingInfo inferredBinding;
    extractBindingFromTypeText(inferredTypeText, inferredBinding);
    return resolveSoaVectorBinding(inferredBinding, elemType);
  };
  populateBuiltinCollectionDispatchBufferAndMapResolvers(params,
                                                         locals,
                                                         state,
                                                         resolveBindingTarget,
                                                         inferCallBinding,
                                                         resolveKeyValueBinding,
                                                         extractExperimentalKeyValueFieldTypes,
                                                         isDirectKeyValueConstructorCall);
  const auto isDirectCanonicalVectorAccessCallOnBuiltinReceiver =
      [=](const Expr &candidate, size_t &receiverIndexOut) -> bool {
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> lockedState = weakState.lock();
    if (!lockedState) {
      return false;
    }
    receiverIndexOut = 0;
    if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall ||
        candidate.name().empty()) {
      return false;
    }
    std::string normalized = candidate.name();
    if (!normalized.empty() && normalized.front() == '/') {
      normalized.erase(normalized.begin());
    }
    const std::string atPath =
        std::string(trimLeadingSlash(canonicalVectorCompatibilityHelperPathOrFallback("at")));
    const std::string atUnsafePath = std::string(
        trimLeadingSlash(canonicalVectorCompatibilityHelperPathOrFallback("at_unsafe")));
    if (normalized != atPath && normalized != atUnsafePath) {
      return false;
    }
    if (candidate.args().empty()) {
      return false;
    }
    if (hasNamedArguments(candidate.argNames())) {
      bool foundValues = false;
      for (size_t i = 0; i < candidate.args().size(); ++i) {
        if (i < candidate.argNames().size() && candidate.argNames()[i].has_value() &&
            *candidate.argNames()[i] == "values") {
          receiverIndexOut = i;
          foundValues = true;
          break;
        }
      }
      if (!foundValues) {
        receiverIndexOut = 0;
      }
    }
    if (receiverIndexOut >= candidate.args().size()) {
      return false;
    }
    std::string elemType;
    return lockedState->resolveArgsPackAccessTarget(candidate.args()[receiverIndexOut], elemType) ||
           lockedState->resolveVectorTarget(candidate.args()[receiverIndexOut], elemType) ||
           lockedState->resolveArrayTarget(candidate.args()[receiverIndexOut], elemType) ||
           lockedState->resolveStringTarget(candidate.args()[receiverIndexOut]);
  };
  populateBuiltinCollectionDispatchStringResolver(
      params,
      locals,
      state,
      resolveBindingTarget,
      isDirectCanonicalVectorAccessCallOnBuiltinReceiver);

  // The returned resolvers forward to the shared state's closures (kept alive by resolverStateKeepAlive) rather than
  // cloning each of them: a forwarder holds two pointers, so it never allocates.
  BuiltinCollectionDispatchResolvers *const rawState = state.get();
  auto forward = [rawState](auto member) {
    return [rawState, member](auto &&...callArgs) -> bool {
      return (rawState->*member)(std::forward<decltype(callArgs)>(callArgs)...);
    };
  };
  BuiltinCollectionDispatchResolvers resolvers{
      forward(&BuiltinCollectionDispatchResolvers::resolveIndexedArgsPackElementType),
      forward(&BuiltinCollectionDispatchResolvers::resolveDereferencedIndexedArgsPackElementType),
      forward(&BuiltinCollectionDispatchResolvers::resolveWrappedIndexedArgsPackElementType),
      forward(&BuiltinCollectionDispatchResolvers::resolveArgsPackAccessTarget),
      forward(&BuiltinCollectionDispatchResolvers::resolveArrayTarget),
      forward(&BuiltinCollectionDispatchResolvers::resolveVectorTarget),
      forward(&BuiltinCollectionDispatchResolvers::resolveCollectionVectorTarget),
      forward(&BuiltinCollectionDispatchResolvers::resolveCollectionVectorValueTarget),
      forward(&BuiltinCollectionDispatchResolvers::resolveSoaVectorTarget),
      forward(&BuiltinCollectionDispatchResolvers::resolveBufferTarget),
      forward(&BuiltinCollectionDispatchResolvers::resolveStringTarget),
      forward(&BuiltinCollectionDispatchResolvers::resolveMapTarget),
      forward(&BuiltinCollectionDispatchResolvers::resolveKeyValueTarget),
      forward(&BuiltinCollectionDispatchResolvers::resolveDirectKeyValueTarget),
      nullptr};
  resolvers.resolverStateKeepAlive = state;
  return resolvers;
}

} // namespace primec::semantics
