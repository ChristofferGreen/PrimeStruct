#include "typecheck/TypeCheckerInference.h"
#include "typecheck/NameResolver.h"

#include <algorithm>
#include <functional>

namespace primec::semantics {

bool TypeCheckerInference::resolveStructFieldBinding(const Definition &structDef,
                                                     const Expr &fieldStmt,
                                                     BindingInfo &bindingOut) {
  const bool cacheable = !structDef.statements.empty() &&
                         &fieldStmt >= structDef.statements.data() &&
                         &fieldStmt < structDef.statements.data() + structDef.statements.size();
  if (cacheable) {
    if (const auto memoIt = structFieldBindingMemo_.find(&fieldStmt);
        memoIt != structFieldBindingMemo_.end()) {
      bindingOut = memoIt->second;
      return true;
    }
  }
  auto finishCached = [&](bool ok) -> bool {
    if (ok && cacheable) {
      structFieldBindingMemo_.emplace(&fieldStmt, bindingOut);
    }
    return ok;
  };
  auto failStructFieldDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(fieldStmt, std::move(message));
  };
  if (isCompileTimeTypeBinding(fieldStmt)) {
    return failStructFieldDiagnostic("type binding is not a struct field: " + structDef.fullPath +
                                     "/" + fieldStmt.name());
  }
  auto bindingTypeText = [](const BindingInfo &binding) {
    if (binding.typeTemplateArg.empty()) {
      return binding.typeName;
    }
    return binding.typeName + "<" + binding.typeTemplateArg + ">";
  };
  auto isStaticFieldLocal = [](const Expr &stmt) {
    for (const auto &transform : stmt.transforms()) {
      if (transform.name == "static") {
        return true;
      }
    }
    return false;
  };
  std::unordered_map<std::string, BindingInfo> priorFieldLocals;
  std::unordered_map<std::string, std::string> priorTypeLocals;
  auto resolveNamedConcreteType = [&](const Expr &namedType, std::string &resolvedTypeOut) -> bool {
    if (namedType.kind() != Expr::Kind::Name || namedType.name() == "auto") {
      return false;
    }
    if (auto typeLocalIt = priorTypeLocals.find(namedType.name());
        typeLocalIt != priorTypeLocals.end()) {
      resolvedTypeOut = typeLocalIt->second;
      return true;
    }
    if (isPrimitiveBindingTypeName(namedType.name())) {
      resolvedTypeOut = normalizeBindingTypeName(namedType.name());
      return true;
    }
    resolvedTypeOut =
        resolveStructTypePath(namedType.name(), structDef.namespacePrefix, state_.structNames);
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
  auto resolveTypeofSymbol = [&](const Expr &typeofExpr, std::string &resolvedTypeOut) -> bool {
    if (typeofExpr.templateArgs().size() != 1 || typeofExpr.templateArgDetails().size() != 1 ||
        typeofExpr.templateArgDetails().front().text != typeofExpr.templateArgs().front()) {
      return false;
    }
    const std::string &symbol = typeofExpr.templateArgs().front();
    auto fieldIt = priorFieldLocals.find(symbol);
    if (fieldIt != priorFieldLocals.end()) {
      resolvedTypeOut = bindingTypeText(fieldIt->second);
      return true;
    }
    auto typeLocalIt = priorTypeLocals.find(symbol);
    if (typeLocalIt != priorTypeLocals.end()) {
      resolvedTypeOut = typeLocalIt->second;
      return true;
    }
    return false;
  };
  auto resolveTypeBindingInitializer = [&](const Expr &typeStmt,
                                           std::string &resolvedTypeOut) -> bool {
    if (typeStmt.args().size() != 1) {
      return false;
    }
    const Expr *typeExpr = &typeStmt.args().front();
    const Expr &initializer = typeStmt.args().front();
    if (initializer.kind() == Expr::Kind::Call && initializer.name() == "block" &&
        initializer.hasBodyArguments && initializer.args().empty() &&
        initializer.templateArgs().empty() && !hasNamedArguments(initializer.argNames())) {
      if (initializer.bodyArguments().size() != 1) {
        return false;
      }
      typeExpr = &initializer.bodyArguments().front();
    }
    if (typeExpr->kind() == Expr::Kind::Call && typeExpr->name() == "typeof") {
      return resolveTypeofSymbol(*typeExpr, resolvedTypeOut);
    }
    return resolveNamedConcreteType(*typeExpr, resolvedTypeOut);
  };
  auto sourceComesBeforeStruct = [&](int line, int column) {
    if (structDef.sourceLine <= 0 || line <= 0) {
      return false;
    }
    if (line != structDef.sourceLine) {
      return line < structDef.sourceLine;
    }
    return column > 0 && column < structDef.sourceColumn;
  };
  auto seedEnclosingDefinitionTypeFacts = [&]() {
    if (!structDef.isNested || state_.structNames.count(structDef.fullPath) == 0) {
      return;
    }
    const size_t slash = structDef.fullPath.find_last_of('/');
    if (slash == std::string::npos || slash == 0) {
      return;
    }
    const std::string parentPath = structDef.fullPath.substr(0, slash);
    if (state_.structNames.count(parentPath) > 0) {
      return;
    }
    const Definition *parentDef = nullptr;
    auto parentIt = state_.defMap.find(parentPath);
    if (parentIt != state_.defMap.end() && parentIt->second != nullptr) {
      parentDef = parentIt->second;
    } else {
      auto programParentIt = std::find_if(
          state_.program.definitions.begin(),
          state_.program.definitions.end(),
          [&](const Definition &candidate) { return candidate.fullPath == parentPath; });
      if (programParentIt != state_.program.definitions.end()) {
        parentDef = &*programParentIt;
      }
    }
    if (parentDef == nullptr) {
      return;
    }
    const Definition &parent = *parentDef;
    for (const Expr &param : parent.parameters) {
      if (!param.isBinding || isCompileTimeTypeBinding(param)) {
        continue;
      }
      BindingInfo binding;
      std::optional<std::string> restrictType;
      std::string parseError;
      if (parseBindingInfo(param,
                           parent.namespacePrefix,
                           state_.structNames,
                           nameResolver_.importAliases(),
                           binding,
                           restrictType,
                           parseError,
                           &state_.sumNames)) {
        priorFieldLocals[param.name()] = std::move(binding);
      }
    }
    for (const Expr &stmt : parent.statements) {
      if (stmt.sourceLine > 0 && !sourceComesBeforeStruct(stmt.sourceLine, stmt.sourceColumn)) {
        continue;
      }
      if (!stmt.isBinding) {
        continue;
      }
      if (isCompileTimeTypeBinding(stmt)) {
        std::string resolvedType;
        if (resolveTypeBindingInitializer(stmt, resolvedType)) {
          priorTypeLocals[stmt.name()] = std::move(resolvedType);
        }
        continue;
      }
      BindingInfo binding;
      std::optional<std::string> restrictType;
      std::string parseError;
      if (parseBindingInfo(stmt,
                           parent.namespacePrefix,
                           state_.structNames,
                           nameResolver_.importAliases(),
                           binding,
                           restrictType,
                           parseError,
                           &state_.sumNames,
                           &priorTypeLocals)) {
        priorFieldLocals[stmt.name()] = std::move(binding);
      }
    }
  };
  seedEnclosingDefinitionTypeFacts();
  for (const Expr &stmt : structDef.statements) {
    if (&stmt == &fieldStmt) {
      break;
    }
    if (!stmt.isBinding || isStaticFieldLocal(stmt)) {
      continue;
    }
    if (isCompileTimeTypeBinding(stmt)) {
      std::string resolvedType;
      if (resolveTypeBindingInitializer(stmt, resolvedType)) {
        priorTypeLocals[stmt.name()] = std::move(resolvedType);
      }
      continue;
    }
    BindingInfo previousBinding;
    std::optional<std::string> previousRestrictType;
    std::string previousParseError;
    if (parseBindingInfo(stmt,
                         structDef.namespacePrefix,
                         state_.structNames,
                         nameResolver_.importAliases(),
                         previousBinding,
                         previousRestrictType,
                         previousParseError,
                         &state_.sumNames,
                         &priorTypeLocals) &&
        hasExplicitBindingTypeTransform(stmt) &&
        normalizeBindingTypeName(previousBinding.typeName) != "auto") {
      priorFieldLocals[stmt.name()] = std::move(previousBinding);
    } else if (resolveStructFieldBinding(structDef, stmt, previousBinding)) {
      priorFieldLocals[stmt.name()] = std::move(previousBinding);
    }
  }
  std::optional<std::string> restrictType;
  std::string parseError;
  if (!parseBindingInfo(fieldStmt,
                        structDef.namespacePrefix,
                        state_.structNames,
                        nameResolver_.importAliases(),
                        bindingOut,
                        restrictType,
                        parseError,
                        &state_.sumNames,
                        &priorTypeLocals)) {
    return failStructFieldDiagnostic(std::move(parseError));
  }
  if (hasExplicitBindingTypeTransform(fieldStmt)) {
    if (!validateBuiltinComparableKeyType(
            bindingOut, &structDef.templateArgs, diagnostics_.error())) {
      return diagnostics_.failExprDiagnostic(fieldStmt, diagnostics_.error());
    }
    return finishCached(true);
  }
  BindingInfo graphBinding = bindingOut;
  if (lookupGraphLocalAutoBinding(structDef.fullPath, fieldStmt, graphBinding) &&
      graphBindingIsUsable(graphBinding)) {
    bindingOut = std::move(graphBinding);
    if (!validateBuiltinComparableKeyType(
            bindingOut, &structDef.templateArgs, diagnostics_.error())) {
      return diagnostics_.failExprDiagnostic(fieldStmt, diagnostics_.error());
    }
    return finishCached(true);
  }
  const std::string fieldPath = structDef.fullPath + "/" + fieldStmt.name();
  if (fieldStmt.args().size() != 1) {
    return failStructFieldDiagnostic(
        "omitted struct field envelope requires exactly one initializer: " + fieldPath);
  }
  const std::vector<ParameterInfo> noParams;
  const std::unordered_map<std::string, BindingInfo> noLocals;
  BindingInfo inferred = bindingOut;
  std::function<bool(const Expr &, BindingInfo &)> inferIdentityWrappedInitializer;
  inferIdentityWrappedInitializer = [&](const Expr &candidate,
                                        BindingInfo &wrappedBinding) -> bool {
    if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall || candidate.isBinding ||
        candidate.args().size() != 1 || hasNamedArguments(candidate.argNames()) ||
        candidate.hasBodyArguments || !candidate.bodyArguments().empty()) {
      return false;
    }
    const std::string resolvedPath = nameResolver_.resolveCalleePath(candidate);
    auto defIt = state_.defMap.find(resolvedPath);
    if (defIt == state_.defMap.end() || defIt->second == nullptr ||
        defIt->second->parameters.size() != 1) {
      return false;
    }
    const Definition &definition = *defIt->second;
    const auto returnTransformIt = std::find_if(
        definition.transforms.begin(), definition.transforms.end(), [](const Transform &transform) {
          return transform.name == "return" && transform.templateArgs.size() == 1;
        });
    if (returnTransformIt == definition.transforms.end()) {
      return false;
    }
    BindingInfo paramBinding;
    std::optional<std::string> paramRestrictType;
    std::string paramParseError;
    if (!parseBindingInfo(definition.parameters.front(),
                          definition.namespacePrefix,
                          state_.structNames,
                          nameResolver_.importAliases(),
                          paramBinding,
                          paramRestrictType,
                          paramParseError,
                          &state_.sumNames)) {
      return false;
    }
    const std::string returnType =
        normalizeBindingTypeName(returnTransformIt->templateArgs.front());
    if (returnType.empty() || returnType != normalizeBindingTypeName(paramBinding.typeName)) {
      return false;
    }
    if (inferBindingTypeFromInitializer(
            candidate.args().front(), noParams, noLocals, wrappedBinding)) {
      return true;
    }
    if (tryInferBindingTypeFromInitializer(candidate.args().front(),
                                           noParams,
                                           noLocals,
                                           wrappedBinding,
                                           nameResolver_.hasAnyMathImport())) {
      return true;
    }
    return inferIdentityWrappedInitializer(candidate.args().front(), wrappedBinding);
  };
  if (inferBindingTypeFromInitializer(fieldStmt.args().front(), noParams, noLocals, inferred)) {
    if (!(inferred.typeName == "array" && inferred.typeTemplateArg.empty())) {
      bindingOut = std::move(inferred);
      if (!validateBuiltinComparableKeyType(
              bindingOut, &structDef.templateArgs, diagnostics_.error())) {
        return diagnostics_.failExprDiagnostic(fieldStmt, diagnostics_.error());
      }
      return finishCached(true);
    }
  }
  if (tryInferBindingTypeFromInitializer(fieldStmt.args().front(),
                                         noParams,
                                         noLocals,
                                         inferred,
                                         nameResolver_.hasAnyMathImport())) {
    if (!(inferred.typeName == "array" && inferred.typeTemplateArg.empty())) {
      bindingOut = std::move(inferred);
      if (!validateBuiltinComparableKeyType(
              bindingOut, &structDef.templateArgs, diagnostics_.error())) {
        return diagnostics_.failExprDiagnostic(fieldStmt, diagnostics_.error());
      }
      return finishCached(true);
    }
  }
  if (inferIdentityWrappedInitializer(fieldStmt.args().front(), inferred)) {
    if (!(inferred.typeName == "array" && inferred.typeTemplateArg.empty())) {
      bindingOut = std::move(inferred);
      if (!validateBuiltinComparableKeyType(
              bindingOut, &structDef.templateArgs, diagnostics_.error())) {
        return diagnostics_.failExprDiagnostic(fieldStmt, diagnostics_.error());
      }
      return finishCached(true);
    }
  }
  if (inferExprReturnKind(fieldStmt.args().front(), noParams, noLocals) == ReturnKind::Array) {
    std::string structPath = inferStructReturnPath(fieldStmt.args().front(), noParams, noLocals);
    if (!structPath.empty()) {
      bindingOut.typeName = std::move(structPath);
      bindingOut.typeTemplateArg.clear();
      if (!validateBuiltinComparableKeyType(
              bindingOut, &structDef.templateArgs, diagnostics_.error())) {
        return diagnostics_.failExprDiagnostic(fieldStmt, diagnostics_.error());
      }
      return finishCached(true);
    }
  }
  return failStructFieldDiagnostic("unresolved or ambiguous omitted struct field envelope: " +
                                   fieldPath);
}

bool TypeCheckerInference::validateSoaVectorElementFieldEnvelopes(
    const std::string &typeArg, const std::string &namespacePrefix) {
  auto resolveStructPath = [&](const std::string &candidate,
                               const std::string &scope) -> std::string {
    const std::string normalized = normalizeBindingTypeName(candidate);
    std::string resolved = resolveStructTypePath(normalized, scope, state_.structNames);
    if (!resolved.empty()) {
      return resolved;
    }
    auto importIt = nameResolver_.importAliases().find(normalized);
    if (importIt != nameResolver_.importAliases().end() &&
        state_.structNames.count(importIt->second) > 0) {
      return importIt->second;
    }
    return {};
  };
  std::string elementStructPath = resolveStructPath(typeArg, namespacePrefix);
  if (elementStructPath.empty()) {
    return true;
  }
  auto structIt = state_.defMap.find(elementStructPath);
  if (structIt == state_.defMap.end()) {
    return true;
  }
  auto hasStaticTransform = [](const Expr &stmt) -> bool {
    for (const auto &transform : stmt.transforms()) {
      if (transform.name == "static") {
        return true;
      }
    }
    return false;
  };
  std::unordered_set<std::string> activeStructs;
  std::function<bool(const Definition &, const std::string &)> validateStructFields;
  validateStructFields = [&](const Definition &structDef, const std::string &pathPrefix) -> bool {
    if (!activeStructs.insert(structDef.fullPath).second) {
      return true;
    }
    for (const auto &fieldStmt : structDef.statements) {
      if (!fieldStmt.isBinding || hasStaticTransform(fieldStmt) ||
          isCompileTimeTypeBinding(fieldStmt)) {
        continue;
      }
      auto failSoaFieldEnvelopeDiagnostic = [&](std::string message) -> bool {
        return diagnostics_.failExprDiagnostic(fieldStmt, std::move(message));
      };
      BindingInfo fieldBinding;
      if (!resolveStructFieldBinding(structDef, fieldStmt, fieldBinding)) {
        activeStructs.erase(structDef.fullPath);
        return false;
      }
      const std::string fieldPath = pathPrefix + "/" + fieldStmt.name();
      const std::string normalizedFieldType = normalizeBindingTypeName(fieldBinding.typeName);
      if (normalizedFieldType == "string" || fieldBinding.typeName == "Pointer" ||
          fieldBinding.typeName == "Reference" || !fieldBinding.typeTemplateArg.empty()) {
        std::string fieldType = fieldBinding.typeName;
        if (!fieldBinding.typeTemplateArg.empty()) {
          fieldType += "<" + fieldBinding.typeTemplateArg + ">";
        }
        activeStructs.erase(structDef.fullPath);
        return failSoaFieldEnvelopeDiagnostic("soa field envelope is unsupported on " + fieldPath +
                                              ": " + fieldType);
      }
      if (fieldBinding.typeTemplateArg.empty() &&
          !isPrimitiveBindingTypeName(normalizedFieldType)) {
        const std::string nestedStructPath =
            resolveStructPath(fieldBinding.typeName, structDef.namespacePrefix);
        if (!nestedStructPath.empty()) {
          auto nestedIt = state_.defMap.find(nestedStructPath);
          if (nestedIt != state_.defMap.end()) {
            if (!validateStructFields(*nestedIt->second, fieldPath)) {
              activeStructs.erase(structDef.fullPath);
              return false;
            }
          }
        }
      }
    }
    activeStructs.erase(structDef.fullPath);
    return true;
  };
  return validateStructFields(*structIt->second, structIt->second->fullPath);
}

} // namespace primec::semantics
