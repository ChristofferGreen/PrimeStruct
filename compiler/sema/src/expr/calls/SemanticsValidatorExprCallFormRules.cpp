#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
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

// The first rules of a call expression: is its form legal, are its arguments named correctly, and which control
// flow call is it? Each returns Done when it has decided the expression.

bool TypeCheckerExprs::validateExprEarlyPointerBuiltin(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const ExprDispatchBootstrap &dispatchBootstrap,
    bool &handledOut) {
  handledOut = false;

  auto isAcceptedLocationTarget = [&](const Expr &target, const auto &self) -> bool {
    if (target.kind() == Expr::Kind::Name) {
      return !host_.isEntryArgsName(target.name()) &&
             (locals.count(target.name()) != 0 || isParam(params, target.name()));
    }
    if (target.kind() != Expr::Kind::Call) {
      return false;
    }
    if (dispatchBootstrap.isDeclaredPointerLikeCall != nullptr &&
        dispatchBootstrap.isDeclaredPointerLikeCall(target)) {
      return true;
    }
    if (target.isFieldAccess && target.args().size() == 1) {
      return self(target.args().front(), self);
    }
    // `location(at(values, index))`: the address of an element of a local array or vector.
    if (!target.isMethodCall && target.args().size() == 2 &&
        (target.name() == "at" || target.name() == "at_unsafe") &&
        target.args().front().kind() == Expr::Kind::Name &&
        !host_.isEntryArgsName(target.args().front().name()) &&
        (locals.count(target.args().front().name()) != 0 ||
         isParam(params, target.args().front().name()))) {
      const BindingInfo *arrayBinding = nullptr;
      if (const auto localIt = locals.find(target.args().front().name()); localIt != locals.end()) {
        arrayBinding = &localIt->second;
      } else {
        arrayBinding = findParamBinding(params, target.args().front().name());
      }
      if (arrayBinding != nullptr) {
        std::string bindingType = normalizeBindingTypeName(arrayBinding->typeName);
        std::string wrapped = arrayBinding->typeTemplateArg;
        if (bindingType == "Reference" || bindingType == "Pointer") {
          std::string base;
          std::string argText;
          if (splitTemplateTypeName(normalizeBindingTypeName(wrapped), base, argText)) {
            bindingType = normalizeBindingTypeName(base);
          }
        }
        // An element of a `vector<T>` is a place too (`location(values[i])`).
        if (bindingType == "array" || bindingType == "vector") {
          return true;
        }
      }
    }
    // `location(holder.items[i])`: an element of a vector field of a local or parameter.
    if (!target.isMethodCall && target.args().size() == 2 &&
        (target.name() == "at" || target.name() == "at_unsafe") &&
        target.args().front().isFieldAccess && self(target.args().front(), self)) {
      std::string receiverType;
      std::string receiverBase;
      std::string receiverElement;
      if (inference_.inferQueryExprTypeText(target.args().front(), params, locals, receiverType) &&
          splitTemplateTypeName(
              normalizeBindingTypeName(receiverType), receiverBase, receiverElement) &&
          normalizeBindingTypeName(receiverBase) == "vector") {
        return true;
      }
    }
    std::string indexedElemType;
    const auto &dispatchResolvers = dispatchBootstrap.dispatchResolvers;
    const bool resolvesWrappedIndexedArgsPackElement =
        ((dispatchResolvers.resolveIndexedArgsPackElementType != nullptr &&
          dispatchResolvers.resolveIndexedArgsPackElementType(target, indexedElemType)) ||
         (dispatchResolvers.resolveWrappedIndexedArgsPackElementType != nullptr &&
          dispatchResolvers.resolveWrappedIndexedArgsPackElementType(target, indexedElemType)) ||
         (dispatchResolvers.resolveDereferencedIndexedArgsPackElementType != nullptr &&
          dispatchResolvers.resolveDereferencedIndexedArgsPackElementType(target,
                                                                          indexedElemType)));
    if (!resolvesWrappedIndexedArgsPackElement) {
      return false;
    }
    return unwrapReferencePointerTypeText(indexedElemType) != indexedElemType;
  };

  std::string earlyPointerBuiltin;
  if (!getBuiltinPointerName(expr, earlyPointerBuiltin)) {
    return true;
  }

  handledOut = true;
  auto failExprCallResolution = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  if (hasNamedArguments(expr.argNames())) {
    return failExprCallResolution("named arguments not supported for builtin calls");
  }
  if (!expr.templateArgs().empty()) {
    return failExprCallResolution("pointer helpers do not accept template arguments");
  }
  if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return failExprCallResolution("pointer helpers do not accept block arguments");
  }
  if (expr.args().size() != 1) {
    return failExprCallResolution("argument count mismatch for builtin " + earlyPointerBuiltin);
  }
  if (earlyPointerBuiltin == "location") {
    const Expr &target = expr.args().front();
    if (!isAcceptedLocationTarget(target, isAcceptedLocationTarget)) {
      return failExprCallResolution("location requires a local binding");
    }
  }
  if (earlyPointerBuiltin == "dereference" &&
      isRawPointerOperand(expr.args().front(), params, locals)) {
    return failExprCallResolution("RawPointer<T> cannot be dereferenced in safe code");
  }
  if (earlyPointerBuiltin == "dereference" &&
      !isPointerLikeExpr(expr.args().front(), params, locals) &&
      !dispatchBootstrap.isDeclaredPointerLikeCall(expr.args().front())) {
    return failExprCallResolution("dereference requires a pointer or reference");
  }
  skipMutBorrowPlaceCheck_ = earlyPointerBuiltin == "location";
  return validateExpr(params, locals, expr.args().front());
}

std::optional<std::string>
TypeCheckerExprs::pendingFieldViewNameFromRewrittenHelper(ExprCallContext &cc) {
  const std::vector<ParameterInfo> &params = cc.params;
  const std::unordered_map<std::string, BindingInfo> &locals = cc.locals;
  const Expr &expr = cc.expr;

  if (expr.kind() != Expr::Kind::Call || expr.args().size() < 2 ||
      expr.args()[1].kind() != Expr::Kind::Literal) {
    return std::nullopt;
  }
  const std::string resolvedPath = nameResolver_.resolveCalleePath(expr);
  const bool isFieldViewHelper = isExperimentalSoaFieldViewHelperPath(resolvedPath);
  if (!isFieldViewHelper) {
    return std::nullopt;
  }
  auto inferStructTypeText = [&]() -> std::optional<std::string> {
    if (!expr.templateArgs().empty()) {
      return expr.templateArgs().front();
    }
    if (expr.args().empty()) {
      return std::nullopt;
    }
    const Expr &receiverExpr = expr.args().front();
    auto extractReceiverStructType = [&](const BindingInfo &binding) -> std::optional<std::string> {
      std::string elemType;
      if (nameResolver_.extractExperimentalSoaVectorElementType(binding, elemType)) {
        return elemType;
      }
      return std::nullopt;
    };
    if (receiverExpr.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, receiverExpr.name())) {
        return extractReceiverStructType(*paramBinding);
      }
      auto localIt = locals.find(receiverExpr.name());
      if (localIt != locals.end()) {
        return extractReceiverStructType(localIt->second);
      }
    }
    BindingInfo receiverBinding;
    if (inference_.inferBindingTypeFromInitializer(receiverExpr, params, locals, receiverBinding)) {
      if (const auto elemType = extractReceiverStructType(receiverBinding)) {
        return elemType;
      }
    }
    std::string inferredTypeText;
    if (inference_.inferQueryExprTypeText(receiverExpr, params, locals, inferredTypeText)) {
      BindingInfo inferredBinding;
      std::string base;
      std::string argText;
      const std::string normalizedType = normalizeBindingTypeName(inferredTypeText);
      if (splitTemplateTypeName(normalizedType, base, argText)) {
        inferredBinding.typeName = normalizeBindingTypeName(base);
        inferredBinding.typeTemplateArg = argText;
      } else {
        inferredBinding.typeName = normalizedType;
        inferredBinding.typeTemplateArg.clear();
      }
      return extractReceiverStructType(inferredBinding);
    }
    return std::nullopt;
  };
  const auto structTypeText = inferStructTypeText();
  if (!structTypeText.has_value()) {
    return std::nullopt;
  }
  std::string currentNamespace;
  if (!state_.currentValidationState.context.definitionPath.empty()) {
    const size_t slash = state_.currentValidationState.context.definitionPath.find_last_of('/');
    if (slash != std::string::npos && slash > 0) {
      currentNamespace = state_.currentValidationState.context.definitionPath.substr(0, slash);
    }
  }
  const std::string lookupNamespace =
      !expr.namespacePrefix().empty() ? expr.namespacePrefix() : currentNamespace;
  const std::string structPath = resolveStructTypePath(
      normalizeBindingTypeName(*structTypeText), lookupNamespace, state_.structNames);
  auto defIt = state_.defMap.find(structPath);
  if (structPath.empty() || defIt == state_.defMap.end() || defIt->second == nullptr) {
    return std::nullopt;
  }
  const size_t fieldIndex = static_cast<size_t>(expr.args()[1].literalValue());
  size_t currentFieldIndex = 0;
  for (const auto &fieldStmt : defIt->second->statements) {
    bool isStaticField = false;
    for (const auto &transform : fieldStmt.transforms()) {
      if (transform.name == "static" || transform.name == "ctor_only") {
        isStaticField = true;
        break;
      }
    }
    if (!fieldStmt.isBinding || isCompileTimeTypeBinding(fieldStmt) || isStaticField) {
      continue;
    }
    if (currentFieldIndex == fieldIndex) {
      return fieldStmt.name();
    }
    ++currentFieldIndex;
  }
  return std::nullopt;
}

PhaseStatus TypeCheckerExprs::checkCallFormAndTasks(ExprCallContext &cc) {
  const std::vector<ParameterInfo> &params = cc.params;
  const std::unordered_map<std::string, BindingInfo> &locals = cc.locals;
  const Expr &expr = cc.expr;
  [[maybe_unused]] auto &enclosingStatements = cc.enclosingStatements;
  [[maybe_unused]] auto &statementIndex = cc.statementIndex;
  [[maybe_unused]] auto publishExprRootDiagnostic = [&]() -> bool {
    diagnostics_.captureExprContext(expr);
    return diagnostics_.publishCurrentStructuredDiagnosticNow();
  };
  [[maybe_unused]] auto failExprRootDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  if (expr.isBinding) {
    return cc.done(failExprRootDiagnostic(
        "binding not allowed in expression context; `[label] value` never constructs a value here, "
        "write variant construction with braces: Type{[variant] value}"));
  }
  if (isIfCall(expr)) {
    return cc.done(validateIfExpr(params, locals, expr));
  }
  if (auto noImportSoaDiagnostic =
          nameResolver_.noImportSoaHelperCallDiagnostic(expr, params, locals)) {
    return cc.done(failExprRootDiagnostic(std::move(*noImportSoaDiagnostic)));
  }
  if (borrowChecker_.isTaskTypeCarrierExpr(expr)) {
    return cc.done(borrowChecker_.validateTaskTypeCarrierExpr(
        params, locals, expr, enclosingStatements, statementIndex));
  }
  if (borrowChecker_.isTaskSpawnExpr(expr)) {
    return cc.done(borrowChecker_.validateTaskSpawnExpr(
        params, locals, expr, enclosingStatements, statementIndex));
  }
  if (borrowChecker_.isTaskWaitExpr(expr)) {
    return cc.done(borrowChecker_.validateTaskWaitExpr(
        params, locals, expr, state_.currentValidationState.borrowState));
  }
  if (!borrowChecker_.validateTaskHandleArgumentEscapes(
          params, locals, expr, state_.currentValidationState.borrowState)) {
    return cc.done(false);
  }
  if (!borrowChecker_.validateFunctionBoxSendable(expr)) {
    return cc.done(false);
  }
  if (!effectChecker_.validateFunctionBoxEffects(expr, &expr, effectCallerContext())) {
    return cc.done(false);
  }
  if (isSimpleCallName(expr, "move")) {
    bool handledMoveBuiltin = false;
    if (!validateExprMutationBorrowBuiltins(params, locals, expr, handledMoveBuiltin)) {
      return cc.done(false);
    }
    if (handledMoveBuiltin) {
      return cc.done(true);
    }
  }
  bool handledExplicitSumConstructor = false;
  if (!validateExplicitSumConstructorExpr(params, locals, expr, handledExplicitSumConstructor)) {
    return cc.done(false);
  }
  if (handledExplicitSumConstructor) {
    return cc.done(true);
  }
  if (expr.isMethodCall &&
      (expr.name() == "count" || collection_helpers::isGetHelperName(expr.name()) ||
       expr.name() == "ref") &&
      nameResolver_.hasVisibleDefinitionPathForCurrentImports(collection_helpers::kRootedSoaPrefix +
                                                              expr.name())) {
    for (const Expr &arg : expr.args()) {
      if (!validateExpr(params, locals, arg, enclosingStatements, statementIndex)) {
        return cc.done(false);
      }
    }
    return cc.done(true);
  }
  if (!expr.isMethodCall && !expr.isFieldAccess && expr.args().size() == 2 &&
      expr.args().front().kind() == Expr::Kind::Call) {
    const std::string canonicalSoaGetPath = canonicalizeLegacySoaGetHelperPath(expr.name());
    std::string soaGetHelper;
    if (isLegacyOrCanonicalSoaHelperPath(canonicalSoaGetPath, "get")) {
      soaGetHelper = "get";
    } else if (isLegacyOrCanonicalSoaHelperPath(canonicalSoaGetPath, collection_helpers::kGetRef)) {
      soaGetHelper = collection_helpers::kGetRef;
    }
    const bool usesCanonicalSoaGetSurface =
        expr.name().rfind(collection_paths::modulePrefix(collection_paths::kLegacySoaVectorFolder),
                          0) == 0 ||
        expr.namespacePrefix() ==
            collection_paths::moduleRootBare(collection_paths::kLegacySoaVectorFolder) ||
        expr.namespacePrefix() ==
            collection_paths::moduleRoot(collection_paths::kLegacySoaVectorFolder);
    if (!soaGetHelper.empty() && usesCanonicalSoaGetSurface) {
      std::string receiverTypeText;
      const bool receiverIsExperimentalSoa =
          inference_.inferQueryExprTypeText(
              expr.args().front(), params, locals, receiverTypeText) &&
          (receiverTypeText.find(collection_paths::kSoaVectorTypeName) != std::string::npos ||
           receiverTypeText.find(collection_paths::kExperimentalSoaVectorFolder) !=
               std::string::npos);
      if (!receiverIsExperimentalSoa) {
        return cc.done(failExprRootDiagnostic(soaUnavailableMethodDiagnostic(
            collection_paths::memberPath(collection_paths::kLegacySoaVectorFolder, soaGetHelper))));
      }
      if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
        return cc.done(failExprRootDiagnostic(soaGetHelper + " does not accept block arguments"));
      }
      if (!expr.templateArgs().empty()) {
        return cc.done(
            failExprRootDiagnostic(soaGetHelper + " does not accept template arguments"));
      }
      const Expr &indexExpr = expr.args()[1];
      if (indexExpr.kind() == Expr::Kind::BoolLiteral ||
          indexExpr.kind() == Expr::Kind::FloatLiteral ||
          indexExpr.kind() == Expr::Kind::StringLiteral) {
        return cc.done(failExprRootDiagnostic(soaGetHelper + " requires integer index"));
      }
      return cc.done(
          validateExpr(params, locals, expr.args().front(), enclosingStatements, statementIndex) &&
          validateExpr(params, locals, expr.args()[1], enclosingStatements, statementIndex));
    }
  }
  if (expr.isFieldAccess && expr.args().size() == 1 &&
      expr.args().front().kind() == Expr::Kind::Call) {
    const auto elementAccessHelper =
        nameResolver_.builtinSoaAccessHelperName(expr.args().front(), params, locals);
    if (elementAccessHelper.has_value() &&
        (*elementAccessHelper == "get" || *elementAccessHelper == collection_helpers::kGetRef ||
         *elementAccessHelper == "ref" || *elementAccessHelper == collection_helpers::kRefRef)) {
      if (auto noImportSoaDiagnostic =
              nameResolver_.noImportSoaHelperCallDiagnostic(expr.args().front(), params, locals)) {
        return cc.done(diagnostics_.failExprDiagnostic(expr.args().front(),
                                                       std::move(*noImportSoaDiagnostic)));
      }
      for (const Expr &arg : expr.args().front().args()) {
        if (!validateExpr(params, locals, arg, enclosingStatements, statementIndex)) {
          return cc.done(false);
        }
      }
      return cc.done(true);
    }
  }
  return PhaseStatus::Continue;
}

PhaseStatus TypeCheckerExprs::checkNamedArgumentsAndControlFlow(ExprCallContext &cc) {
  const std::vector<ParameterInfo> &params = cc.params;
  const std::unordered_map<std::string, BindingInfo> &locals = cc.locals;
  const Expr &expr = cc.expr;
  [[maybe_unused]] auto &effectScope = cc.effectScope;
  [[maybe_unused]] auto &resolved = cc.resolved;
  [[maybe_unused]] auto &enclosingStatements = cc.enclosingStatements;
  [[maybe_unused]] auto &statementIndex = cc.statementIndex;
  [[maybe_unused]] auto publishExprRootDiagnostic = [&]() -> bool {
    diagnostics_.captureExprContext(expr);
    return diagnostics_.publishCurrentStructuredDiagnosticNow();
  };
  [[maybe_unused]] auto failExprRootDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  if (!hasNamedArguments(expr.argNames())) {
    if (const auto pendingFieldName = pendingFieldViewNameFromRewrittenHelper(cc)) {
      std::string fieldViewPath = nameResolver_.resolveCalleePath(expr);
      if (const size_t suffix = fieldViewPath.find("__"); suffix != std::string::npos) {
        fieldViewPath.erase(suffix);
      }
      if (fieldViewPath == collection_helpers::kCanonicalSoaFieldView) {
        for (const Expr &arg : expr.args()) {
          if (!validateExpr(params, locals, arg, enclosingStatements, statementIndex)) {
            return cc.done(false);
          }
        }
        return cc.done(true);
      }
      if (!expr.args().empty() && expr.args().front().kind() == Expr::Kind::Call) {
        const auto elementAccessHelper =
            nameResolver_.builtinSoaAccessHelperName(expr.args().front(), params, locals);
        if (elementAccessHelper.has_value() &&
            (*elementAccessHelper == "get" || *elementAccessHelper == collection_helpers::kGetRef ||
             *elementAccessHelper == "ref" ||
             *elementAccessHelper == collection_helpers::kRefRef)) {
          for (const Expr &arg : expr.args().front().args()) {
            if (!validateExpr(params, locals, arg, enclosingStatements, statementIndex)) {
              return cc.done(false);
            }
          }
          return cc.done(true);
        }
      }
      return cc.done(failExprRootDiagnostic(
          soaUnavailableMethodDiagnostic(soaFieldViewHelperPath(*pendingFieldName))));
    }
  }
  auto isPendingSoaSchemaHelperCall = [&]() {
    if (expr.isMethodCall || expr.name().empty()) {
      return false;
    }
    std::string normalizedName = expr.name();
    if (!normalizedName.empty() && normalizedName.front() == '/') {
      normalizedName.erase(normalizedName.begin());
    }
    const std::string normalizedNamespace =
        !expr.namespacePrefix().empty() && expr.namespacePrefix().front() == '/'
            ? expr.namespacePrefix().substr(1)
            : expr.namespacePrefix();
    const bool isQualifiedStructSchemaCall = normalizedName == "Struct/SoaSchemaFieldCount" ||
                                             normalizedName == "Struct/SoaSchemaElementStride" ||
                                             normalizedName == "Struct/SoaSchemaFieldOffset";
    const bool isSplitStructSchemaCall =
        normalizedNamespace == "Struct" &&
        (normalizedName == "SoaSchemaFieldCount" || normalizedName == "SoaSchemaElementStride" ||
         normalizedName == "SoaSchemaFieldOffset");
    if (!isQualifiedStructSchemaCall && !isSplitStructSchemaCall) {
      return false;
    }
    return isExperimentalSoaColumnFieldSchemaHelperPath(
        state_.currentValidationState.context.definitionPath);
  };
  if (isPendingSoaSchemaHelperCall()) {
    for (const Expr &arg : expr.args()) {
      if (!validateExpr(params, locals, arg, enclosingStatements, statementIndex)) {
        return cc.done(false);
      }
    }
    return cc.done(true);
  }
  if (!hasNamedArguments(expr.argNames())) {
    if (const auto pendingPath =
            nameResolver_.builtinSoaDirectPendingHelperPath(expr, params, locals)) {
      std::string pendingFieldName;
      if (splitSoaFieldViewHelperPath(*pendingPath, &pendingFieldName)) {
        return cc.done(failExprRootDiagnostic(soaUnavailableMethodDiagnostic(*pendingPath)));
      }
    }
  }
  if (!expr.transforms().empty()) {
    std::unordered_set<std::string> executionEffects;
    if (!effectChecker_.resolveExecutionEffects(
            expr, state_.currentValidationState.context.activeEffects, executionEffects)) {
      return cc.done(false);
    }
    effectScope.emplace(state_.currentValidationState.context.activeEffects,
                        std::move(executionEffects));
  }
  if (isMatchCall(expr)) {
    Expr expanded;
    if (!lowerMatchToIf(expr, expanded, diagnostics_.error())) {
      return cc.done(false);
    }
    return cc.done(validateExpr(params, locals, expanded));
  }
  if (isPickCall(expr)) {
    return cc.done(validatePickExpr(params, locals, expr));
  }
  if (isIfCall(expr)) {
    return cc.done(validateIfExpr(params, locals, expr));
  }
  if (!expr.isMethodCall && isSimpleCallName(expr, "uninitialized")) {
    if (hasNamedArguments(expr.argNames())) {
      return cc.done(failExprRootDiagnostic("named arguments not supported for builtin calls"));
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return cc.done(failExprRootDiagnostic("uninitialized does not accept block arguments"));
    }
    if (!expr.args().empty()) {
      return cc.done(failExprRootDiagnostic("uninitialized does not accept arguments"));
    }
    if (expr.templateArgs().size() != 1) {
      return cc.done(
          failExprRootDiagnostic("uninitialized requires exactly one template argument"));
    }
    return cc.done(true);
  }
  if (!expr.isMethodCall && (isSimpleCallName(expr, "init") || isSimpleCallName(expr, "drop") ||
                             isSimpleCallName(expr, "take") || isSimpleCallName(expr, "borrow"))) {
    const std::string name = expr.name();
    auto isUninitializedStorage = [&](const Expr &arg) -> bool {
      BindingInfo binding;
      bool resolved = false;
      if (!inference_.resolveUninitializedStorageBinding(params, locals, arg, binding, resolved)) {
        return false;
      }
      if (!resolved || binding.typeName != "uninitialized" || binding.typeTemplateArg.empty()) {
        return false;
      }
      return true;
    };
    const bool treatAsUninitializedHelper =
        (name != "take") || (!expr.args().empty() && isUninitializedStorage(expr.args().front()));
    if (treatAsUninitializedHelper) {
      if (hasNamedArguments(expr.argNames())) {
        return cc.done(failExprRootDiagnostic("named arguments not supported for builtin calls"));
      }
      if (!expr.templateArgs().empty()) {
        return cc.done(failExprRootDiagnostic(name + " does not accept template arguments"));
      }
      if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
        return cc.done(failExprRootDiagnostic(name + " does not accept block arguments"));
      }
      const size_t expectedArgs = (name == "init") ? 2 : 1;
      if (expr.args().size() != expectedArgs) {
        return cc.done(failExprRootDiagnostic(name + " requires exactly " +
                                              std::to_string(expectedArgs) + " argument" +
                                              (expectedArgs == 1 ? "" : "s")));
      }
      if (name == "init" || name == "drop") {
        return cc.done(failExprRootDiagnostic(name + " is only supported as a statement"));
      }
      for (const auto &arg : expr.args()) {
        if (!validateExpr(params, locals, arg)) {
          return cc.done(false);
        }
      }
      if (!isUninitializedStorage(expr.args().front())) {
        return cc.done(failExprRootDiagnostic(name + " requires uninitialized<T> storage"));
      }
      return cc.done(true);
    }
  }
  if (nameResolver_.isBuiltinBlockCall(expr) && expr.hasBodyArguments) {
    return cc.done(validateBlockExpr(params, locals, expr));
  }
  if (nameResolver_.isBuiltinBlockCall(expr)) {
    return cc.done(failExprRootDiagnostic("block requires block arguments"));
  }
  if (isLoopCall(expr)) {
    return cc.done(failExprRootDiagnostic("loop is only supported as a statement"));
  }
  if (isWhileCall(expr)) {
    return cc.done(failExprRootDiagnostic("while is only supported as a statement"));
  }
  if (isForCall(expr)) {
    return cc.done(failExprRootDiagnostic("for is only supported as a statement"));
  }
  if (isRepeatCall(expr)) {
    return cc.done(failExprRootDiagnostic("repeat is only supported as a statement"));
  }
  if (isSimpleCallName(expr, "dispatch")) {
    return cc.done(failExprRootDiagnostic("dispatch is only supported as a statement"));
  }
  if (isSimpleCallName(expr, "buffer_store")) {
    return cc.done(failExprRootDiagnostic("buffer_store is only supported as a statement"));
  }
  if (isSimpleCallName(expr, "atomic_add_f32")) {
    return cc.done(failExprRootDiagnostic("atomic_add_f32 is only supported as a statement"));
  }
  if (isSimpleCallName(expr, "atomic_add_i32")) {
    return cc.done(failExprRootDiagnostic("atomic_add_i32 is only supported as a statement"));
  }
  if (isSimpleCallName(expr, "accel_intersect_triangles")) {
    return cc.done(
        failExprRootDiagnostic("accel_intersect_triangles is only supported as a statement"));
  }
  return PhaseStatus::Continue;
}

} // namespace primec::semantics
