#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "typecheck/TypeCheckerExprs.h"

#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <unordered_set>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "statements/SemanticsValidatorStatementBindingsHelpers.h"
#include "bindings/SemanticsValidatorBindingContext.h"

namespace primec::semantics {
using namespace statementBindingsHelpers;

// The first rules of a binding statement: is it a legal binding here, and what are its type and
// initializer? Each returns Done when it has decided the statement.

PhaseStatus TypeCheckerStatements::checkBindingForm(BindingContext &ctx) {
  bool &handled = ctx.handled;
  const std::vector<ParameterInfo> &params = ctx.params;
  std::unordered_map<std::string, BindingInfo> &locals = ctx.locals;
  const Expr &stmt = ctx.stmt;
  const std::string &namespacePrefix = ctx.namespacePrefix;
  const bool allowBindings = ctx.allowBindings;
  const bool allowCompileTimeTypeBindings = ctx.allowCompileTimeTypeBindings;
  auto &definitionTemplateArgs = ctx.definitionTemplateArgs;
  auto &bindingLookupNamespace = ctx.bindingLookupNamespace;
  auto &info = ctx.info;
  handled = false;
  if (!stmt.isBinding) {
    return ctx.done(true);
  }
  handled = true;
  ctx.definitionTemplateArgs = nullptr;
  auto currentDefIt = state_.defMap.find(state_.currentValidationState.context.definitionPath);
  if (currentDefIt != state_.defMap.end() && currentDefIt->second != nullptr) {
    definitionTemplateArgs = &currentDefIt->second->templateArgs;
  }
  ctx.bindingLookupNamespace = !state_.currentValidationState.context.definitionPath.empty()
                                   ? state_.currentValidationState.context.definitionPath
                                   : namespacePrefix;
  if (!allowBindings) {
    return ctx.done(failBindingDiagnostic(ctx, "binding not allowed in execution body"));
  }
  if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
    return ctx.done(failBindingDiagnostic(ctx, "binding does not accept block arguments"));
  }
  if (isCompileTimeTypeBinding(stmt)) {
    if (!allowCompileTimeTypeBindings) {
      return ctx.done(
          failBindingDiagnostic(ctx, "type bindings are only supported in definition bodies"));
    }
    if (isParam(params, stmt.name()) || locals.count(stmt.name()) > 0 ||
        state_.currentValidationState.compileTimeTypeLocals.count(stmt.name()) > 0) {
      return ctx.done(failBindingDiagnostic(ctx, "duplicate binding name: " + stmt.name()));
    }
    bool sawTypeTransform = false;
    for (const auto &transform : stmt.transforms()) {
      if (transform.name == "type") {
        if (sawTypeTransform) {
          return ctx.done(failBindingDiagnostic(ctx, "duplicate type transform on binding"));
        }
        sawTypeTransform = true;
        if (!transform.templateArgs.empty() || !transform.arguments.empty()) {
          return ctx.done(
              failBindingDiagnostic(ctx, "type binding transform does not take arguments"));
        }
        continue;
      }
      if (isBindingAuxTransformName(transform.name)) {
        return ctx.done(failBindingDiagnostic(
            ctx, "type binding does not accept binding qualifier: " + transform.name));
      }
      return ctx.done(failBindingDiagnostic(ctx, "type binding requires only the type transform"));
    }
    if (!sawTypeTransform) {
      return ctx.done(failBindingDiagnostic(ctx, "type binding requires type transform"));
    }
    if (stmt.args().size() != 1) {
      return ctx.done(failBindingDiagnostic(ctx, "type binding requires exactly one initializer"));
    }
    const Expr *typeExpr = &stmt.args().front();
    const Expr &initializer = stmt.args().front();
    if (initializer.kind() == Expr::Kind::Call && initializer.name() == "block" &&
        initializer.hasBodyArguments && initializer.args().empty() &&
        initializer.templateArgs().empty() && !hasNamedArguments(initializer.argNames())) {
      if (initializer.bodyArguments().size() != 1) {
        return ctx.done(failBindingDiagnostic(
            ctx, "type binding initializer must be a single type expression"));
      }
      typeExpr = &initializer.bodyArguments().front();
    } else if (initializer.hasBodyArguments || !initializer.bodyArguments().empty() ||
               hasNamedArguments(stmt.argNames())) {
      return ctx.done(
          failBindingDiagnostic(ctx, "type binding initializer must be a single type expression"));
    }
    auto resolveNamedConcreteType = [&](const Expr &namedType,
                                        std::string &resolvedTypeOut) -> bool {
      if (namedType.kind() != Expr::Kind::Name || namedType.name() == "auto") {
        return false;
      }
      if (isPrimitiveBindingTypeName(namedType.name())) {
        resolvedTypeOut = normalizeBindingTypeName(namedType.name());
        return true;
      }
      resolvedTypeOut =
          resolveStructTypePath(namedType.name(), bindingLookupNamespace, state_.structNames);
      if (resolvedTypeOut.empty()) {
        auto importIt = nameResolver_.importAliases().find(namedType.name());
        if (importIt != nameResolver_.importAliases().end() &&
            (state_.structNames.count(importIt->second) > 0 ||
             state_.sumNames.count(importIt->second) > 0)) {
          resolvedTypeOut = importIt->second;
        }
      }
      if (resolvedTypeOut.empty() && state_.sumNames.count(namedType.name()) > 0) {
        resolvedTypeOut = namedType.name();
      }
      if (resolvedTypeOut.empty() && !namedType.name().empty() && namedType.name().front() == '/' &&
          (state_.structNames.count(namedType.name()) > 0 ||
           state_.sumNames.count(namedType.name()) > 0)) {
        resolvedTypeOut = namedType.name();
      }
      return !resolvedTypeOut.empty();
    };
    auto appendZeroArgCallablePath = [&](const std::string &path, std::vector<std::string> &paths) {
      if (path.empty() || std::find(paths.begin(), paths.end(), path) != paths.end()) {
        return;
      }
      auto defIt = state_.defMap.find(path);
      if (defIt == state_.defMap.end() || defIt->second == nullptr ||
          !defIt->second->parameters.empty() || !defIt->second->templateArgs.empty() ||
          state_.structNames.count(defIt->second->fullPath) > 0 ||
          isSumDefinition(*defIt->second)) {
        return;
      }
      paths.push_back(path);
    };
    auto visibleZeroArgCallablePaths = [&](const std::string &symbol) {
      std::vector<std::string> paths;
      if (symbol.empty() || symbol.find('/') != std::string::npos) {
        return paths;
      }
      Expr lookup;
      lookup.setKind(Expr::Kind::Call);
      lookup.setName(symbol);
      lookup.setNamespacePrefix(namespacePrefix);
      appendZeroArgCallablePath(nameResolver_.resolveCalleePath(lookup), paths);
      if (auto importIt = nameResolver_.directImportAliases().find(symbol);
          importIt != nameResolver_.directImportAliases().end()) {
        appendZeroArgCallablePath(importIt->second, paths);
      }
      if (auto importIt = nameResolver_.transitiveImportAliases().find(symbol);
          importIt != nameResolver_.transitiveImportAliases().end()) {
        appendZeroArgCallablePath(importIt->second, paths);
      }
      if (auto importIt = nameResolver_.importAliases().find(symbol);
          importIt != nameResolver_.importAliases().end()) {
        appendZeroArgCallablePath(importIt->second, paths);
      }
      std::sort(paths.begin(), paths.end());
      paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
      return paths;
    };
    auto resolveTypeofSymbol = [&](const Expr &typeofExpr, std::string &resolvedTypeOut) -> bool {
      if (typeofExpr.isMethodCall || typeofExpr.isFieldAccess || typeofExpr.isBinding ||
          !typeofExpr.args().empty() || typeofExpr.hasBodyArguments ||
          !typeofExpr.bodyArguments().empty() || hasNamedArguments(typeofExpr.argNames())) {
        return failBindingDiagnostic(ctx,
                                     "typeof requires compile-time symbol syntax: typeof<symbol>");
      }
      if (typeofExpr.templateArgs().size() != 1 || typeofExpr.templateArgDetails().size() != 1 ||
          typeofExpr.templateArgDetails().front().text != typeofExpr.templateArgs().front()) {
        return failBindingDiagnostic(ctx,
                                     "typeof requires exactly one compile-time symbol argument");
      }
      if (typeofExpr.templateArgDetails().front().kind != TemplateArgumentKind::Symbol) {
        return failBindingDiagnostic(ctx, "typeof requires a symbol argument");
      }
      const std::string &symbol = typeofExpr.templateArgs().front();
      const BindingInfo *paramBinding = findParamBinding(params, symbol);
      const auto localIt = locals.find(symbol);
      const auto typeLocalIt = state_.currentValidationState.compileTimeTypeLocals.find(symbol);
      const bool hasValueOrTypeFact =
          paramBinding != nullptr || localIt != locals.end() ||
          typeLocalIt != state_.currentValidationState.compileTimeTypeLocals.end();
      // A local value or type local shadows definitions of the same name.
      const std::vector<std::string> zeroArgPaths =
          hasValueOrTypeFact ? std::vector<std::string>{} : visibleZeroArgCallablePaths(symbol);
      if (zeroArgPaths.size() > 1) {
        return failBindingDiagnostic(ctx,
                                     "ambiguous typeof symbol: " + symbol + " could refer to " +
                                         formatPathListForTypeof(zeroArgPaths));
      }
      if (paramBinding != nullptr) {
        resolvedTypeOut = bindingTypeTextForTypeof(*paramBinding);
      } else if (localIt != locals.end()) {
        resolvedTypeOut = bindingTypeTextForTypeof(localIt->second);
      } else if (typeLocalIt != state_.currentValidationState.compileTimeTypeLocals.end()) {
        resolvedTypeOut = typeLocalIt->second;
      } else if (!zeroArgPaths.empty()) {
        return failBindingDiagnostic(ctx, "typeof symbol is not a value: " + symbol);
      } else {
        return failBindingDiagnostic(ctx, "unknown typeof symbol: " + symbol);
      }
      if (resolvedTypeOut.empty() || normalizeBindingTypeName(resolvedTypeOut) == "auto") {
        return failBindingDiagnostic(ctx, "typeof requires a concrete value type: " + symbol);
      }
      return true;
    };
    std::string resolvedType;
    if (typeExpr->kind() == Expr::Kind::Call && typeExpr->name() == "typeof") {
      if (!resolveTypeofSymbol(*typeExpr, resolvedType)) {
        return ctx.done(false);
      }
    } else if (!resolveNamedConcreteType(*typeExpr, resolvedType)) {
      return ctx.done(
          failBindingDiagnostic(ctx, "type binding initializer requires a concrete type"));
    }
    state_.currentValidationState.compileTimeTypeLocals.emplace(stmt.name(),
                                                                std::move(resolvedType));
    return ctx.done(true);
  }
  if (stmt.transforms().empty() && !stmt.args().empty()) {
    const std::string lookupNamespace =
        !stmt.namespacePrefix().empty() ? stmt.namespacePrefix() : namespacePrefix;
    const std::string structPath =
        resolveStructTypePath(stmt.name(), lookupNamespace, state_.structNames);
    if (!structPath.empty()) {
      Expr constructorExpr = stmt;
      constructorExpr.isBinding = false;
      constructorExpr.isBraceConstructor = true;
      constructorExpr.setName(structPath);
      constructorExpr.mutableNamespacePrefix().clear();
      if (!exprs_.validateExpr(params, locals, constructorExpr)) {
        return ctx.done(false);
      }
      return ctx.done(true);
    }
  }
  if (isParam(params, stmt.name()) || locals.count(stmt.name()) > 0 ||
      state_.currentValidationState.compileTimeTypeLocals.count(stmt.name()) > 0) {
    return ctx.done(failBindingDiagnostic(ctx, "duplicate binding name: " + stmt.name()));
  }
  for (const auto &transform : stmt.transforms()) {
    if (!isInternalSoaCollectionTypeName(transform.name) || transform.templateArgs.size() != 1) {
      continue;
    }
    if (!isSoaVectorStructElementType(transform.templateArgs.front(),
                                      namespacePrefix,
                                      state_.structNames,
                                      nameResolver_.importAliases())) {
      break;
    }
    if (!inference_.validateSoaVectorElementFieldEnvelopes(transform.templateArgs.front(),
                                                           namespacePrefix)) {
      return ctx.done(false);
    }
    break;
  }
  if (currentDefIt != state_.defMap.end() && currentDefIt->second != nullptr &&
      state_.structNames.count(state_.currentValidationState.context.definitionPath) > 0) {
    if (!inference_.resolveStructFieldBinding(*currentDefIt->second, stmt, info)) {
      return ctx.done(false);
    }
    if (stmt.args().size() == 1 && stmt.args().front().kind() == Expr::Kind::Call &&
        isIfCall(stmt.args().front())) {
      const auto taskHandlesBeforeIfPrecheck =
          state_.currentValidationState.borrowState.taskHandles;
      if (!exprs_.validateIfExpr(params, locals, stmt.args().front())) {
        return ctx.done(false);
      }
      state_.currentValidationState.borrowState.taskHandles = taskHandlesBeforeIfPrecheck;
    }
    if (!validateBuiltinComparableKeyType(info, definitionTemplateArgs, diagnostics_.error())) {
      return ctx.done(false);
    }
    // The initializer of a field (a brace constructor or a call) is held to the rules of the same expression as a
    // local's initializer: an entry for every field without an initializer, no entry for a private field of
    // another module (docs/spec/literals-and-composite-construction.md, Defaults & validation), the arguments of a
    // call, and the type of the field. The initializer runs in whatever constructs the struct, so the struct's own
    // effects say nothing about it.
    if (stmt.args().size() == 1 && stmt.args().front().kind() == Expr::Kind::Call &&
        !stmt.args().front().isLambda && !isSimpleCallName(stmt.args().front(), "block")) {
      const Expr &initializer = stmt.args().front();
      EffectScope initializerEffects(state_.currentValidationState.context.activeEffects,
                                     effectChecker_.everyEffectName());
      if (!exprs_.validateExpr(params, locals, initializer)) {
        return ctx.done(false);
      }
      if (!exprs_.valueTypeMismatch(params, locals, initializer, expectedBindingTypeText(info))
               .empty()) {
        return ctx.done(failBindingDiagnostic(ctx, "binding initializer type mismatch"));
      }
    }
    inference_.insertLocalBinding(locals, stmt.name(), std::move(info));
    return ctx.done(true);
  }
  return PhaseStatus::Continue;
}

PhaseStatus TypeCheckerStatements::parseBindingTypeAndInitializer(BindingContext &ctx) {
  const std::vector<ParameterInfo> &params = ctx.params;
  std::unordered_map<std::string, BindingInfo> &locals = ctx.locals;
  const Expr &stmt = ctx.stmt;
  const std::string &namespacePrefix = ctx.namespacePrefix;
  auto &definitionTemplateArgs = ctx.definitionTemplateArgs;
  auto &bindingLookupNamespace = ctx.bindingLookupNamespace;
  auto &info = ctx.info;
  auto &restrictType = ctx.restrictType;
  auto &hasExplicitType = ctx.hasExplicitType;
  auto &explicitAutoType = ctx.explicitAutoType;
  auto &entryArgInit = ctx.entryArgInit;
  auto &entryArgStringInit = ctx.entryArgStringInit;
  auto &entryArgScope = ctx.entryArgScope;
  if (!parseBindingInfo(stmt,
                        bindingLookupNamespace,
                        state_.structNames,
                        nameResolver_.importAliases(),
                        info,
                        restrictType,
                        diagnostics_.error(),
                        &state_.sumNames,
                        &state_.currentValidationState.compileTimeTypeLocals,
                        // TODO-5251: local bindings are the first
                        // non-parameter context being extended real
                        // Reference/Pointer/Slice capability support.
                        /*allowCapabilityArg=*/true)) {
    return ctx.done(false);
  }
  if (info.isMove) {
    return ctx.done(failBindingDiagnostic(
        ctx, "move transform is only supported on parameters: " + stmt.name()));
  }
  std::string parsedSoaElementType;
  if (nameResolver_.extractExperimentalSoaVectorElementType(info, parsedSoaElementType) &&
      isSoaVectorStructElementType(parsedSoaElementType,
                                   namespacePrefix,
                                   state_.structNames,
                                   nameResolver_.importAliases()) &&
      !inference_.validateSoaVectorElementFieldEnvelopes(parsedSoaElementType, namespacePrefix)) {
    return ctx.done(false);
  }
  ctx.hasExplicitType = hasExplicitBindingTypeTransform(stmt);
  ctx.explicitAutoType = hasExplicitType && normalizeBindingTypeName(info.typeName) == "auto";
  if (stmt.args().size() == 1 && stmt.args().front().isLambda &&
      (!hasExplicitType || explicitAutoType)) {
    info.typeName = "lambda";
    info.typeTemplateArg.clear();
  }
  if (stmt.args().empty()) {
    if (state_.structNames.count(state_.currentValidationState.context.definitionPath) > 0) {
      if (restrictType.has_value()) {
        const bool hasTemplate = !info.typeTemplateArg.empty();
        if (!restrictMatchesBinding(
                *restrictType, info.typeName, info.typeTemplateArg, hasTemplate, namespacePrefix)) {
          return ctx.done(failBindingDiagnostic(ctx, "restrict type does not match binding type"));
        }
      }
      if (!validateBuiltinComparableKeyType(info, definitionTemplateArgs, diagnostics_.error())) {
        return ctx.done(false);
      }
      inference_.insertLocalBinding(locals, stmt.name(), std::move(info));
      return ctx.done(true);
    }
    if (!inference_.validateOmittedBindingInitializer(stmt, info, namespacePrefix)) {
      return ctx.done(false);
    }
    if (restrictType.has_value()) {
      const bool hasTemplate = !info.typeTemplateArg.empty();
      if (!restrictMatchesBinding(
              *restrictType, info.typeName, info.typeTemplateArg, hasTemplate, namespacePrefix)) {
        return ctx.done(failBindingDiagnostic(ctx, "restrict type does not match binding type"));
      }
    }
    if (!validateBuiltinComparableKeyType(info, definitionTemplateArgs, diagnostics_.error())) {
      return ctx.done(false);
    }
    inference_.insertLocalBinding(locals, stmt.name(), std::move(info));
    return ctx.done(true);
  }
  if (stmt.args().size() != 1) {
    return ctx.done(failBindingDiagnostic(ctx, "binding requires exactly one argument"));
  }
  ctx.initializer = &(stmt.args().front());
  const Expr &initializer = *ctx.initializer;
  if (initializer.kind() == Expr::Kind::Call && !initializer.isMethodCall) {
    const bool explicitOldGetRef =
        initializer.name() == samePathSoaHelperTargetPath(collection_helpers::kGetRef) ||
        initializer.name() == internalSoaCollectionTypeName() + "/get_ref" ||
        (isCompatibilitySoaSurfaceNamespace(initializer.namespacePrefix()) &&
         initializer.name() == collection_helpers::kGetRef);
    if (explicitOldGetRef && !nameResolver_.hasVisibleDefinitionPathForCurrentImports(
                                 samePathSoaHelperTargetPath(collection_helpers::kGetRef))) {
      return ctx.done(failBindingDiagnostic(ctx, "get_ref is only supported as a statement"));
    }
  }
  const std::string normalizedBindingType = normalizeBindingTypeName(info.typeName);
  if (explicitAutoType && initializer.kind() == Expr::Kind::Call &&
      initializer.isBraceConstructor && hasNamedArguments(initializer.argNames()) &&
      normalizeBindingTypeName(initializer.name()) == "auto") {
    return ctx.done(failBindingDiagnostic(ctx, "sum construction requires target sum type"));
  }
  if ((normalizedBindingType == "vector" ||
       isInternalSoaCollectionTypeName(normalizedBindingType)) &&
      isEmptyBuiltinBlockInitializer(initializer)) {
    if (!inference_.validateOmittedBindingInitializer(stmt, info, namespacePrefix)) {
      return ctx.done(false);
    }
    if (restrictType.has_value()) {
      const bool hasTemplate = !info.typeTemplateArg.empty();
      if (!restrictMatchesBinding(
              *restrictType, info.typeName, info.typeTemplateArg, hasTemplate, namespacePrefix)) {
        return ctx.done(failBindingDiagnostic(ctx, "restrict type does not match binding type"));
      }
    }
    if (!validateBuiltinComparableKeyType(info, definitionTemplateArgs, diagnostics_.error())) {
      return ctx.done(false);
    }
    inference_.insertLocalBinding(locals, stmt.name(), std::move(info));
    return ctx.done(true);
  }
  auto isUnsupportedRootSoaToAosBindingInitializer = [&]() {
    if (initializer.kind() != Expr::Kind::Call || initializer.args().size() != 1) {
      return false;
    }
    std::string normalizedCallName = initializer.name();
    if (!normalizedCallName.empty() && normalizedCallName.front() == '/') {
      normalizedCallName.erase(normalizedCallName.begin());
    }
    std::string normalizedCallPrefix = initializer.namespacePrefix();
    if (!normalizedCallPrefix.empty() && normalizedCallPrefix.front() == '/') {
      normalizedCallPrefix.erase(normalizedCallPrefix.begin());
    }
    std::string resolvedCallPath = nameResolver_.preferredCollectionHelperResolvedPath(initializer);
    if (resolvedCallPath.empty()) {
      resolvedCallPath = nameResolver_.resolveCalleePath(initializer);
    }
    resolvedCallPath = canonicalizeLegacySoaToAosHelperPath(
        nameResolver_.resolveExprConcreteCallPath(params, locals, initializer, resolvedCallPath));
    const bool isRootToAosHelper =
        isSoaConversionSurfaceSpelling(normalizedCallPrefix, normalizedCallName) ||
        isLegacyOrCanonicalSoaHelperPath(resolvedCallPath, collection_helpers::kToAos) ||
        isLegacyOrCanonicalSoaHelperPath(resolvedCallPath, collection_helpers::kToAosRef);
    if (!isRootToAosHelper) {
      return false;
    }
    const bool isBorrowedToAosHelper =
        isLegacyOrCanonicalSoaHelperPath(resolvedCallPath, collection_helpers::kToAosRef);
    const std::string helperPath = isBorrowedToAosHelper ? collection_helpers::kRootedToAosRef
                                                         : collection_helpers::kRootedToAos;
    const std::string canonicalHelperPath =
        isBorrowedToAosHelper ? compatibilitySoaHelperTargetPath(collection_helpers::kToAosRef)
                              : compatibilitySoaHelperTargetPath(collection_helpers::kToAos);
    const std::string publicHelperPath = publicSoaHelperTargetPath(collection_helpers::kToAos);
    auto hasExplicitSourceImportPath = [&](const std::string &path) {
      for (const auto &importPath : state_.program.sourceImports) {
        if (importPath == path) {
          return true;
        }
        if (importPath.size() >= 2 && importPath.compare(importPath.size() - 2, 2, "/*") == 0) {
          const std::string prefix = importPath.substr(0, importPath.size() - 2);
          if (path == prefix || path.rfind(prefix + "/", 0) == 0) {
            return true;
          }
        }
      }
      return false;
    };
    if (nameResolver_.hasDeclaredDefinitionPath(helperPath) ||
        hasExplicitSourceImportPath(helperPath) ||
        (!isBorrowedToAosHelper && hasExplicitSourceImportPath(publicHelperPath)) ||
        hasExplicitSourceImportPath(canonicalHelperPath)) {
      return false;
    }
    const Expr &receiver = initializer.args().front();
    const BindingInfo *receiverBinding = nullptr;
    if (receiver.kind() == Expr::Kind::Name) {
      receiverBinding = findParamBinding(params, receiver.name());
      if (receiverBinding == nullptr) {
        auto localIt = locals.find(receiver.name());
        if (localIt != locals.end()) {
          receiverBinding = &localIt->second;
        }
      }
    }
    return receiverBinding != nullptr &&
           isInternalSoaCollectionTypeName(normalizeBindingTypeName(receiverBinding->typeName)) &&
           !receiverBinding->typeTemplateArg.empty();
  };
  if (normalizedBindingType == "vector" && isUnsupportedRootSoaToAosBindingInitializer()) {
    return ctx.done(failBindingDiagnostic(ctx, "binding initializer type mismatch"));
  }
  if (borrowChecker_.failIfMoveOnlyCopy(stmt, initializer, params, locals, borrowReadContext())) {
    return ctx.done(false);
  }
  ctx.entryArgInit = isEntryArgsAccess(initializer);
  ctx.entryArgStringInit = isEntryArgStringBinding(locals, initializer);
  if (entryArgInit || entryArgStringInit) {
    entryArgScope.emplace(state_, true);
  }
  return PhaseStatus::Continue;
}

} // namespace primec::semantics
