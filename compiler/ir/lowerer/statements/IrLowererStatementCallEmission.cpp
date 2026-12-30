#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirBindingTypes.h"
#include "statements/IrLowererComputeLowerContext.h"
#include "statements/IrLowererStatementCallHelpers.h"

#include "collections/IrLowererCollectionTypeNames.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererSimdHelpers.h"
#include "access/IrLowererIndexKindHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

#include <optional>
#include <string_view>
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer {

namespace {

bool isCollectionVectorRecordTypePath(std::string_view path) {
  const std::string vectorTypePath = vectorBackingTypePath();
  return path == vectorTypePath || path.rfind(vectorTypePath + "__", 0) == 0;
}

std::string resolveVectorSurfaceImplementationPath(std::string_view memberName) {
  const std::string root = collectionMemberRoot("vector");
  if (memberName == "push")
    return root + collection_helpers::kVectorPush;
  if (memberName == "pop")
    return root + collection_helpers::kVectorPop;
  if (memberName == "reserve")
    return root + collection_helpers::kVectorReserve;
  if (memberName == "clear")
    return root + collection_helpers::kVectorClear;
  if (memberName == "remove_at")
    return root + collection_helpers::kVectorRemoveAt;
  if (memberName == "remove_swap")
    return root + collection_helpers::kVectorRemoveSwap;
  return {};
}

std::string resolveStatementCallPathWithoutFallbackProbes(const HirExprView &expr) {
  if (!expr.name().empty() && expr.name().front() == '/') {
    return expr.name();
  }
  if (!expr.namespacePrefix().empty()) {
    std::string scoped = expr.namespacePrefix();
    if (!scoped.empty() && scoped.front() != '/') {
      scoped.insert(scoped.begin(), '/');
    }
    return scoped + "/" + expr.name();
  }
  return expr.name();
}

bool isFreeMemoryIntrinsicCall(const HirExprView &expr) {
  std::string builtinName;
  return expr.kind() == HirExprKind::Call && getBuiltinMemoryName(expr, builtinName) &&
         builtinName == "free";
}

std::string resolveStatementCallSemanticTypeText(SymbolId typeTextId, const std::string &typeText) {
  if (hasHirPublishedFacts() && typeTextId != InvalidSymbolId) {
    const std::string resolvedTypeText = std::string(hirString(typeTextId));
    if (!resolvedTypeText.empty()) {
      return trimTemplateTypeText(resolvedTypeText);
    }
  }
  return trimTemplateTypeText(typeText);
}

static bool isStatementSoaVectorTypeText(const std::string &typeText) {
  std::string base;
  std::string argText;
  const std::string normalizedTypeText =
      unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(typeText));
  if (splitTemplateTypeName(normalizedTypeText, base, argText)) {
    const std::string normalizedBase =
        normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
    if (normalizedBase == "Reference" || normalizedBase == "/Reference" ||
        normalizedBase == "Pointer" || normalizedBase == "/Pointer") {
      return isStatementSoaVectorTypeText(argText);
    }
    return normalizedBase == "soa";
  }
  return normalizeCollectionBindingTypeName(normalizedTypeText) == "soa";
}

static bool resolveStatementSoaVectorReceiverFromSemanticFacts(const HirExprView &receiverExpr,
                                                               bool &hasSemanticSoaVectorFactOut) {
  hasSemanticSoaVectorFactOut = false;
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts()) {
    return false;
  }

  auto tryResolveSemanticTypeText = [&](SymbolId typeTextId, const std::string &typeText) {
    const std::string resolvedTypeText = resolveStatementCallSemanticTypeText(typeTextId, typeText);
    return !resolvedTypeText.empty() && isStatementSoaVectorTypeText(resolvedTypeText);
  };

  if (receiverExpr.semanticNodeId != 0) {
    if (const auto *collectionFact = findHirCollectionSpecialization(receiverExpr);
        collectionFact != nullptr) {
      hasSemanticSoaVectorFactOut = true;
      const std::string collectionFamily = resolveStatementCallSemanticTypeText(
          collectionFact->collectionFamilyId, collectionFact->collectionFamily);
      return normalizeCollectionBindingTypeName(collectionFamily) == "soa";
    }

    if (const auto *queryFact = findHirQueryFact(receiverExpr); queryFact != nullptr) {
      hasSemanticSoaVectorFactOut = true;
      return tryResolveSemanticTypeText(queryFact->bindingTypeTextId, queryFact->bindingTypeText) ||
             tryResolveSemanticTypeText(queryFact->queryTypeTextId, queryFact->queryTypeText) ||
             tryResolveSemanticTypeText(queryFact->receiverBindingTypeTextId,
                                        queryFact->receiverBindingTypeText);
    }

    if (std::string factTypeText; findHirBindingFactTypeText(receiverExpr, factTypeText)) {
      hasSemanticSoaVectorFactOut = true;
      return tryResolveSemanticTypeText(InvalidSymbolId, factTypeText);
    }

    if (std::string factTypeText; findHirLocalAutoTypeText(receiverExpr, factTypeText)) {
      hasSemanticSoaVectorFactOut = true;
      return tryResolveSemanticTypeText(InvalidSymbolId, factTypeText);
    }
  }

  if (receiverExpr.kind() == HirExprKind::Call && receiverExpr.args().size() == 1 &&
      (isSimpleCallName(receiverExpr, "location") ||
       isSimpleCallName(receiverExpr, "dereference"))) {
    return resolveStatementSoaVectorReceiverFromSemanticFacts(receiverExpr.args().front(),
                                                              hasSemanticSoaVectorFactOut);
  }

  return false;
}

static bool isSoaVectorTargetExpr(const HirExprView &expr, const LocalMap &localsIn) {
  bool hasSemanticSoaVectorFact = false;
  if (resolveStatementSoaVectorReceiverFromSemanticFacts(expr, hasSemanticSoaVectorFact)) {
    return true;
  }
  if (hasSemanticSoaVectorFact) {
    return false;
  }
  if (expr.kind() == HirExprKind::Name) {
    auto it = localsIn.find(expr.name());
    return it != localsIn.end() && it->second.isSoaVector;
  }
  if (expr.kind() == HirExprKind::Call) {
    std::string collection;
    return getBuiltinCollectionName(expr, collection) && collection == "soa";
  }
  return false;
}

static std::optional<LocalInfo::ValueKind>
resolveBufferElementKindFromTypeText(const std::string &typeText, bool allowWrappedBuffer) {
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argText)) {
    return std::nullopt;
  }

  const std::string normalizedBase = trimTemplateTypeText(base);
  if (normalizedBase == "Reference" || normalizedBase == "/Reference" ||
      normalizedBase == "Pointer" || normalizedBase == "/Pointer") {
    if (!allowWrappedBuffer) {
      return std::nullopt;
    }
    std::vector<std::string> args;
    if (!splitTemplateArgs(argText, args) || args.size() != 1) {
      return std::nullopt;
    }
    return resolveBufferElementKindFromTypeText(args.front(), true);
  }

  const bool isBufferBase = normalizedBase == "Buffer" || normalizedBase == "/Buffer" ||
                            normalizedBase == "std/gfx/Buffer" ||
                            normalizedBase == "/std/gfx/Buffer" ||
                            normalizedBase == "std/gfx/experimental/Buffer" ||
                            normalizedBase == "/std/gfx/experimental/Buffer";
  if (!isBufferBase) {
    return std::nullopt;
  }

  std::vector<std::string> args;
  if (!splitTemplateArgs(argText, args) || args.size() != 1) {
    return std::nullopt;
  }
  const LocalInfo::ValueKind elementKind =
      valueKindFromTypeName(trimTemplateTypeText(args.front()));
  if (elementKind == LocalInfo::ValueKind::Unknown) {
    return std::nullopt;
  }
  return elementKind;
}

static std::optional<LocalInfo::ValueKind> resolveBufferTargetElementKindFromSemanticFacts(
    const HirExprView &bufferExpr, bool allowWrappedBuffer, bool &hasSemanticBufferFactOut) {
  hasSemanticBufferFactOut = false;
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts()) {
    return std::nullopt;
  }

  auto tryResolveSemanticTypeText =
      [&](SymbolId typeTextId, const std::string &typeText) -> std::optional<LocalInfo::ValueKind> {
    const std::string resolvedTypeText = resolveStatementCallSemanticTypeText(typeTextId, typeText);
    if (resolvedTypeText.empty()) {
      return std::nullopt;
    }
    return resolveBufferElementKindFromTypeText(resolvedTypeText, allowWrappedBuffer);
  };

  if (bufferExpr.semanticNodeId != 0) {
    if (const auto *queryFact = findHirQueryFact(bufferExpr); queryFact != nullptr) {
      hasSemanticBufferFactOut = true;
      if (auto resolvedKind =
              tryResolveSemanticTypeText(queryFact->bindingTypeTextId, queryFact->bindingTypeText);
          resolvedKind.has_value()) {
        return resolvedKind;
      }
      if (auto resolvedKind =
              tryResolveSemanticTypeText(queryFact->queryTypeTextId, queryFact->queryTypeText);
          resolvedKind.has_value()) {
        return resolvedKind;
      }
      return std::nullopt;
    }

    if (std::string factTypeText; findHirBindingFactTypeText(bufferExpr, factTypeText)) {
      hasSemanticBufferFactOut = true;
      return tryResolveSemanticTypeText(InvalidSymbolId, factTypeText);
    }

    if (std::string factTypeText; findHirLocalAutoTypeText(bufferExpr, factTypeText)) {
      hasSemanticBufferFactOut = true;
      return tryResolveSemanticTypeText(InvalidSymbolId, factTypeText);
    }
  }

  if (bufferExpr.kind() == HirExprKind::Call && bufferExpr.args().size() == 1 &&
      isSimpleCallName(bufferExpr, "dereference")) {
    return resolveBufferTargetElementKindFromSemanticFacts(
        bufferExpr.args().front(), true, hasSemanticBufferFactOut);
  }

  return std::nullopt;
}

static std::optional<LocalInfo::ValueKind>
resolveBufferTargetElementKind(const HirExprView &bufferExpr, const LocalMap &localsIn) {
  bool hasSemanticBufferFact = false;
  if (const auto semanticKind =
          resolveBufferTargetElementKindFromSemanticFacts(bufferExpr, false, hasSemanticBufferFact);
      semanticKind.has_value() || hasSemanticBufferFact) {
    return semanticKind;
  }

  if (bufferExpr.kind() == HirExprKind::Name) {
    auto it = localsIn.find(bufferExpr.name());
    if (it != localsIn.end() && it->second.kind == LocalInfo::Kind::Buffer) {
      return it->second.valueKind;
    }
  }

  if (bufferExpr.kind() == HirExprKind::Call && isSimpleCallName(bufferExpr, "buffer") &&
      bufferExpr.templateArgs().size() == 1) {
    return valueKindFromTypeName(bufferExpr.templateArgs().front());
  }

  if (bufferExpr.kind() == HirExprKind::Call && isSimpleCallName(bufferExpr, "dereference") &&
      bufferExpr.args().size() == 1) {
    const HirExprView targetExpr = bufferExpr.args().front();
    if (targetExpr.kind() == HirExprKind::Name) {
      auto it = localsIn.find(targetExpr.name());
      if (it != localsIn.end() &&
          ((it->second.kind == LocalInfo::Kind::Reference && it->second.referenceToBuffer) ||
           (it->second.kind == LocalInfo::Kind::Pointer && it->second.pointerToBuffer))) {
        return it->second.valueKind;
      }
    }

    std::string derefAccessName;
    if (targetExpr.kind() == HirExprKind::Call &&
        getBuiltinArrayAccessName(targetExpr, derefAccessName) && targetExpr.args().size() == 2 &&
        targetExpr.args().front().kind() == HirExprKind::Name) {
      auto it = localsIn.find(targetExpr.args().front().name());
      if (it != localsIn.end() && it->second.isArgsPack &&
          ((it->second.argsPackElementKind == LocalInfo::Kind::Reference &&
            it->second.referenceToBuffer) ||
           (it->second.argsPackElementKind == LocalInfo::Kind::Pointer &&
            it->second.pointerToBuffer))) {
        return it->second.valueKind;
      }
    }
  }

  std::string accessName;
  if (bufferExpr.kind() == HirExprKind::Call && getBuiltinArrayAccessName(bufferExpr, accessName) &&
      bufferExpr.args().size() == 2 && bufferExpr.args().front().kind() == HirExprKind::Name) {
    auto it = localsIn.find(bufferExpr.args().front().name());
    if (it != localsIn.end() && it->second.isArgsPack &&
        it->second.argsPackElementKind == LocalInfo::Kind::Buffer) {
      return it->second.valueKind;
    }
  }

  return std::nullopt;
}

static std::optional<LocalInfo::ValueKind>
resolveStatementValueKindFromSemanticFacts(const HirExprView &expr, bool &hasSemanticValueFactOut) {
  hasSemanticValueFactOut = false;
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || expr.semanticNodeId == 0) {
    return std::nullopt;
  }

  auto tryResolveSemanticTypeText =
      [&](SymbolId typeTextId, const std::string &typeText) -> std::optional<LocalInfo::ValueKind> {
    const std::string resolvedTypeText = resolveStatementCallSemanticTypeText(typeTextId, typeText);
    if (resolvedTypeText.empty()) {
      return std::nullopt;
    }
    const LocalInfo::ValueKind valueKind = valueKindFromTypeName(resolvedTypeText);
    if (valueKind == LocalInfo::ValueKind::Unknown) {
      return std::nullopt;
    }
    return valueKind;
  };

  if (std::string factTypeText; findHirBindingFactTypeText(expr, factTypeText)) {
    hasSemanticValueFactOut = true;
    return tryResolveSemanticTypeText(InvalidSymbolId, factTypeText);
  }

  if (std::string factTypeText; findHirLocalAutoTypeText(expr, factTypeText)) {
    hasSemanticValueFactOut = true;
    return tryResolveSemanticTypeText(InvalidSymbolId, factTypeText);
  }

  if (const auto *queryFact = findHirQueryFact(expr); queryFact != nullptr) {
    hasSemanticValueFactOut = true;
    if (auto valueKind =
            tryResolveSemanticTypeText(queryFact->bindingTypeTextId, queryFact->bindingTypeText);
        valueKind.has_value()) {
      return valueKind;
    }
    return tryResolveSemanticTypeText(queryFact->queryTypeTextId, queryFact->queryTypeText);
  }

  return std::nullopt;
}

} // namespace

BufferStoreStatementEmitResult tryEmitBufferStoreStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    std::string &error) {
  if (stmt.kind() != HirExprKind::Call || !isSimpleCallName(stmt, "buffer_store")) {
    return BufferStoreStatementEmitResult::NotMatched;
  }
  if (stmt.args().size() != 3) {
    error = "buffer_store requires buffer, index, and value";
    return BufferStoreStatementEmitResult::Error;
  }

  LocalInfo::ValueKind elemKind = LocalInfo::ValueKind::Unknown;
  if (const auto resolvedKind = resolveBufferTargetElementKind(stmt.args()[0], localsIn);
      resolvedKind.has_value()) {
    elemKind = *resolvedKind;
  }
  if (elemKind == LocalInfo::ValueKind::Unknown || elemKind == LocalInfo::ValueKind::String) {
    error = "buffer_store requires numeric/bool buffer";
    return BufferStoreStatementEmitResult::Error;
  }

  LocalInfo::ValueKind indexKind = LocalInfo::ValueKind::Unknown;
  if (!resolveValidatedAccessIndexKind(
          stmt.args()[1], localsIn, "buffer_store", inferExprKind, indexKind, error)) {
    error = "buffer_store requires integer index";
    return BufferStoreStatementEmitResult::Error;
  }

  const int32_t ptrLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[0], localsIn)) {
    return BufferStoreStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  const int32_t indexLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[1], localsIn)) {
    return BufferStoreStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
  const int32_t valueLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[2], localsIn)) {
    return BufferStoreStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(valueLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  IrLowererFunctionEmitter(instructions).emit(pushOneForIndex(indexKind), 1);
  IrLowererFunctionEmitter(instructions).emit(addForIndex(indexKind), 0);
  IrLowererFunctionEmitter(instructions).emit(pushOneForIndex(indexKind), IrSlotBytesI32);
  IrLowererFunctionEmitter(instructions).emit(mulForIndex(indexKind), 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valueLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  return BufferStoreStatementEmitResult::Emitted;
}

static bool parseComputeWorkgroupSize(const HirDefinitionView &def,
                                      uint32_t &wxOut,
                                      uint32_t &wyOut,
                                      uint32_t &wzOut) {
  wxOut = 1;
  wyOut = 1;
  wzOut = 1;
  for (const auto &transform : def.transforms) {
    if (transform.name != "workgroup_size" || transform.arguments.size() != 3) {
      continue;
    }
    auto parseDim = [](const std::string &text, uint32_t &out) -> bool {
      if (text.empty()) {
        return false;
      }
      char *end = nullptr;
      const unsigned long val = std::strtoul(text.c_str(), &end, 10);
      if (end == text.c_str() || val == 0 || val > 1024ul) {
        return false;
      }
      out = static_cast<uint32_t>(val);
      return true;
    };
    uint32_t wx = 1;
    uint32_t wy = 1;
    uint32_t wz = 1;
    if (parseDim(transform.arguments[0], wx) && parseDim(transform.arguments[1], wy) &&
        parseDim(transform.arguments[2], wz)) {
      wxOut = wx;
      wyOut = wy;
      wzOut = wz;
      return true;
    }
  }
  return false;
}

static bool isSupportedComputeScalarType(IrValueType type) {
  return type == IrValueType::I32 || type == IrValueType::F32 || type == IrValueType::Bool;
}

static IrValueType irValueTypeFromLocalValueKind(LocalInfo::ValueKind kind) {
  switch (kind) {
  case LocalInfo::ValueKind::Int32:
    return IrValueType::I32;
  case LocalInfo::ValueKind::Int64:
    return IrValueType::I64;
  case LocalInfo::ValueKind::UInt64:
    return IrValueType::U64;
  case LocalInfo::ValueKind::UInt8:
    return IrValueType::U8;
  case LocalInfo::ValueKind::Float32:
    return IrValueType::F32;
  case LocalInfo::ValueKind::Float64:
    return IrValueType::F64;
  case LocalInfo::ValueKind::Bool:
    return IrValueType::Bool;
  default:
    return IrValueType::Void;
  }
}

static bool extractComputeKernelParams(const HirDefinitionView &def,
                                       std::vector<IrComputeParamInfo> &paramsOut) {
  paramsOut.clear();
  for (const auto &param : def.parameters) {
    if (isArgsPackBinding(param)) {
      return false;
    }
    std::string typeName;
    std::string templateArg;
    for (const auto &transform : param.transforms()) {
      if (transform.name == "mut" || transform.name == "public" || transform.name == "private" ||
          transform.name == "copy" || transform.name == "restrict") {
        continue;
      }
      if (typeName.empty()) {
        typeName = transform.name;
        if (!transform.templateArgs.empty()) {
          templateArg = transform.templateArgs.front();
        }
      }
    }
    if (typeName.empty()) {
      return false;
    }
    std::string normalizedType = typeName;
    if (normalizedType.rfind("/std/gfx/experimental/", 0) == 0) {
      normalizedType = normalizedType.substr(22);
    } else if (normalizedType.rfind("/std/gfx/", 0) == 0) {
      normalizedType = normalizedType.substr(9);
    } else if (normalizedType.rfind("std/gfx/experimental/", 0) == 0) {
      normalizedType = normalizedType.substr(21);
    } else if (normalizedType.rfind("std/gfx/", 0) == 0) {
      normalizedType = normalizedType.substr(8);
    }
    if (!normalizedType.empty() && normalizedType.front() == '/') {
      normalizedType.erase(0, 1);
    }
    if (normalizedType == "Buffer" && !templateArg.empty()) {
      const IrValueType elemType =
          irValueTypeFromLocalValueKind(valueKindFromTypeName(templateArg));
      if (!isSupportedComputeScalarType(elemType)) {
        return false;
      }
      paramsOut.push_back({IrComputeParamKind::Buffer, elemType});
      continue;
    }
    const IrValueType scalarType = irValueTypeFromLocalValueKind(valueKindFromTypeName(typeName));
    if (!isSupportedComputeScalarType(scalarType)) {
      return false;
    }
    paramsOut.push_back({IrComputeParamKind::Scalar, scalarType});
  }
  return true;
}

AtomicAddStatementEmitResult tryEmitAtomicAddStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    std::string &error) {
  if (stmt.kind() != HirExprKind::Call) {
    return AtomicAddStatementEmitResult::NotMatched;
  }
  const bool isFloat = isSimpleCallName(stmt, "atomic_add_f32");
  const bool isInt = isSimpleCallName(stmt, "atomic_add_i32");
  if (!isFloat && !isInt) {
    return AtomicAddStatementEmitResult::NotMatched;
  }
  const std::string callLabel = isFloat ? "atomic_add_f32" : "atomic_add_i32";
  const LocalInfo::ValueKind expectedElem =
      isFloat ? LocalInfo::ValueKind::Float32 : LocalInfo::ValueKind::Int32;
  if (stmt.args().size() != 3) {
    error = callLabel + " requires buffer, index, and delta";
    return AtomicAddStatementEmitResult::Error;
  }

  LocalInfo::ValueKind elemKind = LocalInfo::ValueKind::Unknown;
  if (const auto resolvedKind = resolveBufferTargetElementKind(stmt.args()[0], localsIn);
      resolvedKind.has_value()) {
    elemKind = *resolvedKind;
  }
  if (elemKind != expectedElem) {
    error = callLabel + (isFloat ? " requires Buffer<f32>" : " requires Buffer<i32>");
    return AtomicAddStatementEmitResult::Error;
  }

  LocalInfo::ValueKind indexKind = LocalInfo::ValueKind::Unknown;
  if (!resolveValidatedAccessIndexKind(
          stmt.args()[1], localsIn, callLabel.c_str(), inferExprKind, indexKind, error)) {
    error = callLabel + " requires integer index";
    return AtomicAddStatementEmitResult::Error;
  }

  if (ComputeLowerContext *ctx = ComputeLowerContext::active();
      ctx != nullptr && ctx->insideComputeKernel) {
    if (!emitExpr(stmt.args()[0], localsIn) || !emitExpr(stmt.args()[1], localsIn) ||
        !emitExpr(stmt.args()[2], localsIn)) {
      return AtomicAddStatementEmitResult::Error;
    }
    if (isFloat) {
      ctx->usedAtomicAddF32 = true;
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::CallVoid, taggedGpuCallImm(GpuAtomicAddF32CallTag));
    } else {
      ctx->usedAtomicAddI32 = true;
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::CallVoid, taggedGpuCallImm(GpuAtomicAddI32CallTag));
    }
    return AtomicAddStatementEmitResult::Emitted;
  }

  const int32_t ptrLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[0], localsIn)) {
    return AtomicAddStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  const int32_t indexLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[1], localsIn)) {
    return AtomicAddStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
  const int32_t deltaLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[2], localsIn)) {
    return AtomicAddStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(deltaLocal));

  // Bounds guard: if (index >= 0 && index < count) { buf[index] = buf[index] + delta; }
  const int32_t countLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));

  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  IrLowererFunctionEmitter(instructions).emit(pushOneForIndex(indexKind), 0);
  IrLowererFunctionEmitter(instructions)
      .emit(indexKind == LocalInfo::ValueKind::Int32 ? IrOpcode::CmpGeI32 : IrOpcode::CmpGeI64, 0);
  const size_t skipNegJump = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);

  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(indexKind == LocalInfo::ValueKind::Int32 ? IrOpcode::CmpLtI32 : IrOpcode::CmpLtI64, 0);
  const size_t skipOobJump = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);

  const int32_t addrLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  IrLowererFunctionEmitter(instructions).emit(pushOneForIndex(indexKind), 1);
  IrLowererFunctionEmitter(instructions).emit(addForIndex(indexKind), 0);
  IrLowererFunctionEmitter(instructions).emit(pushOneForIndex(indexKind), IrSlotBytesI32);
  IrLowererFunctionEmitter(instructions).emit(mulForIndex(indexKind), 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(addrLocal));

  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(addrLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(addrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(deltaLocal));
  IrLowererFunctionEmitter(instructions).emit(isFloat ? IrOpcode::AddF32 : IrOpcode::AddI32, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);

  const size_t endPos = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, skipNegJump, static_cast<uint64_t>(static_cast<int32_t>(endPos)));
  patchJumpTarget(instructions, skipOobJump, static_cast<uint64_t>(static_cast<int32_t>(endPos)));
  return AtomicAddStatementEmitResult::Emitted;
}

DispatchStatementEmitResult tryEmitDispatchStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const std::function<std::string(const HirExprView &)> &resolveExprPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findDefinitionByPath,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::vector<IrInstruction> &instructions,
    std::string &error) {
  if (stmt.kind() != HirExprKind::Call || !isSimpleCallName(stmt, "dispatch")) {
    return DispatchStatementEmitResult::NotMatched;
  }
  if (stmt.args().size() < 4) {
    error = "dispatch requires kernel and three dimension arguments";
    return DispatchStatementEmitResult::Error;
  }
  if (stmt.args().front().kind() != HirExprKind::Name) {
    error = "dispatch requires kernel name as first argument";
    return DispatchStatementEmitResult::Error;
  }

  const HirExprView kernelExpr = stmt.args().front();
  const std::string kernelPath = resolveExprPath(kernelExpr);
  HirDefinitionPtr kernelDef = findDefinitionByPath(kernelPath);
  if (!kernelDef) {
    error = "dispatch requires known kernel: " + kernelPath;
    return DispatchStatementEmitResult::Error;
  }

  bool isCompute = false;
  for (const auto &transform : kernelDef->transforms) {
    if (transform.name == "compute") {
      isCompute = true;
      break;
    }
  }
  if (!isCompute) {
    error = "dispatch requires compute definition: " + kernelPath;
    return DispatchStatementEmitResult::Error;
  }

  for (size_t i = 1; i <= 3; ++i) {
    bool hasSemanticDimensionFact = false;
    const std::optional<LocalInfo::ValueKind> semanticDimKind =
        resolveStatementValueKindFromSemanticFacts(stmt.args()[i], hasSemanticDimensionFact);
    const LocalInfo::ValueKind dimKind =
        semanticDimKind.has_value()
            ? *semanticDimKind
            : (hasSemanticDimensionFact ? LocalInfo::ValueKind::Unknown
                                        : inferExprKind(stmt.args()[i], localsIn));
    if (dimKind != LocalInfo::ValueKind::Int32) {
      error = "dispatch requires i32 dimensions";
      return DispatchStatementEmitResult::Error;
    }
  }

  const bool hasTrailingArgsPack =
      !kernelDef->parameters.empty() && isArgsPackBinding(kernelDef->parameters.back());
  const size_t fixedKernelParamCount =
      hasTrailingArgsPack ? kernelDef->parameters.size() - 1 : kernelDef->parameters.size();
  const size_t minDispatchArgs = fixedKernelParamCount + 4;
  if ((!hasTrailingArgsPack && stmt.args().size() != minDispatchArgs) ||
      (hasTrailingArgsPack && stmt.args().size() < minDispatchArgs)) {
    error = "dispatch argument count mismatch for " + kernelPath;
    return DispatchStatementEmitResult::Error;
  }

  // If a ComputeLowerContext is active and the kernel signature is Metal-eligible,
  // emit a real CallVoid to the synthesized dispatch wrapper so optcpp/optexe can
  // dispatch on Metal while VM and CPU fallback execute the wrapper's triple-loop.
  if (ComputeLowerContext *ctx = ComputeLowerContext::active();
      ctx != nullptr && !ctx->insideComputeKernel && !hasTrailingArgsPack) {
    std::vector<IrComputeParamInfo> paramInfos;
    if (extractComputeKernelParams(*kernelDef, paramInfos)) {
      uint32_t wx = 1;
      uint32_t wy = 1;
      uint32_t wz = 1;
      parseComputeWorkgroupSize(*kernelDef, wx, wy, wz);
      const uint32_t kernelId =
          ctx->registerKernel(kernelPath, kernelDef, wx, wy, wz, std::move(paramInfos));
      for (size_t i = 1; i < stmt.args().size(); ++i) {
        if (!emitExpr(stmt.args()[i], localsIn)) {
          return DispatchStatementEmitResult::Error;
        }
      }
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::CallVoid, taggedGpuCallImm(GpuDispatchCallTag, kernelId));
      return DispatchStatementEmitResult::Emitted;
    }
  }

  const int32_t gxLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[1], localsIn)) {
    return DispatchStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gxLocal));
  const int32_t gyLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[2], localsIn)) {
    return DispatchStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gyLocal));
  const int32_t gzLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[3], localsIn)) {
    return DispatchStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gzLocal));

  const int32_t xLocal = allocTempLocal();
  const int32_t yLocal = allocTempLocal();
  const int32_t zLocal = allocTempLocal();
  const int32_t gidXLocal = allocTempLocal();
  const int32_t gidYLocal = allocTempLocal();
  const int32_t gidZLocal = allocTempLocal();

  LocalMap dispatchLocals = localsIn;
  LocalInfo gidInfo;
  gidInfo.index = gidXLocal;
  gidInfo.kind = LocalInfo::Kind::Value;
  gidInfo.valueKind = LocalInfo::ValueKind::Int32;
  dispatchLocals.emplace(kGpuGlobalIdXName, gidInfo);
  gidInfo.index = gidYLocal;
  dispatchLocals.emplace(kGpuGlobalIdYName, gidInfo);
  gidInfo.index = gidZLocal;
  dispatchLocals.emplace(kGpuGlobalIdZName, gidInfo);

  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, static_cast<uint64_t>(zLocal));
  const size_t zCheck = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(zLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(gzLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
  const size_t zJumpEnd = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);

  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, static_cast<uint64_t>(yLocal));
  const size_t yCheck = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(yLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(gyLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
  const size_t yJumpEnd = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);

  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, static_cast<uint64_t>(xLocal));
  const size_t xCheck = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(xLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(gxLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
  const size_t xJumpEnd = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);

  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(xLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gidXLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(yLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gidYLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(zLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gidZLocal));

  HirBuiltExpr kernelCall;
  kernelCall.setKind(HirExprKind::Call);
  kernelCall.setName(kernelPath);
  kernelCall.setNamespacePrefix(kernelExpr.namespacePrefix());
  for (size_t i = 4; i < stmt.args().size(); ++i) {
    kernelCall.mutableArgs().push_back(stmt.args()[i].toExpr());
    kernelCall.mutableArgNames().push_back(std::nullopt);
  }
  if (!emitInlineDefinitionCall(kernelCall, *kernelDef, dispatchLocals, false)) {
    return DispatchStatementEmitResult::Error;
  }

  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(xLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI32, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, static_cast<uint64_t>(xLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, static_cast<uint64_t>(xCheck));
  const size_t xEnd = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, xJumpEnd, static_cast<uint64_t>(static_cast<int32_t>(xEnd)));

  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(yLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI32, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, static_cast<uint64_t>(yLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, static_cast<uint64_t>(yCheck));
  const size_t yEnd = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, yJumpEnd, static_cast<uint64_t>(static_cast<int32_t>(yEnd)));

  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(zLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI32, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, static_cast<uint64_t>(zLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, static_cast<uint64_t>(zCheck));
  const size_t zEnd = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, zJumpEnd, static_cast<uint64_t>(static_cast<int32_t>(zEnd)));

  return DispatchStatementEmitResult::Emitted;
}

DirectCallStatementEmitResult tryEmitDirectCallStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isArrayCountCall,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isStringCountCall,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isVectorCapacityCall,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
        &resolveMethodCallDefinition,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    const std::function<void()> &emitArrayIndexOutOfBounds,
    std::vector<IrInstruction> &instructions,
    std::string &error) {
  if (stmt.kind() != HirExprKind::Call) {
    return DirectCallStatementEmitResult::NotMatched;
  }
  // An inlined callee leaves its result on the stack even when no value is required (a real call
  // already pops it); a statement discards it so every path keeps the same stack depth.
  auto dropInlinedStatementResult = [&](const HirDefinitionView &callee) {
    ReturnInfo calleeReturn;
    if (getReturnInfo(callee.fullPath, calleeReturn)) {
      ir_lowerer::dropInlinedStatementResult(instructions, calleeReturn.returnsVoid);
    }
    return true;
  };

  auto resolveDefinitionPathAsDirectCall = [&](const HirExprView &callExpr,
                                               const std::string &path) -> HirDefinitionPtr {
    if (path.empty()) {
      return nullptr;
    }
    HirBuiltExpr resolvedCall = callExpr.toExpr();
    resolvedCall.setName(path);
    resolvedCall.mutableNamespacePrefix().clear();
    resolvedCall.mutableTemplateArgs().clear();
    resolvedCall.isMethodCall = false;
    return resolveDefinitionCall(resolvedCall);
  };
  auto matchesGeneratedLeafDefinition = [](const std::string &candidatePath,
                                           const std::string &basePath,
                                           const char *marker,
                                           size_t markerSize) {
    return !basePath.empty() && candidatePath.rfind(basePath, 0) == 0 &&
           candidatePath.compare(basePath.size(), markerSize, marker) == 0 &&
           candidatePath.find('/', basePath.size() + markerSize) == std::string::npos;
  };
  auto resolveGeneratedDefinitionPath = [&](const HirExprView &callExpr,
                                            const std::string &basePath) -> HirDefinitionPtr {
    if (HirDefinitionPtr callee = resolveDefinitionPathAsDirectCall(callExpr, basePath);
        callee != nullptr) {
      return callee;
    }
    if (!hasHirPublishedFacts()) {
      return nullptr;
    }
    for (const auto &semanticDef : hirDefinitions()) {
      const std::string &candidatePath = semanticDef.fullPath;
      if (matchesGeneratedLeafDefinition(candidatePath, basePath, "__t", 3) ||
          matchesGeneratedLeafDefinition(candidatePath, basePath, "__ov", 4) ||
          matchesGeneratedLeafDefinition(candidatePath, basePath, "<", 1)) {
        if (HirDefinitionPtr callee = resolveDefinitionPathAsDirectCall(callExpr, candidatePath);
            callee != nullptr) {
          return callee;
        }
      }
    }
    return nullptr;
  };

  auto resolveDirectStatementDefinition = [&](const HirExprView &callExpr,
                                              std::optional<HirDefinitionPtr> precomputedCallee =
                                                  std::nullopt) -> HirDefinitionPtr {
    if (HirDefinitionPtr callee =
            precomputedCallee.has_value() ? *precomputedCallee : resolveDefinitionCall(callExpr);
        callee != nullptr) {
      return callee;
    }
    const std::string rawPath = resolveStatementCallPathWithoutFallbackProbes(callExpr);
    if (HirDefinitionPtr callee = resolveGeneratedDefinitionPath(callExpr, rawPath);
        callee != nullptr) {
      return callee;
    }
    const std::string resolvedTarget = findHirDirectCallTarget(callExpr);
    if (!resolvedTarget.empty()) {
      if (HirDefinitionPtr callee = resolveGeneratedDefinitionPath(callExpr, resolvedTarget);
          callee != nullptr) {
        return callee;
      }
    }
    // For canonical collection surface helper paths (e.g. push),
    // the implementation function has a different name. Try that.
    {
      std::string memberName;
      if (isCanonicalPublishedStdlibSurfaceHelperPath(
              rawPath, StdlibSurfaceId::CollectionsManifestSurface0) &&
          resolvePublishedStdlibSurfaceMemberName(
              rawPath, StdlibSurfaceId::CollectionsManifestSurface0, memberName)) {
        const std::string implPath = resolveVectorSurfaceImplementationPath(memberName);
        if (!implPath.empty()) {
          if (HirDefinitionPtr callee = resolveGeneratedDefinitionPath(callExpr, implPath);
              callee != nullptr) {
            return callee;
          }
        }
      }
    }
    return nullptr;
  };
  auto resolveMethodStatementDefinition = [&](const HirExprView &callExpr) -> HirDefinitionPtr {
    if (HirDefinitionPtr callee = resolveMethodCallDefinition(callExpr, localsIn);
        callee != nullptr) {
      return callee;
    }
    const std::string resolvedTarget = findHirMethodCallTarget(callExpr);
    if (resolvedTarget.empty()) {
      return nullptr;
    }
    return resolveGeneratedDefinitionPath(callExpr, resolvedTarget);
  };

  auto emitVectorHeaderFieldAddress = [&](const HirExprView &receiver, int32_t slotOffset) {
    if (receiver.kind() == HirExprKind::Name) {
      auto localIt = localsIn.find(receiver.name());
      if (localIt != localsIn.end() &&
          (localIt->second.kind == LocalInfo::Kind::Reference ||
           localIt->second.kind == LocalInfo::Kind::Pointer) &&
          !localIt->second.structTypeName.empty()) {
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIt->second.index));
      } else if (!emitExpr(receiver, localsIn)) {
        return false;
      }
    } else if (!emitExpr(receiver, localsIn)) {
      return false;
    }
    if (slotOffset != 0) {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::PushI64, static_cast<uint64_t>(slotOffset) * IrSlotBytes);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    }
    return true;
  };
  auto emitVectorHeaderFieldLoad = [&](const HirExprView &receiver, int32_t slotOffset) {
    if (!emitVectorHeaderFieldAddress(receiver, slotOffset)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
    return true;
  };
  auto emitBoundsTrapIfStackTrue = [&]() {
    const size_t okJump = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    emitArrayIndexOutOfBounds();
    patchJumpToHere(instructions, okJump);
  };
  auto isInternalSoaMetadataSetterCallee = [](const HirDefinitionView &callee) {
    return callee.fullPath.rfind(
               collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                            collection_paths::kSoaColumnTypeName),
               0) == 0 ||
           callee.fullPath.rfind(collection_paths::memberPath(
                                     collection_paths::kInternalSoaStorageFolder, "SoaFieldView"),
                                 0) == 0;
  };
  auto isInternalVectorMetadataSetterCallee = [](const HirDefinitionView &callee) {
    return isCollectionVectorRecordTypePath(callee.fullPath);
  };
  auto isStructDefinitionCallee = [](const HirDefinitionView &definition) {
    for (const auto &transform : definition.transforms) {
      if (transform.name == "struct") {
        return true;
      }
    }
    return false;
  };
  auto isNonEntryKeyValueConstructorCallee = [](const HirDefinitionView &callee) {
    const auto *metadata = keyValueConstructorSurfaceMetadata();
    if (metadata == nullptr) {
      return false;
    }
    std::string constructorName;
    return resolvePublishedStdlibSurfaceConstructorMemberName(
               callee.fullPath, metadata->id, constructorName) &&
           constructorName != "entry";
  };
  auto metadataCountSlotOffset = [&](const HirDefinitionView & /*callee*/) { return 1; };
  auto metadataCapacitySlotOffset = [&](const HirDefinitionView & /*callee*/) { return 2; };
  const HirExprView &directStmt = stmt;

  std::optional<HirDefinitionPtr> bareTwoArgCalleeProbe;
  if (!directStmt.isMethodCall && directStmt.args().size() == 2) {
    bareTwoArgCalleeProbe = resolveDefinitionCall(directStmt);
    if (HirDefinitionPtr callee = *bareTwoArgCalleeProbe;
        callee != nullptr &&
        (isSimpleCallName(directStmt, "set_field_count") ||
         isSimpleCallName(directStmt, "set_field_capacity")) &&
        (isInternalSoaMetadataSetterCallee(*callee) ||
         isInternalVectorMetadataSetterCallee(*callee))) {
      const HirExprView receiver = directStmt.args().front();
      const HirExprView value = directStmt.args()[1];
      const int32_t countSlotOffset = metadataCountSlotOffset(*callee);
      const int32_t capacitySlotOffset = metadataCapacitySlotOffset(*callee);
      if (!emitExpr(value, localsIn)) {
        return DirectCallStatementEmitResult::Error;
      }
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
      emitBoundsTrapIfStackTrue();

      if (isSimpleCallName(directStmt, "set_field_count")) {
        if (!emitExpr(value, localsIn) ||
            !emitVectorHeaderFieldLoad(receiver, capacitySlotOffset)) {
          return DirectCallStatementEmitResult::Error;
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
        emitBoundsTrapIfStackTrue();
        if (!emitVectorHeaderFieldAddress(receiver, countSlotOffset) ||
            !emitExpr(value, localsIn)) {
          return DirectCallStatementEmitResult::Error;
        }
      } else {
        if (!emitVectorHeaderFieldLoad(receiver, countSlotOffset) || !emitExpr(value, localsIn)) {
          return DirectCallStatementEmitResult::Error;
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
        emitBoundsTrapIfStackTrue();
        if (!emitExpr(value, localsIn)) {
          return DirectCallStatementEmitResult::Error;
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1073741823);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
        emitBoundsTrapIfStackTrue();
        if (!emitVectorHeaderFieldAddress(receiver, capacitySlotOffset) ||
            !emitExpr(value, localsIn)) {
          return DirectCallStatementEmitResult::Error;
        }
      }
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
      return DirectCallStatementEmitResult::Emitted;
    }
  }

  if (!directStmt.isMethodCall && directStmt.namespacePrefix().empty() &&
      directStmt.name().find('/') == std::string::npos && directStmt.args().size() == 1 &&
      isSoaVectorTargetExpr(directStmt.args().front(), localsIn)) {
    HirBuiltExpr methodStmt = directStmt.toExpr();
    methodStmt.isMethodCall = true;
    const std::string priorError = error;
    if (HirDefinitionPtr callee = resolveMethodCallDefinition(methodStmt, localsIn)) {
      if (methodStmt.hasBodyArguments || !methodStmt.bodyArguments().empty()) {
        error = "native backend does not support block arguments on calls";
        return DirectCallStatementEmitResult::Error;
      }
      if (!emitInlineDefinitionCall(methodStmt, *callee, localsIn, false)) {
        return DirectCallStatementEmitResult::Error;
      }
      error = priorError;
      return DirectCallStatementEmitResult::Emitted;
    }
    error = priorError;
  }

  if (directStmt.isMethodCall) {
    const bool isBuiltinCountLikeMethod = isArrayCountCall(directStmt, localsIn) ||
                                          isStringCountCall(directStmt, localsIn) ||
                                          isVectorCapacityCall(directStmt, localsIn);
    const bool isVectorMetadataSetterMethod =
        directStmt.args().size() == 2 && (isSimpleCallName(directStmt, "set_field_count") ||
                                          isSimpleCallName(directStmt, "set_field_capacity"));
    const std::string priorError = error;
    HirDefinitionPtr callee = resolveMethodStatementDefinition(directStmt);
    if (callee != nullptr && isVectorMetadataSetterMethod && isStructDefinitionCallee(*callee) &&
        !isInternalVectorMetadataSetterCallee(*callee) &&
        !isInternalSoaMetadataSetterCallee(*callee)) {
      error = priorError;
      return DirectCallStatementEmitResult::NotMatched;
    }
    if (!callee && !isBuiltinCountLikeMethod) {
      if (isVectorMetadataSetterMethod) {
        error = priorError;
        return DirectCallStatementEmitResult::NotMatched;
      }
      if (error.empty()) {
        error = "missing semantic-product method-call target: " + directStmt.name();
      }
      return DirectCallStatementEmitResult::Error;
    }
    if (callee) {
      const bool isInternalMetadataSetter = directStmt.args().size() == 2 &&
                                            (isSimpleCallName(directStmt, "set_field_count") ||
                                             isSimpleCallName(directStmt, "set_field_capacity")) &&
                                            (isInternalSoaMetadataSetterCallee(*callee) ||
                                             isInternalVectorMetadataSetterCallee(*callee));
      if (isInternalMetadataSetter) {
        const HirExprView receiver = directStmt.args().front();
        const HirExprView value = directStmt.args()[1];
        const int32_t countSlotOffset = metadataCountSlotOffset(*callee);
        const int32_t capacitySlotOffset = metadataCapacitySlotOffset(*callee);
        if (!emitExpr(value, localsIn)) {
          return DirectCallStatementEmitResult::Error;
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
        emitBoundsTrapIfStackTrue();

        if (isSimpleCallName(directStmt, "set_field_count")) {
          if (!emitExpr(value, localsIn) ||
              !emitVectorHeaderFieldLoad(receiver, capacitySlotOffset)) {
            return DirectCallStatementEmitResult::Error;
          }
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
          emitBoundsTrapIfStackTrue();
          if (!emitVectorHeaderFieldAddress(receiver, countSlotOffset) ||
              !emitExpr(value, localsIn)) {
            return DirectCallStatementEmitResult::Error;
          }
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
          error = priorError;
          return DirectCallStatementEmitResult::Emitted;
        }

        if (!emitVectorHeaderFieldLoad(receiver, countSlotOffset) || !emitExpr(value, localsIn)) {
          return DirectCallStatementEmitResult::Error;
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
        emitBoundsTrapIfStackTrue();
        if (!emitExpr(value, localsIn)) {
          return DirectCallStatementEmitResult::Error;
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1073741823);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
        emitBoundsTrapIfStackTrue();
        if (!emitVectorHeaderFieldAddress(receiver, capacitySlotOffset) ||
            !emitExpr(value, localsIn)) {
          return DirectCallStatementEmitResult::Error;
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
        error = priorError;
        return DirectCallStatementEmitResult::Emitted;
      }
      if (directStmt.hasBodyArguments || !directStmt.bodyArguments().empty()) {
        error = "native backend does not support block arguments on calls";
        return DirectCallStatementEmitResult::Error;
      }
      if (!emitInlineDefinitionCall(directStmt, *callee, localsIn, false) ||
          !dropInlinedStatementResult(*callee)) {
        return DirectCallStatementEmitResult::Error;
      }
      error = priorError;
      return DirectCallStatementEmitResult::Emitted;
    }
    error.clear();
  }

  const std::string priorError = error;
  HirDefinitionPtr callee = resolveDirectStatementDefinition(directStmt, bareTwoArgCalleeProbe);
  if (!callee) {
    return DirectCallStatementEmitResult::NotMatched;
  }
  if (directStmt.hasBodyArguments || !directStmt.bodyArguments().empty()) {
    error = "native backend does not support block arguments on calls";
    return DirectCallStatementEmitResult::Error;
  }

  ReturnInfo info;
  if (!getReturnInfo(callee->fullPath, info)) {
    return DirectCallStatementEmitResult::Error;
  }
  if (isNonEntryKeyValueConstructorCallee(*callee)) {
    for (const HirExprView arg : stmt.args()) {
      if (!emitExpr(arg, localsIn)) {
        return DirectCallStatementEmitResult::Error;
      }
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    }
    error = priorError;
    return DirectCallStatementEmitResult::Emitted;
  }
  if (!emitInlineDefinitionCall(directStmt, *callee, localsIn, false) ||
      !dropInlinedStatementResult(*callee)) {
    return DirectCallStatementEmitResult::Error;
  }
  error = priorError;
  return DirectCallStatementEmitResult::Emitted;
}

DirectCallStatementEmitResult tryEmitDirectCallStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isArrayCountCall,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isStringCountCall,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isVectorCapacityCall,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
        &resolveMethodCallDefinition,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::vector<IrInstruction> &instructions,
    std::string &error) {
  return tryEmitDirectCallStatement(
      stmt,
      localsIn,
      isArrayCountCall,
      isStringCountCall,
      isVectorCapacityCall,
      emitExpr,
      resolveMethodCallDefinition,
      resolveDefinitionCall,
      getReturnInfo,
      emitInlineDefinitionCall,
      []() {},
      instructions,
      error);
}

AssignOrExprStatementEmitResult emitAssignOrExprStatementWithPop(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    std::vector<IrInstruction> &instructions) {
  if (stmt.kind() == HirExprKind::Call && isSimpleCallName(stmt, "assign")) {
    if (!emitExpr(stmt, localsIn)) {
      return AssignOrExprStatementEmitResult::Error;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    return AssignOrExprStatementEmitResult::Emitted;
  }
  if (!emitExpr(stmt, localsIn)) {
    return AssignOrExprStatementEmitResult::Error;
  }
  if (!isFreeMemoryIntrinsicCall(stmt) && !isVoidSimdBuiltinCall(stmt)) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  }
  return AssignOrExprStatementEmitResult::Emitted;
}

} // namespace primec::ir_lowerer
