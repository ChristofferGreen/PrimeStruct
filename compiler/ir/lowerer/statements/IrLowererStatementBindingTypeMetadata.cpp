#include "statements/IrLowererStatementBindingInternal.h"

#include <algorithm>
#include <cctype>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "results/IrLowererResultHelpers.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "core/IrLowererSemanticTypeRef.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

bool isExplicitPackedResultLiteral(const Expr &expr) {
  return expr.kind() == Expr::Kind::Literal && !expr.isUnsigned && expr.intWidth == 64 &&
         expr.literalValue() == 4294967296ull;
}

bool isPointerMemoryIntrinsicCallImpl(const Expr &expr) {
  std::string builtinName;
  if (expr.kind() != Expr::Kind::Call || !getBuiltinMemoryName(expr, builtinName)) {
    return false;
  }
  return builtinName == "alloc" || builtinName == "realloc" || builtinName == "at" ||
         builtinName == "at_unsafe" || builtinName == "reinterpret";
}

bool inferPointerMemoryIntrinsicTargetsUninitializedStorageImpl(const Expr &expr, const LocalMap &localsIn) {
  std::string builtinName;
  if (expr.kind() != Expr::Kind::Call || !getBuiltinMemoryName(expr, builtinName)) {
    return false;
  }
  if (builtinName == "alloc" && expr.templateArgs().size() == 1) {
    std::string targetType;
    return extractTopLevelUninitializedTypeText(expr.templateArgs().front(), targetType);
  }
  if (builtinName == "reinterpret" && expr.templateArgs().size() == 1 && expr.args().size() == 1) {
    std::string targetType;
    return extractTopLevelUninitializedTypeText(expr.templateArgs().front(), targetType);
  }
  if ((builtinName == "realloc" && expr.args().size() == 2) ||
      (builtinName == "at" && expr.args().size() == 3) ||
      (builtinName == "at_unsafe" && expr.args().size() == 2)) {
    if (expr.args().front().kind() != Expr::Kind::Name) {
      return false;
    }
    auto it = localsIn.find(expr.args().front().name());
    return it != localsIn.end() && it->second.targetsUninitializedStorage;
  }
  return false;
}

bool resolveSpecializedKeyValueStorageStructPath(const std::string &typeText, std::string &structPathOut) {
  structPathOut.clear();
  std::string normalizedType = trimTemplateTypeText(typeText);
  std::string base;
  std::string argList;
  if (splitTemplateTypeName(normalizedType, base, argList)) {
    const std::string normalizedBase =
        normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
    if ((normalizedBase == "Reference" || normalizedBase == "Pointer") && !argList.empty()) {
      std::vector<std::string> wrappedArgs;
      if (splitTemplateArgs(argList, wrappedArgs) && wrappedArgs.size() == 1) {
        normalizedType = unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(wrappedArgs.front()));
      } else {
        normalizedType = unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(argList));
      }
    }
  }
  if (!normalizedType.empty() && normalizedType.front() != '/') {
    normalizedType.insert(normalizedType.begin(), '/');
  }
  if (isKeyValueStorageStructPath(normalizedType) &&
      normalizedType.find("__") != std::string::npos) {
    structPathOut = normalizedType;
    return true;
  }
  return false;
}

bool resolveSpecializedExperimentalSoaVectorStructPath(const std::string &typeText,
                                                       std::string &structPathOut) {
  structPathOut.clear();
  std::string normalizedType = trimTemplateTypeText(typeText);
  while (true) {
    if (!normalizedType.empty() && normalizedType.front() != '/') {
      normalizedType.insert(normalizedType.begin(), '/');
    }
    if (soa_paths::isExperimentalColumnarVectorSpecializedTypePath(normalizedType)) {
      structPathOut = normalizedType;
      return true;
    }

    std::string base;
    std::string argList;
    if (!splitTemplateTypeName(normalizedType, base, argList)) {
      return false;
    }

    const std::string normalizedBase =
        normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
    if ((normalizedBase == "Reference" || normalizedBase == "Pointer") && !argList.empty()) {
      std::vector<std::string> wrappedArgs;
      if (splitTemplateArgs(argList, wrappedArgs) && wrappedArgs.size() == 1) {
        normalizedType = unwrapTopLevelUninitializedTypeText(
            trimTemplateTypeText(wrappedArgs.front()));
      } else {
        normalizedType = unwrapTopLevelUninitializedTypeText(
            trimTemplateTypeText(argList));
      }
      continue;
    }

    if (normalizedBase != "soa" || argList.empty()) {
      return false;
    }

    std::vector<std::string> templateArgs;
    if (!splitTemplateArgs(argList, templateArgs) || templateArgs.size() != 1) {
      return false;
    }

    std::string normalizedArg = trimTemplateTypeText(templateArgs.front());
    if (!normalizedArg.empty() && normalizedArg.front() == '/') {
      normalizedArg.erase(normalizedArg.begin());
    }
    structPathOut =
        specializedExperimentalSoaVectorStructPathForElementType(normalizedArg);
    return true;
  }
}

} // namespace

bool applyErrorTypeMetadata(const std::string &typeText, LocalInfo &infoOut) {
  const std::string normalized = trimTemplateTypeText(typeText);
  if (normalized != "FileError" && normalized != "/std/file/FileError" &&
      normalized != "ImageError" && normalized != "/std/image/ImageError" &&
      normalized != "ContainerError" && normalized != collection_helpers::kCanonicalContainerErrorType &&
      normalized != "GfxError" && normalized != "/std/gfx/GfxError" &&
      normalized != "/std/gfx/experimental/GfxError") {
    return false;
  }

  if (normalized == "FileError" || normalized == "/std/file/FileError") {
    infoOut.errorTypeName = "FileError";
    infoOut.isFileError = true;
    infoOut.errorHelperNamespacePath = "/std/file/FileError";
  } else if (normalized == "ImageError" || normalized == "/std/image/ImageError") {
    infoOut.errorTypeName = "ImageError";
    infoOut.errorHelperNamespacePath = "/std/image/ImageError";
    infoOut.structTypeName = "/std/image/ImageError";
  } else if (normalized == "ContainerError" || normalized == collection_helpers::kCanonicalContainerErrorType) {
    infoOut.errorTypeName = "ContainerError";
    infoOut.errorHelperNamespacePath = collection_helpers::kCanonicalContainerErrorType;
    infoOut.structTypeName = collection_helpers::kCanonicalContainerErrorType;
  } else {
    infoOut.errorTypeName = "GfxError";
    infoOut.errorHelperNamespacePath =
        normalized == "/std/gfx/experimental/GfxError" ? "/std/gfx/experimental/GfxError"
                                                        : "/std/gfx/GfxError";
    infoOut.structTypeName = infoOut.errorHelperNamespacePath;
  }
  infoOut.valueKind = LocalInfo::ValueKind::Int32;
  return true;
}

bool isFileHandleTypeText(const std::string &typeText) {
  std::string base;
  std::string arg;
  return splitTemplateTypeName(trimTemplateTypeText(typeText), base, arg) &&
         normalizeCollectionBindingTypeName(base) == "File";
}

bool extractResultValueTypeText(const std::string &typeText, std::string &valueTypeOut) {
  valueTypeOut.clear();
  std::string base;
  std::string argList;
  std::vector<std::string> args;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argList) ||
      normalizeCollectionBindingTypeName(base) != "Result" ||
      !splitTemplateArgs(argList, args) || args.size() != 2) {
    return false;
  }
  valueTypeOut = trimTemplateTypeText(args.front());
  return true;
}

bool hasSoaVectorTypeTransform(const Expr &expr) {
  for (const auto &transform : expr.transforms()) {
    if (normalizeCollectionBindingTypeName(transform.name) == "soa") {
      return true;
    }
  }
  return false;
}

bool extractArgsPackElementTypeText(const Expr &expr, std::string &typeTextOut) {
  typeTextOut.clear();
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
    if (transform.name != "args" || transform.templateArgs.size() != 1) {
      return false;
    }
    typeTextOut = trimTemplateTypeText(transform.templateArgs.front());
    return !typeTextOut.empty();
  }
  return false;
}

bool extractArgsPackElementTypeTextFromTypeText(const std::string &typeText,
                                                std::string &typeTextOut,
                                                const SemanticProgram *semanticProgram,
                                                TypeId typeId) {
  typeTextOut.clear();
  std::string base;
  std::string arg;
  if (!splitSemanticTypeRef(semanticProgram, typeId, trimTemplateTypeText(typeText), base, arg)) {
    return false;
  }
  if (normalizeCollectionBindingTypeName(trimTemplateTypeText(base)) != "array") {
    return false;
  }
  typeTextOut = trimTemplateTypeText(arg);
  return !typeTextOut.empty();
}

bool isExplicitPackedResultReturnExpr(const Expr &expr) {
  if (!(expr.kind() == Expr::Kind::Call && isSimpleCallName(expr, "multiply") &&
        expr.args().size() == 2)) {
    return false;
  }
  return isExplicitPackedResultLiteral(expr.args()[0]) ||
         isExplicitPackedResultLiteral(expr.args()[1]);
}

bool inferCallParameterDefaultResultInfo(
    const Expr &expr,
    const LocalMap &localsForKindInference,
    const ExprLocalsValueKindFn &inferExprKind,
    const std::function<const Definition *(const Expr &, const LocalMap &)> &resolveMethodCallDefinition,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    ResultExprInfo &infoOut,
    const SemanticProgram *semanticProgram,
    const SemanticProductIndex *semanticIndex) {
  const auto resolveMethodCall = resolveMethodCallDefinition
                                     ? resolveMethodCallDefinition
                                     : [](const Expr &, const LocalMap &) -> const Definition * { return nullptr; };
  const auto resolveDefinition = resolveDefinitionCall
                                     ? resolveDefinitionCall
                                     : [](const Expr &) -> const Definition * { return nullptr; };
  const auto lookupReturnInfo = getReturnInfo ? getReturnInfo : [](const std::string &, ReturnInfo &) { return false; };
  return resolveResultExprInfoFromLocals(
      expr,
      localsForKindInference,
      resolveMethodCall,
      resolveDefinition,
      lookupReturnInfo,
      [&](const Expr &valueExpr, const LocalMap &valueLocals) { return inferExprKind(valueExpr, valueLocals); },
      infoOut,
      semanticProgram,
      semanticIndex);
}

void applyArgsPackElementMetadata(const std::string &typeText,
                                  LocalInfo &infoOut,
                                  const SemanticProgram *semanticProgram,
                                  TypeId typeId) {
  if (applyErrorTypeMetadata(typeText, infoOut)) {
    return;
  }

  bool resultHasValue = false;
  LocalInfo::ValueKind resultValueKind = LocalInfo::ValueKind::Unknown;
  std::string resultErrorType;
  if (parseResultTypeName(typeText, resultHasValue, resultValueKind, resultErrorType)) {
    infoOut.isResult = true;
    infoOut.resultHasValue = resultHasValue;
    std::string resultValueType;
    infoOut.resultValueCollectionKind = LocalInfo::Kind::Value;
    infoOut.resultValueMapKeyKind = LocalInfo::ValueKind::Unknown;
    infoOut.resultValueStructType.clear();
    infoOut.resultValueIsFileHandle =
        resultHasValue && extractResultValueTypeText(typeText, resultValueType) &&
        isFileHandleTypeText(resultValueType);
    if (resultHasValue && !resultValueType.empty()) {
      resolveSupportedResultCollectionType(
          resultValueType,
          infoOut.resultValueCollectionKind,
          infoOut.resultValueKind,
          &infoOut.resultValueMapKeyKind);
      if (infoOut.resultValueCollectionKind == LocalInfo::Kind::Value) {
        LocalInfo resultValueInfo;
        if (applyErrorTypeMetadata(resultValueType, resultValueInfo) &&
            !resultValueInfo.structTypeName.empty()) {
          infoOut.resultValueStructType = resultValueInfo.structTypeName;
          infoOut.resultValueKind = LocalInfo::ValueKind::Unknown;
        }
      }
    }
    if (infoOut.resultValueIsFileHandle) {
      infoOut.resultValueKind = LocalInfo::ValueKind::Int64;
    } else if (infoOut.resultValueCollectionKind == LocalInfo::Kind::Value) {
      if (infoOut.resultValueStructType.empty()) {
        infoOut.resultValueKind = resultValueKind;
      }
    }
    infoOut.resultErrorType = resultErrorType;
    infoOut.valueKind = resultHasValue ? LocalInfo::ValueKind::Int64 : LocalInfo::ValueKind::Int32;
    return;
  }

  std::string base;
  std::string arg;
  if (!splitSemanticTypeRef(semanticProgram, typeId, typeText, base, arg)) {
    return;
  }
  base = normalizeCollectionBindingTypeName(base);
  if (base == "File") {
    infoOut.isFileHandle = true;
    infoOut.valueKind = LocalInfo::ValueKind::Int64;
    return;
  }
  if (base == "Buffer") {
    infoOut.argsPackElementKind = LocalInfo::Kind::Buffer;
    infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(arg));
    return;
  }
  if (base == "array") {
    infoOut.argsPackElementKind = LocalInfo::Kind::Array;
    infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(arg));
    return;
  }
  if (base == "Pointer") {
    infoOut.argsPackElementKind = LocalInfo::Kind::Pointer;
    std::string pointerTargetType = trimTemplateTypeText(arg);
    if (extractTopLevelUninitializedTypeText(pointerTargetType, pointerTargetType)) {
      infoOut.targetsUninitializedStorage = true;
    }
    std::string normalizedPointerTargetType = trimTemplateTypeText(pointerTargetType);
    if (!normalizedPointerTargetType.empty() &&
        normalizedPointerTargetType.front() != '/') {
      normalizedPointerTargetType.insert(normalizedPointerTargetType.begin(), '/');
    }
    if (soa_paths::isExperimentalColumnarVectorSpecializedTypePath(normalizedPointerTargetType)) {
      infoOut.pointerToVector = true;
      infoOut.isSoaVector = true;
      infoOut.structTypeName = normalizedPointerTargetType;
      return;
    }
    std::string pointerBase;
    std::string pointerArg;
    const bool pointerTargetIsTemplate =
        splitTemplateTypeName(pointerTargetType, pointerBase, pointerArg);
    if (pointerTargetIsTemplate && normalizeCollectionBindingTypeName(pointerBase) == "File") {
      infoOut.isFileHandle = true;
      infoOut.valueKind = LocalInfo::ValueKind::Int64;
      return;
    }
    if (pointerTargetIsTemplate && normalizeCollectionBindingTypeName(pointerBase) == "array") {
      infoOut.pointerToArray = true;
      infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(pointerArg));
      return;
    }
    if (pointerTargetIsTemplate && normalizeCollectionBindingTypeName(pointerBase) == "vector") {
      infoOut.pointerToVector = true;
      infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(pointerArg));
      return;
    }
    if (pointerTargetIsTemplate && normalizeCollectionBindingTypeName(pointerBase) == "soa") {
      infoOut.pointerToVector = true;
      infoOut.isSoaVector = true;
      infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(pointerArg));
      resolveSpecializedExperimentalSoaVectorStructPath(pointerTargetType,
                                                       infoOut.structTypeName);
      return;
    }
    if (pointerTargetIsTemplate && normalizeCollectionBindingTypeName(pointerBase) == "map") {
      std::vector<std::string> args;
      if (!splitTemplateArgs(pointerArg, args) || args.size() != 2) {
        return;
      }
      infoOut.keyValueKeyKind = valueKindFromTypeName(trimTemplateTypeText(args[0]));
      infoOut.keyValueValueKind = valueKindFromTypeName(trimTemplateTypeText(args[1]));
      infoOut.valueKind = infoOut.keyValueValueKind;
      resolveSpecializedKeyValueStorageStructPath(pointerTargetType, infoOut.structTypeName);
      return;
    }
    if (pointerTargetIsTemplate && normalizeCollectionBindingTypeName(pointerBase) == "Buffer") {
      infoOut.pointerToBuffer = true;
      infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(pointerArg));
      return;
    }
    if (applyErrorTypeMetadata(pointerTargetType, infoOut)) {
      return;
    }
    bool pointerResultHasValue = false;
    LocalInfo::ValueKind pointerResultValueKind = LocalInfo::ValueKind::Unknown;
    std::string pointerResultErrorType;
    if (parseResultTypeName(pointerTargetType,
                            pointerResultHasValue,
                            pointerResultValueKind,
                            pointerResultErrorType)) {
      infoOut.isResult = true;
      infoOut.resultHasValue = pointerResultHasValue;
      std::string resultValueType;
      infoOut.resultValueCollectionKind = LocalInfo::Kind::Value;
      infoOut.resultValueMapKeyKind = LocalInfo::ValueKind::Unknown;
      infoOut.resultValueStructType.clear();
      infoOut.resultValueIsFileHandle =
          pointerResultHasValue && extractResultValueTypeText(pointerTargetType, resultValueType) &&
          isFileHandleTypeText(resultValueType);
      if (pointerResultHasValue && !resultValueType.empty()) {
        resolveSupportedResultCollectionType(
            resultValueType,
            infoOut.resultValueCollectionKind,
            infoOut.resultValueKind,
            &infoOut.resultValueMapKeyKind);
        if (infoOut.resultValueCollectionKind == LocalInfo::Kind::Value) {
          LocalInfo resultValueInfo;
          if (applyErrorTypeMetadata(resultValueType, resultValueInfo) &&
              !resultValueInfo.structTypeName.empty()) {
            infoOut.resultValueStructType = resultValueInfo.structTypeName;
            infoOut.resultValueKind = LocalInfo::ValueKind::Unknown;
          }
        }
      }
      if (infoOut.resultValueIsFileHandle) {
        infoOut.resultValueKind = LocalInfo::ValueKind::Int64;
      } else if (infoOut.resultValueCollectionKind == LocalInfo::Kind::Value) {
        if (infoOut.resultValueStructType.empty()) {
          infoOut.resultValueKind = pointerResultValueKind;
        }
      }
      infoOut.resultErrorType = pointerResultErrorType;
      infoOut.valueKind = pointerResultHasValue ? LocalInfo::ValueKind::Int64 : LocalInfo::ValueKind::Int32;
      return;
    }
    const LocalInfo::ValueKind pointerValueKind = valueKindFromTypeName(pointerTargetType);
    if (pointerValueKind != LocalInfo::ValueKind::Unknown) {
      infoOut.valueKind = pointerValueKind;
    }
    return;
  }
  if (base == "Reference") {
    std::string refBase;
    std::string refArg;
    infoOut.argsPackElementKind = LocalInfo::Kind::Reference;
    std::string refTargetType = trimTemplateTypeText(arg);
    if (extractTopLevelUninitializedTypeText(refTargetType, refTargetType)) {
      infoOut.targetsUninitializedStorage = true;
    }
    std::string normalizedRefTargetType = trimTemplateTypeText(refTargetType);
    if (!normalizedRefTargetType.empty() &&
        normalizedRefTargetType.front() != '/') {
      normalizedRefTargetType.insert(normalizedRefTargetType.begin(), '/');
    }
    if (soa_paths::isExperimentalColumnarVectorSpecializedTypePath(normalizedRefTargetType)) {
      infoOut.argsPackElementKind = LocalInfo::Kind::Reference;
      infoOut.referenceToVector = true;
      infoOut.isSoaVector = true;
      infoOut.structTypeName = normalizedRefTargetType;
      return;
    }
    bool refResultHasValue = false;
    LocalInfo::ValueKind refResultValueKind = LocalInfo::ValueKind::Unknown;
    std::string refResultErrorType;
    if (parseResultTypeName(refTargetType, refResultHasValue, refResultValueKind, refResultErrorType)) {
      infoOut.isResult = true;
      infoOut.resultHasValue = refResultHasValue;
      std::string resultValueType;
      infoOut.resultValueCollectionKind = LocalInfo::Kind::Value;
      infoOut.resultValueMapKeyKind = LocalInfo::ValueKind::Unknown;
      infoOut.resultValueStructType.clear();
      infoOut.resultValueIsFileHandle =
          refResultHasValue && extractResultValueTypeText(refTargetType, resultValueType) &&
          isFileHandleTypeText(resultValueType);
      if (refResultHasValue && !resultValueType.empty()) {
        resolveSupportedResultCollectionType(
            resultValueType,
            infoOut.resultValueCollectionKind,
            infoOut.resultValueKind,
            &infoOut.resultValueMapKeyKind);
        if (infoOut.resultValueCollectionKind == LocalInfo::Kind::Value) {
          LocalInfo resultValueInfo;
          if (applyErrorTypeMetadata(resultValueType, resultValueInfo) &&
              !resultValueInfo.structTypeName.empty()) {
            infoOut.resultValueStructType = resultValueInfo.structTypeName;
            infoOut.resultValueKind = LocalInfo::ValueKind::Unknown;
          }
        }
      }
      if (infoOut.resultValueIsFileHandle) {
        infoOut.resultValueKind = LocalInfo::ValueKind::Int64;
      } else if (infoOut.resultValueCollectionKind == LocalInfo::Kind::Value) {
        if (infoOut.resultValueStructType.empty()) {
          infoOut.resultValueKind = refResultValueKind;
        }
      }
      infoOut.resultErrorType = refResultErrorType;
      infoOut.valueKind = refResultHasValue ? LocalInfo::ValueKind::Int64 : LocalInfo::ValueKind::Int32;
      return;
    }
    if (!splitTemplateTypeName(refTargetType, refBase, refArg)) {
      applyErrorTypeMetadata(refTargetType, infoOut);
      const LocalInfo::ValueKind refValueKind = valueKindFromTypeName(refTargetType);
      if (refValueKind != LocalInfo::ValueKind::Unknown) {
        infoOut.valueKind = refValueKind;
      }
      return;
    }
    refBase = normalizeCollectionBindingTypeName(refBase);
    if (refBase == "array") {
      infoOut.argsPackElementKind = LocalInfo::Kind::Reference;
      infoOut.referenceToArray = true;
      infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(refArg));
      return;
    }
    if (refBase == "vector") {
      infoOut.argsPackElementKind = LocalInfo::Kind::Reference;
      infoOut.referenceToVector = true;
      infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(refArg));
      return;
    }
    if (refBase == "soa") {
      infoOut.argsPackElementKind = LocalInfo::Kind::Reference;
      infoOut.referenceToVector = true;
      infoOut.isSoaVector = true;
      infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(refArg));
      resolveSpecializedExperimentalSoaVectorStructPath(refTargetType,
                                                       infoOut.structTypeName);
      return;
    }
    if (refBase == "map") {
      std::vector<std::string> args;
      if (!splitTemplateArgs(refArg, args) || args.size() != 2) {
        return;
      }
      infoOut.argsPackElementKind = LocalInfo::Kind::Reference;
      infoOut.keyValueKeyKind = valueKindFromTypeName(trimTemplateTypeText(args[0]));
      infoOut.keyValueValueKind = valueKindFromTypeName(trimTemplateTypeText(args[1]));
      infoOut.valueKind = infoOut.keyValueValueKind;
      resolveSpecializedKeyValueStorageStructPath(refBase + "<" + refArg + ">", infoOut.structTypeName);
      return;
    }
    if (refBase == "File") {
      infoOut.argsPackElementKind = LocalInfo::Kind::Reference;
      infoOut.isFileHandle = true;
      infoOut.valueKind = LocalInfo::ValueKind::Int64;
      return;
    }
    if (refBase == "Buffer") {
      infoOut.argsPackElementKind = LocalInfo::Kind::Reference;
      infoOut.referenceToBuffer = true;
      infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(refArg));
      return;
    }
    const LocalInfo::ValueKind refValueKind = valueKindFromTypeName(trimTemplateTypeText(arg));
    if (refValueKind != LocalInfo::ValueKind::Unknown) {
      infoOut.valueKind = refValueKind;
    }
    return;
  }
  if (base == "vector") {
    infoOut.argsPackElementKind = LocalInfo::Kind::Vector;
    infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(arg));
    return;
  }
  if (base == "soa") {
    infoOut.argsPackElementKind = LocalInfo::Kind::Vector;
    infoOut.isSoaVector = true;
    infoOut.valueKind = valueKindFromTypeName(trimTemplateTypeText(arg));
    resolveSpecializedExperimentalSoaVectorStructPath(typeText, infoOut.structTypeName);
    return;
  }
  if (base == "map") {
    std::vector<std::string> args;
    if (!splitTemplateArgs(arg, args) || args.size() != 2) {
      return;
    }
    infoOut.argsPackElementKind = LocalInfo::Kind::Value;
    infoOut.keyValueKeyKind = valueKindFromTypeName(trimTemplateTypeText(args[0]));
    infoOut.keyValueValueKind = valueKindFromTypeName(trimTemplateTypeText(args[1]));
    infoOut.valueKind = infoOut.keyValueValueKind;
  }
}

void applyArgsPackElementStructMetadata(const Expr &param,
                                        const std::string &elementTypeText,
                                        const ExprLocalInfoVisitorFn &applyStructArrayInfo,
                                        const ExprLocalInfoVisitorFn &applyStructValueInfo,
                                        LocalInfo &infoOut,
                                        const SemanticProgram *semanticProgram,
                                        TypeId elementTypeId) {
  if (elementTypeText.empty() || !infoOut.structTypeName.empty()) {
    return;
  }
  Expr syntheticBinding;
  syntheticBinding.setNamespacePrefix(param.namespacePrefix());

  Transform syntheticTransform;
  std::string base;
  std::string arg;
  bool unwrappedPointerLikeElementType = false;
  const std::string structElementTypeText = [&]() {
    std::string wrappedBase;
    std::string wrappedArg;
    if (!splitSemanticTypeRef(
            semanticProgram, elementTypeId, elementTypeText, wrappedBase, wrappedArg)) {
      return trimTemplateTypeText(elementTypeText);
    }
    wrappedBase = trimTemplateTypeText(wrappedBase);
    if (wrappedBase != "Reference" && wrappedBase != "Pointer") {
      return trimTemplateTypeText(elementTypeText);
    }
    unwrappedPointerLikeElementType = true;
    return unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(wrappedArg));
  }();
  if (splitSemanticTypeRef(semanticProgram,
                           unwrappedPointerLikeElementType ? InvalidTypeId : elementTypeId,
                           structElementTypeText,
                           base,
                           arg)) {
    syntheticTransform.name = trimTemplateTypeText(base);
    if (!arg.empty()) {
      std::vector<std::string> templateArgs;
      if (splitTemplateArgs(arg, templateArgs)) {
        syntheticTransform.templateArgs = std::move(templateArgs);
      } else {
        syntheticTransform.templateArgs.push_back(trimTemplateTypeText(arg));
      }
    }
  } else {
    syntheticTransform.name = trimTemplateTypeText(structElementTypeText);
  }
  syntheticBinding.mutableTransforms().push_back(std::move(syntheticTransform));

  LocalInfo elementInfo = infoOut;
  elementInfo.kind =
      (infoOut.argsPackElementKind == LocalInfo::Kind::Value ||
       unwrappedPointerLikeElementType)
          ? LocalInfo::Kind::Value
          : infoOut.argsPackElementKind;
  elementInfo.isArgsPack = false;
  applyStructArrayInfo(syntheticBinding, elementInfo);
  applyStructValueInfo(syntheticBinding, elementInfo);
  if (!elementInfo.structTypeName.empty()) {
    infoOut.structTypeName = elementInfo.structTypeName;
    infoOut.structFieldCount = elementInfo.structFieldCount;
    infoOut.structSlotCount = elementInfo.structSlotCount;
    return;
  }

  std::string specializedExperimentalMapStruct;
  if (resolveSpecializedKeyValueStorageStructPath(elementTypeText, specializedExperimentalMapStruct)) {
    infoOut.structTypeName = specializedExperimentalMapStruct;
    return;
  }

  std::string specializedExperimentalSoaVectorStruct;
  if (resolveSpecializedExperimentalSoaVectorStructPath(
          elementTypeText, specializedExperimentalSoaVectorStruct)) {
    infoOut.structTypeName = specializedExperimentalSoaVectorStruct;
  }
}

LocalInfo::ValueKind inferPointerMemoryIntrinsicValueKind(const Expr &expr,
                                                          const LocalMap &localsIn,
                                                          const ExprLocalsValueKindFn &inferExprKind) {
  std::string builtinName;
  if (expr.kind() != Expr::Kind::Call || !getBuiltinMemoryName(expr, builtinName)) {
    return LocalInfo::ValueKind::Unknown;
  }
  if (builtinName == "alloc" && expr.templateArgs().size() == 1) {
    return valueKindFromTypeName(unwrapTopLevelUninitializedTypeText(expr.templateArgs().front()));
  }
  if ((builtinName == "realloc" && expr.args().size() == 2) ||
      (builtinName == "at" && expr.args().size() == 3) ||
      (builtinName == "at_unsafe" && expr.args().size() == 2)) {
    if (expr.args().front().kind() == Expr::Kind::Name) {
      auto it = localsIn.find(expr.args().front().name());
      if (it != localsIn.end() &&
          (it->second.kind == LocalInfo::Kind::Pointer || it->second.kind == LocalInfo::Kind::Reference)) {
        return it->second.valueKind;
      }
    }
    return inferExprKind(expr.args().front(), localsIn);
  }
  return LocalInfo::ValueKind::Unknown;
}

std::string inferPointerMemoryIntrinsicStructType(const Expr &expr, const LocalMap &localsIn) {
  std::string builtinName;
  if (expr.kind() != Expr::Kind::Call || !getBuiltinMemoryName(expr, builtinName)) {
    return "";
  }
  const auto structTypeFromTargetLocal = [&](const LocalInfo &localInfo) -> std::string {
    if (localInfo.kind == LocalInfo::Kind::Pointer ||
        localInfo.kind == LocalInfo::Kind::Reference) {
      return localInfo.structTypeName;
    }
    if (!localInfo.isArgsPack) {
      return "";
    }
    return localInfo.structTypeName;
  };
  if (builtinName == "realloc" && expr.args().size() == 2 &&
      expr.args().front().kind() == Expr::Kind::Name) {
    auto it = localsIn.find(expr.args().front().name());
    if (it != localsIn.end()) {
      return structTypeFromTargetLocal(it->second);
    }
  }
  if ((builtinName == "at" && expr.args().size() == 3 &&
       expr.args().front().kind() == Expr::Kind::Name) ||
      (builtinName == "at_unsafe" && expr.args().size() == 2 &&
       expr.args().front().kind() == Expr::Kind::Name)) {
    auto it = localsIn.find(expr.args().front().name());
    if (it != localsIn.end()) {
      return structTypeFromTargetLocal(it->second);
    }
  }
  return "";
}

LocalInfo::ValueKind inferSpecialCallValueKind(const Expr &expr) {
  if (!(expr.kind() == Expr::Kind::Call && expr.isMethodCall && !expr.args().empty() &&
        expr.args().front().kind() == Expr::Kind::Name && expr.args().front().name() == "Result")) {
    return LocalInfo::ValueKind::Unknown;
  }
  if (expr.name() == "ok") {
    return expr.args().size() > 1 ? LocalInfo::ValueKind::Int64 : LocalInfo::ValueKind::Int32;
  }
  if (expr.name() == "error") {
    return LocalInfo::ValueKind::Bool;
  }
  if (expr.name() == "why") {
    return LocalInfo::ValueKind::String;
  }
  return LocalInfo::ValueKind::Unknown;
}

bool inferPointerMemoryIntrinsicTargetsUninitializedStorage(const Expr &expr, const LocalMap &localsIn) {
  return inferPointerMemoryIntrinsicTargetsUninitializedStorageImpl(expr, localsIn);
}

bool isPointerMemoryIntrinsicCall(const Expr &expr) {
  return isPointerMemoryIntrinsicCallImpl(expr);
}

} // namespace primec::ir_lowerer
