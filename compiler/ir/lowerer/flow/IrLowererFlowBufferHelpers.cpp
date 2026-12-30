#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirExprView.h"
#include "flow/IrLowererFlowHelpers.h"

#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "access/IrLowererIndexKindHelpers.h"
#include "core/IrLowererHirBindingTypes.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "statements/IrLowererComputeLowerContext.h"

#include <limits>
#include <optional>
#include <vector>

namespace primec::ir_lowerer {

namespace {

LocalInfo::ValueKind semanticBufferElementKindFromTypeText(const std::string &typeText) {
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argText)) {
    return LocalInfo::ValueKind::Unknown;
  }
  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  if (base == "Reference" || base == "Pointer") {
    std::vector<std::string> args;
    if (!splitTemplateArgs(argText, args) || args.size() != 1) {
      return LocalInfo::ValueKind::Unknown;
    }
    return semanticBufferElementKindFromTypeText(args.front());
  }
  if (base != "Buffer") {
    return LocalInfo::ValueKind::Unknown;
  }
  return valueKindFromTypeName(trimTemplateTypeText(argText));
}

std::optional<LocalInfo::ValueKind> inferSemanticBufferElementKind(const HirExprView &expr) {
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || !hasHirPublishedFacts() ||
      expr.semanticNodeId == 0) {
    return std::nullopt;
  }
  if (std::string factTypeText; findHirBindingFactTypeText(expr, factTypeText) ||
                                findHirLocalAutoTypeText(expr, factTypeText)) {
    return semanticBufferElementKindFromTypeText(factTypeText);
  }
  if (const auto *queryFact = findHirQueryFact(expr)) {
    const std::string queryTypeText =
        resolveHirTypeText(queryFact->queryTypeText, queryFact->queryTypeTextId);
    LocalInfo::ValueKind kind = semanticBufferElementKindFromTypeText(queryTypeText);
    if (kind != LocalInfo::ValueKind::Unknown) {
      return kind;
    }

    const std::string bindingTypeText =
        resolveHirTypeText(queryFact->bindingTypeText, queryFact->bindingTypeTextId);
    return semanticBufferElementKindFromTypeText(bindingTypeText);
  }
  return std::nullopt;
}

} // namespace

bool resolveBufferInitInfo(
    const HirExprView &expr,
    const std::function<LocalInfo::ValueKind(const std::string &)> &resolveValueKind,
    BufferInitInfo &out,
    std::string &error) {
  if (expr.templateArgs().size() != 1) {
    error = "buffer requires exactly one template argument";
    return false;
  }
  if (expr.args().size() != 1) {
    error = "buffer requires exactly one argument";
    return false;
  }
  if (expr.args().front().kind() != HirExprKind::Literal || expr.args().front().isUnsigned ||
      expr.args().front().intWidth == 64) {
    error = "buffer requires constant i32 size";
    return false;
  }
  const int64_t count64 = static_cast<int64_t>(expr.args().front().literalValue());
  if (count64 < 0 || count64 > std::numeric_limits<int32_t>::max()) {
    error = "buffer size out of range";
    return false;
  }
  const LocalInfo::ValueKind elemKind = resolveValueKind(expr.templateArgs().front());
  if (elemKind == LocalInfo::ValueKind::Unknown || elemKind == LocalInfo::ValueKind::String) {
    error = "buffer requires numeric/bool element type";
    return false;
  }

  out.count = static_cast<int32_t>(count64);
  out.elemKind = elemKind;
  out.zeroOpcode = IrOpcode::PushI32;
  if (elemKind == LocalInfo::ValueKind::Int64 || (elemKind == LocalInfo::ValueKind::UInt64 || elemKind == LocalInfo::ValueKind::UInt8)) {
    out.zeroOpcode = IrOpcode::PushI64;
  } else if (elemKind == LocalInfo::ValueKind::Float64) {
    out.zeroOpcode = IrOpcode::PushF64;
  } else if (elemKind == LocalInfo::ValueKind::Float32) {
    out.zeroOpcode = IrOpcode::PushF32;
  }
  return true;
}

bool resolveBufferLoadInfo(
    const HirExprView &expr,
    const std::function<std::optional<LocalInfo::ValueKind>(const HirExprView &)>
        &resolveBufferElemKind,
    const std::function<LocalInfo::ValueKind(const std::string &)> &resolveValueKind,
    const std::function<LocalInfo::ValueKind(const HirExprView &)> &inferExprKind,
    BufferLoadInfo &out,
    std::string &error) {
  if (expr.args().size() != 2) {
    error = "buffer_load requires buffer and index";
    return false;
  }

  LocalInfo::ValueKind elemKind = LocalInfo::ValueKind::Unknown;
  const std::optional<LocalInfo::ValueKind> localKind = resolveBufferElemKind(expr.args()[0]);
  if (localKind.has_value()) {
    elemKind = *localKind;
  } else if (expr.args()[0].kind() == HirExprKind::Call) {
    if (isSimpleCallName(expr.args()[0], "buffer") && expr.args()[0].templateArgs().size() == 1) {
      elemKind = resolveValueKind(expr.args()[0].templateArgs().front());
    }
  }
  if (elemKind == LocalInfo::ValueKind::Unknown || elemKind == LocalInfo::ValueKind::String) {
    error = "buffer_load requires numeric/bool buffer";
    return false;
  }

  const LocalInfo::ValueKind indexKind = normalizeIndexKind(inferExprKind(expr.args()[1]));
  if (!isSupportedIndexKind(indexKind)) {
    error = "buffer_load requires integer index";
    return false;
  }

  out.elemKind = elemKind;
  out.indexKind = indexKind;
  return true;
}

bool emitBufferLoadCall(const HirExprView &expr,
                        LocalInfo::ValueKind indexKind,
                        const std::function<bool(const HirExprView &)> &emitExpr,
                        const std::function<int32_t()> &allocTempLocal,
                        const std::function<void(IrOpcode, uint64_t)> &emitInstruction) {
  const int32_t ptrLocal = allocTempLocal();
  if (!emitExpr(expr.args()[0])) {
    return false;
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));

  const int32_t indexLocal = allocTempLocal();
  if (!emitExpr(expr.args()[1])) {
    return false;
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));

  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  emitInstruction(pushOneForIndex(indexKind), 1);
  emitInstruction(addForIndex(indexKind), 0);
  emitInstruction(pushOneForIndex(indexKind), IrSlotBytesI32);
  emitInstruction(mulForIndex(indexKind), 0);
  emitInstruction(IrOpcode::AddI64, 0);
  emitInstruction(IrOpcode::LoadIndirect, 0);
  return true;
}

BufferBuiltinCallEmitResult tryEmitBufferBuiltinCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const std::function<LocalInfo::ValueKind(const std::string &)> &resolveValueKind,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<int32_t(int32_t)> &allocLocalRange,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    std::string &error) {
  if (isSimpleCallName(expr, "buffer")) {
    if (expr.templateArgs().size() != 1) {
      error = "buffer requires exactly one template argument";
      return BufferBuiltinCallEmitResult::Error;
    }
    if (expr.args().size() != 1) {
      error = "buffer requires exactly one argument";
      return BufferBuiltinCallEmitResult::Error;
    }
    const LocalInfo::ValueKind elemKind = resolveValueKind(expr.templateArgs().front());
    if (elemKind == LocalInfo::ValueKind::Unknown || elemKind == LocalInfo::ValueKind::String) {
      error = "buffer requires numeric/bool element type";
      return BufferBuiltinCallEmitResult::Error;
    }

    const HirExprView &sizeArg = expr.args().front();
    const bool isConstSize =
        sizeArg.kind() == HirExprKind::Literal && !sizeArg.isUnsigned && sizeArg.intWidth != 64;
    if (isConstSize) {
      BufferInitInfo initInfo;
      if (!resolveBufferInitInfo(expr, resolveValueKind, initInfo, error)) {
        return BufferBuiltinCallEmitResult::Error;
      }

      const int32_t headerSlots = 1;
      const int32_t baseLocal = allocLocalRange(headerSlots + initInfo.count);
      emitInstruction(IrOpcode::PushI32, static_cast<uint64_t>(initInfo.count));
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
      for (int32_t i = 0; i < initInfo.count; ++i) {
        emitInstruction(initInfo.zeroOpcode, 0);
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + headerSlots + i));
      }
      if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
        ctx->usedInitZeroBuffer = true;
        emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
        emitInstruction(IrOpcode::CallVoid, taggedGpuCallImm(GpuInitZeroBufferCallTag));
      }
      emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
      return BufferBuiltinCallEmitResult::Emitted;
    }

    const LocalInfo::ValueKind sizeKind = normalizeIndexKind(inferExprKind(sizeArg, localsIn));
    if (!isSupportedIndexKind(sizeKind)) {
      error = "buffer requires integer size";
      return BufferBuiltinCallEmitResult::Error;
    }
    const int32_t countLocal = allocTempLocal();
    if (!emitExpr(sizeArg, localsIn)) {
      return BufferBuiltinCallEmitResult::Error;
    }
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));
    // Branch-free clamp negative count to 0: clamped = count * (count > 0 ? 1 : 0).
    const int32_t clampedLocal = allocTempLocal();
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    if (sizeKind == LocalInfo::ValueKind::Int64) {
      emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
      emitInstruction(IrOpcode::PushI64, 0);
      emitInstruction(IrOpcode::CmpGtI64, 0);
      emitInstruction(IrOpcode::SextI32, 0);
      emitInstruction(IrOpcode::MulI64, 0);
    } else if (sizeKind == LocalInfo::ValueKind::UInt64) {
      emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
      emitInstruction(IrOpcode::PushI64, 0);
      emitInstruction(IrOpcode::CmpGtU64, 0);
      emitInstruction(IrOpcode::SextI32, 0);
      emitInstruction(IrOpcode::MulI64, 0);
    } else {
      emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
      emitInstruction(IrOpcode::PushI32, 0);
      emitInstruction(IrOpcode::CmpGtI32, 0);
      emitInstruction(IrOpcode::MulI32, 0);
    }
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(clampedLocal));

    // Allocate count + 1 zero-initialized heap slots: slot 0 = count, slots 1..count = elements.
    const int32_t bufPtrLocal = allocTempLocal();
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(clampedLocal));
    emitInstruction(IrOpcode::PushI32, 1);
    emitInstruction(IrOpcode::AddI32, 0);
    emitInstruction(IrOpcode::HeapAlloc, 0);
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(bufPtrLocal));

    // Store count header into slot 0.
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(clampedLocal));
    emitInstruction(IrOpcode::StoreIndirect, 0);
    emitInstruction(IrOpcode::Pop, 0);

    if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
      ctx->usedInitZeroBuffer = true;
      emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
      emitInstruction(IrOpcode::CallVoid, taggedGpuCallImm(GpuInitZeroBufferCallTag));
    }
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
    return BufferBuiltinCallEmitResult::Emitted;
  }

  if (isSimpleCallName(expr, "buffer_load")) {
    BufferLoadInfo loadInfo;
    if (!resolveBufferLoadInfo(
            expr,
            [&](const HirExprView &bufferExpr) -> std::optional<LocalInfo::ValueKind> {
              if (const auto semanticKind = inferSemanticBufferElementKind(bufferExpr)) {
                return *semanticKind;
              }
              if (bufferExpr.kind() == HirExprKind::Name) {
                auto it = localsIn.find(bufferExpr.name());
                if (it == localsIn.end() || it->second.kind != LocalInfo::Kind::Buffer) {
                  return std::nullopt;
                }
                return it->second.valueKind;
              }
              if (bufferExpr.kind() == HirExprKind::Call &&
                  isSimpleCallName(bufferExpr, "dereference") && bufferExpr.args().size() == 1) {
                const HirExprView targetExpr = bufferExpr.args().front();
                if (targetExpr.kind() == HirExprKind::Name) {
                  if (const auto semanticKind = inferSemanticBufferElementKind(targetExpr)) {
                    return *semanticKind;
                  }
                  auto it = localsIn.find(targetExpr.name());
                  if (it != localsIn.end() &&
                      ((it->second.kind == LocalInfo::Kind::Reference && it->second.referenceToBuffer) ||
                       (it->second.kind == LocalInfo::Kind::Pointer && it->second.pointerToBuffer))) {
                    return it->second.valueKind;
                  }
                }
                std::string derefAccessName;
                if (targetExpr.kind() == HirExprKind::Call &&
                    getBuiltinArrayAccessName(targetExpr, derefAccessName) &&
                    targetExpr.args().size() == 2 &&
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
              if (bufferExpr.kind() == HirExprKind::Call &&
                  getBuiltinArrayAccessName(bufferExpr, accessName) &&
                  bufferExpr.args().size() == 2 &&
                  bufferExpr.args().front().kind() == HirExprKind::Name) {
                auto it = localsIn.find(bufferExpr.args().front().name());
                if (it != localsIn.end() && it->second.isArgsPack &&
                    it->second.argsPackElementKind == LocalInfo::Kind::Buffer) {
                  return it->second.valueKind;
                }
              }
              return std::nullopt;
            },
            resolveValueKind,
            [&](const HirExprView &indexExpr) { return inferExprKind(indexExpr, localsIn); },
            loadInfo,
            error)) {
      return BufferBuiltinCallEmitResult::Error;
    }

    if (!emitBufferLoadCall(
            expr,
            loadInfo.indexKind,
            [&](const HirExprView &argExpr) { return emitExpr(argExpr, localsIn); },
            allocTempLocal,
            emitInstruction)) {
      return BufferBuiltinCallEmitResult::Error;
    }
    return BufferBuiltinCallEmitResult::Emitted;
  }

  return BufferBuiltinCallEmitResult::NotMatched;
}

} // namespace primec::ir_lowerer
