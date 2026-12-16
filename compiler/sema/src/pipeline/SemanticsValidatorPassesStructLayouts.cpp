#include "typecheck/TypeChecker.h"
#include "typecheck/NameResolver.h"
#include "primec/support/Hash.h"
#include "definitions/CStructLayoutOfDefinition.h"

#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <limits>
#include <sstream>

namespace primec::semantics {

bool TypeChecker::validateStructLayouts() {
  auto failPassesStructLayoutsDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failInContext(
        nullptr, diagnostics_.currentDefinition(), std::move(message));
  };
  struct LayoutInfo {
    uint32_t sizeBytes = 0;
    uint32_t alignmentBytes = 1;
  };
  auto isStructDefinition = [&](const Definition &def) {
    bool hasStruct = false;
    bool hasReturn = false;
    for (const auto &transform : def.transforms) {
      if (transform.name == "sum") {
        return false;
      }
      if (transform.name == "return") {
        hasReturn = true;
      }
      if (isStructTransformName(transform.name)) {
        hasStruct = true;
      }
    }
    if (hasStruct) {
      return true;
    }
    if (hasReturn || !def.parameters.empty() || def.hasReturnStatement || def.returnExpr.has_value()) {
      return false;
    }
    for (const auto &stmt : def.statements) {
      if (!stmt.isBinding) {
        return false;
      }
    }
    return true;
  };
  auto alignTo = [](uint32_t value, uint32_t alignment) -> uint32_t {
    if (alignment == 0) {
      return value;
    }
    uint32_t remainder = value % alignment;
    if (remainder == 0) {
      return value;
    }
    return value + (alignment - remainder);
  };
  auto extractAlignment = [&](const std::vector<Transform> &transforms,
                              const std::string &context,
                              uint32_t &alignmentOut,
                              bool &hasAlignment) -> bool {
    alignmentOut = 1;
    hasAlignment = false;
    for (const auto &transform : transforms) {
      if (transform.name != "align_bytes" && transform.name != "align_kbytes") {
        continue;
      }
      if (hasAlignment) {
        return failPassesStructLayoutsDiagnostic("duplicate " + transform.name + " transform on " + context);
      }
      if (!validateAlignTransform(transform, context, diagnostics_.error())) {
        return failPassesStructLayoutsDiagnostic(diagnostics_.error());
      }
      auto parsePositiveInt = [](const std::string &text, int &valueOut) -> bool {
        std::string digits = text;
        if (digits.size() > 3 && digits.compare(digits.size() - 3, 3, "i32") == 0) {
          digits.resize(digits.size() - 3);
        }
        if (digits.empty()) {
          return false;
        }
        int parsed = 0;
        for (char c : digits) {
          if (!std::isdigit(static_cast<unsigned char>(c))) {
            return false;
          }
          int digit = c - '0';
          if (parsed > (std::numeric_limits<int>::max() - digit) / 10) {
            return false;
          }
          parsed = parsed * 10 + digit;
        }
        if (parsed <= 0) {
          return false;
        }
        valueOut = parsed;
        return true;
      };
      int value = 0;
      if (!parsePositiveInt(transform.arguments[0], value)) {
        return failPassesStructLayoutsDiagnostic(transform.name + " requires a positive integer argument");
      }
      uint64_t bytes = static_cast<uint64_t>(value);
      if (transform.name == "align_kbytes") {
        bytes *= 1024ull;
      }
      if (bytes > std::numeric_limits<uint32_t>::max()) {
        return failPassesStructLayoutsDiagnostic(transform.name + " alignment too large on " + context);
      }
      alignmentOut = static_cast<uint32_t>(bytes);
      hasAlignment = true;
    }
    return true;
  };
  auto resolveUniqueSpecializedStructPath = [&](const std::string &path) -> std::string {
    if (state_.structNames.count(path) > 0) {
      return path;
    }
    if (nameResolver_.ambiguousSpecializationBasePaths().count(path) > 0) {
      return path;
    }
    auto specializedIt = nameResolver_.uniqueSpecializationPathByBase().find(path);
    if (specializedIt != nameResolver_.uniqueSpecializationPathByBase().end() &&
        state_.structNames.count(specializedIt->second) > 0) {
      return specializedIt->second;
    }
    return path;
  };
  auto vectorSpecializationPath = [&](const std::string &typeTemplateArg) -> std::string {
    if (typeTemplateArg.empty()) {
      return {};
    }
    const uint64_t hash = nameHashSkippingWhitespace(typeTemplateArg);
    std::ostringstream out;
    out << canonicalVectorTypeIdentityPrefix()
        << "Vector__t" << std::hex << hash;
    std::string path = out.str();
    return state_.structNames.count(path) > 0 ? path : std::string{};
  };
  auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) -> std::string {
    if (!typeName.empty() && typeName[0] == '/') {
      return resolveUniqueSpecializedStructPath(typeName);
    }
    std::string resolved = resolveUniqueSpecializedStructPath(resolveTypePath(typeName, namespacePrefix));
    std::string current = namespacePrefix;
    while (true) {
      if (!current.empty()) {
        std::string direct = current + "/" + typeName;
        if (state_.structNames.count(direct) > 0) {
          return resolveUniqueSpecializedStructPath(direct);
        }
        if (current.size() > typeName.size()) {
          const size_t start = current.size() - typeName.size();
          if (start > 0 && current[start - 1] == '/' &&
              current.compare(start, typeName.size(), typeName) == 0 &&
              state_.structNames.count(current) > 0) {
            return resolveUniqueSpecializedStructPath(current);
          }
        }
      } else {
        std::string root = "/" + typeName;
        if (state_.structNames.count(root) > 0) {
          return resolveUniqueSpecializedStructPath(root);
        }
      }
      if (current.empty()) {
        break;
      }
      const size_t slash = current.find_last_of('/');
      if (slash == std::string::npos || slash == 0) {
        current.clear();
      } else {
        current.erase(slash);
      }
    }
    auto importIt = nameResolver_.importAliases().find(typeName);
    if (importIt != nameResolver_.importAliases().end()) {
      return resolveUniqueSpecializedStructPath(importIt->second);
    }
    if (typeName == "Vector") {
      const std::string vectorPath =
          resolveUniqueSpecializedStructPath(
              canonicalVectorTypeIdentityPrefix() + "Vector");
      if (state_.structNames.count(vectorPath) > 0) {
        return vectorPath;
      }
    }
    return resolved;
  };

  std::unordered_map<std::string, LayoutInfo> layoutCache;
  std::unordered_set<std::string> layoutStack;

  std::function<bool(const Definition &, LayoutInfo &)> computeStructLayout;
  std::function<bool(const BindingInfo &, const std::string &, LayoutInfo &)> typeLayoutForBinding;

  computeStructLayout = [&](const Definition &def, LayoutInfo &out) -> bool {
    SemanticDiagnostics::DefinitionContextScope definitionScope(diagnostics_, def);
    auto isStaticField = [&](const Expr &stmt) -> bool {
      for (const auto &transform : stmt.transforms()) {
        if (transform.name == "static" || transform.name == "ctor_only") {
          return true;
        }
      }
      return false;
    };
    auto cached = layoutCache.find(def.fullPath);
    if (cached != layoutCache.end()) {
      out = cached->second;
      return true;
    }
    if (!layoutStack.insert(def.fullPath).second) {
      return failPassesStructLayoutsDiagnostic("recursive struct layout not supported: " + def.fullPath);
    }
    bool requireNoPadding = false;
    bool requirePlatformPadding = false;
    for (const auto &transform : def.transforms) {
      if (transform.name == "no_padding") {
        requireNoPadding = true;
      } else if (transform.name == "platform_independent_padding") {
        requirePlatformPadding = true;
      }
    }
    uint32_t structAlign = 1;
    uint32_t explicitStructAlign = 1;
    bool hasStructAlign = false;
    if (!extractAlignment(def.transforms, "struct " + def.fullPath, explicitStructAlign, hasStructAlign)) {
      return false;
    }
    uint32_t offset = 0;
    for (const auto &stmt : def.statements) {
      if (!stmt.isBinding || isCompileTimeTypeBinding(stmt)) {
        continue;
      }
      const bool fieldIsStatic = isStaticField(stmt);
      BindingInfo binding;
      if (!inference_.resolveStructFieldBinding(def, stmt, binding)) {
        return failPassesStructLayoutsDiagnostic(diagnostics_.error());
      }
      // A struct-typed field (static or not) initialized with a bare scalar
      // (`[ShaderLibrary] shader{0i32}`) is not a construction: the scalar
      // would stand in for the struct's address. Require a struct value.
      if (def.templateArgs.empty() && stmt.args().size() == 1 && binding.typeTemplateArg.empty() &&
          !hasNamedArguments(stmt.argNames())) {
        const std::string fieldTypeName = normalizeBindingTypeName(binding.typeName);
        const std::string expectedStruct = semantics::resolveStructTypePath(
            fieldTypeName, def.namespacePrefix, state_.structNames);
        if (!expectedStruct.empty() && state_.structNames.count(expectedStruct) > 0 &&
            returnKindForTypeName(fieldTypeName) == ReturnKind::Unknown) {
          const std::vector<ParameterInfo> noParams;
          const std::unordered_map<std::string, BindingInfo> noLocals;
          switch (inference_.inferExprReturnKind(stmt.args().front(), noParams, noLocals)) {
          case ReturnKind::Int:
          case ReturnKind::Int64:
          case ReturnKind::UInt64:
          case ReturnKind::UInt8:
          case ReturnKind::Int8:
          case ReturnKind::Int16:
          case ReturnKind::UInt16:
          case ReturnKind::UInt32:
          case ReturnKind::Float32:
          case ReturnKind::Float64:
          case ReturnKind::Bool:
          case ReturnKind::String:
            return failPassesStructLayoutsDiagnostic(
                "struct field initializer type mismatch: " + def.fullPath + "/" + stmt.name() +
                " expected " + expectedStruct +
                ", got a scalar; construct it with labeled entries or " + fieldTypeName + "{...}");
          default:
            break;
          }
        }
      }
      if (fieldIsStatic) {
        continue;
      }
      if (def.templateArgs.empty() && stmt.args().size() == 1 && binding.typeTemplateArg.empty()) {
        const std::string expectedStruct = semantics::resolveStructTypePath(
            normalizeBindingTypeName(binding.typeName), def.namespacePrefix, state_.structNames);
        if (!expectedStruct.empty()) {
          const std::vector<ParameterInfo> noParams;
          const std::unordered_map<std::string, BindingInfo> noLocals;
          const std::string actualStruct =
              inference_.inferStructReturnPath(stmt.args().front(), noParams, noLocals);
          if (state_.structNames.count(actualStruct) > 0 &&
              actualStruct.substr(0, actualStruct.find("__t")) !=
                  expectedStruct.substr(0, expectedStruct.find("__t"))) {
            return failPassesStructLayoutsDiagnostic(
                "struct field initializer type mismatch: " + def.fullPath + "/" + stmt.name() +
                " expected " + expectedStruct + ", got " + actualStruct);
          }
        }
      }
      LayoutInfo fieldLayout;
      if (!typeLayoutForBinding(binding, def.namespacePrefix, fieldLayout)) {
        return false;
      }
      uint32_t explicitFieldAlign = 1;
      bool hasFieldAlign = false;
      const std::string fieldContext = "field " + def.fullPath + "/" + stmt.name();
      if (!extractAlignment(stmt.transforms(), fieldContext, explicitFieldAlign, hasFieldAlign)) {
        return false;
      }
      if (hasFieldAlign && explicitFieldAlign < fieldLayout.alignmentBytes) {
        return failPassesStructLayoutsDiagnostic("alignment requirement on " + fieldContext +
                                                 " is smaller than required alignment of " +
                                                 std::to_string(fieldLayout.alignmentBytes));
      }
      uint32_t fieldAlign = hasFieldAlign ? std::max(explicitFieldAlign, fieldLayout.alignmentBytes)
                                          : fieldLayout.alignmentBytes;
      uint32_t *activeOffset = &offset;
      uint32_t alignedOffset = alignTo(*activeOffset, fieldAlign);
      if (requireNoPadding && alignedOffset != *activeOffset) {
        return failPassesStructLayoutsDiagnostic("no_padding disallows alignment padding on " + fieldContext);
      }
      if (requirePlatformPadding && alignedOffset != *activeOffset && !hasFieldAlign) {
        return failPassesStructLayoutsDiagnostic("platform_independent_padding requires explicit alignment on " +
                                                 fieldContext);
      }
      *activeOffset = alignedOffset + fieldLayout.sizeBytes;
      if (!fieldIsStatic) {
        structAlign = std::max(structAlign, fieldAlign);
      }
    }
    if (hasStructAlign && explicitStructAlign < structAlign) {
      return failPassesStructLayoutsDiagnostic("alignment requirement on struct " + def.fullPath +
                                               " is smaller than required alignment of " +
                                               std::to_string(structAlign));
    }
    structAlign = hasStructAlign ? std::max(structAlign, explicitStructAlign) : structAlign;
    uint32_t totalSize = alignTo(offset, structAlign);
    if (requireNoPadding && totalSize != offset) {
      return failPassesStructLayoutsDiagnostic("no_padding disallows trailing padding on struct " + def.fullPath);
    }
    if (requirePlatformPadding && totalSize != offset && !hasStructAlign) {
      return failPassesStructLayoutsDiagnostic("platform_independent_padding requires explicit struct alignment on struct " +
                                               def.fullPath);
    }
    LayoutInfo layout{totalSize, structAlign};
    layoutCache.emplace(def.fullPath, layout);
    layoutStack.erase(def.fullPath);
    out = layout;
    return true;
  };

  typeLayoutForBinding = [&](const BindingInfo &binding,
                             const std::string &namespacePrefix,
                             LayoutInfo &layoutOut) -> bool {
    std::string normalized = normalizeBindingTypeName(binding.typeName);
    if (normalized == "i32" || normalized == "int" || normalized == "f32") {
      layoutOut = {4u, 4u};
      return true;
    }
    if (normalized == "i64" || normalized == "u64" || normalized == "f64") {
      layoutOut = {8u, 8u};
      return true;
    }
    if (normalized == "bool" || normalized == "u8") {
      layoutOut = {1u, 1u};
      return true;
    }
    if (normalized == "string") {
      layoutOut = {8u, 8u};
      return true;
    }
    if (normalized == "Pointer" || normalized == "Reference") {
      layoutOut = {8u, 8u};
      return true;
    }
    if (normalized == "array" || normalized == "vector" ||
        normalized == "map" ||
        isExperimentalCollectionBackingTypeName("map", "Map", normalized) ||
        normalized == "soa") {
      layoutOut = {8u, 8u};
      return true;
    }
    if (normalized == "Result") {
      if (binding.typeTemplateArg.empty()) {
        return failPassesStructLayoutsDiagnostic("Result requires one or two template arguments");
      }
      std::vector<std::string> args;
      if (!splitTopLevelTemplateArgs(binding.typeTemplateArg, args) ||
          (args.size() != 1 && args.size() != 2)) {
        return failPassesStructLayoutsDiagnostic("Result requires one or two template arguments");
      }
      layoutOut = (args.size() == 1) ? LayoutInfo{4u, 4u} : LayoutInfo{8u, 8u};
      return true;
    }
    if (normalized == "uninitialized") {
      if (binding.typeTemplateArg.empty()) {
        return failPassesStructLayoutsDiagnostic("uninitialized requires exactly one template argument");
      }
      std::string base;
      std::string arg;
      BindingInfo inner;
      if (splitTemplateTypeName(binding.typeTemplateArg, base, arg)) {
        if (base == "uninitialized") {
          return failPassesStructLayoutsDiagnostic("nested uninitialized storage is not supported");
        }
        inner.typeName = base;
        inner.typeTemplateArg = arg;
      } else {
        inner.typeName = binding.typeTemplateArg;
      }
      return typeLayoutForBinding(inner, namespacePrefix, layoutOut);
    }
    if (normalized == "i8" || normalized == "i16" || normalized == "u16" || normalized == "u32") {
      return failPassesStructLayoutsDiagnostic("a struct field of type " + normalized +
                                               " is not supported yet");
    }
    std::string structPath = resolveStructTypePath(binding.typeName, namespacePrefix);
    auto defIt = state_.defMap.find(structPath);
    if (defIt == state_.defMap.end() && normalized == "Vector") {
      const std::string vectorPath = vectorSpecializationPath(binding.typeTemplateArg);
      if (!vectorPath.empty()) {
        structPath = vectorPath;
        defIt = state_.defMap.find(structPath);
      }
    }
    if (defIt == state_.defMap.end()) {
      return failPassesStructLayoutsDiagnostic("unknown struct type for layout: " + binding.typeName);
    }
    LayoutInfo nested;
    if (!computeStructLayout(*defIt->second, nested)) {
      return false;
    }
    layoutOut = nested;
    return true;
  };

  const CStructLookup cStructLookup = programCStructLookup(state_.program.definitions);
  for (const auto &def : state_.program.definitions) {
    SemanticDiagnostics::DefinitionContextScope definitionScope(diagnostics_, def);
    if (hasCLayoutTransforms(def)) {
      // `layout(c)` fixes the C-ABI shape of a struct: its fields are checked against the C types first.
      if (const std::string problem = cLayoutDeclarationProblem(def); !problem.empty()) {
        return failPassesStructLayoutsDiagnostic(problem + ": " + def.fullPath);
      }
      if (!isStructDefinition(def)) {
        return failPassesStructLayoutsDiagnostic("layout(c) must mark a struct: " + def.fullPath);
      }
      CDefinitionLayout cLayout;
      std::string problem;
      if (!computeDefinitionCLayout(def, cStructLookup, cLayout, problem)) {
        return failPassesStructLayoutsDiagnostic(problem + ": " + def.fullPath);
      }
    }
    if (!isStructDefinition(def)) {
      continue;
    }
    LayoutInfo layout;
    if (!computeStructLayout(def, layout)) {
      return false;
    }
  }
  return true;
}

}  // namespace primec::semantics
