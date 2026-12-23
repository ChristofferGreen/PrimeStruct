// Per-family semantic-product fact snapshots (types, bindings, array extents, returns, queries).
#include "typecheck/TypeChecker.h"
#include "primec/support/CompileContext.h"
#include "typecheck/NameResolver.h"
#include "product/SemanticsValidatorSnapshotHelpers.h"
#include "product/SemanticsValidatorPublicationFactTraits.h"

namespace primec::semantics {
using namespace snapshot_detail;

void TypeChecker::ensureOnErrorSnapshotFactCache() const {
  if (onErrorSnapshotFactCacheValid_) {
    return;
  }

  onErrorSnapshotCache_.clear();
  if (mergedWorkerPublicationFactsValid_) {
    onErrorSnapshotCache_ = mergedWorkerPublicationFacts_.onErrorFacts;
  } else {
    onErrorSnapshotCache_.reserve(state_.program.definitions.size());
    collectOnErrorSnapshotEntriesForStableRange(
        0,
        state_.validationPlan->definitionPrepass.declarationsInStableOrder.size(),
        onErrorSnapshotCache_);
  }
  sortCollectedOnErrorSnapshots(onErrorSnapshotCache_);
  onErrorSnapshotFactCacheValid_ = true;
}

std::vector<TypeMetadataSnapshotEntry> TypeChecker::typeMetadataSnapshotForSemanticProduct() const {
  if (CompileContext::current().onlyValidateDefinitions != nullptr) {
    return {};
  }
  std::vector<TypeMetadataSnapshotEntry> entries;
  entries.reserve(state_.program.definitions.size());

  for (const auto &def : state_.program.definitions) {
    const std::string category = typeMetadataCategoryForSnapshot(def);
    if (category.empty()) {
      continue;
    }

    bool hasNoPadding = false;
    bool hasPlatformIndependentPadding = false;
    for (const auto &transform : def.transforms) {
      if (transform.name == "no_padding") {
        hasNoPadding = true;
      } else if (transform.name == "platform_independent_padding") {
        hasPlatformIndependentPadding = true;
      }
    }

    uint32_t explicitAlignmentBytes = 0;
    const bool hasExplicitAlignment =
        explicitAlignmentBytesForSnapshot(def.transforms, explicitAlignmentBytes);

    size_t fieldCount = 0;
    size_t enumValueCount = 0;
    if (category == "enum") {
      enumValueCount = def.statements.size();
    } else if (category == "sum") {
      fieldCount = def.sumVariants.size();
    } else {
      for (const auto &stmt : def.statements) {
        if (stmt.isBinding && !isCompileTimeTypeBinding(stmt) && !isStaticFieldStatement(stmt)) {
          ++fieldCount;
        }
      }
    }

    entries.push_back(TypeMetadataSnapshotEntry{
        def.fullPath,
        category,
        state_.publicDefinitions.count(def.fullPath) > 0,
        hasNoPadding,
        hasPlatformIndependentPadding,
        hasExplicitAlignment,
        explicitAlignmentBytes,
        fieldCount,
        enumValueCount,
        def.sourceLine,
        def.sourceColumn,
        def.semanticNodeId,
    });
  }

  sortSnapshotEntries<TypeMetadataFactTraits>(entries);
  return entries;
}

std::vector<StructFieldMetadataSnapshotEntry>
TypeChecker::structFieldMetadataSnapshotForSemanticProduct() {
  if (CompileContext::current().onlyValidateDefinitions != nullptr) {
    return {};
  }
  std::vector<StructFieldMetadataSnapshotEntry> entries;

  auto withPreservedError = [&](const std::function<bool()> &fn) {
    return diagnostics_.runWithPreservedDiagnostic(fn);
  };

  for (const auto &def : state_.program.definitions) {
    const std::string category = typeMetadataCategoryForSnapshot(def);
    if (category.empty() || category == "enum" || category == "sum") {
      continue;
    }

    size_t fieldIndex = 0;
    for (const auto &stmt : def.statements) {
      if (!stmt.isBinding || isStaticFieldStatement(stmt) || isCompileTimeTypeBinding(stmt)) {
        continue;
      }

      BindingInfo binding;
      if (!withPreservedError(
              [&]() { return inference_.resolveStructFieldBinding(def, stmt, binding); })) {
        continue;
      }

      entries.push_back(StructFieldMetadataSnapshotEntry{
          def.fullPath,
          stmt.name(),
          fieldIndex,
          stmt.sourceLine,
          stmt.sourceColumn,
          std::move(binding),
          stmt.semanticNodeId,
      });
      ++fieldIndex;
    }
  }

  sortSnapshotEntries<StructFieldMetadataFactTraits>(entries);
  return entries;
}

std::vector<SumTypeMetadataSnapshotEntry>
TypeChecker::sumTypeMetadataSnapshotForSemanticProduct() const {
  if (CompileContext::current().onlyValidateDefinitions != nullptr) {
    return {};
  }
  std::vector<SumTypeMetadataSnapshotEntry> entries;
  entries.reserve(state_.program.definitions.size());

  for (const auto &def : state_.program.definitions) {
    if (!hasSumTransformSnapshot(def)) {
      continue;
    }
    entries.push_back(SumTypeMetadataSnapshotEntry{
        def.fullPath,
        state_.publicDefinitions.count(def.fullPath) > 0,
        "u32",
        "inline_max_payload",
        def.sumVariants.size(),
        def.sourceLine,
        def.sourceColumn,
        def.semanticNodeId,
    });
  }

  sortSnapshotEntries<SumTypeMetadataFactTraits>(entries);
  return entries;
}

std::vector<SumVariantMetadataSnapshotEntry>
TypeChecker::sumVariantMetadataSnapshotForSemanticProduct() const {
  if (CompileContext::current().onlyValidateDefinitions != nullptr) {
    return {};
  }
  std::vector<SumVariantMetadataSnapshotEntry> entries;
  for (const auto &def : state_.program.definitions) {
    if (!hasSumTransformSnapshot(def)) {
      continue;
    }
    entries.reserve(entries.size() + def.sumVariants.size());
    for (const auto &variant : def.sumVariants) {
      uint64_t semanticNodeId = variant.semanticNodeId;
      int sourceLine = variant.sourceLine;
      int sourceColumn = variant.sourceColumn;
      for (const auto &stmt : def.statements) {
        if (!stmt.isBinding || stmt.name() != variant.name) {
          continue;
        }
        semanticNodeId = stmt.semanticNodeId;
        sourceLine = stmt.sourceLine;
        sourceColumn = stmt.sourceColumn;
        break;
      }
      entries.push_back(SumVariantMetadataSnapshotEntry{
          def.fullPath,
          variant.name,
          variant.variantIndex,
          static_cast<uint32_t>(variant.variantIndex),
          variant.hasPayload,
          variant.payloadTypeText,
          sourceLine,
          sourceColumn,
          semanticNodeId,
      });
    }
  }

  sortSnapshotEntries<SumVariantMetadataFactTraits>(entries);
  return entries;
}

std::vector<BindingFactSnapshotEntry> TypeChecker::bindingFactSnapshotForSemanticProduct() {
  using ActiveLocalBindings = std::unordered_map<std::string, BindingInfo>;

  std::vector<BindingFactSnapshotEntry> entries;

  for (const auto &def : state_.program.definitions) {
    const auto paramsIt = state_.paramsByDef.find(def.fullPath);
    if (paramsIt == state_.paramsByDef.end()) {
      continue;
    }
    const auto &defParams = paramsIt->second;
    const size_t syntheticLeadingParamCount =
        (defParams.size() > def.parameters.size() && !defParams.empty() &&
         defParams.front().name == "this")
            ? (defParams.size() - def.parameters.size())
            : 0;
    const size_t paramCount =
        std::min(def.parameters.size(),
                 defParams.size() - std::min(defParams.size(), syntheticLeadingParamCount));
    for (size_t i = 0; i < paramCount; ++i) {
      entries.push_back(BindingFactSnapshotEntry{
          def.fullPath,
          "parameter",
          defParams[syntheticLeadingParamCount + i].name,
          {},
          def.parameters[i].sourceLine,
          def.parameters[i].sourceColumn,
          defParams[syntheticLeadingParamCount + i].binding,
          def.parameters[i].semanticNodeId,
      });
    }
  }

  auto withPreservedError = [&](const std::function<bool()> &fn) {
    return diagnostics_.runWithPreservedDiagnostic(fn);
  };

  auto inferBindingForLocals = [&](const Definition &def,
                                   const std::vector<ParameterInfo> &defParams,
                                   const ActiveLocalBindings &activeLocals,
                                   const Expr &bindingExpr,
                                   BindingInfo &bindingOut) {
    const std::string namespacePrefix =
        bindingExpr.namespacePrefix().empty() ? def.fullPath : bindingExpr.namespacePrefix();
    std::optional<std::string> restrictType;
    if (!withPreservedError([&]() {
          return parseBindingInfo(bindingExpr,
                                  namespacePrefix,
                                  state_.structNames,
                                  nameResolver_.importAliases(),
                                  bindingOut,
                                  restrictType,
                                  diagnostics_.error(),
                                  &state_.sumNames,
                                  nullptr,
                                  /*allowCapabilityArg=*/true);
        })) {
      return false;
    }
    const bool hasExplicitType = hasExplicitBindingTypeTransform(bindingExpr);
    const bool explicitAutoType =
        hasExplicitType && normalizeBindingTypeName(bindingOut.typeName) == "auto";
    if (bindingExpr.args().size() == 1 && (!hasExplicitType || explicitAutoType)) {
      BindingInfo inferred = bindingOut;
      if (withPreservedError([&]() {
            return inference_.inferBindingTypeFromInitializer(
                bindingExpr.args().front(), defParams, activeLocals, inferred, &bindingExpr);
          })) {
        bindingOut = std::move(inferred);
      }
    }
    if (bindingOut.typeTemplateArg.empty()) {
      const std::string resolvedStructType =
          resolveStructTypePath(bindingOut.typeName, namespacePrefix, state_.structNames);
      if (!resolvedStructType.empty()) {
        bindingOut.typeName = resolvedStructType;
      }
    }
    if (!restrictType.has_value()) {
      return true;
    }
    const bool hasTemplate = !bindingOut.typeTemplateArg.empty();
    return restrictMatchesBinding(*restrictType,
                                  bindingOut.typeName,
                                  bindingOut.typeTemplateArg,
                                  hasTemplate,
                                  namespacePrefix);
  };

  std::function<void(const Definition &,
                     const std::vector<ParameterInfo> &,
                     const Expr &,
                     ActiveLocalBindings &,
                     LocalBindingScope &)>
      visitExpr;
  std::function<void(const Definition &,
                     const std::vector<ParameterInfo> &,
                     const std::vector<Expr> &,
                     ActiveLocalBindings &,
                     LocalBindingScope &)>
      visitExprSequence;

  visitExprSequence = [&](const Definition &def,
                          const std::vector<ParameterInfo> &defParams,
                          const std::vector<Expr> &exprs,
                          ActiveLocalBindings &activeLocals,
                          LocalBindingScope &scope) {
    for (const auto &expr : exprs) {
      visitExpr(def, defParams, expr, activeLocals, scope);
    }
  };

  visitExpr = [&](const Definition &def,
                  const std::vector<ParameterInfo> &defParams,
                  const Expr &expr,
                  ActiveLocalBindings &activeLocals,
                  LocalBindingScope &scope) {
    (void)scope;
    if (expr.isBinding) {
      for (const auto &arg : expr.args()) {
        LocalBindingScope argScope(state_, activeLocals);
        visitExpr(def, defParams, arg, activeLocals, argScope);
      }
      if (!expr.bodyArguments().empty()) {
        LocalBindingScope bodyScope(state_, activeLocals);
        visitExprSequence(def, defParams, expr.bodyArguments(), activeLocals, bodyScope);
      }

      BindingInfo binding;
      if (inferBindingForLocals(def, defParams, activeLocals, expr, binding)) {
        entries.push_back(BindingFactSnapshotEntry{
            def.fullPath,
            "local",
            expr.name(),
            {},
            expr.sourceLine,
            expr.sourceColumn,
            binding,
            expr.semanticNodeId,
        });
        inference_.insertLocalBinding(activeLocals, expr.name(), std::move(binding));
      }
      return;
    }

    if (expr.kind() == Expr::Kind::Name && expr.semanticNodeId != 0) {
      if (const BindingInfo *binding = findBinding(defParams, activeLocals, expr.name());
          binding != nullptr) {
        const bool isLocal = activeLocals.find(expr.name()) != activeLocals.end();
        entries.push_back(BindingFactSnapshotEntry{
            def.fullPath,
            isLocal ? "local-reference" : "parameter-reference",
            expr.name(),
            fallbackSnapshotBindingResolvedPath(def.fullPath, expr.name()),
            expr.sourceLine,
            expr.sourceColumn,
            *binding,
            expr.semanticNodeId,
        });
      }
      return;
    }

    if (expr.kind() == Expr::Kind::Call) {
      CallSnapshotData callData;
      if (inference_.inferCallSnapshotData(defParams, activeLocals, expr, callData) &&
          !callData.binding.typeName.empty()) {
        entries.push_back(BindingFactSnapshotEntry{
            def.fullPath,
            "temporary",
            expr.name(),
            std::move(callData.resolvedPath),
            expr.sourceLine,
            expr.sourceColumn,
            std::move(callData.binding),
            expr.semanticNodeId,
        });
      }
    }

    for (const auto &arg : expr.args()) {
      LocalBindingScope argScope(state_, activeLocals);
      visitExpr(def, defParams, arg, activeLocals, argScope);
    }
    if (isPickCall(expr) && !expr.bodyArguments().empty()) {
      // Each arm sees its own payload binding, as the arm's validation does.
      std::vector<std::pair<std::string, BindingInfo>> payloadBindings;
      withPreservedError([&]() {
        payloadBindings = exprs_.pickArmPayloadBindings(
            expr,
            defParams,
            activeLocals,
            expr.namespacePrefix().empty() ? def.namespacePrefix : expr.namespacePrefix());
        return true;
      });
      for (size_t armIndex = 0; armIndex < expr.bodyArguments().size(); ++armIndex) {
        LocalBindingScope armScope(state_, activeLocals);
        if (armIndex < payloadBindings.size() && !payloadBindings[armIndex].first.empty()) {
          inference_.insertLocalBinding(activeLocals,
                                        payloadBindings[armIndex].first,
                                        std::move(payloadBindings[armIndex].second));
        }
        visitExpr(def, defParams, expr.bodyArguments()[armIndex], activeLocals, armScope);
      }
      return;
    }
    if (!expr.bodyArguments().empty()) {
      LocalBindingScope bodyScope(state_, activeLocals);
      visitExprSequence(def, defParams, expr.bodyArguments(), activeLocals, bodyScope);
    }
  };

  auto resetSnapshotInferenceCaches = [&]() {
    nameResolver_.resetCallTargetResolutionScratch();
    inference_.resetDefinitionCaches();
    state_.localBindingMemoRevisionByIdentity.clear();
    state_.localBindingMemoRevisionByIdentity.rehash(0);
  };

  const auto *onlyDefs = CompileContext::current().onlyValidateDefinitions;
  for (const auto &def : state_.program.definitions) {
    if (onlyDefs != nullptr && onlyDefs->count(def.fullPath) == 0) {
      continue;
    }
    SemanticDiagnostics::DefinitionContextScope definitionScope(diagnostics_, def);
    ValidationStateScope validationStateScope(state_.currentValidationState,
                                              inference_.buildDefinitionValidationState(def));
    const auto paramsIt = state_.paramsByDef.find(def.fullPath);
    if (paramsIt == state_.paramsByDef.end()) {
      resetSnapshotInferenceCaches();
      continue;
    }
    const auto &defParams = paramsIt->second;

    ActiveLocalBindings definitionLocals;
    LocalBindingScope definitionScopeLocals(state_, definitionLocals);
    visitExprSequence(def, defParams, def.statements, definitionLocals, definitionScopeLocals);
    if (def.returnExpr.has_value()) {
      LocalBindingScope returnScope(state_, definitionLocals);
      visitExpr(def, defParams, *def.returnExpr, definitionLocals, returnScope);
    }
    resetSnapshotInferenceCaches();
  }

  sortSnapshotEntries<BindingFactTraits>(entries);
  return entries;
}

std::vector<ArrayExtentFactSnapshotEntry> TypeChecker::arrayExtentFactSnapshotForSemanticProduct() {
  if (CompileContext::current().onlyValidateDefinitions != nullptr) {
    return {};
  }
  std::vector<ArrayExtentFactSnapshotEntry> entries;
  std::unordered_map<std::string, std::size_t> staticExtentsByResolvedPath;
  std::unordered_map<std::string, std::string> extentExpressionsByResolvedPath;

  for (const auto &def : state_.program.definitions) {
    collectStaticArrayExtentsForBindings(
        def.fullPath, def.statements, staticExtentsByResolvedPath, extentExpressionsByResolvedPath);
  }

  auto resolvedPathForBindingEntry = [](const BindingFactSnapshotEntry &entry) {
    return entry.resolvedPath.empty()
               ? fallbackSnapshotBindingResolvedPath(entry.scopePath, entry.name)
               : entry.resolvedPath;
  };

  for (const auto &bindingEntry : bindingFactSnapshotForSemanticProduct()) {
    SnapshotArrayExtentShape shape;
    if (!classifySnapshotArrayExtentBinding(bindingEntry.binding, shape)) {
      continue;
    }

    std::string siteKind;
    if (bindingEntry.siteKind == "local" && !shape.isReference) {
      siteKind = "local-value";
    } else if (bindingEntry.siteKind == "parameter" && shape.isReference) {
      siteKind = "parameter-reference";
    } else if (bindingEntry.siteKind == "parameter" && !shape.isReference) {
      siteKind = "parameter-value";
    } else {
      continue;
    }

    const std::string resolvedPath = resolvedPathForBindingEntry(bindingEntry);
    ArrayExtentFactSnapshotEntry entry;
    entry.scopePath = bindingEntry.scopePath;
    entry.siteKind = std::move(siteKind);
    entry.targetName = bindingEntry.name;
    entry.targetResolvedPath = resolvedPath;
    entry.binding = bindingEntry.binding;
    entry.elementTypeText = shape.elementTypeText;
    if (const auto extentExpression = extentExpressionsByResolvedPath.find(resolvedPath);
        extentExpression != extentExpressionsByResolvedPath.end()) {
      entry.extentExpression = extentExpression->second;
    } else {
      entry.extentExpression = "count(" + bindingEntry.name + ")";
    }
    entry.isReference = shape.isReference;
    if (const auto staticExtent = staticExtentsByResolvedPath.find(resolvedPath);
        staticExtent != staticExtentsByResolvedPath.end()) {
      entry.hasStaticExtent = true;
      entry.staticExtent = staticExtent->second;
    }
    entry.sourceLine = bindingEntry.sourceLine;
    entry.sourceColumn = bindingEntry.sourceColumn;
    entry.semanticNodeId = bindingEntry.semanticNodeId;
    entry.targetSemanticNodeId = bindingEntry.semanticNodeId;
    entries.push_back(std::move(entry));
  }

  forEachLocalAwareSnapshotCall(
      [&](const Definition &def,
          const std::vector<ParameterInfo> &defParams,
          const Expr &expr,
          const std::unordered_map<std::string, BindingInfo> &activeLocals) {
        const Expr *target = arrayExtentCountTarget(expr);
        if (target == nullptr || target->kind() != Expr::Kind::Name) {
          return;
        }
        const BindingInfo *targetBinding = findBinding(defParams, activeLocals, target->name());
        if (targetBinding == nullptr) {
          return;
        }
        SnapshotArrayExtentShape shape;
        if (!classifySnapshotArrayExtentBinding(*targetBinding, shape)) {
          return;
        }

        const std::string resolvedPath =
            fallbackSnapshotBindingResolvedPath(def.fullPath, target->name());
        ArrayExtentFactSnapshotEntry entry;
        entry.scopePath = def.fullPath;
        entry.siteKind = "count-expression";
        entry.targetName = target->name();
        entry.targetResolvedPath = resolvedPath;
        entry.binding = *targetBinding;
        entry.elementTypeText = shape.elementTypeText;
        entry.extentExpression = "count(" + target->name() + ")";
        entry.isReference = shape.isReference;
        if (const auto staticExtent = staticExtentsByResolvedPath.find(resolvedPath);
            staticExtent != staticExtentsByResolvedPath.end()) {
          entry.hasStaticExtent = true;
          entry.staticExtent = staticExtent->second;
        }
        entry.sourceLine = expr.sourceLine;
        entry.sourceColumn = expr.sourceColumn;
        entry.semanticNodeId = expr.semanticNodeId;
        entry.targetSemanticNodeId = target->semanticNodeId;
        entries.push_back(std::move(entry));
      });

  sortSnapshotEntries<ArrayExtentFactTraits>(entries);
  return entries;
}

std::vector<ReturnFactSnapshotEntry> TypeChecker::returnFactSnapshotForSemanticProduct() {
  if (CompileContext::current().onlyValidateDefinitions != nullptr) {
    return {};
  }
  std::vector<ReturnFactSnapshotEntry> entries;
  entries.reserve(state_.program.definitions.size());

  auto withPreservedError = [&](const std::function<bool()> &fn) {
    return diagnostics_.runWithPreservedDiagnostic(fn);
  };

  for (const auto &definition : state_.program.definitions) {
    const auto kindIt = state_.returnKinds.find(definition.fullPath);
    if (kindIt == state_.returnKinds.end()) {
      continue;
    }
    ReturnFactSnapshotEntry entry;
    entry.definitionPath = definition.fullPath;
    entry.kind = kindIt->second;
    entry.sourceLine = definition.returnExpr.has_value() ? definition.returnExpr->sourceLine
                                                         : definition.sourceLine;
    entry.sourceColumn = definition.returnExpr.has_value() ? definition.returnExpr->sourceColumn
                                                           : definition.sourceColumn;
    entry.semanticNodeId = definition.semanticNodeId;
    if (const auto structIt = state_.returnStructs.find(definition.fullPath);
        structIt != state_.returnStructs.end()) {
      entry.structPath = structIt->second;
    }
    if (const auto bindingIt = state_.returnBindings.find(definition.fullPath);
        bindingIt != state_.returnBindings.end()) {
      entry.binding = bindingIt->second;
    }
    if (entry.binding.typeName.empty()) {
      BindingInfo inferredBinding;
      if (withPreservedError([&]() {
            return inference_.inferDefinitionReturnBinding(definition, inferredBinding);
          })) {
        entry.binding = std::move(inferredBinding);
      }
    }
    if (entry.binding.typeName.empty()) {
      if (entry.kind == ReturnKind::Array && !entry.structPath.empty()) {
        entry.binding.typeName = entry.structPath;
      } else if (entry.kind == ReturnKind::Void) {
        entry.binding.typeName = "void";
      } else if (entry.kind != ReturnKind::Unknown) {
        entry.binding.typeName = typeNameForReturnKind(entry.kind);
      }
    }
    entries.push_back(std::move(entry));
  }
  sortSnapshotEntries<ReturnFactTraits>(entries);
  return entries;
}

std::vector<LocalAutoBindingSnapshotEntry>
TypeChecker::localAutoFactSnapshotForSemanticProduct() const {
  return localAutoBindingSnapshotForTesting();
}

std::vector<QueryFactSnapshotEntry> TypeChecker::queryFactSnapshotForSemanticProduct() {
  if (CompileContext::current().onlyValidateDefinitions != nullptr) {
    return {};
  }
  ensureQuerySnapshotFactCaches();
  queryFactSnapshotCacheValid_ = false;
  return std::exchange(queryFactSnapshotCache_, {});
}

std::vector<TryValueSnapshotEntry> TypeChecker::tryFactSnapshotForSemanticProduct() {
  if (CompileContext::current().onlyValidateDefinitions != nullptr) {
    return {};
  }
  ensureCallAndTrySnapshotFactCaches(true, false);
  tryValueSnapshotCacheValid_ = false;
  return std::exchange(tryValueSnapshotCache_, {});
}

std::vector<OnErrorSnapshotEntry> TypeChecker::onErrorFactSnapshotForSemanticProduct() {
  if (CompileContext::current().onlyValidateDefinitions != nullptr) {
    return {};
  }
  ensureOnErrorSnapshotFactCache();
  onErrorSnapshotFactCacheValid_ = false;
  return std::exchange(onErrorSnapshotCache_, {});
}

} // namespace primec::semantics
