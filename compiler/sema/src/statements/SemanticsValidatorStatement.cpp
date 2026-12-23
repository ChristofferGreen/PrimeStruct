#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "typecheck/TypeCheckerExprs.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "statements/SemanticsValidatorStatementLoopCountStep.h"
#include "primec/support/CollectionHelperNames.h"

#include <cctype>
#include <functional>
#include <optional>
#include <string_view>

namespace primec::semantics {

namespace {

bool isMatrixQuaternionTypePathForDiagnostic(const std::string &typePath) {
  return typePath == "/std/math/Mat2" || typePath == "/std/math/Mat3" ||
         typePath == "/std/math/Mat4" || typePath == "/std/math/Quat";
}

bool isVectorTypePathForDiagnostic(const std::string &typePath) {
  return typePath == "/std/math/Vec2" || typePath == "/std/math/Vec3" ||
         typePath == "/std/math/Vec4";
}

bool isMatrixQuaternionConversionTypePath(const std::string &typePath) {
  return isMatrixQuaternionTypePathForDiagnostic(typePath) ||
         isVectorTypePathForDiagnostic(typePath);
}

bool isImplicitMatrixQuaternionConversion(const std::string &expectedTypePath,
                                          const std::string &actualTypePath) {
  return !expectedTypePath.empty() && !actualTypePath.empty() &&
         expectedTypePath != actualTypePath &&
         isMatrixQuaternionConversionTypePath(expectedTypePath) &&
         isMatrixQuaternionConversionTypePath(actualTypePath) &&
         (isMatrixQuaternionTypePathForDiagnostic(expectedTypePath) ||
          isMatrixQuaternionTypePathForDiagnostic(actualTypePath));
}

std::string implicitMatrixQuaternionConversionDiagnostic(const std::string &expectedTypePath,
                                                         const std::string &actualTypePath) {
  return "implicit matrix/quaternion family conversion requires explicit helper: expected " +
         expectedTypePath + " got " + actualTypePath;
}

std::string initValueTypeMismatchDiagnostic(const std::string &expectedTypePath,
                                            const std::string &actualTypePath) {
  if (isImplicitMatrixQuaternionConversion(expectedTypePath, actualTypePath)) {
    return "init value type mismatch: " +
           implicitMatrixQuaternionConversionDiagnostic(expectedTypePath, actualTypePath);
  }
  return "init value type mismatch";
}

std::string mapCollectionAliasTokenForStatementValidation() {
  const auto *metadata = keyValueConstructorSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return {};
  }
  for (std::string_view alias : metadata->importAliasSpellings) {
    if (!alias.empty() && alias.find('/') == std::string_view::npos) {
      return std::string(alias);
    }
  }
  return {};
}

} // namespace

TypeCheckerStatements::TypeCheckerStatements(SemanticValidatorState &state,
                                             SemanticDiagnostics &diagnostics,
                                             NameResolver &nameResolver,
                                             TypeCheckerInference &inference,
                                             TypeCheckerExprs &exprs,
                                             EffectChecker &effectChecker,
                                             BorrowChecker &borrowChecker)
    : state_(state), diagnostics_(diagnostics), nameResolver_(nameResolver), inference_(inference),
      exprs_(exprs), effectChecker_(effectChecker), borrowChecker_(borrowChecker) {
}

bool TypeCheckerStatements::validateStatement(const std::vector<ParameterInfo> &params,
                                              std::unordered_map<std::string, BindingInfo> &locals,
                                              const Expr &stmt,
                                              ReturnKind returnKind,
                                              bool allowReturn,
                                              bool allowBindings,
                                              bool *sawReturn,
                                              const std::string &namespacePrefix,
                                              const std::vector<Expr> *enclosingStatements,
                                              size_t statementIndex,
                                              bool allowCompileTimeTypeBindings) {
  SemanticDiagnostics::ExprContextScope statementScope(diagnostics_, stmt);
  state_.observeLocalMapSize(locals.size());
  auto failStatementDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(stmt, std::move(message));
  };
  bool handledBindingStatement = false;
  if (!validateBindingStatement(params,
                                locals,
                                stmt,
                                allowBindings,
                                namespacePrefix,
                                allowCompileTimeTypeBindings,
                                handledBindingStatement)) {
    if (diagnostics_.error().empty()) {
      return failStatementDiagnostic("validateBindingStatement failed");
    }
    return false;
  }
  if (handledBindingStatement) {
    borrowChecker_.markContainerViewBinding(
        params, locals, stmt, state_.currentValidationState.context.definitionPath);
    state_.observeLocalMapSize(locals.size());
    return true;
  }
  std::optional<EffectScope> effectScope;
  if (stmt.kind() == Expr::Kind::Call && !stmt.isBinding && !stmt.transforms().empty() &&
      !nameResolver_.isBuiltinBlockCall(stmt)) {
    std::unordered_set<std::string> executionEffects;
    if (!effectChecker_.resolveExecutionEffects(
            stmt, state_.currentValidationState.context.activeEffects, executionEffects)) {
      return false;
    }
    effectScope.emplace(state_.currentValidationState.context.activeEffects,
                        std::move(executionEffects));
  }
  if (stmt.kind() == Expr::Kind::Call && !stmt.isBinding && !stmt.isMethodCall &&
      (isSimpleCallName(stmt, "init") || isSimpleCallName(stmt, "drop"))) {
    const std::string name = stmt.name();
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs().empty()) {
      return failStatementDiagnostic(name + " does not accept template arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic(name + " does not accept block arguments");
    }
    const size_t expectedArgs = (name == "init") ? 2 : 1;
    if (stmt.args().size() != expectedArgs) {
      return failStatementDiagnostic(name + " requires exactly " + std::to_string(expectedArgs) +
                                     " argument" + (expectedArgs == 1 ? "" : "s"));
    }
    const Expr &storageArg = stmt.args().front();
    if (!exprs_.validateExpr(params, locals, storageArg)) {
      return false;
    }
    BindingInfo storageBinding;
    bool resolved = false;
    if (!inference_.resolveUninitializedStorageBinding(
            params, locals, storageArg, storageBinding, resolved)) {
      return false;
    }
    if (!resolved || storageBinding.typeName != "uninitialized" ||
        storageBinding.typeTemplateArg.empty()) {
      return failStatementDiagnostic(name + " requires uninitialized<T> storage");
    }
    if (name == "init") {
      if (!exprs_.validateExpr(params, locals, stmt.args()[1])) {
        return false;
      }
      ReturnKind valueKind = inference_.inferExprReturnKind(stmt.args()[1], params, locals);
      if (valueKind == ReturnKind::Void) {
        return failStatementDiagnostic("init requires a value");
      }
      auto trimType = [](const std::string &text) -> std::string {
        size_t start = 0;
        while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0) {
          ++start;
        }
        size_t end = text.size();
        while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
          --end;
        }
        return text.substr(start, end - start);
      };
      const std::string keyValueCollectionAlias = mapCollectionAliasTokenForStatementValidation();
      auto isBuiltinTemplateBase = [&](const std::string &base) -> bool {
        return base == "array" || base == "vector" ||
               (!keyValueCollectionAlias.empty() && base == keyValueCollectionAlias) ||
               base == "Result" || base == "Pointer" || base == "Reference" || base == "Buffer" ||
               base == "uninitialized";
      };
      std::function<bool(const std::string &, const std::string &)> typesMatch;
      typesMatch = [&](const std::string &expected, const std::string &actual) -> bool {
        std::string expectedTrim = trimType(expected);
        std::string actualTrim = trimType(actual);
        auto extractKeyValueArgsFromAnyType = [&](const std::string &typeText,
                                                  std::string &keyTypeOut,
                                                  std::string &valueTypeOut) -> bool {
          keyTypeOut.clear();
          valueTypeOut.clear();
          const std::string normalizedType = normalizeBindingTypeName(typeText);
          if (extractKeyValueCollectionTypesFromTypeText(
                  normalizedType, keyTypeOut, valueTypeOut)) {
            return true;
          }
          std::string structPath =
              resolveStructTypePath(normalizedType, namespacePrefix, state_.structNames);
          if (structPath.empty() && isSpecializedExperimentalKeyValueBackingPath(normalizedType)) {
            structPath = normalizedType;
            if (!structPath.empty() && structPath.front() != '/') {
              structPath.insert(structPath.begin(), '/');
            }
          }
          return !structPath.empty() &&
                 nameResolver_.extractExperimentalKeyValueFieldTypesFromStructPath(
                     structPath, keyTypeOut, valueTypeOut);
        };
        std::string expectedKeyValueKeyType;
        std::string expectedKeyValueValueType;
        std::string actualKeyValueKeyType;
        std::string actualKeyValueValueType;
        if (extractKeyValueArgsFromAnyType(
                expectedTrim, expectedKeyValueKeyType, expectedKeyValueValueType) &&
            extractKeyValueArgsFromAnyType(
                actualTrim, actualKeyValueKeyType, actualKeyValueValueType)) {
          return typesMatch(expectedKeyValueKeyType, actualKeyValueKeyType) &&
                 typesMatch(expectedKeyValueValueType, actualKeyValueValueType);
        }
        std::string expectedBase;
        std::string expectedArg;
        std::string actualBase;
        std::string actualArg;
        const bool expectedHasTemplate =
            splitTemplateTypeName(expectedTrim, expectedBase, expectedArg);
        const bool actualHasTemplate = splitTemplateTypeName(actualTrim, actualBase, actualArg);
        if (expectedHasTemplate != actualHasTemplate) {
          return false;
        }
        auto normalizeBase = [&](std::string base) -> std::string {
          base = trimType(base);
          if (!base.empty() && base[0] == '/') {
            base.erase(0, 1);
          }
          return base;
        };
        if (expectedHasTemplate) {
          std::string expectedNorm = normalizeBase(expectedBase);
          std::string actualNorm = normalizeBase(actualBase);
          if (isBuiltinTemplateBase(expectedNorm) || isBuiltinTemplateBase(actualNorm)) {
            if (expectedNorm != actualNorm) {
              return false;
            }
          } else if (!inference_.errorTypesMatch(expectedBase, actualBase, namespacePrefix)) {
            return false;
          }
          std::vector<std::string> expectedArgs;
          std::vector<std::string> actualArgs;
          if (!splitTopLevelTemplateArgs(expectedArg, expectedArgs) ||
              !splitTopLevelTemplateArgs(actualArg, actualArgs)) {
            return false;
          }
          if (expectedArgs.size() != actualArgs.size()) {
            return false;
          }
          if (expectedNorm == "Result") {
            if (expectedArgs.empty()) {
              return true;
            }
            if (expectedArgs.size() == 1) {
              return trimType(expectedArgs.front()) == "_" || trimType(actualArgs.front()) == "_" ||
                     typesMatch(expectedArgs.front(), actualArgs.front());
            }
            return typesMatch(expectedArgs[0], actualArgs[0]) &&
                   (trimType(expectedArgs[1]) == "_" || trimType(actualArgs[1]) == "_" ||
                    typesMatch(expectedArgs[1], actualArgs[1]));
          }
          for (size_t i = 0; i < expectedArgs.size(); ++i) {
            if (!typesMatch(expectedArgs[i], actualArgs[i])) {
              return false;
            }
          }
          return true;
        }
        const std::string expectedStruct =
            resolveStructTypePath(expectedTrim, namespacePrefix, state_.structNames);
        const std::string actualStruct =
            resolveStructTypePath(actualTrim, namespacePrefix, state_.structNames);
        if (!expectedStruct.empty() && expectedStruct == actualStruct) {
          return true;
        }
        return inference_.errorTypesMatch(expectedTrim, actualTrim, namespacePrefix);
      };
      auto inferValueTypeString = [&](const Expr &value, std::string &typeOut) -> bool {
        BindingInfo inferred;
        if (inference_.inferBindingTypeFromInitializer(value, params, locals, inferred)) {
          if (!inferred.typeTemplateArg.empty()) {
            typeOut = inferred.typeName + "<" + inferred.typeTemplateArg + ">";
            return true;
          }
          if (!inferred.typeName.empty() && inferred.typeName != "array") {
            typeOut = inferred.typeName;
            return true;
          }
        }
        std::string inferredTypeText;
        if (inference_.inferQueryExprTypeText(value, params, locals, inferredTypeText) &&
            !inferredTypeText.empty()) {
          typeOut = normalizeBindingTypeName(inferredTypeText);
          return true;
        }
        std::string structPath = inference_.inferStructReturnPath(value, params, locals);
        if (!structPath.empty()) {
          typeOut = structPath;
          return true;
        }
        return false;
      };
      const std::string expectedType = storageBinding.typeTemplateArg;
      std::string actualType;
      if (inferValueTypeString(stmt.args()[1], actualType)) {
        if (!typesMatch(expectedType, actualType)) {
          const std::string expectedStruct =
              resolveStructTypePath(expectedType, namespacePrefix, state_.structNames);
          const std::string actualStruct =
              resolveStructTypePath(actualType, namespacePrefix, state_.structNames);
          return failStatementDiagnostic(
              initValueTypeMismatchDiagnostic(expectedStruct, actualStruct));
        }
        return true;
      }
      ReturnKind expectedKind = returnKindForTypeName(expectedType);
      if (expectedKind == ReturnKind::Array) {
        if (valueKind != ReturnKind::Unknown && valueKind != ReturnKind::Array) {
          return failStatementDiagnostic("init value type mismatch");
        }
      } else if (expectedKind != ReturnKind::Unknown) {
        if (valueKind != ReturnKind::Unknown && valueKind != expectedKind) {
          return failStatementDiagnostic("init value type mismatch");
        }
      } else {
        std::string expectedStruct =
            resolveStructTypePath(expectedType, namespacePrefix, state_.structNames);
        if (!expectedStruct.empty()) {
          if (valueKind != ReturnKind::Unknown && valueKind != ReturnKind::Array) {
            return failStatementDiagnostic("init value type mismatch");
          }
          if (valueKind == ReturnKind::Array) {
            std::string actualStruct =
                inference_.inferStructReturnPath(stmt.args()[1], params, locals);
            if (!actualStruct.empty() && actualStruct != expectedStruct) {
              return failStatementDiagnostic(
                  initValueTypeMismatchDiagnostic(expectedStruct, actualStruct));
            }
          }
        }
      }
    }
    return true;
  }
  if (stmt.kind() == Expr::Kind::Call && !stmt.isBinding && !stmt.isMethodCall &&
      (isSimpleCallName(stmt, "take") || isSimpleCallName(stmt, "borrow"))) {
    const std::string name = stmt.name();
    auto isUninitializedStorage = [&](const Expr &arg) -> bool {
      if (arg.kind() != Expr::Kind::Name) {
        return false;
      }
      const BindingInfo *binding = findBinding(params, locals, arg.name());
      return binding && binding->typeName == "uninitialized" && !binding->typeTemplateArg.empty();
    };
    const bool treatAsUninitializedHelper =
        (name != "take") || (!stmt.args().empty() && isUninitializedStorage(stmt.args().front()));
    if (treatAsUninitializedHelper) {
      if (hasNamedArguments(stmt.argNames())) {
        return failStatementDiagnostic("named arguments not supported for builtin calls");
      }
      if (!stmt.templateArgs().empty()) {
        return failStatementDiagnostic(name + " does not accept template arguments");
      }
      if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
        return failStatementDiagnostic(name + " does not accept block arguments");
      }
      if (stmt.args().size() != 1) {
        return failStatementDiagnostic(name + " requires exactly 1 argument");
      }
      if (!exprs_.validateExpr(params, locals, stmt.args().front())) {
        return false;
      }
      if (!isUninitializedStorage(stmt.args().front())) {
        return failStatementDiagnostic(name + " requires uninitialized<T> storage");
      }
      return true;
    }
  }
  if (stmt.kind() != Expr::Kind::Call) {
    if (!allowBindings) {
      return failStatementDiagnostic("execution body arguments must be calls");
    }
    return exprs_.validateExpr(params, locals, stmt);
  }
  if (isReturnCall(stmt)) {
    return validateReturnStatement(
        params, locals, stmt, returnKind, allowReturn, sawReturn, namespacePrefix);
  }
  bool handledControlFlowStatement = false;
  if (!validateControlFlowStatement(params,
                                    locals,
                                    stmt,
                                    returnKind,
                                    allowReturn,
                                    allowBindings,
                                    sawReturn,
                                    namespacePrefix,
                                    enclosingStatements,
                                    statementIndex,
                                    handledControlFlowStatement)) {
    return false;
  }
  if (handledControlFlowStatement) {
    return true;
  }
  if (nameResolver_.isBuiltinBlockCall(stmt) && !stmt.hasBodyArguments) {
    return failStatementDiagnostic("block requires block arguments");
  }
  if (nameResolver_.isBuiltinBlockCall(stmt) && stmt.hasBodyArguments) {
    if (hasNamedArguments(stmt.argNames()) || !stmt.args().empty() ||
        !stmt.templateArgs().empty()) {
      return failStatementDiagnostic("block does not accept arguments");
    }
    std::optional<OnErrorHandler> blockOnError;
    if (!inference_.parseOnErrorTransform(
            stmt.transforms(), stmt.namespacePrefix(), "block", blockOnError)) {
      return false;
    }
    if (blockOnError.has_value()) {
      OnErrorScope onErrorArgsScope(state_, std::nullopt);
      for (const auto &arg : blockOnError->boundArgs) {
        if (!exprs_.validateExpr(params, locals, arg)) {
          return false;
        }
      }
    }
    LocalBindingScope blockLocalScope(state_, locals);
    // A block inherits the handler in force; its own `on_error` overrides it for the block and what is nested in it.
    OnErrorScope onErrorScope(state_,
                              blockOnError.has_value()
                                  ? std::move(blockOnError)
                                  : state_.currentValidationState.context.onError);
    BorrowEndScope borrowScope(state_.currentValidationState.borrowState,
                               state_.currentValidationState.borrowState.endedReferenceBorrows);
    for (size_t bodyIndex = 0; bodyIndex < stmt.bodyArguments().size(); ++bodyIndex) {
      const Expr &bodyExpr = stmt.bodyArguments()[bodyIndex];
      BorrowContinuationScope continuationScope(state_.currentValidationState.borrowState,
                                                &bodyExpr);
      continuationScope.push(&stmt.bodyArguments(), bodyIndex + 1);
      if (!validateStatement(params,
                             locals,
                             bodyExpr,
                             returnKind,
                             allowReturn,
                             allowBindings,
                             sawReturn,
                             namespacePrefix,
                             &stmt.bodyArguments(),
                             bodyIndex)) {
        return false;
      }
      borrowChecker_.expireReferenceBorrowsForRanges(
          params,
          locals,
          state_.currentValidationState.borrowState.tailLivenessRanges,
          state_.currentValidationState.borrowState);
    }
    auto isSoaOwnerBinding = [&](const BindingInfo &binding) -> bool {
      if (binding.typeName == "soa") {
        return true;
      }
      std::string elemType;
      return nameResolver_.extractExperimentalSoaVectorElementType(binding, elemType);
    };
    for (const auto &name : blockLocalScope.insertedNames) {
      auto entryIt = locals.find(name);
      if (entryIt == locals.end()) {
        continue;
      }
      const BindingInfo &binding = entryIt->second;
      if (!isSoaOwnerBinding(binding)) {
        continue;
      }
      if (borrowChecker_.hasActiveBorrowForRoot(params, locals, name, "", borrowReadContext())) {
        return failStatementDiagnostic("borrowed binding: " + name + " (root: " + name +
                                       ", sink: " + name + ")");
      }
    }
    return true;
  }
  PrintBuiltin printBuiltin;
  if (getPrintBuiltin(stmt, printBuiltin)) {
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic(printBuiltin.name + " does not accept block arguments");
    }
    if (stmt.args().size() != 1) {
      return failStatementDiagnostic(printBuiltin.name + " requires exactly one argument");
    }
    const std::string effectName = (printBuiltin.target == PrintTarget::Err) ? "io_err" : "io_out";
    if (!effectChecker_.requireEffect(effectName, effectCallerContext())) {
      return failStatementDiagnostic(printBuiltin.name + " requires " + effectName + " effect");
    }
    {
      EntryArgStringScope entryArgScope(state_, true);
      if (!exprs_.validateExpr(params, locals, stmt.args().front())) {
        return false;
      }
    }
    if (!isPrintableStatementExpr(stmt.args().front(), params, locals)) {
      return failStatementDiagnostic(
          printBuiltin.name + " requires an integer/bool or string literal/binding argument");
    }
    return true;
  }
  bool handledPathSpaceComputeBuiltin = false;
  if (!validatePathSpaceComputeBuiltinStatement(
          params, locals, stmt, handledPathSpaceComputeBuiltin)) {
    return false;
  }
  if (handledPathSpaceComputeBuiltin) {
    return true;
  }
  bool handledBodyArgumentStatement = false;
  if (!validateStatementBodyArguments(params,
                                      locals,
                                      stmt,
                                      returnKind,
                                      namespacePrefix,
                                      enclosingStatements,
                                      statementIndex,
                                      handledBodyArgumentStatement)) {
    return false;
  }
  if (handledBodyArgumentStatement) {
    return true;
  }
  if (stmt.kind() == Expr::Kind::Call && !stmt.isBinding && !stmt.isMethodCall &&
      isExperimentalSoaFieldViewHelperPath(nameResolver_.resolveCalleePath(stmt)) &&
      nameResolver_.resolveCalleePath(stmt).rfind(
          collection_helpers::kCanonicalSoaSoaVectorFieldView, 0) == 0) {
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (stmt.args().size() != 2) {
      return failStatementDiagnostic(std::string("argument count mismatch for builtin ") +
                                     collection_helpers::kSoaVectorFieldView);
    }
    return exprs_.validateExpr(params, locals, stmt.args().front()) &&
           exprs_.validateExpr(params, locals, stmt.args()[1]);
  }
  return exprs_.validateExpr(params, locals, stmt, enclosingStatements, statementIndex, true);
}

bool TypeCheckerStatements::isEntryArgsName(const std::string &name) const {
  if (state_.currentValidationState.context.definitionPath != state_.entryPath) {
    return false;
  }
  if (state_.entryArgsName.empty()) {
    return false;
  }
  return name == state_.entryArgsName;
}

bool TypeCheckerStatements::isEntryArgsAccess(const Expr &expr) const {
  if (state_.currentValidationState.context.definitionPath != state_.entryPath ||
      state_.entryArgsName.empty()) {
    return false;
  }
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  std::string accessName;
  if (!getBuiltinArrayAccessName(expr, accessName) || expr.args().size() != 2) {
    return false;
  }
  if (expr.args().front().kind() != Expr::Kind::Name) {
    return false;
  }
  return expr.args().front().name() == state_.entryArgsName;
}

bool TypeCheckerStatements::isEntryArgStringBinding(
    const std::unordered_map<std::string, BindingInfo> &locals, const Expr &expr) const {
  if (state_.currentValidationState.context.definitionPath != state_.entryPath) {
    return false;
  }
  if (expr.kind() != Expr::Kind::Name) {
    return false;
  }
  auto it = locals.find(expr.name());
  return it != locals.end() && it->second.isEntryArgString;
}

} // namespace primec::semantics
