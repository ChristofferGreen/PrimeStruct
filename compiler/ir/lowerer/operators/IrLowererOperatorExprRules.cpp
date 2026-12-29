#include "core/IrLowererFunctionEmitter.h"
#include "operators/IrLowererOperatorExprRules.h"
#include "core/IrLowererHirExprView.h"

#include <vector>

#include "core/IrLowererHelpers.h"
#include "core/IrLowererSimdHelpers.h"
#include "operators/IrLowererNarrowIntegerCut.h"
#include "operators/IrLowererOperatorArcHyperbolicHelpers.h"
#include "operators/IrLowererOperatorClampMinMaxTrigHelpers.h"
#include "operators/IrLowererOperatorPowAbsSignHelpers.h"
#include "operators/IrLowererOperatorSaturateRoundingRootsHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructFieldBindingHelpers.h"

namespace primec::ir_lowerer {

namespace {

// Every rule answers: nothing (not mine), true (handled), or false (failed).
using RuleResult = std::optional<bool>;

RuleResult
simdRule(const OperatorExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  return tryEmitSimdBuiltinExpr(s, expr, localsIn);
}

RuleResult
arithmeticRule(const OperatorExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  std::vector<IrInstruction> &instructions = s.setupStage.function.instructions;
  const OperatorArithmeticEmitResult result = emitArithmeticOperatorExpr(
      expr,
      localsIn,
      s.emitExpr,
      s.inferExprKind,
      s.inferStructExprPath,
      s.combineNumericKinds,
      [&](IrOpcode op, uint64_t imm) { IrLowererFunctionEmitter(instructions).emit(op, imm); },
      s.error);
  if (result == OperatorArithmeticEmitResult::Error) {
    return false;
  }
  if (result == OperatorArithmeticEmitResult::Handled) {
    // An `i8`, `i16`, `u16` or `u32` result is cut back into its width.
    emitNarrowIntegerCut(narrowIntegerOfExpr(expr), [&](IrOpcode op, uint64_t imm) {
      IrLowererFunctionEmitter(instructions).emit(op, imm);
    });
    return true;
  }
  return std::nullopt;
}

RuleResult
comparisonRule(const OperatorExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  const OperatorComparisonEmitResult result = emitComparisonOperatorExpr(
      expr,
      localsIn,
      [&](const HirExprView &operandExpr, const LocalMap &operandLocals) {
        // The right side of `and`/`or` may not run.
        if (expr.args().size() == 2 && HirExprPtr(operandExpr) == HirExprPtr(expr.args()[1])) {
          std::string logicalBuiltin;
          if (getBuiltinComparisonName(expr, logicalBuiltin) &&
              (logicalBuiltin == "and" || logicalBuiltin == "or")) {
            return s.emitScopedValueExpr(operandExpr, operandLocals);
          }
        }
        return s.emitExpr(operandExpr, operandLocals);
      },
      s.inferExprKind,
      comparisonKind,
      s.emitCompareToZero,
      s.allocTempLocal,
      s.setupStage.function.instructions,
      s.error);
  if (result == OperatorComparisonEmitResult::Error) {
    return false;
  }
  if (result == OperatorComparisonEmitResult::Handled) {
    return true;
  }
  return std::nullopt;
}

RuleResult clampMinMaxTrigRule(const OperatorExprServices &s,
                               const HirExprView &expr,
                               const LocalMap &localsIn) {
  const OperatorClampMinMaxTrigEmitResult result =
      emitClampMinMaxTrigOperatorExpr(expr,
                                      localsIn,
                                      s.setupStage.hasMathImport,
                                      s.emitExpr,
                                      s.inferExprKind,
                                      s.combineNumericKinds,
                                      s.allocTempLocal,
                                      s.setupStage.function.instructions,
                                      s.error);
  if (result == OperatorClampMinMaxTrigEmitResult::Error) {
    return false;
  }
  if (result == OperatorClampMinMaxTrigEmitResult::Handled) {
    emitNarrowIntegerCut(narrowIntegerOfExpr(expr), [&](IrOpcode op, uint64_t imm) {
      IrLowererFunctionEmitter(s.setupStage.function.instructions).emit(op, imm);
    });
    return true;
  }
  return std::nullopt;
}

RuleResult arcHyperbolicRule(const OperatorExprServices &s,
                             const HirExprView &expr,
                             const LocalMap &localsIn) {
  const OperatorArcHyperbolicEmitResult result =
      emitArcHyperbolicOperatorExpr(expr,
                                    localsIn,
                                    s.setupStage.hasMathImport,
                                    s.emitExpr,
                                    s.inferExprKind,
                                    s.allocTempLocal,
                                    s.setupStage.function.instructions,
                                    s.error);
  if (result == OperatorArcHyperbolicEmitResult::Error) {
    return false;
  }
  if (result == OperatorArcHyperbolicEmitResult::Handled) {
    return true;
  }
  return std::nullopt;
}

RuleResult
powAbsSignRule(const OperatorExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  const OperatorPowAbsSignEmitResult result =
      emitPowAbsSignOperatorExpr(expr,
                                 localsIn,
                                 s.setupStage.hasMathImport,
                                 s.emitExpr,
                                 s.inferExprKind,
                                 s.combineNumericKinds,
                                 s.allocTempLocal,
                                 s.emitPowNegativeExponent,
                                 s.setupStage.function.instructions,
                                 s.error);
  if (result == OperatorPowAbsSignEmitResult::Error) {
    return false;
  }
  if (result == OperatorPowAbsSignEmitResult::Handled) {
    emitNarrowIntegerCut(narrowIntegerOfExpr(expr), [&](IrOpcode op, uint64_t imm) {
      IrLowererFunctionEmitter(s.setupStage.function.instructions).emit(op, imm);
    });
    return true;
  }
  return std::nullopt;
}

RuleResult saturateRoundingRootsRule(const OperatorExprServices &s,
                                     const HirExprView &expr,
                                     const LocalMap &localsIn) {
  const OperatorSaturateRoundingRootsEmitResult result =
      emitSaturateRoundingRootsOperatorExpr(expr,
                                            localsIn,
                                            s.setupStage.hasMathImport,
                                            s.emitExpr,
                                            s.inferExprKind,
                                            s.allocTempLocal,
                                            s.setupStage.function.instructions,
                                            s.error);
  if (result == OperatorSaturateRoundingRootsEmitResult::Error) {
    return false;
  }
  if (result == OperatorSaturateRoundingRootsEmitResult::Handled) {
    return true;
  }
  return std::nullopt;
}

RuleResult conversionsAndCallsRule(const OperatorExprServices &s,
                                   const HirExprView &expr,
                                   const LocalMap &localsIn) {
  bool handled = false;
  if (!emitConversionsAndCallsOperatorExpr(
          expr,
          localsIn,
          s.setupStage.nextLocal,
          s.emitExpr,
          s.inferExprKind,
          s.emitCompareToZero,
          s.allocTempLocal,
          s.emitPointerIndexOutOfBounds,
          s.emitArrayIndexOutOfBounds,
          s.resolveStringTableTarget,
          s.valueKindFromTypeName,
          s.getMathConstantName,
          s.inferStructExprPath,
          s.resolveStructTypeName,
          [&](const std::string &structTypeName, int32_t &slotCount) {
            StructSlotLayout layout;
            if (!s.resolveStructSlotLayout(structTypeName, layout)) {
              return false;
            }
            slotCount = layout.totalSlots;
            return true;
          },
          [&](const std::string &structTypeName,
              const std::string &fieldName,
              int32_t &slotOffset,
              int32_t &slotCount,
              std::string &fieldStructPath) {
            StructSlotFieldInfo fieldInfo;
            if (!s.resolveStructFieldSlot(structTypeName, fieldName, fieldInfo)) {
              return false;
            }
            slotOffset = fieldInfo.slotOffset;
            slotCount = fieldInfo.slotCount;
            fieldStructPath = fieldInfo.structPath;
            return true;
          },
          [&](const std::string &structTypeName,
              const std::string &fieldName,
              LayoutFieldBinding &fieldBindingOut) {
            return resolveStructLayoutFieldBinding(structTypeName,
                                                   fieldName,
                                                   s.setupStage.structFieldInfoByName,
                                                   s.setupStage.defMap,
                                                   fieldBindingOut);
          },
          s.emitStructCopyFromPtrs,
          s.setupStage.function.instructions,
          handled,
          s.error,
          s.resolveDefinitionCall,
          s.currentScopePath(),
          [&](int32_t destPtrLocal,
              int32_t srcPtrLocal,
              int32_t slotCount,
              const std::string &structPath,
              const HirExprView &rhsExpr,
              int32_t destDropFlagLocal) -> bool {
            return emitStructAssign(s.structAssign,
                                    localsIn,
                                    destPtrLocal,
                                    srcPtrLocal,
                                    slotCount,
                                    structPath,
                                    rhsExpr,
                                    destDropFlagLocal);
          })) {
    return false;
  }
  if (handled) {
    return true;
  }
  return std::nullopt;
}

RuleResult
controlTailRule(const OperatorExprServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  std::vector<std::optional<OnErrorHandler>> scopeStack;
  bool handled = false;
  if (!emitConversionsAndCallsControlExprTail(
          expr,
          localsIn,
          s.emitExpr,
          s.emitStatement,
          s.inferExprKind,
          s.combineNumericKinds,
          hasNamedArguments,
          s.resolveDefinitionCall,
          s.resolveExprPath,
          lowerMatchToIf,
          s.isBindingMutable,
          s.bindingKind,
          s.bindingValueKind,
          s.inferStructExprPath,
          s.applyStructArrayInfo,
          s.applyStructValueInfo,
          [&]() {
            scopeStack.push_back(s.setupStage.currentOnError);
            s.setupStage.currentOnError = std::nullopt;
            s.pushFileScope();
          },
          [&]() {
            s.emitFileScopeCleanup(s.setupStage.fileScopeStack.back());
            s.popFileScope();
            s.setupStage.currentOnError = scopeStack.back();
            scopeStack.pop_back();
          },
          isReturnCall,
          isBlockCall,
          isMatchCall,
          isIfCall,
          s.setupStage.function.instructions,
          handled,
          s.error)) {
    return false;
  }
  if (handled) {
    return true;
  }
  return std::nullopt;
}

} // namespace

std::optional<bool> tryEmitOperatorExpr(const OperatorExprServices &services,
                                        const HirExprView &expr,
                                        const LocalMap &localsIn) {
  using Rule = RuleResult (*)(const OperatorExprServices &, const HirExprView &, const LocalMap &);
  static constexpr Rule Rules[] = {simdRule,
                                   arithmeticRule,
                                   comparisonRule,
                                   clampMinMaxTrigRule,
                                   arcHyperbolicRule,
                                   powAbsSignRule,
                                   saturateRoundingRootsRule,
                                   conversionsAndCallsRule,
                                   controlTailRule};
  for (const Rule rule : Rules) {
    if (const RuleResult result = rule(services, expr, localsIn); result.has_value()) {
      return result;
    }
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
