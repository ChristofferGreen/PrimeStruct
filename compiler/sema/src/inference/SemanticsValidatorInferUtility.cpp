#include "typecheck/TypeCheckerInference.h"
#include "typecheck/NameResolver.h"

namespace primec::semantics {

bool TypeCheckerInference::isInferStructTypeName(const std::string &typeName,
                                                 const std::string &namespacePrefix) const {
  if (typeName.empty() || isPrimitiveBindingTypeName(typeName)) {
    return false;
  }
  std::string resolved = resolveTypePath(typeName, namespacePrefix);
  if (state_.structNames.count(resolved) > 0) {
    return true;
  }
  auto importIt = nameResolver_.importAliases().find(typeName);
  if (importIt != nameResolver_.importAliases().end()) {
    return state_.structNames.count(importIt->second) > 0;
  }
  return false;
}

ReturnKind
TypeCheckerInference::inferReferenceTargetKind(const std::string &templateArg,
                                               const std::string &namespacePrefix) const {
  if (templateArg.empty()) {
    return ReturnKind::Unknown;
  }
  ReturnKind kind = returnKindForTypeName(templateArg);
  if (kind != ReturnKind::Unknown) {
    return kind;
  }
  if (isInferStructTypeName(templateArg, namespacePrefix)) {
    return ReturnKind::Array;
  }
  std::string base;
  std::string arg;
  if (splitTemplateTypeName(templateArg, base, arg) && normalizeBindingTypeName(base) == "array") {
    std::vector<std::string> args;
    if (splitTopLevelTemplateArgs(arg, args) && args.size() == 1) {
      return ReturnKind::Array;
    }
  }
  if (splitTemplateTypeName(templateArg, base, arg) && isKeyValueSurfaceTypeName(base)) {
    std::vector<std::string> args;
    if (splitTopLevelTemplateArgs(arg, args) && args.size() == 2) {
      return ReturnKind::Array;
    }
  }
  return ReturnKind::Unknown;
}

ReturnKind
TypeCheckerInference::inferUninitializedTargetKind(const std::string &templateArg,
                                                   const std::string &namespacePrefix) const {
  if (templateArg.empty()) {
    return ReturnKind::Unknown;
  }
  ReturnKind kind = returnKindForTypeName(templateArg);
  if (kind != ReturnKind::Unknown) {
    return kind;
  }
  if (isInferStructTypeName(templateArg, namespacePrefix)) {
    return ReturnKind::Array;
  }
  std::string base;
  std::string arg;
  if (splitTemplateTypeName(templateArg, base, arg) && normalizeBindingTypeName(base) == "array") {
    std::vector<std::string> args;
    if (splitTopLevelTemplateArgs(arg, args) && args.size() == 1) {
      return ReturnKind::Array;
    }
  }
  if (splitTemplateTypeName(templateArg, base, arg) && isKeyValueSurfaceTypeName(base)) {
    std::vector<std::string> args;
    if (splitTopLevelTemplateArgs(arg, args) && args.size() == 2) {
      return ReturnKind::Array;
    }
  }
  return ReturnKind::Unknown;
}

} // namespace primec::semantics
