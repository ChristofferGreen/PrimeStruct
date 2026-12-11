#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "expr/SemanticsValidatorExprCaptureSplitStep.h"

#include <algorithm>
#include <optional>
#include <unordered_set>

namespace primec::semantics {

bool TypeCheckerExprs::validateLambdaExpr(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const std::vector<Expr> *enclosingStatements,
    size_t statementIndex) {
  auto failLambdaDiagnostic = [&](const Expr &diagnosticExpr, std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(diagnosticExpr, std::move(message));
  };
  // Lambdas reaching this validator are the plain ones `Result.map`/`and_then`/`map2` inline (the lambda-closures
  // pass turns every other lambda into a closure struct): their captures are copies, so a capture is read-only unless
  // it is a reference.
  auto addCapturedBinding = [&](std::unordered_map<std::string, BindingInfo> &lambdaLocals,
                                const std::string &name, bool byReference = false) -> bool {
    if (lambdaLocals.count(name) > 0) {
      return failLambdaDiagnostic(expr, "duplicate lambda capture: " + name);
    }
    if (state_.currentValidationState.borrowState.movedBindings.count(name) > 0) {
      return failLambdaDiagnostic(
          expr, borrowChecker_.useAfterMoveMessage(name, params, locals, borrowReadContext()));
    }
    if (const BindingInfo *paramBinding = findParamBinding(params, name)) {
      BindingInfo captured = *paramBinding;
      captured.isMutable = captured.isMutable && byReference;
      lambdaLocals.emplace(name, std::move(captured));
      return true;
    }
    auto it = locals.find(name);
    if (it != locals.end()) {
      BindingInfo captured = it->second;
      captured.isMutable = captured.isMutable && byReference;
      lambdaLocals.emplace(name, std::move(captured));
      return true;
    }
    return failLambdaDiagnostic(expr, "unknown capture: " + name);
  };

  if (!expr.hasBodyArguments && expr.bodyArguments().empty()) {
    return failLambdaDiagnostic(expr, "lambda requires a body");
  }

  std::unordered_map<std::string, BindingInfo> lambdaLocals;
  if (!expr.lambdaCaptures().empty()) {
    bool captureAll = false;
    std::string captureAllToken;
    std::vector<std::string> captureNames;
    std::unordered_set<std::string> explicitNames;
    captureNames.reserve(expr.lambdaCaptures().size());
    explicitNames.reserve(expr.lambdaCaptures().size());
    for (const auto &capture : expr.lambdaCaptures()) {
      std::vector<std::string> tokens = runSemanticsValidatorExprCaptureSplitStep(capture);
      if (tokens.empty()) {
        return failLambdaDiagnostic(expr, "invalid lambda capture");
      }
      if (tokens.size() == 1) {
        const std::string &token = tokens[0];
        if (token == "=" || token == "&") {
          if (!captureAllToken.empty()) {
            return failLambdaDiagnostic(expr, "invalid lambda capture");
          }
          captureAllToken = token;
          captureAll = true;
          continue;
        }
        if (!explicitNames.insert(token).second) {
          return failLambdaDiagnostic(expr,
                                      "duplicate lambda capture: " + token);
        }
        captureNames.push_back(token);
        continue;
      }
      if (tokens.size() == 2) {
        const std::string &qualifier = tokens[0];
        const std::string &name = tokens[1];
        if (qualifier != "value" && qualifier != "ref") {
          return failLambdaDiagnostic(expr, "invalid lambda capture");
        }
        if (name == "=" || name == "&") {
          return failLambdaDiagnostic(expr, "invalid lambda capture");
        }
        if (!explicitNames.insert(name).second) {
          return failLambdaDiagnostic(expr,
                                      "duplicate lambda capture: " + name);
        }
        captureNames.push_back(name);
        continue;
      }
      return failLambdaDiagnostic(expr, "invalid lambda capture");
    }
    if (captureAll) {
      for (const auto &param : params) {
        if (!addCapturedBinding(lambdaLocals, param.name)) {
          return false;
        }
      }
      for (const auto &entry : locals) {
        if (!addCapturedBinding(lambdaLocals, entry.first)) {
          return false;
        }
      }
      for (const auto &name : captureNames) {
        if (findParamBinding(params, name) || locals.count(name) > 0) {
          continue;
        }
        return failLambdaDiagnostic(expr, "unknown capture: " + name);
      }
    } else {
      for (const auto &name : captureNames) {
        if (!addCapturedBinding(lambdaLocals, name)) {
          return false;
        }
      }
    }
  }

  MovedScope movedScope(state_.currentValidationState.borrowState, {});
  BorrowEndScope borrowScope(state_.currentValidationState.borrowState, {});
  std::unordered_set<std::string> seen;
  std::vector<ParameterInfo> lambdaParams;
  auto defaultResolvesToDefinition = [&](const Expr &candidate) -> bool {
    return candidate.kind() == Expr::Kind::Call &&
           state_.defMap.find(nameResolver_.resolveCalleePath(candidate)) != state_.defMap.end();
  };
  lambdaParams.reserve(expr.args().size());
  for (const auto &param : expr.args()) {
    if (!param.isBinding) {
      return failLambdaDiagnostic(param,
                                  "lambda parameters must use binding syntax");
    }
    if (param.hasBodyArguments || !param.bodyArguments().empty()) {
      return failLambdaDiagnostic(
          param, "lambda parameter does not accept block arguments: " + param.name());
    }
    if (!seen.insert(param.name()).second) {
      return failLambdaDiagnostic(param, "duplicate parameter: " + param.name());
    }
    if (lambdaLocals.count(param.name()) > 0) {
      return failLambdaDiagnostic(param, "duplicate binding name: " + param.name());
    }
    BindingInfo binding;
    std::optional<std::string> restrictType;
    if (!parseBindingInfo(param,
                          expr.namespacePrefix(),
                          state_.structNames,
                          nameResolver_.importAliases(),
                          binding,
                          restrictType,
                          diagnostics_.error(),
                          &state_.sumNames)) {
      return false;
    }
    if (param.args().size() > 1) {
      return failLambdaDiagnostic(
          param, "lambda parameter defaults accept at most one argument: " + param.name());
    }
    if (param.args().size() == 1 &&
        !isDefaultExprAllowed(param.args().front(), defaultResolvesToDefinition)) {
      if (param.args().front().kind() == Expr::Kind::Call &&
          hasNamedArguments(param.args().front().argNames())) {
        return failLambdaDiagnostic(
            param, "lambda parameter default does not accept named arguments: " + param.name());
      } else {
        return failLambdaDiagnostic(
            param,
            "lambda parameter default must be a literal or pure expression: " + param.name());
      }
    }
    if (!hasExplicitBindingTypeTransform(param) && param.args().size() == 1) {
      (void)tryInferBindingTypeFromInitializer(
          param.args().front(), {}, {}, binding, nameResolver_.hasAnyMathImport());
    }
    ParameterInfo info;
    info.name = param.name();
    info.binding = std::move(binding);
    if (param.args().size() == 1) {
      info.defaultExpr = &param.args().front();
    }
    if (restrictType.has_value()) {
      const bool hasTemplate = !info.binding.typeTemplateArg.empty();
      if (!restrictMatchesBinding(*restrictType,
                                  info.binding.typeName,
                                  info.binding.typeTemplateArg,
                                  hasTemplate,
                                  expr.namespacePrefix())) {
        return failLambdaDiagnostic(param,
                                    "restrict type does not match binding type");
      }
    }
    inference_.insertLocalBinding(lambdaLocals, info.name, info.binding);
    lambdaParams.push_back(std::move(info));
  }

  const std::vector<Expr> *postMergeStatements = enclosingStatements;
  const size_t postMergeStartIndex = enclosingStatements == nullptr
                                         ? 0
                                         : std::min(statementIndex + 1, enclosingStatements->size());
  bool sawReturn = false;
  for (size_t stmtIndex = 0; stmtIndex < expr.bodyArguments().size(); ++stmtIndex) {
    const Expr &stmt = expr.bodyArguments()[stmtIndex];
    BorrowContinuationScope continuationScope(state_.currentValidationState.borrowState, &stmt);
    continuationScope.push(&expr.bodyArguments(), stmtIndex + 1);
    continuationScope.push(postMergeStatements, postMergeStartIndex);
    if (!host_.validateStatement(lambdaParams,
                                 lambdaLocals,
                                 stmt,
                                 ReturnKind::Unknown,
                                 true,
                                 true,
                                 &sawReturn,
                                 expr.namespacePrefix(),
                                 &expr.bodyArguments(),
                                 stmtIndex,
                                 false)) {
      return false;
    }
    borrowChecker_.expireReferenceBorrowsForRanges(
        lambdaParams,
        lambdaLocals,
        state_.currentValidationState.borrowState.tailLivenessRanges,
        state_.currentValidationState.borrowState);
  }
  return true;
}

} // namespace primec::semantics
