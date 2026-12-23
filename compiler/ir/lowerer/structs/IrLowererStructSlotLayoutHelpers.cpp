#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <algorithm>
#include <memory>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "collections/IrLowererOwnedArrayField.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererSumFieldLayout.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

bool isBuiltinVectorTypeName(const std::string &typeName) {
  return isBuiltinCollectionTypeName(typeName, "vector");
}

bool isBuiltinSoaVectorTypeName(const std::string &typeName) {
  return typeName == "soa" || collection_helpers::isCollectionFamilyRoot(typeName, collection_helpers::CollectionFamily::Soa) ||
         typeName == "std/collections/soa" || typeName == collection_helpers::kCanonicalSoa;
}

bool isExperimentalSoaVectorTypeName(const std::string &typeName) {
  return typeName == "SoaVector" ||
         typeName == collection_paths::memberPathBare(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName) ||
         typeName == collection_paths::memberPath(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName) ||
         typeName.rfind(collection_paths::specializedTypePrefixBare(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) == 0 ||
         typeName.rfind(collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) == 0;
}

bool isInternalSoaColumnTypeName(const std::string &typeName) {
  return typeName == "SoaColumn" ||
         typeName == collection_paths::memberPathBare(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName) ||
         typeName == collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName) ||
         typeName.rfind(collection_paths::specializedTypePrefixBare(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName), 0) == 0 ||
         typeName.rfind(collection_paths::specializedTypePrefix(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName), 0) == 0;
}

bool isMapValueTypeName(const std::string &typeName) {
  // Matches /std/collections/map/MapValue and specialized forms MapValue__t<hash>
  return typeName.find("/MapValue") != std::string::npos ||
         typeName == collection_paths::memberPath(collection_paths::kMapFolder, "MapValue") ||
         typeName.rfind(collection_paths::memberPath(collection_paths::kMapFolder, "MapValue") + "__", 0) == 0;
}

std::string normalizeVectorStructPath(const std::string &typeName) {
  if (isBuiltinVectorTypeName(typeName)) {
    return vectorBuiltinStructNormalizedPath();
  }
  if (isBuiltinSoaVectorTypeName(typeName)) {
    return collection_helpers::kRootedSoa;
  }
  return typeName;
}

std::string unspecializedStructPathForLayoutLookup(const std::string &structPath) {
  const size_t specializationMarker = structPath.find("__t");
  if (specializationMarker == std::string::npos) {
    return {};
  }
  return structPath.substr(0, specializationMarker);
}

std::string internalSoaColumnStructPathForSoaVectorPath(
    const std::string &columnarVectorStructPath) {
  const std::string slashPrefix = collection_paths::memberPath(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName);
  const std::string noSlashPrefix = collection_paths::memberPathBare(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName);
  if (columnarVectorStructPath.rfind(slashPrefix, 0) == 0) {
    return collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName) +
           columnarVectorStructPath.substr(slashPrefix.size());
  }
  if (columnarVectorStructPath.rfind(noSlashPrefix, 0) == 0) {
    return collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName) +
           columnarVectorStructPath.substr(noSlashPrefix.size());
  }
  return collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName);
}

std::string normalizeInternalSoaColumnStructPath(const std::string &structPath) {
  if (structPath == "SoaColumn") {
    return collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName);
  }
  return structPath.front() == '/' ? structPath : "/" + structPath;
}

std::string normalizeExperimentalSoaVectorStructPath(const std::string &structPath) {
  if (structPath == "SoaVector") {
    return collection_paths::memberPath(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName);
  }
  return structPath.front() == '/' ? structPath : "/" + structPath;
}

bool resolveSpecializedExperimentalSoaVectorStructPathFromTypeText(
    std::string typeText,
    std::string &structPathOut) {
  structPathOut.clear();

  typeText = trimTemplateTypeText(typeText);
  while (!typeText.empty()) {
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(typeText, base, argText)) {
      break;
    }
    base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
    std::vector<std::string> args;
    if ((base != "Reference" && base != "Pointer") ||
        !splitTemplateArgs(argText, args) || args.size() != 1) {
      break;
    }
    typeText = trimTemplateTypeText(args.front());
  }

  std::string normalizedType = trimTemplateTypeText(typeText);
  if (normalizedType.rfind(collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) == 0) {
    structPathOut = std::move(normalizedType);
    return true;
  }
  if (normalizedType.rfind(collection_paths::specializedTypePrefixBare(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) == 0) {
    structPathOut = "/" + normalizedType;
    return true;
  }

  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(normalizedType, base, argText)) {
    return false;
  }
  if (normalizeCollectionBindingTypeName(trimTemplateTypeText(base)) != "soa") {
    return false;
  }

  std::vector<std::string> args;
  if (!splitTemplateArgs(argText, args) || args.size() != 1) {
    return false;
  }

  std::string normalizedArg = trimTemplateTypeText(args.front());
  if (!normalizedArg.empty() && normalizedArg.front() == '/') {
    normalizedArg.erase(normalizedArg.begin());
  }
  structPathOut =
      specializedExperimentalSoaVectorStructPathForElementType(normalizedArg);
  return true;
}

std::string resolveSoaVectorFieldStructPath(const std::string &typeName,
                                            const std::string &typeTemplateArg) {
  std::string specializedStructPath;
  if (!typeTemplateArg.empty() &&
      resolveSpecializedExperimentalSoaVectorStructPathFromTypeText(
          buildTemplatedTypeName(typeName, typeTemplateArg), specializedStructPath)) {
    return specializedStructPath;
  }
  return normalizeVectorStructPath(typeName);
}

bool resolveMapValueFieldStructPath(const std::string &typeTemplateArg,
                                    std::string &structPathOut) {
  structPathOut.clear();
  std::vector<std::string> args;
  if (!splitTemplateArgs(typeTemplateArg, args) || args.size() != 2) {
    return false;
  }
  structPathOut = specializedMapValueStructPathForTypes(args[0], args[1]);
  return true;
}

bool resolveNestedStructLayout(
    const std::string &fieldTypeText,
    const std::string &namespacePrefix,
    const CollectStructLayoutFieldsFn &collectStructLayoutFields,
    const ResolveDefinitionNamespacePrefixByPathFn &resolveDefinitionNamespacePrefix,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    StructSlotFieldInfo &info,
    std::string &error) {
  std::string nestedStruct;
  if (!resolveStructTypeName(fieldTypeText, namespacePrefix, nestedStruct)) {
    return false;
  }
  StructSlotLayoutInfo nestedLayout;
  if (!resolveStructSlotLayoutFromDefinitionFields(nestedStruct,
                                                   collectStructLayoutFields,
                                                   resolveDefinitionNamespacePrefix,
                                                   resolveStructTypeName,
                                                   valueKindFromTypeName,
                                                   layoutCache,
                                                   layoutStack,
                                                   nestedLayout,
                                                   error)) {
    return false;
  }
  info.structPath = nestedStruct;
  info.slotCount = nestedLayout.totalSlots;
  return true;
}

// Records the element type of a builtin `vector<T>` field: a scalar, a struct by its path, or a
// builtin vector by its synthetic "/vector<E>" path. Other elements stay unknown, and a copy
// keeps sharing their buffer.
void resolveBuiltinVectorFieldElement(const std::string &elementTypeText,
                                      const std::string &namespacePrefix,
                                      const ResolveStructTypeNameFn &resolveStructTypeName,
                                      StructSlotFieldInfo &info) {
  std::string elementStruct;
  if (resolveBuiltinVectorElementStructPath(
          elementTypeText, namespacePrefix, resolveStructTypeName, elementStruct)) {
    info.builtinVectorElementKnown = true;
    info.builtinVectorElementStructPath = elementStruct;
  }
}

} // namespace

bool resolveStructSlotFieldByName(const std::vector<StructSlotFieldInfo> &fields,
                                  const std::string &fieldName,
                                  StructSlotFieldInfo &out) {
  for (const auto &field : fields) {
    if (field.name == fieldName) {
      out = field;
      return true;
    }
  }
  return false;
}

bool resolveStructFieldSlotFromLayout(const std::string &structPath,
                                      const std::string &fieldName,
                                      const ResolveStructSlotFieldsFn &resolveStructSlotFields,
                                      StructSlotFieldInfo &out) {
  std::vector<StructSlotFieldInfo> fields;
  if (!resolveStructSlotFields(structPath, fields)) {
    return false;
  }
  return resolveStructSlotFieldByName(fields, fieldName, out);
}

bool resolveStructSlotLayoutFromDefinitionFields(
    const std::string &structPath,
    const CollectStructLayoutFieldsFn &collectStructLayoutFields,
    const ResolveDefinitionNamespacePrefixByPathFn &resolveDefinitionNamespacePrefix,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    StructSlotLayoutInfo &out,
    std::string &error) {
  auto cached = layoutCache.find(structPath);
  if (cached != layoutCache.end()) {
    out = cached->second;
    return true;
  }
  if (!layoutStack.insert(structPath).second) {
    error = "recursive struct layout not supported: " + structPath;
    return false;
  }

  std::string layoutDefinitionPath = structPath;
  std::string namespacePrefix;
  bool resolvedLayoutDefinition =
      resolveDefinitionNamespacePrefix(layoutDefinitionPath, namespacePrefix);
  if (!resolvedLayoutDefinition) {
    const std::string unspecializedPath =
        unspecializedStructPathForLayoutLookup(structPath);
    if (!unspecializedPath.empty() &&
        resolveDefinitionNamespacePrefix(unspecializedPath, namespacePrefix)) {
      layoutDefinitionPath = unspecializedPath;
      resolvedLayoutDefinition = true;
    }
  }
  if (!resolvedLayoutDefinition) {
    // Fallbacks for collection types whose definitions may not be in defMap
    // (e.g. stdlib not imported in isolated unit tests). Applied only after
    // both specialized and unspecialized definition lookup has failed.
    if (isMapValueTypeName(structPath)) {
      const std::string vectorPath = vectorBackingTypePath();
      StructSlotLayoutInfo layout;
      layout.structPath = structPath;
      layout.totalSlots = 11;
      layout.fields.push_back({"keys", 1, 5, LocalInfo::ValueKind::Unknown, vectorPath});
      layout.fields.push_back({"payloads", 6, 5, LocalInfo::ValueKind::Unknown, vectorPath});
      layoutCache.emplace(structPath, layout);
      out = layout;
      layoutStack.erase(structPath);
      return true;
    }
    if (isInternalSoaColumnTypeName(structPath)) {
      StructSlotLayoutInfo layout;
      layout.structPath = normalizeInternalSoaColumnStructPath(structPath);
      layout.totalSlots = 5;
      layout.fields.push_back({"count", 1, 1, LocalInfo::ValueKind::Int32, ""});
      layout.fields.push_back({"capacity", 2, 1, LocalInfo::ValueKind::Int32, ""});
      layout.fields.push_back({"data", 3, 1, LocalInfo::ValueKind::Int64, ""});
      layout.fields.push_back({"ownsData", 4, 1, LocalInfo::ValueKind::Bool, ""});
      layoutCache.emplace(structPath, layout);
      out = layout;
      layoutStack.erase(structPath);
      return true;
    }
    if (isExperimentalSoaVectorTypeName(structPath)) {
      StructSlotLayoutInfo layout;
      layout.structPath = normalizeExperimentalSoaVectorStructPath(structPath);
      const std::string storageStructPath =
          internalSoaColumnStructPathForSoaVectorPath(layout.structPath);
      layout.totalSlots = 6;
      layout.fields.push_back({"storage", 1, 5, LocalInfo::ValueKind::Unknown, storageStructPath});
      layoutCache.emplace(structPath, layout);
      out = layout;
      layoutStack.erase(structPath);
      return true;
    }
    {
      const std::string canonicalVectorPath = vectorBackingTypePath();
      // A `vector<T>` struct field records the builtin `/vector` path (normalizeVectorStructPath);
      // it has the same five-slot layout as the backing Vector struct.
      // A builtin vector element of a builtin vector ("/vector<E>") is the same inline record.
      if (structPath == canonicalVectorPath || structPath == vectorBuiltinStructNormalizedPath() ||
          structPath.rfind(canonicalVectorPath + "__", 0) == 0 ||
          isNestedBuiltinVectorElementPath(structPath)) {
        StructSlotLayoutInfo layout;
        layout.structPath = structPath;
        layout.totalSlots = 5;
        layout.fields.push_back({"fieldCount", 1, 1, LocalInfo::ValueKind::Int32, ""});
        layout.fields.push_back({"fieldCapacity", 2, 1, LocalInfo::ValueKind::Int32, ""});
        layout.fields.push_back({"data", 3, 1, LocalInfo::ValueKind::Int64, ""});
        layout.fields.push_back({"ownsData", 4, 1, LocalInfo::ValueKind::Bool, ""});
        layoutCache.emplace(structPath, layout);
        out = layout;
        layoutStack.erase(structPath);
        return true;
      }
    }
    error = "native backend cannot resolve struct layout: " + structPath;
    layoutStack.erase(structPath);
    return false;
  }

  std::vector<StructLayoutFieldInfo> fields;
  if (!collectStructLayoutFields(layoutDefinitionPath, fields)) {
    // Zero-field structs may not produce any enumerated field entries.
    // At this point the definition path already resolved, so treat this as
    // an empty struct layout instead of an error.
    fields.clear();
  }

  StructSlotLayoutInfo layout;
  layout.structPath = structPath;
  int32_t offset = 1;
  // A `soa<T>` or `map<K, V>` field holds the whole stdlib record inline, so the struct's copy and destroy run the
  // record's helpers and free its backing storage with the struct.
  auto resolveInlineStructFieldLayout = [&](const std::string &fieldStructPath,
                                            StructSlotFieldInfo &fieldInfo) {
    StructSlotLayoutInfo fieldLayout;
    if (!resolveStructSlotLayoutFromDefinitionFields(fieldStructPath,
                                                     collectStructLayoutFields,
                                                     resolveDefinitionNamespacePrefix,
                                                     resolveStructTypeName,
                                                     valueKindFromTypeName,
                                                     layoutCache,
                                                     layoutStack,
                                                     fieldLayout,
                                                     error)) {
      return false;
    }
    fieldInfo.structPath =
        fieldLayout.structPath.empty() ? fieldStructPath : fieldLayout.structPath;
    fieldInfo.slotCount = fieldLayout.totalSlots;
    return true;
  };
  layout.fields.reserve(fields.size());
  for (const auto &field : fields) {
    if (field.isStatic) {
      continue;
    }
    StructLayoutFieldInfo binding = field;
    const bool isUninitializedField = binding.typeName == "uninitialized";
    if (isUninitializedField) {
      if (binding.typeTemplateArg.empty()) {
        error = "uninitialized requires a template argument on " + structPath;
        layoutStack.erase(structPath);
        return false;
      }
      std::string base;
      std::string arg;
      if (splitTemplateTypeName(binding.typeTemplateArg, base, arg)) {
        binding.typeName = base;
        binding.typeTemplateArg = arg;
      } else {
        binding.typeName = binding.typeTemplateArg;
        binding.typeTemplateArg.clear();
      }
    }
    StructSlotFieldInfo info;
    info.name = binding.name;
    info.slotOffset = offset;
    info.isUninitializedStorage = isUninitializedField;
    if (std::string arrayElementType;
        !isUninitializedField &&
        splitArrayFieldElementType(binding.typeName, binding.typeTemplateArg, arrayElementType)) {
      const bool resolved = resolveOwnedArrayFieldInfo(
          binding.name,
          structPath,
          arrayElementType,
          namespacePrefix,
          valueKindFromTypeName,
          [&](const std::string &typeText,
              StructSlotFieldInfo &elementOut,
              std::string &elementError) {
            return resolveNestedStructLayout(typeText,
                                             namespacePrefix,
                                             collectStructLayoutFields,
                                             resolveDefinitionNamespacePrefix,
                                             resolveStructTypeName,
                                             valueKindFromTypeName,
                                             layoutCache,
                                             layoutStack,
                                             elementOut,
                                             elementError);
          },
          [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
            std::string elementError;
            return resolveStructSlotLayoutFromDefinitionFields(path,
                                                               collectStructLayoutFields,
                                                               resolveDefinitionNamespacePrefix,
                                                               resolveStructTypeName,
                                                               valueKindFromTypeName,
                                                               layoutCache,
                                                               layoutStack,
                                                               layoutOut,
                                                               elementError);
          },
          [&](const std::string &path) {
            std::string unusedPrefix;
            return resolveDefinitionNamespacePrefix(path, unusedPrefix);
          },
          info,
          error);
      if (!resolved) {
        layoutStack.erase(structPath);
        return false;
      }
      layout.fields.push_back(info);
      offset += info.slotCount;
      continue;
    }
    if (!binding.typeTemplateArg.empty()) {
      if (isBuiltinVectorTypeName(binding.typeName)) {
        // A vector of structs keeps Unknown here; element access resolves the element layout from the field type.
        info.valueKind = valueKindFromTypeName(binding.typeTemplateArg);
        info.structPath = normalizeVectorStructPath(binding.typeName);
        info.slotCount = 5;
        resolveBuiltinVectorFieldElement(
            binding.typeTemplateArg, namespacePrefix, resolveStructTypeName, info);
      } else if (normalizeCollectionBindingTypeName(binding.typeName) == "soa") {
        if (!resolveInlineStructFieldLayout(
                resolveSoaVectorFieldStructPath(binding.typeName, binding.typeTemplateArg), info)) {
          layoutStack.erase(structPath);
          return false;
        }
      } else if (normalizeCollectionBindingTypeName(binding.typeName) == "map") {
        std::string mapPath;
        if (!resolveMapValueFieldStructPath(binding.typeTemplateArg, mapPath)) {
          error = "map requires two template arguments on " + structPath;
          layoutStack.erase(structPath);
          return false;
        }
        if (!resolveInlineStructFieldLayout(mapPath, info)) {
          layoutStack.erase(structPath);
          return false;
        }
      } else if (normalizeCollectionBindingTypeName(binding.typeName) == "Result") {
        std::vector<std::string> args;
        if (!splitTemplateArgs(binding.typeTemplateArg, args) || (args.size() != 1 && args.size() != 2)) {
          error = "Result requires one or two template arguments on " + structPath;
          layoutStack.erase(structPath);
          return false;
        }
        info.valueKind = (args.size() == 1) ? LocalInfo::ValueKind::Int32 : LocalInfo::ValueKind::Int64;
        info.slotCount = 1;
      } else if (binding.typeName == "Pointer" || binding.typeName == "Reference") {
        info.valueKind = LocalInfo::ValueKind::Int64;
        info.slotCount = 1;
      } else {
        const std::string fieldTypeText =
            buildTemplatedTypeName(binding.typeName, binding.typeTemplateArg);
        if (!resolveNestedStructLayout(fieldTypeText,
                                       namespacePrefix,
                                       collectStructLayoutFields,
                                       resolveDefinitionNamespacePrefix,
                                       resolveStructTypeName,
                                       valueKindFromTypeName,
                                       layoutCache,
                                       layoutStack,
                                       info,
                                       error)) {
          if (error.empty()) {
            error = "native backend does not support templated struct field " + binding.name +
                    " of type " + fieldTypeText + " on " + structPath + " yet";
          }
          layoutStack.erase(structPath);
          return false;
        }
      }
    } else {
      std::string inlineTemplateBase;
      std::string inlineTemplateArg;
      if (splitTemplateTypeName(binding.typeName, inlineTemplateBase, inlineTemplateArg) &&
          isBuiltinVectorTypeName(inlineTemplateBase)) {
        info.valueKind = valueKindFromTypeName(inlineTemplateArg);
        info.structPath = normalizeVectorStructPath(inlineTemplateBase);
        info.slotCount = 5;
        resolveBuiltinVectorFieldElement(
            inlineTemplateArg, namespacePrefix, resolveStructTypeName, info);
        layout.fields.push_back(info);
        offset += info.slotCount;
        continue;
      }
      if (splitTemplateTypeName(binding.typeName, inlineTemplateBase, inlineTemplateArg) &&
          normalizeCollectionBindingTypeName(inlineTemplateBase) == "soa") {
        if (!resolveInlineStructFieldLayout(
                resolveSoaVectorFieldStructPath(inlineTemplateBase, inlineTemplateArg), info)) {
          layoutStack.erase(structPath);
          return false;
        }
        layout.fields.push_back(info);
        offset += info.slotCount;
        continue;
      }
      if (splitTemplateTypeName(binding.typeName, inlineTemplateBase, inlineTemplateArg) &&
          normalizeCollectionBindingTypeName(inlineTemplateBase) == "map") {
        std::string mapPath;
        if (!resolveMapValueFieldStructPath(inlineTemplateArg, mapPath)) {
          error = "map requires two template arguments on " + structPath;
          layoutStack.erase(structPath);
          return false;
        }
        if (!resolveInlineStructFieldLayout(mapPath, info)) {
          layoutStack.erase(structPath);
          return false;
        }
        layout.fields.push_back(info);
        offset += info.slotCount;
        continue;
      }
      if (splitTemplateTypeName(binding.typeName, inlineTemplateBase, inlineTemplateArg) &&
          resolveNestedStructLayout(binding.typeName,
                                    namespacePrefix,
                                    collectStructLayoutFields,
                                    resolveDefinitionNamespacePrefix,
                                    resolveStructTypeName,
                                    valueKindFromTypeName,
                                    layoutCache,
                                    layoutStack,
                                    info,
                                    error)) {
        layout.fields.push_back(info);
        offset += info.slotCount;
        continue;
      }
      LocalInfo::ValueKind kind = valueKindFromTypeName(binding.typeName);
      if (kind != LocalInfo::ValueKind::Unknown) {
        info.valueKind = kind;
        info.slotCount = 1;
      } else {
        std::string nestedStruct;
        if (!resolveStructTypeName(binding.typeName, namespacePrefix, nestedStruct)) {
          error = "native backend does not support struct field type: " + binding.typeName + " on " + structPath;
          layoutStack.erase(structPath);
          return false;
        }
        StructSlotLayoutInfo nestedLayout;
        if (!resolveStructSlotLayoutFromDefinitionFields(nestedStruct,
                                                         collectStructLayoutFields,
                                                         resolveDefinitionNamespacePrefix,
                                                         resolveStructTypeName,
                                                         valueKindFromTypeName,
                                                         layoutCache,
                                                         layoutStack,
                                                         nestedLayout,
                                                         error)) {
          layoutStack.erase(structPath);
          return false;
        }
        info.structPath = nestedStruct;
        info.slotCount = nestedLayout.totalSlots;
      }
    }
    layout.fields.push_back(info);
    offset += info.slotCount;
  }
  layout.totalSlots = offset;
  layoutStack.erase(structPath);
  layoutCache.emplace(structPath, layout);
  out = std::move(layout);
  return true;
}

bool resolveVectorPayloadRecordPath(const std::string &typeText, std::string &pathOut) {
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argText) ||
      normalizeCollectionBindingTypeName(trimTemplateTypeText(base)) != "vector") {
    return false;
  }
  std::vector<std::string> args;
  if (!splitTemplateArgs(argText, args) || args.size() != 1) {
    return false;
  }
  pathOut = specializedCollectionVectorRecordPathForElementType(trimTemplateTypeText(args.front()));
  return !pathOut.empty();
}

bool resolveStructSlotLayoutFromDefinitionFieldIndex(
    const std::string &structPath,
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    StructSlotLayoutInfo &out,
    std::string &error) {
  if (auto defIt = defMap.find(structPath); defIt != defMap.end() && defIt->second != nullptr) {
    const HirDefinitionView &def = *defIt->second;
    const bool isSumDefinition = def.transforms.anyNamed("sum");
    if (isSumDefinition) {
      int32_t maxPayloadSlots = 0;
      std::vector<SumPayloadLayoutInfo> sumPayloads;
      for (const HirSumVariant &variant : def.sumVariants) {
        if (!variant.hasPayload) {
          continue;
        }
        std::string payloadType = !variant.payloadTypeText.empty()
                                      ? variant.payloadTypeText
                                      : variant.payloadType;
        if (payloadType.empty()) {
          maxPayloadSlots = std::max(maxPayloadSlots, 1);
          continue;
        }
        std::string payloadStructPath;
        // A struct payload is stored inline, including the int-backed error structs.
        if (!resolveStructTypeName(payloadType, def.namespacePrefix, payloadStructPath)) {
          if (valueKindFromTypeName(payloadType) != LocalInfo::ValueKind::Unknown ||
              !resolveVectorPayloadRecordPath(payloadType, payloadStructPath)) {
            maxPayloadSlots = std::max(maxPayloadSlots, 1);
            continue;
          }
        }
        StructSlotLayoutInfo payloadLayout;
        if (!resolveStructSlotLayoutFromDefinitionFieldIndex(payloadStructPath,
                                                             fieldIndex,
                                                             defMap,
                                                             resolveStructTypeName,
                                                             valueKindFromTypeName,
                                                             layoutCache,
                                                             layoutStack,
                                                             payloadLayout,
                                                             error)) {
          return false;
        }
        maxPayloadSlots = std::max(maxPayloadSlots, payloadLayout.totalSlots);
        SumPayloadLayoutInfo payloadInfo;
        payloadInfo.tagValue = static_cast<int32_t>(variant.variantIndex);
        payloadInfo.lifecyclePath = payloadStructPath;
        if (std::string vectorPath;
            resolveBuiltinVectorElementStructPath(
                payloadType, def.namespacePrefix, resolveStructTypeName, vectorPath) &&
            isNestedBuiltinVectorElementPath(vectorPath)) {
          payloadInfo.lifecyclePath = std::move(vectorPath);
        }
        sumPayloads.push_back(std::move(payloadInfo));
      }
      StructSlotLayoutInfo layout;
      layout.structPath = structPath;
      layout.totalSlots = 2 + maxPayloadSlots;
      layout.sumPayloads = std::move(sumPayloads);
      out = layout;
      layoutCache[structPath] = layout;
      return true;
    }
  }
  if (layoutCache.count(structPath) == 0) {
    std::unordered_set<std::string> visited;
    if (!layoutSumFieldsOf(structPath,
                           fieldIndex,
                           defMap,
                           resolveStructTypeName,
                           valueKindFromTypeName,
                           layoutCache,
                           layoutStack,
                           visited,
                           error)) {
      return false;
    }
  }
  return resolveStructSlotLayoutFromDefinitionFields(
      structPath,
      [&](const std::string &structPathIn, std::vector<StructLayoutFieldInfo> &fieldsOut) {
        return collectStructLayoutFieldsFromIndex(fieldIndex, structPathIn, fieldsOut);
      },
      [&](const std::string &defPathIn, std::string &namespacePrefixOut) {
        return resolveDefinitionNamespacePrefixFromMap(defMap, defPathIn, namespacePrefixOut);
      },
      resolveStructTypeName,
      valueKindFromTypeName,
      layoutCache,
      layoutStack,
      out,
      error);
}

bool resolveStructFieldSlotFromDefinitionFields(
    const std::string &structPath,
    const std::string &fieldName,
    const CollectStructLayoutFieldsFn &collectStructLayoutFields,
    const ResolveDefinitionNamespacePrefixByPathFn &resolveDefinitionNamespacePrefix,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    StructSlotFieldInfo &out,
    std::string &error) {
  StructSlotLayoutInfo layout;
  if (!resolveStructSlotLayoutFromDefinitionFields(structPath,
                                                   collectStructLayoutFields,
                                                   resolveDefinitionNamespacePrefix,
                                                   resolveStructTypeName,
                                                   valueKindFromTypeName,
                                                   layoutCache,
                                                   layoutStack,
                                                   layout,
                                                   error)) {
    return false;
  }
  return resolveStructSlotFieldByName(layout.fields, fieldName, out);
}

bool resolveStructFieldSlotFromDefinitionFieldIndex(
    const std::string &structPath,
    const std::string &fieldName,
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    StructSlotFieldInfo &out,
    std::string &error) {
  return resolveStructFieldSlotFromDefinitionFields(
      structPath,
      fieldName,
      [&](const std::string &structPathIn, std::vector<StructLayoutFieldInfo> &fieldsOut) {
        return collectStructLayoutFieldsFromIndex(fieldIndex, structPathIn, fieldsOut);
      },
      [&](const std::string &defPathIn, std::string &namespacePrefixOut) {
        return resolveDefinitionNamespacePrefixFromMap(defMap, defPathIn, namespacePrefixOut);
      },
      resolveStructTypeName,
      valueKindFromTypeName,
      layoutCache,
      layoutStack,
      out,
      error);
}

ResolveStructSlotLayoutFn makeResolveStructSlotLayoutFromDefinitionFieldIndex(
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    std::string &error) {
  const auto *fieldIndexPtr = &fieldIndex;
  const auto *defMapPtr = &defMap;
  const ResolveStructTypeNameFn resolveStructTypeNameCopy = resolveStructTypeName;
  const ValueKindFromTypeNameFn valueKindFromTypeNameCopy = valueKindFromTypeName;
  auto *layoutCachePtr = &layoutCache;
  auto *layoutStackPtr = &layoutStack;
  auto *errorPtr = &error;
  return [fieldIndexPtr,
          defMapPtr,
          resolveStructTypeNameCopy,
          valueKindFromTypeNameCopy,
          layoutCachePtr,
          layoutStackPtr,
          errorPtr](const std::string &structPath, StructSlotLayoutInfo &out) {
    return resolveStructSlotLayoutFromDefinitionFieldIndex(structPath,
                                                           *fieldIndexPtr,
                                                           *defMapPtr,
                                                           resolveStructTypeNameCopy,
                                                           valueKindFromTypeNameCopy,
                                                           *layoutCachePtr,
                                                           *layoutStackPtr,
                                                           out,
                                                           *errorPtr);
  };
}

ResolveStructFieldSlotFn makeResolveStructFieldSlotFromDefinitionFieldIndex(
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    std::string &error) {
  const auto *fieldIndexPtr = &fieldIndex;
  const auto *defMapPtr = &defMap;
  const ResolveStructTypeNameFn resolveStructTypeNameCopy = resolveStructTypeName;
  const ValueKindFromTypeNameFn valueKindFromTypeNameCopy = valueKindFromTypeName;
  auto *layoutCachePtr = &layoutCache;
  auto *layoutStackPtr = &layoutStack;
  auto *errorPtr = &error;
  return [fieldIndexPtr,
          defMapPtr,
          resolveStructTypeNameCopy,
          valueKindFromTypeNameCopy,
          layoutCachePtr,
          layoutStackPtr,
          errorPtr](const std::string &structPath, const std::string &fieldName, StructSlotFieldInfo &out) {
    return resolveStructFieldSlotFromDefinitionFieldIndex(structPath,
                                                          fieldName,
                                                          *fieldIndexPtr,
                                                          *defMapPtr,
                                                          resolveStructTypeNameCopy,
                                                          valueKindFromTypeNameCopy,
                                                          *layoutCachePtr,
                                                          *layoutStackPtr,
                                                          out,
                                                          *errorPtr);
  };
}

StructSlotResolutionAdapters
makeStructSlotResolutionAdapters(const StructLayoutFieldIndex &fieldIndex,
                                 const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                                 const ResolveStructTypeNameFn &resolveStructTypeName,
                                 const ValueKindFromTypeNameFn &valueKindFromTypeName,
                                 StructSlotLayoutCache &layoutCache,
                                 std::unordered_set<std::string> &layoutStack,
                                 std::string &error) {
  StructSlotResolutionAdapters adapters;
  adapters.resolveStructSlotLayout = makeResolveStructSlotLayoutFromDefinitionFieldIndex(
      fieldIndex, defMap, resolveStructTypeName, valueKindFromTypeName, layoutCache, layoutStack, error);
  adapters.resolveStructFieldSlot = makeResolveStructFieldSlotFromDefinitionFieldIndex(
      fieldIndex, defMap, resolveStructTypeName, valueKindFromTypeName, layoutCache, layoutStack, error);
  return adapters;
}

StructSlotResolutionAdapters makeStructSlotResolutionAdaptersWithOwnedState(
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    std::string &error) {
  auto fieldIndexOwned = std::make_shared<StructLayoutFieldIndex>(fieldIndex);
  auto defMapOwned = std::make_shared<std::unordered_map<std::string, HirDefinitionPtr>>(defMap);
  auto resolveStructTypeNameFn = resolveStructTypeName;
  auto valueKindFromTypeNameFn = valueKindFromTypeName;
  auto *errorPtr = &error;
  auto layoutCache = std::make_shared<StructSlotLayoutCache>();
  auto layoutStack = std::make_shared<std::unordered_set<std::string>>();

  StructSlotResolutionAdapters adapters;
  adapters.resolveStructSlotLayout = [fieldIndexOwned,
                                      defMapOwned,
                                      resolveStructTypeNameFn,
                                      valueKindFromTypeNameFn,
                                      errorPtr,
                                      layoutCache,
                                      layoutStack](
                                         const std::string &structPath, StructSlotLayoutInfo &out) {
    return resolveStructSlotLayoutFromDefinitionFieldIndex(structPath,
                                                           *fieldIndexOwned,
                                                           *defMapOwned,
                                                           resolveStructTypeNameFn,
                                                           valueKindFromTypeNameFn,
                                                           *layoutCache,
                                                           *layoutStack,
                                                           out,
                                                           *errorPtr);
  };
  adapters.resolveStructFieldSlot = [fieldIndexOwned,
                                     defMapOwned,
                                     resolveStructTypeNameFn,
                                     valueKindFromTypeNameFn,
                                     errorPtr,
                                     layoutCache,
                                     layoutStack](
                                        const std::string &structPath,
                                        const std::string &fieldName,
                                        StructSlotFieldInfo &out) {
    return resolveStructFieldSlotFromDefinitionFieldIndex(structPath,
                                                          fieldName,
                                                          *fieldIndexOwned,
                                                          *defMapOwned,
                                                          resolveStructTypeNameFn,
                                                          valueKindFromTypeNameFn,
                                                          *layoutCache,
                                                          *layoutStack,
                                                          out,
                                                          *errorPtr);
  };
  return adapters;
}

StructLayoutResolutionAdapters makeStructLayoutResolutionAdaptersWithOwnedSlotState(
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    std::string &error) {
  StructLayoutResolutionAdapters adapters;
  // A struct with lifecycle helpers keeps the struct value representation even when its fields
  // share one scalar type, so it is copied and destroyed through those helpers.
  StructLayoutFieldIndex arrayCandidateIndex;
  for (const auto &[structPath, fields] : fieldIndex) {
    bool hasLifecycleHelper = false;
    for (const char *helperName : {"/Destroy", "/DestroyStack", "/Copy", "/Move"}) {
      hasLifecycleHelper = hasLifecycleHelper || defMap.count(structPath + helperName) > 0;
    }
    if (!hasLifecycleHelper) {
      arrayCandidateIndex.emplace(structPath, fields);
    }
  }
  adapters.structArrayInfo = makeStructArrayInfoAdapters(
      arrayCandidateIndex, resolveStructTypeName, valueKindFromTypeName);
  adapters.structSlotResolution = makeStructSlotResolutionAdaptersWithOwnedState(
      fieldIndex, defMap, resolveStructTypeName, valueKindFromTypeName, error);
  return adapters;
}

ExprLocalInfoVisitorFn makeApplyStructValueInfoFromBinding(
    const ResolveStructTypeNameFn &resolveStructTypeName) {
  return [resolveStructTypeName](const HirExprView &expr, LocalInfo &info) {
    applyStructValueInfoFromBinding(expr, resolveStructTypeName, info);
  };
}

void applyStructValueInfoFromBinding(const HirExprView &expr,
                                     const ResolveStructTypeNameFn &resolveStructTypeName,
                                     LocalInfo &info) {
  applyUninitializedVectorSlotElementPath(expr, resolveStructTypeName, info);
  if (!info.structTypeName.empty()) {
    return;
  }
  if (info.kind == LocalInfo::Kind::Value &&
      info.valueKind != LocalInfo::ValueKind::Unknown) {
    return;
  }

  std::string typeName;
  std::string typeTemplateArg;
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
    if (!transform.templateArgs.empty()) {
      typeTemplateArg = joinTemplateArgsText(transform.templateArgs);
    }
    break;
  }

  if (typeName.empty()) {
    return;
  }

  if (typeName == "Reference" || typeName == "Pointer") {
    if (!typeTemplateArg.empty()) {
      const std::string pointeeType =
          unwrapTopLevelUninitializedTypeText(typeTemplateArg);
      std::string pointeeBase;
      std::string pointeeArgText;
      if (splitTemplateTypeName(pointeeType, pointeeBase, pointeeArgText)) {
        const std::string normalizedPointeeBase =
            normalizeCollectionBindingTypeName(trimTemplateTypeText(pointeeBase));
        if (normalizedPointeeBase == "Result" || normalizedPointeeBase == "File" ||
            normalizedPointeeBase == "array" || normalizedPointeeBase == "vector" ||
            normalizedPointeeBase == "soa" || normalizedPointeeBase == "map" ||
            normalizedPointeeBase == "Buffer") {
          return;
        }
      }
      std::string resolved;
      if (resolveStructTypeName(pointeeType, expr.namespacePrefix(), resolved)) {
        info.structTypeName = resolved;
      }
    }
    return;
  }

  std::string resolved;
  const std::string fullTypeName = buildTemplatedTypeName(typeName, typeTemplateArg);
  if (!typeTemplateArg.empty() &&
      resolveStructTypeName(fullTypeName, expr.namespacePrefix(), resolved)) {
    info.structTypeName = resolved;
    return;
  }
  if (resolveStructTypeName(typeName, expr.namespacePrefix(), resolved)) {
    info.structTypeName = resolved;
  }
}

std::string
inferStructReturnPathFromDefinition(const HirDefinitionView &def,
                                    const ResolveStructTypeNameFn &resolveStructTypeName,
                                    const ExprStringFn &inferStructExprPath) {
  std::function<std::string(const HirExprView &,
                            const std::unordered_map<std::string, std::string> &)>
      inferValueStructPath;
  auto inferBindingStructPath = [&](const HirExprView &bindingExpr,
                                    const std::unordered_map<std::string, std::string>
                                        &knownBindings) {
    for (const auto &transform : bindingExpr.transforms()) {
      if (transform.name == "effects" || transform.name == "capabilities") {
        continue;
      }
      if (isBindingQualifierName(transform.name)) {
        continue;
      }
      if (!transform.arguments.empty()) {
        continue;
      }
      std::string resolved;
      if (resolveSpecializedExperimentalSoaVectorStructPathFromTypeText(
              buildTemplatedTypeName(transform.name, joinTemplateArgsText(transform.templateArgs)),
              resolved)) {
        return resolved;
      }
      if (resolveStructTypeName(transform.name, bindingExpr.namespacePrefix(), resolved)) {
        return resolved;
      }
      if ((transform.name == "Reference" || transform.name == "Pointer") &&
          transform.templateArgs.size() == 1 &&
          resolveStructTypeName(
              transform.templateArgs.front(), bindingExpr.namespacePrefix(), resolved)) {
        return resolved;
      }
      break;
    }
    if (bindingExpr.args().size() != 1) {
      return std::string{};
    }
    const HirExprView initializer = bindingExpr.args().front();
    if (initializer.kind() == HirExprKind::Name) {
      auto bindingIt = knownBindings.find(initializer.name());
      if (bindingIt != knownBindings.end()) {
        return bindingIt->second;
      }
    }
    return inferStructExprPath(initializer);
  };
  inferValueStructPath =
      [&](const HirExprView &valueExpr,
          const std::unordered_map<std::string, std::string> &knownBindings) -> std::string {
    if (valueExpr.kind() == HirExprKind::Name) {
      auto bindingIt = knownBindings.find(valueExpr.name());
      if (bindingIt != knownBindings.end()) {
        return bindingIt->second;
      }
    }
    if (isMatchCall(valueExpr)) {
      HirBuiltExpr lowered;
      std::string loweredError;
      if (lowerMatchToIf(valueExpr, lowered, loweredError)) {
        return inferValueStructPath(lowered, knownBindings);
      }
    }
    if (isIfCall(valueExpr) && valueExpr.args().size() == 3) {
      HirExprPtr thenValue = getEnvelopeValueExpr(valueExpr.args()[1], true);
      HirExprPtr elseValue = getEnvelopeValueExpr(valueExpr.args()[2], true);
      const std::string thenStruct =
          inferValueStructPath(thenValue ? *thenValue : valueExpr.args()[1], knownBindings);
      if (thenStruct.empty()) {
        return {};
      }
      const std::string elseStruct =
          inferValueStructPath(elseValue ? *elseValue : valueExpr.args()[2], knownBindings);
      return thenStruct == elseStruct ? thenStruct : std::string{};
    }
    if (HirExprPtr innerValue = getEnvelopeValueExpr(valueExpr, false)) {
      if (isReturnCall(*innerValue) && !innerValue->args().empty()) {
        return inferValueStructPath(innerValue->args().front(), knownBindings);
      }
      return inferValueStructPath(*innerValue, knownBindings);
    }
    return inferStructExprPath(valueExpr);
  };

  for (const auto &transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    std::string resolved;
    if (resolveSpecializedExperimentalSoaVectorStructPathFromTypeText(transform.templateArgs.front(), resolved)) {
      return resolved;
    }
    if (resolveStructTypeName(transform.templateArgs.front(), def.namespacePrefix, resolved)) {
      return resolved;
    }
    break;
  }

  for (const auto &transform : def.transforms) {
    if (transform.name == "effects" || transform.name == "capabilities") {
      continue;
    }
    if (transform.name == "return") {
      continue;
    }
    if (isBindingQualifierName(transform.name)) {
      continue;
    }
    if (!transform.arguments.empty()) {
      continue;
    }
    std::string resolved;
    if (resolveSpecializedExperimentalSoaVectorStructPathFromTypeText(
            buildTemplatedTypeName(transform.name, joinTemplateArgsText(transform.templateArgs)),
            resolved)) {
      return resolved;
    }
    if (resolveStructTypeName(transform.name, def.namespacePrefix, resolved)) {
      return resolved;
    }
  }

  if (def.returnExpr.has_value()) {
    std::string inferred = inferValueStructPath(*def.returnExpr, {});
    if (!inferred.empty()) {
      return inferred;
    }
  }

  std::unordered_map<std::string, std::string> knownBindings;
  HirExprPtr lastValueStmt = nullptr;
  for (const auto &stmt : def.statements) {
    if (stmt.isBinding) {
      std::string inferredBinding = inferBindingStructPath(stmt, knownBindings);
      if (!inferredBinding.empty()) {
        knownBindings.emplace(stmt.name(), std::move(inferredBinding));
      }
      continue;
    }
    lastValueStmt = HirExprPtr(stmt);
    if (!isReturnCall(stmt) || stmt.args().size() != 1) {
      continue;
    }
    std::string inferred = inferValueStructPath(stmt.args().front(), knownBindings);
    if (!inferred.empty()) {
      return inferred;
    }
  }

  if (lastValueStmt != nullptr) {
    return inferValueStructPath(*lastValueStmt, knownBindings);
  }

  return "";
}

std::string inferStructPathFromCallTarget(
    const HirExprView &expr,
    const ExprStringFn &resolveExprPath,
    const IsKnownStructPathFn &isKnownStructPath,
    const InferDefinitionStructReturnPathFn &inferDefinitionStructReturnPath) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall || expr.isFieldAccess) {
    return "";
  }

  std::string collectionName;
  if (getBuiltinCollectionName(expr, collectionName) && expr.templateArgs().size() == 1) {
    if (collectionName == "vector") {
      return collection_helpers::kRootedVector;
    }
    if (collectionName == "soa") {
      return collection_helpers::kRootedSoa;
    }
  }

  std::string normalizedName = expr.name();
  if (!normalizedName.empty() && normalizedName.front() == '/') {
    normalizedName.erase(normalizedName.begin());
  }
  auto resolveExperimentalKeyValueConstructorStructPath = [&](const std::string &path) -> std::string {
    return inferPublishedKeyValueStorageStructPathFromConstructorPath(path);
  };
  if (const std::string experimentalStructPath = resolveExperimentalKeyValueConstructorStructPath(normalizedName);
      !experimentalStructPath.empty() && isKnownStructPath(experimentalStructPath)) {
    return experimentalStructPath;
  }

  const std::string resolved = resolveExprPath(expr);
  if (isKnownStructPath(resolved)) {
    return resolved;
  }

  if (const std::string inferred = inferDefinitionStructReturnPath(resolved);
      !inferred.empty()) {
    return inferred;
  }

  const std::string scopedCallPath = resolveStructLayoutExprPathFromScope(expr, {}, {});
  if (!scopedCallPath.empty() && scopedCallPath != resolved) {
    return inferDefinitionStructReturnPath(scopedCallPath);
  }
  return "";
}

} // namespace primec::ir_lowerer
