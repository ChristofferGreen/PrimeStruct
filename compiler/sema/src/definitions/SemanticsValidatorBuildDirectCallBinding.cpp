#include "typecheck/TypeCheckerInference.h"
#include "typecheck/NameResolver.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <string_view>

namespace primec::semantics {
namespace {

bool isExperimentalKeyValueBackingReturnStruct(std::string_view typeName) {
  std::string_view normalizedTypeName = typeName;
  if (!normalizedTypeName.empty() && normalizedTypeName.front() == '/') {
    normalizedTypeName.remove_prefix(1);
  }
  return isExperimentalCollectionBackingTypeName("map", "Map", normalizedTypeName);
}

} // namespace

bool TypeCheckerInference::inferResolvedDirectCallBindingType(const std::string &resolvedPath,
                                                              BindingInfo &bindingOut) const {
  auto inferDeclaredCollectionBinding = [&](const Definition &definition) -> bool {
    for (const auto &transform : definition.transforms) {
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
      const std::string normalizedCollectionType = nameResolver_.normalizeCollectionTypePath(base);
      if (((base == "array" || base == "vector" || base == "soa") ||
           collection_helpers::isCollectionFamilyRoot(normalizedCollectionType, collection_helpers::CollectionFamily::Vector)) &&
          args.size() == 1) {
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
  };

  if (resolvedPath.empty()) {
    return false;
  }

  const auto defIt = state_.defMap.find(resolvedPath);
  if (defIt != state_.defMap.end() && defIt->second != nullptr &&
      inferDeclaredCollectionBinding(*defIt->second)) {
    return true;
  }

  // TODO-5312: a return binding inferred from a key/value constructor call
  // carries its provenance flag. returnStructs_ only holds the specialized
  // backing struct path, and callers that fall back to type text would drop
  // the flag, so answer with the flagged binding first.
  const auto flaggedBindingIt = state_.returnBindings.find(resolvedPath);
  if (flaggedBindingIt != state_.returnBindings.end() &&
      flaggedBindingIt->second.isInferredKeyValueConstructorResult &&
      !flaggedBindingIt->second.typeName.empty()) {
    bindingOut = flaggedBindingIt->second;
    return true;
  }

  const auto directStructIt = state_.returnStructs.find(resolvedPath);
  if (directStructIt != state_.returnStructs.end() && !directStructIt->second.empty()) {
    if (isExperimentalKeyValueBackingReturnStruct(directStructIt->second)) {
      bindingOut.typeName = directStructIt->second;
      bindingOut.typeTemplateArg.clear();
      return true;
    }
    if (!nameResolver_.normalizeCollectionTypePath(directStructIt->second).empty()) {
      if (defIt != state_.defMap.end() && defIt->second != nullptr &&
          inferDeclaredCollectionBinding(*defIt->second)) {
        return true;
      }
      return false;
    }
    bindingOut.typeName = directStructIt->second;
    bindingOut.typeTemplateArg.clear();
    return true;
  }

  const auto directBindingIt = state_.returnBindings.find(resolvedPath);
  if (directBindingIt != state_.returnBindings.end() && !directBindingIt->second.typeName.empty()) {
    bindingOut = directBindingIt->second;
    return true;
  }

  if (defIt != state_.defMap.end() && defIt->second != nullptr) {
    for (const auto &transform : defIt->second->transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      const std::string normalizedReturnTypeText = normalizeBindingTypeName(transform.templateArgs.front());
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizedReturnTypeText, base, argText)) {
        const std::string normalizedBase = normalizeBindingTypeName(base);
        if (!normalizedBase.empty() && !argText.empty()) {
          bindingOut.typeName = normalizedBase;
          bindingOut.typeTemplateArg = argText;
          return true;
        }
        continue;
      }
      if (nameResolver_.normalizeCollectionTypePath(normalizedReturnTypeText).empty() &&
          normalizeBindingTypeName(normalizedReturnTypeText) != "Pointer" &&
          normalizeBindingTypeName(normalizedReturnTypeText) != "Reference" &&
          returnKindForTypeName(normalizedReturnTypeText) == ReturnKind::Unknown) {
        bindingOut.typeName = normalizedReturnTypeText;
        bindingOut.typeTemplateArg.clear();
        return true;
      }
      break;
    }
  }

  const auto kindIt = state_.returnKinds.find(resolvedPath);
  if (kindIt == state_.returnKinds.end()) {
    return false;
  }
  if (kindIt->second == ReturnKind::Unknown || kindIt->second == ReturnKind::Void) {
    return false;
  }
  if (kindIt->second == ReturnKind::Array) {
    if (defIt != state_.defMap.end() && defIt->second != nullptr &&
        inferDeclaredCollectionBinding(*defIt->second)) {
      return true;
    }
    const auto structIt = state_.returnStructs.find(resolvedPath);
    if (structIt == state_.returnStructs.end() || structIt->second.empty()) {
      return false;
    }
    bindingOut.typeName = structIt->second;
    bindingOut.typeTemplateArg.clear();
    return true;
  }

  const std::string inferredType = typeNameForReturnKind(kindIt->second);
  if (inferredType.empty()) {
    return false;
  }
  bindingOut.typeName = inferredType;
  bindingOut.typeTemplateArg.clear();
  return true;
}

}  // namespace primec::semantics
