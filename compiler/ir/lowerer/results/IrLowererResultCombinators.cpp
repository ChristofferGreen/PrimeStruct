#include "core/IrLowererFunctionEmitter.h"
#include "results/IrLowererResultCombinators.h"
#include "core/IrLowererHirExprView.h"

#include <vector>

#include "core/IrLowererHelpers.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;

std::vector<IrInstruction> &instructionsOf(const ResultCombinatorServices &s) {
  return s.setupStage.function.instructions;
}

EmitInstructionFn instructionEmitter(const ResultCombinatorServices &s) {
  return [&s](IrOpcode op, uint64_t imm) { instructionsOf(s).push_back({op, imm}); };
}

bool isResultCall(const HirExprView &callExpr, const char *name, size_t argCount) {
  return callExpr.kind() == HirExprKind::Call && callExpr.name() == name &&
         callExpr.args().size() == argCount &&
         callExpr.args().front().kind() == HirExprKind::Name &&
         callExpr.args().front().name() == "Result";
}

bool supportsPackedValue(const ResultCombinatorServices &s, const ResultExprInfo &info) {
  return isSupportedPackedResultValueInfo(
      info, [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
        return s.resolveStructSlotLayout(structPath, layoutOut);
      });
}

// The value of a packed Result's lambda is stored as one packed payload: a struct payload is its address, whose
// packed field is loaded.
bool emitPackedResultValueExpr(const ResultCombinatorServices &s,
                               const HirExprView &valueExpr,
                               const LocalMap &valueLocals,
                               const std::string &builtinName) {
  auto &instructions = instructionsOf(s);
  LocalInfo::ValueKind packedValueKind = LocalInfo::ValueKind::Unknown;
  std::string structType;
  if (!resolvePackedResultPayloadInfo(
          s.payloadServices, valueExpr, valueLocals, packedValueKind, structType)) {
    s.error = unsupportedPackedResultValueKindError(builtinName);
    return false;
  }
  if (!structType.empty() && packedValueKind != LocalInfo::ValueKind::Unknown &&
      valueExpr.kind() == HirExprKind::Call && !valueExpr.isMethodCall &&
      valueExpr.args().size() == 1) {
    return s.emitExpr(valueExpr.args().front(), valueLocals);
  }
  if (!s.emitExpr(valueExpr, valueLocals)) {
    return false;
  }
  if (!structType.empty() && packedValueKind != LocalInfo::ValueKind::Unknown) {
    PackedResultStructPayloadInfo payloadInfo;
    if (!resolvePackedResultStructPayloadInfo(
            structType,
            [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
              return s.resolveStructSlotLayout(structPath, layoutOut);
            },
            payloadInfo)) {
      s.error = unsupportedPackedResultValueKindError(builtinName);
      return false;
    }
    const int32_t ptrLocal = s.allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
    const uint64_t fieldOffsetBytes = static_cast<uint64_t>(payloadInfo.fieldOffset) * IrSlotBytes;
    if (fieldOffsetBytes != 0) {
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, fieldOffsetBytes);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
  }
  return true;
}

// The statements of a Result lambda's body are emitted; the value is its final expression or its final `return`.
bool resolveResultLambdaValueExpr(const ResultCombinatorServices &s,
                                  const HirExprView &lambdaExpr,
                                  LocalMap &lambdaLocals,
                                  const std::string &builtinName,
                                  HirExprPtr &mappedValueExprOut) {
  mappedValueExprOut = nullptr;
  for (size_t i = 0; i < lambdaExpr.bodyArguments().size(); ++i) {
    const HirExprView bodyExpr = lambdaExpr.bodyArguments()[i];
    const bool isLast = (i + 1 == lambdaExpr.bodyArguments().size());
    if (bodyExpr.isBinding) {
      if (!s.emitStatement(bodyExpr, lambdaLocals)) {
        return false;
      }
      continue;
    }
    if (isSimpleCallName(bodyExpr, "return")) {
      if (bodyExpr.args().size() != 1) {
        s.error = "IR backends require " + builtinName + " lambda returns with a value";
        return false;
      }
      if (!isLast) {
        s.error = "IR backends require " + builtinName + " lambda returns to be final";
        return false;
      }
      mappedValueExprOut = HirExprPtr(bodyExpr.args().front());
      break;
    }
    if (!isLast) {
      if (!s.emitStatement(bodyExpr, lambdaLocals)) {
        return false;
      }
      continue;
    }
    mappedValueExprOut = HirExprPtr(bodyExpr);
  }
  if (mappedValueExprOut == nullptr) {
    s.error = "IR backends require " + builtinName + " lambdas to produce a value";
    return false;
  }
  return true;
}

// A struct payload becomes a local record of its own: its slots are copied out of the packed payload.
bool materializePackedResultStructLocal(const ResultCombinatorServices &s,
                                        int32_t payloadLocal,
                                        const std::string &structType,
                                        LocalInfo &paramInfo) {
  auto &instructions = instructionsOf(s);
  PackedResultStructPayloadInfo payloadInfo;
  if (!resolvePackedResultStructPayloadInfo(
          structType,
          [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
            return s.resolveStructSlotLayout(structPath, layoutOut);
          },
          payloadInfo)) {
    return false;
  }
  const int32_t baseLocal = s.nextLocal;
  s.nextLocal += payloadInfo.slotCount;
  const int32_t ptrLocal = s.nextLocal++;
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::PushI32,
            static_cast<uint64_t>(static_cast<int32_t>(payloadInfo.slotCount - 1)));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  if (payloadInfo.isPackedSingleSlot) {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(payloadLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + payloadInfo.fieldOffset));
  } else if (!s.emitStructCopyFromPtrs(ptrLocal, payloadLocal, payloadInfo.slotCount)) {
    return false;
  }
  paramInfo.index = ptrLocal;
  paramInfo.kind = LocalInfo::Kind::Value;
  paramInfo.valueKind = LocalInfo::ValueKind::Int64;
  paramInfo.structTypeName = structType;
  return true;
}

// The local a lambda parameter is bound to for the payload of `info`: a collection or map as it is, a struct
// materialized, a scalar or file handle as the payload local.
bool bindPayloadParam(const ResultCombinatorServices &s,
                      const ResultExprInfo &info,
                      int32_t payloadLocal,
                      const char *builtinName,
                      LocalInfo &paramInfo) {
  if (isSupportedPackedResultCollectionKind(info.valueCollectionKind) ||
      info.valueMapKeyKind != LocalInfo::ValueKind::Unknown) {
    paramInfo.index = payloadLocal;
    paramInfo.kind = info.valueCollectionKind;
    paramInfo.valueKind = info.valueKind;
    if (info.valueMapKeyKind != LocalInfo::ValueKind::Unknown) {
      paramInfo.keyValueKeyKind = info.valueMapKeyKind;
      paramInfo.keyValueValueKind = info.valueKind;
    }
  } else if (!info.valueStructType.empty()) {
    if (!materializePackedResultStructLocal(s, payloadLocal, info.valueStructType, paramInfo)) {
      s.error = unsupportedPackedResultValueKindError(builtinName);
      return false;
    }
  } else {
    paramInfo.index = payloadLocal;
    paramInfo.kind = LocalInfo::Kind::Value;
    paramInfo.valueKind = info.valueKind;
    paramInfo.isFileHandle = info.valueIsFileHandle;
  }
  if (info.valueCollectionKind == LocalInfo::Kind::Value && info.valueStructType.empty() &&
      info.valueKind == LocalInfo::ValueKind::String) {
    paramInfo.stringSource = LocalInfo::StringSource::RuntimeIndex;
  }
  return true;
}

// Stores the Result on the stack, computes whether it holds an error, and jumps past the success path when it does.
// Returns the index of that jump; `errorLocalOut` is the local that holds the error.
size_t emitErrorBranch(const ResultCombinatorServices &s,
                       int32_t resultLocal,
                       const ResultExprInfo &info,
                       int32_t &errorLocalOut) {
  auto &instructions = instructionsOf(s);
  errorLocalOut = s.allocTempLocal();
  emitResultWhyErrorLocalFromResult(
      resultLocal, info, errorLocalOut, s.allocTempLocal, instructionEmitter(s));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocalOut));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI64, 0);
  const size_t jumpError = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
  return jumpError;
}

// Evaluates `resultExpr` into a fresh local.
bool emitResultIntoLocal(const ResultCombinatorServices &s,
                         const HirExprView &resultExpr,
                         const LocalMap &locals,
                         int32_t &resultLocalOut) {
  if (!s.emitExpr(resultExpr, locals)) {
    return false;
  }
  resultLocalOut = s.allocTempLocal();
  instructionsOf(s).push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocalOut)});
  return true;
}

// The Result argument of a one-Result combinator: it must be a value Result a packed payload can carry.
bool resolveSourceResult(const ResultCombinatorServices &s,
                         const HirExprView &callExpr,
                         const LocalMap &callLocals,
                         const std::string &builtinName,
                         ResultExprInfo &sourceInfo) {
  if (!s.resolveResultExprInfo ||
      !s.resolveResultExprInfo(callExpr.args()[1], callLocals, sourceInfo) ||
      !sourceInfo.isResult) {
    s.error = builtinName + " requires Result argument";
    return false;
  }
  if (!sourceInfo.hasValue) {
    s.error = builtinName + " requires value Result";
    return false;
  }
  if (!supportsPackedValue(s, sourceInfo)) {
    s.error = unsupportedPackedResultValueKindError(builtinName);
    return false;
  }
  return true;
}

bool checkLambdaShape(const ResultCombinatorServices &s,
                      const HirExprView &lambdaExpr,
                      const std::string &builtinName,
                      size_t parameterCount,
                      const char *parameterWord) {
  if (!lambdaExpr.isLambda) {
    s.error = builtinName + " requires a lambda argument";
    return false;
  }
  if (lambdaExpr.args().size() != parameterCount) {
    s.error = builtinName + " requires a " + parameterWord + "-parameter lambda";
    return false;
  }
  if (lambdaExpr.bodyArguments().empty()) {
    s.error = "IR backends require " + builtinName + " lambda bodies";
    return false;
  }
  return true;
}

// The state of `Result.map` and `Result.and_then` once the source is evaluated, its error tested and its payload
// bound to the lambda's parameter.
struct SingleResultLambda {
  HirExprPtr lambdaExpr = nullptr;
  int32_t resultLocal = -1;
  size_t jumpError = 0;
  LocalMap lambdaLocals;
};

bool beginSingleResultLambda(const ResultCombinatorServices &s,
                             const HirExprView &callExpr,
                             const LocalMap &callLocals,
                             const std::string &builtinName,
                             SingleResultLambda &out) {
  ResultExprInfo sourceInfo;
  if (!resolveSourceResult(s, callExpr, callLocals, builtinName, sourceInfo)) {
    return false;
  }
  out.lambdaExpr = HirExprPtr(callExpr.args()[2]);
  if (!checkLambdaShape(s, *out.lambdaExpr, builtinName, 1, "single")) {
    return false;
  }
  if (!emitResultIntoLocal(s, callExpr.args()[1], callLocals, out.resultLocal)) {
    return false;
  }
  int32_t errorLocal = -1;
  out.jumpError = emitErrorBranch(s, out.resultLocal, sourceInfo, errorLocal);
  const int32_t payloadLocal = s.allocTempLocal();
  emitPackedResultPayloadLocalFromResult(
      out.resultLocal, sourceInfo, errorLocal, payloadLocal, instructionEmitter(s));
  out.lambdaLocals = callLocals;
  LocalInfo paramInfo;
  if (!bindPayloadParam(s, sourceInfo, payloadLocal, builtinName.c_str(), paramInfo)) {
    return false;
  }
  out.lambdaLocals[out.lambdaExpr->args().front().name()] = paramInfo;
  return true;
}

// After the success path: jump over the error path, which hands the Result on as it is.
void finishWithErrorPassthrough(const ResultCombinatorServices &s,
                                int32_t resultLocal,
                                size_t jumpError) {
  auto &instructions = instructionsOf(s);
  const size_t jumpEnd = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
  const size_t errorIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, jumpError, static_cast<uint64_t>(static_cast<int32_t>(errorIndex)));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
  const size_t endIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, jumpEnd, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
}

// `Result.map(result, [value] ...)`: the lambda's value is packed into a Result of the new value.
RuleResult tryEmitResultMap(const ResultCombinatorServices &s,
                            const HirExprView &callExpr,
                            const LocalMap &callLocals) {
  if (!isResultCall(callExpr, "map", 3)) {
    return std::nullopt;
  }
  SingleResultLambda state;
  if (!beginSingleResultLambda(s, callExpr, callLocals, "Result.map", state)) {
    return false;
  }
  HirExprPtr mappedValueExpr = nullptr;
  if (!resolveResultLambdaValueExpr(
          s, *state.lambdaExpr, state.lambdaLocals, "Result.map", mappedValueExpr)) {
    return false;
  }
  if (!emitPackedResultValueExpr(s, *mappedValueExpr, state.lambdaLocals, "Result.map")) {
    return false;
  }
  finishWithErrorPassthrough(s, state.resultLocal, state.jumpError);
  return true;
}

// `Result.and_then(result, [value] ...)`: the lambda returns a Result, which is the call's value.
RuleResult tryEmitResultAndThen(const ResultCombinatorServices &s,
                                const HirExprView &callExpr,
                                const LocalMap &callLocals) {
  if (!isResultCall(callExpr, "and_then", 3)) {
    return std::nullopt;
  }
  SingleResultLambda state;
  if (!beginSingleResultLambda(s, callExpr, callLocals, "Result.and_then", state)) {
    return false;
  }
  HirExprPtr chainedResultExpr = nullptr;
  if (!resolveResultLambdaValueExpr(
          s, *state.lambdaExpr, state.lambdaLocals, "Result.and_then", chainedResultExpr)) {
    return false;
  }
  ResultExprInfo chainedResultInfo;
  if (!s.resolveResultExprInfo ||
      !s.resolveResultExprInfo(*chainedResultExpr, state.lambdaLocals, chainedResultInfo) ||
      !chainedResultInfo.isResult) {
    s.error = "IR backends require Result.and_then lambdas to produce Result values";
    return false;
  }
  if (chainedResultInfo.hasValue && !supportsPackedValue(s, chainedResultInfo)) {
    s.error = unsupportedPackedResultValueKindError("Result.and_then");
    return false;
  }
  if (!s.emitExpr(*chainedResultExpr, state.lambdaLocals)) {
    return false;
  }
  finishWithErrorPassthrough(s, state.resultLocal, state.jumpError);
  return true;
}

bool resolveMap2Sources(const ResultCombinatorServices &s,
                        const HirExprView &callExpr,
                        const LocalMap &callLocals,
                        ResultExprInfo &leftInfo,
                        ResultExprInfo &rightInfo) {
  if (!s.resolveResultExprInfo ||
      !s.resolveResultExprInfo(callExpr.args()[1], callLocals, leftInfo) || !leftInfo.isResult ||
      !s.resolveResultExprInfo(callExpr.args()[2], callLocals, rightInfo) || !rightInfo.isResult) {
    s.error = "Result.map2 requires Result arguments";
    return false;
  }
  if (!leftInfo.hasValue || !rightInfo.hasValue) {
    s.error = "Result.map2 requires value Results";
    return false;
  }
  if (!leftInfo.errorType.empty() && !rightInfo.errorType.empty() &&
      leftInfo.errorType != rightInfo.errorType) {
    s.error = "Result.map2 requires matching error types";
    return false;
  }
  if (!supportsPackedValue(s, leftInfo) || !supportsPackedValue(s, rightInfo)) {
    s.error = unsupportedPackedResultValueKindError("Result.map2");
    return false;
  }
  return true;
}

// `Result.map2(left, right, [a, b] ...)`: both Results are tested in order, and the first error is the call's value.
RuleResult tryEmitResultMap2(const ResultCombinatorServices &s,
                             const HirExprView &callExpr,
                             const LocalMap &callLocals) {
  if (!isResultCall(callExpr, "map2", 4)) {
    return std::nullopt;
  }
  auto &instructions = instructionsOf(s);
  ResultExprInfo leftInfo;
  ResultExprInfo rightInfo;
  if (!resolveMap2Sources(s, callExpr, callLocals, leftInfo, rightInfo)) {
    return false;
  }
  const HirExprView lambdaExpr = callExpr.args()[3];
  if (!checkLambdaShape(s, lambdaExpr, "Result.map2", 2, "two")) {
    return false;
  }
  int32_t leftResultLocal = -1;
  if (!emitResultIntoLocal(s, callExpr.args()[1], callLocals, leftResultLocal)) {
    return false;
  }
  int32_t leftErrorLocal = -1;
  const size_t jumpLeftError = emitErrorBranch(s, leftResultLocal, leftInfo, leftErrorLocal);
  int32_t rightResultLocal = -1;
  if (!emitResultIntoLocal(s, callExpr.args()[2], callLocals, rightResultLocal)) {
    return false;
  }
  int32_t rightErrorLocal = -1;
  const size_t jumpRightError = emitErrorBranch(s, rightResultLocal, rightInfo, rightErrorLocal);

  const int32_t leftPayloadLocal = s.allocTempLocal();
  emitPackedResultPayloadLocalFromResult(
      leftResultLocal, leftInfo, leftErrorLocal, leftPayloadLocal, instructionEmitter(s));
  const int32_t rightPayloadLocal = s.allocTempLocal();
  emitPackedResultPayloadLocalFromResult(
      rightResultLocal, rightInfo, rightErrorLocal, rightPayloadLocal, instructionEmitter(s));

  LocalMap lambdaLocals = callLocals;
  LocalInfo leftParamInfo;
  if (!bindPayloadParam(s, leftInfo, leftPayloadLocal, "Result.map2", leftParamInfo)) {
    return false;
  }
  lambdaLocals[lambdaExpr.args()[0].name()] = leftParamInfo;
  LocalInfo rightParamInfo;
  if (!bindPayloadParam(s, rightInfo, rightPayloadLocal, "Result.map2", rightParamInfo)) {
    return false;
  }
  lambdaLocals[lambdaExpr.args()[1].name()] = rightParamInfo;

  HirExprPtr mappedValueExpr = nullptr;
  if (!resolveResultLambdaValueExpr(s, lambdaExpr, lambdaLocals, "Result.map2", mappedValueExpr)) {
    return false;
  }
  if (!emitPackedResultValueExpr(s, *mappedValueExpr, lambdaLocals, "Result.map2")) {
    return false;
  }
  const size_t jumpEnd = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);

  const size_t leftErrorIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(
      instructions, jumpLeftError, static_cast<uint64_t>(static_cast<int32_t>(leftErrorIndex)));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(leftResultLocal));
  const size_t jumpAfterLeftError = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);

  const size_t rightErrorIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(
      instructions, jumpRightError, static_cast<uint64_t>(static_cast<int32_t>(rightErrorIndex)));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(rightResultLocal));

  const size_t endIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, jumpEnd, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
  patchJumpTarget(
      instructions, jumpAfterLeftError, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
  return true;
}

} // namespace

std::optional<bool> tryEmitResultCombinatorCall(const ResultCombinatorServices &services,
                                                const HirExprView &expr,
                                                const LocalMap &localsIn) {
  using Rule =
      RuleResult (*)(const ResultCombinatorServices &, const HirExprView &, const LocalMap &);
  static constexpr Rule Rules[] = {tryEmitResultMap, tryEmitResultAndThen, tryEmitResultMap2};
  for (const Rule rule : Rules) {
    if (const RuleResult result = rule(services, expr, localsIn); result.has_value()) {
      return result;
    }
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
