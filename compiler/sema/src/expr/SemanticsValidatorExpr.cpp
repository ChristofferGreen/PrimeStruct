#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/frontend/StringLiteral.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <functional>
#include <iomanip>
#include <optional>
#include <sstream>
#include <unordered_set>
#include "expr/calls/SemanticsValidatorExprCallContext.h"

namespace primec::semantics {

TypeCheckerExprs::TypeCheckerExprs(SemanticValidatorState &state,
                                   SemanticDiagnostics &diagnostics,
                                   NameResolver &nameResolver,
                                   TypeCheckerInference &inference,
                                   EffectChecker &effectChecker,
                                   BorrowChecker &borrowChecker,
                                   TypeCheckerExprHost host)
    : state_(state), diagnostics_(diagnostics), nameResolver_(nameResolver), inference_(inference),
      effectChecker_(effectChecker), borrowChecker_(borrowChecker), host_(std::move(host)),
      referenceParameterEffects_(state_.defMap,
                                 state_.paramsByDef,
                                 [this](const std::string &structTypeText,
                                        const std::string &namespacePrefix,
                                        const std::vector<std::string> &fields) {
                                   return borrowChecker_.fieldChainOwnsContainer(
                                       structTypeText,
                                       namespacePrefix,
                                       fields,
                                       state_.currentValidationState.context.definitionPath);
                                 }) {
}

bool TypeCheckerExprs::validateExpr(const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals,
                                    const Expr &expr,
                                    const std::vector<Expr> *enclosingStatements,
                                    size_t statementIndex,
                                    bool expressionIsStatementContext) {
  SemanticDiagnostics::ExprContextScope exprScope(diagnostics_, expr);
  state_.observeLocalMapSize(locals.size());
  if (expr.kind() == Expr::Kind::Call) {
    state_.observeCallVisited();
  }
  auto publishExprRootDiagnostic = [&]() -> bool {
    diagnostics_.captureExprContext(expr);
    return diagnostics_.publishCurrentStructuredDiagnosticNow();
  };
  auto failExprRootDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  if (expr.isLambda) {
    skipMutBorrowPlaceCheck_ = false;
    return validateLambdaExpr(params, locals, expr, enclosingStatements, statementIndex);
  }
  // The flag applies to this expression only, and only when it is itself a place.
  const bool skipPlaceCheck = skipMutBorrowPlaceCheck_;
  skipMutBorrowPlaceCheck_ = false;
  skipFieldPlaceCheck_ = skipPlaceCheck && expr.kind() == Expr::Kind::Call && expr.isFieldAccess;
  if (!state_.allowEntryArgStringUse) {
    if (host_.isEntryArgsAccess(expr) || host_.isEntryArgStringBinding(locals, expr)) {
      return failExprRootDiagnostic(
          "entry argument strings are only supported in print calls or string bindings");
    }
  }
  std::optional<EffectScope> effectScope;
  if (expr.kind() == Expr::Kind::Call && !expr.isBinding && !expr.transforms().empty()) {
    std::unordered_set<std::string> executionEffects;
    if (!effectChecker_.resolveExecutionEffects(
            expr, state_.currentValidationState.context.activeEffects, executionEffects)) {
      return false;
    }
    effectScope.emplace(state_.currentValidationState.context.activeEffects,
                        std::move(executionEffects));
  }
  if (expr.kind() == Expr::Kind::Literal) {
    if (expr.wideLiteral != Expr::WideLiteral::None) {
      return failExprRootDiagnostic("integer literal out of range");
    }
    return true;
  }
  if (expr.kind() == Expr::Kind::BoolLiteral) {
    return true;
  }
  if (expr.kind() == Expr::Kind::FloatLiteral) {
    return true;
  }
  if (expr.kind() == Expr::Kind::StringLiteral) {
    ParsedStringLiteral parsed;
    if (!parseStringLiteralToken(expr.stringValue(), parsed, diagnostics_.error())) {
      return publishExprRootDiagnostic();
    }
    if (parsed.encoding == StringEncoding::Ascii && !isAsciiText(parsed.decoded)) {
      return failExprRootDiagnostic("ascii string literal contains non-ASCII characters");
    }
    return true;
  }
  if (expr.kind() == Expr::Kind::Name) {
    if (isParam(params, expr.name()) || locals.count(expr.name()) > 0) {
      if (!skipPlaceCheck && !checkMutBorrowedPlaceAccess(params, locals, expr)) {
        return false;
      }
      if (borrowChecker_.movedAtOtherSite(
              expr.name(), expr, state_.currentValidationState.borrowState)) {
        return failExprRootDiagnostic(
            borrowChecker_.useAfterMoveMessage(expr.name(), params, locals, borrowReadContext()));
      }
      return true;
    }
    if (state_.currentValidationState.compileTimeTypeLocals.count(expr.name()) > 0) {
      return failExprRootDiagnostic("type local is not a runtime value: " + expr.name());
    }
    if (!nameResolver_.allowMathBareName(expr.name()) &&
        expr.name().find('/') == std::string::npos && isBuiltinMathConstant(expr.name(), true)) {
      return failExprRootDiagnostic(
          "math constant requires import /std/math/* or /std/math/<name>: " + expr.name());
    }
    if (isBuiltinMathConstant(expr.name(), nameResolver_.allowMathBareName(expr.name()))) {
      return true;
    }
    return failExprRootDiagnostic("unknown identifier: " + expr.name());
  }
  if (expr.kind() == Expr::Kind::Call) {
    ExprCallContext cc{params, locals, expr};
    cc.enclosingStatements = enclosingStatements;
    cc.statementIndex = statementIndex;
    cc.expressionIsStatementContext = expressionIsStatementContext;
    // Ordered rules: each either decides the call (Done) or leaves it to the next.
    using Rule = PhaseStatus (TypeCheckerExprs::*)(ExprCallContext &);
    static constexpr Rule Rules[] = {&TypeCheckerExprs::checkCallFormAndTasks,
                                     &TypeCheckerExprs::checkNamedArgumentsAndControlFlow,
                                     &TypeCheckerExprs::rewriteVectorAndFieldAccessCalls,
                                     &TypeCheckerExprs::resolveVectorHelperCalls,
                                     &TypeCheckerExprs::resolveCollectionMethodTargets,
                                     &TypeCheckerExprs::resolveCollectionTargets,
                                     &TypeCheckerExprs::resolveCallee,
                                     &TypeCheckerExprs::validateResolvedCall};
    for (const Rule rule : Rules) {
      if ((this->*rule)(cc) == PhaseStatus::Done) {
        return cc.result &&
               borrowChecker_.checkBuiltinVectorMutation(params, locals, expr, borrowContext());
      }
    }
  }
  return false;
}

bool TypeCheckerExprs::validateExprFieldAccess(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr) {
  auto failFieldAccessDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  if (expr.args().size() != 1) {
    return failFieldAccessDiagnostic("field access requires a receiver");
  }
  if (!expr.templateArgs().empty()) {
    return failFieldAccessDiagnostic("field access does not accept template arguments");
  }
  if (hasNamedArguments(expr.argNames())) {
    return failFieldAccessDiagnostic("field access does not accept named arguments");
  }
  if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return failFieldAccessDiagnostic("field access does not accept block arguments");
  }
  std::string typeReceiverPath;
  const bool typeNamespaceReceiver = nameResolver_.isTypeNamespaceFieldReceiver(
      params, locals, expr.args().front(), typeReceiverPath);
  const bool skipPlaceCheck = skipFieldPlaceCheck_;
  skipFieldPlaceCheck_ = false;
  {
    // A field access is one place: check it whole, not through its receiver (`p.y` is not a use of `p.x`).
    std::string receiverPlace;
    const bool receiverIsPlace =
        !typeNamespaceReceiver && BorrowChecker::placePathOf(expr.args().front(), receiverPlace);
    if (receiverIsPlace && !skipPlaceCheck && !checkMutBorrowedPlaceAccess(params, locals, expr)) {
      return false;
    }
    skipMutBorrowPlaceCheck_ = receiverIsPlace;
    if (!typeNamespaceReceiver && !validateExpr(params, locals, expr.args().front())) {
      skipMutBorrowPlaceCheck_ = false;
      return false;
    }
    skipMutBorrowPlaceCheck_ = false;
  }
  BindingInfo fieldBinding;
  if (!nameResolver_.resolveStructFieldBinding(
          params, locals, expr.args().front(), expr.name(), fieldBinding)) {
    if (diagnostics_.error().empty()) {
      std::string receiverStructPath;
      if (!nameResolver_.resolveStructFieldReceiverPath(
              params, locals, expr.args().front(), receiverStructPath)) {
        return failFieldAccessDiagnostic("field access requires struct receiver");
      } else {
        return failFieldAccessDiagnostic("unknown field: " + expr.name());
      }
    }
    return diagnostics_.failExprDiagnostic(expr, diagnostics_.error());
  }
  diagnostics_.error().clear();
  if (!state_.program.proofAnnotations.empty()) {
    std::string receiverStructPath;
    if (nameResolver_.resolveStructFieldReceiverPath(
            params, locals, expr.args().front(), receiverStructPath)) {
      const auto structDef = state_.defMap.find(receiverStructPath);
      if (structDef != state_.defMap.end() && std::any_of(structDef->second->statements.begin(),
                                                          structDef->second->statements.end(),
                                                          [&](const Expr &field) {
                                                            return isGhostField(field) &&
                                                                   field.name() == expr.name();
                                                          })) {
        state_.proofSites.noteGhostFieldAccess(state_.currentValidationState.context.definitionPath,
                                               expr);
      }
    }
  }
  return nameResolver_.checkPrivateFieldAccess(
      params, locals, expr.args().front(), expr.name(), expr);
}

} // namespace primec::semantics

namespace primec::semantics {

bool TypeCheckerExprs::checkMutBorrowedPlaceAccess(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr) {
  std::string place;
  if (!BorrowChecker::placePathOf(expr, place)) {
    return true;
  }
  const std::string sink =
      borrowChecker_.liveMutableReferenceOverlapping(params, locals, place, borrowReadContext());
  if (sink.empty()) {
    return true;
  }
  return diagnostics_.failExprDiagnostic(
      expr,
      "borrowed binding: " + place + " (root: " + place + ", sink: " + sink + "); " + place +
          " cannot be used while mutable reference " + sink + " still borrows it");
}

} // namespace primec::semantics
