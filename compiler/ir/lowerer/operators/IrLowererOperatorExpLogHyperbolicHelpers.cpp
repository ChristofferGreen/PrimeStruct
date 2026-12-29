#include "core/IrLowererFunctionEmitter.h"
#include "operators/IrLowererOperatorExpLogHyperbolicHelpers.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererHelpers.h"
#include "operators/IrLowererMathEmitter.h"
#include "operators/IrLowererPreciseMath.h"

namespace primec::ir_lowerer {

OperatorArcHyperbolicEmitResult
emitExpOperatorExpr(const HirExprView &expr,
                    const LocalMap &localsIn,
                    bool hasMathImport,
                    const ExprLocalsPredicateFn &emitExpr,
                    const InferArcHyperbolicExprKindWithLocalsFn &inferExprKind,
                    const Int32ProviderFn &allocTempLocal,
                    std::vector<IrInstruction> &instructions,
                    std::string &error) {
  MathEmitter fe(instructions);
  std::string expName;
  if (!getBuiltinExpName(expr, expName, hasMathImport)) {
    return OperatorArcHyperbolicEmitResult::NotHandled;
  }
  LocalInfo::ValueKind argKind = LocalInfo::ValueKind::Unknown;
  if (!checkUnaryFloatArgument(expr, expName, inferExprKind, localsIn, argKind, error)) {
    return OperatorArcHyperbolicEmitResult::Error;
  }
  if (!emitExpr(expr.args().front(), localsIn)) {
    return OperatorArcHyperbolicEmitResult::Error;
  }
  // The argument is widened to f64, and an f32 result narrowed once at the end.
  const bool isF32 = argKind == LocalInfo::ValueKind::Float32;
  if (isF32) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::ConvertF32ToF64, 0);
  }
  MathEmitter f64(LocalInfo::ValueKind::Float64, instructions);
  const int32_t tempX = allocTempLocal();
  const int32_t tempLo = allocTempLocal();
  const int32_t tempOut = allocTempLocal();
  f64.store(tempX).push(0.0).store(tempLo);
  if (expName == "exp2") {
    // x ln 2 as an exact product plus the part of ln 2 past f64.
    const int32_t tempLn2 = allocTempLocal();
    const int32_t tempHi = allocTempLocal();
    f64.push(0.69314718055994528623).store(tempLn2);
    f64.load(tempX).load(tempX).sub().push(0.0).cmpEq();
    const size_t notFinite = f64.jumpIfZero();
    emitTwoProduct(f64, allocTempLocal, tempX, tempLn2, tempHi, tempLo);
    f64.load(tempLo).load(tempX).push(2.31904681384629955842e-17).mul().add().store(tempLo);
    f64.load(tempHi).store(tempX);
    const size_t joined = f64.jump();
    f64.patch(notFinite);
    f64.load(tempX).load(tempLn2).mul().store(tempX);
    f64.patch(joined);
  }
  emitPreciseExp(f64, allocTempLocal, tempX, tempLo, tempOut);
  f64.load(tempOut);
  if (isF32) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::ConvertF64ToF32, 0);
  }
  return OperatorArcHyperbolicEmitResult::Handled;
}

OperatorArcHyperbolicEmitResult
emitLogOperatorExpr(const HirExprView &expr,
                    const LocalMap &localsIn,
                    bool hasMathImport,
                    const ExprLocalsPredicateFn &emitExpr,
                    const InferArcHyperbolicExprKindWithLocalsFn &inferExprKind,
                    const Int32ProviderFn &allocTempLocal,
                    std::vector<IrInstruction> &instructions,
                    std::string &error) {
  MathEmitter fe(instructions);
  std::string logName;
  if (!getBuiltinLogName(expr, logName, hasMathImport)) {
    return OperatorArcHyperbolicEmitResult::NotHandled;
  }
  LocalInfo::ValueKind argKind = LocalInfo::ValueKind::Unknown;
  if (!checkUnaryFloatArgument(expr, logName, inferExprKind, localsIn, argKind, error)) {
    return OperatorArcHyperbolicEmitResult::Error;
  }
  if (!emitExpr(expr.args().front(), localsIn)) {
    return OperatorArcHyperbolicEmitResult::Error;
  }
  const bool isF32 = argKind == LocalInfo::ValueKind::Float32;
  if (isF32) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::ConvertF32ToF64, 0);
  }
  MathEmitter f64(LocalInfo::ValueKind::Float64, instructions);
  const int32_t tempX = allocTempLocal();
  const int32_t tempHi = allocTempLocal();
  const int32_t tempLo = allocTempLocal();
  const int32_t tempOut = allocTempLocal();
  f64.store(tempX);
  emitPreciseLog(f64, allocTempLocal, tempX, tempHi, tempLo);
  if (logName == "log2") {
    emitScaledSum(f64,
                  allocTempLocal,
                  tempHi,
                  tempLo,
                  1.44269504088896338700e+00,
                  2.03552737409310331e-17,
                  tempOut);
  } else if (logName == "log10") {
    emitScaledSum(f64,
                  allocTempLocal,
                  tempHi,
                  tempLo,
                  4.34294481903251816668e-01,
                  1.09831965021676510e-17,
                  tempOut);
  } else {
    f64.load(tempHi).load(tempLo).add().store(tempOut);
  }
  f64.load(tempOut);
  if (isF32) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::ConvertF64ToF32, 0);
  }
  return OperatorArcHyperbolicEmitResult::Handled;
}

OperatorArcHyperbolicEmitResult
emitHyperbolicOperatorExpr(const HirExprView &expr,
                           const LocalMap &localsIn,
                           bool hasMathImport,
                           const ExprLocalsPredicateFn &emitExpr,
                           const InferArcHyperbolicExprKindWithLocalsFn &inferExprKind,
                           const Int32ProviderFn &allocTempLocal,
                           std::vector<IrInstruction> &instructions,
                           std::string &error) {
  MathEmitter fe(instructions);
  std::string hyperName;
  if (!getBuiltinHyperbolicName(expr, hyperName, hasMathImport)) {
    return OperatorArcHyperbolicEmitResult::NotHandled;
  }
  LocalInfo::ValueKind argKind = LocalInfo::ValueKind::Unknown;
  if (!checkUnaryFloatArgument(expr, hyperName, inferExprKind, localsIn, argKind, error)) {
    return OperatorArcHyperbolicEmitResult::Error;
  }
  fe.useFloatKind(argKind);
  int32_t tempX = allocTempLocal();
  int32_t tempNegX = allocTempLocal();
  int32_t tempExpPos = allocTempLocal();
  int32_t tempExpNeg = allocTempLocal();

  if (!emitExpr(expr.args().front(), localsIn)) {
    return OperatorArcHyperbolicEmitResult::Error;
  }
  fe.store(tempX);

  fe.load(tempX).neg().store(tempNegX);

  emitExpSeries(fe, allocTempLocal, tempX, tempExpPos);
  emitExpSeries(fe, allocTempLocal, tempNegX, tempExpNeg);

  if (hyperName == "sinh") {
    fe.load(tempExpPos).load(tempExpNeg).sub().push(2.0).div();
    return OperatorArcHyperbolicEmitResult::Handled;
  }

  if (hyperName == "cosh") {
    fe.load(tempExpPos).load(tempExpNeg).add().push(2.0).div();
    return OperatorArcHyperbolicEmitResult::Handled;
  }

  int32_t tempNumerator = allocTempLocal();
  int32_t tempDenominator = allocTempLocal();
  fe.load(tempExpPos)
      .load(tempExpNeg)
      .sub()
      .store(tempNumerator)
      .load(tempExpPos)
      .load(tempExpNeg)
      .add()
      .store(tempDenominator)
      .load(tempNumerator)
      .load(tempDenominator)
      .div();
  return OperatorArcHyperbolicEmitResult::Handled;
}

OperatorArcHyperbolicEmitResult
emitArcHyperbolicBuiltinExpr(const HirExprView &expr,
                             const LocalMap &localsIn,
                             bool hasMathImport,
                             const ExprLocalsPredicateFn &emitExpr,
                             const InferArcHyperbolicExprKindWithLocalsFn &inferExprKind,
                             const Int32ProviderFn &allocTempLocal,
                             std::vector<IrInstruction> &instructions,
                             std::string &error) {
  MathEmitter fe(instructions);
  std::string arcHyperName;
  if (!getBuiltinArcHyperbolicName(expr, arcHyperName, hasMathImport)) {
    return OperatorArcHyperbolicEmitResult::NotHandled;
  }
  LocalInfo::ValueKind argKind = LocalInfo::ValueKind::Unknown;
  if (!checkUnaryFloatArgument(expr, arcHyperName, inferExprKind, localsIn, argKind, error)) {
    return OperatorArcHyperbolicEmitResult::Error;
  }
  fe.useFloatKind(argKind);
  int32_t tempX = allocTempLocal();
  if (!emitExpr(expr.args().front(), localsIn)) {
    return OperatorArcHyperbolicEmitResult::Error;
  }
  fe.store(tempX);

  int32_t tempOut = allocTempLocal();
  if (arcHyperName == "atanh") {
    int32_t tempOnePlus = allocTempLocal();
    int32_t tempOneMinus = allocTempLocal();
    int32_t tempRatio = allocTempLocal();

    fe.load(tempX).push(1.0).add().store(tempOnePlus);

    fe.push(1.0).load(tempX).sub().store(tempOneMinus);

    fe.load(tempOnePlus).load(tempOneMinus).div().store(tempRatio);

    emitLogSeries(fe, allocTempLocal, tempRatio, tempOut);
    fe.load(tempOut).push(0.5).mul();
    return OperatorArcHyperbolicEmitResult::Handled;
  }

  int32_t tempX2 = allocTempLocal();
  int32_t tempInner = allocTempLocal();
  int32_t tempSqrt = allocTempLocal();
  int32_t tempSum = allocTempLocal();

  fe.load(tempX).load(tempX).mul().store(tempX2);

  fe.load(tempX2).push(1.0);
  IrLowererFunctionEmitter(instructions).emit(arcHyperName == "asinh" ? fe.ops.add : fe.ops.sub, 0);
  fe.store(tempInner);

  emitSqrtSeries(fe, allocTempLocal, tempInner, tempSqrt);

  fe.load(tempX).load(tempSqrt).add().store(tempSum);

  emitLogSeries(fe, allocTempLocal, tempSum, tempOut);
  fe.load(tempOut);
  return OperatorArcHyperbolicEmitResult::Handled;
}

} // namespace primec::ir_lowerer
