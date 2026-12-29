#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirExprView.h"
#include "operators/IrLowererOperatorConversionsAndCallsHelpers.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "bindings/IrLowererBindingAdapters.h"

namespace primec::ir_lowerer {

bool emitConversionsAndCallsControlExprTail(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ExprLocalsPredicateFn &emitExpr,
    const EmitConversionsAndCallsStatementWithLocalsFn &emitStatement,
    const InferConversionsAndCallsExprKindWithLocalsFn &inferExprKind,
    const CombineConversionsAndCallsNumericKindsFn &combineNumericKinds,
    const HasConversionsAndCallsNamedArgumentsFn &hasNamedArguments,
    const ResolveConversionsAndCallsDefinitionCallFn &resolveDefinitionCall,
    const ExprStringFn &resolveExprPath,
    const LowerConversionsAndCallsMatchToIfFn &lowerMatchToIf,
    const ExprPredicateFn &isBindingMutable,
    const ConversionsAndCallsBindingKindFn &bindingKind,
    const ConversionsAndCallsBindingValueKindFn &bindingValueKind,
    const InferConversionsAndCallsStructExprPathFn &inferStructExprPath,
    const ExprLocalInfoVisitorFn &applyStructArrayInfo,
    const ExprLocalInfoVisitorFn &applyStructValueInfo,
    const ActionFn &enterScopedBlock,
    const ActionFn &exitScopedBlock,
    const ExprPredicateFn &isReturnCall,
    const ExprPredicateFn &isBlockCall,
    const ExprPredicateFn &isMatchCall,
    const ExprPredicateFn &isIfCall,
    std::vector<IrInstruction> &instructions,
    bool &handled,
    std::string &error) {
  handled = true;
  if (isBlockCall(expr) && expr.hasBodyArguments) {
    if (!expr.args().empty() || !expr.templateArgs().empty() ||
        hasNamedArguments(expr.argNames())) {
      error = "block expression does not accept arguments";
      return false;
    }
    if (resolveDefinitionCall(expr) != nullptr) {
      error = "block arguments require a definition target: " + resolveExprPath(expr);
      return false;
    }
    if (expr.bodyArguments().empty()) {
      error = "block expression requires a value";
      return false;
    }
    LocalMap blockLocals = localsIn;
    // A value that is a local the block declared leaves with the value: the binding outside takes it over, so the
    // scope must not destroy it too. A local of an outer scope stays owned there.
    const auto emitBlockValue = [&](const HirExprView &valueExpr) {
      if (!emitExpr(valueExpr, blockLocals)) {
        return false;
      }
      if (valueExpr.kind() == HirExprKind::Name &&
          localsIn.find(valueExpr.name()) == localsIn.end()) {
        emitReleaseDropFlag(blockLocals, valueExpr.name(), [&](IrOpcode op, uint64_t imm) {
          IrLowererFunctionEmitter(instructions).emit(op, imm);
        });
      }
      return true;
    };
    for (size_t i = 0; i < expr.bodyArguments().size(); ++i) {
      const HirExprView bodyStmt = expr.bodyArguments()[i];
      const bool isLast = (i + 1 == expr.bodyArguments().size());
      if (bodyStmt.isBinding) {
        if (isLast) {
          error = "block expression must end with an expression";
          return false;
        }
        if (!emitStatement(bodyStmt, blockLocals)) {
          return false;
        }
        continue;
      }
      if (isReturnCall(bodyStmt)) {
        if (bodyStmt.args().size() != 1) {
          error = "return requires a value in block expression";
          return false;
        }
        return emitBlockValue(bodyStmt.args().front());
      }
      if (isLast) {
        return emitBlockValue(bodyStmt);
      }
      if (!emitStatement(bodyStmt, blockLocals)) {
        return false;
      }
    }
    error = "block expression requires a value";
    return false;
  }

  if (isMatchCall(expr)) {
    HirBuiltExpr expanded;
    if (!lowerMatchToIf(expr, expanded, error)) {
      return false;
    }
    return emitExpr(expanded, localsIn);
  }

  if (isIfCall(expr)) {
    if (expr.args().size() != 3) {
      error = "if requires condition, then, else";
      return false;
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      error = "if does not accept trailing block arguments";
      return false;
    }

    const HirExprView cond = expr.args()[0];
    const HirExprView thenArg = expr.args()[1];
    const HirExprView elseArg = expr.args()[2];
    auto isIfBlockEnvelope = [&](const HirExprView &candidate) -> bool {
      if (candidate.kind() != HirExprKind::Call || candidate.isBinding || candidate.isMethodCall) {
        return false;
      }
      if (!candidate.args().empty() || !candidate.templateArgs().empty() ||
          hasNamedArguments(candidate.argNames())) {
        return false;
      }
      if (!candidate.hasBodyArguments && candidate.bodyArguments().empty()) {
        return false;
      }
      return true;
    };

    if (!isIfBlockEnvelope(thenArg) || !isIfBlockEnvelope(elseArg)) {
      error = "if branches require block envelopes";
      return false;
    }

    auto inferRecoveredExprKind = [&](const HirExprView &candidateExpr,
                                      const LocalMap &candidateLocals) -> LocalInfo::ValueKind {
      LocalInfo::ValueKind kind = inferExprKind(candidateExpr, candidateLocals);
      if (kind == LocalInfo::ValueKind::Unknown) {
        std::string builtinComparison;
        if (getBuiltinComparisonName(candidateExpr, builtinComparison)) {
          kind = LocalInfo::ValueKind::Bool;
        }
      }
      return kind;
    };
    auto inferBranchValueKind = [&](const HirExprView &candidate,
                                    const LocalMap &localsBase) -> LocalInfo::ValueKind {
      LocalMap branchLocals = localsBase;
      bool sawValue = false;
      LocalInfo::ValueKind lastKind = LocalInfo::ValueKind::Unknown;
      for (const auto &bodyExpr : candidate.bodyArguments()) {
        if (bodyExpr.isBinding) {
          if (bodyExpr.args().size() != 1) {
            return LocalInfo::ValueKind::Unknown;
          }
          LocalInfo info;
          info.index = 0;
          info.isMutable = isBindingMutable(bodyExpr);
          info.kind = bindingKind(bodyExpr);
          LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
          if (bindingSpellsTypeInHir(bodyExpr)) {
            valueKind = bindingValueKind(bodyExpr, info.kind);
          } else if (bodyExpr.args().size() == 1 && info.kind == LocalInfo::Kind::Value) {
            valueKind = inferRecoveredExprKind(bodyExpr.args().front(), branchLocals);
            if (valueKind == LocalInfo::ValueKind::Unknown) {
              std::string inferredStruct =
                  inferStructExprPath(bodyExpr.args().front(), branchLocals);
              if (!inferredStruct.empty()) {
                info.structTypeName = inferredStruct;
              } else {
                valueKind = LocalInfo::ValueKind::Int32;
              }
            }
          }
          info.valueKind = valueKind;
          applyStructArrayInfo(bodyExpr, info);
          applyStructValueInfo(bodyExpr, info);
          if (info.structTypeName.empty() && info.kind == LocalInfo::Kind::Value &&
              info.valueKind == LocalInfo::ValueKind::Unknown && bodyExpr.args().size() == 1) {
            std::string inferredStruct = inferStructExprPath(bodyExpr.args().front(), branchLocals);
            if (!inferredStruct.empty()) {
              info.structTypeName = inferredStruct;
            } else {
              info.valueKind = LocalInfo::ValueKind::Int32;
            }
          }
          branchLocals.emplace(bodyExpr.name(), info);
          continue;
        }
        if (isReturnCall(bodyExpr)) {
          if (bodyExpr.args().size() != 1) {
            return LocalInfo::ValueKind::Unknown;
          }
          return inferRecoveredExprKind(bodyExpr.args().front(), branchLocals);
        }
        sawValue = true;
        lastKind = inferRecoveredExprKind(bodyExpr, branchLocals);
      }
      return sawValue ? lastKind : LocalInfo::ValueKind::Unknown;
    };
    auto inferBranchValueTypeInfo = [&](const HirExprView &candidate,
                                        const LocalMap &localsBase) -> StatementBindingTypeInfo {
      StatementBindingTypeInfo info;
      HirExprPtr valueExpr = HirExprPtr(candidate);
      if (isIfBlockEnvelope(candidate)) {
        valueExpr = nullptr;
        for (const auto &bodyExpr : candidate.bodyArguments()) {
          if (bodyExpr.isBinding) {
            continue;
          }
          if (isReturnCall(bodyExpr)) {
            if (bodyExpr.args().size() != 1) {
              return info;
            }
            valueExpr = HirExprPtr(bodyExpr.args().front());
            break;
          }
          valueExpr = HirExprPtr(bodyExpr);
        }
      }
      if (valueExpr == nullptr) {
        return info;
      }
      HirBuiltExpr syntheticBinding;
      syntheticBinding.isBinding = true;
      // The binding stands for the value: its type is the HIR type of that expression.
      syntheticBinding.rewrittenFromNodeId = valueExpr->hirNodeId();
      syntheticBinding.mutableArgs().push_back(valueExpr->toExpr());
      return inferStatementBindingTypeInfo(syntheticBinding,
                                           *valueExpr,
                                           localsBase,
                                           bindingKind,
                                           bindingValueKind,
                                           inferExprKind,
                                           resolveDefinitionCall);
    };
    auto branchTypeInfoCompatible = [&](const StatementBindingTypeInfo &left,
                                        const StatementBindingTypeInfo &right) {
      if (left.kind != right.kind) {
        return false;
      }
      if (left.kind == LocalInfo::Kind::Value &&
          left.keyValueKeyKind != LocalInfo::ValueKind::Unknown) {
        return left.keyValueKeyKind == right.keyValueKeyKind &&
               left.keyValueValueKind == right.keyValueValueKind;
      }
      if (left.kind == LocalInfo::Kind::Value) {
        if (!left.structTypeName.empty() || !right.structTypeName.empty()) {
          return !left.structTypeName.empty() &&
                 left.structTypeName == right.structTypeName;
        }
        return left.valueKind != LocalInfo::ValueKind::Unknown &&
               left.valueKind == right.valueKind;
      }
      return left.valueKind == right.valueKind &&
             left.structTypeName == right.structTypeName;
    };

    auto emitBranchValue = [&](const HirExprView &candidate, const LocalMap &localsBase) -> bool {
      if (!isIfBlockEnvelope(candidate)) {
        return emitExpr(candidate, localsBase);
      }
      if (candidate.bodyArguments().empty()) {
        error = "if branch blocks must produce a value";
        return false;
      }

      enterScopedBlock();
      auto leaveScope = [&]() { exitScopedBlock(); };

      LocalMap branchLocals = localsBase;
      for (size_t i = 0; i < candidate.bodyArguments().size(); ++i) {
        const HirExprView bodyStmt = candidate.bodyArguments()[i];
        const bool isLast = (i + 1 == candidate.bodyArguments().size());
        if (bodyStmt.isBinding) {
          if (isLast) {
            error = "if branch blocks must end with an expression";
            leaveScope();
            return false;
          }
          if (!emitStatement(bodyStmt, branchLocals)) {
            leaveScope();
            return false;
          }
          continue;
        }
        if (isReturnCall(bodyStmt)) {
          if (bodyStmt.args().size() != 1) {
            error = "return requires a value in if branch";
            leaveScope();
            return false;
          }
          bool ok = emitExpr(bodyStmt.args().front(), branchLocals);
          leaveScope();
          return ok;
        }
        if (isLast) {
          bool ok = emitExpr(bodyStmt, branchLocals);
          leaveScope();
          return ok;
        }
        if (!emitStatement(bodyStmt, branchLocals)) {
          leaveScope();
          return false;
        }
      }

      leaveScope();
      error = "if branch blocks must produce a value";
      return false;
    };

    if (!emitExpr(cond, localsIn)) {
      return false;
    }
    LocalInfo::ValueKind condKind = inferExprKind(cond, localsIn);
    if (condKind == LocalInfo::ValueKind::Unknown) {
      std::string builtinComparison;
      if (getBuiltinComparisonName(cond, builtinComparison)) {
        condKind = LocalInfo::ValueKind::Bool;
      }
    }
    const bool isIntegralCondition =
        condKind == LocalInfo::ValueKind::Int32 || condKind == LocalInfo::ValueKind::Int64 ||
        (condKind == LocalInfo::ValueKind::UInt64 || condKind == LocalInfo::ValueKind::UInt8);
    if (condKind != LocalInfo::ValueKind::Bool && !isIntegralCondition) {
      error = "if condition requires bool";
      return false;
    }

    LocalInfo::ValueKind thenKind = inferBranchValueKind(thenArg, localsIn);
    LocalInfo::ValueKind elseKind = inferBranchValueKind(elseArg, localsIn);
    const StatementBindingTypeInfo thenInfo = inferBranchValueTypeInfo(thenArg, localsIn);
    const StatementBindingTypeInfo elseInfo = inferBranchValueTypeInfo(elseArg, localsIn);
    LocalInfo::ValueKind resultKind = LocalInfo::ValueKind::Unknown;
    // The struct a branch yields: its one value expression, when the block declares no locals of its own.
    auto branchStructPath = [&](const HirExprView &candidate,
                                const LocalMap &localsBase) -> std::string {
      if (candidate.bodyArguments().size() != 1 || candidate.bodyArguments().front().isBinding) {
        return {};
      }
      const HirExprView valueExpr = candidate.bodyArguments().front();
      return inferStructExprPath(isReturnCall(valueExpr) && valueExpr.args().size() == 1
                                     ? valueExpr.args().front()
                                     : valueExpr,
                                 localsBase);
    };
    const std::string thenStruct = branchStructPath(thenArg, localsIn);
    if (!thenStruct.empty() && thenStruct == branchStructPath(elseArg, localsIn)) {
      // Branches of one struct type both leave the address of the value on the stack.
      resultKind = LocalInfo::ValueKind::Int64;
    } else if (branchTypeInfoCompatible(thenInfo, elseInfo)) {
      resultKind = thenInfo.valueKind;
    } else if (thenKind == elseKind) {
      resultKind = thenKind;
    } else {
      resultKind = combineNumericKinds(thenKind, elseKind);
    }
    if (resultKind == LocalInfo::ValueKind::Unknown) {
      error = "if branches must return compatible types";
      return false;
    }

    size_t jumpIfZeroIndex = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    if (!emitBranchValue(thenArg, localsIn)) {
      return false;
    }
    size_t jumpEndIndex = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
    size_t elseIndex = IrLowererFunctionEmitter(instructions).currentPosition();
    patchJumpTarget(
        instructions, jumpIfZeroIndex, static_cast<uint64_t>(static_cast<int32_t>(elseIndex)));
    if (!emitBranchValue(elseArg, localsIn)) {
      return false;
    }
    size_t endIndex = IrLowererFunctionEmitter(instructions).currentPosition();
    patchJumpTarget(
        instructions, jumpEndIndex, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
    return true;
  }

  handled = false;
  return true;
}

} // namespace primec::ir_lowerer
