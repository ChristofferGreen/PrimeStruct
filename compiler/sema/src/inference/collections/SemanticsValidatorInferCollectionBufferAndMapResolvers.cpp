#include "typecheck/NameResolver.h"

#include <algorithm>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {

namespace {

bool isNonMapSoaConversionCall(
    const Expr &candidate, const std::function<std::string(const Expr &)> &resolveCalleePathFn) {
  if (candidate.kind() != Expr::Kind::Call || candidate.args().size() != 1) {
    return false;
  }
  if (isSimpleCallName(candidate, "to_soa") ||
      isSimpleCallName(candidate, collection_helpers::kToAos) ||
      isSimpleCallName(candidate, collection_helpers::kToAosRef)) {
    return true;
  }
  const std::string resolvedPath =
      canonicalizeLegacySoaToAosHelperPath(resolveCalleePathFn(candidate));
  return isLegacyOrCanonicalSoaHelperPath(resolvedPath, collection_helpers::kToAos) ||
         isLegacyOrCanonicalSoaHelperPath(resolvedPath, collection_helpers::kToAosRef);
}

} // namespace

void NameResolver::populateBuiltinCollectionDispatchBufferAndMapResolvers(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> &state,
    const std::function<bool(const Expr &, BindingInfo &)> &resolveBindingTarget,
    const std::function<bool(const Expr &, BindingInfo &)> &inferCallBinding,
    const std::function<bool(const BindingInfo &, std::string &, std::string &)>
        &resolveKeyValueBinding,
    const std::function<bool(const BindingInfo &, std::string &, std::string &)>
        &extractExperimentalKeyValueFieldTypes,
    const std::function<bool(const Expr &)> &isDirectKeyValueConstructorCall) {
  const std::weak_ptr<BuiltinCollectionDispatchResolvers> weakState = state;
  auto inferKeyValueConstructorArgTypes =
      [=, &params, &locals, this](
          const Expr &target, std::string &keyTypeOut, std::string &valueTypeOut) -> bool {
    keyTypeOut.clear();
    valueTypeOut.clear();
    if (target.kind() != Expr::Kind::Call || target.args().empty() ||
        target.args().size() % 2 != 0) {
      return false;
    }
    {
      // Entry-pack constructor arguments carry no key/value pairs to peek
      // at pairwise; bail so callers use the declared/derived map type.
      const StdlibSurfaceMetadata *entryMetadata = keyValueHelperSurfaceMetadataLocal();
      const auto isEntryConstructorArg = [&](const Expr &argExpr) {
        return entryMetadata != nullptr && argExpr.kind() == Expr::Kind::Call &&
               !argExpr.isMethodCall && !argExpr.name().empty() &&
               resolveStdlibSurfaceMemberName(*entryMetadata, argExpr.name()) == "entry";
      };
      if (std::all_of(target.args().begin(), target.args().end(), isEntryConstructorArg)) {
        return false;
      }
    }
    auto inferTypeText = [&](const Expr &arg, std::string &typeTextOut) {
      BindingInfo inferred;
      if (!host_.inferBindingTypeFromInitializer(arg, params, locals, inferred, nullptr) &&
          !tryInferBindingTypeFromInitializer(arg, params, locals, inferred, hasAnyMathImport())) {
        return false;
      }
      if (inferred.typeName.empty()) {
        return false;
      }
      typeTextOut = inferred.typeTemplateArg.empty()
                        ? inferred.typeName
                        : inferred.typeName + "<" + inferred.typeTemplateArg + ">";
      return true;
    };
    if (!inferTypeText(target.args()[0], keyTypeOut) ||
        !inferTypeText(target.args()[1], valueTypeOut)) {
      return false;
    }
    for (size_t i = 2; i + 1 < target.args().size(); i += 2) {
      std::string nextKeyType;
      std::string nextValueType;
      if (!inferTypeText(target.args()[i], nextKeyType) ||
          !inferTypeText(target.args()[i + 1], nextValueType) ||
          normalizeBindingTypeName(nextKeyType) != normalizeBindingTypeName(keyTypeOut) ||
          normalizeBindingTypeName(nextValueType) != normalizeBindingTypeName(valueTypeOut)) {
        keyTypeOut.clear();
        valueTypeOut.clear();
        return false;
      }
    }
    return true;
  };
  state->resolveBufferTarget = [=, &params, &locals](const Expr &target,
                                                     std::string &elemType) -> bool {
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> lockedState = weakState.lock();
    if (!lockedState) {
      return false;
    }
    auto resolveReferenceBufferType = [&](const std::string &typeName,
                                          const std::string &typeTemplateArg,
                                          std::string &elemTypeOut) -> bool {
      if ((typeName != "Reference" && typeName != "Pointer") || typeTemplateArg.empty()) {
        return false;
      }
      std::string base;
      std::string nestedArg;
      if (!splitTemplateTypeName(typeTemplateArg, base, nestedArg) ||
          normalizeBindingTypeName(base) != "Buffer" || nestedArg.empty()) {
        return false;
      }
      elemTypeOut = nestedArg;
      return true;
    };
    auto resolveArgsPackReferenceBufferType = [&](const std::string &typeName,
                                                  const std::string &typeTemplateArg,
                                                  std::string &elemTypeOut) -> bool {
      if (typeName != "args" || typeTemplateArg.empty()) {
        return false;
      }
      std::string base;
      std::string nestedArg;
      if (!splitTemplateTypeName(typeTemplateArg, base, nestedArg) ||
          (normalizeBindingTypeName(base) != "Reference" &&
           normalizeBindingTypeName(base) != "Pointer") ||
          nestedArg.empty()) {
        return false;
      }
      return resolveReferenceBufferType(base, nestedArg, elemTypeOut);
    };
    auto resolveIndexedArgsPackReferenceBuffer = [&](const Expr &targetExpr,
                                                     std::string &elemTypeOut) -> bool {
      std::string accessName;
      if (targetExpr.kind() != Expr::Kind::Call ||
          !getBuiltinArrayAccessName(targetExpr, accessName) || targetExpr.args().size() != 2 ||
          targetExpr.args().front().kind() != Expr::Kind::Name) {
        return false;
      }
      const std::string &targetName = targetExpr.args().front().name();
      if (const BindingInfo *paramBinding = findParamBinding(params, targetName)) {
        if (resolveArgsPackReferenceBufferType(
                paramBinding->typeName, paramBinding->typeTemplateArg, elemTypeOut)) {
          return true;
        }
      }
      auto it = locals.find(targetName);
      return it != locals.end() && resolveArgsPackReferenceBufferType(it->second.typeName,
                                                                      it->second.typeTemplateArg,
                                                                      elemTypeOut);
    };
    auto resolveIndexedArgsPackValueBuffer = [&](const Expr &targetExpr,
                                                 std::string &elemTypeOut) -> bool {
      std::string accessName;
      if (targetExpr.kind() != Expr::Kind::Call ||
          !getBuiltinArrayAccessName(targetExpr, accessName) || targetExpr.args().size() != 2 ||
          targetExpr.args().front().kind() != Expr::Kind::Name) {
        return false;
      }
      const std::string &targetName = targetExpr.args().front().name();
      auto resolveBinding = [&](const BindingInfo &binding) {
        std::string packElemType;
        std::string base;
        return getArgsPackElementType(binding, packElemType) &&
               splitTemplateTypeName(normalizeBindingTypeName(packElemType), base, elemTypeOut) &&
               normalizeBindingTypeName(base) == "Buffer";
      };
      if (const BindingInfo *paramBinding = findParamBinding(params, targetName)) {
        return resolveBinding(*paramBinding);
      }
      auto it = locals.find(targetName);
      return it != locals.end() && resolveBinding(it->second);
    };
    if (target.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, target.name())) {
        if (normalizeBindingTypeName(paramBinding->typeName) == "Buffer" &&
            !paramBinding->typeTemplateArg.empty()) {
          elemType = paramBinding->typeTemplateArg;
          return true;
        }
      }
      auto it = locals.find(target.name());
      if (it != locals.end()) {
        if (normalizeBindingTypeName(it->second.typeName) == "Buffer" &&
            !it->second.typeTemplateArg.empty()) {
          elemType = it->second.typeTemplateArg;
          return true;
        }
      }
      return false;
    }
    if (target.kind() == Expr::Kind::Call) {
      if (resolveIndexedArgsPackValueBuffer(target, elemType)) {
        return true;
      }
      if (isSimpleCallName(target, "dereference") && target.args().size() == 1) {
        const Expr &innerTarget = target.args().front();
        if (innerTarget.kind() == Expr::Kind::Name) {
          if (const BindingInfo *paramBinding = findParamBinding(params, innerTarget.name())) {
            if (resolveReferenceBufferType(
                    paramBinding->typeName, paramBinding->typeTemplateArg, elemType)) {
              return true;
            }
          }
          auto it = locals.find(innerTarget.name());
          if (it != locals.end() && resolveReferenceBufferType(it->second.typeName,
                                                               it->second.typeTemplateArg,
                                                               elemType)) {
            return true;
          }
        }
        if (resolveIndexedArgsPackReferenceBuffer(innerTarget, elemType)) {
          return true;
        }
      }
      if (isSimpleCallName(target, "buffer") && target.templateArgs().size() == 1) {
        elemType = target.templateArgs().front();
        return true;
      }
      if (isSimpleCallName(target, "upload") && target.args().size() == 1) {
        return lockedState->resolveArrayTarget(target.args().front(), elemType);
      }
    }
    return false;
  };
  state->resolveMapTarget = [=, &params, &locals, this](const Expr &target,
                                                        std::string &keyTypeOut,
                                                        std::string &valueTypeOut) -> bool {
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> lockedState = weakState.lock();
    if (!lockedState) {
      return false;
    }
    keyTypeOut.clear();
    valueTypeOut.clear();
    auto explicitCallPath = [](const Expr &candidate) -> std::string {
      if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall ||
          candidate.name().empty()) {
        return {};
      }
      if (candidate.name().front() == '/') {
        return candidate.name();
      }
      std::string prefix = candidate.namespacePrefix();
      if (!prefix.empty() && prefix.front() != '/') {
        prefix.insert(prefix.begin(), '/');
      }
      if (prefix.empty()) {
        return "/" + candidate.name();
      }
      return prefix + "/" + candidate.name();
    };
    auto hasRootKeyValueDefinitionFamily = [&]() {
      const std::string alias = mapCollectionAliasToken();
      if (alias.empty()) {
        return false;
      }
      const std::string rootedAlias = "/" + alias;
      if (state_.defMap.find(rootedAlias) != state_.defMap.end()) {
        return true;
      }
      const std::string rootedAliasOverloadPrefix = rootedAlias + "__";
      for (const auto &[path, defPtr] : state_.defMap) {
        (void)defPtr;
        if (path.rfind(rootedAliasOverloadPrefix, 0) == 0) {
          return true;
        }
      }
      return false;
    };
    if (target.kind() == Expr::Kind::Call) {
      const std::string resolvedTarget = resolveCalleePath(target);
      const std::string explicitTarget = explicitCallPath(target);
      if (isRootMapConstructorAliasPath(resolvedTarget) ||
          isRootMapConstructorAliasPath(explicitTarget)) {
        return false;
      }
    }
    // TODO-5300 round 4: once TODO-4683's pair-to-entries rewrite has
    // renamed `target.name` to its fully-qualified monomorph-specialized
    // path (e.g. the stdlib map module's `map__ov1__ta<hash>` overload
    // leaf), none of the
    // short-alias-spelling checks above recognize it any more. Rather than
    // widen those literal-text checks (which round 3 found regresses the
    // experimental-map receiver family elsewhere), recognize the rewritten
    // shape directly here: a call whose args are *all* `entry(key, value)`
    // helper calls can only be this rewritten map(...) constructor, so
    // reuse the already-proven `deriveKeyValueTypesFromEntryPackCall`
    // (also used for the binding-initializer case in
    // TODO-4683 rounds 5-7) instead of duplicating that shape logic.
    if (target.kind() == Expr::Kind::Call && !target.isMethodCall) {
      std::string entryPackKeyType;
      std::string entryPackValueType;
      if (deriveKeyValueTypesFromEntryPackCall(target, entryPackKeyType, entryPackValueType)) {
        keyTypeOut = entryPackKeyType;
        valueTypeOut = entryPackValueType;
        return true;
      }
    }
    BindingInfo binding;
    if (target.kind() == Expr::Kind::Call && target.isFieldAccess && target.args().size() == 1 &&
        resolveStructFieldBinding(params, locals, target.args().front(), target.name(), binding) &&
        resolveKeyValueBinding(binding, keyTypeOut, valueTypeOut)) {
      return true;
    }
    if (resolveBindingTarget(target, binding) &&
        resolveKeyValueBinding(binding, keyTypeOut, valueTypeOut)) {
      return true;
    }
    std::string inferredTypeText;
    if (!host_.queryTypeInferenceActive() &&
        !isNonMapSoaConversionCall(
            target, [&](const Expr &candidate) { return resolveCalleePath(candidate); }) &&
        host_.inferQueryExprTypeText(target, params, locals, inferredTypeText)) {
      const bool skipRootKeyValueAliasInference =
          target.kind() == Expr::Kind::Call && ([&]() {
            const std::string resolvedPath = resolveCalleePath(target);
            return isRootMapConstructorAliasPath(resolvedPath);
          })();
      std::string base;
      std::string argText;
      const std::string normalizedType = normalizeBindingTypeName(inferredTypeText);
      if (splitTemplateTypeName(normalizedType, base, argText) && !base.empty()) {
        binding.typeName = normalizeBindingTypeName(base);
        binding.typeTemplateArg = argText;
      } else {
        binding.typeName = normalizedType;
        binding.typeTemplateArg.clear();
      }
      if (!skipRootKeyValueAliasInference &&
          resolveKeyValueBinding(binding, keyTypeOut, valueTypeOut)) {
        return true;
      }
    }
    if (target.kind() == Expr::Kind::Call) {
      const auto *mapConstructorMetadata = keyValueConstructorSurfaceMetadataLocal();
      const bool hasVisibleCanonicalKeyValueConstructor =
          mapConstructorMetadata != nullptr &&
          hasVisibleDefinitionPathForCurrentImports(
              std::string(mapConstructorMetadata->canonicalPath));
      // Only a call spelled with the root alias asks, and the answer scans every definition.
      const auto allowRootKeyValueConstructorAlias = [&]() {
        return hasVisibleCanonicalKeyValueConstructor && !hasRootKeyValueDefinitionFamily();
      };
      const std::string resolvedTarget = resolveCalleePath(target);
      if (isDirectMapConstructorPath(resolvedTarget) && target.templateArgs().size() == 2 &&
          (!isRootMapConstructorAliasPath(resolvedTarget) || allowRootKeyValueConstructorAlias())) {
        keyTypeOut = target.templateArgs()[0];
        valueTypeOut = target.templateArgs()[1];
        return true;
      }
      if (isDirectMapConstructorPath(resolvedTarget) &&
          (!isRootMapConstructorAliasPath(resolvedTarget) || allowRootKeyValueConstructorAlias())) {
        std::vector<std::string> args;
        const std::string collectionAlias = mapCollectionAliasToken();
        if (!collectionAlias.empty() &&
            resolveCallCollectionTemplateArgs(target, collectionAlias, params, locals, args) &&
            args.size() == 2) {
          keyTypeOut = args[0];
          valueTypeOut = args[1];
          return true;
        }
      }
      std::string builtinCollectionName;
      const std::string collectionAlias = mapCollectionAliasToken();
      if (getBuiltinCollectionName(target, builtinCollectionName) && !collectionAlias.empty() &&
          builtinCollectionName == collectionAlias && target.templateArgs().size() == 2 &&
          (!isRootMapConstructorAliasPath(resolvedTarget) || allowRootKeyValueConstructorAlias())) {
        keyTypeOut = target.templateArgs()[0];
        valueTypeOut = target.templateArgs()[1];
        return true;
      }
      std::string elemType;
      if (lockedState->resolveIndexedArgsPackElementType(target, elemType) &&
          extractKeyValueCollectionTypesFromTypeText(elemType, keyTypeOut, valueTypeOut)) {
        return true;
      }
      if (lockedState->resolveWrappedIndexedArgsPackElementType(target, elemType) &&
          extractKeyValueCollectionTypesFromTypeText(elemType, keyTypeOut, valueTypeOut)) {
        return true;
      }
      if (lockedState->resolveDereferencedIndexedArgsPackElementType(target, elemType) &&
          extractKeyValueCollectionTypesFromTypeText(elemType, keyTypeOut, valueTypeOut)) {
        return true;
      }
      std::string accessName;
      if (getBuiltinArrayAccessName(target, accessName) && target.args().size() == 2) {
        const Expr *accessReceiver = resolveBuiltinAccessReceiverExpr(target);
        if (accessReceiver != nullptr && accessReceiver->kind() == Expr::Kind::Name) {
          if (const BindingInfo *paramBinding = findParamBinding(params, accessReceiver->name())) {
            std::string packElemType;
            if (getArgsPackElementType(*paramBinding, packElemType) &&
                extractKeyValueCollectionTypesFromTypeText(
                    packElemType, keyTypeOut, valueTypeOut)) {
              return true;
            }
          }
          auto it = locals.find(accessReceiver->name());
          if (it != locals.end()) {
            std::string packElemType;
            if (getArgsPackElementType(it->second, packElemType) &&
                extractKeyValueCollectionTypesFromTypeText(
                    packElemType, keyTypeOut, valueTypeOut)) {
              return true;
            }
          }
        }
      }
      std::string collectionTypePath;
      if (resolveCallCollectionTypePath(target, params, locals, collectionTypePath) &&
          isRootMapConstructorAliasPath(collectionTypePath)) {
        std::vector<std::string> args;
        const std::string collectionAlias = mapCollectionAliasToken();
        if (!collectionAlias.empty() &&
            resolveCallCollectionTemplateArgs(target, collectionAlias, params, locals, args) &&
            args.size() == 2) {
          keyTypeOut = args[0];
          valueTypeOut = args[1];
          return true;
        }
        return false;
      }
      if (inferCallBinding(target, binding) &&
          resolveKeyValueBinding(binding, keyTypeOut, valueTypeOut)) {
        return true;
      }
      auto defIt = state_.defMap.find(resolveCalleePath(target));
      if (defIt == state_.defMap.end() || !defIt->second) {
        return false;
      }
      for (const auto &transform : defIt->second->transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        if (!returnsKeyValueCollectionType(transform.templateArgs.front())) {
          return false;
        }
        std::string base;
        std::string arg;
        if (!splitTemplateTypeName(
                normalizeBindingTypeName(transform.templateArgs.front()), base, arg)) {
          return false;
        }
        while (base == "Reference" || base == "Pointer") {
          std::vector<std::string> args;
          if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
            return false;
          }
          if (!splitTemplateTypeName(normalizeBindingTypeName(args.front()), base, arg)) {
            return false;
          }
        }
        std::vector<std::string> args;
        if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 2) {
          return false;
        }
        keyTypeOut = args[0];
        valueTypeOut = args[1];
        return true;
      }
    }
    return false;
  };
  state->resolveKeyValueTarget = [=, &params, &locals, this](const Expr &target,
                                                             std::string &keyTypeOut,
                                                             std::string &valueTypeOut) -> bool {
    keyTypeOut.clear();
    valueTypeOut.clear();
    auto assignBindingFromTypeText = [](const std::string &typeText, BindingInfo &bindingOut) {
      const std::string normalizedType = normalizeBindingTypeName(typeText);
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizedType, base, argText) && !base.empty()) {
        bindingOut.typeName = normalizeBindingTypeName(base);
        bindingOut.typeTemplateArg = argText;
      } else {
        bindingOut.typeName = normalizedType;
        bindingOut.typeTemplateArg.clear();
      }
    };
    BindingInfo binding;
    if (resolveBindingTarget(target, binding)) {
      return extractExperimentalKeyValueFieldTypes(binding, keyTypeOut, valueTypeOut);
    }
    if (target.kind() != Expr::Kind::Call) {
      return false;
    }
    if (isDirectKeyValueConstructorCall(target)) {
      std::vector<std::string> args;
      const std::string collectionAlias = mapCollectionAliasToken();
      if (!collectionAlias.empty() &&
          resolveCallCollectionTemplateArgs(target, collectionAlias, params, locals, args) &&
          args.size() == 2) {
        keyTypeOut = args[0];
        valueTypeOut = args[1];
        return true;
      }
      if (inferKeyValueConstructorArgTypes(target, keyTypeOut, valueTypeOut)) {
        return true;
      }
    }
    std::string inferredTypeText;
    if (!host_.queryTypeInferenceActive() &&
        !isNonMapSoaConversionCall(
            target, [&](const Expr &candidate) { return resolveCalleePath(candidate); }) &&
        host_.inferQueryExprTypeText(target, params, locals, inferredTypeText)) {
      assignBindingFromTypeText(inferredTypeText, binding);
      if (extractExperimentalKeyValueFieldTypes(binding, keyTypeOut, valueTypeOut)) {
        return true;
      }
    }
    return inferCallBinding(target, binding) &&
           extractExperimentalKeyValueFieldTypes(binding, keyTypeOut, valueTypeOut);
  };
  state->resolveDirectKeyValueTarget =
      [=, &params, &locals, this](
          const Expr &target, std::string &keyTypeOut, std::string &valueTypeOut) -> bool {
    auto extractValueBinding = [&](const BindingInfo &binding) {
      const std::string normalizedType = normalizeBindingTypeName(binding.typeName);
      if (normalizedType == "Reference" || normalizedType == "Pointer") {
        return false;
      }
      return extractExperimentalKeyValueFieldTypes(binding, keyTypeOut, valueTypeOut);
    };
    auto assignBindingFromTypeText = [](const std::string &typeText, BindingInfo &bindingOut) {
      const std::string normalizedType = normalizeBindingTypeName(typeText);
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizedType, base, argText) && !base.empty()) {
        bindingOut.typeName = normalizeBindingTypeName(base);
        bindingOut.typeTemplateArg = argText;
      } else {
        bindingOut.typeName = normalizedType;
        bindingOut.typeTemplateArg.clear();
      }
    };
    keyTypeOut.clear();
    valueTypeOut.clear();
    BindingInfo binding;
    if (resolveBindingTarget(target, binding)) {
      return extractValueBinding(binding);
    }
    if (target.kind() == Expr::Kind::Call && isDirectKeyValueConstructorCall(target) &&
        inferKeyValueConstructorArgTypes(target, keyTypeOut, valueTypeOut)) {
      return true;
    }
    std::string inferredTypeText;
    if (!host_.queryTypeInferenceActive() &&
        !isNonMapSoaConversionCall(
            target, [&](const Expr &candidate) { return resolveCalleePath(candidate); }) &&
        host_.inferQueryExprTypeText(target, params, locals, inferredTypeText)) {
      assignBindingFromTypeText(inferredTypeText, binding);
      if (extractValueBinding(binding)) {
        return true;
      }
    }
    return target.kind() == Expr::Kind::Call && inferCallBinding(target, binding) &&
           extractValueBinding(binding);
  };
}

} // namespace primec::semantics
