#include "core/IrLowererFunctionEmitter.h"
#include "operators/IrLowererOperatorComparisonHelpers.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererMadeStructNames.h"

#include "core/IrLowererHelpers.h"

namespace primec::ir_lowerer {

namespace {

// Lowers equal(strA, strB)/not_equal(strA, strB) to the same byte-by-byte
// comparison the stdlib /string/equal helper (stdlib/std/collections/
// equality.prime) implements, so a plain equal()/not_equal() call on two
// strings works everywhere a real .equal() method call already does,
// without requiring an import (this must stay a core, always-available
// capability, matching every other builtin comparison). Each operand is
// evaluated exactly once into a fresh local (mirroring how /string/equal's
// own self/other parameters are each read multiple times without
// re-evaluating the caller's argument expression), then count()/at() are
// re-emitted through the normal `emitExpr` path against synthetic Name
// exprs bound to those locals - this reuses count()/at()'s existing,
// already-correct handling of every string representation (literal,
// parameter, runtime-computed) instead of re-deriving it here.
bool emitStringEqualityComparison(const HirExprView &expr,
                                  const LocalMap &localsIn,
                                  const ExprLocalsPredicateFn &emitExpr,
                                  const Int32ProviderFn &allocTempLocal,
                                  const EmitComparisonToZeroFn &emitCompareToZero,
                                  bool negate,
                                  std::vector<IrInstruction> &instructions) {
  if (!emitExpr(expr.args()[0], localsIn)) {
    return false;
  }
  const int32_t selfLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(selfLocal));

  if (!emitExpr(expr.args()[1], localsIn)) {
    return false;
  }
  const int32_t otherLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(otherLocal));

  LocalMap locals = localsIn;
  LocalInfo stringLocalInfo;
  stringLocalInfo.valueKind = LocalInfo::ValueKind::String;
  stringLocalInfo.stringSource = LocalInfo::StringSource::RuntimeIndex;
  stringLocalInfo.stringIndex = -1;

  const std::string selfName = "__ir_string_eq_self";
  LocalInfo selfInfo = stringLocalInfo;
  selfInfo.index = selfLocal;
  locals[selfName] = selfInfo;

  const std::string otherName = "__ir_string_eq_other";
  LocalInfo otherInfo = stringLocalInfo;
  otherInfo.index = otherLocal;
  locals[otherName] = otherInfo;

  HirBuiltExpr selfNameExpr;
  selfNameExpr.setKind(HirExprKind::Name);
  selfNameExpr.setName(selfName);
  HirBuiltExpr otherNameExpr;
  otherNameExpr.setKind(HirExprKind::Name);
  otherNameExpr.setName(otherName);
  markLowererMadeLocalName(selfNameExpr, locals);
  markLowererMadeLocalName(otherNameExpr, locals);

  auto makeCountExpr = [](const HirExprView &receiver) {
    HirBuiltExpr countExpr;
    countExpr.setKind(HirExprKind::Call);
    countExpr.setName("count");
    countExpr.mutableArgs().push_back(receiver.toExpr());
    countExpr.mutableArgNames().resize(1);
    return countExpr;
  };

  const int32_t limitLocal = allocTempLocal();
  if (!emitExpr(makeCountExpr(selfNameExpr), locals)) {
    return false;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(limitLocal));

  const int32_t resultLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));

  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(limitLocal));
  if (!emitExpr(makeCountExpr(otherNameExpr), locals)) {
    return false;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI32, 0);
  const size_t jumpIfLengthMismatch = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);

  const int32_t indexLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));

  HirBuiltExpr indexNameExpr;
  indexNameExpr.setKind(HirExprKind::Name);
  indexNameExpr.setName("__ir_string_eq_index");
  LocalInfo indexInfo;
  indexInfo.index = indexLocal;
  indexInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals[indexNameExpr.name()] = indexInfo;

  const size_t loopStart = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(limitLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
  const size_t jumpToEndNormal = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);

  auto makeAtExpr = [](const HirExprView &receiver, const HirExprView &index) {
    HirBuiltExpr atExpr;
    atExpr.setKind(HirExprKind::Call);
    atExpr.setName("at");
    atExpr.mutableArgs().push_back(receiver.toExpr());
    atExpr.mutableArgs().push_back(index.toExpr());
    atExpr.mutableArgNames().resize(2);
    return atExpr;
  };

  // A byte of a string is an i32, so the two bytes compare with the i32 inequality directly; no expression kind of
  // the synthetic at() calls is inferred.
  if (!emitExpr(makeAtExpr(selfNameExpr, indexNameExpr), locals) ||
      !emitExpr(makeAtExpr(otherNameExpr, indexNameExpr), locals)) {
    return false;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpNeI32, 0);
  const size_t jumpToContinue = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);

  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
  const size_t jumpToEndFromMismatch = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);

  const size_t continueIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, jumpToContinue, static_cast<uint64_t>(continueIndex));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI32, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, static_cast<uint64_t>(loopStart));

  const size_t lengthMismatchIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, jumpIfLengthMismatch, static_cast<uint64_t>(lengthMismatchIndex));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));

  const size_t endIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, jumpToEndNormal, static_cast<uint64_t>(endIndex));
  patchJumpTarget(instructions, jumpToEndFromMismatch, static_cast<uint64_t>(endIndex));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));

  if (negate) {
    return emitCompareToZero(LocalInfo::ValueKind::Bool, true);
  }
  return true;
}

} // namespace

OperatorComparisonEmitResult
emitComparisonOperatorExpr(const HirExprView &expr,
                           const LocalMap &localsIn,
                           const ExprLocalsPredicateFn &emitExpr,
                           const ExprLocalsValueKindFn &inferExprKind,
                           const ComparisonKindFn &comparisonKind,
                           const EmitComparisonToZeroFn &emitCompareToZero,
                           const Int32ProviderFn &allocTempLocal,
                           std::vector<IrInstruction> &instructions,
                           std::string &error) {
  auto inferConditionKind = [&](const HirExprView &candidate) {
    LocalInfo::ValueKind kind = inferExprKind(candidate, localsIn);
    if (kind != LocalInfo::ValueKind::Unknown) {
      return kind;
    }
    std::string comparisonBuiltin;
    if (getBuiltinComparisonName(candidate, comparisonBuiltin)) {
      return LocalInfo::ValueKind::Bool;
    }
    return kind;
  };

  std::string builtin;
  if (!getBuiltinComparisonName(expr, builtin)) {
    return OperatorComparisonEmitResult::NotHandled;
  }

  if (builtin == "not") {
    if (expr.args().size() != 1) {
      error = "not requires exactly one argument";
      return OperatorComparisonEmitResult::Error;
    }
    if (!emitExpr(expr.args().front(), localsIn)) {
      return OperatorComparisonEmitResult::Error;
    }
    LocalInfo::ValueKind kind = inferConditionKind(expr.args().front());
    if (!emitCompareToZero(kind, true)) {
      return OperatorComparisonEmitResult::Error;
    }
    return OperatorComparisonEmitResult::Handled;
  }

  if (builtin == "and") {
    if (expr.args().size() != 2) {
      error = "and requires exactly two arguments";
      return OperatorComparisonEmitResult::Error;
    }
    if (!emitExpr(expr.args()[0], localsIn)) {
      return OperatorComparisonEmitResult::Error;
    }
    LocalInfo::ValueKind leftKind = inferConditionKind(expr.args()[0]);
    if (!emitCompareToZero(leftKind, false)) {
      return OperatorComparisonEmitResult::Error;
    }
    size_t jumpFalse = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    if (!emitExpr(expr.args()[1], localsIn)) {
      return OperatorComparisonEmitResult::Error;
    }
    LocalInfo::ValueKind rightKind = inferConditionKind(expr.args()[1]);
    if (!emitCompareToZero(rightKind, false)) {
      return OperatorComparisonEmitResult::Error;
    }
    size_t jumpEnd = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
    size_t falseIndex = IrLowererFunctionEmitter(instructions).currentPosition();
    patchJumpTarget(
        instructions, jumpFalse, static_cast<uint64_t>(static_cast<int32_t>(falseIndex)));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
    size_t endIndex = IrLowererFunctionEmitter(instructions).currentPosition();
    patchJumpTarget(instructions, jumpEnd, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
    return OperatorComparisonEmitResult::Handled;
  }

  if (builtin == "or") {
    if (expr.args().size() != 2) {
      error = "or requires exactly two arguments";
      return OperatorComparisonEmitResult::Error;
    }
    if (!emitExpr(expr.args()[0], localsIn)) {
      return OperatorComparisonEmitResult::Error;
    }
    LocalInfo::ValueKind leftKind = inferConditionKind(expr.args()[0]);
    if (!emitCompareToZero(leftKind, false)) {
      return OperatorComparisonEmitResult::Error;
    }
    size_t jumpEval = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
    size_t jumpEnd = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
    size_t evalIndex = IrLowererFunctionEmitter(instructions).currentPosition();
    patchJumpTarget(instructions, jumpEval, static_cast<uint64_t>(static_cast<int32_t>(evalIndex)));
    if (!emitExpr(expr.args()[1], localsIn)) {
      return OperatorComparisonEmitResult::Error;
    }
    LocalInfo::ValueKind rightKind = inferConditionKind(expr.args()[1]);
    if (!emitCompareToZero(rightKind, false)) {
      return OperatorComparisonEmitResult::Error;
    }
    size_t endIndex = IrLowererFunctionEmitter(instructions).currentPosition();
    patchJumpTarget(instructions, jumpEnd, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
    return OperatorComparisonEmitResult::Handled;
  }

  if (expr.args().size() != 2) {
    error = builtin + " requires exactly two arguments";
    return OperatorComparisonEmitResult::Error;
  }
  LocalInfo::ValueKind leftKind = inferExprKind(expr.args()[0], localsIn);
  LocalInfo::ValueKind rightKind = inferExprKind(expr.args()[1], localsIn);
  if (leftKind == LocalInfo::ValueKind::String || rightKind == LocalInfo::ValueKind::String) {
    if ((builtin == "equal" || builtin == "not_equal") && leftKind == LocalInfo::ValueKind::String &&
        rightKind == LocalInfo::ValueKind::String) {
      if (!emitStringEqualityComparison(expr, localsIn, emitExpr, allocTempLocal, emitCompareToZero,
                                        builtin == "not_equal", instructions)) {
        return OperatorComparisonEmitResult::Error;
      }
      return OperatorComparisonEmitResult::Handled;
    }
    error = "native backend does not support string comparisons";
    return OperatorComparisonEmitResult::Error;
  }
  if (!emitExpr(expr.args()[0], localsIn)) {
    return OperatorComparisonEmitResult::Error;
  }
  if (!emitExpr(expr.args()[1], localsIn)) {
    return OperatorComparisonEmitResult::Error;
  }
  LocalInfo::ValueKind numericKind = comparisonKind(leftKind, rightKind);
  if (numericKind == LocalInfo::ValueKind::Unknown) {
    error = "unsupported operand types for " + builtin;
    return OperatorComparisonEmitResult::Error;
  }
  IrOpcode op = IrOpcode::CmpEqI32;
  if (builtin == "equal") {
    if (numericKind == LocalInfo::ValueKind::Float64) {
      op = IrOpcode::CmpEqF64;
    } else if (numericKind == LocalInfo::ValueKind::Float32) {
      op = IrOpcode::CmpEqF32;
    } else {
      op = ((numericKind == LocalInfo::ValueKind::UInt64 || numericKind == LocalInfo::ValueKind::UInt8) || numericKind == LocalInfo::ValueKind::Int64)
               ? IrOpcode::CmpEqI64
               : IrOpcode::CmpEqI32;
    }
  } else if (builtin == "not_equal") {
    if (numericKind == LocalInfo::ValueKind::Float64) {
      op = IrOpcode::CmpNeF64;
    } else if (numericKind == LocalInfo::ValueKind::Float32) {
      op = IrOpcode::CmpNeF32;
    } else {
      op = ((numericKind == LocalInfo::ValueKind::UInt64 || numericKind == LocalInfo::ValueKind::UInt8) || numericKind == LocalInfo::ValueKind::Int64)
               ? IrOpcode::CmpNeI64
               : IrOpcode::CmpNeI32;
    }
  } else if (builtin == "less_than") {
    if (numericKind == LocalInfo::ValueKind::Float64) {
      op = IrOpcode::CmpLtF64;
    } else if (numericKind == LocalInfo::ValueKind::Float32) {
      op = IrOpcode::CmpLtF32;
    } else if ((numericKind == LocalInfo::ValueKind::UInt64 || numericKind == LocalInfo::ValueKind::UInt8)) {
      op = IrOpcode::CmpLtU64;
    } else if (numericKind == LocalInfo::ValueKind::Int64) {
      op = IrOpcode::CmpLtI64;
    } else {
      op = IrOpcode::CmpLtI32;
    }
  } else if (builtin == "less_equal") {
    if (numericKind == LocalInfo::ValueKind::Float64) {
      op = IrOpcode::CmpLeF64;
    } else if (numericKind == LocalInfo::ValueKind::Float32) {
      op = IrOpcode::CmpLeF32;
    } else if ((numericKind == LocalInfo::ValueKind::UInt64 || numericKind == LocalInfo::ValueKind::UInt8)) {
      op = IrOpcode::CmpLeU64;
    } else if (numericKind == LocalInfo::ValueKind::Int64) {
      op = IrOpcode::CmpLeI64;
    } else {
      op = IrOpcode::CmpLeI32;
    }
  } else if (builtin == "greater_than") {
    if (numericKind == LocalInfo::ValueKind::Float64) {
      op = IrOpcode::CmpGtF64;
    } else if (numericKind == LocalInfo::ValueKind::Float32) {
      op = IrOpcode::CmpGtF32;
    } else if ((numericKind == LocalInfo::ValueKind::UInt64 || numericKind == LocalInfo::ValueKind::UInt8)) {
      op = IrOpcode::CmpGtU64;
    } else if (numericKind == LocalInfo::ValueKind::Int64) {
      op = IrOpcode::CmpGtI64;
    } else {
      op = IrOpcode::CmpGtI32;
    }
  } else if (builtin == "greater_equal") {
    if (numericKind == LocalInfo::ValueKind::Float64) {
      op = IrOpcode::CmpGeF64;
    } else if (numericKind == LocalInfo::ValueKind::Float32) {
      op = IrOpcode::CmpGeF32;
    } else if ((numericKind == LocalInfo::ValueKind::UInt64 || numericKind == LocalInfo::ValueKind::UInt8)) {
      op = IrOpcode::CmpGeU64;
    } else if (numericKind == LocalInfo::ValueKind::Int64) {
      op = IrOpcode::CmpGeI64;
    } else {
      op = IrOpcode::CmpGeI32;
    }
  }
  IrLowererFunctionEmitter(instructions).emit(op, 0);
  return OperatorComparisonEmitResult::Handled;
}

} // namespace primec::ir_lowerer
