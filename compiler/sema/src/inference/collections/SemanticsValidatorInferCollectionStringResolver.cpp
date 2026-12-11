#include "typecheck/NameResolver.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <memory>
#include <string>
#include <unordered_map>

namespace primec::semantics {

void NameResolver::populateBuiltinCollectionDispatchStringResolver(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> &state,
    const std::function<bool(const Expr &, BindingInfo &)> &resolveBindingTarget,
    const std::function<bool(const Expr &, size_t &)>
        &isDirectCanonicalVectorAccessCallOnBuiltinReceiver) {
  const std::weak_ptr<BuiltinCollectionDispatchResolvers> weakState = state;
  state->resolveStringTarget = [=, &params, &locals, this](const Expr &target) -> bool {
    const std::shared_ptr<BuiltinCollectionDispatchResolvers> lockedState = weakState.lock();
    if (!lockedState) {
      return false;
    }
    if (target.kind() == Expr::Kind::StringLiteral) {
      return true;
    }
    BindingInfo binding;
    if (resolveBindingTarget(target, binding)) {
      return normalizeBindingTypeName(binding.typeName) == "string";
    }
    if (target.kind() != Expr::Kind::Call) {
      return false;
    }

    std::string collectionTypePath;
    if (resolveCallCollectionTypePath(target, params, locals, collectionTypePath) &&
        collection_helpers::isCollectionFamilyRoot(collectionTypePath, collection_helpers::CollectionFamily::String)) {
      return true;
    }
    if (target.isMethodCall && target.name() == "why" && !target.args().empty()) {
      const Expr &receiver = target.args().front();
      if (resolveBindingTarget(receiver, binding) &&
          normalizeBindingTypeName(binding.typeName) == "FileError") {
        return true;
      }
      if (receiver.kind() == Expr::Kind::Name && receiver.name() == "Result") {
        return true;
      }
      std::string elemType;
      if ((lockedState->resolveIndexedArgsPackElementType(receiver, elemType) ||
           lockedState->resolveDereferencedIndexedArgsPackElementType(receiver, elemType)) &&
          normalizeBindingTypeName(unwrapReferencePointerTypeText(elemType)) == "FileError") {
        return true;
      }
    }
    std::string builtinName;
    if (!getBuiltinArrayAccessName(target, builtinName) || target.args().size() != 2) {
      return false;
    }
    {
      // The compiler-builtin vector `at`/`at_unsafe` have no defMap_ entry
      // of their own (their return type is inferred from the receiver's
      // element type by the branches below). A user override registered at
      // this exact canonical vector access path does have one, with its
      // own declared return type - defer to that instead of assuming the
      // override still returns the receiver's element type. Scoped to the
      // canonical vector path only: map access has its own same-path
      // shadow precedence handled elsewhere, which resolveCalleePath does
      // not replicate.
      const std::string resolvedAccessTarget = resolveCalleePath(target);
      auto accessOverrideDefIt =
          (isStdNamespacedVectorCompatibilityHelperPath(resolvedAccessTarget, "at") ||
           isStdNamespacedVectorCompatibilityHelperPath(resolvedAccessTarget, "at_unsafe"))
              ? state_.defMap.find(resolvedAccessTarget)
              : state_.defMap.end();
      if (accessOverrideDefIt != state_.defMap.end() && accessOverrideDefIt->second != nullptr) {
        if (!host_.ensureDefinitionReturnKindReady(*accessOverrideDefIt->second)) {
          return false;
        }
        auto accessOverrideKindIt = state_.returnKinds.find(resolvedAccessTarget);
        if (accessOverrideKindIt != state_.returnKinds.end() &&
            accessOverrideKindIt->second != ReturnKind::Unknown) {
          return accessOverrideKindIt->second == ReturnKind::String;
        }
      }
    }
    if (const Expr *accessReceiver = resolveBuiltinAccessReceiverExpr(target)) {
      std::string elemType;
      std::string keyType;
      std::string valueType;
      if (lockedState->resolveArgsPackAccessTarget(*accessReceiver, elemType) ||
          lockedState->resolveArrayTarget(*accessReceiver, elemType) ||
          lockedState->resolveVectorTarget(*accessReceiver, elemType) ||
          lockedState->resolveCollectionVectorTarget(*accessReceiver, elemType)) {
        return normalizeBindingTypeName(elemType) == "string";
      }
      if (lockedState->resolveKeyValueTarget(*accessReceiver, keyType, valueType)) {
        return false;
      }
      if (lockedState->resolveMapTarget(*accessReceiver, keyType, valueType)) {
        return normalizeBindingTypeName(valueType) == "string";
      }
      if (lockedState->resolveStringTarget(*accessReceiver)) {
        return false;
      }
    }

    size_t receiverIndex = 0;
    if (isDirectCanonicalVectorAccessCallOnBuiltinReceiver(target, receiverIndex)) {
      std::string elemType;
      return (lockedState->resolveArgsPackAccessTarget(target.args()[receiverIndex], elemType) ||
              lockedState->resolveArrayTarget(target.args()[receiverIndex], elemType) ||
              lockedState->resolveVectorTarget(target.args()[receiverIndex], elemType) ||
              lockedState->resolveCollectionVectorTarget(target.args()[receiverIndex], elemType)) &&
             normalizeBindingTypeName(elemType) == "string";
    }

    const std::string resolvedTarget = resolveCalleePath(target);
    auto defIt = state_.defMap.find(resolvedTarget);
    if (defIt != state_.defMap.end() && defIt->second != nullptr) {
      if (!host_.ensureDefinitionReturnKindReady(*defIt->second)) {
        return false;
      }
      auto kindIt = state_.returnKinds.find(resolvedTarget);
      if (kindIt != state_.returnKinds.end() && kindIt->second != ReturnKind::Unknown) {
        return kindIt->second == ReturnKind::String;
      }
    }

    std::string elemType;
    if ((lockedState->resolveArgsPackAccessTarget(target.args().front(), elemType) ||
         lockedState->resolveArrayTarget(target.args().front(), elemType) ||
         lockedState->resolveVectorTarget(target.args().front(), elemType) ||
         lockedState->resolveCollectionVectorTarget(target.args().front(), elemType)) &&
        elemType == "string") {
      return true;
    }
    std::string keyType;
    std::string valueType;
    if (lockedState->resolveKeyValueTarget(target.args().front(), keyType, valueType)) {
      return false;
    }
    return lockedState->resolveMapTarget(target.args().front(), keyType, valueType) &&
           normalizeBindingTypeName(valueType) == "string";
  };
}

} // namespace primec::semantics
