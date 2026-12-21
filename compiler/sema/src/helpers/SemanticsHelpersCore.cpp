#include "helpers/SemanticsHelpers.h"

#include "primec/support/BuiltinGenericTypes.h"

#include <cctype>
#include <functional>
#include <limits>

namespace primec::semantics {

bool validateAlignTransform(const Transform &transform, const std::string &context, std::string &error);

const BindingInfo *findParamBinding(const std::vector<ParameterInfo> &params,
                                    const std::string &name) {
  for (const auto &param : params) {
    if (param.name == name) {
      return &param.binding;
    }
  }
  return nullptr;
}

const BindingInfo *findBinding(const std::vector<ParameterInfo> &params,
                               const std::unordered_map<std::string, BindingInfo> &locals,
                               const std::string &name) {
  auto it = locals.find(name);
  if (it != locals.end()) {
    return &it->second;
  }
  return findParamBinding(params, name);
}

bool isRawPointerOperand(const Expr &expr,
                         const std::vector<ParameterInfo> &params,
                         const std::unordered_map<std::string, BindingInfo> &locals) {
  if (expr.kind() != Expr::Kind::Name) {
    return false;
  }
  const BindingInfo *binding = findBinding(params, locals, expr.name());
  return binding != nullptr && (binding->typeName.rfind("RawPointer", 0) == 0 ||
                                binding->typeName.rfind("/std/ffi/RawPointer", 0) == 0);
}

bool isPointerExpr(const Expr &expr,
                   const std::vector<ParameterInfo> &params,
                   const std::unordered_map<std::string, BindingInfo> &locals) {
  if (expr.kind() == Expr::Kind::Name) {
    const BindingInfo *binding = findBinding(params, locals, expr.name());
    return binding != nullptr && binding->typeName == "Pointer";
  }
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  std::string builtinName;
  if (getBuiltinPointerName(expr, builtinName) && builtinName == "location" &&
      expr.args().size() == 1) {
    return true;
  }
  if (getBuiltinMemoryName(expr, builtinName)) {
    if (builtinName == "alloc") {
      return expr.templateArgs().size() == 1 && expr.args().size() == 1;
    }
    if (builtinName == "realloc" && expr.args().size() == 2) {
      return isPointerExpr(expr.args().front(), params, locals);
    }
    if (builtinName == "at" && expr.templateArgs().empty() && expr.args().size() == 3) {
      return isPointerExpr(expr.args().front(), params, locals);
    }
    if (builtinName == "at_unsafe" && expr.templateArgs().empty() && expr.args().size() == 2) {
      return isPointerExpr(expr.args().front(), params, locals);
    }
    if (builtinName == "reinterpret" && expr.templateArgs().size() == 1 &&
        expr.args().size() == 1) {
      return isPointerExpr(expr.args().front(), params, locals);
    }
  }
  if (getBuiltinOperatorName(expr, builtinName) &&
      (builtinName == "plus" || builtinName == "minus") && expr.args().size() == 2) {
    return isPointerExpr(expr.args()[0], params, locals) &&
           !isPointerExpr(expr.args()[1], params, locals);
  }
  return false;
}

bool isPointerLikeExpr(const Expr &expr,
                       const std::vector<ParameterInfo> &params,
                       const std::unordered_map<std::string, BindingInfo> &locals) {
  if (expr.kind() == Expr::Kind::Name) {
    const BindingInfo *binding = findBinding(params, locals, expr.name());
    return binding != nullptr && (binding->typeName == "Pointer" || binding->typeName == "Reference");
  }
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  std::string accessName;
  if (getBuiltinArrayAccessName(expr, accessName) && expr.args().size() == 2) {
    size_t receiverIndex = 0;
    if (!expr.isMethodCall) {
      bool foundValues = false;
      for (size_t i = 0; i < expr.args().size(); ++i) {
        if (i < expr.argNames().size() && expr.argNames()[i].has_value() &&
            *expr.argNames()[i] == "values") {
          receiverIndex = i;
          foundValues = true;
          break;
        }
      }
      if (!foundValues) {
        receiverIndex = 0;
      }
    }
    if (receiverIndex < expr.args().size() &&
        expr.args()[receiverIndex].kind() == Expr::Kind::Name) {
      const BindingInfo *binding = findBinding(params, locals, expr.args()[receiverIndex].name());
      std::string elementType;
      if (binding != nullptr && getArgsPackElementType(*binding, elementType)) {
        std::string base;
        std::string argText;
        if (splitTemplateTypeName(normalizeBindingTypeName(elementType), base, argText)) {
          base = normalizeBindingTypeName(base);
          if (base == "Pointer" || base == "Reference") {
            return true;
          }
        }
      }
    }
  }
  std::string builtinName;
  if (getBuiltinPointerName(expr, builtinName) && builtinName == "location" &&
      expr.args().size() == 1) {
    return true;
  }
  if (getBuiltinMemoryName(expr, builtinName)) {
    if (builtinName == "alloc") {
      return expr.templateArgs().size() == 1 && expr.args().size() == 1;
    }
    if (builtinName == "realloc" && expr.args().size() == 2) {
      return isPointerExpr(expr.args().front(), params, locals);
    }
    if (builtinName == "at" && expr.templateArgs().empty() && expr.args().size() == 3) {
      return isPointerExpr(expr.args().front(), params, locals);
    }
    if (builtinName == "at_unsafe" && expr.templateArgs().empty() && expr.args().size() == 2) {
      return isPointerExpr(expr.args().front(), params, locals);
    }
  }
  if (getBuiltinOperatorName(expr, builtinName) &&
      (builtinName == "plus" || builtinName == "minus") && expr.args().size() == 2) {
    return isPointerLikeExpr(expr.args()[0], params, locals) &&
           !isPointerLikeExpr(expr.args()[1], params, locals);
  }
  return false;
}

bool parseBindingInfo(const Expr &expr,
                      const std::string &namespacePrefix,
                      const std::unordered_set<std::string> &structTypes,
                      const std::unordered_map<std::string, std::string> &importAliases,
                      BindingInfo &info,
                      std::optional<std::string> &restrictTypeOut,
                      std::string &error,
                      const std::unordered_set<std::string> *additionalNominalTypes,
                      const std::unordered_map<std::string, std::string> *compileTimeTypeLocals,
                      bool allowCapabilityArg) {
  std::string typeName;
  bool typeHasTemplate = false;
  // TODO-5249/TODO-5250: the surface spelling the capability annotation was
  // written with (Reference/Pointer/Slice), kept only for diagnostics -
  // Slice<T, Capability> normalizes typeName to "array" internally.
  std::string capabilitySourceTypeName;
  std::optional<std::string> restrictType;
  std::optional<std::string> visibilityTransform;
  bool sawStatic = false;
  auto resolveTypeLocalText = [&](const std::string &text,
                                  std::string &resolvedOut) -> bool {
    if (compileTimeTypeLocals == nullptr) {
      return false;
    }
    const auto it = compileTimeTypeLocals->find(text);
    if (it == compileTimeTypeLocals->end()) {
      return false;
    }
    resolvedOut = it->second;
    return true;
  };
  auto resolveTemplateArgs = [&](const std::vector<std::string> &args) {
    std::vector<std::string> resolved;
    resolved.reserve(args.size());
    for (const std::string &arg : args) {
      std::string resolvedArg;
      if (resolveTypeLocalText(arg, resolvedArg)) {
        resolved.push_back(std::move(resolvedArg));
      } else {
        resolved.push_back(arg);
      }
    }
    return resolved;
  };
  auto splitResolvedTypeText = [&](const std::string &typeText,
                                   std::string &nameOut,
                                   std::vector<std::string> &templateArgsOut) {
    const std::string normalized = normalizeBindingTypeName(typeText);
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(normalized, base, argText)) {
      nameOut = normalized;
      templateArgsOut.clear();
      return true;
    }
    templateArgsOut.clear();
    if (!splitTopLevelTemplateArgs(argText, templateArgsOut)) {
      error = "invalid type local expansion: " + typeText;
      return false;
    }
    nameOut = normalizeBindingTypeName(base);
    return true;
  };
  for (const auto &transform : expr.transforms()) {
    if (transform.name == "effects" || transform.name == "capabilities") {
      error = "binding does not accept " + transform.name + " transform";
      return false;
    }
    if (transform.name == "return") {
      error = "binding does not accept return transform";
      return false;
    }
    if (transform.name == "ensure") {
      error = "ensure(...) is a postcondition of a function definition, not of a binding";
      return false;
    }
    if (transform.name == "stack" || transform.name == "heap" || transform.name == "buffer") {
      error = "placement transforms are not supported on bindings";
      return false;
    }
    if (transform.name == "mut") {
      if (!transform.templateArgs.empty()) {
        error = "binding transforms do not take template arguments";
        return false;
      }
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
      info.isMutable = true;
      continue;
    }
    if (transform.name == "copy" || transform.name == "move") {
      if (!transform.templateArgs.empty()) {
        error = "binding transforms do not take template arguments";
        return false;
      }
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
      (transform.name == "copy" ? info.isCopy : info.isMove) = true;
      if (info.isCopy && info.isMove) {
        error = "binding cannot be both copy and move";
        return false;
      }
      continue;
    }
    if (transform.name == "ctor_only") {
      if (!transform.templateArgs.empty()) {
        error = "binding transforms do not take template arguments";
        return false;
      }
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
      info.isConstructionOnly = true;
      continue;
    }
    if (transform.name == "pod" || transform.name == "gpu_lane") {
      if (!transform.templateArgs.empty()) {
        error = "binding transforms do not take template arguments";
        return false;
      }
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
      continue;
    }
    if (transform.name == "handle") {
      if (transform.templateArgs.size() > 1) {
        error = "handle accepts at most one template argument";
        return false;
      }
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
      continue;
    }
    if (transform.name == "restrict") {
      if (transform.templateArgs.size() != 1) {
        error = "restrict requires a template argument";
        return false;
      }
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
      if (restrictType.has_value()) {
        error = "duplicate restrict transform";
        return false;
      }
      restrictType = transform.templateArgs.front();
      continue;
    }
    if (transform.name == "ghost") {
      // A proof-only binding (docs/architecture/FormalVerificationPlan.md): it has the type of the other transform and
      // is erased after validation.
      if (!transform.templateArgs.empty() || !transform.arguments.empty()) {
        error = "ghost does not accept arguments";
        return false;
      }
      continue;
    }
    if (isBindingQualifierName(transform.name)) {
      if (transform.name == "static") {
        if (sawStatic) {
          error = "duplicate static transform on binding";
          return false;
        }
        sawStatic = true;
      } else {
        if (visibilityTransform.has_value()) {
          error = "binding visibility transforms are mutually exclusive";
          return false;
        }
        visibilityTransform = transform.name;
      }
      if (!transform.templateArgs.empty()) {
        error = "binding transforms do not take template arguments";
        return false;
      }
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
      continue;
    }
    if (transform.name == "align_bytes" || transform.name == "align_kbytes") {
      if (!validateAlignTransform(transform, "binding " + expr.name(), error)) {
        return false;
      }
      continue;
    }
    std::string transformName = transform.name;
    std::vector<std::string> transformTemplateArgs =
        resolveTemplateArgs(transform.templateArgs);
    std::string resolvedTypeLocalText;
    if (resolveTypeLocalText(transform.name, resolvedTypeLocalText)) {
      if (!transform.templateArgs.empty()) {
        error = "type local does not accept template arguments: " +
                transform.name;
        return false;
      }
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
      if (!splitResolvedTypeText(resolvedTypeLocalText,
                                 transformName,
                                 transformTemplateArgs)) {
        return false;
      }
    }
    if (isPrimitiveBindingTypeName(transformName)) {
      if (!transformTemplateArgs.empty()) {
        error = "binding transforms do not take template arguments";
        return false;
      }
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
    }
    // A bare `Pointer` or `Reference` names the program's own struct of that name when one is visible; only the
    // templated spelling is the builtin wrapper (docs/spec/type-system.md, "User Types Named Like Builtin Types").
    const bool wrapperSpelling = spellingNamesBuiltinGenericType(
        transformName,
        transformTemplateArgs.size(),
        !resolveStructTypePath(transformName, namespacePrefix, structTypes).empty());
    if ((transformName == "Pointer" || transformName == "Reference") && wrapperSpelling) {
      // TODO-5249: an optional second template argument names a capability
      // marker (Read/Write/ReadWrite) - Reference<T, Capability>/
      // Pointer<T, Capability>. It is validated and recorded separately in
      // info.typeCapabilityArg; info.typeTemplateArg keeps carrying only T,
      // unchanged, so every existing single-argument consumer is unaffected.
      if (transformTemplateArgs.size() == 2 && !allowCapabilityArg) {
        error = transformName +
                "<T, Capability> is only supported for function parameters "
                "and local bindings today (TODO-5249/TODO-5251)";
        return false;
      }
      if (transformTemplateArgs.size() != 1 &&
          !(allowCapabilityArg && transformTemplateArgs.size() == 2)) {
        error = transformName + " requires a template argument";
        return false;
      }
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
      if (!typeName.empty()) {
        error = "binding requires exactly one type";
        return false;
      }
      if (transformTemplateArgs.size() == 2) {
        const std::string &capability = transformTemplateArgs.back();
        if (capability != "Read" && capability != "Write" && capability != "ReadWrite") {
          error = "unknown " + transformName + " capability: " + capability +
                  " (expected Read, Write, or ReadWrite)";
          return false;
        }
        info.typeCapabilityArg = capability;
        capabilitySourceTypeName = transformName;
      }
      typeName = transformName;
      typeHasTemplate = true;
      info.typeTemplateArg = transformTemplateArgs.front();
      continue;
    }
    if (!transformTemplateArgs.empty()) {
      if (!transform.arguments.empty()) {
        error = "binding transforms do not take arguments";
        return false;
      }
      if (!typeName.empty()) {
        error = "binding requires exactly one type";
        return false;
      }
      const std::string normalizedTypeName = normalizeBindingTypeName(transformName);
      if ((normalizedTypeName == "array" || normalizedTypeName == "vector" || normalizedTypeName == "Buffer") &&
          transformTemplateArgs.size() != 1) {
        if (normalizedTypeName == "array" && transformTemplateArgs.size() > 1) {
          error = "array<T, N> is unsupported; use array<T> (runtime-count array)";
          return false;
        }
        error = normalizedTypeName + " requires exactly one template argument";
        return false;
      }
      if (normalizedTypeName == "map" && transformTemplateArgs.size() != 2) {
        error = "map requires exactly two template arguments";
        return false;
      }
      if (normalizedTypeName == "Task" && transformTemplateArgs.size() != 1) {
        error = "Task requires exactly one template argument";
        return false;
      }
      if (normalizedTypeName == "soa") {
        if (transformTemplateArgs.size() != 1) {
          error = "soa requires exactly one template argument";
          return false;
        }
        if (!isSoaVectorStructElementType(transformTemplateArgs.front(), namespacePrefix, structTypes, importAliases)) {
          error = "soa requires struct element type";
          return false;
        }
        typeName = normalizedTypeName;
        typeHasTemplate = true;
        info.typeTemplateArg = joinTemplateArgs(transformTemplateArgs);
        continue;
      }
      if (transformName == "uninitialized" && transformTemplateArgs.size() != 1) {
        error = "uninitialized requires exactly one template argument";
        return false;
      }
      typeName = transformName;
      typeHasTemplate = true;
      info.typeTemplateArg = joinTemplateArgs(transformTemplateArgs);
      continue;
    }
    if (!transform.arguments.empty()) {
      error = "binding transforms do not take arguments";
      return false;
    }
    if (!typeName.empty()) {
      error = "binding requires exactly one type";
      return false;
    }
    typeName = transformName;
    if (transformName == "Pointer" || transformName == "Reference") {
      // The struct's full path keeps the `typeName == "Pointer"` wrapper checks from reading it as the builtin.
      const std::string userStructPath =
          resolveStructTypePath(transformName, namespacePrefix, structTypes);
      if (!userStructPath.empty()) {
        typeName = userStructPath;
      }
    }
  }
  if (typeName.empty()) {
    typeName = "int";
  }
  if (typeName == "Self") {
    if (structTypes.count(namespacePrefix) == 0) {
      error = "Self is only valid inside struct definitions";
      return false;
    }
    typeName = namespacePrefix;
  }
  if (typeHasTemplate && info.typeTemplateArg == "Self") {
    if (structTypes.count(namespacePrefix) == 0) {
      error = "Self is only valid inside struct definitions";
      return false;
    }
    info.typeTemplateArg = namespacePrefix;
  }
  if (!info.typeCapabilityArg.empty()) {
    // TODO-5249/TODO-5250: cross-check the capability annotation against the
    // binding's actual mutability. A Read view must not also be declared
    // mut, and a Write/ReadWrite view is meaningless without mut (nothing
    // else in this function's binding-info would ever let a write through
    // it). This is the whole of this leaf's compile-time enforcement: it
    // rejects mutating through a Read-capability binding by rejecting the
    // contradictory declaration up front, on top of the existing
    // mutable-binding check that already rejects any write attempted
    // through a non-mut binding.
    if (info.typeCapabilityArg == "Read" && info.isMutable) {
      error = capabilitySourceTypeName + "<" + info.typeTemplateArg +
              ", Read> binding cannot be mut";
      return false;
    }
    if ((info.typeCapabilityArg == "Write" || info.typeCapabilityArg == "ReadWrite") &&
        !info.isMutable) {
      error = capabilitySourceTypeName + "<" + info.typeTemplateArg + ", " +
              info.typeCapabilityArg + "> binding requires mut";
      return false;
    }
  }
  restrictTypeOut = restrictType;
  std::string fullType = typeName;
  if (typeHasTemplate) {
    fullType += "<" + info.typeTemplateArg + ">";
  }
  auto resolveAdditionalNominalTypePath = [&](const std::string &candidate) -> std::string {
    if (additionalNominalTypes == nullptr || candidate.empty()) {
      return {};
    }
    if (candidate.front() == '/') {
      if (additionalNominalTypes->count(candidate) > 0) {
        return candidate;
      }
      const size_t specializationMarker = candidate.rfind("__t");
      if (specializationMarker != std::string::npos &&
          specializationMarker + 3 < candidate.size()) {
        bool hasHexSuffix = true;
        for (size_t i = specializationMarker + 3; i < candidate.size(); ++i) {
          if (std::isxdigit(static_cast<unsigned char>(candidate[i])) == 0) {
            hasHexSuffix = false;
            break;
          }
        }
        if (hasHexSuffix) {
          const std::string unspecialized = candidate.substr(0, specializationMarker);
          if (additionalNominalTypes->count(unspecialized) > 0) {
            return unspecialized;
          }
          const size_t arityMarker = unspecialized.rfind("__arity");
          if (arityMarker != std::string::npos) {
            const std::string family = unspecialized.substr(0, arityMarker);
            if (additionalNominalTypes->count(family) > 0) {
              return family;
            }
          }
        }
      }
      return {};
    }
    if (!namespacePrefix.empty()) {
      const size_t lastSlash = namespacePrefix.find_last_of('/');
      const std::string_view suffix = lastSlash == std::string::npos
                                          ? std::string_view(namespacePrefix)
                                          : std::string_view(namespacePrefix).substr(lastSlash + 1);
      if (suffix == candidate && additionalNominalTypes->count(namespacePrefix) > 0) {
        return namespacePrefix;
      }
      std::string prefix = namespacePrefix;
      while (!prefix.empty()) {
        const std::string scoped = prefix + "/" + candidate;
        if (additionalNominalTypes->count(scoped) > 0) {
          return scoped;
        }
        const size_t slash = prefix.find_last_of('/');
        if (slash == std::string::npos) {
          break;
        }
        prefix = prefix.substr(0, slash);
      }
    }
    const std::string root = "/" + candidate;
    if (additionalNominalTypes->count(root) > 0) {
      return root;
    }
    auto importIt = importAliases.find(candidate);
    if (importIt != importAliases.end() &&
        additionalNominalTypes->count(importIt->second) > 0) {
      return importIt->second;
    }
    return {};
  };
  if (!isPrimitiveBindingTypeName(typeName) && !typeHasTemplate) {
    std::string resolved = resolveStructTypePath(typeName, namespacePrefix, structTypes);
    if (resolved.empty()) {
      auto importIt = importAliases.find(typeName);
      if (importIt != importAliases.end() && structTypes.count(importIt->second) > 0) {
        resolved = importIt->second;
      }
    }
    if (resolved.empty()) {
      resolved = resolveAdditionalNominalTypePath(typeName);
    }
    if (resolved.empty()) {
      auto isGeneratedNominalSpecialization = [](const std::string &candidate) {
        const size_t specializationMarker = candidate.rfind("__t");
        if (specializationMarker == std::string::npos ||
            specializationMarker + 3 >= candidate.size()) {
          return false;
        }
        for (size_t i = specializationMarker + 3; i < candidate.size(); ++i) {
          if (std::isxdigit(static_cast<unsigned char>(candidate[i])) == 0) {
            return false;
          }
        }
        return candidate.find('/') != std::string::npos;
      };
      if (typeName != "FileError" && !isGeneratedNominalSpecialization(typeName)) {
        error = "unsupported binding type: " + typeName;
        return false;
      }
    }
  }
  auto isStructTypeName = [&](const std::string &candidate) -> bool {
    if (candidate.empty() || candidate.find('<') != std::string::npos) {
      return false;
    }
    std::string resolved = resolveStructTypePath(candidate, namespacePrefix, structTypes);
    if (!resolved.empty()) {
      return true;
    }
    auto importIt = importAliases.find(candidate);
    if (importIt != importAliases.end()) {
      return structTypes.count(importIt->second) > 0;
    }
    return !resolveAdditionalNominalTypePath(candidate).empty();
  };
  auto trimTypeText = [](const std::string &value) -> std::string {
    size_t start = 0;
    while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start])) != 0) {
      ++start;
    }
    size_t end = value.size();
    while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) {
      --end;
    }
    return value.substr(start, end - start);
  };
  auto containsUninitializedType = [&](const std::string &text) -> bool {
    std::function<bool(const std::string &)> contains;
    contains = [&](const std::string &value) -> bool {
      std::string trimmed = trimTypeText(value);
      if (trimmed.empty()) {
        return false;
      }
      if (!trimmed.empty() && trimmed[0] == '/') {
        trimmed.erase(0, 1);
      }
      std::string base;
      std::string arg;
      if (splitTemplateTypeName(trimmed, base, arg)) {
        base = trimTypeText(base);
        if (!base.empty() && base[0] == '/') {
          base.erase(0, 1);
        }
        if (base == "uninitialized") {
          return true;
        }
        std::vector<std::string> args;
        if (splitTopLevelTemplateArgs(arg, args)) {
          for (const auto &entry : args) {
            if (contains(entry)) {
              return true;
            }
          }
        }
        return false;
      }
      return trimmed == "uninitialized";
    };
    return contains(text);
  };
  auto extractTopLevelUninitializedTarget = [&](const std::string &typeText, std::string &innerTypeOut) -> bool {
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(trimTypeText(typeText), base, argText)) {
      return false;
    }
    if (normalizeBindingTypeName(trimTypeText(base)) != "uninitialized") {
      return false;
    }
    innerTypeOut = trimTypeText(argText);
    return !innerTypeOut.empty();
  };
  auto isSupportedPointerReferenceTarget = [&](const std::string &targetType, std::string &unsupportedError) -> bool {
    const std::string normalizedTarget = normalizeBindingTypeName(targetType);
    if (isPrimitiveBindingTypeName(normalizedTarget) || isStructTypeName(normalizedTarget) ||
        normalizedTarget == "FileError") {
      return true;
    }

    std::string base;
    std::string arg;
    if (!splitTemplateTypeName(targetType, base, arg)) {
      unsupportedError = targetType;
      return false;
    }

    base = normalizeBindingTypeName(base);
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(arg, args)) {
      unsupportedError = targetType;
      return false;
    }

    if ((base == "array" || base == "vector" || base == "soa" || base == "Buffer" || base == "File") &&
        args.size() == 1) {
      return true;
    }
    if (base == "map" && args.size() == 2) {
      return true;
    }
    if (base == "Result" && (args.size() == 1 || args.size() == 2)) {
      return true;
    }

    unsupportedError = targetType;
    return false;
  };
  auto isSupportedArgsUninitializedElementType = [&](const std::string &elementType, std::string &elementError) -> bool {
    elementError.clear();
    std::string elementBase;
    std::string elementArgText;
    if (!splitTemplateTypeName(trimTypeText(elementType), elementBase, elementArgText)) {
      return false;
    }
    elementBase = normalizeBindingTypeName(trimTypeText(elementBase));
    const bool isPointerElement = elementBase == "Pointer";
    const bool isReferenceElement = elementBase == "Reference";
    if (!isPointerElement && !isReferenceElement) {
      return false;
    }
    std::vector<std::string> elementArgs;
    if (!splitTopLevelTemplateArgs(elementArgText, elementArgs) || elementArgs.size() != 1) {
      return false;
    }

    std::string targetType = elementArgs.front();
    if (extractTopLevelUninitializedTarget(targetType, targetType)) {
      if (containsUninitializedType(targetType)) {
        elementError = isPointerElement ? "uninitialized storage is not allowed in pointer targets"
                                        : "uninitialized storage is not allowed in reference targets";
        return false;
      }
    } else if (containsUninitializedType(elementArgs.front())) {
      elementError = "uninitialized storage is not allowed as template argument to user-defined types";
      return false;
    }

    std::string unsupportedTarget;
    if (!isSupportedPointerReferenceTarget(targetType, unsupportedTarget)) {
      elementError = isPointerElement ? "unsupported pointer target type: " + unsupportedTarget
                                      : "unsupported reference target type: " + unsupportedTarget;
      return false;
    }
    return true;
  };
  const std::string normalizedTypeName = normalizeBindingTypeName(typeName);
  if (typeHasTemplate &&
      (normalizedTypeName == "array" || normalizedTypeName == "vector" || normalizedTypeName == "Buffer")) {
    if (containsUninitializedType(info.typeTemplateArg)) {
      error = "uninitialized storage is not allowed in " + normalizedTypeName + " element types";
      return false;
    }
  }
  if (typeHasTemplate && normalizedTypeName == "map") {
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(info.typeTemplateArg, args) || args.size() != 2) {
      error = "map requires exactly two template arguments";
      return false;
    }
    if (containsUninitializedType(args[0]) || containsUninitializedType(args[1])) {
      error = "uninitialized storage is not allowed in map key/value types";
      return false;
    }
  }
  if (typeHasTemplate && normalizedTypeName != "Pointer" && normalizedTypeName != "Reference" &&
      normalizedTypeName != "uninitialized" && normalizedTypeName != "array" &&
      normalizedTypeName != "vector" && normalizedTypeName != "map" && normalizedTypeName != "Buffer" &&
      normalizedTypeName != "Result" && normalizedTypeName != "args") {
    if (containsUninitializedType(info.typeTemplateArg)) {
      error = "uninitialized storage is not allowed as template argument to user-defined types";
      return false;
    }
  }
  if (typeHasTemplate && normalizedTypeName == "args" && containsUninitializedType(info.typeTemplateArg)) {
    std::string elementError;
    if (!isSupportedArgsUninitializedElementType(info.typeTemplateArg, elementError)) {
      error = elementError.empty() ? "uninitialized storage is not allowed as template argument to user-defined types"
                                   : elementError;
      return false;
    }
  }
  if (typeHasTemplate && typeName == "Pointer") {
    if (info.typeTemplateArg.empty()) {
      error = "Pointer requires a template argument";
      return false;
    }
    std::string pointerTargetType = info.typeTemplateArg;
    if (extractTopLevelUninitializedTarget(info.typeTemplateArg, pointerTargetType)) {
      if (containsUninitializedType(pointerTargetType)) {
        error = "uninitialized storage is not allowed in pointer targets";
        return false;
      }
    } else if (containsUninitializedType(info.typeTemplateArg)) {
      error = "uninitialized storage is not allowed in pointer targets";
      return false;
    }
    std::string unsupportedTarget;
    if (!isSupportedPointerReferenceTarget(pointerTargetType, unsupportedTarget)) {
      error = "unsupported pointer target type: " + unsupportedTarget;
      return false;
    }
  }
  if (typeHasTemplate && typeName == "Reference") {
    if (info.typeTemplateArg.empty()) {
      error = "Reference requires a template argument";
      return false;
    }
    std::string referenceTargetType = info.typeTemplateArg;
    if (extractTopLevelUninitializedTarget(info.typeTemplateArg, referenceTargetType)) {
      if (containsUninitializedType(referenceTargetType)) {
        error = "uninitialized storage is not allowed in reference targets";
        return false;
      }
    } else if (containsUninitializedType(info.typeTemplateArg)) {
      error = "uninitialized storage is not allowed in reference targets";
      return false;
    }
    std::string unsupportedTarget;
    if (!isSupportedPointerReferenceTarget(referenceTargetType, unsupportedTarget)) {
      error = "unsupported reference target type: " + unsupportedTarget;
      return false;
    }
  }
  if (isPrimitiveBindingTypeName(typeName)) {
    info.typeName = typeName;
    return true;
  }
  if (typeHasTemplate) {
    info.typeName = typeName;
    return true;
  }
  info.typeName = typeName;
  return true;
}

bool isParam(const std::vector<ParameterInfo> &params, const std::string &name) {
  for (const auto &param : params) {
    if (param.name == name) {
      return true;
    }
  }
  return false;
}

std::string typeNameForReturnKind(ReturnKind kind) {
  switch (kind) {
  case ReturnKind::Int:
    return "i32";
  case ReturnKind::Int64:
    return "i64";
  case ReturnKind::UInt64:
    return "u64";
  case ReturnKind::UInt8:
    return "u8";
  case ReturnKind::Int8:
    return "i8";
  case ReturnKind::Int16:
    return "i16";
  case ReturnKind::UInt16:
    return "u16";
  case ReturnKind::UInt32:
    return "u32";
  case ReturnKind::Bool:
    return "bool";
  case ReturnKind::String:
    return "string";
  case ReturnKind::Float32:
    return "f32";
  case ReturnKind::Float64:
    return "f64";
  case ReturnKind::Integer:
    return "integer";
  case ReturnKind::Decimal:
    return "decimal";
  case ReturnKind::Complex:
    return "complex";
  case ReturnKind::Array:
    return "array";
  default:
    return "";
  }
}

std::string expectedBindingTypeText(const BindingInfo &binding) {
  if (binding.typeName.empty()) {
    return std::string();
  }
  if (binding.typeTemplateArg.empty()) {
    return binding.typeName;
  }
  return binding.typeName + "<" + binding.typeTemplateArg + ">";
}

bool isSoftwareNumericParamCompatible(ReturnKind expectedKind, ReturnKind actualKind) {
  auto isSoftwareIntegerKind = [](ReturnKind kind) {
    return isSignedIntegerReturnKind(kind) || isUnsignedIntegerReturnKind(kind) ||
           kind == ReturnKind::Bool || kind == ReturnKind::Integer;
  };
  auto isSoftwareDecimalKind = [&](ReturnKind kind) {
    return isSoftwareIntegerKind(kind) || kind == ReturnKind::Float32 ||
           kind == ReturnKind::Float64 || kind == ReturnKind::Decimal;
  };
  switch (expectedKind) {
  case ReturnKind::Int:
  case ReturnKind::Int64:
  case ReturnKind::UInt64:
  case ReturnKind::UInt8:
  case ReturnKind::Int8:
  case ReturnKind::Int16:
  case ReturnKind::UInt16:
  case ReturnKind::UInt32:
  case ReturnKind::Integer:
    return isSoftwareIntegerKind(actualKind);
  case ReturnKind::Float32:
  case ReturnKind::Float64:
    // An integer or bool value converts to a float only through `convert<T>(...)`; a plain literal is retyped by
    // its expected type before validation.
    return actualKind == ReturnKind::Float32 || actualKind == ReturnKind::Float64 ||
           actualKind == ReturnKind::Decimal;
  case ReturnKind::Decimal:
    return isSoftwareDecimalKind(actualKind);
  case ReturnKind::Complex:
    return isSoftwareDecimalKind(actualKind) || actualKind == ReturnKind::Complex;
  default:
    return false;
  }
}

ReturnKind combineInferredNumericKinds(ReturnKind left, ReturnKind right) {
  if (left == ReturnKind::Unknown || right == ReturnKind::Unknown) {
    return ReturnKind::Unknown;
  }
  if (left == ReturnKind::Bool || right == ReturnKind::Bool || left == ReturnKind::String ||
      right == ReturnKind::String || left == ReturnKind::Void || right == ReturnKind::Void ||
      left == ReturnKind::Array || right == ReturnKind::Array) {
    return ReturnKind::Unknown;
  }
  if (left == ReturnKind::Float64 || right == ReturnKind::Float64) {
    return ReturnKind::Float64;
  }
  if (left == ReturnKind::Float32 || right == ReturnKind::Float32) {
    return ReturnKind::Float32;
  }
  if (isNarrowIntegerReturnKind(left) || isNarrowIntegerReturnKind(right)) {
    return left == right ? left : ReturnKind::Unknown;
  }
  if (left == ReturnKind::UInt8 || right == ReturnKind::UInt8) {
    return (left == ReturnKind::UInt8 && right == ReturnKind::UInt8) ? ReturnKind::UInt8
                                                                     : ReturnKind::Unknown;
  }
  if (left == ReturnKind::UInt64 || right == ReturnKind::UInt64) {
    return (left == ReturnKind::UInt64 && right == ReturnKind::UInt64) ? ReturnKind::UInt64
                                                                       : ReturnKind::Unknown;
  }
  if (left == ReturnKind::Int64 || right == ReturnKind::Int64) {
    if ((left == ReturnKind::Int64 || left == ReturnKind::Int) &&
        (right == ReturnKind::Int64 || right == ReturnKind::Int)) {
      return ReturnKind::Int64;
    }
    return ReturnKind::Unknown;
  }
  if (left == ReturnKind::Int && right == ReturnKind::Int) {
    return ReturnKind::Int;
  }
  return ReturnKind::Unknown;
}

bool isSyntheticBlockValueBinding(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call || !expr.isBinding || expr.isMethodCall ||
      expr.name() != "block") {
    return false;
  }
  if (expr.args().size() != 1 || !expr.templateArgs().empty() ||
      hasNamedArguments(expr.argNames())) {
    return false;
  }
  if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return false;
  }
  return expr.transforms().empty();
}

bool isSumDefinition(const Definition &def) {
  for (const auto &transform : def.transforms) {
    if (transform.name == "sum") {
      return true;
    }
  }
  return false;
}

const char *exprKindName(Expr::Kind kind) {
  switch (kind) {
  case Expr::Kind::Literal:
    return "Literal";
  case Expr::Kind::BoolLiteral:
    return "BoolLiteral";
  case Expr::Kind::FloatLiteral:
    return "FloatLiteral";
  case Expr::Kind::StringLiteral:
    return "StringLiteral";
  case Expr::Kind::Name:
    return "Name";
  case Expr::Kind::Call:
    return "Call";
  }
  return "Unknown";
}

bool isIfBlockEnvelope(const Expr &expr) {
  return expr.kind() == Expr::Kind::Call && !expr.isBinding && !expr.isMethodCall &&
         expr.args().empty() && expr.templateArgs().empty() &&
         !hasNamedArguments(expr.argNames()) &&
         (expr.hasBodyArguments || !expr.bodyArguments().empty());
}

const Expr *getIfBlockEnvelopeValueExpr(const Expr &expr) {
  if (!isIfBlockEnvelope(expr)) {
    return nullptr;
  }
  const Expr *valueExpr = nullptr;
  for (const auto &bodyExpr : expr.bodyArguments()) {
    if (bodyExpr.isBinding) {
      if (isSyntheticBlockValueBinding(bodyExpr)) {
        valueExpr = &bodyExpr.args().front();
      }
      continue;
    }
    if (isReturnCall(bodyExpr) && bodyExpr.args().size() == 1) {
      valueExpr = &bodyExpr.args().front();
      break;
    }
    valueExpr = &bodyExpr;
  }
  return valueExpr;
}

} // namespace primec::semantics
