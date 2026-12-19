#include "bindings/IrLowererHirBindingFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <string>
#include <vector>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirScope.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "primec/support/SoaPathHelpers.h"

namespace primec::ir_lowerer {

namespace {

using Kind = LocalInfo::Kind;
using ValueKind = LocalInfo::ValueKind;

std::string typeTextOf(const HirModule &module, TypeId typeId) {
  return trimTemplateTypeText(std::string(module.typeText(typeId)));
}

// The base and the argument text of a templated type, with the base's collection spelling normalized.
bool splitNormalized(const std::string &typeText, std::string &base, std::string &arg) {
  if (!splitTemplateTypeName(typeText, base, arg)) {
    return false;
  }
  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  return true;
}

bool isStringTypeText(const std::string &text) {
  return text == "string";
}

void setTargetFlags(Kind kind, bool toArray, bool toVector, bool toBuffer, LocalInfo &info) {
  const bool isReference = kind == Kind::Reference;
  if (toArray) {
    (isReference ? info.referenceToArray : info.pointerToArray) = true;
  }
  if (toVector) {
    (isReference ? info.referenceToVector : info.pointerToVector) = true;
  }
  if (toBuffer) {
    (isReference ? info.referenceToBuffer : info.pointerToBuffer) = true;
  }
}

void setElementKindIfUnknown(const std::string &elementType, LocalInfo &info) {
  if (info.valueKind == ValueKind::Unknown) {
    info.valueKind = valueKindFromTypeName(elementType);
  }
}

// `Reference<vector<T>>`, `Pointer<soa<T>>`: the vector flag, the element kind, and for a struct element the path of the
// specialized collection.
void setVectorTargetInfo(const std::string &base, const std::string &arg, LocalInfo &info) {
  const bool isSoa = base == "soa";
  setTargetFlags(info.kind, false, true, false, info);
  info.isSoaVector = isSoa;
  const std::string elementType = trimTemplateTypeText(arg);
  setElementKindIfUnknown(elementType, info);
  if (!info.structTypeName.empty() || valueKindFromTypeName(elementType) != ValueKind::Unknown) {
    return;
  }
  const std::string unrooted =
      !elementType.empty() && elementType.front() == '/' ? elementType.substr(1) : elementType;
  info.structTypeName = isSoa ? specializedExperimentalSoaVectorStructPathForElementType(unrooted)
                              : specializedCollectionVectorRecordPathForElementType(elementType);
}

void setMapTargetInfo(const std::string &arg, LocalInfo &info) {
  std::vector<std::string> args;
  if (!splitTemplateArgs(arg, args) || args.size() != 2) {
    return;
  }
  info.keyValueKeyKind = valueKindFromTypeName(trimTemplateTypeText(args[0]));
  info.keyValueValueKind = valueKindFromTypeName(trimTemplateTypeText(args[1]));
  if (info.valueKind == ValueKind::Unknown) {
    info.valueKind = info.keyValueValueKind;
  }
}

// The `vector`, `soa` or `map` a binding type is or points to, looking through `uninitialized<>` and one `Reference` or
// `Pointer`: the semantic analysis publishes the element kinds of such a binding as a collection specialization.
bool collectionOfBindingType(const std::string &typeText,
                             std::string &baseOut,
                             std::string &argOut) {
  std::string text = unwrapTopLevelUninitializedTypeText(typeText);
  std::string base;
  std::string arg;
  if (!splitNormalized(text, base, arg)) {
    return false;
  }
  if (base == "Reference" || base == "Pointer") {
    text = unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(arg));
    if (!splitNormalized(text, base, arg)) {
      return false;
    }
  }
  if (base != "vector" && base != "soa" && base != "map") {
    return false;
  }
  baseOut = base;
  argOut = arg;
  return true;
}

// The element kind of a collection binding: the element of a `vector` or `soa`, the value of a `map`.
ValueKind collectionElementKind(const std::string &base, const std::string &arg) {
  if (base != "map") {
    return valueKindFromTypeName(trimTemplateTypeText(arg));
  }
  std::vector<std::string> args;
  return splitTemplateArgs(arg, args) && args.size() == 2
             ? valueKindFromTypeName(trimTemplateTypeText(args[1]))
             : ValueKind::Unknown;
}

} // namespace

Kind bindingKindOfHirType(const HirModule &module, TypeId typeId) {
  std::string normalized = typeTextOf(module, typeId);
  // The record a call of the stdlib vector returns is a struct value, whatever the collection spelling of its path says.
  if (isCollectionVectorRecordPath(normalized)) {
    return Kind::Value;
  }
  std::string base;
  std::string arg;
  if (collectionOfBindingType(normalized, base, arg) && (base == "vector" || base == "soa") &&
      normalized.rfind("uninitialized<", 0) == 0) {
    return Kind::Vector;
  }
  if (splitTemplateTypeName(normalized, base, arg)) {
    normalized = trimTemplateTypeText(base);
  }
  normalized = normalizeCollectionBindingTypeName(normalized);
  if (normalized == "Reference") {
    return Kind::Reference;
  }
  if (normalized == "Pointer") {
    return Kind::Pointer;
  }
  if (normalized == "array") {
    return Kind::Array;
  }
  if (normalized == "vector" || normalized == "soa") {
    return Kind::Vector;
  }
  if (normalized == "Buffer") {
    return Kind::Buffer;
  }
  return Kind::Value;
}

ValueKind bindingValueKindOfHirType(const HirModule &module, TypeId typeId, Kind kind) {
  const std::string normalized = typeTextOf(module, typeId);
  std::string base;
  std::string arg;
  if (collectionOfBindingType(normalized, base, arg)) {
    return collectionElementKind(base, arg);
  }
  if (splitNormalized(normalized, base, arg)) {
    std::vector<std::string> args;
    if (base == "Pointer" || base == "Reference") {
      return valueKindFromTypeName(unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(arg)));
    }
    if (base == "array" || base == "vector" || base == "soa" || base == "Buffer") {
      return valueKindFromTypeName(trimTemplateTypeText(arg));
    }
    if (base == "map") {
      if (splitTemplateArgs(arg, args) && args.size() == 2) {
        return valueKindFromTypeName(trimTemplateTypeText(args[1]));
      }
      return ValueKind::Unknown;
    }
    if (base == "Result") {
      if (splitTemplateArgs(arg, args)) {
        return args.size() == 2 ? ValueKind::Int64 : ValueKind::Int32;
      }
      return ValueKind::Unknown;
    }
    if (base == "File") {
      return ValueKind::Int64;
    }
    const ValueKind baseKind = valueKindFromTypeName(base);
    if (baseKind != ValueKind::Unknown) {
      return baseKind;
    }
  } else {
    const ValueKind nameKind =
        valueKindFromTypeName(normalizeCollectionBindingTypeName(normalized));
    if (nameKind != ValueKind::Unknown) {
      return nameKind;
    }
  }
  if (kind != Kind::Value || !normalized.empty()) {
    return ValueKind::Unknown;
  }
  return ValueKind::Int32;
}

bool isStringHirType(const HirModule &module, TypeId typeId) {
  const std::string normalized = typeTextOf(module, typeId);
  if (isStringTypeText(normalized)) {
    return true;
  }
  std::string base;
  std::string arg;
  return splitNormalized(normalized, base, arg) && (base == "Pointer" || base == "Reference") &&
         isStringTypeText(trimTemplateTypeText(arg));
}

bool isFileErrorHirType(const HirModule &module, TypeId typeId) {
  const std::string normalized = typeTextOf(module, typeId);
  if (normalized == "FileError") {
    return true;
  }
  std::string base;
  std::string arg;
  return splitNormalized(normalized, base, arg) && (base == "Reference" || base == "Pointer") &&
         unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(arg)) == "FileError";
}

void setReferenceTargetInfoOfHirType(const HirModule &module, TypeId typeId, LocalInfo &info) {
  if (info.kind != Kind::Reference && info.kind != Kind::Pointer) {
    return;
  }
  std::string base;
  std::string arg;
  if (!splitNormalized(typeTextOf(module, typeId), base, arg) ||
      (base != "Reference" && base != "Pointer")) {
    return;
  }
  const std::string targetType = unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(arg));
  std::string rooted = trimTemplateTypeText(targetType);
  if (!rooted.empty() && rooted.front() != '/') {
    rooted.insert(rooted.begin(), '/');
  }
  if (soa_paths::isExperimentalColumnarVectorSpecializedTypePath(rooted)) {
    setTargetFlags(info.kind, false, true, false, info);
    info.isSoaVector = true;
    if (info.structTypeName.empty()) {
      info.structTypeName = rooted;
    }
    return;
  }
  std::string targetArg;
  if (!splitNormalized(targetType, base, targetArg)) {
    return;
  }
  if (base == "array") {
    setTargetFlags(info.kind, true, false, false, info);
    setElementKindIfUnknown(trimTemplateTypeText(targetArg), info);
  } else if (base == "vector" || base == "soa") {
    setVectorTargetInfo(base, targetArg, info);
  } else if (base == "Buffer") {
    setTargetFlags(info.kind, false, false, true, info);
    setElementKindIfUnknown(trimTemplateTypeText(targetArg), info);
  } else if (base == "map") {
    setMapTargetInfo(targetArg, info);
  } else if (base == "File") {
    info.isFileHandle = true;
    if (info.valueKind == ValueKind::Unknown) {
      info.valueKind = ValueKind::Int64;
    }
  }
}

const HirModule *currentHirModule() {
  const HirIndex *index = currentHirIndex();
  return index == nullptr ? nullptr : &index->module();
}

std::optional<TypeId> hirTypeIdOfBinding(const HirExprView &binding) {
  if (const HirLocalDecl *local = hirLocalOfBinding(binding)) {
    return local->typeId;
  }
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || binding.semanticNodeId != 0 || binding.rewrittenFromNodeId == 0) {
    return std::nullopt;
  }
  // A copy of a binding that spells its type from the semantic product names the binding it copies.
  if (const HirLocalDecl *local = index->findLocal(binding.rewrittenFromNodeId)) {
    return local->typeId;
  }
  const HirExpr *value = index->findExpr(binding.rewrittenFromNodeId);
  if (value == nullptr) {
    return std::nullopt;
  }
  return value->typeId;
}

const HirLocalDecl *hirLocalOfBinding(const HirExprView &binding) {
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || binding.semanticNodeId == 0) {
    return nullptr;
  }
  return index->findLocal(binding.semanticNodeId);
}

bool definitionReturnsBuiltinMap(const HirDefinitionView &callee) {
  const HirIndex *index = currentHirIndex();
  if (index == nullptr) {
    return false;
  }
  const HirModule &module = index->module();
  const std::optional<SymbolId> pathId = module.symbols.lookup(callee.fullPath);
  if (!pathId.has_value()) {
    return false;
  }
  const auto defIt = module.defByPath.find(*pathId);
  if (defIt == module.defByPath.end()) {
    return false;
  }
  const HirFunction *function = module.findFunction(defIt->second);
  return function != nullptr && function->returnsBuiltinMap;
}

} // namespace primec::ir_lowerer
