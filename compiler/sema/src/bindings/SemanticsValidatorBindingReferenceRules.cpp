#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/TypeCheckerInference.h"

#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"

#include "statements/SemanticsValidatorStatementBindingsHelpers.h"
#include "bindings/SemanticsValidatorBindingReferenceContext.h"

// Validation of a `Reference<T>` binding as an ordered list of rules. A rule returns Done when it has
// decided the binding (accepted or rejected) and Continue to leave it to the next one; the helpers they use are
// in SemanticsValidatorBindingReferenceResolver.cpp.

namespace primec::semantics {
using namespace statementBindingsHelpers;

// Decides what the initializer is: a `location(...)`, a direct `borrow(...)` of storage, a standalone `ref(...)`
// borrow, or (in an unsafe body) a pointer conversion. The first three kinds of rejection and both of the early
// acceptances happen here; a `location(...)` or direct borrow continues to `bindReferenceRoot`.
PhaseStatus TypeCheckerStatements::classifyReferenceInitializer(BindingReferenceContext &ctx) {
  std::unordered_map<std::string, BindingInfo> &locals = ctx.locals;
  const Expr &stmt = ctx.stmt;
  const std::string &namespacePrefix = ctx.namespacePrefix;
  BindingContext &st = ctx.st;
  auto &definitionTemplateArgs = st.definitionTemplateArgs;
  auto &info = st.info;
  const Expr &init = ctx.init;
  std::string pointerName;
  const bool initIsLocation = init.kind() == Expr::Kind::Call &&
                              getBuiltinPointerName(init, pointerName) &&
                              pointerName == "location" && init.args().size() == 1;
  std::string safeTargetType;
  const bool initIsDirectBorrowStorage =
      resolveDirectBorrowStorageTargetType(ctx, init, safeTargetType);
  const bool initIsPointerLike = resolvePointerTargetType(ctx, init, safeTargetType);
  const bool initIsBorrowedFieldAccess = init.kind() == Expr::Kind::Call && init.isFieldAccess &&
                                         init.args().size() == 1 && initIsPointerLike;
  if (!initIsLocation && !initIsDirectBorrowStorage && !initIsPointerLike &&
      !state_.currentValidationState.context.definitionIsUnsafe) {
    return ctx.done(st.done(failBindingDiagnostic(st, "Reference bindings require location(...)")));
  }
  if (initIsLocation || initIsDirectBorrowStorage ||
      (!state_.currentValidationState.context.definitionIsUnsafe && initIsPointerLike)) {
    if (!inference_.errorTypesMatch(safeTargetType, info.typeTemplateArg, namespacePrefix)) {
      return ctx.done(st.done(failBindingDiagnostic(st, "Reference binding type mismatch")));
    }
  }
  if (!initIsLocation && !initIsDirectBorrowStorage && !initIsBorrowedFieldAccess &&
      !state_.currentValidationState.context.definitionIsUnsafe) {
    std::string borrowRoot;
    const ExprSubstitutions substitutions;
    const bool resolvedStandaloneRoot =
        resolveStandaloneRefRootExpr(ctx, init, substitutions, borrowRoot);
    if (isStandaloneRefCall(ctx, init) && (!resolvedStandaloneRoot || borrowRoot.empty())) {
      return ctx.done(st.done(failBindingDiagnostic(st, "Reference binding requires borrow root")));
    }
    if (resolvedStandaloneRoot && !borrowRoot.empty()) {
      std::string liveBorrow;
      if (borrowChecker_.hasBorrowConflictForRoot(
              ctx.params, locals, borrowRoot, info.isMutable, borrowReadContext(), &liveBorrow)) {
        return ctx.done(st.done(failBindingDiagnostic(
            st,
            "borrow conflict: " + borrowRoot + " (root: " + borrowRoot + ", sink: " + stmt.name() +
                "); " + borrowRoot + " is already borrowed by reference " + liveBorrow)));
      }
      if (info.isMutable && !isMutableRootBinding(ctx, borrowRoot)) {
        return ctx.done(st.done(
            failBindingDiagnostic(st, "Reference binding requires mutable root: " + borrowRoot)));
      }
      info.referenceRoot = std::move(borrowRoot);
    }
    if (!validateBuiltinComparableKeyType(info, definitionTemplateArgs, diagnostics_.error())) {
      return ctx.done(st.done(false));
    }
    inference_.insertLocalBinding(locals, stmt.name(), std::move(info));
    return ctx.done(st.done(true));
  }
  // `borrow(...)` takes the ordinary borrow path in unsafe bodies too; other non-`location`
  // initializers there are pointer conversions.
  if (!initIsLocation && !initIsDirectBorrowStorage &&
      state_.currentValidationState.context.definitionIsUnsafe) {
    std::string pointerTargetType;
    if (!resolvePointerTargetType(ctx, init, pointerTargetType)) {
      return ctx.done(st.done(
          failBindingDiagnostic(st, "unsafe Reference bindings require pointer-like initializer")));
    }
    if (!inference_.errorTypesMatch(pointerTargetType, info.typeTemplateArg, namespacePrefix)) {
      return ctx.done(st.done(failBindingDiagnostic(st, "unsafe Reference binding type mismatch")));
    }
    std::string borrowRoot;
    if (resolvePointerRoot(st, init, borrowRoot)) {
      info.referenceRoot = std::move(borrowRoot);
    }
    info.isUnsafeReference = true;
    if (!validateBuiltinComparableKeyType(info, definitionTemplateArgs, diagnostics_.error())) {
      return ctx.done(st.done(false));
    }
    inference_.insertLocalBinding(locals, stmt.name(), std::move(info));
    return ctx.done(st.done(true));
  }
  ctx.target = &((initIsLocation || initIsDirectBorrowStorage) ? init.args().front() : init);
  return PhaseStatus::Continue;
}

// Finds the root a `location(...)`/direct borrow borrows from, rejects it when another borrow of that root
// conflicts and records the root on the binding.
PhaseStatus TypeCheckerStatements::bindReferenceRoot(BindingReferenceContext &ctx) {
  const std::vector<ParameterInfo> &params = ctx.params;
  std::unordered_map<std::string, BindingInfo> &locals = ctx.locals;
  const Expr &stmt = ctx.stmt;
  BindingContext &st = ctx.st;
  auto &info = st.info;
  const Expr &target = *ctx.target;
  std::string borrowRoot;
  if (!resolveBorrowRootExpr(ctx, target, borrowRoot) || borrowRoot.empty()) {
    return ctx.done(st.done(failBindingDiagnostic(st, "Reference bindings require location(...)")));
  }
  std::string liveBorrow;
  const bool conflict = borrowChecker_.hasBorrowConflictForRoot(
      params, locals, borrowRoot, info.isMutable, borrowReadContext(), &liveBorrow);
  if (conflict && !state_.currentValidationState.context.definitionIsUnsafe) {
    return ctx.done(st.done(failBindingDiagnostic(
        st,
        "borrow conflict: " + borrowRoot + " (root: " + borrowRoot + ", sink: " + stmt.name() +
            "); " + borrowRoot + " is already borrowed by reference " + liveBorrow)));
  }
  info.referenceRoot = std::move(borrowRoot);
  info.isUnsafeReference = state_.currentValidationState.context.definitionIsUnsafe;
  info.isElementReference = target.kind() == Expr::Kind::Call && !target.isMethodCall &&
                            target.args().size() == 2 &&
                            (target.name() == "at" || target.name() == "at_unsafe");
  if (info.isElementReference && info.isMutable && !isMutableRootBinding(ctx, info.referenceRoot)) {
    return ctx.done(st.done(failBindingDiagnostic(
        st, "Reference binding requires mutable root: " + info.referenceRoot)));
  }
  return PhaseStatus::Continue;
}

PhaseStatus TypeCheckerStatements::validateBindingReference(BindingContext &outer) {
  if (outer.info.typeName != "Reference") {
    return PhaseStatus::Continue;
  }
  BindingReferenceContext ctx{
      outer.params, outer.locals, outer.stmt, outer.namespacePrefix, outer, *outer.initializer};
  using Rule = PhaseStatus (TypeCheckerStatements::*)(BindingReferenceContext &);
  static constexpr Rule Rules[] = {&TypeCheckerStatements::classifyReferenceInitializer,
                                   &TypeCheckerStatements::bindReferenceRoot};
  for (const Rule rule : Rules) {
    if ((this->*rule)(ctx) == PhaseStatus::Done) {
      return PhaseStatus::Done;
    }
  }
  return PhaseStatus::Continue;
}

} // namespace primec::semantics
