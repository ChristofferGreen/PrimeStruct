#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/support/Hash.h"

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructFieldBindingHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/frontend/FrontendSyntax.h"

#include <sstream>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

bool isStructLikeSemanticProductCategory(const std::string &category) {
  return category == "struct" || category == "pod" || category == "handle" || category == "gpu_lane";
}

bool isSpecializedExperimentalVectorStructPath(const std::string &path) {
  std::string normalized = trimTemplateTypeText(path);
  if (!normalized.empty() && normalized.front() != '/') {
    normalized.insert(normalized.begin(), '/');
  }
  return isExperimentalCollectionTypeName(normalized, "vector", "Vector") &&
         normalized.find("__") != std::string::npos;
}

bool isSpecializedExperimentalSoaVectorStructPath(const std::string &path) {
  std::string normalized = trimTemplateTypeText(path);
  if (!normalized.empty() && normalized.front() != '/') {
    normalized.insert(normalized.begin(), '/');
  }
  return normalized.rfind(collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) == 0;
}

std::string scalarKindTypeName(LocalInfo::ValueKind kind) {
  switch (kind) {
  case LocalInfo::ValueKind::Int32:
    return "i32";
  case LocalInfo::ValueKind::Int64:
    return "i64";
  case LocalInfo::ValueKind::UInt64:
    return "u64";
    case LocalInfo::ValueKind::UInt8:
    return "u8";
  case LocalInfo::ValueKind::Bool:
    return "bool";
  case LocalInfo::ValueKind::Float32:
    return "f32";
  case LocalInfo::ValueKind::Float64:
    return "f64";
  case LocalInfo::ValueKind::String:
    return "string";
  default:
    return "";
  }
}

std::string inferVectorLikeStructPathFromLocalInfo(const LocalInfo &localInfo) {
  const std::string normalizedStructTypeName =
      trimTemplateTypeText(localInfo.structTypeName);
  if (localInfo.isSoaVector) {
    if (normalizedStructTypeName.empty()) {
      return collection_helpers::kRootedSoa;
    }

    std::string normalizedStructPath = normalizedStructTypeName;
    if (!normalizedStructPath.empty() && normalizedStructPath.front() != '/') {
      normalizedStructPath.insert(normalizedStructPath.begin(), '/');
    }
    if (isSpecializedExperimentalSoaVectorStructPath(normalizedStructPath)) {
      return normalizedStructPath;
    }
    if (normalizeCollectionBindingTypeName(normalizedStructTypeName) ==
        "soa") {
      return collection_helpers::kRootedSoa;
    }

    std::string elementType = normalizedStructTypeName;
    if (!elementType.empty() && elementType.front() == '/') {
      elementType.erase(elementType.begin());
    }
    return specializedExperimentalSoaVectorStructPathForElementType(
        elementType);
  }

  if (normalizedStructTypeName.empty()) {
    const std::string elementType = scalarKindTypeName(localInfo.valueKind);
    if (!elementType.empty()) {
      return specializedCollectionVectorRecordPathForElementType(elementType);
    }
    return collection_helpers::kRootedVector;
  }

  std::string normalizedStructPath = normalizedStructTypeName;
  if (!normalizedStructPath.empty() && normalizedStructPath.front() != '/') {
    normalizedStructPath.insert(normalizedStructPath.begin(), '/');
  }
  if (isSpecializedExperimentalVectorStructPath(normalizedStructPath)) {
    return normalizedStructPath;
  }
  if (normalizeCollectionBindingTypeName(normalizedStructTypeName) ==
      "vector") {
    const std::string elementType = scalarKindTypeName(localInfo.valueKind);
    if (!elementType.empty()) {
      return specializedCollectionVectorRecordPathForElementType(elementType);
    }
    return collection_helpers::kRootedVector;
  }

  std::string elementType = normalizedStructTypeName;
  if (!elementType.empty() && elementType.front() == '/') {
    elementType.erase(elementType.begin());
  }
  return specializedCollectionVectorRecordPathForElementType(elementType);
}

} // namespace

std::string joinTemplateArgsText(const HirExprStrings &args) {
  std::string out;
  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) {
      out += ", ";
    }
    out += args[i];
  }
  return out;
}

std::string templateSpecializationSuffixForStructType(const std::string &templateArgs) {
  std::string canonical;
  canonical.reserve(templateArgs.size());
  for (unsigned char ch : templateArgs) {
    if (std::isspace(ch) == 0) {
      canonical.push_back(static_cast<char>(ch));
    }
  }
  const uint64_t hash = nameHash(canonical);
  std::ostringstream out;
  out << "__t" << std::hex << hash;
  return out.str();
}

std::string declaredBuiltinVectorReturnElementText(const HirDefinitionView &definition) {
  for (const auto &transform : definition.transforms) {
    std::string base;
    std::string arg;
    if (transform.name == "return" && transform.templateArgs.size() == 1 &&
        splitTemplateTypeName(trimTemplateTypeText(transform.templateArgs.front()), base, arg) &&
        isBuiltinCollectionTypeName(trimTemplateTypeText(base), "vector")) {
      return arg;
    }
  }
  return {};
}

std::string builtinVectorResultElementText(const HirDefinitionView &definition,
                                           const InferredVectorResults *inferred) {
  std::string declared = declaredBuiltinVectorReturnElementText(definition);
  if (!declared.empty() || inferred == nullptr || inferred->empty()) {
    return declared;
  }
  const auto inferredIt = inferred->find(definition.fullPath);
  return inferredIt == inferred->end() ? std::string{} : inferredIt->second;
}

StructTypeResolutionAdapters makeStructTypeResolutionAdapters(
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases) {
  StructTypeResolutionAdapters adapters;
  adapters.resolveStructTypeName = makeResolveStructTypePathFromScope(structNames, importAliases);
  setVectorElementStructResolver(adapters.resolveStructTypeName);
  adapters.applyStructValueInfo = makeApplyStructValueInfoFromBinding(adapters.resolveStructTypeName);
  return adapters;
}

SetupTypeAndStructTypeAdapters makeSetupTypeAndStructTypeAdapters(
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases) {
  SetupTypeAndStructTypeAdapters adapters;
  const SetupTypeAdapters setupTypeAdapters = makeSetupTypeAdapters();
  adapters.valueKindFromTypeName = setupTypeAdapters.valueKindFromTypeName;
  adapters.combineNumericKinds = setupTypeAdapters.combineNumericKinds;
  adapters.structTypeResolutionAdapters = makeStructTypeResolutionAdapters(structNames, importAliases);
  return adapters;
}

StructArrayInfoAdapters makeStructArrayInfoAdapters(
    const StructLayoutFieldIndex &fieldIndex,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName) {
  StructArrayInfoAdapters adapters;
  adapters.resolveStructArrayTypeInfoFromPath =
      makeResolveStructArrayTypeInfoFromLayoutFieldIndex(fieldIndex, valueKindFromTypeName);
  adapters.applyStructArrayInfo = makeApplyStructArrayInfoFromBindingWithLayoutFieldIndex(
      resolveStructTypeName, fieldIndex, valueKindFromTypeName);
  return adapters;
}

std::string nestedBuiltinVectorElementPath(const std::string &innerElementPath) {
  return vectorBuiltinStructNormalizedPath() + "<" + innerElementPath + ">";
}

bool isNestedBuiltinVectorElementPath(const std::string &path,
                                      std::string *innerElementStructPathOut,
                                      bool *innerPackedBytesOut) {
  const std::string prefix = vectorBuiltinStructNormalizedPath() + "<";
  if (path.size() <= prefix.size() + 1 || path.compare(0, prefix.size(), prefix) != 0 ||
      path.back() != '>') {
    return false;
  }
  std::string inner = path.substr(prefix.size(), path.size() - prefix.size() - 1);
  if (innerPackedBytesOut != nullptr) {
    *innerPackedBytesOut = (inner == "u8");
  }
  if (innerElementStructPathOut != nullptr) {
    if (inner.empty() || inner.front() != '/') {
      inner.clear();
    }
    *innerElementStructPathOut = inner;
  }
  return true;
}

bool resolveBuiltinVectorElementStructPath(const std::string &elementText,
                                           const std::string &namespacePrefix,
                                           const ResolveStructTypeNameFn &resolveStructTypeName,
                                           std::string &elementStructPathOut) {
  elementStructPathOut.clear();
  const std::string text = trimTemplateTypeText(elementText);
  if (text.empty()) {
    return false;
  }
  std::string base;
  std::string arg;
  if (splitTemplateTypeName(text, base, arg)) {
    if (isBuiltinCollectionTypeName(trimTemplateTypeText(base), "vector")) {
      std::string innerPath;
      if (!resolveBuiltinVectorElementStructPath(
              arg, namespacePrefix, resolveStructTypeName, innerPath)) {
        return false;
      }
      elementStructPathOut =
          nestedBuiltinVectorElementPath(innerPath.empty() ? trimTemplateTypeText(arg) : innerPath);
      return true;
    }
  } else if (valueKindFromTypeName(text) != LocalInfo::ValueKind::Unknown) {
    return true;
  }
  if (resolveStructTypeName && resolveStructTypeName(text, namespacePrefix, elementStructPathOut)) {
    return true;
  }
  elementStructPathOut.clear();
  return false;
}

void applyUninitializedVectorSlotElementPath(const HirExprView &binding,
                                             const ResolveStructTypeNameFn &resolveStructTypeName,
                                             LocalInfo &info) {
  for (const auto &transform : binding.transforms()) {
    if (transform.name != "Pointer" || transform.templateArgs.size() != 1) {
      continue;
    }
    std::string pointee;
    if (!extractTopLevelUninitializedTypeText(trimTemplateTypeText(transform.templateArgs.front()),
                                              pointee)) {
      return;
    }
    std::string base;
    std::string arg;
    if (!splitTemplateTypeName(pointee, base, arg) ||
        !isBuiltinCollectionTypeName(trimTemplateTypeText(base), "vector")) {
      return;
    }
    std::string elementPath;
    if (resolveBuiltinVectorElementStructPath(
            arg, binding.namespacePrefix(), resolveStructTypeName, elementPath) &&
        !elementPath.empty()) {
      info.vectorElementLifecyclePath = elementPath;
    }
    return;
  }
}

ResolveStructTypeNameFn makeResolveStructTypePathFromScope(
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases) {
  return [structNames, importAliases](
             const std::string &typeName, const std::string &namespacePrefix, std::string &resolvedOut) {
    return resolveStructTypePathFromScope(typeName, namespacePrefix, structNames, importAliases, resolvedOut);
  };
}

bool isWildcardImportPath(const std::string &path, std::string &prefixOut) {
  return primec::isSyntaxWildcardImportPath(path, prefixOut);
}

void buildDefinitionMapAndStructNames(const HirDefinitionViewRange &definitions,
                                      std::unordered_map<std::string, HirDefinitionPtr> &defMapOut,
                                      std::unordered_set<std::string> &structNamesOut) {
  defMapOut.clear();
  structNamesOut.clear();
  defMapOut.reserve(definitions.size());
  for (const auto &def : definitions) {
    defMapOut.emplace(def.fullPath, HirDefinitionPtr(def));
  }

  if (hasHirPublishedFacts()) {
    const auto structTypeMetadata = hirStructTypeMetadataView();
    structNamesOut.reserve(structTypeMetadata.size());
    for (const SemanticProgramTypeMetadata *typeMetadata : structTypeMetadata) {
      if (typeMetadata != nullptr &&
          (isStructLikeSemanticProductCategory(typeMetadata->category) ||
           typeMetadata->category == "sum")) {
        structNamesOut.insert(typeMetadata->fullPath);
      }
    }
    for (const auto &sumMetadata : hirSumTypeMetadata()) {
      if (!sumMetadata.fullPath.empty()) {
        structNamesOut.insert(sumMetadata.fullPath);
      }
    }
  }

  structNamesOut.reserve(structNamesOut.size() + definitions.size());
  for (const auto &def : definitions) {
    if (isStructDefinitionWithProduct(def)) {
      structNamesOut.insert(def.fullPath);
    }
  }
}

void appendStructLayoutFieldsFromFieldBindings(
    const std::unordered_map<std::string, std::vector<LayoutFieldBinding>> &structFieldInfoByName,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const AppendStructLayoutFieldFn &appendStructLayoutField) {
  if (!appendStructLayoutField) {
    return;
  }

  auto isStaticFieldBinding = [](const HirExprView &fieldExpr) {
    for (const auto &transform : fieldExpr.transforms()) {
      if (transform.name == "static" || transform.name == "ctor_only") {
        return true;
      }
    }
    return false;
  };

  for (const auto &entry : structFieldInfoByName) {
    auto defIt = defMap.find(entry.first);
    if (defIt == defMap.end() || defIt->second == nullptr) {
      continue;
    }

    const HirDefinitionView &structDef = *defIt->second;
    std::size_t fieldIndex = 0;
    for (const auto &fieldStmt : structDef.statements) {
      if (!fieldStmt.isBinding || fieldIndex >= entry.second.size()) {
        continue;
      }
      const LayoutFieldBinding *field = nullptr;
      for (const auto &candidate : entry.second) {
        if (!candidate.name.empty() && candidate.name == fieldStmt.name()) {
          field = &candidate;
          break;
        }
      }
      if (field == nullptr) {
        field = &entry.second[fieldIndex];
      }
      ++fieldIndex;

      StructLayoutFieldInfo info;
      info.name = fieldStmt.name();
      info.typeName = field->typeName;
      info.typeTemplateArg = field->typeTemplateArg;
      info.isStatic = isStaticFieldBinding(fieldStmt);
      appendStructLayoutField(entry.first, info);
    }
  }
}

std::unordered_map<std::string, std::string>
buildImportAliasesFromProgram(const std::vector<std::string> &imports,
                              const HirDefinitionViewRange &definitions,
                              const std::unordered_map<std::string, HirDefinitionPtr> &defMap) {
  std::vector<std::string> paths;
  paths.reserve(definitions.size());
  for (const HirDefinitionView &def : definitions) {
    paths.push_back(def.fullPath);
  }
  return primec::buildImportAliasesFromPaths(
      imports, paths, [&](const std::string &path) { return defMap.find(path) != defMap.end(); });
}

bool resolveStructTypePathFromScope(
    const std::string &typeName,
    const std::string &namespacePrefix,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases,
    std::string &resolvedOut) {
  if (typeName.empty()) {
    return false;
  }
  // A template text specializes a struct only when its base (the text before the first `<`) is a struct, so the
  // argument list is split only for such a base.
  const size_t templateOpen = typeName.find('<');
  if (templateOpen != std::string::npos && templateOpen != 0 && typeName.back() == '>') {
    std::string resolvedBase;
    if (resolveStructTypePathFromScope(typeName.substr(0, templateOpen),
                                       namespacePrefix,
                                       structNames,
                                       importAliases,
                                       resolvedBase)) {
      std::string templateBase;
      std::string templateArgText;
      if (splitTemplateTypeName(typeName, templateBase, templateArgText)) {
        const std::string specialized =
            resolvedBase + templateSpecializationSuffixForStructType(templateArgText);
        if (structNames.count(specialized) > 0) {
          resolvedOut = specialized;
          return true;
        }
      }
    }
  }
  if (typeName[0] == '/') {
    if (structNames.count(typeName) > 0) {
      resolvedOut = typeName;
      return true;
    }
    return false;
  }
  if (!namespacePrefix.empty()) {
    if (namespacePrefix.size() > typeName.size() &&
        namespacePrefix.compare(namespacePrefix.size() - typeName.size() - 1,
                                typeName.size() + 1,
                                "/" + typeName) == 0) {
      if (structNames.count(namespacePrefix) > 0) {
        resolvedOut = namespacePrefix;
        return true;
      }
    }
    // A bare type name may refer to a struct declared in an ancestor
    // namespace rather than the immediately enclosing one - e.g. a helper
    // namespace (like GraphicsSubstrate) reopened inside std::gfx whose own
    // functions reference a sibling struct declared directly under std::gfx.
    // Walk up the enclosing namespace chain before giving up.
    std::string prefix = namespacePrefix;
    while (!prefix.empty()) {
      const std::string candidate = prefix + "/" + typeName;
      if (structNames.count(candidate) > 0) {
        resolvedOut = candidate;
        return true;
      }
      const size_t lastSlash = prefix.find_last_of('/');
      if (lastSlash == std::string::npos) {
        break;
      }
      prefix = prefix.substr(0, lastSlash);
    }
  }
  auto importIt = importAliases.find(typeName);
  if (importIt != importAliases.end()) {
    const std::string normalizedAlias = primec::normalizeSyntaxImportAliasTargetPath(importIt->second);
    if (structNames.count(normalizedAlias) > 0) {
      resolvedOut = normalizedAlias;
      return true;
    }
  }
  std::string root = "/" + typeName;
  if (structNames.count(root) > 0) {
    resolvedOut = root;
    return true;
  }
  return false;
}

std::string resolveStructTypePathCandidateFromScope(
    const std::string &typeName,
    const std::string &namespacePrefix,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases) {
  if (!typeName.empty() && typeName[0] == '/') {
    return typeName;
  }
  std::string resolved = namespacePrefix.empty() ? ("/" + typeName) : (namespacePrefix + "/" + typeName);
  if (structNames.count(resolved) > 0) {
    return resolved;
  }
  auto importIt = importAliases.find(typeName);
  if (importIt != importAliases.end()) {
    return primec::normalizeSyntaxImportAliasTargetPath(importIt->second);
  }
  // A struct declared in an enclosing namespace or at the root, as resolveStructTypePathFromScope finds it: a field
  // of a generic struct instantiated with a type argument written elsewhere, such as `/std/http/AppRouter<Counter>`
  // at the root, names that type bare inside the generic struct's namespace.
  std::string prefix = namespacePrefix;
  while (!prefix.empty()) {
    const size_t lastSlash = prefix.find_last_of('/');
    prefix = lastSlash == std::string::npos ? std::string{} : prefix.substr(0, lastSlash);
    const std::string candidate = prefix + "/" + typeName;
    if (structNames.count(candidate) > 0) {
      return candidate;
    }
  }
  return resolved;
}

std::string resolveStructLayoutExprPathFromScope(
    const HirExprView &expr,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::unordered_map<std::string, std::string> &importAliases) {
  if (expr.name().empty()) {
    return "";
  }
  if (expr.name()[0] == '/') {
    return expr.name();
  }
  if (expr.name().find('/') != std::string::npos) {
    return "/" + expr.name();
  }
  if (!expr.namespacePrefix().empty()) {
    const size_t lastSlash = expr.namespacePrefix().find_last_of('/');
    const std::string suffix = lastSlash == std::string::npos
                                   ? expr.namespacePrefix()
                                   : expr.namespacePrefix().substr(lastSlash + 1);
    if (suffix == expr.name() && defMap.count(expr.namespacePrefix()) > 0) {
      return expr.namespacePrefix();
    }
    std::string prefix = expr.namespacePrefix();
    while (!prefix.empty()) {
      std::string candidate = prefix + "/" + expr.name();
      if (defMap.count(candidate) > 0) {
        return candidate;
      }
      const size_t slash = prefix.find_last_of('/');
      if (slash == std::string::npos) {
        break;
      }
      prefix = prefix.substr(0, slash);
    }
    auto importIt = importAliases.find(expr.name());
    if (importIt != importAliases.end()) {
      return primec::normalizeSyntaxImportAliasTargetPath(importIt->second);
    }
    return expr.namespacePrefix() + "/" + expr.name();
  }
  std::string root = "/" + expr.name();
  if (defMap.count(root) > 0) {
    return root;
  }
  auto importIt = importAliases.find(expr.name());
  if (importIt != importAliases.end()) {
    return primec::normalizeSyntaxImportAliasTargetPath(importIt->second);
  }
  return root;
}

bool resolveDefinitionNamespacePrefixFromMap(
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::string &defPath,
    std::string &namespacePrefixOut) {
  auto defIt = defMap.find(defPath);
  if (defIt == defMap.end() || defIt->second == nullptr) {
    return false;
  }
  namespacePrefixOut = defIt->second->namespacePrefix;
  return true;
}

StructLayoutFieldIndex buildStructLayoutFieldIndex(
    std::size_t structReserveHint,
    const EnumerateStructLayoutFieldsFn &enumerateStructLayoutFields) {
  StructLayoutFieldIndex fieldIndex;
  fieldIndex.reserve(structReserveHint);
  if (!enumerateStructLayoutFields) {
    return fieldIndex;
  }
  enumerateStructLayoutFields([&](const std::string &structPath, const StructLayoutFieldInfo &field) {
    fieldIndex[structPath].push_back(field);
  });
  return fieldIndex;
}

bool collectStructLayoutFieldsFromIndex(const StructLayoutFieldIndex &fieldIndex,
                                        const std::string &structPath,
                                        std::vector<StructLayoutFieldInfo> &out) {
  auto fieldIt = fieldIndex.find(structPath);
  if (fieldIt == fieldIndex.end()) {
    return false;
  }
  out = fieldIt->second;
  return true;
}

bool collectStructArrayFieldsFromLayoutIndex(const StructLayoutFieldIndex &fieldIndex,
                                             const std::string &structPath,
                                             std::vector<StructArrayFieldInfo> &out) {
  std::vector<StructLayoutFieldInfo> layoutFields;
  if (!collectStructLayoutFieldsFromIndex(fieldIndex, structPath, layoutFields)) {
    return false;
  }
  out.clear();
  out.reserve(layoutFields.size());
  for (const auto &field : layoutFields) {
    StructArrayFieldInfo info;
    info.typeName = field.typeName;
    info.typeTemplateArg = field.typeTemplateArg;
    info.isStatic = field.isStatic;
    out.push_back(std::move(info));
  }
  return true;
}

bool resolveStructArrayTypeInfoFromLayoutFieldIndex(const std::string &structPath,
                                                    const StructLayoutFieldIndex &fieldIndex,
                                                    const ValueKindFromTypeNameFn &valueKindFromTypeName,
                                                    StructArrayTypeInfo &out) {
  return resolveStructArrayTypeInfoFromPath(
      structPath,
      [&](const std::string &structPathIn, std::vector<StructArrayFieldInfo> &fieldsOut) {
        return collectStructArrayFieldsFromLayoutIndex(fieldIndex, structPathIn, fieldsOut);
      },
      valueKindFromTypeName,
      out);
}

bool resolveStructArrayTypeInfoFromBindingWithLayoutFieldIndex(
    const HirExprView &expr,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const StructLayoutFieldIndex &fieldIndex,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructArrayTypeInfo &out) {
  return resolveStructArrayTypeInfoFromBinding(
      expr,
      resolveStructTypeName,
      [&](const std::string &structPathIn, std::vector<StructArrayFieldInfo> &fieldsOut) {
        return collectStructArrayFieldsFromLayoutIndex(fieldIndex, structPathIn, fieldsOut);
      },
      valueKindFromTypeName,
      out);
}

ResolveStructArrayTypeInfoFn makeResolveStructArrayTypeInfoFromLayoutFieldIndex(
    const StructLayoutFieldIndex &fieldIndex,
    const ValueKindFromTypeNameFn &valueKindFromTypeName) {
  return [fieldIndex, valueKindFromTypeName](const std::string &structPath, StructArrayTypeInfo &out) {
    return resolveStructArrayTypeInfoFromLayoutFieldIndex(
        structPath, fieldIndex, valueKindFromTypeName, out);
  };
}

bool resolveStructArrayTypeInfoFromPath(const std::string &structPath,
                                        const CollectStructArrayFieldsFn &collectStructArrayFields,
                                        const ValueKindFromTypeNameFn &valueKindFromTypeName,
                                        StructArrayTypeInfo &out) {
  out = StructArrayTypeInfo{};
  std::vector<StructArrayFieldInfo> fields;
  if (!collectStructArrayFields(structPath, fields)) {
    return false;
  }
  LocalInfo::ValueKind elementKind = LocalInfo::ValueKind::Unknown;
  int32_t fieldCount = 0;
  for (const auto &field : fields) {
    if (field.isStatic) {
      continue;
    }
    if (!field.typeTemplateArg.empty()) {
      return false;
    }
    LocalInfo::ValueKind kind = valueKindFromTypeName(field.typeName);
    if (kind == LocalInfo::ValueKind::Unknown || kind == LocalInfo::ValueKind::String) {
      return false;
    }
    if (elementKind == LocalInfo::ValueKind::Unknown) {
      elementKind = kind;
    } else if (elementKind != kind) {
      return false;
    }
    ++fieldCount;
  }
  if (fieldCount == 0 || elementKind == LocalInfo::ValueKind::Unknown) {
    return false;
  }
  out.structPath = structPath;
  out.elementKind = elementKind;
  out.fieldCount = fieldCount;
  return true;
}

bool resolveStructArrayTypeInfoFromBinding(
    const HirExprView &expr,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const CollectStructArrayFieldsFn &collectStructArrayFields,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructArrayTypeInfo &out) {
  out = StructArrayTypeInfo{};
  std::string typeName;
  for (const auto &transform : expr.transforms()) {
    if (transform.name == "effects" || transform.name == "capabilities") {
      continue;
    }
    if (isBindingQualifierName(transform.name)) {
      continue;
    }
    if (!transform.arguments.empty()) {
      continue;
    }
    typeName = transform.name;
    break;
  }
  if (typeName.empty() || typeName == "Reference" || typeName == "Pointer") {
    return false;
  }
  std::string resolved;
  if (!resolveStructTypeName(typeName, expr.namespacePrefix(), resolved)) {
    return false;
  }
  return resolveStructArrayTypeInfoFromPath(
      resolved, collectStructArrayFields, valueKindFromTypeName, out);
}

void applyStructArrayInfoFromBinding(const HirExprView &expr,
                                     const ResolveStructTypeNameFn &resolveStructTypeName,
                                     const CollectStructArrayFieldsFn &collectStructArrayFields,
                                     const ValueKindFromTypeNameFn &valueKindFromTypeName,
                                     LocalInfo &info) {
  StructArrayTypeInfo structInfo;
  if (!resolveStructArrayTypeInfoFromBinding(
          expr, resolveStructTypeName, collectStructArrayFields, valueKindFromTypeName, structInfo)) {
    return;
  }
  info.kind = LocalInfo::Kind::Array;
  info.valueKind = structInfo.elementKind;
  info.structTypeName = structInfo.structPath;
  info.structFieldCount = structInfo.fieldCount;
}

void applyStructArrayInfoFromBindingWithLayoutFieldIndex(
    const HirExprView &expr,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const StructLayoutFieldIndex &fieldIndex,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    LocalInfo &info) {
  applyStructArrayInfoFromBinding(
      expr,
      resolveStructTypeName,
      [&](const std::string &structPathIn, std::vector<StructArrayFieldInfo> &fieldsOut) {
        return collectStructArrayFieldsFromLayoutIndex(fieldIndex, structPathIn, fieldsOut);
      },
      valueKindFromTypeName,
      info);
}

ExprLocalInfoVisitorFn makeApplyStructArrayInfoFromBindingWithLayoutFieldIndex(
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const StructLayoutFieldIndex &fieldIndex,
    const ValueKindFromTypeNameFn &valueKindFromTypeName) {
  return [resolveStructTypeName, fieldIndex, valueKindFromTypeName](const HirExprView &expr,
                                                                    LocalInfo &info) {
    applyStructArrayInfoFromBindingWithLayoutFieldIndex(
        expr, resolveStructTypeName, fieldIndex, valueKindFromTypeName, info);
  };
}

std::string inferStructPathFromNameExpr(const HirExprView &expr, const LocalMap &localsIn) {
  if (expr.kind() != HirExprKind::Name) {
    return "";
  }
  auto localIt = localsIn.find(expr.name());
  if (localIt == localsIn.end()) {
    return "";
  }
  if (localIt->second.isFileHandle) {
    return "";
  }
  const bool isVectorLikeLocal =
      localIt->second.kind == LocalInfo::Kind::Vector ||
      ((localIt->second.kind == LocalInfo::Kind::Reference ||
        localIt->second.kind == LocalInfo::Kind::Pointer) &&
       (localIt->second.referenceToVector || localIt->second.pointerToVector)) ||
      (localIt->second.kind == LocalInfo::Kind::Value && localIt->second.isSoaVector);
  if (isVectorLikeLocal) {
    return inferVectorLikeStructPathFromLocalInfo(localIt->second);
  }
  const bool isKeyValueLocal =
      localIt->second.kind == LocalInfo::Kind::Value &&
      localIt->second.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
      localIt->second.keyValueValueKind != LocalInfo::ValueKind::Unknown;
  if (isKeyValueLocal) {
    if (!localIt->second.structTypeName.empty()) {
      return localIt->second.structTypeName;
    }
    const std::string keyType = scalarKindTypeName(localIt->second.keyValueKeyKind);
    const std::string valueType = scalarKindTypeName(localIt->second.keyValueValueKind);
    if (!keyType.empty() && !valueType.empty()) {
      const std::string storageRoot = keyValueStorageStructRootPath();
      if (!storageRoot.empty()) {
        // Must match the semantic monomorphizer's `type:K,type:V` suffix
        // (mangleTemplateTypeArgsSuffix); the unprefixed
        // templateSpecializationSuffixForStructType hash never names a real
        // key/value storage specialization, so args<Reference<map<K, V>>> pack
        // elements failed struct-parameter matching.
        return storageRoot + mangleTemplateTypeArgsSuffix({keyType, valueType});
      }
    }
  }
  if (!localIt->second.structTypeName.empty()) {
    return localIt->second.structTypeName;
  }
  return localIt->second.structTypeName;
}

std::string
inferStructPathFromFieldAccessCall(const HirExprView &expr,
                                   const LocalMap &localsIn,
                                   const InferStructExprWithLocalsFn &inferStructExprPath,
                                   const ResolveStructFieldSlotFn &resolveStructFieldSlot) {
  if (expr.kind() != HirExprKind::Call || !expr.isFieldAccess || expr.args().size() != 1) {
    return "";
  }

  std::string receiverStruct = inferStructExprPath(expr.args().front(), localsIn);
  if (receiverStruct.empty()) {
    const HirExprView receiver = expr.args().front();
    if (receiver.kind() == HirExprKind::Call && receiver.args().size() == 2 &&
        receiver.args().front().kind() == HirExprKind::Name) {
      const auto localIt = localsIn.find(receiver.args().front().name());
      if (localIt != localsIn.end() && localIt->second.isArgsPack &&
          !localIt->second.structTypeName.empty()) {
        std::string rawName = receiver.name();
        const size_t lastSlash = rawName.rfind('/');
        if (lastSlash != std::string::npos) {
          rawName = rawName.substr(lastSlash + 1);
        }
        const size_t generatedMarker = rawName.rfind("__");
        if (generatedMarker != std::string::npos) {
          rawName = rawName.substr(0, generatedMarker);
        }
        if (rawName == "at" || rawName == "at_unsafe") {
          receiverStruct = localIt->second.structTypeName;
        }
      }
    }
    if (receiverStruct.empty()) {
      std::string accessName;
      if (receiver.kind() == HirExprKind::Call && getBuiltinArrayAccessName(receiver, accessName) &&
          receiver.args().size() == 2 && receiver.args().front().kind() == HirExprKind::Name) {
        const auto localIt = localsIn.find(receiver.args().front().name());
        if (localIt != localsIn.end() && localIt->second.isArgsPack &&
            !localIt->second.structTypeName.empty()) {
          receiverStruct = localIt->second.structTypeName;
        }
      }
    }
  }
  if (receiverStruct.empty()) {
    return "";
  }

  StructSlotFieldInfo fieldInfo;
  if (!resolveStructFieldSlot(receiverStruct, expr.name(), fieldInfo)) {
    return "";
  }

  return fieldInfo.structPath;
}

} // namespace primec::ir_lowerer
