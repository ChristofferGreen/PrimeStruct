#include "core/IrLowererFunctionEmitter.h"
#include "emit/IrLowererEmitExprDispatch.h"
#include "core/IrLowererHirExprView.h"

#include "flow/IrLowererFlowHelpers.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;
using CallRule = RuleResult (*)(const EmitExprServices &, const HirExprView &, const LocalMap &);

// A `move` of a name hands its value on and releases the name's drop flag.
RuleResult
tryMovePassthrough(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  const auto moveResult = runLowerExprEmitMovePassthroughStep(
      expr,
      localsIn,
      s.emitMovePassthroughCall,
      [&](const HirExprView &argExpr, const LocalMap &argLocals) {
        return s.emitExpr(argExpr, argLocals);
      },
      s.error);
  if (moveResult == UnaryPassthroughCallResult::NotMatched) {
    return std::nullopt;
  }
  if (moveResult == UnaryPassthroughCallResult::Emitted && expr.args().size() == 1 &&
      expr.args().front().kind() == HirExprKind::Name) {
    emitReleaseDropFlag(localsIn, expr.args().front().name(), [&](IrOpcode op, uint64_t imm) {
      IrLowererFunctionEmitter(s.setupStage.function.instructions).emit(op, imm);
    });
  }
  return moveResult == UnaryPassthroughCallResult::Emitted;
}

RuleResult
tryCallHead(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryEmitCallHeadRule(s.callHead, expr, localsIn);
}

RuleResult
tryFieldAccess(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  if (!expr.isFieldAccess) {
    return std::nullopt;
  }
  return emitFieldAccess(s.fieldAccess, expr, localsIn);
}

RuleResult
tryKeyValueAlias(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryEmitKeyValueHelperAlias(s.callHead, expr, localsIn);
}

RuleResult
tryStorage(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryEmitStorageTakeOrBorrow(s.storageAccess, expr, localsIn);
}

RuleResult tryBody(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryEmitCallWithBody(s.storageAccess, expr, localsIn);
}

RuleResult tryTry(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return s.tryHelper(expr, localsIn);
}

RuleResult
tryResultCombinator(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryEmitResultCombinatorCall(s.resultCombinator, expr, localsIn);
}

RuleResult
tryResultFile(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryEmitResultFileCall(s.resultFile, expr, localsIn);
}

RuleResult
tryCollectionHelpers(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return s.collectionHelpers(expr, localsIn);
}

RuleResult tryTail(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return emitCallTailDispatch(expr, localsIn, s.tailCall);
}

RuleResult
tryOperator(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryEmitOperatorExpr(s.operatorExpr, expr, localsIn);
}

RuleResult
tryDirectDefinition(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryLowerDirectDefinitionCall(s.directDefinition, expr, localsIn);
}

RuleResult
tryCountAccess(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryLowerCountAccessCall(s.countAccess, expr, localsIn);
}

RuleResult
tryMethodDefinition(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryLowerMethodDefinitionCall(s.methodDefinition, expr, localsIn);
}

constexpr CallRule CallRules[] = {tryCallHead,
                                  tryFieldAccess,
                                  tryKeyValueAlias,
                                  tryStorage,
                                  tryBody,
                                  tryTry,
                                  tryResultCombinator,
                                  tryResultFile,
                                  tryCollectionHelpers,
                                  tryTail,
                                  tryOperator,
                                  tryDirectDefinition,
                                  tryCountAccess,
                                  tryMethodDefinition};

bool emitCall(const EmitExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  for (const CallRule rule : CallRules) {
    if (const RuleResult result = rule(s, expr, localsIn); result.has_value()) {
      return *result;
    }
  }
  return lowerCollectionAccessCall(s.collectionAccess, expr, localsIn);
}

} // namespace

bool emitExprDispatch(const EmitExprServices &s,
                      const HirExprView &expr,
                      const LocalMap &localsIn) {
  if (expr.isLambda) {
    s.error = "IR backends do not support lambdas";
    return false;
  }
  if (const RuleResult temporaryRead =
          tryEmitStatementTemporaryRead(s.statementTemporary, expr, localsIn);
      temporaryRead.has_value()) {
    return *temporaryRead;
  }
  if (const RuleResult moveResult = tryMovePassthrough(s, expr, localsIn); moveResult.has_value()) {
    return *moveResult;
  }
  switch (expr.kind()) {
  case HirExprKind::Literal:
    return emitIntegerLiteral(s.nameLiteral, expr);
  case HirExprKind::FloatLiteral:
    return s.emitFloatLiteral(expr);
  case HirExprKind::StringLiteral:
    return emitStringLiteral(s.nameLiteral, expr);
  case HirExprKind::BoolLiteral:
    return emitBoolLiteral(s.nameLiteral, expr);
  case HirExprKind::Name:
    return emitNameExpr(s.nameLiteral, expr, localsIn);
  case HirExprKind::Call:
    return emitCall(s, expr, localsIn);
  default:
    s.error = "native backend only supports literals, names, and calls";
    return false;
  }
}

} // namespace primec::ir_lowerer
