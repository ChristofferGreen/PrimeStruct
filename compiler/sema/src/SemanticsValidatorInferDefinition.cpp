#include "typecheck/TypeCheckerInference.h"
#include "typecheck/NameResolver.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {

namespace {

bool isInferDefinitionCanonicalKeyValueAccessHelperPath(std::string_view path) {
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr || path.empty()) {
    return false;
  }
  std::string normalizedPath(path);
  if (!normalizedPath.empty() && normalizedPath.front() != '/') {
    normalizedPath.insert(normalizedPath.begin(), '/');
  }
  if (normalizedPath.rfind(std::string(metadata->canonicalPath) + "/", 0) != 0) {
    return false;
  }
  const std::string_view helperName =
      resolveStdlibSurfaceMemberName(*metadata, normalizedPath);
  return collection_helpers::isAtHelperName(helperName) ||
         collection_helpers::isAtUnsafeHelperName(helperName);
}

} // namespace

bool TypeCheckerInference::recordDefinitionInferredReturn(
    const Definition &def,
    const Expr *valueExpr,
    const std::vector<ParameterInfo> &defParams,
    const std::unordered_map<std::string, BindingInfo> &activeLocals,
    DefinitionReturnInferenceState &state) {
  auto failInferDefinitionDiagnostic = [&](std::string message) -> bool {
    if (!diagnostics_.error().empty()) {
      return false;
    }
    return diagnostics_.failDefinitionDiagnostic(def, std::move(message));
  };
  auto bindingTypeText = [](const BindingInfo &binding) {
    if (binding.typeTemplateArg.empty()) {
      return binding.typeName;
    }
    return binding.typeName + "<" + binding.typeTemplateArg + ">";
  };
  auto assignBindingFromTypeText = [](const std::string &typeText, BindingInfo &bindingOut) -> bool {
    const std::string normalizedType = normalizeBindingTypeName(typeText);
    if (normalizedType.empty()) {
      return false;
    }
    std::string base;
    std::string argText;
    if (splitTemplateTypeName(normalizedType, base, argText) && !base.empty()) {
      bindingOut.typeName = normalizeBindingTypeName(base);
      bindingOut.typeTemplateArg = argText;
      return true;
    }
    bindingOut.typeName = normalizedType;
    bindingOut.typeTemplateArg.clear();
    return true;
  };
  auto normalizedBindingTypeText = [&](const BindingInfo &binding) {
    const std::string normalizedCollectionType =
        nameResolver_.normalizeCollectionTypePath(binding.typeName);
    const std::string normalizedBase =
        normalizedCollectionType.empty() ? normalizeBindingTypeName(binding.typeName) : normalizedCollectionType;
    if (binding.typeTemplateArg.empty()) {
      return normalizedBase;
    }
    return normalizedBase + "<" + normalizeBindingTypeName(binding.typeTemplateArg) + ">";
  };
  auto inferVisibleSoaFieldViewHelperBinding = [&](const Expr &candidate,
                                                   BindingInfo &bindingOut) -> bool {
    if (candidate.kind() != Expr::Kind::Call || candidate.isBinding || candidate.isMethodCall ||
        !candidate.namespacePrefix().empty() || candidate.args().size() != 1 ||
        candidate.name().empty()) {
      return false;
    }
    std::string helperName = candidate.name();
    if (!helperName.empty() && helperName.front() == '/') {
      helperName.erase(helperName.begin());
    }
    if (helperName.empty() || collection_helpers::isCountHelperName(helperName) ||
        collection_helpers::isGetHelperName(helperName) || collection_helpers::isRefHelperName(helperName) || helperName == "to_soa" ||
        collection_helpers::isToAosHelperName(helperName)) {
      return false;
    }
    if (!nameResolver_.hasVisibleSoaHelperTargetForCurrentImports(helperName)) {
      return false;
    }
    const std::string helperPath =
        nameResolver_.preferredSoaHelperTargetForCurrentImports(helperName);
    BindingInfo receiverBinding;
    const Expr &receiver = candidate.args().front();
    if (!inferBindingTypeFromInitializer(receiver, defParams, activeLocals, receiverBinding)) {
      std::string receiverTypeText;
      if (!inferQueryExprTypeText(receiver, defParams, activeLocals, receiverTypeText) ||
          !assignBindingFromTypeText(receiverTypeText, receiverBinding)) {
        return false;
      }
    }
    if (normalizeBindingTypeName(receiverBinding.typeName) != "soa" ||
        receiverBinding.typeTemplateArg.empty()) {
      return false;
    }
    return inferResolvedDirectCallBindingType(helperPath, bindingOut);
  };
  auto containsDeferredKeyValueAliasInference =
      [&](const Expr &candidate,
          auto &&containsDeferredKeyValueAliasInferenceRef) -> bool {
    std::string builtinAccessName;
    const std::string resolvedCandidatePath = nameResolver_.resolveCalleePath(candidate);
    if (candidate.kind() == Expr::Kind::Call && candidate.isMethodCall &&
        (getBuiltinArrayAccessName(candidate, builtinAccessName) ||
         isInferDefinitionCanonicalKeyValueAccessHelperPath(resolvedCandidatePath))) {
      if (builtinAccessName.empty()) {
        builtinAccessName = metadataBackedKeyValueHelperMethodName(resolvedCandidatePath);
      }
      if (isInferDefinitionCanonicalKeyValueAccessHelperPath(resolvedCandidatePath)) {
        return true;
      }
    }
    for (const auto &arg : candidate.args()) {
      if (containsDeferredKeyValueAliasInferenceRef(
              arg, containsDeferredKeyValueAliasInferenceRef)) {
        return true;
      }
    }
    for (const auto &bodyExpr : candidate.bodyArguments()) {
      if (containsDeferredKeyValueAliasInferenceRef(
              bodyExpr, containsDeferredKeyValueAliasInferenceRef)) {
        return true;
      }
    }
    return false;
  };
  state.sawReturn = true;
  ReturnKind exprKind = ReturnKind::Void;
  std::string exprStructPath;
  BindingInfo exprBinding;
  bool hasExprBinding = false;
  if (valueExpr != nullptr) {
    exprKind = inferExprReturnKind(*valueExpr, defParams, activeLocals);
    if (exprKind == ReturnKind::Array || exprKind == ReturnKind::Unknown) {
      exprStructPath = inferStructReturnPath(*valueExpr, defParams, activeLocals);
      if (exprKind == ReturnKind::Unknown && !exprStructPath.empty()) {
        exprKind = ReturnKind::Array;
      }
    }
    const std::string previousError = diagnostics_.error();
    diagnostics_.error().clear();
    hasExprBinding = inferBindingTypeFromInitializer(*valueExpr, defParams, activeLocals, exprBinding);
    if (!hasExprBinding) {
      std::string inferredTypeText;
      hasExprBinding =
          inferQueryExprTypeText(*valueExpr, defParams, activeLocals, inferredTypeText) &&
          assignBindingFromTypeText(inferredTypeText, exprBinding);
    }
    if (!hasExprBinding) {
      hasExprBinding = inferVisibleSoaFieldViewHelperBinding(*valueExpr, exprBinding);
    }
    if (hasExprBinding && state_.structNames.count(def.fullPath) == 0) {
      std::string typeText = exprBinding.typeName;
      if (!exprBinding.typeTemplateArg.empty()) {
        typeText += "<" + exprBinding.typeTemplateArg + ">";
      }
      std::string localStructPath =
          resolveStructTypePath(typeText, def.fullPath, state_.structNames);
      if (localStructPath.empty()) {
        localStructPath =
            resolveStructTypePath(exprBinding.typeName, def.fullPath, state_.structNames);
      }
      const std::string localPrefix = def.fullPath + "/";
      if (!localStructPath.empty() && localStructPath.rfind(localPrefix, 0) == 0) {
        return failInferDefinitionDiagnostic(
            SemanticDiagnostics::formatLocalGeneratedStructEscapeDiagnostic(state_.program,
                                                                            localStructPath));
      }
    }
    diagnostics_.error().clear();
    diagnostics_.error() = previousError;
    if (exprKind == ReturnKind::Unknown && hasExprBinding) {
      const std::string normalizedTypeName = normalizeBindingTypeName(exprBinding.typeName);
      if ((normalizedTypeName == "array" || normalizedTypeName == "vector" ||
           normalizedTypeName == "soa" || isKeyValueSurfaceTypeName(normalizedTypeName)) &&
          !exprBinding.typeTemplateArg.empty()) {
        exprKind = ReturnKind::Array;
      } else {
        exprKind = returnKindForTypeName(bindingTypeText(exprBinding));
      }
      if (exprKind == ReturnKind::Array) {
        exprStructPath =
            resolveStructTypePath(exprBinding.typeName, def.namespacePrefix, state_.structNames);
      }
      if (exprKind != ReturnKind::Unknown) {
        diagnostics_.error().clear();
      }
    }
  }
  if (exprKind == ReturnKind::Unknown) {
    if (valueExpr != nullptr) {
      if (const auto pendingPath = nameResolver_.builtinSoaDirectPendingHelperPath(
              *valueExpr, defParams, activeLocals)) {
        std::string pendingFieldName;
        if (splitSoaFieldViewHelperPath(*pendingPath, &pendingFieldName)) {
          return failInferDefinitionDiagnostic("field-view escapes via return");
        }
        return failInferDefinitionDiagnostic(
            soaUnavailableMethodDiagnostic(*pendingPath));
      }
    }
    if (deferUnknownReturnInferenceErrors_) {
      const bool shouldDeferExplicitKeyValueAliasDiagnostic =
          valueExpr != nullptr &&
          containsDeferredKeyValueAliasInference(
              *valueExpr, containsDeferredKeyValueAliasInference);
      if (!diagnostics_.error().empty() && !shouldDeferExplicitKeyValueAliasDiagnostic) {
        return false;
      }
      state.sawUnresolvedReturnDependency = true;
      return true;
    }
    return failInferDefinitionDiagnostic("unable to infer return type on " +
                                         def.fullPath);
  }
  if (state.inferred == ReturnKind::Unknown) {
    state.inferred = exprKind;
    if (!exprStructPath.empty()) {
      state.inferredStructPath = exprStructPath;
    }
    if (hasExprBinding) {
      state.inferredBinding = exprBinding;
      state.hasInferredBinding = true;
    }
    return true;
  }
  if (state.inferred != exprKind) {
    return failInferDefinitionDiagnostic("conflicting return types on " +
                                         def.fullPath);
  }
  if (state.inferred == ReturnKind::Array) {
    if (!exprStructPath.empty()) {
      if (state.inferredStructPath.empty()) {
        state.inferredStructPath = exprStructPath;
      } else if (state.inferredStructPath != exprStructPath) {
        return failInferDefinitionDiagnostic("conflicting return types on " +
                                             def.fullPath);
      }
    } else if (!state.inferredStructPath.empty()) {
      return failInferDefinitionDiagnostic("conflicting return types on " +
                                           def.fullPath);
    }
  }
  if (hasExprBinding) {
    if (!state.hasInferredBinding) {
      state.inferredBinding = exprBinding;
      state.hasInferredBinding = true;
    } else if (normalizedBindingTypeText(state.inferredBinding) !=
               normalizedBindingTypeText(exprBinding)) {
      return failInferDefinitionDiagnostic("conflicting return types on " +
                                           def.fullPath);
    }
  }
  return true;
}

bool TypeCheckerInference::inferDefinitionStatementReturns(
    const Definition &def,
    const std::vector<ParameterInfo> &defParams,
    const Expr &stmt,
    std::unordered_map<std::string, BindingInfo> &activeLocals,
    DefinitionReturnInferenceState &state) {
  auto failInferDefinitionStatementDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(stmt, std::move(message));
  };
  if (stmt.isBinding) {
    if (isCompileTimeTypeBinding(stmt)) {
      return true;
    }
    BindingInfo info;
    std::optional<std::string> restrictType;
    if (state_.structNames.count(def.fullPath) > 0) {
      if (!resolveStructFieldBinding(def, stmt, info)) {
        return false;
      }
      insertLocalBinding(activeLocals, stmt.name(), std::move(info));
      return true;
    }
    const std::string bindingLookupNamespace =
        !def.fullPath.empty() ? def.fullPath : def.namespacePrefix;
    if (!parseBindingInfo(stmt,
                          bindingLookupNamespace,
                          state_.structNames,
                          nameResolver_.importAliases(),
                          info,
                          restrictType,
                          diagnostics_.error(),
                          &state_.sumNames,
                          nullptr,
                          /*allowCapabilityArg=*/true)) {
      return false;
    }
    const bool hasExplicitType = hasExplicitBindingTypeTransform(stmt);
    const bool explicitAutoType = hasExplicitType && normalizeBindingTypeName(info.typeName) == "auto";
    if (stmt.args().size() == 1 && (!hasExplicitType || explicitAutoType)) {
      (void)inferBindingTypeFromInitializer(
          stmt.args().front(), defParams, activeLocals, info, &stmt);
    }
    if (restrictType.has_value()) {
      const bool hasTemplate = !info.typeTemplateArg.empty();
      if (!restrictMatchesBinding(*restrictType,
                                  info.typeName,
                                  info.typeTemplateArg,
                                  hasTemplate,
                                  bindingLookupNamespace)) {
        return failInferDefinitionStatementDiagnostic(
            "restrict type does not match binding type");
      }
    }
    insertLocalBinding(activeLocals, stmt.name(), std::move(info));
    return true;
  }
  if (isReturnCall(stmt)) {
    const Expr *returnValue = stmt.args().empty() ? nullptr : &stmt.args().front();
    return recordDefinitionInferredReturn(def, returnValue, defParams, activeLocals, state);
  }
  if (isMatchCall(stmt)) {
    Expr expanded;
    if (!lowerMatchToIf(stmt, expanded, diagnostics_.error())) {
      return false;
    }
    return inferDefinitionStatementReturns(def, defParams, expanded, activeLocals, state);
  }
  auto inferStatementBody = [&](const std::vector<Expr> &body,
                                std::unordered_map<std::string, BindingInfo> &bodyLocals) {
    LocalBindingScope bodyScope(state_, bodyLocals);
    for (const auto &bodyExpr : body) {
      if (!inferDefinitionStatementReturns(def, defParams, bodyExpr, bodyLocals, state)) {
        return false;
      }
    }
    return true;
  };
  if (isIfCall(stmt) && stmt.args().size() == 3) {
    {
      LocalBindingScope thenScope(state_, activeLocals);
      if (!inferStatementBody(stmt.args()[1].bodyArguments(), activeLocals)) {
        return false;
      }
    }
    {
      LocalBindingScope elseScope(state_, activeLocals);
      return inferStatementBody(stmt.args()[2].bodyArguments(), activeLocals);
    }
  }
  if (isLoopCall(stmt) && stmt.args().size() == 2) {
    LocalBindingScope loopScope(state_, activeLocals);
    return inferStatementBody(stmt.args()[1].bodyArguments(), activeLocals);
  }
  if (isWhileCall(stmt) && stmt.args().size() == 2) {
    LocalBindingScope whileScope(state_, activeLocals);
    return inferStatementBody(stmt.args()[1].bodyArguments(), activeLocals);
  }
  if (isForCall(stmt) && stmt.args().size() == 4) {
    LocalBindingScope loopScope(state_, activeLocals);
    if (!inferDefinitionStatementReturns(def, defParams, stmt.args()[0], activeLocals, state)) {
      return false;
    }
    if (stmt.args()[1].isBinding &&
        !inferDefinitionStatementReturns(def, defParams, stmt.args()[1], activeLocals, state)) {
      return false;
    }
    if (!inferDefinitionStatementReturns(def, defParams, stmt.args()[2], activeLocals, state)) {
      return false;
    }
    return inferStatementBody(stmt.args()[3].bodyArguments(), activeLocals);
  }
  if (isRepeatCall(stmt)) {
    LocalBindingScope repeatScope(state_, activeLocals);
    return inferStatementBody(stmt.bodyArguments(), activeLocals);
  }
  if (isBlockCall(stmt) && stmt.hasBodyArguments) {
    LocalBindingScope blockScope(state_, activeLocals);
    return inferStatementBody(stmt.bodyArguments(), activeLocals);
  }
  return true;
}

bool TypeCheckerInference::inferDefinitionReturnKind(const Definition &def) {
  auto failInferDefinitionDiagnostic = [&](std::string message) -> bool {
    if (!diagnostics_.error().empty()) {
      return false;
    }
    return diagnostics_.failDefinitionDiagnostic(def, std::move(message));
  };
  auto kindIt = state_.returnKinds.find(def.fullPath);
  if (kindIt == state_.returnKinds.end()) {
    return false;
  }
  bool hasReturnTransform = false;
  bool hasReturnAuto = false;
  for (const auto &transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    hasReturnTransform = true;
    if (transform.templateArgs.front() == "auto") {
      hasReturnAuto = true;
    }
  }
  if (kindIt->second != ReturnKind::Unknown) {
    return true;
  }
  if (!inferenceStack_.insert(def.fullPath).second) {
    return failInferDefinitionDiagnostic(
        "return type inference requires explicit annotation on " +
        def.fullPath);
  }
  DefinitionReturnInferenceState inferenceState;
  bool sawExplicitReturnStmt = false;
  size_t implicitReturnStmtIndex = def.statements.size();
  const auto &defParams = state_.paramsByDef[def.fullPath];
  std::unordered_map<std::string, BindingInfo> locals;
  for (size_t stmtIndex = 0; stmtIndex < def.statements.size(); ++stmtIndex) {
    if (isReturnCall(def.statements[stmtIndex])) {
      sawExplicitReturnStmt = true;
      break;
    }
    if (!def.statements[stmtIndex].isBinding) {
      implicitReturnStmtIndex = stmtIndex;
    }
  }
  for (size_t stmtIndex = 0; stmtIndex < def.statements.size(); ++stmtIndex) {
    const Expr &stmt = def.statements[stmtIndex];
    if (!inferDefinitionStatementReturns(def, defParams, stmt, locals, inferenceState)) {
      return false;
    }
    if (hasReturnTransform && hasReturnAuto && !sawExplicitReturnStmt &&
        stmtIndex == implicitReturnStmtIndex && !inferenceState.sawReturn) {
      if (!recordDefinitionInferredReturn(def, &stmt, defParams, locals, inferenceState)) {
        return false;
      }
    }
  }
  if (def.returnExpr.has_value()) {
    if (!recordDefinitionInferredReturn(def, &*def.returnExpr, defParams, locals, inferenceState)) {
      return false;
    }
  }
  if (!inferenceState.sawReturn) {
    if (hasReturnTransform && hasReturnAuto) {
      return failInferDefinitionDiagnostic("unable to infer return type on " +
                                           def.fullPath);
    }
    kindIt->second = ReturnKind::Void;
    state_.returnBindings.erase(def.fullPath);
  } else if (inferenceState.inferred == ReturnKind::Unknown) {
    return failInferDefinitionDiagnostic("unable to infer return type on " +
                                         def.fullPath);
  } else {
    kindIt->second = inferenceState.inferred;
    if (inferenceState.hasInferredBinding) {
      state_.returnBindings[def.fullPath] = inferenceState.inferredBinding;
    } else {
      state_.returnBindings.erase(def.fullPath);
    }
  }
  if (!inferenceState.inferredStructPath.empty()) {
    state_.returnStructs[def.fullPath] = inferenceState.inferredStructPath;
  }
  inferenceStack_.erase(def.fullPath);
  return true;
}

} // namespace primec::semantics
