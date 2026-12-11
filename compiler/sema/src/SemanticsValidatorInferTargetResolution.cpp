#include "typecheck/NameResolver.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"

#include <string_view>
#include <vector>

namespace primec::semantics {
namespace {

bool isDirectInferMapConstructorPath(std::string_view resolvedCandidate) {
  return isResolvedPublishedKeyValueConstructorPath(std::string(resolvedCandidate));
}

} // namespace

bool NameResolver::resolveInferArgsPackCountTarget(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &target,
    std::string &elemType) const {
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
}

bool NameResolver::extractInferExperimentalKeyValueFieldTypes(const BindingInfo &binding,
                                                              std::string &keyTypeOut,
                                                              std::string &valueTypeOut) const {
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
        if (isExperimentalCollectionBackingTypeName("map", "Map", base)) {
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
      return extractExperimentalKeyValueFieldTypesFromStructPath(resolvedPath, keyTypeOut, valueTypeOut);
    }
  };

  keyTypeOut.clear();
  valueTypeOut.clear();
  if (binding.typeTemplateArg.empty()) {
    return extractFromTypeText(normalizeBindingTypeName(binding.typeName));
  }
  return extractFromTypeText(normalizeBindingTypeName(binding.typeName + "<" + binding.typeTemplateArg + ">"));
}

bool NameResolver::resolveInferExperimentalKeyValueTarget(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &target,
    std::string &keyTypeOut,
    std::string &valueTypeOut) {
  keyTypeOut.clear();
  valueTypeOut.clear();

  if (target.kind() == Expr::Kind::Name) {
    if (const BindingInfo *paramBinding = findParamBinding(params, target.name())) {
      return extractInferExperimentalKeyValueFieldTypes(*paramBinding, keyTypeOut, valueTypeOut);
    }
    auto it = locals.find(target.name());
    return it != locals.end() &&
           extractInferExperimentalKeyValueFieldTypes(it->second, keyTypeOut, valueTypeOut);
  }
  if (target.kind() != Expr::Kind::Call) {
    return false;
  }

  const std::string resolvedTarget = resolveCalleePath(target);
  if (isDirectInferMapConstructorPath(resolvedTarget)) {
    std::vector<std::string> args;
    if (resolveCallCollectionTemplateArgs(target, "map", params, locals, args) && args.size() == 2) {
      keyTypeOut = args[0];
      valueTypeOut = args[1];
      return true;
    }
  }

  auto defIt = state_.defMap.find(resolvedTarget);
  if (defIt == state_.defMap.end() || !defIt->second) {
    return false;
  }
  BindingInfo inferredReturn;
  return host_.inferDefinitionReturnBinding(*defIt->second, inferredReturn) &&
         extractInferExperimentalKeyValueFieldTypes(inferredReturn, keyTypeOut, valueTypeOut);
}

bool NameResolver::resolveInferExperimentalKeyValueValueTarget(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &target,
    std::string &keyTypeOut,
    std::string &valueTypeOut) {
  auto extractValueBinding = [&](const BindingInfo &binding) {
    const std::string normalizedType = normalizeBindingTypeName(binding.typeName);
    if (normalizedType == "Reference" || normalizedType == "Pointer") {
      return false;
    }
    return extractInferExperimentalKeyValueFieldTypes(binding, keyTypeOut, valueTypeOut);
  };

  keyTypeOut.clear();
  valueTypeOut.clear();
  if (target.kind() == Expr::Kind::Name) {
    if (const BindingInfo *paramBinding = findParamBinding(params, target.name())) {
      return extractValueBinding(*paramBinding);
    }
    auto it = locals.find(target.name());
    return it != locals.end() && extractValueBinding(it->second);
  }

  BindingInfo fieldBinding;
  if (target.kind() == Expr::Kind::Call && target.isFieldAccess && target.args().size() == 1 &&
      resolveStructFieldBinding(
          params, locals, target.args().front(), target.name(), fieldBinding)) {
    return extractValueBinding(fieldBinding);
  }
  if (target.kind() != Expr::Kind::Call) {
    return false;
  }

  auto defIt = state_.defMap.find(resolveCalleePath(target));
  if (defIt == state_.defMap.end() || !defIt->second) {
    return false;
  }
  BindingInfo inferredReturn;
  return host_.inferDefinitionReturnBinding(*defIt->second, inferredReturn) &&
         extractValueBinding(inferredReturn);
}

} // namespace primec::semantics
