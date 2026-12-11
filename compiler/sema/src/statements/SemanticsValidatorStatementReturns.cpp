#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "typecheck/TypeCheckerExprs.h"

#include "ownership/SemanticsBorrowedParameterMessages.h"

#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <array>
#include <cctype>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "statements/SemanticsValidatorStatementReturnsHelpers.h"

namespace primec::semantics {
using namespace statementReturnsHelpers;

bool TypeCheckerStatements::validateReturnStatement(
    const std::vector<ParameterInfo> &params,
    std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &stmt,
    ReturnKind returnKind,
    bool allowReturn,
    bool *sawReturn,
    const std::string &namespacePrefix) {
  auto failReturnDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(stmt, std::move(message));
  };
  auto rewriteAutoReturnDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(stmt, std::move(message));
  };
  if (hasNamedArguments(stmt.argNames())) {
    return failReturnDiagnostic("named arguments not supported for builtin calls");
  }
  if (!allowReturn) {
    return failReturnDiagnostic("return not allowed in execution body");
  }
  if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
    return failReturnDiagnostic("return does not accept block arguments");
  }
  auto declaresAutoReturn = [&]() {
    auto defIt = state_.defMap.find(state_.currentValidationState.context.definitionPath);
    if (defIt == state_.defMap.end() || defIt->second == nullptr) {
      return false;
    }
    for (const auto &transform : defIt->second->transforms) {
      if (transform.name == "return" && transform.templateArgs.size() == 1 &&
          transform.templateArgs.front() == "auto") {
        return true;
      }
    }
    return false;
  };
  if (returnKind == ReturnKind::Void) {
    if (!stmt.args().empty()) {
      // A `return<auto>` definition that forwards a call (a generic one
      // calling its closure parameter) infers void when that call is void;
      // the call then runs as a statement before the return.
      const bool forwardsVoidCall =
          stmt.args().size() == 1 && stmt.args().front().kind() == Expr::Kind::Call &&
          declaresAutoReturn() &&
          inference_.inferExprReturnKind(stmt.args().front(), params, locals) == ReturnKind::Void;
      if (!forwardsVoidCall) {
        return failReturnDiagnostic("return value not allowed for void definition");
      }
      if (!validateStatement(params,
                             locals,
                             stmt.args().front(),
                             returnKind,
                             false,
                             true,
                             nullptr,
                             namespacePrefix)) {
        return false;
      }
    }
    if (!borrowChecker_.validateNoLiveTaskHandlesAtReturn(
            stmt, state_.currentValidationState.borrowState)) {
      return false;
    }
  } else {
    if (stmt.args().size() != 1) {
      return failReturnDiagnostic("return requires exactly one argument");
    }
    if (!exprs_.validateExpr(params, locals, stmt.args().front())) {
      if (declaresAutoReturn() &&
          isUnknownBorrowedKeyValueAccessMethodDiagnostic(diagnostics_.error())) {
        return rewriteAutoReturnDiagnostic("unable to infer return type on " +
                                           state_.currentValidationState.context.definitionPath);
      }
      return false;
    }
    if (!borrowChecker_.validateTaskHandleReturnEscape(params, locals, stmt.args().front(), stmt)) {
      return false;
    }
    if (!borrowChecker_.validateNoLiveTaskHandlesAtReturn(
            stmt, state_.currentValidationState.borrowState)) {
      return false;
    }
    auto bindingTypeText = [](const BindingInfo &binding) {
      if (binding.typeTemplateArg.empty()) {
        return binding.typeName;
      }
      return binding.typeName + "<" + binding.typeTemplateArg + ">";
    };
    const auto effectiveNamespacePrefix = [&]() {
      auto parentPath = [](const std::string &path) {
        const size_t slash = path.find_last_of('/');
        if (slash == std::string::npos || slash == 0) {
          return std::string{};
        }
        return path.substr(0, slash);
      };
      if (!namespacePrefix.empty()) {
        if (state_.defMap.count(namespacePrefix) > 0) {
          return parentPath(namespacePrefix);
        }
        return namespacePrefix;
      }
      const std::string &definitionPath = state_.currentValidationState.context.definitionPath;
      return parentPath(definitionPath);
    };
    auto localGeneratedStructReturnPath = [&](const BindingInfo &binding) {
      const std::string &definitionPath = state_.currentValidationState.context.definitionPath;
      if (definitionPath.empty() || state_.structNames.count(definitionPath) > 0) {
        return std::string{};
      }
      std::string typeText = binding.typeName;
      if (!binding.typeTemplateArg.empty()) {
        typeText += "<" + binding.typeTemplateArg + ">";
      }
      std::string resolved = resolveStructTypePath(typeText, definitionPath, state_.structNames);
      if (resolved.empty()) {
        resolved = resolveStructTypePath(binding.typeName, definitionPath, state_.structNames);
      }
      const std::string localPrefix = definitionPath + "/";
      if (!resolved.empty() && resolved.rfind(localPrefix, 0) == 0) {
        return resolved;
      }
      return std::string{};
    };
    auto rejectLocalGeneratedStructReturn = [&]() -> bool {
      BindingInfo binding;
      if (!inference_.inferBindingTypeFromInitializer(
              stmt.args().front(), params, locals, binding)) {
        const Expr &returnExpr = stmt.args().front();
        if (returnExpr.kind() != Expr::Kind::Name) {
          return true;
        }
        auto localIt = locals.find(returnExpr.name());
        if (localIt == locals.end()) {
          return true;
        }
        binding = localIt->second;
      }
      const std::string localStructPath = localGeneratedStructReturnPath(binding);
      if (localStructPath.empty()) {
        return true;
      }
      return failReturnDiagnostic(SemanticDiagnostics::formatLocalGeneratedStructEscapeDiagnostic(
          state_.program, localStructPath));
    };
    if (!rejectLocalGeneratedStructReturn()) {
      return false;
    }
    auto resultOkPayloadIndex = [&](const Expr &expr) -> std::optional<size_t> {
      if (expr.kind() != Expr::Kind::Call || expr.hasBodyArguments ||
          !expr.bodyArguments().empty() || !expr.templateArgs().empty()) {
        return std::nullopt;
      }
      const std::string resolved = nameResolver_.resolveCalleePath(expr);
      if (resolved != "/result/ok" && resolved != "/Result/ok" &&
          !isSimpleCallName(expr, "Result.ok") && !(expr.isMethodCall && expr.name() == "ok")) {
        return std::nullopt;
      }
      if (expr.isMethodCall && !expr.args().empty() &&
          expr.args().front().kind() == Expr::Kind::Name &&
          normalizeBindingTypeName(expr.args().front().name()) == "Result") {
        return size_t{1};
      }
      return size_t{0};
    };
    auto validateResultOkReturnPayload = [&]() -> bool {
      if (!state_.currentValidationState.context.resultType.has_value() ||
          !state_.currentValidationState.context.resultType->isResult) {
        return true;
      }
      const Expr &returnExpr = stmt.args().front();
      const std::optional<size_t> payloadIndex = resultOkPayloadIndex(returnExpr);
      if (!payloadIndex.has_value()) {
        return true;
      }
      const ResultTypeInfo &resultType = *state_.currentValidationState.context.resultType;
      const bool hasPayload = *payloadIndex < returnExpr.args().size();
      if (!resultType.hasValue) {
        if (!hasPayload) {
          return true;
        }
        return failReturnDiagnostic(
            "no inferred sum variant for Result accepts payload; candidates: ok, error");
      }
      if (!hasPayload || returnExpr.args().size() != *payloadIndex + 1) {
        return failReturnDiagnostic(
            "no inferred sum variant for Result accepts payload; candidates: ok, error");
      }
      const Expr &payload = returnExpr.args()[*payloadIndex];
      BindingInfo payloadBinding;
      if (inference_.inferBindingTypeFromInitializer(payload, params, locals, payloadBinding) &&
          inference_.errorTypesMatch(
              bindingTypeText(payloadBinding), resultType.valueType, effectiveNamespacePrefix())) {
        return true;
      }
      const ReturnKind expectedKind =
          returnKindForTypeName(normalizeBindingTypeName(resultType.valueType));
      const ReturnKind actualKind = inference_.inferExprReturnKind(payload, params, locals);
      if (expectedKind != ReturnKind::Unknown && actualKind == expectedKind) {
        return true;
      }
      return failReturnDiagnostic(
          "no inferred sum variant for Result accepts payload; candidates: ok, error");
    };
    if (!validateResultOkReturnPayload()) {
      return false;
    }
    auto isStandaloneSoaRefCall = [&](const Expr &expr,
                                      const Expr *&receiverOut) -> bool {
      receiverOut = nullptr;
      if (expr.kind() != Expr::Kind::Call || expr.args().size() != 2) {
        return false;
      }
      const std::string resolvedPath = nameResolver_.resolveCalleePath(expr);
      std::string resolvedPathNoTemplate = resolvedPath;
      const size_t resolvedTemplateSuffix = resolvedPathNoTemplate.find("__t");
      if (resolvedTemplateSuffix != std::string::npos) {
        resolvedPathNoTemplate.erase(resolvedTemplateSuffix);
      }
      const std::string resolvedPathCanonical =
          canonicalizeLegacySoaRefHelperPath(resolvedPathNoTemplate);
      const bool resolvedCanonicalRefLike =
          isCanonicalSoaRefLikeHelperPath(resolvedPathCanonical);
      const bool resolvedExperimentalRefLike =
          isExperimentalSoaRefLikeHelperPath(resolvedPathNoTemplate);
      const auto soaAccessHelper = nameResolver_.builtinSoaAccessHelperName(expr, params, locals);
      const bool oldSurfaceCallShape =
          soaAccessHelper.has_value() &&
          (((*soaAccessHelper == "ref" && isSimpleCallName(expr, "ref")) ||
            (*soaAccessHelper == collection_helpers::kRefRef &&
             isSimpleCallName(expr, collection_helpers::kRefRef))) ||
           (expr.isMethodCall && expr.name() == *soaAccessHelper) ||
           isLegacyOrCanonicalSoaHelperPath(resolvedPathCanonical, *soaAccessHelper));
      if (oldSurfaceCallShape && nameResolver_.hasVisibleDefinitionPathForCurrentImports(
                                     collection_helpers::kRootedSoaPrefix + *soaAccessHelper)) {
        return false;
      }
      if (expr.isMethodCall) {
        if (!collection_helpers::isRefHelperName(expr.name()) && !resolvedCanonicalRefLike &&
            !resolvedExperimentalRefLike) {
          return false;
        }
        receiverOut = &expr.args().front();
        return true;
      }
      if (!isSimpleCallName(expr, "ref") &&
          !isSimpleCallName(expr, collection_helpers::kRefRef) &&
          !resolvedCanonicalRefLike && !resolvedExperimentalRefLike) {
        return false;
      }
      receiverOut = &expr.args().front();
      return true;
    };
    auto failReturnEscapeDiagnostic = [&](std::string message) -> bool {
      return failReturnDiagnostic(std::move(message));
    };
    const Expr &returnExpr = stmt.args().front();
    auto pendingFieldViewPathFromHelper = [&]() -> std::optional<std::string> {
      if (returnExpr.kind() != Expr::Kind::Call || returnExpr.args().size() < 2 ||
          returnExpr.args()[1].kind() != Expr::Kind::Literal) {
        return std::nullopt;
      }
      const std::string resolvedPath = nameResolver_.resolveCalleePath(returnExpr);
      if (!isExperimentalSoaFieldViewHelperPath(resolvedPath)) {
        return std::nullopt;
      }
      auto inferStructTypeText = [&]() -> std::optional<std::string> {
        if (!returnExpr.templateArgs().empty()) {
          return returnExpr.templateArgs().front();
        }
        if (returnExpr.args().empty()) {
          return std::nullopt;
        }
        const Expr &receiverExpr = returnExpr.args().front();
        auto extractReceiverStructType = [&](const BindingInfo &binding)
            -> std::optional<std::string> {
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
        if (inference_.inferBindingTypeFromInitializer(
                receiverExpr, params, locals, receiverBinding)) {
          if (const auto elemType = extractReceiverStructType(receiverBinding)) {
            return elemType;
          }
        }
        std::string inferredTypeText;
        if (inference_.inferQueryExprTypeText(receiverExpr, params, locals, inferredTypeText)) {
          BindingInfo inferredBinding;
          std::string base;
          std::string argText;
          const std::string normalizedType =
              normalizeBindingTypeName(inferredTypeText);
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
      const std::string structPath = resolveStructTypePath(
          normalizeBindingTypeName(*structTypeText), namespacePrefix, state_.structNames);
      auto defIt = state_.defMap.find(structPath);
      if (structPath.empty() || defIt == state_.defMap.end() || defIt->second == nullptr) {
        return std::nullopt;
      }
      size_t fieldIndex = 0;
      if (returnExpr.args()[1].literalValue() >
          static_cast<uint64_t>(std::numeric_limits<size_t>::max())) {
        return std::nullopt;
      }
      fieldIndex = static_cast<size_t>(returnExpr.args()[1].literalValue());
      size_t currentFieldIndex = 0;
      for (const auto &fieldStmt : defIt->second->statements) {
        bool isStaticField = false;
        for (const auto &transform : fieldStmt.transforms()) {
          if (transform.name == "static" || transform.name == "ctor_only") {
            isStaticField = true;
            break;
          }
        }
        if (!fieldStmt.isBinding || isCompileTimeTypeBinding(fieldStmt) ||
            isStaticField) {
          continue;
        }
        if (currentFieldIndex == fieldIndex) {
          return soaFieldViewHelperPath(fieldStmt.name());
        }
        ++currentFieldIndex;
      }
      return std::nullopt;
    };
    if (const auto pendingPath =
            nameResolver_.builtinSoaDirectPendingHelperPath(returnExpr, params, locals)) {
      std::string pendingFieldName;
      if (splitSoaFieldViewHelperPath(*pendingPath, &pendingFieldName)) {
        return failReturnEscapeDiagnostic("field-view escapes via return");
      }
      return failReturnDiagnostic(
          soaUnavailableMethodDiagnostic(*pendingPath));
    }
    if (const auto pendingFieldPath = pendingFieldViewPathFromHelper()) {
      return failReturnDiagnostic(
          soaUnavailableMethodDiagnostic(*pendingFieldPath));
    }
    auto declaredReferenceReturnTarget = [&]() -> std::optional<std::string> {
      auto defIt = state_.defMap.find(state_.currentValidationState.context.definitionPath);
      if (defIt == state_.defMap.end() || defIt->second == nullptr) {
        return std::nullopt;
      }
      for (const auto &transform : defIt->second->transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        std::string base;
        std::string arg;
        if (!splitTemplateTypeName(transform.templateArgs.front(), base, arg) || base != "Reference") {
          continue;
        }
        std::vector<std::string> args;
        if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
          return std::nullopt;
        }
        return args.front();
      }
      return std::nullopt;
    };
    auto normalizeReferenceTarget = [&](const std::string &target) -> std::string {
      std::string trimmed = target;
      size_t start = 0;
      while (start < trimmed.size() && std::isspace(static_cast<unsigned char>(trimmed[start])) != 0) {
        ++start;
      }
      size_t end = trimmed.size();
      while (end > start && std::isspace(static_cast<unsigned char>(trimmed[end - 1])) != 0) {
        --end;
      }
      trimmed = trimmed.substr(start, end - start);
      return normalizeBindingTypeName(trimmed);
    };
    const std::optional<std::string> expectedReferenceReturnTarget =
        declaredReferenceReturnTarget();
    const Expr *escapeReceiver = nullptr;
    if (isStandaloneSoaRefCall(returnExpr, escapeReceiver) && escapeReceiver != nullptr &&
        escapeReceiver->kind() != Expr::Kind::Name && !expectedReferenceReturnTarget.has_value()) {
      return failReturnEscapeDiagnostic("reference escapes via return");
    }
    if (nameResolver_.isBuiltinSoaFieldViewExpr(returnExpr, params, locals, nullptr) &&
        !returnExpr.args().empty()) {
      return failReturnEscapeDiagnostic("field-view escapes via return");
    }
    // A pointer to one of this definition's locals dangles once it returns.
    if (!state_.currentValidationState.context.definitionIsUnsafe) {
      std::string localPointerRoot;
      if (borrowChecker_.resolveEscapingLocalPointerRoot(
              params, locals, returnExpr, localPointerRoot)) {
        return failReturnEscapeDiagnostic("pointer escapes via return (root: " + localPointerRoot +
                                          ")");
      }
    }
    // A parameter without `copy`/`move` borrows the caller's value (docs/spec/value-lifecycle.md,
    // Parameter Passing); returning it would hand out the caller's storage. Values that copy
    // trivially (scalars, strings, pointers, plain structs) are returned by copy.
    if (!expectedReferenceReturnTarget.has_value() &&
        borrowChecker_.isOwningBorrowedParameter(
            params, returnExpr, namespacePrefix, borrowReadContext())) {
      return failReturnEscapeDiagnostic(
          borrowedParameterEscapeMessage("return", returnExpr.name()));
    }
    // A closure's `Reference<T>` parameter is valid only inside the call (a `locked` body); returning it by
    // value would copy the referent out of its guard (docs/spec/value-lifecycle.md, Lambdas).
    if (!expectedReferenceReturnTarget.has_value() && returnExpr.kind() == Expr::Kind::Name &&
        state_.currentValidationState.context.definitionPath.find("__lambda") !=
            std::string::npos) {
      const BindingInfo *referenceParam = findParamBinding(params, returnExpr.name());
      if (referenceParam != nullptr && referenceParam->typeName == "Reference" &&
          !referenceParam->isCopy && !referenceParam->isMove) {
        return failReturnEscapeDiagnostic(
            borrowedParameterEscapeMessage("return", returnExpr.name()));
      }
    }
    // The payload binding of a `pick` on a sum somebody else owns stands for their storage too.
    if (!expectedReferenceReturnTarget.has_value() && returnExpr.kind() == Expr::Kind::Name &&
        state_.currentValidationState.borrowState.lentPickPayloadBinders.count(returnExpr.name()) >
            0) {
      return failReturnEscapeDiagnostic("borrowed pick payload escapes via return: " +
                                        returnExpr.name());
    }
    auto isStandaloneBorrowStorageExpr = [&](const Expr &candidate) {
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
    };
    auto resolveDirectBorrowReturnTargetType = [&](const Expr &expr,
                                                   std::string &targetOut) -> bool {
      if (expr.kind() != Expr::Kind::Call || expr.isMethodCall ||
          !isSimpleCallName(expr, "borrow") || expr.args().size() != 1) {
        return false;
      }
      const Expr &storage = expr.args().front();
      if (!isStandaloneBorrowStorageExpr(storage)) {
        return false;
      }
      BindingInfo binding;
      bool resolved = false;
      if (!inference_.resolveUninitializedStorageBinding(
              params, locals, storage, binding, resolved)) {
        return false;
      }
      if (!resolved || binding.typeName != "uninitialized" || binding.typeTemplateArg.empty()) {
        return false;
      }
      targetOut = binding.typeTemplateArg;
      return true;
    };
    using ExprSubstitutions = std::vector<std::pair<std::string, const Expr *>>;
    auto findSubstitutedExpr = [&](const ExprSubstitutions &substitutions,
                                   const std::string &name,
                                   size_t *matchedIndexOut = nullptr) -> const Expr * {
      for (size_t index = substitutions.size(); index > 0; --index) {
        if (substitutions[index - 1].first == name) {
          if (matchedIndexOut != nullptr) {
            *matchedIndexOut = index - 1;
          }
          return substitutions[index - 1].second;
        }
      }
      return nullptr;
    };
    auto removeSubstitutionAt = [&](const ExprSubstitutions &substitutions,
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
    };
    auto appendCallSubstitutions =
        [&](const Expr &callExpr,
            const ExprSubstitutions &baseSubstitutions,
            ExprSubstitutions &extendedSubstitutions,
            const Expr *&returnedValueExprOut) -> bool {
          returnedValueExprOut = nullptr;
          std::string resolvedCallPath = !callExpr.resolvedCallPath().empty()
                                             ? callExpr.resolvedCallPath()
                                             : nameResolver_.resolveCalleePath(callExpr);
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
          resolvedCallPath =
              nameResolver_.resolveExprConcreteCallPath(params, locals, callExpr, resolvedCallPath);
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
          if (!buildOrderedArguments(nestedParams,
                                     callExpr.args(),
                                     callExpr.argNames(),
                                     nestedOrderedArgs,
                                     nestedArgError)) {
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
        };
    auto resolveConcreteCallPath = [&](const Expr &callExpr, std::string &resolvedPathOut) -> bool {
      resolvedPathOut = nameResolver_.resolveCalleePath(callExpr);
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
      resolvedPathOut =
          nameResolver_.resolveExprConcreteCallPath(params, locals, callExpr, resolvedPathOut);
      return !resolvedPathOut.empty();
    };
    auto referenceRootForReturnBinding = [&](const std::string &bindingName,
                                             const BindingInfo &binding) -> std::string {
      if (binding.typeName != "Reference" && binding.typeName != "Pointer") {
        return "";
      }
      if (!binding.referenceRoot.empty()) {
        return binding.referenceRoot;
      }
      return bindingName;
    };
    std::function<bool(const Expr &, const ExprSubstitutions &, std::string &, bool &)>
        resolveParameterOwnedBorrowReturnTarget;
    resolveParameterOwnedBorrowReturnTarget = [&](const Expr &returnExpr,
                                                  const ExprSubstitutions &substitutions,
                                                  std::string &targetOut,
                                                  bool &recognizedOut) -> bool {
      recognizedOut = false;
      targetOut.clear();
      if (returnExpr.kind() == Expr::Kind::Name) {
        size_t matchedIndex = 0;
        if (const Expr *substitutedExpr =
                findSubstitutedExpr(substitutions, returnExpr.name(), &matchedIndex)) {
          const ExprSubstitutions reducedSubstitutions =
              removeSubstitutionAt(substitutions, matchedIndex);
          return resolveParameterOwnedBorrowReturnTarget(*substitutedExpr,
                                                         reducedSubstitutions,
                                                         targetOut,
                                                         recognizedOut);
        }
        return false;
      }

      auto parameterOwnedRoot = [&](const std::string &candidateRoot) {
        if (candidateRoot.empty()) {
          return false;
        }
        for (const auto &param : params) {
          std::string paramRoot;
          if (param.binding.typeName == "Reference" || param.binding.typeName == "Pointer") {
            paramRoot = referenceRootForReturnBinding(param.name, param.binding);
          } else {
            paramRoot = param.name;
          }
          if (!paramRoot.empty() &&
              (candidateRoot == paramRoot || candidateRoot.rfind(paramRoot + ".", 0) == 0)) {
            return true;
          }
        }
        return false;
      };
      auto resolvePointerLikeRoot = [&](const std::string &bindingName,
                                        const BindingInfo &binding,
                                        bool isParamBinding,
                                        std::string &rootOut) -> bool {
        if (binding.typeName != "Reference" && binding.typeName != "Pointer") {
          return false;
        }
        const std::string root = referenceRootForReturnBinding(bindingName, binding);
        if (root.empty()) {
          return false;
        }
        if (!isParamBinding && !parameterOwnedRoot(root)) {
          return false;
        }
        rootOut = root;
        return true;
      };
      std::function<bool(const Expr &, std::string &)> resolveParameterOwnedStorageRoot;
      resolveParameterOwnedStorageRoot = [&](const Expr &storageExpr,
                                             std::string &rootOut) -> bool {
        if (storageExpr.kind() == Expr::Kind::Name) {
          if (const Expr *substitutedExpr =
                  findSubstitutedExpr(substitutions, storageExpr.name())) {
            return resolveParameterOwnedStorageRoot(*substitutedExpr, rootOut);
          }
          if (const BindingInfo *paramBinding = findParamBinding(params, storageExpr.name())) {
            if (resolvePointerLikeRoot(storageExpr.name(), *paramBinding, true, rootOut)) {
              return true;
            }
            rootOut = storageExpr.name();
            return true;
          }
          auto localIt = locals.find(storageExpr.name());
          if (localIt == locals.end()) {
            return false;
          }
          if (!localIt->second.referenceRoot.empty()) {
            rootOut = localIt->second.referenceRoot;
            return true;
          }
          return resolvePointerLikeRoot(localIt->first, localIt->second, false, rootOut);
        }

        std::string builtinName;
        if (storageExpr.kind() == Expr::Kind::Call &&
            getBuiltinPointerName(storageExpr, builtinName) && builtinName == "dereference" &&
            storageExpr.args().size() == 1) {
          return resolveParameterOwnedStorageRoot(storageExpr.args().front(), rootOut);
        }

        if (storageExpr.kind() == Expr::Kind::Call && storageExpr.isFieldAccess &&
            storageExpr.args().size() == 1) {
          std::string receiverRoot;
          if (!resolveParameterOwnedStorageRoot(storageExpr.args().front(), receiverRoot) ||
              receiverRoot.empty()) {
            return false;
          }
          rootOut = receiverRoot + "." + storageExpr.name();
          return true;
        }

        return false;
      };
      auto resolveStandaloneSoaRefReturnTarget = [&](const Expr &candidate,
                                                     std::string &targetTypeOut)
          -> bool {
        const Expr *escapeReceiver = nullptr;
        if (!isStandaloneSoaRefCall(candidate, escapeReceiver) ||
            escapeReceiver == nullptr) {
          return false;
        }
        std::string borrowRoot;
        if (!resolveParameterOwnedStorageRoot(*escapeReceiver, borrowRoot) ||
            borrowRoot.empty() || !parameterOwnedRoot(borrowRoot)) {
          return false;
        }
        auto inferReceiverBinding = [&]() -> std::optional<BindingInfo> {
          if (escapeReceiver->kind() == Expr::Kind::Name) {
            if (const BindingInfo *paramBinding =
                    findParamBinding(params, escapeReceiver->name())) {
              return *paramBinding;
            }
            auto localIt = locals.find(escapeReceiver->name());
            if (localIt != locals.end()) {
              return localIt->second;
            }
          }
          BindingInfo receiverBinding;
          if (inference_.inferBindingTypeFromInitializer(
                  *escapeReceiver, params, locals, receiverBinding)) {
            return receiverBinding;
          }
          std::string inferredTypeText;
          if (!inference_.inferQueryExprTypeText(
                  *escapeReceiver, params, locals, inferredTypeText)) {
            return std::nullopt;
          }
          std::string base;
          std::string argText;
          const std::string normalizedType =
              normalizeBindingTypeName(inferredTypeText);
          if (splitTemplateTypeName(normalizedType, base, argText)) {
            receiverBinding.typeName = normalizeBindingTypeName(base);
            receiverBinding.typeTemplateArg = argText;
          } else {
            receiverBinding.typeName = normalizedType;
            receiverBinding.typeTemplateArg.clear();
          }
          return receiverBinding;
        };
        const auto receiverBinding = inferReceiverBinding();
        if (!receiverBinding.has_value()) {
          return false;
        }
        std::string elemType;
        if (nameResolver_.extractExperimentalSoaVectorElementType(*receiverBinding, elemType) &&
            !elemType.empty()) {
          targetTypeOut = elemType;
          return true;
        }
        BindingInfo inferredBinding;
        if (!inference_.inferBindingTypeFromInitializer(
                candidate, params, locals, inferredBinding) ||
            normalizeBindingTypeName(inferredBinding.typeName) != "Reference" ||
            inferredBinding.typeTemplateArg.empty()) {
          return false;
        }
        targetTypeOut = inferredBinding.typeTemplateArg;
        return true;
      };
      auto resolveParameterOwnedReferenceCallTarget = [&](const Expr &callExpr,
                                                          std::string &targetTypeOut) -> bool {
        if (callExpr.kind() != Expr::Kind::Call) {
          return false;
        }
        std::string resolvedCallPath = !callExpr.resolvedCallPath().empty()
                                           ? callExpr.resolvedCallPath()
                                           : nameResolver_.resolveCalleePath(callExpr);
        if (!resolveConcreteCallPath(callExpr, resolvedCallPath)) {
          return false;
        }
        auto defIt = state_.defMap.find(resolvedCallPath);
        if (defIt == state_.defMap.end() || defIt->second == nullptr) {
          return false;
        }
        for (const auto &transform : defIt->second->transforms) {
          if (transform.name != "return" || transform.templateArgs.size() != 1) {
            continue;
          }
          std::string base;
          std::string arg;
          if (!splitTemplateTypeName(transform.templateArgs.front(), base, arg) || base != "Reference") {
            continue;
          }
          std::vector<std::string> args;
          if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
            return false;
          }
          for (const Expr &argExpr : callExpr.args()) {
            std::string root;
            if (resolveParameterOwnedStorageRoot(argExpr, root) && !root.empty()) {
              targetTypeOut = args.front();
              return true;
            }
          }
          return false;
        }
        return false;
      };
      auto resolveParameterOwnedFieldAccessTarget = [&](const Expr &candidate,
                                                        std::string &targetTypeOut) -> bool {
        if (candidate.kind() != Expr::Kind::Call || !candidate.isFieldAccess ||
            candidate.args().size() != 1) {
          return false;
        }
        std::string borrowRoot;
        if (!resolveParameterOwnedStorageRoot(candidate.args().front(), borrowRoot) ||
            borrowRoot.empty() || !parameterOwnedRoot(borrowRoot)) {
          return false;
        }
        BindingInfo fieldBinding;
        if (!nameResolver_.resolveStructFieldBinding(
                params, locals, candidate.args().front(), candidate.name(), fieldBinding)) {
          return false;
        }
        if (fieldBinding.typeName == "Reference" &&
            !fieldBinding.typeTemplateArg.empty()) {
          targetTypeOut = fieldBinding.typeTemplateArg;
          return true;
        }
        targetTypeOut = bindingTypeText(fieldBinding);
        return !targetTypeOut.empty();
      };

      if (returnExpr.kind() != Expr::Kind::Call || returnExpr.isMethodCall ||
          !isSimpleCallName(returnExpr, "borrow") || returnExpr.args().size() != 1) {
        if (resolveParameterOwnedFieldAccessTarget(returnExpr, targetOut)) {
          recognizedOut = true;
          return true;
        }
        if (resolveStandaloneSoaRefReturnTarget(returnExpr, targetOut)) {
          recognizedOut = true;
          return true;
        }
        if (resolveParameterOwnedReferenceCallTarget(returnExpr, targetOut)) {
          recognizedOut = true;
          return true;
        }
        ExprSubstitutions nestedSubstitutions;
        const Expr *returnedValueExpr = nullptr;
        if (returnExpr.kind() == Expr::Kind::Call &&
            appendCallSubstitutions(
                returnExpr, substitutions, nestedSubstitutions, returnedValueExpr) &&
            returnedValueExpr != nullptr) {
          return resolveParameterOwnedBorrowReturnTarget(*returnedValueExpr, nestedSubstitutions, targetOut,
                                                        recognizedOut);
        }
        return false;
      }
      recognizedOut = true;

      const Expr &storageExpr = returnExpr.args().front();
      BindingInfo storageBinding;
      bool resolvedStorage = false;
      if (!inference_.resolveUninitializedStorageBinding(
              params, locals, storageExpr, storageBinding, resolvedStorage) ||
          !resolvedStorage || storageBinding.typeName != "uninitialized" ||
          storageBinding.typeTemplateArg.empty()) {
        return false;
      }

      std::string borrowRoot;
      if (!resolveParameterOwnedStorageRoot(storageExpr, borrowRoot) || borrowRoot.empty()) {
        return false;
      }

      targetOut = storageBinding.typeTemplateArg;
      return true;
    };
    bool validatedExplicitReferenceReturn = false;
    if (expectedReferenceReturnTarget.has_value()) {
      const Expr &returnExpr = stmt.args().front();
      if (returnExpr.kind() != Expr::Kind::Name) {
        std::string borrowedTargetType;
        bool recognizedBorrowReturn = false;
        const ExprSubstitutions substitutions;
        if (!resolveParameterOwnedBorrowReturnTarget(returnExpr, substitutions, borrowedTargetType,
                                                    recognizedBorrowReturn)) {
          return failReturnDiagnostic("reference return requires direct parameter reference or parameter-rooted borrow");
        }
        if (normalizeReferenceTarget(borrowedTargetType) !=
            normalizeReferenceTarget(*expectedReferenceReturnTarget)) {
          return failReturnDiagnostic("reference return type mismatch");
        }
      } else {
        const BindingInfo *paramBinding = findParamBinding(params, returnExpr.name());
        if (paramBinding == nullptr || paramBinding->typeName != "Reference") {
          return failReturnDiagnostic("reference return requires direct parameter reference or parameter-rooted borrow");
        }
        if (normalizeReferenceTarget(paramBinding->typeTemplateArg) !=
            normalizeReferenceTarget(*expectedReferenceReturnTarget)) {
          return failReturnDiagnostic("reference return type mismatch");
        }
      }
      validatedExplicitReferenceReturn = true;
    }
    bool validatedPointerLikeReturn = false;
    auto currentDefIt = state_.defMap.find(state_.currentValidationState.context.definitionPath);
    if (currentDefIt != state_.defMap.end() && currentDefIt->second != nullptr) {
      std::optional<BindingInfo> explicitPointerLikeReturnBinding;
      auto explicitReturnTypeText = [&]() -> std::optional<std::string> {
        auto findReturnTypeText = [&](const Definition &def) -> std::optional<std::string> {
          for (const auto &transform : def.transforms) {
            if (transform.name == "return" && transform.templateArgs.size() == 1) {
              const std::string &typeText = transform.templateArgs.front();
              if (typeText != "auto") {
                return typeText;
              }
              return std::nullopt;
            }
          }
          return std::nullopt;
        };
        const std::string &path = currentDefIt->second->fullPath;
        const size_t suffix = path.find("__t");
        if (suffix != std::string::npos) {
          std::string basePath = path.substr(0, suffix);
          const size_t nextSlash = path.find('/', suffix);
          if (nextSlash != std::string::npos) {
            basePath += path.substr(nextSlash);
          }
          auto tryBase = [&](const std::string &candidate) -> std::optional<std::string> {
            auto baseIt = state_.defMap.find(candidate);
            if (baseIt != state_.defMap.end() && baseIt->second != nullptr) {
              if (auto typeText = findReturnTypeText(*baseIt->second)) {
                return typeText;
              }
            }
            return std::nullopt;
          };
          if (auto typeText = tryBase(basePath)) {
            return typeText;
          }
          if (!basePath.empty() && basePath.front() == '/') {
            if (auto typeText = tryBase(basePath.substr(1))) {
              return typeText;
            }
          } else {
            if (auto typeText = tryBase("/" + basePath)) {
              return typeText;
            }
          }
        }
        return findReturnTypeText(*currentDefIt->second);
      }();
      if (explicitReturnTypeText.has_value()) {
        std::string normalized = normalizeBindingTypeName(*explicitReturnTypeText);
        std::string base;
        std::string argText;
        if (splitTemplateTypeName(normalized, base, argText)) {
          normalized = normalizeBindingTypeName(base);
        }
        if (normalized == "Pointer" || normalized == "Reference") {
          if (!argText.empty()) {
            BindingInfo binding;
            binding.typeName = normalized;
            std::vector<std::string> args;
            if (splitTopLevelTemplateArgs(argText, args) && args.size() == 1) {
              binding.typeTemplateArg = args.front();
            } else {
              binding.typeTemplateArg = argText;
            }
            explicitPointerLikeReturnBinding = binding;
          }
        }
      }
      if (explicitPointerLikeReturnBinding.has_value()) {
        const BindingInfo &declaredReturnBinding = *explicitPointerLikeReturnBinding;
        if (declaredReturnBinding.typeName == "Reference" &&
            validatedExplicitReferenceReturn) {
          validatedPointerLikeReturn = true;
        } else {
        BindingInfo actualReturnBinding;
        std::string directBorrowTargetType;
        const bool directBorrowReturn =
            declaredReturnBinding.typeName == "Reference" &&
            resolveDirectBorrowReturnTargetType(stmt.args().front(), directBorrowTargetType);
        if (directBorrowReturn) {
          if (!inference_.errorTypesMatch(
                  directBorrowTargetType, declaredReturnBinding.typeTemplateArg, namespacePrefix)) {
            return failReturnDiagnostic("return type mismatch: expected " + declaredReturnBinding.typeName);
          }
        } else if (!inference_.inferBindingTypeFromInitializer(
                       stmt.args().front(), params, locals, actualReturnBinding) ||
                   actualReturnBinding.typeName != declaredReturnBinding.typeName ||
                   !inference_.errorTypesMatch(actualReturnBinding.typeTemplateArg,
                                               declaredReturnBinding.typeTemplateArg,
                                               namespacePrefix)) {
          return failReturnDiagnostic("return type mismatch: expected " + declaredReturnBinding.typeName);
        }
        validatedPointerLikeReturn = true;
        }
      }
    }
    if (!validatedPointerLikeReturn && returnKind != ReturnKind::Unknown) {
      ReturnKind exprKind = inference_.inferExprReturnKind(stmt.args().front(), params, locals);
      if (returnKind == ReturnKind::Array) {
        auto structIt =
            state_.returnStructs.find(state_.currentValidationState.context.definitionPath);
        if (structIt != state_.returnStructs.end()) {
          bool handledSumReturn = false;
          if (!exprs_.validateTargetTypedSumInitializer(structIt->second,
                                                        stmt.args().front(),
                                                        params,
                                                        locals,
                                                        namespacePrefix,
                                                        handledSumReturn)) {
            return false;
          }
          auto normalizeCollectionStructPath = [&](const std::string &typePath) -> std::string {
            const std::string keyValueCollectionMarker =
                keyValueCollectionMarkerPathLocal();
            std::string normalizedTypePath = normalizeBindingTypeName(typePath);
            if (!normalizedTypePath.empty() && normalizedTypePath.front() == '/') {
              normalizedTypePath.erase(normalizedTypePath.begin());
            }
            if (isSpecializedExperimentalKeyValueBackingPath(normalizedTypePath)) {
              return keyValueCollectionMarker;
            }
            std::string canonicalKeyValueBackingRoot = keyValueBackingTypePathLocal();
            if (!canonicalKeyValueBackingRoot.empty() &&
                canonicalKeyValueBackingRoot.front() == '/') {
              canonicalKeyValueBackingRoot.erase(canonicalKeyValueBackingRoot.begin());
            }
            if (normalizedTypePath.rfind(canonicalKeyValueBackingRoot + "__", 0) == 0 ||
                normalizedTypePath == canonicalKeyValueBackingRoot) {
              return keyValueCollectionMarker;
            }
            if (isLegacyExperimentalVectorCompatibilityTypePath(
                    normalizedTypePath) ||
                isLegacyExperimentalVectorCompatibilityTypePath(
                    "/" + normalizedTypePath)) {
              return collection_helpers::kRootedVector;
            }
            if (collection_helpers::isCollectionFamilyRoot(typePath, collection_helpers::CollectionFamily::Array) || typePath == "array") {
              return collection_helpers::kRootedArray;
            }
            if (collection_helpers::isCollectionFamilyRoot(typePath, collection_helpers::CollectionFamily::Vector) || typePath == "vector" ||
                trimLeadingSlash(typePath) ==
                    trimLeadingSlash(
                        canonicalVectorCompatibilityPrefixOrFallback())) {
              return collection_helpers::kRootedVector;
            }
            if (collection_helpers::isCollectionFamilyRoot(typePath, collection_helpers::CollectionFamily::Soa) || typePath == "soa") {
              return collection_helpers::kRootedSoa;
            }
            if (isKeyValueSurfaceTypeName(typePath) || typePath == keyValueCollectionMarker ||
                typePath == collectionTypePathLocal("map")) {
              return keyValueCollectionMarker;
            }
            if (collection_helpers::isCollectionFamilyRoot(typePath, collection_helpers::CollectionFamily::String) || typePath == "string") {
              return collection_helpers::kRootedString;
            }
              return "";
            };
          std::string actualStruct =
              handledSumReturn
                  ? structIt->second
                  : inference_.inferStructReturnPath(stmt.args().front(), params, locals);
          if (!handledSumReturn && actualStruct.empty()) {
            BindingInfo actualReturnBinding;
            if (inference_.inferBindingTypeFromInitializer(
                    stmt.args().front(), params, locals, actualReturnBinding)) {
              std::string actualTypeText = actualReturnBinding.typeName;
              if (!actualReturnBinding.typeTemplateArg.empty()) {
                actualTypeText += "<" + actualReturnBinding.typeTemplateArg + ">";
              }
              actualStruct = normalizeCollectionStructPath(actualTypeText);
              if (!actualReturnBinding.typeTemplateArg.empty()) {
                if (actualStruct.empty()) {
                  // A collection named with its element type (`vector<i32>`), as a `pick` expression's arms
                  // give it.
                  actualStruct = normalizeCollectionStructPath(actualReturnBinding.typeName);
                }
                if (actualStruct.empty()) {
                  actualStruct =
                      resolveStructTypePath(actualTypeText, namespacePrefix, state_.structNames);
                }
              } else if (!actualReturnBinding.typeName.empty()) {
                if (actualStruct.empty()) {
                  actualStruct = resolveStructTypePath(
                      actualReturnBinding.typeName, namespacePrefix, state_.structNames);
                }
                if (actualStruct.empty()) {
                  // A struct the definition reaches through an import (`String`), as the result of a waited
                  // task names it.
                  if (const auto importIt =
                          nameResolver_.importAliases().find(actualReturnBinding.typeName);
                      importIt != nameResolver_.importAliases().end() &&
                      state_.structNames.count(importIt->second) > 0) {
                    actualStruct = importIt->second;
                  }
                }
                if (actualStruct.empty()) {
                  if (const Definition *sumDef = nameResolver_.resolveSumDefinitionForTypeText(
                          actualReturnBinding.typeName, namespacePrefix)) {
                    actualStruct = sumDef->fullPath;
                  }
                }
                if (actualStruct.empty() && actualReturnBinding.typeName.front() == '/') {
                  actualStruct = actualReturnBinding.typeName;
                }
              }
            }
          }
          if (!handledSumReturn && actualStruct.empty()) {
            std::string inferredTypeText;
            if (inference_.inferQueryExprTypeText(
                    stmt.args().front(), params, locals, inferredTypeText) &&
                !inferredTypeText.empty()) {
              actualStruct =
                  resolveStructTypePath(inferredTypeText, namespacePrefix, state_.structNames);
              if (actualStruct.empty()) {
                if (const Definition *sumDef = nameResolver_.resolveSumDefinitionForTypeText(
                        inferredTypeText, namespacePrefix)) {
                  actualStruct = sumDef->fullPath;
                }
              }
            }
          }
            const std::string normalizedExpectedStruct = normalizeCollectionStructPath(structIt->second);
            const std::string normalizedActualStruct = normalizeCollectionStructPath(actualStruct);
            const std::string resolvedExpectedStruct =
                resolveStructTypePath(structIt->second, namespacePrefix, state_.structNames);
            const std::string resolvedActualStruct =
                resolveStructTypePath(actualStruct, namespacePrefix, state_.structNames);
            if (!handledSumReturn &&
                (actualStruct.empty() ||
                 ((actualStruct != structIt->second &&
                   (resolvedExpectedStruct.empty() || resolvedExpectedStruct != resolvedActualStruct)) &&
                  (normalizedExpectedStruct.empty() || normalizedExpectedStruct != normalizedActualStruct)))) {
              std::string expectedType = structIt->second;
              if (collection_helpers::isCollectionFamilyRoot(expectedType, collection_helpers::CollectionFamily::Array) || collection_helpers::isCollectionFamilyRoot(expectedType, collection_helpers::CollectionFamily::Vector) ||
                  expectedType == keyValueCollectionMarkerPathLocal() ||
                  collection_helpers::isCollectionFamilyRoot(expectedType, collection_helpers::CollectionFamily::String)) {
              expectedType.erase(0, 1);
            }
            return failReturnDiagnostic(returnTypeMismatchDiagnostic(structIt->second, actualStruct, expectedType));
          }
        } else if (exprKind != ReturnKind::Array &&
                   !isInferredCollectionReturnValue(
                       inference_, stmt.args().front(), params, locals)) {
          return failReturnDiagnostic("return type mismatch: expected array");
        }
      } else if (exprKind != ReturnKind::Unknown && exprKind != returnKind) {
        return failReturnDiagnostic("return type mismatch: expected " + typeNameForReturnKind(returnKind));
      }
    }
  }
  if (sawReturn) {
    *sawReturn = true;
  }
  return true;
}

} // namespace primec::semantics
