#include "core/IrLowererFunctionEmitter.h"
#include "structs/IrLowererCLayoutStruct.h"
#include "pipeline/IrLowererLowerStatementsCallsStep.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string_view>

#include "calls/IrLowererCallHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

namespace {

enum class VectorMutationStatementEmitResult {
  NotMatched,
  Emitted,
  Error,
};

bool isNamedArgument(const HirExprView &expr, size_t index, std::string_view name) {
  return index < expr.argNames().size() && expr.argNames()[index].has_value() &&
         *expr.argNames()[index] == name;
}

bool isVectorMutationHelperName(std::string_view helperName) {
  return helperName == "push" || helperName == "pop" ||
         helperName == "reserve" || helperName == "clear" ||
         helperName == "remove_at" || helperName == "remove_swap";
}

bool isVectorNoPayloadHelperName(std::string_view helperName) {
  return helperName == "pop" || helperName == "clear";
}

bool isVectorIndexedRemovalHelperName(std::string_view helperName) {
  return helperName == "remove_at" || helperName == "remove_swap";
}

std::string_view vectorMutationPayloadName(std::string_view helperName) {
  if (helperName == "reserve") {
    return "capacity";
  }
  if (isVectorIndexedRemovalHelperName(helperName)) {
    return "index";
  }
  return "value";
}

// Constant-folds a reserve() capacity argument expression made up of integer
// literals combined with the "plus"/"minus"/"negate" builtin operators, so
// that out-of-range capacities can be rejected at lowering time instead of
// only at runtime. Anything else (a non-constant argument, a mix of signed
// and unsigned operands, unsigned negate) is left unfoldable and falls
// through to the existing runtime checks unchanged.
struct FoldedReserveCapacity {
  bool foldable = false;
  bool overflowed = false;
  bool isUnsigned = false;
  int64_t signedValue = 0;
  uint64_t unsignedValue = 0;
};

FoldedReserveCapacity foldReserveCapacityExpr(const HirExprView &expr) {
  FoldedReserveCapacity result;
  if (expr.kind() == HirExprKind::Literal) {
    result.foldable = true;
    result.isUnsigned = expr.isUnsigned;
    if (expr.isUnsigned) {
      result.unsignedValue = expr.literalValue();
    } else if (expr.intWidth == 64) {
      result.signedValue = static_cast<int64_t>(expr.literalValue());
    } else {
      result.signedValue = static_cast<int32_t>(expr.literalValue());
    }
    return result;
  }
  std::string builtin;
  if (expr.kind() != HirExprKind::Call || !getBuiltinOperatorName(expr, builtin)) {
    return result;
  }
  if (builtin == "negate" && expr.args().size() == 1) {
    const FoldedReserveCapacity operand = foldReserveCapacityExpr(expr.args().front());
    if (!operand.foldable || operand.isUnsigned) {
      return result;
    }
    result.foldable = true;
    if (operand.signedValue == std::numeric_limits<int64_t>::min()) {
      result.overflowed = true;
      return result;
    }
    result.signedValue = -operand.signedValue;
    return result;
  }
  if ((builtin == "plus" || builtin == "minus") && expr.args().size() == 2) {
    const FoldedReserveCapacity lhs = foldReserveCapacityExpr(expr.args()[0]);
    const FoldedReserveCapacity rhs = foldReserveCapacityExpr(expr.args()[1]);
    if (!lhs.foldable || !rhs.foldable || lhs.isUnsigned != rhs.isUnsigned) {
      return result;
    }
    result.foldable = true;
    result.isUnsigned = lhs.isUnsigned;
    if (lhs.isUnsigned) {
      if (builtin == "plus") {
        result.unsignedValue = lhs.unsignedValue + rhs.unsignedValue;
        result.overflowed = result.unsignedValue < lhs.unsignedValue;
      } else if (rhs.unsignedValue > lhs.unsignedValue) {
        result.overflowed = true;
      } else {
        result.unsignedValue = lhs.unsignedValue - rhs.unsignedValue;
      }
      return result;
    }
    if (builtin == "plus") {
      result.overflowed = __builtin_add_overflow(lhs.signedValue, rhs.signedValue, &result.signedValue);
    } else {
      result.overflowed = __builtin_sub_overflow(lhs.signedValue, rhs.signedValue, &result.signedValue);
    }
    return result;
  }
  return result;
}

std::string resolveDirectHelperPath(const HirExprView &callExpr) {
  if (!callExpr.name().empty() && callExpr.name().front() == '/') {
    return callExpr.name();
  }
  if (!callExpr.namespacePrefix().empty()) {
    std::string scoped = callExpr.namespacePrefix();
    if (!scoped.empty() && scoped.front() != '/') {
      scoped.insert(scoped.begin(), '/');
    }
    return scoped + "/" + callExpr.name();
  }
  return callExpr.name();
}

bool resolveVectorMutationHelperName(const HirExprView &stmt,
                                     std::string &helperNameOut,
                                     bool &isSemanticMatchOut) {
  helperNameOut.clear();
  isSemanticMatchOut = false;
  if (resolvePublishedSemanticStdlibSurfaceMemberName(
          stmt,
          StdlibSurfaceId::CollectionsManifestSurface0,
          helperNameOut)) {
    isSemanticMatchOut = true;
    return isVectorMutationHelperName(helperNameOut);
  }

  const std::string directHelperPath = resolveDirectHelperPath(stmt);
  if (isCanonicalPublishedStdlibSurfaceHelperPath(
          directHelperPath, StdlibSurfaceId::CollectionsManifestSurface0) &&
      resolvePublishedStdlibSurfaceMemberName(
          directHelperPath,
          StdlibSurfaceId::CollectionsManifestSurface0,
          helperNameOut)) {
    isSemanticMatchOut = true;
    return isVectorMutationHelperName(helperNameOut);
  }

  if (stmt.namespacePrefix().empty() && stmt.name().find('/') == std::string::npos &&
      isVectorMutationHelperName(stmt.name())) {
    helperNameOut = stmt.name();
    return true;
  }
  return false;
}

bool selectVectorMutationArgs(const HirExprView &stmt,
                              std::string_view helperName,
                              HirExprPtr &valuesArgOut,
                              HirExprPtr &payloadArgOut) {
  valuesArgOut = nullptr;
  payloadArgOut = nullptr;
  if (stmt.isMethodCall) {
    if (stmt.args().size() != 2) {
      return false;
    }
    valuesArgOut = HirExprPtr(stmt.args()[0]);
    payloadArgOut = HirExprPtr(stmt.args()[1]);
    return true;
  }

  if (stmt.args().size() != 2) {
    return false;
  }

  const std::string_view payloadName = vectorMutationPayloadName(helperName);
  for (size_t index = 0; index < stmt.args().size(); ++index) {
    if (isNamedArgument(stmt, index, "values")) {
      if (valuesArgOut != nullptr) {
        return false;
      }
      valuesArgOut = HirExprPtr(stmt.args()[index]);
      continue;
    }
    if (isNamedArgument(stmt, index, payloadName)) {
      if (payloadArgOut != nullptr) {
        return false;
      }
      payloadArgOut = HirExprPtr(stmt.args()[index]);
      continue;
    }
    if (index < stmt.argNames().size() && stmt.argNames()[index].has_value()) {
      return false;
    }
  }

  size_t positionalIndex = 0;
  for (size_t index = 0; index < stmt.args().size(); ++index) {
    if (index < stmt.argNames().size() && stmt.argNames()[index].has_value()) {
      continue;
    }
    if (positionalIndex == 0 && valuesArgOut == nullptr) {
      valuesArgOut = HirExprPtr(stmt.args()[index]);
    } else if (positionalIndex <= 1 && payloadArgOut == nullptr) {
      payloadArgOut = HirExprPtr(stmt.args()[index]);
    } else {
      return false;
    }
    ++positionalIndex;
  }

  return valuesArgOut != nullptr && payloadArgOut != nullptr;
}

VectorMutationStatementEmitResult
tryEmitCanonicalVectorMutationStatement(const LowerStatementsCallsStepInput &input,
                                        const HirExprView &stmt,
                                        const LocalMap &localsIn,
                                        std::vector<IrInstruction> &instructions,
                                        std::string &errorOut) {
  if (stmt.kind() != HirExprKind::Call || stmt.hasBodyArguments || !stmt.bodyArguments().empty() ||
      !input.emitVectorCapacityExceeded || !input.emitVectorReserveNegative ||
      !input.emitVectorReserveExceeded) {
    return VectorMutationStatementEmitResult::NotMatched;
  }

  std::string helperName;
  bool isSemanticMatch = false;
  if (!resolveVectorMutationHelperName(stmt, helperName, isSemanticMatch)) {
    return VectorMutationStatementEmitResult::NotMatched;
  }

  if (isVectorNoPayloadHelperName(helperName)) {
    if (stmt.args().size() != 1) {
      return VectorMutationStatementEmitResult::NotMatched;
    }
    HirExprPtr valuesArg = HirExprPtr(stmt.args()[0]);
    const ArrayVectorAccessTargetInfo targetInfo =
        resolveArrayVectorAccessTargetInfo(*valuesArg, localsIn, {});
    if (!targetInfo.isArrayOrVectorTarget) {
      return VectorMutationStatementEmitResult::NotMatched;
    }
    if (!targetInfo.isVectorTarget || targetInfo.isSoaVector ||
        targetInfo.isKeyValueTarget || targetInfo.isWrappedKeyValueTarget) {
      errorOut = helperName + " requires vector binding";
      return VectorMutationStatementEmitResult::Error;
    }
    if (!isSemanticMatch) {
      return VectorMutationStatementEmitResult::NotMatched;
    }
    // A vector of structs or of vectors destroys the elements it drops (their Destroy helpers
    // run, their Strings and inner buffers are freed; docs/spec/value-lifecycle.md, Ownership).
    // A local of the stdlib vector struct carries no element size: its element type is the one the struct was
    // specialized for.
    std::string recordElementText;
    if (targetInfo.elementTypeText.empty() && targetInfo.elemSlotCount <= 0 &&
        !targetInfo.structTypeName.empty() && input.resolveVectorRecordElementTypeText) {
      recordElementText = input.resolveVectorRecordElementTypeText(targetInfo.structTypeName);
    }
    const int32_t elementSlots = std::max<int32_t>(
        1,
        recordElementText.empty()
            ? targetInfo.elemSlotCount
            : vectorElementSlotCountFromTypeText(recordElementText, stmt.namespacePrefix()));
    std::string droppedElementStructPath;
    if (elementSlots > 1) {
      if (!input.resolveDroppedVectorElementStructPath || !input.emitStructDestroyFromPtr) {
        return VectorMutationStatementEmitResult::NotMatched;
      }
      const std::string &elementText = !recordElementText.empty()
                                           ? recordElementText
                                           : (!targetInfo.elementTypeText.empty() ? targetInfo.elementTypeText
                                                                                  : targetInfo.structTypeName);
      if (elementText.empty() ||
          !input.resolveDroppedVectorElementStructPath(
              elementText, stmt.namespacePrefix(), droppedElementStructPath)) {
        errorOut = "native backend cannot resolve vector element type for " + helperName;
        return VectorMutationStatementEmitResult::Error;
      }
    }

    const int32_t valuesPtrLocal = input.allocTempLocal();
    if (!input.emitExpr(*valuesArg, localsIn)) {
      return VectorMutationStatementEmitResult::Error;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(valuesPtrLocal));
    // Points `elementPtrLocal` at the element `indexLocal` of the vector's buffer.
    auto emitElementPointer = [&](int32_t indexLocal, int32_t elementPtrLocal) {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 3 * IrSlotBytes);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::PushI32, static_cast<uint64_t>(elementSlots * IrSlotBytesI32));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI32, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(elementPtrLocal));
    };

    if (helperName == "clear" && !droppedElementStructPath.empty()) {
      // for (index = 0; index < count; ++index) destroy(data[index]); then count = 0
      const int32_t countLocal = input.allocTempLocal();
      const int32_t indexLocal = input.allocTempLocal();
      const int32_t elementPtrLocal = input.allocTempLocal();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, IrSlotBytes);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
      const size_t loopStart = IrLowererFunctionEmitter(instructions).currentPosition();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
      const size_t loopExit = IrLowererFunctionEmitter(instructions).currentPosition();
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
      emitElementPointer(indexLocal, elementPtrLocal);
      if (!input.emitStructDestroyFromPtr(elementPtrLocal, droppedElementStructPath, localsIn)) {
        return VectorMutationStatementEmitResult::Error;
      }
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI32, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, static_cast<uint64_t>(loopStart));
      patchJumpToHere(instructions, loopExit);
    }

    if (helperName == "clear") {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, IrSlotBytes);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
      return VectorMutationStatementEmitResult::Emitted;
    }

    // pop: trap if empty, then decrement count
    if (!input.emitVectorPopOnEmpty) {
      return VectorMutationStatementEmitResult::NotMatched;
    }
    const int32_t countLocal = input.allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, IrSlotBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));

    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI32, 0);
    const size_t okJump = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    input.emitVectorPopOnEmpty();
    patchJumpToHere(instructions, okJump);

    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, IrSlotBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SubI32, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    if (!droppedElementStructPath.empty()) {
      // The popped element is the one past the new count.
      const int32_t lastIndexLocal = input.allocTempLocal();
      const int32_t elementPtrLocal = input.allocTempLocal();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::SubI32, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(lastIndexLocal));
      emitElementPointer(lastIndexLocal, elementPtrLocal);
      if (!input.emitStructDestroyFromPtr(elementPtrLocal, droppedElementStructPath, localsIn)) {
        return VectorMutationStatementEmitResult::Error;
      }
    }
    return VectorMutationStatementEmitResult::Emitted;
  }

  HirExprPtr valuesArg = nullptr;
  HirExprPtr payloadArg = nullptr;
  if (!selectVectorMutationArgs(stmt, helperName, valuesArg, payloadArg) ||
      valuesArg == nullptr || payloadArg == nullptr) {
    return VectorMutationStatementEmitResult::NotMatched;
  }

  const ArrayVectorAccessTargetInfo targetInfo =
      resolveArrayVectorAccessTargetInfo(*valuesArg, localsIn, {});
  if (!targetInfo.isArrayOrVectorTarget) {
    return VectorMutationStatementEmitResult::NotMatched;
  }
  if (!targetInfo.isVectorTarget || targetInfo.isSoaVector ||
      targetInfo.isKeyValueTarget || targetInfo.isWrappedKeyValueTarget) {
    errorOut = helperName + " requires vector binding";
    return VectorMutationStatementEmitResult::Error;
  }
  if (!isSemanticMatch) {
    return VectorMutationStatementEmitResult::NotMatched;
  }
  const LocalInfo::ValueKind payloadKind = input.inferExprKind(*payloadArg, localsIn);
  if (helperName == "reserve") {
    const FoldedReserveCapacity folded = foldReserveCapacityExpr(*payloadArg);
    if (folded.foldable) {
      if (folded.overflowed) {
        errorOut = "vector reserve literal expression overflow";
        return VectorMutationStatementEmitResult::Error;
      }
      if (!folded.isUnsigned && folded.signedValue < 0) {
        errorOut = "vector reserve expects non-negative capacity";
        return VectorMutationStatementEmitResult::Error;
      }
      const uint64_t magnitude =
          folded.isUnsigned ? folded.unsignedValue : static_cast<uint64_t>(folded.signedValue);
      if (magnitude > static_cast<uint64_t>(kVectorLocalDynamicCapacityLimit)) {
        errorOut = vectorReserveExceedsLocalCapacityLimitMessage();
        return VectorMutationStatementEmitResult::Error;
      }
    }
  }
  if (isVectorIndexedRemovalHelperName(helperName)) {
    if (stmt.isMethodCall && payloadKind != LocalInfo::ValueKind::Int32) {
      errorOut = helperName + " requires integer index";
      return VectorMutationStatementEmitResult::Error;
    }
    return VectorMutationStatementEmitResult::NotMatched;
  }
  if (helperName == "reserve" && payloadKind != LocalInfo::ValueKind::Int32) {
    if (stmt.isMethodCall) {
      errorOut = "reserve requires integer capacity";
      return VectorMutationStatementEmitResult::Error;
    }
    return VectorMutationStatementEmitResult::NotMatched;
  }

  // elemSlotCountForBuffer: slots per element in the backing buffer.
  // For primitive elements this is 1; for struct elements it's the struct's totalSlots.
  // Must be resolved before defining lambdas that capture it.
  int32_t elemSlotCountForBuffer = 1;
  bool pushesResultOkSum = false;
  std::shared_ptr<const CLayoutStructInfo> elemCLayout;
  if (helperName == "push") {
    // A struct-returning call's inferred ValueKind is not reliable here: ReturnInfo
    // tags any non-array-of-struct struct return as an opaque Int64 handle (see
    // IrLowererReturnInferenceHelpers.cpp), so inferExprKind() cannot be trusted to
    // report Unknown for a struct payload. Probe the payload's struct type directly
    // first; only fall back to payloadKind-based primitive handling when that fails.
    std::string payloadStructPath;
    if (input.inferStructExprPath) {
      payloadStructPath = input.inferStructExprPath(*payloadArg, localsIn);
    }
    // A legacy `Result.ok(x)` has no struct path of its own; it becomes the sum of the element type.
    if (payloadStructPath.empty() && input.isResultOkSumArgument &&
        input.isResultOkSumArgument(*payloadArg) && !targetInfo.elementTypeText.empty()) {
      payloadStructPath = targetInfo.elementTypeText;
      pushesResultOkSum = true;
    }
    if (!payloadStructPath.empty()) {
      if (!input.resolveStructSlotLayout) {
        return VectorMutationStatementEmitResult::NotMatched;
      }
      StructSlotLayoutInfo payloadLayout;
      if (!input.resolveStructSlotLayout(payloadStructPath, payloadLayout) ||
          payloadLayout.totalSlots <= 0) {
        return VectorMutationStatementEmitResult::NotMatched;
      }
      elemSlotCountForBuffer = payloadLayout.totalSlots;
      if (cLayoutStructsEnabled()) {
        elemCLayout = cLayoutOfPath(payloadStructPath);
        if (elemCLayout == nullptr && payloadStructPath.front() != '/') {
          elemCLayout = cLayoutOfPath("/" + payloadStructPath);
        }
        if (elemCLayout != nullptr) {
          for (const CLayoutField &field : elemCLayout->fields) {
            if (field.isStruct) {
              elemCLayout.reset();
              break;
            }
          }
        }
      }
    } else if (payloadKind == LocalInfo::ValueKind::Unknown) {
      return VectorMutationStatementEmitResult::NotMatched;
    } else {
      // Primitive push: check type compatibility. A `string` is one slot (its index in the string table), so it
      // is pushed like another scalar. A local of the stdlib vector record has no element kind here; semantics
      // has checked the argument against the element type.
      if (targetInfo.elemKind != LocalInfo::ValueKind::Unknown &&
          targetInfo.elemKind != payloadKind) {
        return VectorMutationStatementEmitResult::NotMatched;
      }
    }
  }

  auto emitFieldAddress = [&](int32_t valuesPtrLocal, int32_t slotOffset) {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal));
    if (slotOffset != 0) {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::PushI64, static_cast<uint64_t>(slotOffset) * IrSlotBytes);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    }
  };
  auto emitFieldLoad = [&](int32_t valuesPtrLocal, int32_t slotOffset) {
    emitFieldAddress(valuesPtrLocal, slotOffset);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
  };
  auto emitFieldStoreFromLocal = [&](int32_t valuesPtrLocal,
                                     int32_t slotOffset,
                                     int32_t sourceLocal) {
    emitFieldAddress(valuesPtrLocal, slotOffset);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sourceLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  };
  auto emitTrapIfStackTrue = [&](const std::function<void()> &emitTrap) {
    const size_t okJump = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    emitTrap();
    patchJumpToHere(instructions, okJump);
  };
  auto emitVectorShapeChecks = [&](int32_t valuesPtrLocal,
                                   int32_t countLocal,
                                   int32_t capacityLocal) {
    emitFieldLoad(valuesPtrLocal, 1);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));
    emitFieldLoad(valuesPtrLocal, 2);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(capacityLocal));

    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
    emitTrapIfStackTrue(input.emitArrayIndexOutOfBounds);

    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
    emitTrapIfStackTrue(input.emitVectorReserveNegative);

    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
    emitTrapIfStackTrue(input.emitVectorCapacityExceeded);

    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1073741823);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
    emitTrapIfStackTrue(input.emitVectorCapacityExceeded);
  };
  auto emitReallocDataToCapacity = [&](int32_t valuesPtrLocal, int32_t capacityLocal) {
    const int32_t dataFieldAddrLocal = input.allocTempLocal();
    emitFieldAddress(valuesPtrLocal, 3);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(dataFieldAddrLocal));
    const int32_t newDataLocal = input.allocTempLocal();
    if (elemCLayout != nullptr) {
      const uint32_t byteStride = elemCLayout->sizeBytes;
      const int32_t oldDataLocal = input.allocTempLocal();
      emitFieldLoad(valuesPtrLocal, 3);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(oldDataLocal));
      const int32_t oldCountLocal = input.allocTempLocal();
      emitFieldLoad(valuesPtrLocal, 1);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(oldCountLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
      if (byteStride != 1u) {
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::PushI32, static_cast<uint64_t>(byteStride));
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI32, 0);
      }
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::HeapAllocBytes, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(newDataLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(oldDataLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpNeI64, 0);
      const size_t skipFreeJump = IrLowererFunctionEmitter(instructions).currentPosition();
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
      const int32_t copyBytesLocal = input.allocTempLocal();
      const int32_t copyIdxLocal = input.allocTempLocal();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(oldCountLocal));
      if (byteStride != 1u) {
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::PushI32, static_cast<uint64_t>(byteStride));
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI32, 0);
      }
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(copyBytesLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(copyIdxLocal));
      const size_t copyLoopHead = IrLowererFunctionEmitter(instructions).currentPosition();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(copyIdxLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(copyBytesLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
      const size_t copyLoopExit = IrLowererFunctionEmitter(instructions).currentPosition();
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(newDataLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(copyIdxLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(oldDataLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(copyIdxLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadWidth, static_cast<uint64_t>(IrForeignValueKind::U8));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreWidth, static_cast<uint64_t>(IrForeignValueKind::U8));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(copyIdxLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI32, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(copyIdxLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::Jump, static_cast<uint64_t>(copyLoopHead));
      patchJumpToHere(instructions, copyLoopExit);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(oldDataLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::HeapFree, 0);
      patchJumpToHere(instructions, skipFreeJump);
    } else {
      emitFieldLoad(valuesPtrLocal, 3);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
      if (elemSlotCountForBuffer > 1) {
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::PushI32, static_cast<uint64_t>(elemSlotCountForBuffer));
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI32, 0);
      }
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::HeapRealloc, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(newDataLocal));
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dataFieldAddrLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(newDataLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    emitFieldStoreFromLocal(valuesPtrLocal, 2, capacityLocal);
    // The record owns the buffer it grew into: an empty `vector<T>()` of struct or vector
    // elements starts without one, and a struct field holding it frees it only when it owns it.
    const int32_t ownsDataLocal = input.allocTempLocal();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ownsDataLocal));
    emitFieldStoreFromLocal(valuesPtrLocal, 4, ownsDataLocal);
  };

  const int32_t valuesPtrLocal = input.allocTempLocal();
  if (!input.emitExpr(*valuesArg, localsIn)) {
    return VectorMutationStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(valuesPtrLocal));

  const int32_t payloadLocal = input.allocTempLocal();
  if (pushesResultOkSum) {
    const std::optional<bool> emittedOkSum =
        input.emitResultOkArgument(*payloadArg, targetInfo.elementTypeText, localsIn);
    if (!emittedOkSum.has_value()) {
      errorOut = "vector push requires a stdlib Result element for Result.ok";
      return VectorMutationStatementEmitResult::Error;
    }
    if (!*emittedOkSum) {
      return VectorMutationStatementEmitResult::Error;
    }
  } else if (!input.emitExpr(*payloadArg, localsIn)) {
    return VectorMutationStatementEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(payloadLocal));
  // A named struct pushed into the vector is moved into it (`push` takes `[T move]`): the vector now owns what the
  // name owned, so the name must not destroy it again at the end of its scope.
  if (helperName == "push" && elemSlotCountForBuffer > 1 &&
      payloadArg->kind() == HirExprKind::Name) {
    emitReleaseDropFlag(localsIn, payloadArg->name(), [&](IrOpcode op, uint64_t imm) {
      IrLowererFunctionEmitter(instructions).emit(op, imm);
    });
  }

  const int32_t countLocal = input.allocTempLocal();
  const int32_t capacityLocal = input.allocTempLocal();
  emitVectorShapeChecks(valuesPtrLocal, countLocal, capacityLocal);

  if (helperName == "reserve") {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
    emitTrapIfStackTrue(input.emitVectorReserveNegative);

    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1073741823);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
    emitTrapIfStackTrue(input.emitVectorReserveExceeded);

    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
    const size_t skipGrowJump = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    emitReallocDataToCapacity(valuesPtrLocal, payloadLocal);
    patchJumpToHere(instructions, skipGrowJump);
    return VectorMutationStatementEmitResult::Emitted;
  }

  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI32, 0);
  const size_t skipGrowJump = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);

  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 536870911);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGtI32, 0);
  emitTrapIfStackTrue(input.emitVectorCapacityExceeded);

  const int32_t nextCapacityLocal = input.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI32, 0);
  const size_t useDoubleJump = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(nextCapacityLocal));
  const size_t afterNextCapacityJump = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
  patchJumpToHere(instructions, useDoubleJump);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI32, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(nextCapacityLocal));
  patchJumpToHere(instructions, afterNextCapacityJump);
  // A struct or vector payload is read through its address, which may lie in this vector's own
  // buffer (`a.push(a[0i32])`): growing moves the buffer, so such an address is moved with it.
  int32_t oldDataLocal = -1;
  if (elemSlotCountForBuffer > 1) {
    oldDataLocal = input.allocTempLocal();
    emitFieldLoad(valuesPtrLocal, 3);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(oldDataLocal));
  }
  emitReallocDataToCapacity(valuesPtrLocal, nextCapacityLocal);
  if (oldDataLocal >= 0) {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(oldDataLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGeU64, 0);
    const size_t belowJump = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(oldDataLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI32, static_cast<uint64_t>(elemSlotCountForBuffer * IrSlotBytesI32));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI32, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtU64, 0);
    const size_t aboveJump = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    emitFieldLoad(valuesPtrLocal, 3);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(oldDataLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SubI64, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(payloadLocal));
    patchJumpToHere(instructions, belowJump);
    patchJumpToHere(instructions, aboveJump);
  }
  patchJumpToHere(instructions, skipGrowJump);

  if (elemCLayout != nullptr) {
    const int32_t targetAddrLocal = input.allocTempLocal();
    emitFieldLoad(valuesPtrLocal, 3);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI32, static_cast<uint64_t>(elemCLayout->sizeBytes));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI32, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(targetAddrLocal));
    CLayoutValue cLayoutSource;
    if (resolveCLayoutStructValue(*payloadArg, localsIn, cLayoutSource)) {
      uint32_t done = 0;
      while (done < elemCLayout->sizeBytes) {
        const uint32_t left = elemCLayout->sizeBytes - done;
        const IrForeignValueKind kind = left >= 8   ? IrForeignValueKind::U64
                                        : left >= 4 ? IrForeignValueKind::U32
                                        : left >= 2 ? IrForeignValueKind::U16
                                                    : IrForeignValueKind::U8;
        const uint32_t width = left >= 8 ? 8u : left >= 4 ? 4u : left >= 2 ? 2u : 1u;
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(targetAddrLocal));
        if (done != 0) {
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, done);
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
        }
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal));
        if (done != 0) {
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, done);
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
        }
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::LoadWidth, static_cast<uint64_t>(kind));
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::StoreWidth, static_cast<uint64_t>(kind));
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
        done += width;
      }
    } else {
      int32_t slotIdx = 1;
      for (const CLayoutField &field : elemCLayout->fields) {
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(targetAddrLocal));
        if (field.offsetBytes != 0) {
          IrLowererFunctionEmitter(instructions)
              .emit(IrOpcode::PushI64, static_cast<uint64_t>(field.offsetBytes));
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
        }
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal));
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::PushI64, static_cast<uint64_t>(slotIdx) * IrSlotBytes);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::StoreWidth, static_cast<uint64_t>(field.kind));
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
        slotIdx += 1;
      }
    }
  } else if (elemSlotCountForBuffer > 1) {
    const int32_t targetAddrLocal = input.allocTempLocal();
    emitFieldLoad(valuesPtrLocal, 3);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI32, static_cast<uint64_t>(elemSlotCountForBuffer * IrSlotBytesI32));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI32, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(targetAddrLocal));
    emitStructCopyFromPtrs(
        instructions, targetAddrLocal, payloadLocal, elemSlotCountForBuffer, input.allocTempLocal);
    // A builtin vector element of a builtin vector takes over a fresh vector, `move(x)` or a
    // named owner (moved above); from any other place (a view, a field, an element) it gets a
    // buffer of its own.
    std::string elementBase;
    std::string elementArg;
    const bool nestedBuiltinVector =
        helperName == "push" && elemSlotCountForBuffer == 5 &&
        !targetInfo.elementTypeText.empty() &&
        splitTemplateTypeName(
            trimTemplateTypeText(targetInfo.elementTypeText), elementBase, elementArg) &&
        isBuiltinCollectionTypeName(trimTemplateTypeText(elementBase), "vector");
    if (!nestedBuiltinVector && helperName == "push" && input.emitPushedStructCopy) {
      // A struct pushed from a place (an element, a field, a borrowed parameter) is copied the way
      // a binding initialized from it is, so the vector and the place each own their resources; a
      // temporary or a named owner (moved above) is taken over.
      std::string payloadStructPath;
      if (input.inferStructExprPath) {
        payloadStructPath = input.inferStructExprPath(*payloadArg, localsIn);
      }
      bool takesOver =
          isSimpleCallName(*payloadArg, "move") || pushesResultOkSum ||
          (input.isTemporaryStructSource && input.isTemporaryStructSource(*payloadArg, localsIn));
      if (payloadArg->kind() == HirExprKind::Name) {
        const auto payloadIt = localsIn.find(payloadArg->name());
        takesOver = payloadIt != localsIn.end() && payloadIt->second.dropFlagLocal >= 0;
      }
      if (!takesOver && !payloadStructPath.empty() &&
          !input.emitPushedStructCopy(targetAddrLocal, payloadLocal, payloadStructPath, localsIn)) {
        if (errorOut.empty()) {
          errorOut = "native backend cannot copy pushed struct element: " + payloadStructPath;
        }
        return VectorMutationStatementEmitResult::Error;
      }
    }
    if (nestedBuiltinVector) {
      bool takesOver =
          isSimpleCallName(*payloadArg, "move") ||
          isFreshBuiltinVectorExpr(*payloadArg,
                                   makeCallOrMethodResolver(input.resolveDefinitionCall,
                                                            input.resolveMethodCallDefinition,
                                                            localsIn));
      if (payloadArg->kind() == HirExprKind::Name) {
        const auto payloadIt = localsIn.find(payloadArg->name());
        takesOver = payloadIt != localsIn.end() && payloadIt->second.dropFlagLocal >= 0;
      }
      if (!takesOver &&
          (!input.emitPushedVectorCopy || !input.emitPushedVectorCopy(targetAddrLocal,
                                                                      payloadLocal,
                                                                      targetInfo.elementTypeText,
                                                                      stmt.namespacePrefix(),
                                                                      localsIn))) {
        if (errorOut.empty()) {
          errorOut =
              "native backend cannot copy pushed vector element: " + targetInfo.elementTypeText;
        }
        return VectorMutationStatementEmitResult::Error;
      }
    }
  } else {
    emitFieldLoad(valuesPtrLocal, 3);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    const bool packedBytes = isPackedByteVectorTarget(targetInfo);
    if (!packedBytes) {
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, IrSlotBytesI32);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI32, 0);
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(packedBytes ? IrOpcode::StoreU8 : IrOpcode::StoreIndirect, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  }

  emitFieldAddress(valuesPtrLocal, 1);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI32, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  return VectorMutationStatementEmitResult::Emitted;
}

} // namespace

bool runLowerStatementsCallsStep(const LowerStatementsCallsStepInput &input,
                                 const HirExprView &stmt,
                                 const LocalMap &localsIn,
                                 std::string &errorOut) {
  if (!input.inferExprKind) {
    errorOut = "native backend missing statements/calls step dependency: inferExprKind";
    return false;
  }
  if (!input.emitExpr) {
    errorOut = "native backend missing statements/calls step dependency: emitExpr";
    return false;
  }
  if (!input.allocTempLocal) {
    errorOut = "native backend missing statements/calls step dependency: allocTempLocal";
    return false;
  }
  if (!input.resolveExprPath) {
    errorOut = "native backend missing statements/calls step dependency: resolveExprPath";
    return false;
  }
  if (!input.findDefinitionByPath) {
    errorOut = "native backend missing statements/calls step dependency: findDefinitionByPath";
    return false;
  }
  if (!input.isArrayCountCall) {
    errorOut = "native backend missing statements/calls step dependency: isArrayCountCall";
    return false;
  }
  if (!input.isStringCountCall) {
    errorOut = "native backend missing statements/calls step dependency: isStringCountCall";
    return false;
  }
  if (!input.isVectorCapacityCall) {
    errorOut = "native backend missing statements/calls step dependency: isVectorCapacityCall";
    return false;
  }
  if (!input.resolveMethodCallDefinition) {
    errorOut = "native backend missing statements/calls step dependency: resolveMethodCallDefinition";
    return false;
  }
  if (!input.resolveDefinitionCall) {
    errorOut = "native backend missing statements/calls step dependency: resolveDefinitionCall";
    return false;
  }
  if (!input.getReturnInfo) {
    errorOut = "native backend missing statements/calls step dependency: getReturnInfo";
    return false;
  }
  if (!input.emitInlineDefinitionCall) {
    errorOut = "native backend missing statements/calls step dependency: emitInlineDefinitionCall";
    return false;
  }
  if (!input.emitArrayIndexOutOfBounds) {
    errorOut = "native backend missing statements/calls step dependency: emitArrayIndexOutOfBounds";
    return false;
  }
  if (input.instructions == nullptr) {
    errorOut = "native backend missing statements/calls step dependency: instructions";
    return false;
  }

  auto &instructions = *input.instructions;
  const auto bufferStoreResult = tryEmitBufferStoreStatement(
      stmt,
      localsIn,
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return input.inferExprKind(valueExpr, valueLocals);
      },
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return input.emitExpr(valueExpr, valueLocals);
      },
      [&]() { return input.allocTempLocal(); },
      instructions,
      errorOut);
  if (bufferStoreResult == BufferStoreStatementEmitResult::Error) {
    return false;
  }
  if (bufferStoreResult == BufferStoreStatementEmitResult::Emitted) {
    return true;
  }

  const auto atomicAddResult = tryEmitAtomicAddStatement(
      stmt,
      localsIn,
      [&](const HirExprView &v, const LocalMap &m) { return input.inferExprKind(v, m); },
      [&](const HirExprView &v, const LocalMap &m) { return input.emitExpr(v, m); },
      [&]() { return input.allocTempLocal(); },
      instructions,
      errorOut);
  if (atomicAddResult == AtomicAddStatementEmitResult::Error)
    return false;
  if (atomicAddResult == AtomicAddStatementEmitResult::Emitted)
    return true;

  const auto accelRtResult = tryEmitAccelIntersectTrianglesStatement(
      stmt, localsIn, input.inferExprKind, input.emitExpr, instructions, errorOut);
  if (accelRtResult != AtomicAddStatementEmitResult::NotMatched)
    return accelRtResult == AtomicAddStatementEmitResult::Emitted;

  const auto dispatchResult = tryEmitDispatchStatement(
      stmt,
      localsIn,
      [&](const HirExprView &valueExpr) { return input.resolveExprPath(valueExpr); },
      [&](const std::string &path) { return input.findDefinitionByPath(path); },
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return input.inferExprKind(valueExpr, valueLocals);
      },
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return input.emitExpr(valueExpr, valueLocals);
      },
      [&]() { return input.allocTempLocal(); },
      [&](const HirExprView &callExpr,
          const HirDefinitionView &callee,
          const LocalMap &callLocals,
          bool expectValue) {
        return input.emitInlineDefinitionCall(callExpr, callee, callLocals, expectValue);
      },
      instructions,
      errorOut);
  if (dispatchResult == DispatchStatementEmitResult::Error) {
    return false;
  }
  if (dispatchResult == DispatchStatementEmitResult::Emitted) {
    return true;
  }

  const auto vectorMutationResult = tryEmitCanonicalVectorMutationStatement(
      input, stmt, localsIn, instructions, errorOut);
  if (vectorMutationResult == VectorMutationStatementEmitResult::Error) {
    return false;
  }
  if (vectorMutationResult == VectorMutationStatementEmitResult::Emitted) {
    return true;
  }

  const auto directCallResult = tryEmitDirectCallStatement(
      stmt,
      localsIn,
      [&](const HirExprView &callExpr, const LocalMap &callLocals) {
        return input.isArrayCountCall(callExpr, callLocals);
      },
      [&](const HirExprView &callExpr, const LocalMap &callLocals) {
        return input.isStringCountCall(callExpr, callLocals);
      },
      [&](const HirExprView &callExpr, const LocalMap &callLocals) {
        return input.isVectorCapacityCall(callExpr, callLocals);
      },
      [&](const HirExprView &callExpr, const LocalMap &callLocals) {
        return input.emitExpr(callExpr, callLocals);
      },
      [&](const HirExprView &callExpr, const LocalMap &callLocals) {
        return input.resolveMethodCallDefinition(callExpr, callLocals);
      },
      [&](const HirExprView &callExpr) { return input.resolveDefinitionCall(callExpr); },
      [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
        return input.getReturnInfo(definitionPath, returnInfo);
      },
      [&](const HirExprView &callExpr,
          const HirDefinitionView &callee,
          const LocalMap &callLocals,
          bool expectValue) {
        return input.emitInlineDefinitionCall(callExpr, callee, callLocals, expectValue);
      },
      [&]() { input.emitArrayIndexOutOfBounds(); },
      instructions,
      errorOut);
  if (directCallResult == DirectCallStatementEmitResult::Error) {
    return false;
  }
  if (directCallResult == DirectCallStatementEmitResult::Emitted) {
    return true;
  }

  const auto assignOrExprResult = emitAssignOrExprStatementWithPop(
      stmt,
      localsIn,
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return input.emitExpr(valueExpr, valueLocals);
      },
      instructions);
  if (assignOrExprResult == AssignOrExprStatementEmitResult::Error) {
    return false;
  }
  return true;
}

} // namespace primec::ir_lowerer
