#include "bindings/IrLowererStorageResolution.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"

namespace primec::ir_lowerer {

namespace {

bool isBareOrInternalSoaHelperCall(const HirExprView &expr, const char *helperName) {
  if (isSimpleCallName(expr, helperName)) {
    return true;
  }
  const std::string scopedCallPath = resolveScopedCallPath(expr);
  const std::string helperPath = helperName == nullptr ? std::string() : std::string(helperName);
  return scopedCallPath == "/" + helperPath ||
         scopedCallPath ==
             collection_paths::modulePrefix(collection_paths::kInternalSoaStorageFolder) +
                 helperPath;
}

std::string normalizedLeafCallName(std::string name) {
  if (const auto slash = name.find_last_of('/'); slash != std::string::npos) {
    name = name.substr(slash + 1);
  }
  if (const auto generatedSuffix = name.find("__"); generatedSuffix != std::string::npos) {
    name = name.substr(0, generatedSuffix);
  }
  return name;
}

bool isPointerRootPreservingStorageCall(const std::string &name) {
  const std::string leafName = normalizedLeafCallName(name);
  return leafName == "at" || leafName == "at_unsafe" || leafName == "reinterpret" ||
         leafName == "bufferOffsetUnsafe" || leafName == "bufferOffsetChecked" ||
         leafName == "bufferReinterpret" || leafName == "bufferReinterpretBytes" ||
         leafName == "bufferOffsetBytesUnsafe" || leafName == "bufferOffsetBytesChecked" ||
         leafName == "bufferReinterpretFromBytes";
}

bool isIndexedArgsPackAccessCall(const HirExprView &expr) {
  if (expr.kind() != HirExprKind::Call || expr.args().size() != 2) {
    return false;
  }
  std::string accessName;
  if (getBuiltinArrayAccessName(expr, accessName)) {
    return true;
  }
  const std::string leafName = normalizedLeafCallName(resolveScopedCallPath(expr));
  return leafName == "at" || leafName == "at_unsafe";
}

} // namespace

HirDefinitionPtr resolveUninitializedReceiverHelperDefinition(
    const HirExprView &expr, const std::unordered_map<std::string, HirDefinitionPtr> &defMap) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall || expr.name().empty()) {
    return nullptr;
  }

  std::vector<std::string> candidates;
  if (expr.name().front() == '/') {
    candidates.push_back(expr.name());
  } else {
    if (!expr.namespacePrefix().empty()) {
      candidates.push_back(expr.namespacePrefix() + "/" + expr.name());
    }
    candidates.push_back("/" + expr.name());
    if (expr.name().find('/') != std::string::npos) {
      candidates.push_back(expr.name());
    }
  }

  for (const auto &candidate : candidates) {
    auto it = defMap.find(candidate);
    if (it != defMap.end() && it->second != nullptr) {
      return it->second;
    }
  }
  return nullptr;
}

bool resolveUninitializedFieldReceiverInfo(
    const HirExprView &receiverExpr,
    const LocalMap &localsIn,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const LocalInfo *&receiverOut,
    std::string &structPathOut) {
  receiverOut = nullptr;
  structPathOut.clear();

  if (receiverExpr.kind() == HirExprKind::Name) {
    auto recvIt = localsIn.find(receiverExpr.name());
    if (recvIt == localsIn.end() || recvIt->second.structTypeName.empty()) {
      return false;
    }
    receiverOut = &recvIt->second;
    structPathOut = recvIt->second.structTypeName;
    return true;
  }

  if (receiverExpr.kind() != HirExprKind::Call || receiverExpr.isMethodCall) {
    return false;
  }

  if ((isBareOrInternalSoaHelperCall(receiverExpr, "location") ||
       isBareOrInternalSoaHelperCall(receiverExpr, "dereference")) &&
      receiverExpr.args().size() == 1) {
    return resolveUninitializedFieldReceiverInfo(
        receiverExpr.args().front(), localsIn, defMap, receiverOut, structPathOut);
  }

  HirDefinitionPtr helperDef = resolveUninitializedReceiverHelperDefinition(receiverExpr, defMap);
  if (helperDef == nullptr) {
    return false;
  }

  HirExprPtr returnedValueExpr = nullptr;
  for (const auto &stmt : helperDef->statements) {
    if (isReturnCall(stmt) && stmt.args().size() == 1) {
      returnedValueExpr = HirExprPtr(stmt.args().front());
    }
  }
  if (helperDef->returnExpr.has_value()) {
    returnedValueExpr = helperDef->returnExpr;
  }
  if (returnedValueExpr == nullptr || returnedValueExpr->kind() != HirExprKind::Name) {
    return false;
  }

  std::vector<HirExprPtr> orderedArgs;
  std::string argError;
  if (!buildOrderedCallArguments(receiverExpr, helperDef->parameters, orderedArgs, argError)) {
    return false;
  }

  for (size_t index = 0; index < helperDef->parameters.size() && index < orderedArgs.size();
       ++index) {
    const auto &param = helperDef->parameters[index];
    HirExprPtr argExpr = orderedArgs[index];
    if (argExpr == nullptr || param.name() != returnedValueExpr->name()) {
      continue;
    }
    std::string paramTypeName;
    std::vector<std::string> paramTemplateArgs;
    if (!extractFirstBindingTypeTransform(param, paramTypeName, paramTemplateArgs)) {
      return false;
    }
    const std::string normalizedParamType = normalizeCollectionBindingTypeName(paramTypeName);
    if (normalizedParamType != "Reference" && normalizedParamType != "Pointer") {
      return false;
    }
    return resolveUninitializedFieldReceiverInfo(
        *argExpr, localsIn, defMap, receiverOut, structPathOut);
  }

  return false;
}

namespace {

bool resolveUninitializedFieldStorageCandidateWithDefinitions(
    const HirExprView &storage,
    const LocalMap &localsIn,
    const FindUninitializedFieldTemplateArgFn &findFieldTemplateArg,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const LocalInfo *&receiverOut,
    std::string &structPathOut,
    std::string &typeTemplateArgOut) {
  receiverOut = nullptr;
  structPathOut.clear();
  typeTemplateArgOut.clear();
  if (!storage.isFieldAccess || storage.args().size() != 1) {
    return false;
  }
  if (!resolveUninitializedFieldReceiverInfo(
          storage.args().front(), localsIn, defMap, receiverOut, structPathOut)) {
    return false;
  }
  std::string typeTemplateArg;
  if (!findFieldTemplateArg(structPathOut, storage.name(), typeTemplateArg)) {
    return false;
  }
  typeTemplateArgOut = std::move(typeTemplateArg);
  return true;
}

bool resolveUninitializedFieldStorageTypeInfoWithDefinitions(
    const HirExprView &storage,
    const LocalMap &localsIn,
    const FindUninitializedFieldTemplateArgFn &findFieldTemplateArg,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveDefinitionNamespacePrefixFn &resolveDefinitionNamespacePrefix,
    const ResolveUninitializedFieldTypeInfoFn &resolveUninitializedTypeInfo,
    UninitializedFieldStorageTypeInfo &out,
    bool &resolvedOut,
    std::string &error) {
  out = UninitializedFieldStorageTypeInfo{};
  resolvedOut = false;

  const LocalInfo *receiver = nullptr;
  std::string structPath;
  std::string typeTemplateArg;
  if (!resolveUninitializedFieldStorageCandidateWithDefinitions(
          storage, localsIn, findFieldTemplateArg, defMap, receiver, structPath, typeTemplateArg)) {
    return true;
  }

  UninitializedTypeInfo typeInfo;
  const std::string namespacePrefix = resolveDefinitionNamespacePrefix(structPath);
  if (!resolveUninitializedTypeInfo(typeTemplateArg, namespacePrefix, typeInfo)) {
    if (error.empty()) {
      error = "native backend does not support uninitialized storage for type: " + typeTemplateArg;
    }
    return false;
  }

  out.receiver = receiver;
  out.structPath = std::move(structPath);
  out.typeInfo = typeInfo;
  resolvedOut = true;
  return true;
}

bool resolveUninitializedFieldStorageAccessWithDefinitions(
    const HirExprView &storage,
    const LocalMap &localsIn,
    const FindUninitializedFieldTemplateArgFn &findFieldTemplateArg,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveDefinitionNamespacePrefixFn &resolveDefinitionNamespacePrefix,
    const ResolveUninitializedFieldTypeInfoFn &resolveUninitializedTypeInfo,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot,
    UninitializedFieldStorageAccessInfo &out,
    bool &resolvedOut,
    std::string &error) {
  out = UninitializedFieldStorageAccessInfo{};
  resolvedOut = false;

  UninitializedFieldStorageTypeInfo typeInfo;
  if (!resolveUninitializedFieldStorageTypeInfoWithDefinitions(storage,
                                                               localsIn,
                                                               findFieldTemplateArg,
                                                               defMap,
                                                               resolveDefinitionNamespacePrefix,
                                                               resolveUninitializedTypeInfo,
                                                               typeInfo,
                                                               resolvedOut,
                                                               error)) {
    return false;
  }
  if (!resolvedOut) {
    return true;
  }

  StructSlotFieldInfo slot;
  if (!resolveStructFieldSlot(typeInfo.structPath, storage.name(), slot)) {
    return false;
  }
  out.receiver = typeInfo.receiver;
  out.fieldSlot = slot;
  out.typeInfo = typeInfo.typeInfo;
  if (slot.builtinVectorElementKnown && slot.slotCount == 5 &&
      slot.structPath == vectorBuiltinStructNormalizedPath()) {
    // A field of a builtin `vector<T>` is the whole record, whose elements `drop` destroys.
    out.typeInfo.structPath = nestedBuiltinVectorElementPath(
        slot.builtinVectorElementStructPath.empty() ? "scalar"
                                                    : slot.builtinVectorElementStructPath);
  }
  resolvedOut = true;
  return true;
}

bool resolveUninitializedStorageAccessWithDefinitions(
    const HirExprView &storage,
    const LocalMap &localsIn,
    const FindUninitializedFieldTemplateArgFn &findFieldTemplateArg,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveDefinitionNamespacePrefixFn &resolveDefinitionNamespacePrefix,
    const ResolveUninitializedFieldTypeInfoFn &resolveUninitializedTypeInfo,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot,
    UninitializedStorageAccessInfo &out,
    bool &resolvedOut,
    std::string &error) {
  out = UninitializedStorageAccessInfo{};
  resolvedOut = false;

  if (storage.kind() == HirExprKind::Call &&
      isBareOrInternalSoaHelperCall(storage, "dereference") && storage.args().size() == 1) {
    const HirExprView pointerExpr = storage.args().front();
    auto resolveTargetTypeInfo = [&](const std::string &targetType,
                                     const std::string &namespacePrefix,
                                     UninitializedTypeInfo &typeInfoOut) {
      std::string base;
      std::string argText;
      const std::string normalizedTargetType = normalizeCollectionBindingTypeName(targetType);
      if (!splitTemplateTypeName(normalizedTargetType, base, argText) ||
          normalizeCollectionBindingTypeName(base) != "uninitialized" || argText.empty()) {
        return false;
      }
      return resolveUninitializedTypeInfo(argText, namespacePrefix, typeInfoOut);
    };
    std::function<bool(const HirExprView &, const LocalInfo *&, UninitializedTypeInfo &, bool &)>
        resolveIndirectPointerTargetInfo;
    resolveIndirectPointerTargetInfo = [&](const HirExprView &candidate,
                                           const LocalInfo *&pointerOut,
                                           UninitializedTypeInfo &typeInfoOut,
                                           bool &pointerResolvedOut) -> bool {
      pointerOut = nullptr;
      typeInfoOut = UninitializedTypeInfo{};
      pointerResolvedOut = false;

      if (candidate.kind() == HirExprKind::Name) {
        auto pointerIt = localsIn.find(candidate.name());
        if (pointerIt != localsIn.end()) {
          if (resolveUninitializedTypeInfoFromPointerTargetLocal(pointerIt->second, typeInfoOut)) {
            // A pointer local can carry its pointee struct as written (`String` behind an import): resolve
            // the name in the scope of the use so the layout lookup gets the struct's path.
            if (!typeInfoOut.structPath.empty() && typeInfoOut.structPath.front() != '/') {
              UninitializedTypeInfo scoped;
              if (resolveUninitializedTypeInfo(
                      typeInfoOut.structPath, candidate.namespacePrefix(), scoped) &&
                  !scoped.structPath.empty()) {
                typeInfoOut.structPath = scoped.structPath;
              }
            }
            pointerOut = &pointerIt->second;
            pointerResolvedOut = true;
          }
        }
        return true;
      }
      if (candidate.kind() != HirExprKind::Call) {
        return true;
      }

      if (isIndexedArgsPackAccessCall(candidate) &&
          candidate.args().front().kind() == HirExprKind::Name) {
        auto pointerIt = localsIn.find(candidate.args().front().name());
        if (pointerIt != localsIn.end() &&
            resolveUninitializedTypeInfoFromArgsPackPointerTargetLocal(pointerIt->second,
                                                                       typeInfoOut)) {
          pointerOut = &pointerIt->second;
          pointerResolvedOut = true;
        }
        return true;
      }

      const std::string scopedCallPath = resolveScopedCallPath(candidate);
      if (isPointerRootPreservingStorageCall(scopedCallPath) && !candidate.args().empty()) {
        return resolveIndirectPointerTargetInfo(
            candidate.args().front(), pointerOut, typeInfoOut, pointerResolvedOut);
      }

      for (const std::string &templateArg : candidate.templateArgs()) {
        if (resolveTargetTypeInfo(templateArg, candidate.namespacePrefix(), typeInfoOut)) {
          pointerResolvedOut = true;
          return true;
        }
      }

      HirDefinitionPtr helperDef = resolveUninitializedReceiverHelperDefinition(candidate, defMap);
      if (helperDef == nullptr) {
        return true;
      }
      for (const auto &transform : helperDef->transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        std::string base;
        std::string argText;
        const std::string normalizedReturnType =
            normalizeCollectionBindingTypeName(transform.templateArgs.front());
        if (!splitTemplateTypeName(normalizedReturnType, base, argText) ||
            normalizeCollectionBindingTypeName(base) != "Pointer" || argText.empty()) {
          continue;
        }
        const std::string namespacePrefix = resolveDefinitionNamespacePrefix(helperDef->name);
        if (resolveTargetTypeInfo(argText, namespacePrefix, typeInfoOut)) {
          pointerResolvedOut = true;
          return true;
        }
      }
      return true;
    };
    if (pointerExpr.kind() == HirExprKind::Call &&
        isBareOrInternalSoaHelperCall(pointerExpr, "location") && pointerExpr.args().size() == 1) {
      return resolveUninitializedStorageAccessWithDefinitions(pointerExpr.args().front(),
                                                              localsIn,
                                                              findFieldTemplateArg,
                                                              defMap,
                                                              resolveDefinitionNamespacePrefix,
                                                              resolveUninitializedTypeInfo,
                                                              resolveStructFieldSlot,
                                                              out,
                                                              resolvedOut,
                                                              error);
    }
    const LocalInfo *pointerLocal = nullptr;
    UninitializedTypeInfo pointerTypeInfo;
    bool pointerResolved = false;
    if (!resolveIndirectPointerTargetInfo(
            pointerExpr, pointerLocal, pointerTypeInfo, pointerResolved)) {
      return false;
    }
    if (pointerResolved) {
      out.location = UninitializedStorageAccessInfo::Location::Indirect;
      out.pointer = pointerLocal;
      out.pointerExpr = HirExprPtr(pointerExpr);
      out.typeInfo = pointerTypeInfo;
      resolvedOut = true;
      return true;
    }
  }

  UninitializedLocalStorageAccessInfo localStorage;
  if (resolveUninitializedLocalStorageAccess(storage, localsIn, localStorage, resolvedOut)) {
    if (resolvedOut) {
      out.location = UninitializedStorageAccessInfo::Location::Local;
      out.local = localStorage.local;
      out.typeInfo = localStorage.typeInfo;
    }
    return true;
  }

  UninitializedFieldStorageAccessInfo fieldStorage;
  if (!resolveUninitializedFieldStorageAccessWithDefinitions(storage,
                                                             localsIn,
                                                             findFieldTemplateArg,
                                                             defMap,
                                                             resolveDefinitionNamespacePrefix,
                                                             resolveUninitializedTypeInfo,
                                                             resolveStructFieldSlot,
                                                             fieldStorage,
                                                             resolvedOut,
                                                             error)) {
    return false;
  }
  if (!resolvedOut) {
    return true;
  }

  out.location = UninitializedStorageAccessInfo::Location::Field;
  out.receiver = fieldStorage.receiver;
  out.fieldSlot = fieldStorage.fieldSlot;
  out.typeInfo = fieldStorage.typeInfo;
  resolvedOut = true;
  return true;
}

bool resolveUninitializedStorageAccessWithFieldBindingsAndDefinitions(
    const HirExprView &storage,
    const LocalMap &localsIn,
    const CollectUninitializedFieldBindingsFn &collectFieldBindings,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveDefinitionNamespacePrefixFn &resolveDefinitionNamespacePrefix,
    const ResolveUninitializedFieldTypeInfoFn &resolveUninitializedTypeInfo,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot,
    UninitializedStorageAccessInfo &out,
    bool &resolvedOut,
    std::string &error) {
  return resolveUninitializedStorageAccessWithDefinitions(
      storage,
      localsIn,
      [&](const std::string &structPath,
          const std::string &fieldName,
          std::string &typeTemplateArgOut) {
        return resolveUninitializedFieldTemplateArg(
            structPath, fieldName, collectFieldBindings, typeTemplateArgOut);
      },
      defMap,
      resolveDefinitionNamespacePrefix,
      resolveUninitializedTypeInfo,
      resolveStructFieldSlot,
      out,
      resolvedOut,
      error);
}

} // namespace

bool resolveUninitializedStorageAccessFromDefinitions(
    const HirExprView &storage,
    const LocalMap &localsIn,
    const CollectUninitializedFieldBindingsFn &collectFieldBindings,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveUninitializedFieldTypeInfoFn &resolveUninitializedTypeInfo,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot,
    UninitializedStorageAccessInfo &out,
    bool &resolvedOut,
    std::string &error) {
  return resolveUninitializedStorageAccessWithFieldBindingsAndDefinitions(
      storage,
      localsIn,
      collectFieldBindings,
      defMap,
      [&](const std::string &structPath) {
        return resolveDefinitionNamespacePrefix(defMap, structPath);
      },
      resolveUninitializedTypeInfo,
      resolveStructFieldSlot,
      out,
      resolvedOut,
      error);
}

bool resolveUninitializedStorageAccessFromDefinitionFieldIndex(
    const HirExprView &storage,
    const LocalMap &localsIn,
    const UninitializedFieldBindingIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveUninitializedFieldTypeInfoFn &resolveUninitializedTypeInfo,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot,
    UninitializedStorageAccessInfo &out,
    bool &resolvedOut,
    std::string &error) {
  return resolveUninitializedStorageAccessFromDefinitions(
      storage,
      localsIn,
      [&](const std::string &structPath, std::vector<UninitializedFieldBindingInfo> &fieldsOut) {
        return collectUninitializedFieldBindingsFromIndex(fieldIndex, structPath, fieldsOut);
      },
      defMap,
      resolveUninitializedTypeInfo,
      resolveStructFieldSlot,
      out,
      resolvedOut,
      error);
}

ResolveUninitializedStorageAccessFromFieldIndexFn
makeResolveUninitializedStorageAccessFromDefinitionFieldIndex(
    const UninitializedFieldBindingIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveUninitializedFieldTypeInfoFn &resolveUninitializedTypeInfo,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot,
    std::string &error) {
  return [fieldIndex, defMap, resolveUninitializedTypeInfo, resolveStructFieldSlot, &error](
             const HirExprView &storage,
             const LocalMap &localsIn,
             UninitializedStorageAccessInfo &out,
             bool &resolvedOut) {
    return resolveUninitializedStorageAccessFromDefinitionFieldIndex(storage,
                                                                     localsIn,
                                                                     fieldIndex,
                                                                     defMap,
                                                                     resolveUninitializedTypeInfo,
                                                                     resolveStructFieldSlot,
                                                                     out,
                                                                     resolvedOut,
                                                                     error);
  };
}

} // namespace primec::ir_lowerer
