#include "bindings/IrLowererStorageResolution.h"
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

bool resolveUninitializedTypeInfo(const std::string &typeText,
                                  const std::string &namespacePrefix,
                                  const ResolveStructTypeNameFn &resolveStructTypePath,
                                  UninitializedTypeInfo &out,
                                  std::string &error) {
  out = UninitializedTypeInfo{};
  if (typeText.empty()) {
    return false;
  }
  auto isSupportedNumeric = [](LocalInfo::ValueKind kind) {
    return kind == LocalInfo::ValueKind::Int32 || kind == LocalInfo::ValueKind::Int64 ||
           (kind == LocalInfo::ValueKind::UInt64 || kind == LocalInfo::ValueKind::UInt8) ||
           kind == LocalInfo::ValueKind::Float32 || kind == LocalInfo::ValueKind::Float64 ||
           kind == LocalInfo::ValueKind::Bool;
  };

  std::string base;
  std::string argText;
  if (splitTemplateTypeName(typeText, base, argText)) {
    base = normalizeCollectionBindingTypeName(base);
    if (base == "array" || base == "vector") {
      std::vector<std::string> args;
      if (!splitTemplateArgs(argText, args) || args.size() != 1) {
        error = "native backend requires " + base + " to have exactly one template argument";
        return false;
      }
      LocalInfo::ValueKind elemKind = valueKindFromTypeName(trimTemplateTypeText(args.front()));
      if (!isSupportedNumeric(elemKind)) {
        error = "native backend only supports numeric/bool uninitialized " + base + " storage";
        return false;
      }
      out.kind = (base == "array") ? LocalInfo::Kind::Array : LocalInfo::Kind::Vector;
      out.valueKind = elemKind;
      return true;
    }
    if (base == "map") {
      std::vector<std::string> args;
      if (!splitTemplateArgs(argText, args) || args.size() != 2) {
        error = "native backend requires map to have exactly two template arguments";
        return false;
      }
      LocalInfo::ValueKind keyKind = valueKindFromTypeName(trimTemplateTypeText(args.front()));
      LocalInfo::ValueKind valueKind = valueKindFromTypeName(trimTemplateTypeText(args.back()));
      if (keyKind == LocalInfo::ValueKind::Unknown || valueKind == LocalInfo::ValueKind::Unknown ||
          valueKind == LocalInfo::ValueKind::String) {
        error = "native backend only supports numeric/bool collection payloads for uninitialized "
                "storage";
        return false;
      }
      out.kind = LocalInfo::Kind::Value;
      out.valueKind = valueKind;
      out.keyValueKeyKind = keyKind;
      out.keyValueValueKind = valueKind;
      return true;
    }
    if (base == "Pointer" || base == "Reference" || base == "Buffer") {
      out.kind = LocalInfo::Kind::Value;
      out.valueKind = LocalInfo::ValueKind::Int64;
      return true;
    }
    error = "native backend does not support uninitialized storage for type: " + typeText;
    return false;
  }

  LocalInfo::ValueKind kind = valueKindFromTypeName(typeText);
  if (isSupportedNumeric(kind)) {
    out.kind = LocalInfo::Kind::Value;
    out.valueKind = kind;
    return true;
  }
  std::string resolved;
  if (resolveStructTypePath(typeText, namespacePrefix, resolved)) {
    out.kind = LocalInfo::Kind::Value;
    out.structPath = resolved;
    return true;
  }
  if (kind == LocalInfo::ValueKind::String) {
    out.kind = LocalInfo::Kind::Value;
    out.valueKind = kind;
    return true;
  }
  return false;
}

bool resolveUninitializedTypeInfoFromLocalStorage(const LocalInfo &local,
                                                  UninitializedTypeInfo &out) {
  out = UninitializedTypeInfo{};
  if (!local.isUninitializedStorage) {
    return false;
  }
  out.kind = local.kind;
  out.valueKind = local.valueKind;
  out.keyValueKeyKind = local.keyValueKeyKind;
  out.keyValueValueKind = local.keyValueValueKind;
  out.structPath = local.structTypeName;
  return true;
}

bool resolveUninitializedTypeInfoFromPointerTargetLocal(const LocalInfo &local,
                                                        UninitializedTypeInfo &out) {
  out = UninitializedTypeInfo{};
  if (!local.targetsUninitializedStorage ||
      (local.kind != LocalInfo::Kind::Pointer && local.kind != LocalInfo::Kind::Reference)) {
    return false;
  }

  out.kind = LocalInfo::Kind::Value;
  if (local.referenceToArray || local.pointerToArray) {
    out.kind = LocalInfo::Kind::Array;
  } else if (local.referenceToVector || local.pointerToVector) {
    out.kind = LocalInfo::Kind::Vector;
  } else if (hasKeyValueKinds(local)) {
    out.kind = LocalInfo::Kind::Value;
  } else if (local.referenceToBuffer || local.pointerToBuffer) {
    out.kind = LocalInfo::Kind::Buffer;
  }
  out.valueKind = local.valueKind;
  out.keyValueKeyKind = local.keyValueKeyKind;
  out.keyValueValueKind = local.keyValueValueKind;
  out.structPath = local.structTypeName;
  if (local.pointerToVector && !local.isSoaVector && local.vectorElementLifecyclePath.has_value() &&
      !local.vectorElementLifecyclePath->empty()) {
    // A slot of a builtin vector of structs (or of vectors): the record, with the path its elements go through.
    out.structPath = nestedBuiltinVectorElementPath(*local.vectorElementLifecyclePath);
  } else if (local.pointerToVector && !local.isSoaVector) {
    // A slot of a builtin `vector<T>` of scalars is the whole five-slot record. A local names no record
    // or the builtin `/vector`; a record named by the element type's hash is the stdlib vector's.
    constexpr LocalInfo::ValueKind ScalarKinds[] = {LocalInfo::ValueKind::Int32,
                                                    LocalInfo::ValueKind::Int64,
                                                    LocalInfo::ValueKind::UInt64,
                                                    LocalInfo::ValueKind::Float32,
                                                    LocalInfo::ValueKind::Float64,
                                                    LocalInfo::ValueKind::Bool,
                                                    LocalInfo::ValueKind::UInt8};
    for (const LocalInfo::ValueKind kind : ScalarKinds) {
      const std::string elementType = typeNameForValueKind(kind);
      const bool namedByLocalKind = (local.structTypeName.empty() ||
                                     local.structTypeName == vectorBuiltinStructNormalizedPath()) &&
                                    local.valueKind == kind;
      if (namedByLocalKind ||
          (!local.structTypeName.empty() &&
           local.structTypeName ==
               specializedCollectionVectorRecordPathForElementType(elementType))) {
        out.structPath = nestedBuiltinVectorElementPath(elementType);
        break;
      }
    }
  }
  return true;
}

bool resolveUninitializedTypeInfoFromArgsPackPointerTargetLocal(const LocalInfo &local,
                                                                UninitializedTypeInfo &out) {
  out = UninitializedTypeInfo{};
  if (!local.isArgsPack || !local.targetsUninitializedStorage ||
      (local.argsPackElementKind != LocalInfo::Kind::Pointer &&
       local.argsPackElementKind != LocalInfo::Kind::Reference)) {
    return false;
  }

  out.kind = LocalInfo::Kind::Value;
  if (local.referenceToArray || local.pointerToArray) {
    out.kind = LocalInfo::Kind::Array;
  } else if (local.referenceToVector || local.pointerToVector) {
    out.kind = LocalInfo::Kind::Vector;
  } else if (hasKeyValueKinds(local)) {
    out.kind = LocalInfo::Kind::Value;
  } else if (local.referenceToBuffer || local.pointerToBuffer) {
    out.kind = LocalInfo::Kind::Buffer;
  }
  out.valueKind = local.valueKind;
  out.keyValueKeyKind = local.keyValueKeyKind;
  out.keyValueValueKind = local.keyValueValueKind;
  out.structPath = local.structTypeName;
  return true;
}

bool resolveUninitializedLocalStorageCandidate(const HirExprView &storage,
                                               const LocalMap &localsIn,
                                               const LocalInfo *&localOut,
                                               UninitializedTypeInfo &typeInfoOut,
                                               bool &resolvedOut) {
  localOut = nullptr;
  typeInfoOut = UninitializedTypeInfo{};
  resolvedOut = false;
  if (storage.kind() != HirExprKind::Name) {
    return false;
  }
  auto localIt = localsIn.find(storage.name());
  if (localIt != localsIn.end() &&
      resolveUninitializedTypeInfoFromLocalStorage(localIt->second, typeInfoOut)) {
    localOut = &localIt->second;
    resolvedOut = true;
  }
  return true;
}

bool resolveUninitializedLocalStorageAccess(const HirExprView &storage,
                                            const LocalMap &localsIn,
                                            UninitializedLocalStorageAccessInfo &out,
                                            bool &resolvedOut) {
  out = UninitializedLocalStorageAccessInfo{};
  resolvedOut = false;

  const LocalInfo *local = nullptr;
  UninitializedTypeInfo typeInfo;
  if (!resolveUninitializedLocalStorageCandidate(storage, localsIn, local, typeInfo, resolvedOut)) {
    return false;
  }
  if (!resolvedOut) {
    return true;
  }
  out.local = local;
  out.typeInfo = typeInfo;
  resolvedOut = true;
  return true;
}
} // namespace primec::ir_lowerer
