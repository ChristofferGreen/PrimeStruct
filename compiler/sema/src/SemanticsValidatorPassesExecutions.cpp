#include "typecheck/TypeChecker.h"
#include "typecheck/NameResolver.h"

#include <utility>
#include <vector>

namespace primec::semantics {

bool TypeChecker::validateExecutions() {
  std::vector<SemanticDiagnosticRecord> collectedRecords;
  const bool collectDiagnostics = diagnostics_.shouldCollectStructuredDiagnostics();
  auto validateExecution = [&](const Execution &exec) -> bool {
    auto failPassesExecutionsDiagnostic = [&](std::string message) -> bool {
      return diagnostics_.failExecutionDiagnostic(exec, std::move(message));
    };
    SemanticDiagnostics::ExecutionContextScope executionScope(diagnostics_, exec);
    ValidationStateScope validationContextScope(state_.currentValidationState,
                                                inference_.buildExecutionValidationState(exec));
    bool sawEffects = false;
    bool sawCapabilities = false;
    for (const auto &transform : exec.transforms) {
      if (transform.name == "return") {
        return failPassesExecutionsDiagnostic("return transform not allowed on executions: " + exec.fullPath);
      }
      if (transform.name == "mut") {
        return failPassesExecutionsDiagnostic("mut transform is not allowed on executions: " + exec.fullPath);
      }
      if (transform.name == "unsafe" || transform.name == "unsafe_api") {
        return failPassesExecutionsDiagnostic(
            transform.name + " transform is not allowed on executions: " + exec.fullPath);
      }
      if (transform.name == "no_padding" || transform.name == "platform_independent_padding") {
        return failPassesExecutionsDiagnostic("layout transforms are not supported on executions: " + exec.fullPath);
      }
      if (isBindingQualifierName(transform.name)) {
        return failPassesExecutionsDiagnostic("binding visibility/static transforms are only valid on bindings: " +
                                              exec.fullPath);
      }
      if (transform.name == "copy") {
        return failPassesExecutionsDiagnostic("copy transform is not allowed on executions: " + exec.fullPath);
      }
      if (transform.name == "move") {
        return failPassesExecutionsDiagnostic("move transform is not allowed on executions: " +
                                              exec.fullPath);
      }
      if (transform.name == "restrict") {
        return failPassesExecutionsDiagnostic("restrict transform is not allowed on executions: " + exec.fullPath);
      }
      if (transform.name == "stack" || transform.name == "heap" || transform.name == "buffer") {
        return failPassesExecutionsDiagnostic("placement transforms are not supported: " + exec.fullPath);
      }
      if (transform.name == "effects") {
        if (sawEffects) {
          return failPassesExecutionsDiagnostic("duplicate effects transform on " + exec.fullPath);
        }
        sawEffects = true;
        if (!validateEffectsTransform(transform, exec.fullPath, diagnostics_.error())) {
          return diagnostics_.failExecutionDiagnostic(exec, diagnostics_.error());
        }
      } else if (transform.name == "capabilities") {
        if (sawCapabilities) {
          return failPassesExecutionsDiagnostic("duplicate capabilities transform on " + exec.fullPath);
        }
        sawCapabilities = true;
        if (!validateCapabilitiesTransform(transform, exec.fullPath, diagnostics_.error())) {
          return diagnostics_.failExecutionDiagnostic(exec, diagnostics_.error());
        }
      } else if (transform.name == "align_bytes" || transform.name == "align_kbytes") {
        return failPassesExecutionsDiagnostic("alignment transforms are not supported on executions: " + exec.fullPath);
      } else if (isReflectionTransformName(transform.name)) {
        return failPassesExecutionsDiagnostic("reflection transforms are only valid on struct definitions: " +
                                              exec.fullPath);
      } else if (isStructTransformName(transform.name)) {
        return failPassesExecutionsDiagnostic("struct transforms are not allowed on executions: " + exec.fullPath);
      }
    }
    if (!effectChecker_.validateCapabilitiesSubset(
            exec.transforms, exec.fullPath, effectCallerContext())) {
      return false;
    }
    Expr execTarget;
    execTarget.setKind(Expr::Kind::Call);
    if (!exec.name.empty()) {
      execTarget.setName(exec.name);
      execTarget.setNamespacePrefix(exec.namespacePrefix);
    } else {
      execTarget.setName(exec.fullPath);
    }
    const std::string resolvedPath = nameResolver_.resolveCalleePath(execTarget);
    auto it = state_.defMap.find(resolvedPath);
    if (it == state_.defMap.end()) {
      return failPassesExecutionsDiagnostic("unknown execution target: " + resolvedPath);
    }
    const std::unordered_set<std::string> targetEffects = effectChecker_.resolveEffects(
        it->second->transforms, it->second->fullPath == state_.entryPath);
    for (const auto &effect : state_.currentValidationState.context.activeEffects) {
      if (targetEffects.count(effect) == 0) {
        return failPassesExecutionsDiagnostic("execution effects must be a subset of enclosing effects on " +
                                              resolvedPath + ": " + effect);
      }
    }
    if (!validateNamedArguments(
            exec.arguments, exec.argumentNames, resolvedPath, diagnostics_.error())) {
      return diagnostics_.failExecutionDiagnostic(exec, diagnostics_.error());
    }
    const auto &execParams = state_.paramsByDef[resolvedPath];
    if (!validateNamedArgumentsAgainstParams(
            execParams, exec.argumentNames, diagnostics_.error())) {
      return diagnostics_.failExecutionDiagnostic(exec, diagnostics_.error());
    }
    Expr execCall;
    execCall.setKind(Expr::Kind::Call);
    if (!exec.name.empty()) {
      execCall.setName(exec.name);
      execCall.setNamespacePrefix(exec.namespacePrefix);
    } else {
      execCall.setName(resolvedPath);
      execCall.mutableNamespacePrefix().clear();
    }
    execCall.mutableTemplateArgs() = exec.templateArgs;
    execCall.mutableArgs() = exec.arguments;
    execCall.mutableArgNames() = exec.argumentNames;
    execCall.sourceLine = exec.sourceLine;
    execCall.sourceColumn = exec.sourceColumn;
    if (!exprs_.validateExpr({}, std::unordered_map<std::string, BindingInfo>{}, execCall)) {
      return false;
    }
    std::unordered_map<std::string, BindingInfo> execLocals;
    state_.observeLocalMapSize(execLocals.size());
    for (size_t bodyIndex = 0; bodyIndex < exec.bodyArguments.size(); ++bodyIndex) {
      const Expr &arg = exec.bodyArguments[bodyIndex];
      BorrowContinuationScope continuationScope(state_.currentValidationState.borrowState, &arg);
      continuationScope.push(&exec.bodyArguments, bodyIndex + 1);
      if (!statements_.validateStatement({},
                                         execLocals,
                                         arg,
                                         ReturnKind::Unknown,
                                         false,
                                         true,
                                         nullptr,
                                         exec.namespacePrefix,
                                         &exec.bodyArguments,
                                         bodyIndex)) {
        return false;
      }
      state_.observeLocalMapSize(execLocals.size());
      borrowChecker_.expireReferenceBorrowsForRanges(
          {},
          execLocals,
          state_.currentValidationState.borrowState.tailLivenessRanges,
          state_.currentValidationState.borrowState);
    }
    return true;
  };

  for (const auto &executionDeclaration :
       state_.validationPlan->executionSlice.executionsInStableOrder) {
    const Execution &exec = state_.program.executions[executionDeclaration.stableIndex];
    diagnostics_.clearStructuredDiagnosticContext();
    if (collectDiagnostics) {
      ValidationStateScope validationContextScope(state_.currentValidationState,
                                                  inference_.buildExecutionValidationState(exec));
      std::vector<SemanticDiagnosticRecord> intraExecutionRecords;
      collectExecutionIntraBodyCallDiagnostics(exec, intraExecutionRecords);
      if (!intraExecutionRecords.empty()) {
        diagnostics_.rememberFirstCollectedDiagnosticMessage(intraExecutionRecords.front().message);
        collectedRecords.insert(collectedRecords.end(),
                                std::make_move_iterator(intraExecutionRecords.begin()),
                                std::make_move_iterator(intraExecutionRecords.end()));
        continue;
      }
    }
    if (!validateExecution(exec)) {
      if (!collectDiagnostics) {
        return false;
      }
      diagnostics_.moveCurrentStructuredDiagnosticTo(collectedRecords);
    }
  }

  if (!diagnostics_.finalizeCollectedStructuredDiagnostics(collectedRecords)) {
    return false;
  }

  return true;
}

}  // namespace primec::semantics
