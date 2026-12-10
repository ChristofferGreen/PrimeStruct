#include "TypeCheckerStatements.h"
#include "NameResolver.h"
#include "TypeCheckerInference.h"

#include "SemanticsValidatorInferCollectionCompatibilityInternal.h"

#include <algorithm>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace primec::semantics {
namespace {

bool templateArgsContainTypeName(const std::vector<std::string> *templateArgs, const std::string &typeName) {
  if (templateArgs == nullptr) {
    return false;
  }
  const std::string normalized = normalizeBindingTypeName(typeName);
  for (const auto &candidate : *templateArgs) {
    if (normalizeBindingTypeName(candidate) == normalized) {
      return true;
    }
  }
  return false;
}

bool isLegacyExperimentalVectorValidationContext(std::string_view definitionPath,
                                                 std::string_view namespacePrefix) {
  return definitionPath.rfind(legacyExperimentalVectorCompatibilityPrefix(), 0) == 0 ||
         namespacePrefix.rfind(legacyExperimentalVectorCompatibilityRoot(), 0) == 0;
}

bool isExperimentalKeyValueBackingStructPath(std::string_view structPath) {
  const std::string_view normalizedPath = trimLeadingSlash(structPath);
  return isExperimentalCollectionBackingTypeName("map", "Map", normalizedPath) ||
         isExperimentalCollectionBackingTypeName("map", "Entry", normalizedPath);
}

} // namespace

bool TypeCheckerStatements::isDropTrivialContainerElementType(
    const std::string &typeName,
    const std::string &namespacePrefix,
    const std::vector<std::string> *definitionTemplateArgs,
    std::unordered_set<std::string> &visitingStructs) {
  if (templateArgsContainTypeName(definitionTemplateArgs, typeName)) {
    return true;
  }

  const std::string normalizedType = normalizeBindingTypeName(typeName);
  if (normalizedType == "bool" || normalizedType == "i32" || normalizedType == "i64" || normalizedType == "u64" || normalizedType == "u8" ||
      normalizedType == "f32" || normalizedType == "f64" || normalizedType == "string") {
    return true;
  }

  std::string base;
  std::string argText;
  if (splitTemplateTypeName(normalizedType, base, argText)) {
    const std::string normalizedBase = normalizeBindingTypeName(base);
    if (templateArgsContainTypeName(definitionTemplateArgs, normalizedBase)) {
      return true;
    }
    if (normalizedBase == "Pointer" || normalizedBase == "Reference") {
      return true;
    }
    if (normalizedBase == "array") {
      std::vector<std::string> args;
      return splitTopLevelTemplateArgs(argText, args) && args.size() == 1 &&
             isDropTrivialContainerElementType(args.front(), namespacePrefix, definitionTemplateArgs, visitingStructs);
    }
    if (normalizedBase == "vector" || normalizedBase == "map" || normalizedBase == "soa" ||
        normalizedBase == "uninitialized" || normalizedBase == "Buffer") {
      return false;
    }
    base = normalizedBase;
  } else {
    base = normalizedType;
  }

  const std::string structPath = resolveStructTypePath(base, namespacePrefix, state_.structNames);
  if (isExperimentalKeyValueBackingStructPath(structPath)) {
    return true;
  }
  if (structPath.empty() || state_.structNames.count(structPath) == 0) {
    return true;
  }
  if (!visitingStructs.insert(structPath).second) {
    return true;
  }

  struct VisitingScope {
    std::unordered_set<std::string> &set;
    std::string value;
    ~VisitingScope() { set.erase(value); }
  } visitingScope{visitingStructs, structPath};

  if (state_.defMap.count(structPath + "/Destroy") > 0 ||
      state_.defMap.count(structPath + "/DestroyStack") > 0 ||
      state_.defMap.count(structPath + "/DestroyHeap") > 0 ||
      state_.defMap.count(structPath + "/DestroyBuffer") > 0) {
    return false;
  }

  const Definition *structDef = nullptr;
  auto defIt = state_.defMap.find(structPath);
  if (defIt != state_.defMap.end()) {
    structDef = defIt->second;
  }
  if (structDef == nullptr) {
    return true;
  }

  for (const auto &fieldStmt : structDef->statements) {
    if (!fieldStmt.isBinding || isCompileTimeTypeBinding(fieldStmt) ||
        isUnstoredConstructionField(fieldStmt)) {
      continue;
    }
    BindingInfo fieldBinding;
    if (!inference_.resolveStructFieldBinding(*structDef, fieldStmt, fieldBinding)) {
      continue;
    }
    if (!isDropTrivialContainerElementType(bindingTypeText(fieldBinding),
                                           structDef->namespacePrefix,
                                           &structDef->templateArgs,
                                           visitingStructs)) {
      return false;
    }
  }

  return true;
}

bool TypeCheckerStatements::isRelocationTrivialContainerElementType(
    const std::string &typeName,
    const std::string &namespacePrefix,
    const std::vector<std::string> *definitionTemplateArgs,
    std::unordered_set<std::string> &visitingStructs) {
  if (templateArgsContainTypeName(definitionTemplateArgs, typeName)) {
    return true;
  }

  const std::string normalizedType = normalizeBindingTypeName(typeName);
  if (normalizedType == "bool" || normalizedType == "i32" || normalizedType == "i64" || normalizedType == "u64" || normalizedType == "u8" ||
      normalizedType == "f32" || normalizedType == "f64" || normalizedType == "string") {
    return true;
  }

  std::string base;
  std::string argText;
  if (splitTemplateTypeName(normalizedType, base, argText)) {
    const std::string normalizedBase = normalizeBindingTypeName(base);
    if (templateArgsContainTypeName(definitionTemplateArgs, normalizedBase)) {
      return true;
    }
    if (normalizedBase == "Pointer" || normalizedBase == "Reference") {
      return true;
    }
    if (normalizedBase == "array") {
      std::vector<std::string> args;
      return splitTopLevelTemplateArgs(argText, args) && args.size() == 1 &&
             isRelocationTrivialContainerElementType(args.front(),
                                                     namespacePrefix,
                                                     definitionTemplateArgs,
                                                     visitingStructs);
    }
    if (normalizedBase == "vector" || normalizedBase == "map" || normalizedBase == "soa" ||
        normalizedBase == "uninitialized" || normalizedBase == "Buffer") {
      return false;
    }
    base = normalizedBase;
  } else {
    base = normalizedType;
  }

  const std::string structPath = resolveStructTypePath(base, namespacePrefix, state_.structNames);
  if (isExperimentalKeyValueBackingStructPath(structPath)) {
    return true;
  }
  if (structPath.empty() || state_.structNames.count(structPath) == 0) {
    return true;
  }
  if (!visitingStructs.insert(structPath).second) {
    return true;
  }

  struct VisitingScope {
    std::unordered_set<std::string> &set;
    std::string value;
    ~VisitingScope() { set.erase(value); }
  } visitingScope{visitingStructs, structPath};

  if (state_.defMap.count(structPath + "/Destroy") > 0 ||
      state_.defMap.count(structPath + "/DestroyStack") > 0 ||
      state_.defMap.count(structPath + "/DestroyHeap") > 0 ||
      state_.defMap.count(structPath + "/DestroyBuffer") > 0 ||
      state_.defMap.count(structPath + "/Copy") > 0 ||
      state_.defMap.count(structPath + "/Move") > 0) {
    return false;
  }

  const Definition *structDef = nullptr;
  auto defIt = state_.defMap.find(structPath);
  if (defIt != state_.defMap.end()) {
    structDef = defIt->second;
  }
  if (structDef == nullptr) {
    return true;
  }

  for (const auto &fieldStmt : structDef->statements) {
    if (!fieldStmt.isBinding || isCompileTimeTypeBinding(fieldStmt) ||
        isUnstoredConstructionField(fieldStmt)) {
      continue;
    }
    BindingInfo fieldBinding;
    if (!inference_.resolveStructFieldBinding(*structDef, fieldStmt, fieldBinding)) {
      continue;
    }
    if (!isRelocationTrivialContainerElementType(bindingTypeText(fieldBinding),
                                                 structDef->namespacePrefix,
                                                 &structDef->templateArgs,
                                                 visitingStructs)) {
      return false;
    }
  }

  return true;
}

bool TypeCheckerStatements::validateVectorIndexedRemovalHelperElementType(
    const BindingInfo &binding,
    const std::string &helperName,
    const std::string &namespacePrefix,
    const std::vector<std::string> *definitionTemplateArgs) {
  auto failContainerHelperDiagnostic = [&](std::string message) -> bool {
    if (diagnostics_.currentDefinition() != nullptr) {
      return diagnostics_.failDefinitionDiagnostic(*diagnostics_.currentDefinition(),
                                                   std::move(message));
    }
    return diagnostics_.failUncontextualizedDiagnostic(std::move(message));
  };
  std::string experimentalElemType;
  const bool requiresDropTrivial = helperName != "remove_swap" && helperName != "remove_at";
  if (requiresDropTrivial &&
      !nameResolver_.extractCollectionVectorElementType(binding, experimentalElemType) &&
      !isLegacyExperimentalVectorValidationContext(
          state_.currentValidationState.context.definitionPath, namespacePrefix) &&
      !binding.typeTemplateArg.empty()) {
    std::unordered_set<std::string> visitingStructs;
    if (!isDropTrivialContainerElementType(binding.typeTemplateArg,
                                           namespacePrefix,
                                           definitionTemplateArgs,
                                           visitingStructs)) {
      return failContainerHelperDiagnostic(
          helperName +
          " requires drop-trivial vector element type until container drop semantics are implemented: " +
          binding.typeTemplateArg);
    }
  }
  return validateVectorRelocationHelperElementType(binding, helperName, namespacePrefix, definitionTemplateArgs);
}

bool TypeCheckerStatements::validateVectorRelocationHelperElementType(
    const BindingInfo &binding,
    const std::string &helperName,
    const std::string &namespacePrefix,
    const std::vector<std::string> *definitionTemplateArgs) {
  auto failContainerHelperDiagnostic = [&](std::string message) -> bool {
    if (diagnostics_.currentDefinition() != nullptr) {
      return diagnostics_.failDefinitionDiagnostic(*diagnostics_.currentDefinition(),
                                                   std::move(message));
    }
    return diagnostics_.failUncontextualizedDiagnostic(std::move(message));
  };
  if (helperName == "remove_swap" || helperName == "remove_at") {
    return true;
  }
  std::string experimentalElemType;
  if (nameResolver_.extractCollectionVectorElementType(binding, experimentalElemType)) {
    return true;
  }
  if (isLegacyExperimentalVectorValidationContext(
          state_.currentValidationState.context.definitionPath, namespacePrefix)) {
    return true;
  }
  if (binding.typeTemplateArg.empty()) {
    return true;
  }

  std::unordered_set<std::string> visitingStructs;
  if (isRelocationTrivialContainerElementType(binding.typeTemplateArg,
                                              namespacePrefix,
                                              definitionTemplateArgs,
                                              visitingStructs)) {
    return true;
  }

  return failContainerHelperDiagnostic(
      helperName +
      " requires relocation-trivial vector element type until container move/reallocation semantics are "
      "implemented: " +
      binding.typeTemplateArg);
}

} // namespace primec::semantics
