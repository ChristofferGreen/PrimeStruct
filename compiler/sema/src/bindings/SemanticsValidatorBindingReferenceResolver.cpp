#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"

#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"

#include <algorithm>
#include <optional>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "statements/SemanticsValidatorStatementBindingsHelpers.h"
#include "bindings/SemanticsValidatorBindingContext.h"
#include "bindings/SemanticsValidatorBindingReferenceContext.h"

// The helpers of a `Reference<T>` binding: what a borrow targets, which root it borrows from and whether that root
// conflicts with another borrow. Each takes the binding's context explicitly; they were lambdas of
// `validateBindingPhase5` kept in a state struct of `std::function` members.

namespace primec::semantics {
using namespace statementBindingsHelpers;

namespace {

std::string formatBindingType(const BindingInfo &binding) {
  if (binding.typeTemplateArg.empty()) {
    return binding.typeName;
  }
  return binding.typeName + "<" + binding.typeTemplateArg + ">";
}

bool isStandaloneBorrowStorageExpr(const Expr &candidate) {
  if (candidate.kind() == Expr::Kind::Name) {
    return true;
  }
  std::string builtinName;
  if (candidate.kind() == Expr::Kind::Call && getBuiltinPointerName(candidate, builtinName) &&
      builtinName == "dereference" && candidate.args().size() == 1) {
    return true;
  }
  return candidate.kind() == Expr::Kind::Call && candidate.isFieldAccess &&
         candidate.args().size() == 1;
}

} // namespace

bool TypeCheckerStatements::resolveDirectBorrowStorageTargetType(BindingReferenceContext &ctx,
                                                                 const Expr &expr,
                                                                 std::string &targetOut) {
  const std::vector<ParameterInfo> &params = ctx.params;
  std::unordered_map<std::string, BindingInfo> &locals = ctx.locals;

  if (expr.kind() != Expr::Kind::Call || expr.isMethodCall || !isSimpleCallName(expr, "borrow") ||
      expr.args().size() != 1) {
    return false;
  }
  const Expr &storage = expr.args().front();
  if (!isStandaloneBorrowStorageExpr(storage)) {
    return false;
  }
  BindingInfo binding;
  bool resolved = false;
  if (!inference_.resolveUninitializedStorageBinding(params, locals, storage, binding, resolved)) {
    return false;
  }
  if (!resolved || binding.typeName != "uninitialized" || binding.typeTemplateArg.empty()) {
    return false;
  }
  targetOut = binding.typeTemplateArg;
  return true;
}

bool TypeCheckerStatements::resolvePointerTargetType(BindingReferenceContext &ctx,
                                                     const Expr &expr,
                                                     std::string &targetOut) {
  const std::vector<ParameterInfo> &params = ctx.params;
  std::unordered_map<std::string, BindingInfo> &locals = ctx.locals;

  if (expr.kind() == Expr::Kind::Name) {
    const BindingInfo *binding = resolveNamedBinding(ctx.st, expr.name());
    if (binding == nullptr) {
      return false;
    }
    if ((binding->typeName == "Pointer" || binding->typeName == "Reference") &&
        !binding->typeTemplateArg.empty()) {
      targetOut = binding->typeTemplateArg;
      return true;
    }
    return false;
  }
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  std::string builtinName;
  if (getBuiltinPointerName(expr, builtinName) && builtinName == "location" &&
      expr.args().size() == 1) {
    const Expr &target = expr.args().front();
    if (target.kind() == Expr::Kind::Name) {
      const BindingInfo *binding = resolveNamedBinding(ctx.st, target.name());
      if (binding == nullptr) {
        return false;
      }
      if (binding->typeName == "Reference" && !binding->typeTemplateArg.empty()) {
        targetOut = binding->typeTemplateArg;
      } else {
        targetOut = formatBindingType(*binding);
      }
      return true;
    }
    BindingInfo inferredBinding;
    if (!inference_.inferBindingTypeFromInitializer(target, params, locals, inferredBinding)) {
      return false;
    }
    if (inferredBinding.typeName == "Reference" && !inferredBinding.typeTemplateArg.empty()) {
      targetOut = inferredBinding.typeTemplateArg;
    } else {
      targetOut = formatBindingType(inferredBinding);
    }
    return true;
  }
  if (expr.kind() == Expr::Kind::Call && expr.isFieldAccess && expr.args().size() == 1) {
    std::string receiverTargetType;
    if (!resolvePointerTargetType(ctx, expr.args().front(), receiverTargetType)) {
      return false;
    }
    BindingInfo inferredBinding;
    if (!inference_.inferBindingTypeFromInitializer(expr, params, locals, inferredBinding)) {
      return false;
    }
    if (inferredBinding.typeName == "Reference" && !inferredBinding.typeTemplateArg.empty()) {
      targetOut = inferredBinding.typeTemplateArg;
    } else {
      targetOut = formatBindingType(inferredBinding);
    }
    return !targetOut.empty();
  }
  std::string opName;
  if (getBuiltinOperatorName(expr, opName) && (opName == "plus" || opName == "minus") &&
      expr.args().size() == 2) {
    if (isPointerLikeExpr(expr.args()[1], params, locals)) {
      return false;
    }
    return resolvePointerTargetType(ctx, expr.args()[0], targetOut);
  }
  auto resolveImplicitSoaRefTargetType = [&](std::string &targetOut) -> bool {
    if (expr.args().size() != 2) {
      return false;
    }
    const std::string normalizedName =
        !expr.name().empty() && expr.name().front() == '/' ? expr.name().substr(1) : expr.name();
    std::string resolvedPath = nameResolver_.preferredCollectionHelperResolvedPath(expr);
    if (resolvedPath.empty()) {
      resolvedPath = nameResolver_.resolveCalleePath(expr);
    }
    if (const std::string concreteResolvedPath =
            nameResolver_.resolveExprConcreteCallPath(params, locals, expr, resolvedPath);
        !concreteResolvedPath.empty()) {
      resolvedPath = concreteResolvedPath;
    }
    const std::string resolvedPathCanonical = canonicalizeLegacySoaRefHelperPath(resolvedPath);
    const bool resolvedCanonicalRefLike = isCanonicalSoaRefLikeHelperPath(resolvedPathCanonical);
    const bool resolvedExperimentalRefLike =
        isExperimentalSoaRefLikeHelperPath(resolvedPathCanonical);
    const auto soaAccessHelper = nameResolver_.builtinSoaAccessHelperName(expr, params, locals);
    const bool helperResolvedRefLike =
        soaAccessHelper.has_value() &&
        (*soaAccessHelper == "ref" || *soaAccessHelper == collection_helpers::kRefRef);
    const bool isMethodRefLike =
        expr.isMethodCall &&
        (collection_helpers::isRefHelperName(normalizedName) || helperResolvedRefLike ||
         resolvedCanonicalRefLike || resolvedExperimentalRefLike);
    const bool isHelperRefLike =
        !expr.isMethodCall &&
        (isSimpleCallName(expr, "ref") || isSimpleCallName(expr, collection_helpers::kRefRef) ||
         helperResolvedRefLike || resolvedCanonicalRefLike || resolvedExperimentalRefLike);
    if (!isMethodRefLike && !isHelperRefLike) {
      return false;
    }
    std::string elemType;
    const Expr &receiver = expr.args().front();
    if (receiver.kind() == Expr::Kind::Name) {
      const BindingInfo *binding = resolveNamedBinding(ctx.st, receiver.name());
      if (binding == nullptr ||
          !nameResolver_.extractExperimentalSoaVectorElementType(*binding, elemType)) {
        return false;
      }
      targetOut = elemType;
      return true;
    }
    BindingInfo receiverBinding;
    std::string receiverTypeText;
    if (!resolvePointerTargetType(ctx, receiver, receiverTypeText) &&
        !inference_.inferQueryExprTypeText(receiver, params, locals, receiverTypeText)) {
      return false;
    }
    std::string base;
    std::string argText;
    const std::string normalizedType = normalizeBindingTypeName(receiverTypeText);
    if (splitTemplateTypeName(normalizedType, base, argText)) {
      receiverBinding.typeName = normalizeBindingTypeName(base);
      receiverBinding.typeTemplateArg = argText;
    } else {
      receiverBinding.typeName = normalizedType;
      receiverBinding.typeTemplateArg.clear();
    }
    if (!nameResolver_.extractExperimentalSoaVectorElementType(receiverBinding, elemType)) {
      return false;
    }
    targetOut = elemType;
    return true;
  };
  if (resolveImplicitSoaRefTargetType(targetOut)) {
    return true;
  }
  std::string resolvedPath = nameResolver_.preferredCollectionHelperResolvedPath(expr);
  if (resolvedPath.empty()) {
    resolvedPath = nameResolver_.resolveCalleePath(expr);
  }
  if (expr.isMethodCall) {
    if (expr.args().empty()) {
      return false;
    }
    bool isBuiltin = false;
    if (!nameResolver_.resolveMethodTarget(params,
                                           locals,
                                           expr.namespacePrefix(),
                                           expr.args().front(),
                                           expr.name(),
                                           resolvedPath,
                                           isBuiltin)) {
      return false;
    }
  }
  if (const std::string concreteResolvedPath =
          nameResolver_.resolveExprConcreteCallPath(params, locals, expr, resolvedPath);
      !concreteResolvedPath.empty()) {
    resolvedPath = concreteResolvedPath;
  }
  auto defIt = state_.defMap.find(resolvedPath);
  if (defIt == state_.defMap.end() || defIt->second == nullptr) {
    return false;
  }
  for (const auto &transform : defIt->second->transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    std::string base;
    std::string arg;
    if (!splitTemplateTypeName(transform.templateArgs.front(), base, arg)) {
      continue;
    }
    if (base != "Reference" && base != "Pointer") {
      continue;
    }
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
      return false;
    }
    targetOut = args.front();
    return true;
  }
  return false;
}

bool TypeCheckerStatements::resolveBorrowRoot(BindingReferenceContext &ctx,
                                              const std::string &targetName,
                                              std::string &rootOut) {
  const std::vector<ParameterInfo> &params = ctx.params;
  std::unordered_map<std::string, BindingInfo> &locals = ctx.locals;

  if (const BindingInfo *paramBinding = findParamBinding(params, targetName)) {
    if (paramBinding->typeName == "Reference" || isSoaFieldViewBindingType(*paramBinding)) {
      rootOut = referenceRootForBorrowBinding(targetName, *paramBinding);
    } else {
      rootOut = targetName;
    }
    return true;
  }
  auto it = locals.find(targetName);
  if (it == locals.end()) {
    return false;
  }
  if (it->second.typeName == "Reference" || isSoaFieldViewBindingType(it->second)) {
    rootOut = referenceRootForBorrowBinding(it->first, it->second);
  } else {
    rootOut = targetName;
  }
  return true;
}

static const Expr *findSubstitutedExpr(const ExprSubstitutions &substitutions,
                                       const std::string &name,
                                       size_t *matchedIndexOut) {

  for (size_t index = substitutions.size(); index > 0; --index) {
    if (substitutions[index - 1].first == name) {
      if (matchedIndexOut != nullptr) {
        *matchedIndexOut = index - 1;
      }
      return substitutions[index - 1].second;
    }
  }
  return nullptr;
}

static ExprSubstitutions removeSubstitutionAt(const ExprSubstitutions &substitutions,
                                              size_t indexToSkip) {

  ExprSubstitutions reduced;
  reduced.reserve(substitutions.size());
  for (size_t index = 0; index < substitutions.size(); ++index) {
    if (index == indexToSkip) {
      continue;
    }
    reduced.push_back(substitutions[index]);
  }
  return reduced;
}

bool TypeCheckerStatements::appendCallSubstitutions(BindingReferenceContext &ctx,
                                                    const Expr &callExpr,
                                                    const ExprSubstitutions &baseSubstitutions,
                                                    ExprSubstitutions &extendedSubstitutions,
                                                    const Expr *&returnedValueExprOut) {
  const std::vector<ParameterInfo> &params = ctx.params;
  std::unordered_map<std::string, BindingInfo> &locals = ctx.locals;

  returnedValueExprOut = nullptr;
  std::string resolvedCallPath = nameResolver_.preferredCollectionHelperResolvedPath(callExpr);
  if (resolvedCallPath.empty()) {
    resolvedCallPath = nameResolver_.resolveCalleePath(callExpr);
  }
  if (callExpr.isMethodCall) {
    if (callExpr.args().empty()) {
      return false;
    }
    bool isBuiltin = false;
    if (!nameResolver_.resolveMethodTarget(params,
                                           locals,
                                           callExpr.namespacePrefix(),
                                           callExpr.args().front(),
                                           callExpr.name(),
                                           resolvedCallPath,
                                           isBuiltin)) {
      return false;
    }
  }
  if (const std::string concreteResolvedCallPath =
          nameResolver_.resolveExprConcreteCallPath(params, locals, callExpr, resolvedCallPath);
      !concreteResolvedCallPath.empty()) {
    resolvedCallPath = concreteResolvedCallPath;
  }
  auto defIt = state_.defMap.find(resolvedCallPath);
  if (defIt == state_.defMap.end() || defIt->second == nullptr) {
    return false;
  }
  const auto paramsIt = state_.paramsByDef.find(resolvedCallPath);
  if (paramsIt == state_.paramsByDef.end()) {
    return false;
  }
  const auto &nestedParams = paramsIt->second;
  std::string nestedArgError;
  std::vector<const Expr *> nestedOrderedArgs;
  if (!buildOrderedArguments(
          nestedParams, callExpr.args(), callExpr.argNames(), nestedOrderedArgs, nestedArgError)) {
    return false;
  }
  const Definition &nestedDef = *defIt->second;
  for (const auto &stmtExpr : nestedDef.statements) {
    if (isReturnCall(stmtExpr) && stmtExpr.args().size() == 1) {
      returnedValueExprOut = &stmtExpr.args().front();
    }
  }
  if (nestedDef.returnExpr.has_value()) {
    returnedValueExprOut = &*nestedDef.returnExpr;
  }
  if (returnedValueExprOut == nullptr) {
    return false;
  }
  extendedSubstitutions = baseSubstitutions;
  for (size_t nestedIndex = 0;
       nestedIndex < nestedParams.size() && nestedIndex < nestedOrderedArgs.size();
       ++nestedIndex) {
    const Expr *nestedArg = nestedOrderedArgs[nestedIndex];
    if (nestedArg == nullptr) {
      continue;
    }
    extendedSubstitutions.emplace_back(nestedParams[nestedIndex].name, nestedArg);
  }
  return true;
}

bool TypeCheckerStatements::resolveConcreteCallPath(BindingReferenceContext &ctx,
                                                    const Expr &callExpr,
                                                    std::string &resolvedPathOut) {
  const std::vector<ParameterInfo> &params = ctx.params;
  std::unordered_map<std::string, BindingInfo> &locals = ctx.locals;

  resolvedPathOut = nameResolver_.preferredCollectionHelperResolvedPath(callExpr);
  if (resolvedPathOut.empty()) {
    resolvedPathOut = nameResolver_.resolveCalleePath(callExpr);
  }
  if (callExpr.kind() != Expr::Kind::Call) {
    return !resolvedPathOut.empty();
  }
  if (callExpr.isMethodCall) {
    if (callExpr.args().empty()) {
      return false;
    }
    bool isBuiltin = false;
    if (!nameResolver_.resolveMethodTarget(params,
                                           locals,
                                           callExpr.namespacePrefix(),
                                           callExpr.args().front(),
                                           callExpr.name(),
                                           resolvedPathOut,
                                           isBuiltin)) {
      return false;
    }
  }
  if (const std::string concreteResolvedPathOut =
          nameResolver_.resolveExprConcreteCallPath(params, locals, callExpr, resolvedPathOut);
      !concreteResolvedPathOut.empty()) {
    resolvedPathOut = concreteResolvedPathOut;
  }
  return !resolvedPathOut.empty();
}

bool TypeCheckerStatements::resolveReceiverRootExpr(BindingReferenceContext &ctx,
                                                    const Expr &expr,
                                                    const ExprSubstitutions &substitutions,
                                                    std::string &rootOut) {

  if (expr.kind() == Expr::Kind::Name) {
    size_t matchedIndex = 0;
    if (const Expr *substitutedExpr =
            findSubstitutedExpr(substitutions, expr.name(), &matchedIndex)) {
      const ExprSubstitutions reducedSubstitutions =
          removeSubstitutionAt(substitutions, matchedIndex);
      return resolveReceiverRootExpr(ctx, *substitutedExpr, reducedSubstitutions, rootOut);
    }
    return resolveBorrowRoot(ctx, expr.name(), rootOut);
  }
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  std::string builtinName;
  if (getBuiltinPointerName(expr, builtinName) && expr.args().size() == 1) {
    if (builtinName == "location" || builtinName == "dereference") {
      return resolveReceiverRootExpr(ctx, expr.args().front(), substitutions, rootOut);
    }
  }
  ExprSubstitutions nestedSubstitutions;
  const Expr *returnedValueExpr = nullptr;
  if (!appendCallSubstitutions(ctx, expr, substitutions, nestedSubstitutions, returnedValueExpr)) {
    return false;
  }
  return resolveReceiverRootExpr(ctx, *returnedValueExpr, nestedSubstitutions, rootOut);
}

bool TypeCheckerStatements::resolveStandaloneRefRootExpr(BindingReferenceContext &ctx,
                                                         const Expr &expr,
                                                         const ExprSubstitutions &substitutions,
                                                         std::string &rootOut) {

  if (expr.kind() == Expr::Kind::Name) {
    size_t matchedIndex = 0;
    if (const Expr *substitutedExpr =
            findSubstitutedExpr(substitutions, expr.name(), &matchedIndex)) {
      const ExprSubstitutions reducedSubstitutions =
          removeSubstitutionAt(substitutions, matchedIndex);
      return resolveStandaloneRefRootExpr(ctx, *substitutedExpr, reducedSubstitutions, rootOut);
    }
    return false;
  }
  if (expr.kind() == Expr::Kind::Call && expr.args().size() == 2) {
    std::string resolvedPath = nameResolver_.preferredCollectionHelperResolvedPath(expr);
    if (resolvedPath.empty()) {
      resolvedPath = nameResolver_.resolveCalleePath(expr);
    }
    (void)resolveConcreteCallPath(ctx, expr, resolvedPath);
    const std::string resolvedPathCanonical = canonicalizeLegacySoaRefHelperPath(resolvedPath);
    const bool resolvedCanonicalRefLike = isCanonicalSoaRefLikeHelperPath(resolvedPathCanonical);
    const bool resolvedExperimentalRefLike =
        isExperimentalSoaRefLikeHelperPath(resolvedPathCanonical);
    const bool isMethodRefCall =
        expr.isMethodCall &&
        (expr.name() == "ref" || resolvedCanonicalRefLike || resolvedExperimentalRefLike);
    const bool isHelperRefCall =
        !expr.isMethodCall &&
        (isSimpleCallName(expr, "ref") || resolvedCanonicalRefLike || resolvedExperimentalRefLike);
    if ((isMethodRefCall || isHelperRefCall) &&
        resolveReceiverRootExpr(ctx, expr.args().front(), substitutions, rootOut)) {
      return !rootOut.empty();
    }
  }
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  ExprSubstitutions nestedSubstitutions;
  const Expr *returnedValueExpr = nullptr;
  if (!appendCallSubstitutions(ctx, expr, substitutions, nestedSubstitutions, returnedValueExpr)) {
    return false;
  }
  return resolveStandaloneRefRootExpr(ctx, *returnedValueExpr, nestedSubstitutions, rootOut);
}

bool TypeCheckerStatements::isStandaloneRefCall(BindingReferenceContext &ctx, const Expr &expr) {

  if (expr.kind() != Expr::Kind::Call || expr.args().size() != 2) {
    return false;
  }
  std::string resolvedPath = nameResolver_.preferredCollectionHelperResolvedPath(expr);
  if (resolvedPath.empty()) {
    resolvedPath = nameResolver_.resolveCalleePath(expr);
  }
  (void)resolveConcreteCallPath(ctx, expr, resolvedPath);
  const std::string resolvedPathCanonical = canonicalizeLegacySoaRefHelperPath(resolvedPath);
  const bool resolvedCanonicalRefLike = isCanonicalSoaRefLikeHelperPath(resolvedPathCanonical);
  const bool resolvedExperimentalRefLike =
      isExperimentalSoaRefLikeHelperPath(resolvedPathCanonical);
  if (expr.isMethodCall) {
    return expr.name() == "ref" || resolvedCanonicalRefLike || resolvedExperimentalRefLike;
  }
  return isSimpleCallName(expr, "ref") || resolvedCanonicalRefLike || resolvedExperimentalRefLike;
}

bool TypeCheckerStatements::isMutableRootBinding(BindingReferenceContext &ctx,
                                                 const std::string &borrowRoot) {
  const std::vector<ParameterInfo> &params = ctx.params;
  std::unordered_map<std::string, BindingInfo> &locals = ctx.locals;

  if (borrowRoot.empty()) {
    return false;
  }
  if (const BindingInfo *paramBinding = findParamBinding(params, borrowRoot)) {
    return paramBinding->isMutable;
  }
  auto it = locals.find(borrowRoot);
  return it != locals.end() && it->second.isMutable;
}

bool TypeCheckerStatements::resolveBorrowRootExpr(BindingReferenceContext &ctx,
                                                  const Expr &targetExpr,
                                                  std::string &rootOut) {

  if (targetExpr.kind() == Expr::Kind::Name) {
    return resolveBorrowRoot(ctx, targetExpr.name(), rootOut);
  }
  std::string builtinName;
  if (targetExpr.kind() == Expr::Kind::Call && getBuiltinPointerName(targetExpr, builtinName) &&
      builtinName == "dereference" && targetExpr.args().size() == 1) {
    return resolvePointerRoot(ctx.st, targetExpr.args().front(), rootOut);
  }
  if (targetExpr.kind() == Expr::Kind::Call && targetExpr.isFieldAccess &&
      targetExpr.args().size() == 1) {
    std::string receiverRoot;
    if (!resolveBorrowRootExpr(ctx, targetExpr.args().front(), receiverRoot) ||
        receiverRoot.empty()) {
      return false;
    }
    rootOut = receiverRoot + "." + targetExpr.name();
    return true;
  }
  // An element of an array or vector borrows the binding that holds the collection: a push may move every element.
  if (targetExpr.kind() == Expr::Kind::Call && !targetExpr.isMethodCall &&
      targetExpr.args().size() == 2 &&
      (targetExpr.name() == "at" || targetExpr.name() == "at_unsafe")) {
    if (!resolveBorrowRootExpr(ctx, targetExpr.args().front(), rootOut)) {
      return false;
    }
    rootOut = rootOut.substr(0, rootOut.find('.'));
    return true;
  }
  return false;
}

} // namespace primec::semantics
