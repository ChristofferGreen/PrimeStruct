#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/TypeCheckerInference.h"
#include "typecheck/TypeCheckerExprs.h"
#include "statements/SemanticsValidatorStatementLoopCountStep.h"

#include <algorithm>
#include <unordered_set>

namespace primec::semantics {

namespace {

// Whether the block ends control flow with `return`, so control does not fall out of it.
bool branchEndsWithReturn(const Expr &block) {
  for (const Expr &stmt : block.bodyArguments()) {
    if (stmt.kind() != Expr::Kind::Call || stmt.isBinding) {
      continue;
    }
    if (stmt.name() == "return" || stmt.name() == "/return") {
      return true;
    }
    if ((stmt.name() == "if" || stmt.name() == "/if") && stmt.args().size() == 3 &&
        branchEndsWithReturn(stmt.args()[1]) && branchEndsWithReturn(stmt.args()[2])) {
      return true;
    }
  }
  return false;
}

ReturnKind returnKindForStatementControlFlowBinding(const BindingInfo &binding) {
  if (binding.typeName == "Reference") {
    std::string base;
    std::string arg;
    if (splitTemplateTypeName(binding.typeTemplateArg, base, arg) && base == "array") {
      std::vector<std::string> args;
      if (splitTopLevelTemplateArgs(arg, args) && args.size() == 1) {
        return ReturnKind::Array;
      }
    }
    return returnKindForTypeName(binding.typeTemplateArg);
  }
  return returnKindForTypeName(binding.typeName);
}

bool isLoopBlockEnvelope(const Expr &candidate) {
  if (candidate.kind() != Expr::Kind::Call || candidate.isBinding || candidate.isMethodCall) {
    return false;
  }
  if (!candidate.args().empty() || !candidate.templateArgs().empty()) {
    return false;
  }
  if (!candidate.hasBodyArguments && candidate.bodyArguments().empty()) {
    return false;
  }
  return true;
}

bool isBoolLiteralFalse(const Expr &expr) {
  return expr.kind() == Expr::Kind::BoolLiteral && !expr.boolValue;
}

} // namespace

bool TypeCheckerStatements::validateControlFlowStatement(
    const std::vector<ParameterInfo> &params,
    std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &stmt,
    ReturnKind returnKind,
    bool allowReturn,
    bool allowBindings,
    bool *sawReturn,
    const std::string &namespacePrefix,
    const std::vector<Expr> *enclosingStatements,
    size_t statementIndex,
    bool &handled) {
  handled = false;
  auto failStatementDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(stmt, std::move(message));
  };

  bool handledPickStatement = false;
  if (!exprs_.validatePickStatement(params,
                                    locals,
                                    stmt,
                                    returnKind,
                                    allowReturn,
                                    allowBindings,
                                    sawReturn,
                                    namespacePrefix,
                                    enclosingStatements,
                                    statementIndex,
                                    handledPickStatement)) {
    return false;
  }
  if (handledPickStatement) {
    handled = true;
    return true;
  }

  if (isMatchCall(stmt)) {
    handled = true;
    Expr expanded;
    if (!lowerMatchToIf(stmt, expanded, diagnostics_.error())) {
      return false;
    }
    return validateStatement(params,
                             locals,
                             expanded,
                             returnKind,
                             allowReturn,
                             allowBindings,
                             sawReturn,
                             namespacePrefix,
                             enclosingStatements,
                             statementIndex);
  }

  if (isIfCall(stmt)) {
    handled = true;
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic("if does not accept trailing block arguments");
    }
    if (stmt.args().size() != 3) {
      return failStatementDiagnostic("if requires condition, then, else");
    }
    const Expr &cond = stmt.args()[0];
    const Expr &thenArg = stmt.args()[1];
    const Expr &elseArg = stmt.args()[2];
    if (!exprs_.validateExpr(params, locals, cond)) {
      return false;
    }
    ReturnKind condKind = inference_.inferExprReturnKind(cond, params, locals);
    if (condKind != ReturnKind::Bool) {
      return failStatementDiagnostic("if condition requires bool");
    }
    const std::vector<Expr> *postMergeStatements = enclosingStatements;
    const size_t postMergeStartIndex = enclosingStatements == nullptr
                                           ? 0
                                           : std::min(statementIndex + 1, enclosingStatements->size());
    auto validateBranch = [&](const Expr &branch) -> bool {
      if (!isIfBlockEnvelope(branch)) {
        return failStatementDiagnostic("if branches require block envelopes");
      }
      LocalBindingScope branchScope(state_, locals);
      BorrowEndScope borrowScope(state_.currentValidationState.borrowState,
                                 state_.currentValidationState.borrowState.endedReferenceBorrows);
      for (size_t bodyIndex = 0; bodyIndex < branch.bodyArguments().size(); ++bodyIndex) {
        const Expr &bodyExpr = branch.bodyArguments()[bodyIndex];
        BorrowContinuationScope continuationScope(state_.currentValidationState.borrowState,
                                                  &bodyExpr);
        continuationScope.push(&branch.bodyArguments(), bodyIndex + 1);
        continuationScope.push(postMergeStatements, postMergeStartIndex);
        if (!validateStatement(params,
                               locals,
                               bodyExpr,
                               returnKind,
                               allowReturn,
                               allowBindings,
                               sawReturn,
                               namespacePrefix,
                               &branch.bodyArguments(),
                               bodyIndex)) {
          return false;
        }
        borrowChecker_.expireReferenceBorrowsForRanges(
            params,
            locals,
            state_.currentValidationState.borrowState.tailLivenessRanges,
            state_.currentValidationState.borrowState);
      }
      return true;
    };
    // Moves and task-handle waits are tracked per path: each branch starts from the state before
    // the `if`, checks any branch-local handles on fallthrough, and merges surviving handles.
    const std::unordered_set<std::string> movedBefore =
        state_.currentValidationState.borrowState.movedBindings;
    const auto taskHandlesBefore = state_.currentValidationState.borrowState.taskHandles;
    if (!validateBranch(thenArg)) {
      return false;
    }
    const bool thenReturns = branchEndsWithReturn(thenArg);
    if (!thenReturns &&
        !borrowChecker_.checkBranchLocalTaskHandles(
            taskHandlesBefore, state_.currentValidationState.borrowState.taskHandles, thenArg)) {
      return false;
    }
    const auto taskHandlesAfterThen = state_.currentValidationState.borrowState.taskHandles;
    std::unordered_set<std::string> movedAfter;
    if (!thenReturns) {
      movedAfter = state_.currentValidationState.borrowState.movedBindings;
    }
    state_.currentValidationState.borrowState.movedBindings = movedBefore;
    state_.currentValidationState.borrowState.taskHandles = taskHandlesBefore;
    if (!validateBranch(elseArg)) {
      return false;
    }
    const bool elseReturns = branchEndsWithReturn(elseArg);
    if (!elseReturns &&
        !borrowChecker_.checkBranchLocalTaskHandles(
            taskHandlesBefore, state_.currentValidationState.borrowState.taskHandles, elseArg)) {
      return false;
    }
    const auto taskHandlesAfterElse = state_.currentValidationState.borrowState.taskHandles;
    if (!elseReturns) {
      movedAfter.insert(state_.currentValidationState.borrowState.movedBindings.begin(),
                        state_.currentValidationState.borrowState.movedBindings.end());
    } else if (thenReturns) {
      movedAfter = movedBefore;
    }
    state_.currentValidationState.borrowState.movedBindings = std::move(movedAfter);
    borrowChecker_.mergeIfTaskHandles(taskHandlesBefore,
                                      taskHandlesAfterThen,
                                      thenReturns,
                                      taskHandlesAfterElse,
                                      elseReturns,
                                      state_.currentValidationState.borrowState);
    return true;
  }

  auto validateLoopBody = [&](const Expr &body,
                              std::unordered_map<std::string, BindingInfo> &activeLocals,
                              const std::vector<Expr> &boundaryStatements,
                              bool includeNextIterationBody) -> bool {
    if (!isLoopBlockEnvelope(body)) {
      return failStatementDiagnostic("loop body requires a block envelope");
    }
    const std::unordered_set<std::string> movedBefore =
        state_.currentValidationState.borrowState.movedBindings;
    std::unordered_set<std::string> outerBindings;
    for (const auto &entry : activeLocals) {
      outerBindings.insert(entry.first);
    }
    LocalBindingScope bodyScope(state_, activeLocals);
    const std::vector<Expr> *postLoopStatements = enclosingStatements;
    const size_t postLoopStartIndex =
        enclosingStatements == nullptr ? 0
                                       : std::min(statementIndex + 1, enclosingStatements->size());
    BorrowEndScope borrowScope(state_.currentValidationState.borrowState,
                               state_.currentValidationState.borrowState.endedReferenceBorrows);
    for (size_t bodyIndex = 0; bodyIndex < body.bodyArguments().size(); ++bodyIndex) {
      const Expr &bodyExpr = body.bodyArguments()[bodyIndex];
      BorrowContinuationScope continuationScope(state_.currentValidationState.borrowState,
                                                &bodyExpr);
      continuationScope.push(&body.bodyArguments(), bodyIndex + 1);
      continuationScope.push(&boundaryStatements, 0);
      continuationScope.push(postLoopStatements, postLoopStartIndex);
      if (includeNextIterationBody) {
        continuationScope.push(&body.bodyArguments(), 0);
      }
      if (!validateStatement(params,
                             activeLocals,
                             bodyExpr,
                             returnKind,
                             allowReturn,
                             allowBindings,
                             sawReturn,
                             namespacePrefix,
                             &body.bodyArguments(),
                             bodyIndex)) {
        return false;
      }
      borrowChecker_.expireReferenceBorrowsForRanges(
          params,
          activeLocals,
          state_.currentValidationState.borrowState.tailLivenessRanges,
          state_.currentValidationState.borrowState);
    }
    // A binding from outside the loop that the body moves and does not reassign would be used
    // after the move on the next iteration.
    if (!branchEndsWithReturn(body)) {
      for (const std::string &name : state_.currentValidationState.borrowState.movedBindings) {
        if (movedBefore.count(name) == 0 &&
            (outerBindings.count(name) > 0 || findParamBinding(params, name) != nullptr)) {
          std::string message = "use-after-move: " + name + " (moved in an earlier loop iteration)";
          if (const auto site =
                  state_.currentValidationState.borrowState.moveArgumentSites.find(name);
              site != state_.currentValidationState.borrowState.moveArgumentSites.end() &&
              site->second.line > 0) {
            message += " at " + std::to_string(site->second.line) + ":" +
                       std::to_string(site->second.column);
          }
          message += "; assign " + name +
                     " a new value later in the loop body, or move a copy made inside the loop";
          return failStatementDiagnostic(std::move(message));
        }
      }
    }
    return true;
  };

  auto canIterateMoreThanOnce = [&](const Expr &countExpr, bool allowBoolCount) -> bool {
    return runSemanticsValidatorStatementCanIterateMoreThanOnceStep(countExpr, allowBoolCount);
  };

  if (isLoopCall(stmt)) {
    handled = true;
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs().empty()) {
      return failStatementDiagnostic("loop does not accept template arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic("loop does not accept trailing block arguments");
    }
    if (stmt.args().size() != 2) {
      return failStatementDiagnostic("loop requires count and body");
    }
    const Expr &count = stmt.args()[0];
    if (!exprs_.validateExpr(params, locals, count)) {
      return false;
    }
    ReturnKind countKind = inference_.inferExprReturnKind(count, params, locals);
    if (countKind != ReturnKind::Int && countKind != ReturnKind::Int64 && (countKind != ReturnKind::UInt64 && countKind != ReturnKind::UInt8)) {
      return failStatementDiagnostic("loop count requires integer");
    }
    if (runSemanticsValidatorStatementIsNegativeIntegerLiteralStep(count)) {
      return failStatementDiagnostic("loop count must be non-negative");
    }
    const bool includeNextIterationBody = canIterateMoreThanOnce(count, false);
    return validateLoopBody(stmt.args()[1], locals, {}, includeNextIterationBody);
  }

  if (isWhileCall(stmt)) {
    handled = true;
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs().empty()) {
      return failStatementDiagnostic("while does not accept template arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic("while does not accept trailing block arguments");
    }
    if (stmt.args().size() != 2) {
      return failStatementDiagnostic("while requires condition and body");
    }
    const Expr &cond = stmt.args()[0];
    if (!exprs_.validateExpr(params, locals, cond)) {
      return false;
    }
    ReturnKind condKind = inference_.inferExprReturnKind(cond, params, locals);
    if (condKind != ReturnKind::Bool) {
      return failStatementDiagnostic("while condition requires bool");
    }
    std::vector<Expr> boundaryStatements;
    const bool conditionAlwaysFalse = isBoolLiteralFalse(cond);
    if (!conditionAlwaysFalse) {
      boundaryStatements.push_back(cond);
    }
    return validateLoopBody(stmt.args()[1], locals, boundaryStatements, !conditionAlwaysFalse);
  }

  if (isForCall(stmt)) {
    handled = true;
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs().empty()) {
      return failStatementDiagnostic("for does not accept template arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic("for does not accept trailing block arguments");
    }
    if (stmt.args().size() != 4) {
      return failStatementDiagnostic("for requires init, condition, step, and body");
    }
    LocalBindingScope forScope(state_, locals);
    if (!validateStatement(params,
                           locals,
                           stmt.args()[0],
                           returnKind,
                           false,
                           allowBindings,
                           nullptr,
                           namespacePrefix)) {
      return false;
    }
    if (!validateRangeForElementType(params, locals, stmt)) {
      return false;
    }
    const Expr &cond = stmt.args()[1];
    if (cond.isBinding) {
      if (!validateStatement(
              params, locals, cond, returnKind, false, allowBindings, nullptr, namespacePrefix)) {
        return false;
      }
      auto it = locals.find(cond.name());
      ReturnKind condKind = it == locals.end() ? ReturnKind::Unknown
                                               : returnKindForStatementControlFlowBinding(it->second);
      if (condKind != ReturnKind::Bool) {
        return failStatementDiagnostic("for condition requires bool");
      }
    } else {
      if (!exprs_.validateExpr(params, locals, cond)) {
        return false;
      }
      ReturnKind condKind = inference_.inferExprReturnKind(cond, params, locals);
      if (condKind != ReturnKind::Bool) {
        return failStatementDiagnostic("for condition requires bool");
      }
    }
    if (!validateStatement(params,
                           locals,
                           stmt.args()[2],
                           returnKind,
                           false,
                           allowBindings,
                           nullptr,
                           namespacePrefix)) {
      return false;
    }
    std::vector<Expr> boundaryStatements;
    const bool conditionAlwaysFalse = !cond.isBinding && isBoolLiteralFalse(cond);
    if (!conditionAlwaysFalse) {
      boundaryStatements.push_back(stmt.args()[2]);
      boundaryStatements.push_back(cond);
    }
    return validateLoopBody(stmt.args()[3], locals, boundaryStatements, !conditionAlwaysFalse);
  }

  if (isRepeatCall(stmt)) {
    handled = true;
    if (!stmt.hasBodyArguments) {
      return failStatementDiagnostic("repeat requires block arguments");
    }
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs().empty()) {
      return failStatementDiagnostic("repeat does not accept template arguments");
    }
    if (stmt.args().size() != 1) {
      return failStatementDiagnostic("repeat requires exactly one argument");
    }
    const Expr &count = stmt.args().front();
    if (!exprs_.validateExpr(params, locals, count)) {
      return false;
    }
    ReturnKind countKind = inference_.inferExprReturnKind(count, params, locals);
    if (countKind != ReturnKind::Int && countKind != ReturnKind::Int64 && (countKind != ReturnKind::UInt64 && countKind != ReturnKind::UInt8) &&
        countKind != ReturnKind::Bool) {
      return failStatementDiagnostic("repeat count requires integer or bool");
    }
    const bool includeNextIterationBody = canIterateMoreThanOnce(count, true);
    Expr repeatBody;
    repeatBody.setKind(Expr::Kind::Call);
    repeatBody.setName("repeat_body");
    repeatBody.mutableBodyArguments() = stmt.bodyArguments();
    repeatBody.hasBodyArguments = stmt.hasBodyArguments;
    return validateLoopBody(repeatBody, locals, {}, includeNextIterationBody);
  }

  return true;
}

} // namespace primec::semantics
