#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/TypeCheckerInference.h"
#include "definitions/SemanticsPrivateFieldAccess.h"

#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace primec::semantics {
namespace {

// The fixed-width scalars a field holds exactly as declared: a value of another of them needs `convert<T>(...)`.
bool isFixedScalarKind(ReturnKind kind) {
  switch (kind) {
  case ReturnKind::Int:
  case ReturnKind::Int64:
  case ReturnKind::UInt64:
  case ReturnKind::UInt8:
  case ReturnKind::Int8:
  case ReturnKind::Int16:
  case ReturnKind::UInt16:
  case ReturnKind::UInt32:
  case ReturnKind::Float32:
  case ReturnKind::Float64:
  case ReturnKind::Bool:
    return true;
  default:
    return false;
  }
}

// The diagnostic for a field value of another fixed-width scalar type, or empty when the value's type fits. A plain
// literal was already retyped to the field's type where its value fits.
std::string fieldScalarMismatch(const std::string &structPath,
                                const std::string &fieldName,
                                ReturnKind expectedKind,
                                ReturnKind actualKind) {
  if (expectedKind == actualKind || !isFixedScalarKind(expectedKind) ||
      !isFixedScalarKind(actualKind)) {
    return {};
  }
  const std::string expected = typeNameForReturnKind(expectedKind);
  return "field initializer type mismatch for " + structPath + " field " + fieldName +
         ": expected " + expected + " got " + typeNameForReturnKind(actualKind) +
         "; write convert<" + expected + ">(...)";
}

bool isConstructorBlockArgument(const Expr &expr) {
  return expr.kind() == Expr::Kind::Call && expr.name() == "block" && expr.hasBodyArguments &&
         expr.args().empty() && expr.templateArgs().empty() && !hasNamedArguments(expr.argNames());
}

bool normalizeConstructorBlockArgument(
    const Expr &expr,
    std::vector<Expr> &normalizedArgs,
    std::vector<std::optional<std::string>> &normalizedArgNames,
    const std::vector<Expr> *&constructorArgs,
    const std::vector<std::optional<std::string>> *&constructorArgNames) {
  if (expr.args().size() != 1 || expr.argNames().size() != 1 ||
      expr.argNames().front().has_value()) {
    return false;
  }
  const Expr &blockArg = expr.args().front();
  if (!isConstructorBlockArgument(blockArg)) {
    return false;
  }
  for (const Expr &bodyArg : blockArg.bodyArguments()) {
    if (bodyArg.isBinding) {
      return false;
    }
  }
  normalizedArgs = blockArg.bodyArguments();
  normalizedArgNames.assign(normalizedArgs.size(), std::nullopt);
  constructorArgs = &normalizedArgs;
  constructorArgNames = &normalizedArgNames;
  return true;
}

// Names the fields a brace constructor leaves unbound: no named argument, not
// reached by the positional arguments, and no default value.
std::string
describeMissingStructFields(const std::function<std::string(const BindingInfo &)> &typeText,
                            const std::vector<ParameterInfo> &fieldParams,
                            const std::vector<std::optional<std::string>> &argNames,
                            const std::string &structPath) {
  std::vector<bool> bound(fieldParams.size(), false);
  size_t positionalCount = 0;
  for (const auto &argName : argNames) {
    if (!argName.has_value()) {
      ++positionalCount;
      continue;
    }
    for (size_t i = 0; i < fieldParams.size(); ++i) {
      if (fieldParams[i].name == *argName) {
        bound[i] = true;
      }
    }
  }
  std::string names;
  std::string example;
  for (size_t i = 0; i < fieldParams.size(); ++i) {
    if (bound[i]) {
      continue;
    }
    if (positionalCount > 0) {
      --positionalCount;
      continue;
    }
    if (fieldParams[i].defaultExpr != nullptr) {
      continue;
    }
    if (!names.empty()) {
      names += ", ";
    } else {
      const std::string text = typeText(fieldParams[i].binding);
      example = "[" + text + "] " + fieldParams[i].name + "{" + text + "{}}";
    }
    names += fieldParams[i].name;
  }
  if (names.empty()) {
    return "";
  }
  return "argument count mismatch for " + structPath + ": missing required field(s): " + names +
         "; pass a value for each, or give the field a default, e.g. " + example;
}

} // namespace

bool TypeCheckerExprs::validateExprResolvedStructConstructorCall(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const std::string &resolved,
    const ExprResolvedStructConstructorContext &context,
    bool &handledOut) {
  handledOut = false;
  if (!context.isResolvedStructConstructorCall ||
      context.resolvedDefinition == nullptr ||
      context.argumentValidationContext == nullptr ||
      context.diagnosticResolved == nullptr ||
      context.zeroArgDiagnostic == nullptr) {
    return true;
  }
  auto failStructConstructorDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };

  if (!context.zeroArgDiagnostic->empty()) {
    return failStructConstructorDiagnostic(*context.zeroArgDiagnostic);
  }
  if (!expr.isBraceConstructor && hasNamedArguments(expr.argNames())) {
    return failStructConstructorDiagnostic("struct construction requires braces: " +
                                           *context.diagnosticResolved);
  }

  // A typed RawPointer<T> names a VM value (`rawFrom`); a bare address would let C memory be read as VM slots.
  const Definition &constructed = *context.resolvedDefinition;
  // `RawPointer<T>{}` is the null pointer (its empty braces are a body block argument); a literal 0 is too.
  const bool nullAddress =
      expr.args().empty() ||
      (expr.args().size() == 1 &&
       ((expr.args().front().kind() == Expr::Kind::Literal &&
         expr.args().front().literalValue() == 0) ||
        (expr.args().front().kind() == Expr::Kind::Call && expr.args().front().name() == "block" &&
         expr.args().front().args().empty())));
  if (constructed.instanceOfTemplate == "/std/ffi/RawPointer" && !nullAddress &&
      !constructed.instanceTemplateArgs.empty() &&
      constructed.instanceTemplateArgs.front() != "c_void" &&
      state_.currentValidationState.context.definitionPath.rfind("/std/ffi/", 0) != 0) {
    return failStructConstructorDiagnostic("RawPointer<" +
                                           constructed.instanceTemplateArgs.front() +
                                           "> cannot be built from an address: make it with "
                                           "rawFrom, use RawPointer<c_void> for an address C "
                                           "owns and read it with readC");
  }

  std::vector<ParameterInfo> fieldParams;
  std::vector<const Expr *> fieldStatements;
  fieldParams.reserve(context.resolvedDefinition->statements.size());
  auto isStaticField = [](const Expr &stmt) -> bool {
    for (const auto &transform : stmt.transforms()) {
      if (transform.name == "static") {
        return true;
      }
    }
    return false;
  };

  bool hasMissingDefaults = false;
  for (const auto &stmt : context.resolvedDefinition->statements) {
    if (!stmt.isBinding) {
      return failStructConstructorDiagnostic(
          "struct definitions may only contain field bindings: " + resolved);
    }
    if (isCompileTimeTypeBinding(stmt)) {
      continue;
    }
    if (isStaticField(stmt)) {
      continue;
    }
    ParameterInfo field;
    field.name = stmt.name();
    if (!inference_.resolveStructFieldBinding(*context.resolvedDefinition, stmt, field.binding)) {
      return false;
    }
    if (stmt.args().size() == 1) {
      field.defaultExpr = &stmt.args().front();
    } else {
      hasMissingDefaults = true;
    }
    fieldParams.push_back(field);
    fieldStatements.push_back(&stmt);
  }

  // An `array<T>` field owns a heap buffer the constructed struct copies the array into.
  for (const ParameterInfo &fieldParam : fieldParams) {
    if (fieldParam.binding.typeName == "array" &&
        !effectChecker_.requireEffect("heap_alloc", effectCallerContext())) {
      return failStructConstructorDiagnostic("constructing " + resolved +
                                             " copies its array field " + fieldParam.name +
                                             " into a heap buffer and requires heap_alloc effect");
    }
  }

  if (hasMissingDefaults && expr.args().empty() && !hasNamedArguments(expr.argNames())) {
    if (inference_.hasStructZeroArgConstructor(resolved)) {
      handledOut = true;
      return true;
    }
  }

  std::vector<Expr> normalizedBraceArgs;
  std::vector<std::optional<std::string>> normalizedBraceArgNames;
  const std::vector<Expr> *constructorArgs = &expr.args();
  const std::vector<std::optional<std::string>> *constructorArgNames = &expr.argNames();
  (void)normalizeConstructorBlockArgument(expr,
                                          normalizedBraceArgs,
                                          normalizedBraceArgNames,
                                          constructorArgs,
                                          constructorArgNames);

  if (hasMissingDefaults && constructorArgs->empty() &&
      !hasNamedArguments(*constructorArgNames)) {
    if (inference_.hasStructZeroArgConstructor(resolved)) {
      handledOut = true;
      return true;
    }
  }

  auto argumentCountDiagnostic = [&]() -> std::string {
    std::string missing = describeMissingStructFields(
        [](const BindingInfo &binding) { return expectedBindingTypeText(binding); },
        fieldParams,
        *constructorArgNames,
        *context.diagnosticResolved);
    return missing.empty() ? "argument count mismatch for " + *context.diagnosticResolved : missing;
  };

  if (!validateNamedArgumentsAgainstParams(
          fieldParams, *constructorArgNames, diagnostics_.error())) {
    if (diagnostics_.error().find("argument count mismatch") != std::string::npos) {
      return failStructConstructorDiagnostic(argumentCountDiagnostic());
    }
    diagnostics_.captureExprContext(expr);
    return diagnostics_.publishCurrentStructuredDiagnosticNow();
  }

  std::vector<const Expr *> orderedArgs;
  std::string orderError;
  if (!buildOrderedArguments(fieldParams, *constructorArgs, *constructorArgNames, orderedArgs,
                             orderError)) {
    if (orderError.find("argument count mismatch") != std::string::npos) {
      return failStructConstructorDiagnostic(argumentCountDiagnostic());
    } else {
      return failStructConstructorDiagnostic(orderError);
    }
  }

  std::unordered_set<const Expr *> explicitArgs;
  explicitArgs.reserve(constructorArgs->size());
  for (const auto &arg : *constructorArgs) {
    explicitArgs.insert(&arg);
  }

  for (const auto *arg : orderedArgs) {
    if (!arg) {
      continue;
    }
    if (explicitArgs.count(arg) == 0) {
      if (!effectChecker_.validateExprTreeFunctionBoxEffects(*arg, expr, effectCallerContext())) {
        return false;
      }
      continue;
    }
    if (!validateExpr(params, locals, *arg)) {
      return false;
    }
  }

  for (size_t argIndex = 0;
       argIndex < orderedArgs.size() && argIndex < fieldParams.size();
       ++argIndex) {
    const Expr *arg = orderedArgs[argIndex];
    if (arg == nullptr || explicitArgs.count(arg) == 0) {
      continue;
    }
    const ParameterInfo &fieldParam = fieldParams[argIndex];
    if (isPrivateFieldBinding(*fieldStatements[argIndex])) {
      const std::string &accessPath = state_.currentValidationState.context.definitionPath;
      if (!isPrivateFieldAccessible(resolved,
                                    accessPath.empty() ? expr.namespacePrefix() : accessPath)) {
        return failStructConstructorDiagnostic(privateFieldDiagnostic(resolved, fieldParam.name));
      }
    }
    if (fieldParam.binding.typeTemplateArg.empty()) {
      const ReturnKind expectedKind =
          returnKindForTypeName(normalizeBindingTypeName(fieldParam.binding.typeName));
      if (isFixedScalarKind(expectedKind)) {
        const std::string mismatch =
            fieldScalarMismatch(*context.diagnosticResolved,
                                fieldParam.name,
                                expectedKind,
                                inference_.inferExprReturnKind(*arg, params, locals));
        if (!mismatch.empty()) {
          return diagnostics_.failExprDiagnostic(*arg, mismatch);
        }
      }
    }
    const std::string expectedTypeText = expectedBindingTypeText(fieldParam.binding);
    if (!validateArgumentTypeAgainstParam(*arg,
                                          fieldParam,
                                          fieldParam.binding.typeName,
                                          expectedTypeText,
                                          *context.argumentValidationContext)) {
      return false;
    }
  }

  handledOut = true;
  return true;
}

} // namespace primec::semantics
