#include "primec/ir_lowerer/IrLowererLowerStatementsCallsStep.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string_view>

#include "primec/ir_lowerer/IrLowererCallHelpers.h"
#include "primec/ir_lowerer/IrLowererFlowHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

namespace {

enum class VectorMutationStatementEmitResult {
  NotMatched,
  Emitted,
  Error,
};

bool isNamedArgument(const Expr &expr, size_t index, std::string_view name) {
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

FoldedReserveCapacity foldReserveCapacityExpr(const Expr &expr) {
  FoldedReserveCapacity result;
  if (expr.kind() == Expr::Kind::Literal) {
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
  if (expr.kind() != Expr::Kind::Call || !getBuiltinOperatorName(expr, builtin)) {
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

std::string resolveDirectHelperPath(const Expr &callExpr) {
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

bool resolveVectorMutationHelperName(const SemanticProgram *semanticProgram,
                                     const Expr &stmt,
                                     std::string &helperNameOut,
                                     bool &isSemanticMatchOut) {
  helperNameOut.clear();
  isSemanticMatchOut = false;
  if (resolvePublishedSemanticStdlibSurfaceMemberName(
          semanticProgram,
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

bool selectVectorMutationArgs(const Expr &stmt,
                              std::string_view helperName,
                              const Expr *&valuesArgOut,
                              const Expr *&payloadArgOut) {
  valuesArgOut = nullptr;
  payloadArgOut = nullptr;
  if (stmt.isMethodCall) {
    if (stmt.args().size() != 2) {
      return false;
    }
    valuesArgOut = &stmt.args()[0];
    payloadArgOut = &stmt.args()[1];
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
      valuesArgOut = &stmt.args()[index];
      continue;
    }
    if (isNamedArgument(stmt, index, payloadName)) {
      if (payloadArgOut != nullptr) {
        return false;
      }
      payloadArgOut = &stmt.args()[index];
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
      valuesArgOut = &stmt.args()[index];
    } else if (positionalIndex <= 1 && payloadArgOut == nullptr) {
      payloadArgOut = &stmt.args()[index];
    } else {
      return false;
    }
    ++positionalIndex;
  }

  return valuesArgOut != nullptr && payloadArgOut != nullptr;
}

VectorMutationStatementEmitResult tryEmitCanonicalVectorMutationStatement(
    const LowerStatementsCallsStepInput &input,
    const Expr &stmt,
    const LocalMap &localsIn,
    std::vector<IrInstruction> &instructions,
    std::string &errorOut) {
  if (stmt.kind() != Expr::Kind::Call || stmt.hasBodyArguments || !stmt.bodyArguments().empty() ||
      input.semanticProgram == nullptr || !input.emitVectorCapacityExceeded ||
      !input.emitVectorReserveNegative || !input.emitVectorReserveExceeded) {
    return VectorMutationStatementEmitResult::NotMatched;
  }

  std::string helperName;
  bool isSemanticMatch = false;
  if (!resolveVectorMutationHelperName(
          input.semanticProgram, stmt, helperName, isSemanticMatch)) {
    return VectorMutationStatementEmitResult::NotMatched;
  }

  if (isVectorNoPayloadHelperName(helperName)) {
    if (stmt.args().size() != 1) {
      return VectorMutationStatementEmitResult::NotMatched;
    }
    const Expr *valuesArg = &stmt.args()[0];
    const ArrayVectorAccessTargetInfo targetInfo =
        resolveArrayVectorAccessTargetInfo(*valuesArg,
                                           localsIn,
                                           {},
                                           input.semanticProgram,
                                           input.semanticIndex);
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
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(valuesPtrLocal)});
    // Points `elementPtrLocal` at the element `indexLocal` of the vector's buffer.
    auto emitElementPointer = [&](int32_t indexLocal, int32_t elementPtrLocal) {
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal)});
      instructions.push_back({IrOpcode::PushI64, 3 * IrSlotBytes});
      instructions.push_back({IrOpcode::AddI64, 0});
      instructions.push_back({IrOpcode::LoadIndirect, 0});
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal)});
      instructions.push_back(
          {IrOpcode::PushI32, static_cast<uint64_t>(elementSlots * IrSlotBytesI32)});
      instructions.push_back({IrOpcode::MulI32, 0});
      instructions.push_back({IrOpcode::AddI64, 0});
      instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(elementPtrLocal)});
    };

    if (helperName == "clear" && !droppedElementStructPath.empty()) {
      // for (index = 0; index < count; ++index) destroy(data[index]); then count = 0
      const int32_t countLocal = input.allocTempLocal();
      const int32_t indexLocal = input.allocTempLocal();
      const int32_t elementPtrLocal = input.allocTempLocal();
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal)});
      instructions.push_back({IrOpcode::PushI64, IrSlotBytes});
      instructions.push_back({IrOpcode::AddI64, 0});
      instructions.push_back({IrOpcode::LoadIndirect, 0});
      instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal)});
      instructions.push_back({IrOpcode::PushI32, 0});
      instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal)});
      const size_t loopStart = instructions.size();
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal)});
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
      instructions.push_back({IrOpcode::CmpLtI32, 0});
      const size_t loopExit = instructions.size();
      instructions.push_back({IrOpcode::JumpIfZero, 0});
      emitElementPointer(indexLocal, elementPtrLocal);
      if (!input.emitStructDestroyFromPtr(elementPtrLocal, droppedElementStructPath, localsIn)) {
        return VectorMutationStatementEmitResult::Error;
      }
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal)});
      instructions.push_back({IrOpcode::PushI32, 1});
      instructions.push_back({IrOpcode::AddI32, 0});
      instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal)});
      instructions.push_back({IrOpcode::Jump, static_cast<uint64_t>(loopStart)});
      instructions[loopExit].imm = static_cast<uint64_t>(instructions.size());
    }

    if (helperName == "clear") {
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal)});
      instructions.push_back({IrOpcode::PushI64, IrSlotBytes});
      instructions.push_back({IrOpcode::AddI64, 0});
      instructions.push_back({IrOpcode::PushI32, 0});
      instructions.push_back({IrOpcode::StoreIndirect, 0});
      instructions.push_back({IrOpcode::Pop, 0});
      return VectorMutationStatementEmitResult::Emitted;
    }

    // pop: trap if empty, then decrement count
    if (!input.emitVectorPopOnEmpty) {
      return VectorMutationStatementEmitResult::NotMatched;
    }
    const int32_t countLocal = input.allocTempLocal();
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal)});
    instructions.push_back({IrOpcode::PushI64, IrSlotBytes});
    instructions.push_back({IrOpcode::AddI64, 0});
    instructions.push_back({IrOpcode::LoadIndirect, 0});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal)});

    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
    instructions.push_back({IrOpcode::PushI32, 0});
    instructions.push_back({IrOpcode::CmpEqI32, 0});
    const size_t okJump = instructions.size();
    instructions.push_back({IrOpcode::JumpIfZero, 0});
    input.emitVectorPopOnEmpty();
    instructions[okJump].imm = static_cast<uint64_t>(instructions.size());

    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal)});
    instructions.push_back({IrOpcode::PushI64, IrSlotBytes});
    instructions.push_back({IrOpcode::AddI64, 0});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
    instructions.push_back({IrOpcode::PushI32, 1});
    instructions.push_back({IrOpcode::SubI32, 0});
    instructions.push_back({IrOpcode::StoreIndirect, 0});
    instructions.push_back({IrOpcode::Pop, 0});
    if (!droppedElementStructPath.empty()) {
      // The popped element is the one past the new count.
      const int32_t lastIndexLocal = input.allocTempLocal();
      const int32_t elementPtrLocal = input.allocTempLocal();
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
      instructions.push_back({IrOpcode::PushI32, 1});
      instructions.push_back({IrOpcode::SubI32, 0});
      instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(lastIndexLocal)});
      emitElementPointer(lastIndexLocal, elementPtrLocal);
      if (!input.emitStructDestroyFromPtr(elementPtrLocal, droppedElementStructPath, localsIn)) {
        return VectorMutationStatementEmitResult::Error;
      }
    }
    return VectorMutationStatementEmitResult::Emitted;
  }

  const Expr *valuesArg = nullptr;
  const Expr *payloadArg = nullptr;
  if (!selectVectorMutationArgs(stmt, helperName, valuesArg, payloadArg) ||
      valuesArg == nullptr || payloadArg == nullptr) {
    return VectorMutationStatementEmitResult::NotMatched;
  }

  const ArrayVectorAccessTargetInfo targetInfo =
      resolveArrayVectorAccessTargetInfo(*valuesArg,
                                         localsIn,
                                         {},
                                         input.semanticProgram,
                                         input.semanticIndex);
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
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(valuesPtrLocal)});
    if (slotOffset != 0) {
      instructions.push_back({IrOpcode::PushI64, static_cast<uint64_t>(slotOffset) * IrSlotBytes});
      instructions.push_back({IrOpcode::AddI64, 0});
    }
  };
  auto emitFieldLoad = [&](int32_t valuesPtrLocal, int32_t slotOffset) {
    emitFieldAddress(valuesPtrLocal, slotOffset);
    instructions.push_back({IrOpcode::LoadIndirect, 0});
  };
  auto emitFieldStoreFromLocal = [&](int32_t valuesPtrLocal,
                                     int32_t slotOffset,
                                     int32_t sourceLocal) {
    emitFieldAddress(valuesPtrLocal, slotOffset);
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(sourceLocal)});
    instructions.push_back({IrOpcode::StoreIndirect, 0});
    instructions.push_back({IrOpcode::Pop, 0});
  };
  auto emitTrapIfStackTrue = [&](const std::function<void()> &emitTrap) {
    const size_t okJump = instructions.size();
    instructions.push_back({IrOpcode::JumpIfZero, 0});
    emitTrap();
    instructions[okJump].imm = static_cast<uint64_t>(instructions.size());
  };
  auto emitVectorShapeChecks = [&](int32_t valuesPtrLocal,
                                   int32_t countLocal,
                                   int32_t capacityLocal) {
    emitFieldLoad(valuesPtrLocal, 1);
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal)});
    emitFieldLoad(valuesPtrLocal, 2);
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(capacityLocal)});

    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
    instructions.push_back({IrOpcode::PushI32, 0});
    instructions.push_back({IrOpcode::CmpLtI32, 0});
    emitTrapIfStackTrue(input.emitArrayIndexOutOfBounds);

    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal)});
    instructions.push_back({IrOpcode::PushI32, 0});
    instructions.push_back({IrOpcode::CmpLtI32, 0});
    emitTrapIfStackTrue(input.emitVectorReserveNegative);

    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal)});
    instructions.push_back({IrOpcode::CmpGtI32, 0});
    emitTrapIfStackTrue(input.emitVectorCapacityExceeded);

    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal)});
    instructions.push_back({IrOpcode::PushI32, 1073741823});
    instructions.push_back({IrOpcode::CmpGtI32, 0});
    emitTrapIfStackTrue(input.emitVectorCapacityExceeded);
  };
  auto emitReallocDataToCapacity = [&](int32_t valuesPtrLocal, int32_t capacityLocal) {
    const int32_t dataFieldAddrLocal = input.allocTempLocal();
    emitFieldAddress(valuesPtrLocal, 3);
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(dataFieldAddrLocal)});
    emitFieldLoad(valuesPtrLocal, 3);
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal)});
    if (elemSlotCountForBuffer > 1) {
      instructions.push_back({IrOpcode::PushI32, static_cast<uint64_t>(elemSlotCountForBuffer)});
      instructions.push_back({IrOpcode::MulI32, 0});
    }
    instructions.push_back({IrOpcode::HeapRealloc, 0});
    const int32_t newDataLocal = input.allocTempLocal();
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(newDataLocal)});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(dataFieldAddrLocal)});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(newDataLocal)});
    instructions.push_back({IrOpcode::StoreIndirect, 0});
    instructions.push_back({IrOpcode::Pop, 0});
    emitFieldStoreFromLocal(valuesPtrLocal, 2, capacityLocal);
    // The record owns the buffer it grew into: an empty `vector<T>()` of struct or vector
    // elements starts without one, and a struct field holding it frees it only when it owns it.
    const int32_t ownsDataLocal = input.allocTempLocal();
    instructions.push_back({IrOpcode::PushI32, 1});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ownsDataLocal)});
    emitFieldStoreFromLocal(valuesPtrLocal, 4, ownsDataLocal);
  };

  const int32_t valuesPtrLocal = input.allocTempLocal();
  if (!input.emitExpr(*valuesArg, localsIn)) {
    return VectorMutationStatementEmitResult::Error;
  }
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(valuesPtrLocal)});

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
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(payloadLocal)});
  // A named struct pushed into the vector is moved into it (`push` takes `[T move]`): the vector now owns what the
  // name owned, so the name must not destroy it again at the end of its scope.
  if (helperName == "push" && elemSlotCountForBuffer > 1 &&
      payloadArg->kind() == Expr::Kind::Name) {
    emitReleaseDropFlag(localsIn, payloadArg->name(), [&](IrOpcode op, uint64_t imm) {
      instructions.push_back({op, imm});
    });
  }

  const int32_t countLocal = input.allocTempLocal();
  const int32_t capacityLocal = input.allocTempLocal();
  emitVectorShapeChecks(valuesPtrLocal, countLocal, capacityLocal);

  if (helperName == "reserve") {
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal)});
    instructions.push_back({IrOpcode::PushI32, 0});
    instructions.push_back({IrOpcode::CmpLtI32, 0});
    emitTrapIfStackTrue(input.emitVectorReserveNegative);

    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal)});
    instructions.push_back({IrOpcode::PushI32, 1073741823});
    instructions.push_back({IrOpcode::CmpGtI32, 0});
    emitTrapIfStackTrue(input.emitVectorReserveExceeded);

    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal)});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal)});
    instructions.push_back({IrOpcode::CmpGtI32, 0});
    const size_t skipGrowJump = instructions.size();
    instructions.push_back({IrOpcode::JumpIfZero, 0});
    emitReallocDataToCapacity(valuesPtrLocal, payloadLocal);
    instructions[skipGrowJump].imm = static_cast<uint64_t>(instructions.size());
    return VectorMutationStatementEmitResult::Emitted;
  }

  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal)});
  instructions.push_back({IrOpcode::CmpEqI32, 0});
  const size_t skipGrowJump = instructions.size();
  instructions.push_back({IrOpcode::JumpIfZero, 0});

  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal)});
  instructions.push_back({IrOpcode::PushI32, 536870911});
  instructions.push_back({IrOpcode::CmpGtI32, 0});
  emitTrapIfStackTrue(input.emitVectorCapacityExceeded);

  const int32_t nextCapacityLocal = input.allocTempLocal();
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal)});
  instructions.push_back({IrOpcode::PushI32, 0});
  instructions.push_back({IrOpcode::CmpEqI32, 0});
  const size_t useDoubleJump = instructions.size();
  instructions.push_back({IrOpcode::JumpIfZero, 0});
  instructions.push_back({IrOpcode::PushI32, 1});
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(nextCapacityLocal)});
  const size_t afterNextCapacityJump = instructions.size();
  instructions.push_back({IrOpcode::Jump, 0});
  instructions[useDoubleJump].imm = static_cast<uint64_t>(instructions.size());
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal)});
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal)});
  instructions.push_back({IrOpcode::AddI32, 0});
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(nextCapacityLocal)});
  instructions[afterNextCapacityJump].imm = static_cast<uint64_t>(instructions.size());
  // A struct or vector payload is read through its address, which may lie in this vector's own
  // buffer (`a.push(a[0i32])`): growing moves the buffer, so such an address is moved with it.
  int32_t oldDataLocal = -1;
  if (elemSlotCountForBuffer > 1) {
    oldDataLocal = input.allocTempLocal();
    emitFieldLoad(valuesPtrLocal, 3);
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(oldDataLocal)});
  }
  emitReallocDataToCapacity(valuesPtrLocal, nextCapacityLocal);
  if (oldDataLocal >= 0) {
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal)});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(oldDataLocal)});
    instructions.push_back({IrOpcode::CmpGeU64, 0});
    const size_t belowJump = instructions.size();
    instructions.push_back({IrOpcode::JumpIfZero, 0});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal)});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(oldDataLocal)});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
    instructions.push_back(
        {IrOpcode::PushI32, static_cast<uint64_t>(elemSlotCountForBuffer * IrSlotBytesI32)});
    instructions.push_back({IrOpcode::MulI32, 0});
    instructions.push_back({IrOpcode::AddI64, 0});
    instructions.push_back({IrOpcode::CmpLtU64, 0});
    const size_t aboveJump = instructions.size();
    instructions.push_back({IrOpcode::JumpIfZero, 0});
    emitFieldLoad(valuesPtrLocal, 3);
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal)});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(oldDataLocal)});
    instructions.push_back({IrOpcode::SubI64, 0});
    instructions.push_back({IrOpcode::AddI64, 0});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(payloadLocal)});
    instructions[belowJump].imm = static_cast<uint64_t>(instructions.size());
    instructions[aboveJump].imm = static_cast<uint64_t>(instructions.size());
  }
  instructions[skipGrowJump].imm = static_cast<uint64_t>(instructions.size());

  if (elemSlotCountForBuffer > 1) {
    const int32_t targetAddrLocal = input.allocTempLocal();
    emitFieldLoad(valuesPtrLocal, 3);
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
    instructions.push_back({IrOpcode::PushI32, static_cast<uint64_t>(elemSlotCountForBuffer * IrSlotBytesI32)});
    instructions.push_back({IrOpcode::MulI32, 0});
    instructions.push_back({IrOpcode::AddI64, 0});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(targetAddrLocal)});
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
      if (payloadArg->kind() == Expr::Kind::Name) {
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
      if (payloadArg->kind() == Expr::Kind::Name) {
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
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
    const bool packedBytes = isPackedByteVectorTarget(targetInfo);
    if (!packedBytes) {
      instructions.push_back({IrOpcode::PushI32, IrSlotBytesI32});
      instructions.push_back({IrOpcode::MulI32, 0});
    }
    instructions.push_back({IrOpcode::AddI64, 0});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal)});
    instructions.push_back({packedBytes ? IrOpcode::StoreU8 : IrOpcode::StoreIndirect, 0});
    instructions.push_back({IrOpcode::Pop, 0});
  }

  emitFieldAddress(valuesPtrLocal, 1);
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
  instructions.push_back({IrOpcode::PushI32, 1});
  instructions.push_back({IrOpcode::AddI32, 0});
  instructions.push_back({IrOpcode::StoreIndirect, 0});
  instructions.push_back({IrOpcode::Pop, 0});
  return VectorMutationStatementEmitResult::Emitted;
}

} // namespace

bool runLowerStatementsCallsStep(const LowerStatementsCallsStepInput &input,
                                 const Expr &stmt,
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
      [&](const Expr &valueExpr, const LocalMap &valueLocals) { return input.inferExprKind(valueExpr, valueLocals); },
      [&](const Expr &valueExpr, const LocalMap &valueLocals) { return input.emitExpr(valueExpr, valueLocals); },
      [&]() { return input.allocTempLocal(); },
      instructions,
      errorOut,
      input.semanticProgram,
      input.semanticIndex);
  if (bufferStoreResult == BufferStoreStatementEmitResult::Error) {
    return false;
  }
  if (bufferStoreResult == BufferStoreStatementEmitResult::Emitted) {
    return true;
  }

  const auto dispatchResult = tryEmitDispatchStatement(
      stmt,
      localsIn,
      [&](const Expr &valueExpr) { return input.resolveExprPath(valueExpr); },
      [&](const std::string &path) { return input.findDefinitionByPath(path); },
      [&](const Expr &valueExpr, const LocalMap &valueLocals) { return input.inferExprKind(valueExpr, valueLocals); },
      [&](const Expr &valueExpr, const LocalMap &valueLocals) { return input.emitExpr(valueExpr, valueLocals); },
      [&]() { return input.allocTempLocal(); },
      [&](const Expr &callExpr, const Definition &callee, const LocalMap &callLocals, bool expectValue) {
        return input.emitInlineDefinitionCall(callExpr, callee, callLocals, expectValue);
      },
      instructions,
      errorOut,
      input.semanticProgram,
      input.semanticIndex);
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
      [&](const Expr &callExpr, const LocalMap &callLocals) { return input.isArrayCountCall(callExpr, callLocals); },
      [&](const Expr &callExpr, const LocalMap &callLocals) { return input.isStringCountCall(callExpr, callLocals); },
      [&](const Expr &callExpr, const LocalMap &callLocals) { return input.isVectorCapacityCall(callExpr, callLocals); },
      [&](const Expr &callExpr, const LocalMap &callLocals) { return input.emitExpr(callExpr, callLocals); },
      [&](const Expr &callExpr, const LocalMap &callLocals) {
        return input.resolveMethodCallDefinition(callExpr, callLocals);
      },
      [&](const Expr &callExpr) { return input.resolveDefinitionCall(callExpr); },
      [&](const std::string &definitionPath, ReturnInfo &returnInfo) { return input.getReturnInfo(definitionPath, returnInfo); },
      [&](const Expr &callExpr, const Definition &callee, const LocalMap &callLocals, bool expectValue) {
        return input.emitInlineDefinitionCall(callExpr, callee, callLocals, expectValue);
      },
      [&]() { input.emitArrayIndexOutOfBounds(); },
      instructions,
      errorOut,
      input.semanticProgram,
      input.semanticIndex);
  if (directCallResult == DirectCallStatementEmitResult::Error) {
    return false;
  }
  if (directCallResult == DirectCallStatementEmitResult::Emitted) {
    return true;
  }

  const auto assignOrExprResult = emitAssignOrExprStatementWithPop(
      stmt,
      localsIn,
      [&](const Expr &valueExpr, const LocalMap &valueLocals) { return input.emitExpr(valueExpr, valueLocals); },
      instructions);
  if (assignOrExprResult == AssignOrExprStatementEmitResult::Error) {
    return false;
  }
  return true;
}

} // namespace primec::ir_lowerer
