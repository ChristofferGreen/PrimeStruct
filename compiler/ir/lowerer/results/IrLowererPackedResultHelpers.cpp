#include "results/IrLowererResultInternal.h"

#include "collections/IrLowererCollectionTypeNames.h"
#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "core/IrLowererSemanticTypeRef.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "collections/IrLowererKeyValueConstructorRewrite.h"

namespace primec::ir_lowerer {

namespace {

struct ResultOkPayloadSemanticInfo {
  bool found = false;
  LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
  LocalInfo::Kind collectionKind = LocalInfo::Kind::Value;
  LocalInfo::ValueKind collectionValueKind = LocalInfo::ValueKind::Unknown;
  LocalInfo::ValueKind collectionMapKeyKind = LocalInfo::ValueKind::Unknown;
  bool isFileHandle = false;
  std::string structType;
};

bool isSemanticFileHandleTypeText(const SemanticProgram *semanticProgram,
                                  TypeId typeId,
                                  const std::string &typeText) {
  std::string base;
  std::string arg;
  return splitSemanticTypeRef(semanticProgram, typeId, trimTemplateTypeText(typeText), base, arg) &&
         normalizeCollectionBindingTypeName(base) == "File";
}

std::string resolveSemanticProductPayloadTypeText(
    const SemanticProductTargetAdapter &semanticProductTargets,
    const std::string &text,
    SymbolId textId) {
  if (semanticProductTargets.semanticProgram != nullptr &&
      textId != InvalidSymbolId) {
    const std::string resolvedText = std::string(
        semanticProgramResolveCallTargetString(
            *semanticProductTargets.semanticProgram,
            textId));
    if (!resolvedText.empty()) {
      return trimTemplateTypeText(resolvedText);
    }
  }
  return trimTemplateTypeText(text);
}

const StdlibSurfaceMetadata *keyValueConstructorSurfaceMetadataLocal() {
  return keyValueConstructorSurfaceMetadata();
}

bool resolveSemanticProductResultOkPayloadInfo(
    const Expr &payloadExpr,
    const SemanticProductTargetAdapter *semanticProductTargets,
    ResultOkPayloadSemanticInfo &out) {
  out = ResultOkPayloadSemanticInfo{};
  if (semanticProductTargets == nullptr ||
      !semanticProductTargets->hasSemanticProduct ||
      payloadExpr.semanticNodeId == 0) {
    return false;
  }

  std::string bindingTypeText;
  TypeId bindingTypeId = InvalidTypeId;
  if (const auto *bindingFact = findSemanticProductBindingFact(
          *semanticProductTargets, payloadExpr);
      bindingFact != nullptr) {
    bindingTypeText = resolveSemanticProductPayloadTypeText(
        *semanticProductTargets,
        bindingFact->bindingTypeText,
        bindingFact->bindingTypeTextId);
    bindingTypeId = bindingFact->bindingTypeId;
  }
  if (bindingTypeText.empty()) {
    if (const auto *queryFact = findSemanticProductQueryFact(
            *semanticProductTargets, payloadExpr);
        queryFact != nullptr) {
      bindingTypeText = resolveSemanticProductPayloadTypeText(
          *semanticProductTargets,
          queryFact->bindingTypeText,
          queryFact->bindingTypeTextId);
      bindingTypeId = queryFact->bindingTypeId;
      if (bindingTypeText.empty()) {
        bindingTypeText = resolveSemanticProductPayloadTypeText(
            *semanticProductTargets,
            queryFact->queryTypeText,
            queryFact->queryTypeTextId);
        bindingTypeId = queryFact->queryTypeId;
      }
    }
  }
  if (bindingTypeText.empty()) {
    return false;
  }

  out.found = true;
  std::string payloadBase;
  std::string payloadArgs;
  if (splitSemanticTypeRef(semanticProductTargets->semanticProgram,
                           bindingTypeId,
                           bindingTypeText,
                           payloadBase,
                           payloadArgs)) {
    std::string normalizedBase = trimTemplateTypeText(payloadBase);
    if (!normalizedBase.empty() && normalizedBase.front() == '/') {
      normalizedBase.erase(normalizedBase.begin());
    }
    if (isExperimentalCollectionTypeName(normalizedBase, "map", "Map") &&
        resolveSpecializedKeyValueStorageStructPathForBindingType(
            bindingTypeText, out.structType)) {
      return true;
    }
  }
  if (resolveSupportedResultCollectionType(semanticProductTargets->semanticProgram,
                                           bindingTypeId,
                                           bindingTypeText,
                                           out.collectionKind,
                                           out.collectionValueKind,
                                           &out.collectionMapKeyKind)) {
    return true;
  }
  if (isSemanticFileHandleTypeText(
          semanticProductTargets->semanticProgram, bindingTypeId, bindingTypeText)) {
    out.valueKind = LocalInfo::ValueKind::Int64;
    out.isFileHandle = true;
    return true;
  }
  const auto *containerErrorMetadata =
      findStdlibSurfaceMetadata(StdlibSurfaceId::CollectionsContainerErrorHelpers);
  if (containerErrorMetadata != nullptr &&
      stdlibSurfaceMatchesSpelling(*containerErrorMetadata, bindingTypeText)) {
    out.structType = std::string(containerErrorMetadata->canonicalPath);
    return true;
  }
  if (bindingTypeText == "ImageError" ||
      bindingTypeText == "/std/image/ImageError") {
    out.structType = "/std/image/ImageError";
    return true;
  }
  if (bindingTypeText == "GfxError" ||
      bindingTypeText == "/std/gfx/GfxError" ||
      bindingTypeText == "/std/gfx/experimental/GfxError") {
    out.structType = bindingTypeText == "/std/gfx/experimental/GfxError"
                         ? "/std/gfx/experimental/GfxError"
                         : "/std/gfx/GfxError";
    return true;
  }
  out.valueKind = valueKindFromTypeName(bindingTypeText);
  if (out.valueKind != LocalInfo::ValueKind::Unknown) {
    return true;
  }

  out.structType = bindingTypeText;
  if (!out.structType.empty() && out.structType.front() != '/') {
    out.structType.insert(out.structType.begin(), '/');
  }
  return true;
}

bool rewritePackedResultKeyValueConstructorExpr(const Expr &callExpr,
                                           LocalInfo::ValueKind fallbackKeyKind,
                                           LocalInfo::ValueKind fallbackValueKind,
                                           const ResolveCallDefinitionFn &resolveDefinitionCall,
                                           Expr &rewrittenExpr) {
  if (callExpr.kind() != Expr::Kind::Call || callExpr.isMethodCall) {
    return false;
  }
  const Definition *callee = resolveDefinitionCall ? resolveDefinitionCall(callExpr) : nullptr;
  const StdlibSurfaceMetadata *metadata = keyValueConstructorSurfaceMetadataLocal();
  if (callee == nullptr ||
      metadata == nullptr ||
      !isResolvedCanonicalPublishedStdlibSurfaceConstructorPath(
          callee->fullPath,
          metadata->id)) {
    return false;
  }

  rewrittenExpr = callExpr;
  rewrittenExpr.setName(canonicalKeyValueConstructorPath());
  rewrittenExpr.mutableNamespacePrefix().clear();
  rewrittenExpr.isMethodCall = false;
  rewrittenExpr.markRewritten();
  if (!rewrittenExpr.templateArgs().empty()) {
    return rewrittenExpr.templateArgs().size() == 2;
  }

  if (fallbackKeyKind != LocalInfo::ValueKind::Unknown &&
      fallbackValueKind != LocalInfo::ValueKind::Unknown) {
    rewrittenExpr.mutableTemplateArgs() = {
        typeNameForValueKind(fallbackKeyKind),
        typeNameForValueKind(fallbackValueKind),
    };
    return true;
  }

  std::string collectionName;
  std::vector<std::string> collectionArgs;
  if (callee != nullptr &&
      inferDeclaredReturnCollection(*callee, collectionName, collectionArgs) &&
      collectionName == "map" && collectionArgs.size() == 2) {
    collectionArgs[0] = trimTemplateTypeText(collectionArgs[0]);
    collectionArgs[1] = trimTemplateTypeText(collectionArgs[1]);
    rewrittenExpr.mutableTemplateArgs() = std::move(collectionArgs);
    return true;
  }

  if (callee != nullptr && callee->parameters.size() >= 2) {
    const std::string keyTypeName = extractParameterTypeName(callee->parameters[0]);
    const std::string valueTypeName = extractParameterTypeName(callee->parameters[1]);
    if (!keyTypeName.empty() && !valueTypeName.empty()) {
      rewrittenExpr.mutableTemplateArgs() = {keyTypeName, valueTypeName};
      return true;
    }
  }

  if (callExpr.args().size() % 2 == 0) {
    auto inferLiteralKind = [&](const Expr &value) {
      if (value.kind() == Expr::Kind::Literal) {
        return valueKindFromTypeName(value.integerTypeName());
      }
      if (value.kind() == Expr::Kind::BoolLiteral) {
        return LocalInfo::ValueKind::Bool;
      }
      if (value.kind() == Expr::Kind::FloatLiteral) {
        return value.floatWidth == 64 ? LocalInfo::ValueKind::Float64 : LocalInfo::ValueKind::Float32;
      }
      if (value.kind() == Expr::Kind::StringLiteral) {
        return LocalInfo::ValueKind::String;
      }
      return LocalInfo::ValueKind::Unknown;
    };
    LocalInfo::ValueKind inferredKeyKind = LocalInfo::ValueKind::Unknown;
    LocalInfo::ValueKind inferredValueKind = LocalInfo::ValueKind::Unknown;
    bool validLiteralKeyValue = true;
    for (size_t index = 0; index < callExpr.args().size(); index += 2) {
      const LocalInfo::ValueKind currentKeyKind = inferLiteralKind(callExpr.args()[index]);
      const LocalInfo::ValueKind currentValueKind = inferLiteralKind(callExpr.args()[index + 1]);
      if (currentKeyKind == LocalInfo::ValueKind::Unknown ||
          currentValueKind == LocalInfo::ValueKind::Unknown) {
        validLiteralKeyValue = false;
        break;
      }
      if (inferredKeyKind == LocalInfo::ValueKind::Unknown) {
        inferredKeyKind = currentKeyKind;
      } else if (inferredKeyKind != currentKeyKind) {
        validLiteralKeyValue = false;
        break;
      }
      if (inferredValueKind == LocalInfo::ValueKind::Unknown) {
        inferredValueKind = currentValueKind;
      } else if (inferredValueKind != currentValueKind) {
        validLiteralKeyValue = false;
        break;
      }
    }
    if (validLiteralKeyValue &&
        inferredKeyKind != LocalInfo::ValueKind::Unknown &&
        inferredValueKind != LocalInfo::ValueKind::Unknown) {
      rewrittenExpr.mutableTemplateArgs() = {
          typeNameForValueKind(inferredKeyKind),
          typeNameForValueKind(inferredValueKind),
      };
      return true;
    }
  }

  return false;
}

} // namespace

bool isSupportedPackedResultValueKind(LocalInfo::ValueKind kind) {
  return kind == LocalInfo::ValueKind::Int32 || kind == LocalInfo::ValueKind::Bool ||
         kind == LocalInfo::ValueKind::Float32 || kind == LocalInfo::ValueKind::String;
}

bool isSupportedPackedResultCollectionKind(LocalInfo::Kind kind) {
  return kind == LocalInfo::Kind::Array || kind == LocalInfo::Kind::Vector ||
         kind == LocalInfo::Kind::Buffer;
}

namespace {

// A collection type `base<argList>` a Result can carry: its collection kind, element kind and, for a map, key kind.
bool resolveResultCollectionFromParts(std::string base,
                                      const std::string &argList,
                                      LocalInfo::Kind &collectionKindOut,
                                      LocalInfo::ValueKind &valueKindOut,
                                      LocalInfo::ValueKind *keyValueKeyKindOut) {
  base = normalizeCollectionBindingTypeName(base);
  std::vector<std::string> args;
  if (!splitTemplateArgs(argList, args)) {
    return false;
  }
  if (base == "array") {
    if (args.size() != 1) {
      return false;
    }
    collectionKindOut = LocalInfo::Kind::Array;
  } else if (base == "vector") {
    if (args.size() != 1) {
      return false;
    }
    collectionKindOut = LocalInfo::Kind::Vector;
  } else if (base == "map") {
    if (args.size() != 2) {
      return false;
    }
    collectionKindOut = LocalInfo::Kind::Value;
    const LocalInfo::ValueKind keyValueKeyKind = valueKindFromTypeName(trimTemplateTypeText(args.front()));
    if (keyValueKeyKind == LocalInfo::ValueKind::Unknown) {
      return false;
    }
    if (keyValueKeyKindOut != nullptr) {
      *keyValueKeyKindOut = keyValueKeyKind;
    }
  } else if (base == "Buffer") {
    if (args.size() != 1) {
      return false;
    }
    collectionKindOut = LocalInfo::Kind::Buffer;
  } else {
    return false;
  }
  valueKindOut = valueKindFromTypeName(
      trimTemplateTypeText(base == "map" ? args.back() : args.front()));
  return valueKindOut != LocalInfo::ValueKind::Unknown;
}

void resetResultCollectionOutputs(LocalInfo::Kind &collectionKindOut,
                                  LocalInfo::ValueKind &valueKindOut,
                                  LocalInfo::ValueKind *keyValueKeyKindOut) {
  collectionKindOut = LocalInfo::Kind::Value;
  valueKindOut = LocalInfo::ValueKind::Unknown;
  if (keyValueKeyKindOut != nullptr) {
    *keyValueKeyKindOut = LocalInfo::ValueKind::Unknown;
  }
}

} // namespace

bool resolveSupportedResultCollectionType(const std::string &typeText,
                                          LocalInfo::Kind &collectionKindOut,
                                          LocalInfo::ValueKind &valueKindOut,
                                          LocalInfo::ValueKind *keyValueKeyKindOut) {
  resetResultCollectionOutputs(collectionKindOut, valueKindOut, keyValueKeyKindOut);
  std::string base;
  std::string argList;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argList)) {
    return false;
  }
  return resolveResultCollectionFromParts(
      base, argList, collectionKindOut, valueKindOut, keyValueKeyKindOut);
}

bool resolveSupportedResultCollectionType(const SemanticProgram *semanticProgram,
                                          TypeId typeId,
                                          const std::string &typeText,
                                          LocalInfo::Kind &collectionKindOut,
                                          LocalInfo::ValueKind &valueKindOut,
                                          LocalInfo::ValueKind *keyValueKeyKindOut) {
  resetResultCollectionOutputs(collectionKindOut, valueKindOut, keyValueKeyKindOut);
  std::string base;
  std::string argList;
  if (!splitSemanticTypeRef(
          semanticProgram, typeId, trimTemplateTypeText(typeText), base, argList)) {
    return false;
  }
  return resolveResultCollectionFromParts(
      base, argList, collectionKindOut, valueKindOut, keyValueKeyKindOut);
}

bool resolvePackedResultStructPayloadInfo(
    const std::string &structType,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    PackedResultStructPayloadInfo &out) {
  out = PackedResultStructPayloadInfo{};
  if (structType.empty() || !resolveStructSlotLayout) {
    return false;
  }

  const std::string trimmedType = trimTemplateTypeText(structType);
  std::string baseType = trimmedType;
  std::string templateArgs;
  std::string parsedBaseType;
  if (splitTemplateTypeName(trimmedType, parsedBaseType, templateArgs)) {
    baseType = trimTemplateTypeText(parsedBaseType);
  } else {
    baseType = trimTemplateTypeText(baseType);
  }
  const std::string normalizedBase = normalizeCollectionBindingTypeName(baseType);
  if (normalizedBase == "File" || normalizedBase == "array" || normalizedBase == "vector" ||
      normalizedBase == "map" || normalizedBase == "Buffer") {
    return false;
  }

  StructSlotLayoutInfo layout;
  if (!resolveStructSlotLayout(structType, layout) || layout.totalSlots <= 0) {
    return false;
  }
  out.supported = true;
  out.slotCount = layout.totalSlots;

  if (layout.fields.size() != 1) {
    return true;
  }

  const StructSlotFieldInfo &field = layout.fields.front();
  if (field.slotCount != 1 || !field.structPath.empty() || !isSupportedPackedResultValueKind(field.valueKind)) {
    return true;
  }

  out.isPackedSingleSlot = true;
  out.packedKind = field.valueKind;
  out.fieldOffset = field.slotOffset;
  return true;
}

bool resolveSupportedResultStructPayloadInfo(
    const std::string &structType,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    bool &isPackedSingleSlotOut,
    LocalInfo::ValueKind &packedKindOut,
    int32_t &slotCountOut) {
  PackedResultStructPayloadInfo payloadInfo;
  if (!resolvePackedResultStructPayloadInfo(structType, resolveStructSlotLayout, payloadInfo)) {
    isPackedSingleSlotOut = false;
    packedKindOut = LocalInfo::ValueKind::Unknown;
    slotCountOut = 0;
    return false;
  }
  isPackedSingleSlotOut = payloadInfo.isPackedSingleSlot;
  packedKindOut = payloadInfo.packedKind;
  slotCountOut = payloadInfo.slotCount;
  return true;
}

bool isSupportedPackedResultValueInfo(
    const ResultExprInfo &info,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout) {
  if (isSupportedPackedResultCollectionKind(info.valueCollectionKind)) {
    return info.valueKind != LocalInfo::ValueKind::Unknown;
  }
  if (info.valueIsFileHandle && info.valueKind == LocalInfo::ValueKind::Int64) {
    return true;
  }
  if (!info.valueStructType.empty()) {
    bool isPackedSingleSlot = false;
    LocalInfo::ValueKind packedStructKind = LocalInfo::ValueKind::Unknown;
    int32_t slotCount = 0;
    return resolveSupportedResultStructPayloadInfo(
        info.valueStructType, resolveStructSlotLayout, isPackedSingleSlot, packedStructKind, slotCount);
  }
  return isSupportedPackedResultValueKind(info.valueKind);
}

bool resolveSupportedPackedResultStructValueKind(
    const std::string &structType,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    LocalInfo::ValueKind &out) {
  out = LocalInfo::ValueKind::Unknown;
  bool isPackedSingleSlot = false;
  int32_t slotCount = 0;
  if (!resolveSupportedResultStructPayloadInfo(
          structType, resolveStructSlotLayout, isPackedSingleSlot, out, slotCount)) {
    return false;
  }
  return isPackedSingleSlot;
}

std::string unsupportedPackedResultValueKindError(const std::string &builtinName) {
  return "IR backends only support " + builtinName + " with supported payload values";
}

ResultOkMethodCallEmitResult tryEmitResultOkCall(
    const Expr &expr,
    const LocalMap &localsIn,
    const std::function<LocalInfo::ValueKind(const Expr &, const LocalMap &)> &inferExprKind,
    const std::function<std::string(const Expr &, const LocalMap &)> &inferStructExprPath,
    const ResolveCallDefinitionFn &resolveDefinitionCall,
    const std::function<bool(const Expr &, const LocalMap &)> &isFileHandleExpr,
    const std::function<bool(const Expr &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    std::string &error,
    const SemanticProductTargetAdapter *semanticProductTargets) {
  const bool semanticResultOkTarget = semanticProductTargets != nullptr &&
                                      semanticProductTargets->hasSemanticProduct &&
                                      findSemanticProductMethodCallTarget(expr) == "/result/ok";
  if (expr.kind() != Expr::Kind::Call ||
      (expr.name() != "ok" && expr.name() != "/result/ok" && expr.name() != "/std/result/ok" &&
       !isSimpleCallName(expr, "Result.ok") && !semanticResultOkTarget)) {
    return ResultOkMethodCallEmitResult::NotHandled;
  }
  const bool hasResultReceiver = !expr.args().empty() &&
                                 expr.args().front().kind() == Expr::Kind::Name &&
                                 expr.args().front().name() == "Result";
  // `probe.ok()` on a value that is not `Result` calls the receiver's own method named `ok`.
  if (expr.isMethodCall && !hasResultReceiver && !semanticResultOkTarget) {
    return ResultOkMethodCallEmitResult::NotHandled;
  }
  const size_t payloadIndex = hasResultReceiver ? 1u : 0u;
  if (expr.args().size() == payloadIndex) {
    emitInstruction(IrOpcode::PushI32, 0);
    return ResultOkMethodCallEmitResult::Emitted;
  }
  if (expr.args().size() != payloadIndex + 1) {
    error = "Result.ok accepts at most one argument";
    return ResultOkMethodCallEmitResult::Error;
  }
  const Expr &payloadExpr = expr.args()[payloadIndex];
  ResultOkPayloadSemanticInfo semanticPayload;
  std::string builtinOperator;
  std::string builtinComparison;
  const bool isSyntaxOwnedOperatorPayload =
      getBuiltinOperatorName(payloadExpr, builtinOperator);
  const bool isSyntaxOwnedComparisonPayload =
      getBuiltinComparisonName(payloadExpr, builtinComparison);
  const bool requiresSemanticPayloadInfo =
      semanticProductTargets != nullptr && semanticProductTargets->hasSemanticProduct &&
      payloadExpr.semanticNodeId != 0 && payloadExpr.kind() == Expr::Kind::Call &&
      !payloadExpr.isMethodCall && !payloadExpr.isFieldAccess && !isSyntaxOwnedOperatorPayload &&
      !isSyntaxOwnedComparisonPayload;
  const bool hasSemanticPayloadInfo =
      resolveSemanticProductResultOkPayloadInfo(payloadExpr, semanticProductTargets, semanticPayload);
  if (requiresSemanticPayloadInfo && !hasSemanticPayloadInfo) {
    error = "missing semantic-product Result.ok payload metadata: " + payloadExpr.name();
    return ResultOkMethodCallEmitResult::Error;
  }
  Expr rewrittenDirectKeyValueExpr;
  if (!hasSemanticPayloadInfo &&
      rewritePackedResultKeyValueConstructorExpr(payloadExpr,
                                           LocalInfo::ValueKind::Unknown,
                                           LocalInfo::ValueKind::Unknown,
                                           resolveDefinitionCall,
                                           rewrittenDirectKeyValueExpr)) {
    if (!emitExpr(rewrittenDirectKeyValueExpr, localsIn)) {
      return ResultOkMethodCallEmitResult::Error;
    }
    return ResultOkMethodCallEmitResult::Emitted;
  }
  LocalInfo::ValueKind argKind = hasSemanticPayloadInfo
                                     ? semanticPayload.valueKind
                                     : inferExprKind(payloadExpr, localsIn);
  if (argKind == LocalInfo::ValueKind::Unknown) {
    if (isSyntaxOwnedComparisonPayload) {
      argKind = LocalInfo::ValueKind::Bool;
    }
  }
  if ((hasSemanticPayloadInfo && semanticPayload.isFileHandle) ||
      (isFileHandleExpr && argKind == LocalInfo::ValueKind::Int64 &&
       isFileHandleExpr(payloadExpr, localsIn))) {
    if (!emitExpr(payloadExpr, localsIn)) {
      return ResultOkMethodCallEmitResult::Error;
    }
    return ResultOkMethodCallEmitResult::Emitted;
  }
  LocalInfo::Kind collectionKind =
      hasSemanticPayloadInfo ? semanticPayload.collectionKind : LocalInfo::Kind::Value;
  LocalInfo::ValueKind collectionValueKind =
      hasSemanticPayloadInfo ? semanticPayload.collectionValueKind : LocalInfo::ValueKind::Unknown;
  LocalInfo::ValueKind collectionMapKeyKind =
      hasSemanticPayloadInfo ? semanticPayload.collectionMapKeyKind : LocalInfo::ValueKind::Unknown;
  const bool hasCompleteSemanticCollectionPayload =
      hasSemanticPayloadInfo &&
      collectionValueKind != LocalInfo::ValueKind::Unknown &&
      (isSupportedPackedResultCollectionKind(collectionKind) ||
       (collectionKind == LocalInfo::Kind::Value &&
        collectionMapKeyKind != LocalInfo::ValueKind::Unknown));
  bool hasCollectionPayload = hasCompleteSemanticCollectionPayload;
  if (!hasCollectionPayload) {
    collectionKind = LocalInfo::Kind::Value;
    collectionValueKind = LocalInfo::ValueKind::Unknown;
    collectionMapKeyKind = LocalInfo::ValueKind::Unknown;
    hasCollectionPayload =
        inferDirectResultValueCollectionInfo(payloadExpr,
                                             localsIn,
                                             resolveDefinitionCall,
                                             collectionKind,
                                             collectionValueKind,
                                             collectionMapKeyKind);
  }
  if (hasCollectionPayload &&
      (isSupportedPackedResultCollectionKind(collectionKind) ||
       collectionMapKeyKind != LocalInfo::ValueKind::Unknown)) {
    const Expr *collectionPayloadExpr = &payloadExpr;
    Expr rewrittenKeyValueExpr;
    if (collectionMapKeyKind != LocalInfo::ValueKind::Unknown &&
        rewritePackedResultKeyValueConstructorExpr(
            *collectionPayloadExpr,
            collectionMapKeyKind,
            collectionValueKind,
            resolveDefinitionCall,
            rewrittenKeyValueExpr)) {
      collectionPayloadExpr = &rewrittenKeyValueExpr;
    }
    if (!emitExpr(*collectionPayloadExpr, localsIn)) {
      return ResultOkMethodCallEmitResult::Error;
    }
    return ResultOkMethodCallEmitResult::Emitted;
  }

  std::string structType;
  if (hasSemanticPayloadInfo) {
    structType = semanticPayload.structType;
  } else if (!inferPackedResultStructType(
                 payloadExpr, localsIn, resolveDefinitionCall, inferStructExprPath, structType)) {
    structType.clear();
  }
  PackedResultStructPayloadInfo payloadInfo;
  if (!resolvePackedResultStructPayloadInfo(structType, resolveStructSlotLayout, payloadInfo)) {
    if (!isSupportedPackedResultValueKind(argKind)) {
      error = unsupportedPackedResultValueKindError("Result.ok");
      return ResultOkMethodCallEmitResult::Error;
    }
    if (!emitExpr(payloadExpr, localsIn)) {
      return ResultOkMethodCallEmitResult::Error;
    }
    return ResultOkMethodCallEmitResult::Emitted;
  }
  if (payloadInfo.isPackedSingleSlot && payloadExpr.kind() == Expr::Kind::Call &&
      !payloadExpr.isMethodCall && payloadExpr.args().size() == 1) {
    if (!emitExpr(payloadExpr.args().front(), localsIn)) {
      return ResultOkMethodCallEmitResult::Error;
    }
    return ResultOkMethodCallEmitResult::Emitted;
  }
  if (!emitExpr(payloadExpr, localsIn)) {
    return ResultOkMethodCallEmitResult::Error;
  }
  if (!payloadInfo.isPackedSingleSlot) {
    return ResultOkMethodCallEmitResult::Emitted;
  }
  if (!allocTempLocal) {
    error = "native backend missing temporary local for Result.ok";
    return ResultOkMethodCallEmitResult::Error;
  }
  const int32_t ptrLocal = allocTempLocal();
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
  const uint64_t fieldOffsetBytes = static_cast<uint64_t>(payloadInfo.fieldOffset) * IrSlotBytes;
  if (fieldOffsetBytes != 0) {
    emitInstruction(IrOpcode::PushI64, fieldOffsetBytes);
    emitInstruction(IrOpcode::AddI64, 0);
  }
  emitInstruction(IrOpcode::LoadIndirect, 0);
  return ResultOkMethodCallEmitResult::Emitted;
}

bool inferPackedResultStructType(
    const Expr &expr,
    const LocalMap &localsIn,
    const ResolveCallDefinitionFn &resolveDefinitionCall,
    const std::function<std::string(const Expr &, const LocalMap &)> &inferStructExprPath,
    std::string &structTypeOut) {
  structTypeOut.clear();
  if (inferStructExprPath) {
    structTypeOut = inferStructExprPath(expr, localsIn);
    if (!structTypeOut.empty()) {
      return true;
    }
  }
  return inferDirectResultValueStructType(expr, localsIn, resolveDefinitionCall, structTypeOut);
}

bool resolveResultWhyCallInfo(const Expr &expr,
                              const LocalMap &localsIn,
                              const ResolveResultExprInfoWithLocalsFn &resolveResultExprInfo,
                              ResultExprInfo &resultInfo,
                              std::string &error) {
  if (expr.args().size() != 2) {
    error = "Result.why requires exactly one argument";
    return false;
  }
  if (!resolveResultExprInfo || !resolveResultExprInfo(expr.args()[1], localsIn, resultInfo) ||
      !resultInfo.isResult) {
    error = "Result.why requires Result argument";
    return false;
  }
  return true;
}

bool resolveResultErrorCallInfo(const Expr &expr,
                                const LocalMap &localsIn,
                                const ResolveResultExprInfoWithLocalsFn &resolveResultExprInfo,
                                ResultExprInfo &resultInfo,
                                std::string &error) {
  if (expr.args().size() != 2) {
    error = "Result.error requires exactly one argument";
    return false;
  }
  if (!resolveResultExprInfo || !resolveResultExprInfo(expr.args()[1], localsIn, resultInfo) ||
      !resultInfo.isResult) {
    error = "Result.error requires Result argument";
    return false;
  }
  return true;
}

const Expr *resultErrorValueArgument(const Expr &expr, std::string &error) {
  const bool methodCall = expr.isMethodCall && !expr.args().empty() &&
                          expr.args().front().kind() == Expr::Kind::Name &&
                          expr.args().front().name() == "Result" && expr.name() == "error";
  const bool receiverArgCall = !expr.isMethodCall && !expr.args().empty() &&
                               expr.args().front().kind() == Expr::Kind::Name &&
                               expr.args().front().name() == "Result" && expr.name() == "error";
  const bool qualifiedCall =
      !expr.isMethodCall &&
      ((expr.name() == "error" &&
        (expr.namespacePrefix() == "Result" || expr.namespacePrefix() == "/result/Result" ||
         expr.namespacePrefix() == "/std/result/Result")) ||
       expr.name() == "Result.error" || expr.sourceName() == "Result.error");
  if (!methodCall && !receiverArgCall && !qualifiedCall) {
    return nullptr;
  }
  const size_t expectedArgs = (methodCall || receiverArgCall) ? 2u : 1u;
  if (expr.args().size() != expectedArgs) {
    error = "Result.error requires exactly one argument";
    return nullptr;
  }
  return &expr.args()[(methodCall || receiverArgCall) ? 1u : 0u];
}

ResultErrorMethodCallEmitResult tryEmitResultErrorCall(
    const Expr &expr,
    const LocalMap &localsIn,
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveResultExprInfoWithLocalsFn &resolveResultExprInfo,
    const ResolveCallDefinitionFn &resolveDefinitionCall,
    const std::function<bool(const Expr &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const SemanticProductTargetAdapter *semanticProductTargets,
    std::string &error) {
  std::string matchError;
  const Expr *valueArg = resultErrorValueArgument(expr, matchError);
  if (valueArg == nullptr && matchError.empty()) {
    return ResultErrorMethodCallEmitResult::NotHandled;
  }
  if (valueArg == nullptr) {
    error = std::move(matchError);
    return ResultErrorMethodCallEmitResult::Error;
  }

  ResultExprInfo resultInfo;
  if (!resolveResultExprInfo ||
      !resolveResultExprInfo(*valueArg, localsIn, resultInfo) ||
      !resultInfo.isResult) {
    error = "Result.error requires Result argument";
    return ResultErrorMethodCallEmitResult::Error;
  }

  auto hasImportedStdlibResultSum = [&]() {
    if (defMap.find("/std/result/Result") != defMap.end()) {
      return true;
    }
    for (const auto &entry : defMap) {
      if (entry.first.rfind("/std/result/Result__", 0) == 0) {
        return true;
      }
    }
    return false;
  };

  auto directCallReturnsImportedStdlibResultSum =
      [&](const Expr &valueExpr, bool &returnsResultOut) {
    returnsResultOut = false;
    // A definition returning the stdlib Result sum returns its sum storage, whatever the
    // payload types (the semantic query fact decides when present); the legacy `Result.ok`
    // method form stays packed.
    if (valueExpr.kind() != Expr::Kind::Call || valueExpr.isMethodCall || !resolveDefinitionCall ||
        !hasImportedStdlibResultSum()) {
      return true;
    }
    if (semanticProductTargets != nullptr &&
        semanticProductTargets->hasSemanticProduct &&
        valueExpr.semanticNodeId != 0) {
      const SemanticProgramQueryFact *queryFact =
          findSemanticProductQueryFact(*semanticProductTargets, valueExpr);
      if (queryFact == nullptr) {
        error = "missing semantic-product Result.error source query fact: " + valueExpr.name();
        return false;
      }
      if (!queryFact->hasResultType || queryFact->resultTypeHasValue != resultInfo.hasValue ||
          resolveSemanticQueryResultErrorTypeText(semanticProductTargets, *queryFact) !=
              trimTemplateTypeText(resultInfo.errorType)) {
        error = "stale semantic-product Result.error source query metadata: " + valueExpr.name();
        return false;
      }
      returnsResultOut = true;
      return true;
    }
    const Definition *calleeDef = resolveDefinitionCall(valueExpr);
    if (calleeDef == nullptr) {
      return true;
    }
    for (const auto &transform : calleeDef->transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      std::string base;
      std::string argList;
      if (!splitTemplateTypeName(trimTemplateTypeText(transform.templateArgs.front()), base, argList)) {
        continue;
      }
      if (normalizeCollectionBindingTypeName(base) == "Result") {
        returnsResultOut = true;
        return true;
      }
    }
    return true;
  };

  auto tryEmitStdlibResultSumValue = [&](bool &emittedOut) -> bool {
    emittedOut = false;
    const Expr &valueExpr = *valueArg;
    if (valueExpr.kind() == Expr::Kind::Name) {
      auto localIt = localsIn.find(valueExpr.name());
      if (localIt != localsIn.end()) {
        const std::string &structType = localIt->second.structTypeName;
        if (structType == "/std/result/Result" ||
            structType.rfind("/std/result/Result__", 0) == 0) {
          emittedOut = true;
          return emitExpr(valueExpr, localsIn);
        }
      }
    }
    if (valueExpr.kind() == Expr::Kind::Call && isSimpleCallName(valueExpr, "dereference") &&
        valueExpr.args().size() == 1 && valueExpr.args().front().kind() == Expr::Kind::Name &&
        hasImportedStdlibResultSum()) {
      auto localIt = localsIn.find(valueExpr.args().front().name());
      if (localIt != localsIn.end() &&
          (localIt->second.kind == LocalInfo::Kind::Reference ||
           localIt->second.kind == LocalInfo::Kind::Pointer) &&
          localIt->second.isResult &&
          resultErrorTypesMatch(localIt->second.resultErrorType,
                                resultInfo.errorType)) {
        emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(localIt->second.index));
        emittedOut = true;
        return true;
      }
    }
    bool directCallReturnsStdlibResult = false;
    if (!directCallReturnsImportedStdlibResultSum(
            valueExpr, directCallReturnsStdlibResult)) {
      return false;
    }
    if (directCallReturnsStdlibResult) {
      emittedOut = true;
      return emitExpr(valueExpr, localsIn);
    }
    return true;
  };

  bool emittedStdlibResultSum = false;
  if (!tryEmitStdlibResultSumValue(emittedStdlibResultSum)) {
    return ResultErrorMethodCallEmitResult::Error;
  }
  if (emittedStdlibResultSum) {
    if (!emitExpr) {
      return ResultErrorMethodCallEmitResult::Error;
    }
    const int32_t resultLocal = allocTempLocal();
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
    emitInstruction(IrOpcode::PushI64, IrSlotBytes);
    emitInstruction(IrOpcode::AddI64, 0);
    emitInstruction(IrOpcode::LoadIndirect, 0);
    emitInstruction(IrOpcode::PushI32, 1);
    emitInstruction(IrOpcode::CmpEqI32, 0);
    return ResultErrorMethodCallEmitResult::Emitted;
  }

  int32_t errorLocal = 0;
  if (!emitResultWhyLocalsFromValueExpr(
          *valueArg,
          localsIn,
          resultInfo,
          emitExpr,
          allocTempLocal,
          emitInstruction,
          errorLocal)) {
    return ResultErrorMethodCallEmitResult::Error;
  }

  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal));
  emitInstruction(IrOpcode::PushI64, 0);
  emitInstruction(IrOpcode::CmpEqI64, 0);
  emitInstruction(IrOpcode::PushI64, 0);
  emitInstruction(IrOpcode::CmpEqI64, 0);
  return ResultErrorMethodCallEmitResult::Emitted;
}


} // namespace primec::ir_lowerer
