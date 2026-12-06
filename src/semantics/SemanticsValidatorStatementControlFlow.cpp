#include "SemanticsValidator.h"
#include "SemanticsValidatorStatementLoopCountStep.h"

#include <algorithm>
#include <unordered_set>

namespace primec::semantics {

namespace {

// Whether the block ends control flow with `return`, so control does not fall out of it.
bool branchEndsWithReturn(const Expr &block) {
  for (const Expr &stmt : block.bodyArguments) {
    if (stmt.kind != Expr::Kind::Call || stmt.isBinding) {
      continue;
    }
    if (stmt.name == "return" || stmt.name == "/return") {
      return true;
    }
    if ((stmt.name == "if" || stmt.name == "/if") && stmt.args.size() == 3 &&
        branchEndsWithReturn(stmt.args[1]) && branchEndsWithReturn(stmt.args[2])) {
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
  if (candidate.kind != Expr::Kind::Call || candidate.isBinding || candidate.isMethodCall) {
    return false;
  }
  if (!candidate.args.empty() || !candidate.templateArgs.empty()) {
    return false;
  }
  if (!candidate.hasBodyArguments && candidate.bodyArguments.empty()) {
    return false;
  }
  return true;
}

bool isBoolLiteralFalse(const Expr &expr) {
  return expr.kind == Expr::Kind::BoolLiteral && !expr.boolValue;
}

} // namespace

bool SemanticsValidator::validateControlFlowStatement(const std::vector<ParameterInfo> &params,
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
    return failExprDiagnostic(stmt, std::move(message));
  };

  bool handledPickStatement = false;
  if (!validatePickStatement(params,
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
    if (!lowerMatchToIf(stmt, expanded, error_)) {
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
    if (hasNamedArguments(stmt.argNames)) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments.empty()) {
      return failStatementDiagnostic("if does not accept trailing block arguments");
    }
    if (stmt.args.size() != 3) {
      return failStatementDiagnostic("if requires condition, then, else");
    }
    const Expr &cond = stmt.args[0];
    const Expr &thenArg = stmt.args[1];
    const Expr &elseArg = stmt.args[2];
    if (!validateExpr(params, locals, cond)) {
      return false;
    }
    ReturnKind condKind = inferExprReturnKind(cond, params, locals);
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
      LocalBindingScope branchScope(*this, locals);
      BorrowEndScope borrowScope(currentValidationState_.borrowState,
                                 currentValidationState_.borrowState.endedReferenceBorrows);
      for (size_t bodyIndex = 0; bodyIndex < branch.bodyArguments.size(); ++bodyIndex) {
        const Expr &bodyExpr = branch.bodyArguments[bodyIndex];
        BorrowContinuationScope continuationScope(currentValidationState_.borrowState, &bodyExpr);
        continuationScope.push(&branch.bodyArguments, bodyIndex + 1);
        continuationScope.push(postMergeStatements, postMergeStartIndex);
        if (!validateStatement(params,
                               locals,
                               bodyExpr,
                               returnKind,
                               allowReturn,
                               allowBindings,
                               sawReturn,
                               namespacePrefix,
                               &branch.bodyArguments,
                               bodyIndex)) {
          return false;
        }
        borrowChecker_.expireReferenceBorrowsForRanges(
            params,
            locals,
            currentValidationState_.borrowState.tailLivenessRanges,
            currentValidationState_.borrowState);
      }
      return true;
    };
    // Moves and task-handle waits are tracked per path: each branch starts from the state before
    // the `if`, checks any branch-local handles on fallthrough, and merges surviving handles.
    const std::unordered_set<std::string> movedBefore =
        currentValidationState_.borrowState.movedBindings;
    const auto taskHandlesBefore = currentValidationState_.borrowState.taskHandles;
    if (!validateBranch(thenArg)) {
      return false;
    }
    const bool thenReturns = branchEndsWithReturn(thenArg);
    if (!thenReturns &&
        !borrowChecker_.checkBranchLocalTaskHandles(
            taskHandlesBefore, currentValidationState_.borrowState.taskHandles, thenArg)) {
      return false;
    }
    const auto taskHandlesAfterThen = currentValidationState_.borrowState.taskHandles;
    std::unordered_set<std::string> movedAfter;
    if (!thenReturns) {
      movedAfter = currentValidationState_.borrowState.movedBindings;
    }
    currentValidationState_.borrowState.movedBindings = movedBefore;
    currentValidationState_.borrowState.taskHandles = taskHandlesBefore;
    if (!validateBranch(elseArg)) {
      return false;
    }
    const bool elseReturns = branchEndsWithReturn(elseArg);
    if (!elseReturns &&
        !borrowChecker_.checkBranchLocalTaskHandles(
            taskHandlesBefore, currentValidationState_.borrowState.taskHandles, elseArg)) {
      return false;
    }
    const auto taskHandlesAfterElse = currentValidationState_.borrowState.taskHandles;
    if (!elseReturns) {
      movedAfter.insert(currentValidationState_.borrowState.movedBindings.begin(),
                        currentValidationState_.borrowState.movedBindings.end());
    } else if (thenReturns) {
      movedAfter = movedBefore;
    }
    currentValidationState_.borrowState.movedBindings = std::move(movedAfter);
    borrowChecker_.mergeIfTaskHandles(taskHandlesBefore,
                                      taskHandlesAfterThen,
                                      thenReturns,
                                      taskHandlesAfterElse,
                                      elseReturns,
                                      currentValidationState_.borrowState);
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
        currentValidationState_.borrowState.movedBindings;
    std::unordered_set<std::string> outerBindings;
    for (const auto &entry : activeLocals) {
      outerBindings.insert(entry.first);
    }
    LocalBindingScope bodyScope(*this, activeLocals);
    const std::vector<Expr> *postLoopStatements = enclosingStatements;
    const size_t postLoopStartIndex =
        enclosingStatements == nullptr ? 0
                                       : std::min(statementIndex + 1, enclosingStatements->size());
    BorrowEndScope borrowScope(currentValidationState_.borrowState,
                               currentValidationState_.borrowState.endedReferenceBorrows);
    for (size_t bodyIndex = 0; bodyIndex < body.bodyArguments.size(); ++bodyIndex) {
      const Expr &bodyExpr = body.bodyArguments[bodyIndex];
      BorrowContinuationScope continuationScope(currentValidationState_.borrowState, &bodyExpr);
      continuationScope.push(&body.bodyArguments, bodyIndex + 1);
      continuationScope.push(&boundaryStatements, 0);
      continuationScope.push(postLoopStatements, postLoopStartIndex);
      if (includeNextIterationBody) {
        continuationScope.push(&body.bodyArguments, 0);
      }
      if (!validateStatement(params,
                             activeLocals,
                             bodyExpr,
                             returnKind,
                             allowReturn,
                             allowBindings,
                             sawReturn,
                             namespacePrefix,
                             &body.bodyArguments,
                             bodyIndex)) {
        return false;
      }
      borrowChecker_.expireReferenceBorrowsForRanges(
          params,
          activeLocals,
          currentValidationState_.borrowState.tailLivenessRanges,
          currentValidationState_.borrowState);
    }
    // A binding from outside the loop that the body moves and does not reassign would be used
    // after the move on the next iteration.
    if (!branchEndsWithReturn(body)) {
      for (const std::string &name : currentValidationState_.borrowState.movedBindings) {
        if (movedBefore.count(name) == 0 &&
            (outerBindings.count(name) > 0 || findParamBinding(params, name) != nullptr)) {
          std::string message = "use-after-move: " + name + " (moved in an earlier loop iteration)";
          if (const auto site = currentValidationState_.borrowState.moveArgumentSites.find(name);
              site != currentValidationState_.borrowState.moveArgumentSites.end() &&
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
    if (hasNamedArguments(stmt.argNames)) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs.empty()) {
      return failStatementDiagnostic("loop does not accept template arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments.empty()) {
      return failStatementDiagnostic("loop does not accept trailing block arguments");
    }
    if (stmt.args.size() != 2) {
      return failStatementDiagnostic("loop requires count and body");
    }
    const Expr &count = stmt.args[0];
    if (!validateExpr(params, locals, count)) {
      return false;
    }
    ReturnKind countKind = inferExprReturnKind(count, params, locals);
    if (countKind != ReturnKind::Int && countKind != ReturnKind::Int64 && (countKind != ReturnKind::UInt64 && countKind != ReturnKind::UInt8)) {
      return failStatementDiagnostic("loop count requires integer");
    }
    if (runSemanticsValidatorStatementIsNegativeIntegerLiteralStep(count)) {
      return failStatementDiagnostic("loop count must be non-negative");
    }
    const bool includeNextIterationBody = canIterateMoreThanOnce(count, false);
    return validateLoopBody(stmt.args[1], locals, {}, includeNextIterationBody);
  }

  if (isWhileCall(stmt)) {
    handled = true;
    if (hasNamedArguments(stmt.argNames)) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs.empty()) {
      return failStatementDiagnostic("while does not accept template arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments.empty()) {
      return failStatementDiagnostic("while does not accept trailing block arguments");
    }
    if (stmt.args.size() != 2) {
      return failStatementDiagnostic("while requires condition and body");
    }
    const Expr &cond = stmt.args[0];
    if (!validateExpr(params, locals, cond)) {
      return false;
    }
    ReturnKind condKind = inferExprReturnKind(cond, params, locals);
    if (condKind != ReturnKind::Bool) {
      return failStatementDiagnostic("while condition requires bool");
    }
    std::vector<Expr> boundaryStatements;
    const bool conditionAlwaysFalse = isBoolLiteralFalse(cond);
    if (!conditionAlwaysFalse) {
      boundaryStatements.push_back(cond);
    }
    return validateLoopBody(stmt.args[1], locals, boundaryStatements, !conditionAlwaysFalse);
  }

  if (isForCall(stmt)) {
    handled = true;
    if (hasNamedArguments(stmt.argNames)) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs.empty()) {
      return failStatementDiagnostic("for does not accept template arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments.empty()) {
      return failStatementDiagnostic("for does not accept trailing block arguments");
    }
    if (stmt.args.size() != 4) {
      return failStatementDiagnostic("for requires init, condition, step, and body");
    }
    LocalBindingScope forScope(*this, locals);
    if (!validateStatement(
            params, locals, stmt.args[0], returnKind, false, allowBindings, nullptr, namespacePrefix)) {
      return false;
    }
    const Expr &cond = stmt.args[1];
    if (cond.isBinding) {
      if (!validateStatement(
              params, locals, cond, returnKind, false, allowBindings, nullptr, namespacePrefix)) {
        return false;
      }
      auto it = locals.find(cond.name);
      ReturnKind condKind = it == locals.end() ? ReturnKind::Unknown
                                               : returnKindForStatementControlFlowBinding(it->second);
      if (condKind != ReturnKind::Bool) {
        return failStatementDiagnostic("for condition requires bool");
      }
    } else {
      if (!validateExpr(params, locals, cond)) {
        return false;
      }
      ReturnKind condKind = inferExprReturnKind(cond, params, locals);
      if (condKind != ReturnKind::Bool) {
        return failStatementDiagnostic("for condition requires bool");
      }
    }
    if (!validateStatement(
            params, locals, stmt.args[2], returnKind, false, allowBindings, nullptr, namespacePrefix)) {
      return false;
    }
    std::vector<Expr> boundaryStatements;
    const bool conditionAlwaysFalse = !cond.isBinding && isBoolLiteralFalse(cond);
    if (!conditionAlwaysFalse) {
      boundaryStatements.push_back(stmt.args[2]);
      boundaryStatements.push_back(cond);
    }
    return validateLoopBody(stmt.args[3], locals, boundaryStatements, !conditionAlwaysFalse);
  }

  if (isRepeatCall(stmt)) {
    handled = true;
    if (!stmt.hasBodyArguments) {
      return failStatementDiagnostic("repeat requires block arguments");
    }
    if (hasNamedArguments(stmt.argNames)) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs.empty()) {
      return failStatementDiagnostic("repeat does not accept template arguments");
    }
    if (stmt.args.size() != 1) {
      return failStatementDiagnostic("repeat requires exactly one argument");
    }
    const Expr &count = stmt.args.front();
    if (!validateExpr(params, locals, count)) {
      return false;
    }
    ReturnKind countKind = inferExprReturnKind(count, params, locals);
    if (countKind != ReturnKind::Int && countKind != ReturnKind::Int64 && (countKind != ReturnKind::UInt64 && countKind != ReturnKind::UInt8) &&
        countKind != ReturnKind::Bool) {
      return failStatementDiagnostic("repeat count requires integer or bool");
    }
    const bool includeNextIterationBody = canIterateMoreThanOnce(count, true);
    Expr repeatBody;
    repeatBody.kind = Expr::Kind::Call;
    repeatBody.name = "repeat_body";
    repeatBody.bodyArguments = stmt.bodyArguments;
    repeatBody.hasBodyArguments = stmt.hasBodyArguments;
    return validateLoopBody(repeatBody, locals, {}, includeNextIterationBody);
  }

  return true;
}

} // namespace primec::semantics
