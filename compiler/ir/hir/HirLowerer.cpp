#include "primec/hir/HirLowerer.h"

#include "HirLowererInternal.h"
#include "primec/hir/HirContractClauses.h"
#include "primec/semantics/ImportedDefinitions.h"
#include "primec/support/CallNames.h"
#include "primec/support/TypeText.h"

#include <algorithm>
#include <cctype>

namespace primec {
namespace {

using namespace hir_detail;

std::string stripSpecializationSuffix(std::string_view path) {
  const size_t lastSlash = path.find_last_of('/');
  const size_t searchStart = (lastSlash == std::string_view::npos) ? 0 : lastSlash + 1;
  const size_t ovPos = path.find("__ov", searchStart);
  const size_t tPos = path.find("__t", searchStart);
  size_t cut = std::string_view::npos;
  if (ovPos != std::string_view::npos) {
    cut = ovPos;
  }
  if (tPos != std::string_view::npos && (cut == std::string_view::npos || tPos < cut)) {
    cut = tPos;
  }
  if (cut == std::string_view::npos) {
    return {};
  }
  return std::string(path.substr(0, cut));
}

HirStructCategory classifyStructCategory(const Definition &def,
                                         const SemanticProgram &semanticProgram) {
  if (const SemanticProgramTypeMetadata *meta =
          semanticProgramLookupTypeMetadata(semanticProgram, def.fullPath);
      meta != nullptr) {
    if (meta->category == "enum") {
      return HirStructCategory::Enum;
    }
    if (meta->category == "sum") {
      return HirStructCategory::Sum;
    }
    if (meta->category == "pod") {
      return HirStructCategory::Pod;
    }
    if (meta->category == "handle") {
      return HirStructCategory::Handle;
    }
    if (meta->category == "gpu_lane") {
      return HirStructCategory::GpuLane;
    }
    return HirStructCategory::Struct;
  }
  if (!def.sumVariants.empty() || hasTransformNamed(def.transforms, "sum")) {
    return HirStructCategory::Sum;
  }
  if (hasTransformNamed(def.transforms, "enum")) {
    return HirStructCategory::Enum;
  }
  if (hasTransformNamed(def.transforms, "pod")) {
    return HirStructCategory::Pod;
  }
  if (hasTransformNamed(def.transforms, "handle")) {
    return HirStructCategory::Handle;
  }
  if (hasTransformNamed(def.transforms, "gpu_lane")) {
    return HirStructCategory::GpuLane;
  }
  return HirStructCategory::Struct;
}

std::string extractOwnerStructPath(const Definition &def,
                                   const std::unordered_set<std::string> &structPaths) {
  const size_t slash = def.fullPath.find_last_of('/');
  if (slash == std::string::npos || slash == 0) {
    return {};
  }
  const std::string parent = def.fullPath.substr(0, slash);
  return structPaths.count(parent) > 0 ? parent : std::string{};
}

void buildSemanticFactLookups(const SemanticProgram &sp, SemanticFactLookup &out) {
  out.bindingByExprId.reserve(sp.bindingFacts.size());
  for (const auto &entry : sp.bindingFacts) {
    if (entry.semanticNodeId != 0) {
      out.bindingByExprId.insert_or_assign(entry.semanticNodeId, &entry);
    }
  }
  out.localAutoByExprId.reserve(sp.localAutoFacts.size());
  for (const auto &entry : sp.localAutoFacts) {
    if (entry.semanticNodeId != 0) {
      out.localAutoByExprId.insert_or_assign(entry.semanticNodeId, &entry);
    }
  }
  out.queryByExprId.reserve(sp.queryFacts.size());
  for (const auto &entry : sp.queryFacts) {
    if (entry.semanticNodeId != 0) {
      out.queryByExprId.insert_or_assign(entry.semanticNodeId, &entry);
    }
  }
  out.tryByExprId.reserve(sp.tryFacts.size());
  for (const auto &entry : sp.tryFacts) {
    if (entry.semanticNodeId != 0) {
      out.tryByExprId.insert_or_assign(entry.semanticNodeId, &entry);
    }
  }
  out.collectionByExprId.reserve(sp.collectionSpecializations.size());
  for (const auto &entry : sp.collectionSpecializations) {
    if (entry.semanticNodeId != 0) {
      out.collectionByExprId.insert_or_assign(entry.semanticNodeId, &entry);
    }
  }
  out.arrayExtentByExprId.reserve(sp.arrayExtentFacts.size());
  for (const auto &entry : sp.arrayExtentFacts) {
    if (entry.semanticNodeId != 0) {
      out.arrayExtentByExprId.insert_or_assign(entry.semanticNodeId, &entry);
    }
  }
  out.directCallByExprId.reserve(sp.directCallTargets.size());
  for (const auto &entry : sp.directCallTargets) {
    if (entry.semanticNodeId != 0) {
      out.directCallByExprId.insert_or_assign(entry.semanticNodeId, &entry);
    }
  }
  out.methodCallByExprId.reserve(sp.methodCallTargets.size());
  for (const auto &entry : sp.methodCallTargets) {
    if (entry.semanticNodeId != 0) {
      out.methodCallByExprId.insert_or_assign(entry.semanticNodeId, &entry);
    }
  }
  out.bridgeChoiceByExprId.reserve(sp.bridgePathChoices.size());
  for (const auto &entry : sp.bridgePathChoices) {
    if (entry.semanticNodeId != 0) {
      out.bridgeChoiceByExprId.insert_or_assign(entry.semanticNodeId, &entry);
    }
  }
  out.callableSummaryByPath.reserve(sp.callableSummaries.size());
  for (const auto &entry : sp.callableSummaries) {
    const std::string path = resolveSemanticSymbol(sp, {}, entry.fullPathId);
    if (!path.empty()) {
      if (entry.isExecution) {
        out.callableSummaryByPath.try_emplace(path, &entry);
      } else {
        out.callableSummaryByPath.insert_or_assign(path, &entry);
      }
    }
  }
  out.returnFactByPath.reserve(sp.returnFacts.size());
  for (const auto &entry : sp.returnFacts) {
    const std::string path = resolveSemanticSymbol(sp, {}, entry.definitionPathId);
    if (!path.empty()) {
      out.returnFactByPath.insert_or_assign(path, &entry);
    }
  }
  out.onErrorByPath.reserve(sp.onErrorFacts.size());
  for (const auto &entry : sp.onErrorFacts) {
    const std::string path =
        resolveSemanticSymbol(sp, entry.definitionPath, entry.definitionPathId);
    if (!path.empty()) {
      out.onErrorByPath.insert_or_assign(path, &entry);
    }
  }
  out.structFieldByExprId.reserve(sp.structFieldMetadata.size());
  for (const auto &entry : sp.structFieldMetadata) {
    if (entry.semanticNodeId != 0) {
      out.structFieldByExprId.insert_or_assign(entry.semanticNodeId, &entry);
    }
  }
  out.typeMetadataByPath.reserve(sp.typeMetadata.size());
  for (const auto &entry : sp.typeMetadata) {
    if (!entry.fullPath.empty()) {
      out.typeMetadataByPath.insert_or_assign(entry.fullPath, &entry);
    }
  }
}

void populateImportAliases(HirLowerContext &ctx) {
  for (const auto &[nameId, targetId] :
       ctx.semanticProgram.publishedRoutingLookups.importAliasTargetPathIdsByNameId) {
    const std::string_view name =
        semanticProgramResolveCallTargetString(ctx.semanticProgram, nameId);
    const std::string_view target =
        semanticProgramResolveCallTargetString(ctx.semanticProgram, targetId);
    if (!name.empty() && !target.empty()) {
      ctx.importAliases.insert_or_assign(std::string(name), std::string(target));
    }
  }
  for (const std::string &importPath : ctx.program.imports) {
    if (importPath.size() >= 2 && importPath.compare(importPath.size() - 2, 2, "/*") == 0) {
      continue;
    }
    const size_t slash = importPath.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= importPath.size()) {
      continue;
    }
    const std::string leaf = importPath.substr(slash + 1);
    ctx.importAliases.try_emplace(leaf, importPath);
  }
}

bool registerStructDeclaration(HirLowerContext &ctx, const Definition &def, HirStruct &st) {
  st.selfTypeId = internResolvedTypeText(ctx, def.fullPath, def.namespacePrefix);
  if (st.selfTypeId == InvalidTypeId) {
    ctx.error = "failed to intern HIR struct self type: " + def.fullPath;
    return false;
  }

  st.isPublic = hasTransformNamed(def.transforms, "public");
  st.hasNoPadding = hasTransformNamed(def.transforms, "no_padding");
  st.hasPlatformIndependentPadding =
      hasTransformNamed(def.transforms, "platform_independent_padding");
  st.explicitAlignmentBytes = extractBindingAlignmentBytes(def.transforms);
  st.hasExplicitAlignment = st.explicitAlignmentBytes != 0;
  if (const auto metaIt = ctx.facts.typeMetadataByPath.find(def.fullPath);
      metaIt != ctx.facts.typeMetadataByPath.end() && metaIt->second != nullptr) {
    st.isPublic = metaIt->second->isPublic;
    st.hasNoPadding = metaIt->second->hasNoPadding;
    st.hasPlatformIndependentPadding = metaIt->second->hasPlatformIndependentPadding;
    st.hasExplicitAlignment = metaIt->second->hasExplicitAlignment;
    st.explicitAlignmentBytes = metaIt->second->explicitAlignmentBytes;
  }
  if (!def.instanceOfTemplate.empty()) {
    st.templateOriginPathId = ctx.intern(def.instanceOfTemplate);
  }
  for (const std::string &argText : def.instanceTemplateArgs) {
    const TypeId argTypeId = internResolvedTypeText(ctx, argText, def.namespacePrefix);
    if (argTypeId != InvalidTypeId) {
      st.specializationTypeArgs.push_back(argTypeId);
    }
  }

  if (st.category == HirStructCategory::Sum) {
    st.sumActiveTagTypeId = internResolvedTypeText(ctx, "u32", def.namespacePrefix);
    st.sumPayloadStorageId = ctx.intern("inline_max_payload");
    auto &variantMap = ctx.sumVariantIndexByPathAndName[def.fullPath];
    st.sumVariants.reserve(def.sumVariants.size());
    for (size_t i = 0; i < def.sumVariants.size(); ++i) {
      const SumVariant &sv = def.sumVariants[i];
      HirSumVariant outVar;
      outVar.nameId = ctx.intern(sv.name);
      outVar.variantIndex = static_cast<uint32_t>(i);
      outVar.tagValue = static_cast<uint32_t>(sv.variantIndex);
      outVar.hasPayload = sv.hasPayload;
      if (sv.hasPayload) {
        std::string payloadText = sv.payloadTypeText;
        if (payloadText.empty() && !sv.payloadType.empty()) {
          payloadText = sv.payloadType;
          if (!sv.payloadTemplateArgs.empty()) {
            payloadText += "<";
            for (size_t k = 0; k < sv.payloadTemplateArgs.size(); ++k) {
              if (k > 0) {
                payloadText += ", ";
              }
              payloadText += sv.payloadTemplateArgs[k];
            }
            payloadText += ">";
          }
        }
        outVar.payloadTypeId = internResolvedTypeText(ctx, payloadText, def.namespacePrefix);
        if (outVar.payloadTypeId == InvalidTypeId) {
          ctx.error =
              "failed to resolve HIR sum variant payload type on " + def.fullPath + "::" + sv.name;
          return false;
        }
      }
      outVar.span = {sv.sourceLine, sv.sourceColumn};
      outVar.semanticNodeId = sv.semanticNodeId;
      variantMap.insert_or_assign(sv.name, static_cast<uint32_t>(i));
      st.sumVariants.push_back(std::move(outVar));
    }
    return true;
  }

  if (st.category == HirStructCategory::Enum) {
    auto &enumMap = ctx.enumEntryIndexByPathAndName[def.fullPath];
    uint32_t idx = 0;
    for (const Expr &stmt : def.statements) {
      if (!stmt.isBinding) {
        continue;
      }
      HirEnumEntry entry;
      entry.nameId = ctx.intern(stmt.name());
      entry.index = idx++;
      entry.span = {stmt.sourceLine, stmt.sourceColumn};
      entry.semanticNodeId = stmt.semanticNodeId;
      if (!stmt.args().empty() && stmt.args().front().kind() == Expr::Kind::Literal) {
        const Expr &lit = stmt.args().front();
        entry.width = static_cast<uint8_t>(lit.intWidth);
        entry.isUnsigned = lit.isUnsigned;
        entry.unsignedValue = lit.literalValue();
        entry.signedValue = static_cast<int64_t>(lit.literalValue());
      }
      enumMap.insert_or_assign(stmt.name(), entry.index);
      st.enumEntries.push_back(std::move(entry));
    }
    return true;
  }

  auto &fieldIndexMap = ctx.structFieldIndexByPathAndName[def.fullPath];
  uint32_t fieldIdx = 0;
  for (const Expr &stmt : def.statements) {
    if (!stmt.isBinding) {
      continue;
    }
    HirStructField field;
    field.nameId = ctx.intern(stmt.name());
    field.fieldIndex = fieldIdx;
    if (hasTransformNamed(stmt.transforms(), "pod")) {
      field.category = HirStructFieldCategory::Pod;
    } else if (hasTransformNamed(stmt.transforms(), "handle")) {
      field.category = HirStructFieldCategory::Handle;
    } else if (hasTransformNamed(stmt.transforms(), "gpu_lane")) {
      field.category = HirStructFieldCategory::GpuLane;
    }
    field.isMutable = hasTransformNamed(stmt.transforms(), "mut");
    field.isStatic = hasTransformNamed(stmt.transforms(), "static");
    field.isPublic = hasTransformNamed(stmt.transforms(), "public");
    field.isPrivate = hasTransformNamed(stmt.transforms(), "private");
    field.isCtorOnly = hasTransformNamed(stmt.transforms(), "ctor_only");
    field.alignBytes = extractBindingAlignmentBytes(stmt.transforms());
    field.span = {stmt.sourceLine, stmt.sourceColumn};
    field.semanticNodeId = stmt.semanticNodeId;
    field.hasDefaultBodyArguments = stmt.hasBodyArguments;

    if (stmt.semanticNodeId != 0) {
      if (const auto sfIt = ctx.facts.structFieldByExprId.find(stmt.semanticNodeId);
          sfIt != ctx.facts.structFieldByExprId.end() && sfIt->second != nullptr) {
        const std::string fieldTypeText = sfIt->second->bindingTypeText;
        field.typeId = lookupSemanticResultTypeId(
            ctx, fieldTypeText, sfIt->second->bindingTypeId, def.namespacePrefix);
      }
    }
    if (field.typeId == InvalidTypeId) {
      const std::string nsPrefix =
          stmt.namespacePrefix().empty() ? def.namespacePrefix : stmt.namespacePrefix();
      field.typeId = tryResolveExplicitOrFactBindingTypeId(ctx, stmt, nsPrefix);
    }

    fieldIndexMap.insert_or_assign(stmt.name(), fieldIdx);
    ++fieldIdx;
    st.fields.push_back(std::move(field));
  }
  return true;
}

bool lowerStructFieldInitializers(HirLowerContext &ctx, const Definition &def, HirStruct &st) {
  if (st.category == HirStructCategory::Sum || st.category == HirStructCategory::Enum) {
    return true;
  }

  ctx.currentScopePath = def.fullPath;
  ctx.currentNamespacePrefix = def.namespacePrefix;
  ctx.currentOwnerStructDefId = st.id;
  ctx.localScope.begin(&st.fieldInitLocals);

  size_t fieldIdx = 0;
  for (const Expr &stmt : def.statements) {
    if (!stmt.isBinding) {
      continue;
    }
    if (fieldIdx >= st.fields.size()) {
      ctx.error = "HIR struct field count mismatch on " + def.fullPath;
      ctx.localScope.begin(nullptr);
      return false;
    }
    HirStructField &field = st.fields[fieldIdx++];
    const std::string nsPrefix =
        stmt.namespacePrefix().empty() ? def.namespacePrefix : stmt.namespacePrefix();

    for (const Expr &arg : stmt.args()) {
      HirExprId argId = InvalidHirExprId;
      bool handled = false;
      if (field.typeId != InvalidTypeId && stmt.args().size() == 1) {
        if (!tryLowerSumInitializerForBinding(ctx, field.typeId, arg, argId, handled)) {
          ctx.localScope.begin(nullptr);
          return false;
        }
      }
      if (!handled && !lowerExprToHir(ctx, arg, argId)) {
        ctx.localScope.begin(nullptr);
        return false;
      }
      field.defaultInitArgs.push_back(argId);
    }
    for (const auto &argName : stmt.argNames()) {
      field.defaultInitArgNames.push_back(argName.has_value() ? ctx.intern(*argName)
                                                              : InvalidSymbolId);
    }
    if (!stmt.bodyArguments().empty()) {
      if (!lowerBlockStmtsToHir(ctx, stmt.bodyArguments(), field.defaultInitBodyStmts, true)) {
        ctx.localScope.begin(nullptr);
        return false;
      }
    }

    if (field.typeId == InvalidTypeId) {
      field.typeId = resolveBindingTypeId(ctx, stmt, nsPrefix, field.defaultInitArgs);
    }

    if (ctx.localScope.lookup(stmt.name()) == InvalidLocalId) {
      HirLocalDecl fieldDecl;
      fieldDecl.nameId = field.nameId;
      fieldDecl.typeId = field.typeId != InvalidTypeId ? field.typeId : ctx.builtins.i32Id;
      fieldDecl.scopePathId = ctx.intern(def.fullPath);
      fieldDecl.isMutable = field.isMutable;
      fieldDecl.isPublic = field.isPublic;
      fieldDecl.isPrivate = field.isPrivate;
      fieldDecl.alignBytes = field.alignBytes;
      fieldDecl.hasExplicitType = bindingSpellsType(stmt);
      fieldDecl.span = field.span;
      fieldDecl.semanticNodeId = field.semanticNodeId;
      ctx.localScope.declare(std::move(fieldDecl), stmt.name());
    }
  }
  ctx.localScope.begin(nullptr);
  return true;
}

// The call operands of the runtime-checkable contracts of `def` (`count(values)` of `require(count(values) > 0)`)
// are lowered with the node ids the contract collector gives them, so the lowerer finds their types in the module. A
// contract the collector cannot read is left to its own diagnostics.
void lowerContractOperandsToHir(HirLowerContext &ctx, const Definition &def) {
  std::vector<ContractCheck> checks;
  std::string collectError;
  (void)collectRequirementContractChecks(def, checks, collectError);
  (void)collectEnsureContractChecks(def, checks, collectError);
  for (const ContractCheck &check : checks) {
    for (const Expr &operand : check.predicate.args()) {
      if (operand.kind() != Expr::Kind::Call || operand.semanticNodeId == 0) {
        continue;
      }
      const std::string savedError = ctx.error;
      HirExprId operandId = InvalidHirExprId;
      if (!lowerExprToHir(ctx, operand, operandId)) {
        ctx.error = savedError;
      }
    }
  }
}

// Whether the definition's `return` transform names a builtin `map<K, V>`, spelled `map<...>` with or without a leading
// slash.
bool returnTransformSpellsBuiltinMap(const Definition &def) {
  for (const auto &transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.empty()) {
      continue;
    }
    std::string text = trimTemplateTypeText(transform.templateArgs.front());
    text = text.substr(0, text.find('<'));
    text = trimTemplateTypeText(text);
    if (!text.empty() && text.front() == '/') {
      text.erase(0, 1);
    }
    return text == "map";
  }
  return false;
}

bool lowerFunctionDefinition(HirLowerContext &ctx, const Definition &def, HirFunction &fn) {
  fn.isPublic = hasTransformNamed(def.transforms, "public");
  fn.isCompute = hasTransformNamed(def.transforms, "compute");
  fn.isUnsafe = hasTransformNamed(def.transforms, "unsafe");
  fn.isImported = isImportedDefinition(def);
  if (fn.isImported) {
    const std::string lib = importedLibraryName(def);
    if (!lib.empty()) {
      fn.importedLibraryId = ctx.intern(lib);
    }
  }
  fn.isGeneratedLambdaClosure = def.isGeneratedLambdaClosure;
  fn.isGeneratedFunctionCall = def.isGeneratedFunctionCall;
  fn.isGeneratedFunctionForwarder = def.isGeneratedFunctionForwarder;
  fn.isGeneratedFunctionBox = def.isGeneratedFunctionBox;
  fn.hasReturnStatement = def.hasReturnStatement;
  fn.hasExplicitReturnTransform = hasTransformNamed(def.transforms, "return");
  fn.returnsBuiltinMap = returnTransformSpellsBuiltinMap(def);
  if (!def.instanceOfTemplate.empty()) {
    fn.templateOriginPathId = ctx.intern(def.instanceOfTemplate);
  }
  if (fn.specializationTypeArgs.empty()) {
    for (const std::string &argText : def.instanceTemplateArgs) {
      const TypeId tid = internResolvedTypeText(ctx, argText, def.namespacePrefix);
      if (tid != InvalidTypeId) {
        fn.specializationTypeArgs.push_back(tid);
      }
    }
  }

  const std::string ownerPath = extractOwnerStructPath(def, ctx.structPaths);
  if (!ownerPath.empty()) {
    if (const auto sIt = ctx.structDefIdByPath.find(ownerPath);
        sIt != ctx.structDefIdByPath.end()) {
      fn.ownerStructDefId = sIt->second;
    }
  }

  if (const auto sumIt = ctx.facts.callableSummaryByPath.find(def.fullPath);
      sumIt != ctx.facts.callableSummaryByPath.end() && sumIt->second != nullptr) {
    const SemanticProgramCallableSummary &cs = *sumIt->second;
    fn.isCompute = fn.isCompute || cs.isCompute;
    fn.isUnsafe = fn.isUnsafe || cs.isUnsafe;
    fn.hasResultType = cs.hasResultType;
    fn.resultTypeHasValue = cs.resultTypeHasValue;
    if (!cs.resultValueType.empty()) {
      fn.resultValueTypeId = internResolvedTypeText(ctx, cs.resultValueType, def.namespacePrefix);
    }
    if (!cs.resultErrorType.empty()) {
      fn.resultErrorTypeId = internResolvedTypeText(ctx, cs.resultErrorType, def.namespacePrefix);
    }
    for (const auto &eff : cs.activeEffects) {
      fn.activeEffectIds.push_back(ctx.intern(eff));
    }
    for (const auto &cap : cs.activeCapabilities) {
      fn.activeCapabilityIds.push_back(ctx.intern(cap));
    }
    fn.hasResolvedEffects = true;
  } else if (const auto effIt = ctx.program.inferredEffects.find(def.fullPath);
             effIt != ctx.program.inferredEffects.end()) {
    for (const std::string &eff : effIt->second) {
      fn.activeEffectIds.push_back(ctx.intern(eff));
    }
    fn.hasResolvedEffects = true;
  }

  if (const auto oeIt = ctx.facts.onErrorByPath.find(def.fullPath);
      oeIt != ctx.facts.onErrorByPath.end() && oeIt->second != nullptr) {
    const SemanticProgramOnErrorFact &oef = *oeIt->second;
    const std::string handlerPath =
        resolveSemanticSymbol(ctx.semanticProgram, {}, oef.handlerPathId);
    const std::string errType =
        resolveSemanticSymbol(ctx.semanticProgram, oef.errorType, oef.errorTypeId);
    if (!handlerPath.empty()) {
      fn.onError.present = true;
      fn.onError.handlerPathId = ctx.intern(handlerPath);
      if (const auto fnIt = ctx.functionDefIdByPath.find(handlerPath);
          fnIt != ctx.functionDefIdByPath.end()) {
        fn.onError.handlerDefId = fnIt->second;
      } else if (const auto ovIt = ctx.overloadCandidatesByBase.find(handlerPath);
                 ovIt != ctx.overloadCandidatesByBase.end() && !ovIt->second.empty()) {
        if (const auto candIt = ctx.functionDefIdByPath.find(ovIt->second.front());
            candIt != ctx.functionDefIdByPath.end()) {
          fn.onError.handlerDefId = candIt->second;
        }
      }
      if (!errType.empty()) {
        fn.onError.errorTypeId = internResolvedTypeText(ctx, errType, def.namespacePrefix);
      }
      for (const std::string &bArg : oef.boundArgTexts) {
        fn.onError.boundArgSymbolIds.push_back(ctx.intern(bArg));
      }
    }
  }

  fn.returnTypeId = resolveDefinitionReturnTypeId(ctx, def);

  ctx.currentScopePath = def.fullPath;
  ctx.currentNamespacePrefix = def.namespacePrefix;
  ctx.currentOwnerStructDefId = fn.ownerStructDefId;
  ctx.localScope.begin(&fn.locals);

  bool sawThisParam = false;
  fn.paramLocalIds.reserve(def.parameters.size());
  for (const Expr &param : def.parameters) {
    if (param.name() == "this") {
      sawThisParam = true;
    }
    HirLocalDecl pDecl;
    pDecl.nameId = ctx.intern(param.name());
    pDecl.scopePathId = ctx.intern(def.fullPath);
    pDecl.isParam = true;
    pDecl.hasDefaultBodyArguments = param.hasBodyArguments;
    extractBindingModifiers(param, pDecl);
    const std::string nsPrefix =
        param.namespacePrefix().empty() ? def.namespacePrefix : param.namespacePrefix();
    pDecl.typeId = tryResolveExplicitOrFactBindingTypeId(ctx, param, nsPrefix);
    for (const Expr &arg : param.args()) {
      HirExprId argId = InvalidHirExprId;
      bool handled = false;
      if (pDecl.typeId != InvalidTypeId && param.args().size() == 1) {
        if (!tryLowerSumInitializerForBinding(ctx, pDecl.typeId, arg, argId, handled)) {
          return false;
        }
      }
      if (!handled && !lowerExprToHir(ctx, arg, argId)) {
        return false;
      }
      pDecl.defaultInitArgs.push_back(argId);
    }
    for (const auto &argName : param.argNames()) {
      pDecl.defaultInitArgNames.push_back(argName.has_value() ? ctx.intern(*argName)
                                                              : InvalidSymbolId);
    }
    if (!param.bodyArguments().empty()) {
      if (!lowerBlockStmtsToHir(ctx, param.bodyArguments(), pDecl.defaultInitBodyStmts, true)) {
        return false;
      }
    }
    if (pDecl.typeId == InvalidTypeId) {
      pDecl.typeId = resolveBindingTypeId(ctx, param, nsPrefix, pDecl.defaultInitArgs);
    }
    if (param.semanticNodeId != 0) {
      if (const auto bIt = ctx.facts.bindingByExprId.find(param.semanticNodeId);
          bIt != ctx.facts.bindingByExprId.end() && bIt->second != nullptr) {
        pDecl.isEntryArgString = bIt->second->isEntryArgString;
        pDecl.isUnsafeReference = bIt->second->isUnsafeReference;
        const std::string refRoot = resolveSemanticSymbol(
            ctx.semanticProgram, bIt->second->referenceRoot, bIt->second->referenceRootId);
        if (!refRoot.empty()) {
          pDecl.referenceRootId = ctx.intern(refRoot);
        }
      }
    }
    pDecl.span = {param.sourceLine, param.sourceColumn};
    pDecl.semanticNodeId = param.semanticNodeId;
    const LocalId lid = ctx.localScope.declare(std::move(pDecl), param.name());
    fn.paramLocalIds.push_back(lid);
  }

  if (!sawThisParam && fn.ownerStructDefId != InvalidDefId) {
    if (const HirStruct *owner = ctx.module.findStruct(fn.ownerStructDefId);
        owner != nullptr && owner->selfTypeId != InvalidTypeId) {
      HirLocalDecl implicitThis;
      implicitThis.nameId = ctx.intern("this");
      implicitThis.typeId = owner->selfTypeId;
      implicitThis.scopePathId = ctx.intern(def.fullPath);
      implicitThis.isImplicitThis = true;
      implicitThis.span = fn.span;
      ctx.localScope.declare(std::move(implicitThis), "this");
    }
  }

  if (!lowerBlockStmtsToHir(ctx, def.statements, fn.bodyStmts, false)) {
    return false;
  }

  if (def.returnExpr.has_value()) {
    if (!lowerExprToHir(ctx, *def.returnExpr, fn.returnExpr)) {
      return false;
    }
    if (fn.returnTypeId == ctx.builtins.voidId) {
      if (const HirExpr *ret = ctx.getExpr(fn.returnExpr);
          ret != nullptr && ret->typeId != InvalidTypeId && ret->typeId != ctx.builtins.voidId) {
        fn.returnTypeId = ret->typeId;
      }
    }
  }

  lowerContractOperandsToHir(ctx, def);
  return true;
}

bool lowerExecutionEntry(HirLowerContext &ctx, const Execution &exec, HirExecution &hirExec) {
  const auto targetIt = ctx.functionDefIdByPath.find(exec.fullPath);
  if (targetIt != ctx.functionDefIdByPath.end()) {
    hirExec.targetDefId = targetIt->second;
    hirExec.targetPathId = ctx.intern(exec.fullPath);
  } else if (const auto ovIt = ctx.overloadCandidatesByBase.find(exec.fullPath);
             ovIt != ctx.overloadCandidatesByBase.end() && !ovIt->second.empty()) {
    if (const auto candIt = ctx.functionDefIdByPath.find(ovIt->second.front());
        candIt != ctx.functionDefIdByPath.end()) {
      hirExec.targetDefId = candIt->second;
      hirExec.targetPathId = ctx.intern(ovIt->second.front());
    }
  }
  if (hirExec.targetPathId == InvalidSymbolId) {
    hirExec.targetPathId = ctx.intern(exec.fullPath);
  }
  hirExec.hasBodyArguments = exec.hasBodyArguments;

  for (const std::string &tArg : exec.templateArgs) {
    const TypeId tid = internResolvedTypeText(ctx, tArg, exec.namespacePrefix);
    if (tid != InvalidTypeId) {
      hirExec.specializationTypeArgs.push_back(tid);
    }
  }
  if (const auto sumIt = ctx.facts.callableSummaryByPath.find(exec.fullPath);
      sumIt != ctx.facts.callableSummaryByPath.end() && sumIt->second != nullptr) {
    for (const auto &eff : sumIt->second->activeEffects) {
      hirExec.activeEffectIds.push_back(ctx.intern(eff));
    }
    for (const auto &cap : sumIt->second->activeCapabilities) {
      hirExec.activeCapabilityIds.push_back(ctx.intern(cap));
    }
    hirExec.hasResolvedEffects = true;
  }

  ctx.currentScopePath = exec.fullPath;
  ctx.currentNamespacePrefix = exec.namespacePrefix;
  ctx.currentOwnerStructDefId = InvalidDefId;
  ctx.localScope.begin(&hirExec.locals);

  hirExec.arguments.reserve(exec.arguments.size());
  for (const Expr &arg : exec.arguments) {
    HirExprId argId = InvalidHirExprId;
    if (!lowerExprToHir(ctx, arg, argId)) {
      return false;
    }
    hirExec.arguments.push_back(argId);
  }
  hirExec.argumentNames.reserve(exec.argumentNames.size());
  for (const auto &name : exec.argumentNames) {
    hirExec.argumentNames.push_back(name.has_value() ? ctx.intern(*name) : InvalidSymbolId);
  }
  if (!exec.bodyArguments.empty()) {
    if (!lowerBlockStmtsToHir(ctx, exec.bodyArguments, hirExec.bodyStmts, false)) {
      return false;
    }
  }
  return true;
}

} // namespace

bool lowerAstToHir(const Program &program,
                   const SemanticProgram &semanticProgram,
                   HirModule &outModule,
                   std::string &errorOut) {
  outModule = HirModule{};
  errorOut.clear();

  HirLowerContext ctx(program, semanticProgram, outModule, errorOut);
  if (!initializeBuiltinTypeCache(ctx)) {
    errorOut = "failed to initialize HIR builtin types";
    return false;
  }

  for (const std::string &imp : program.imports) {
    if (imp == "/std/math" || imp == "/std/math/*" || imp.rfind("/std/math/", 0) == 0) {
      ctx.hasMathImport = true;
      break;
    }
  }

  outModule.entryPathId =
      ctx.intern(program.definitions.empty() && semanticProgram.entryPath.empty()
                     ? std::string_view("/")
                     : std::string_view(semanticProgram.entryPath));
  outModule.sourceImports.reserve(program.sourceImports.size());
  for (const std::string &srcImp : program.sourceImports) {
    outModule.sourceImports.push_back(ctx.intern(srcImp));
  }
  outModule.imports.reserve(program.imports.size());
  for (const std::string &imp : program.imports) {
    outModule.imports.push_back(ctx.intern(imp));
  }
  outModule.operatorRewriteDemand.reserve(program.operatorRewriteDemand.size());
  for (const std::string &demand : program.operatorRewriteDemand) {
    outModule.operatorRewriteDemand.push_back(ctx.intern(demand));
  }

  buildSemanticFactLookups(semanticProgram, ctx.facts);
  populateImportAliases(ctx);
  outModule.importAliasTargets.reserve(ctx.importAliases.size());
  for (const auto &[aliasName, targetPath] : ctx.importAliases) {
    if (!aliasName.empty() && !targetPath.empty()) {
      outModule.importAliasTargets.insert_or_assign(ctx.intern(aliasName), ctx.intern(targetPath));
    }
  }
  {
    const auto &preflight = semanticProgram.publishedLowererPreflightFacts;
    outModule.hasSoftwareNumericType =
        preflight.hasSoftwareNumericType || preflight.firstSoftwareNumericTypeId != InvalidSymbolId;
    if (preflight.firstSoftwareNumericTypeId != InvalidSymbolId) {
      const std::string_view swType = semanticProgramResolveCallTargetString(
          semanticProgram, preflight.firstSoftwareNumericTypeId);
      if (!swType.empty()) {
        outModule.firstSoftwareNumericTypeId = ctx.intern(swType);
      }
    }
    outModule.hasRuntimeReflectionPath =
        preflight.hasRuntimeReflectionPath ||
        preflight.firstRuntimeReflectionPathId != InvalidSymbolId ||
        preflight.firstRuntimeReflectionPathIsObjectTable;
    outModule.runtimeReflectionUsesObjectTable = preflight.firstRuntimeReflectionPathIsObjectTable;
    if (preflight.firstRuntimeReflectionPathId != InvalidSymbolId) {
      const std::string_view rrPath = semanticProgramResolveCallTargetString(
          semanticProgram, preflight.firstRuntimeReflectionPathId);
      if (!rrPath.empty()) {
        outModule.firstRuntimeReflectionPathId = ctx.intern(rrPath);
      }
    }
  }

  // Pass 1: Classify and allocate every DefId up front so vector storage stays fixed.
  std::vector<const Definition *> structDefs;
  std::vector<const Definition *> funcDefs;
  structDefs.reserve(program.definitions.size() / 4 + 1);
  funcDefs.reserve(program.definitions.size());

  for (const Definition &def : program.definitions) {
    if (hasTransformNamed(def.transforms, "namespace")) {
      continue;
    }
    if (!def.templateArgs.empty()) {
      errorOut = "unmonomorphized template definition reached HIR lowering: " + def.fullPath;
      return false;
    }
    ctx.astDefByPath.insert_or_assign(def.fullPath, &def);
    if (isStructLikeAstDefinition(def, semanticProgram)) {
      const DefId id = static_cast<DefId>(outModule.defTable.size() + 1);
      const uint32_t idx = static_cast<uint32_t>(outModule.structs.size());
      HirStruct st;
      st.id = id;
      st.nameId = ctx.intern(def.name);
      st.fullPathId = ctx.intern(def.fullPath);
      st.namespacePrefixId = ctx.intern(def.namespacePrefix);
      st.category = classifyStructCategory(def, semanticProgram);
      st.span = {def.sourceLine, def.sourceColumn};
      st.semanticNodeId = def.semanticNodeId;

      if (st.category == HirStructCategory::Sum) {
        ctx.sumPaths.insert(def.fullPath);
      } else if (st.category == HirStructCategory::Enum) {
        ctx.enumPaths.insert(def.fullPath);
      }
      ctx.structPaths.insert(def.fullPath);
      ctx.structDefIdByPath.insert_or_assign(def.fullPath, id);
      outModule.defByPath.insert_or_assign(st.fullPathId, id);
      outModule.defTable.push_back({HirDefKind::Struct, idx});
      outModule.structs.push_back(std::move(st));
      structDefs.push_back(&def);
    } else {
      const DefId id = static_cast<DefId>(outModule.defTable.size() + 1);
      const uint32_t idx = static_cast<uint32_t>(outModule.functions.size());
      HirFunction fn;
      fn.id = id;
      fn.nameId = ctx.intern(def.name);
      fn.fullPathId = ctx.intern(def.fullPath);
      fn.namespacePrefixId = ctx.intern(def.namespacePrefix);
      fn.span = {def.sourceLine, def.sourceColumn};
      fn.semanticNodeId = def.semanticNodeId;

      ctx.functionDefIdByPath.insert_or_assign(def.fullPath, id);
      outModule.defByPath.insert_or_assign(fn.fullPathId, id);
      outModule.defTable.push_back({HirDefKind::Function, idx});
      outModule.functions.push_back(std::move(fn));
      funcDefs.push_back(&def);

      const std::string base = stripSpecializationSuffix(def.fullPath);
      if (!base.empty()) {
        ctx.overloadCandidatesByBase[base].push_back(def.fullPath);
      }
    }
  }
  for (auto &[base, paths] : ctx.overloadCandidatesByBase) {
    std::sort(paths.begin(), paths.end());
  }

  outModule.executions.reserve(program.executions.size());
  for (const Execution &exec : program.executions) {
    const DefId id = static_cast<DefId>(outModule.defTable.size() + 1);
    const uint32_t idx = static_cast<uint32_t>(outModule.executions.size());
    HirExecution hirExec;
    hirExec.id = id;
    hirExec.nameId = ctx.intern(exec.name);
    hirExec.fullPathId = ctx.intern(exec.fullPath);
    hirExec.namespacePrefixId = ctx.intern(exec.namespacePrefix);
    hirExec.span = {exec.sourceLine, exec.sourceColumn};
    hirExec.semanticNodeId = exec.semanticNodeId;
    ctx.executionDefIdByPath.try_emplace(exec.fullPath, id);
    outModule.defByPath.try_emplace(hirExec.fullPathId, id);
    outModule.defTable.push_back({HirDefKind::Execution, idx});
    outModule.executions.push_back(std::move(hirExec));
  }

  if (!semanticProgram.entryPath.empty()) {
    if (const auto entryIt = ctx.functionDefIdByPath.find(semanticProgram.entryPath);
        entryIt != ctx.functionDefIdByPath.end()) {
      outModule.entryDefId = entryIt->second;
    }
  }

  // Pass 2a-1: Register every struct/sum/enum shape & fields before any field default initializer runs.
  for (size_t i = 0; i < structDefs.size(); ++i) {
    if (!registerStructDeclaration(ctx, *structDefs[i], outModule.structs[i])) {
      return false;
    }
  }
  // Pass 2a-2: Lower struct field default initializers with all struct layouts already visible.
  for (size_t i = 0; i < structDefs.size(); ++i) {
    if (!lowerStructFieldInitializers(ctx, *structDefs[i], outModule.structs[i])) {
      return false;
    }
  }

  // Pass 2b: Pre-populate function return types and owner structs before lowering calls between functions.
  for (size_t i = 0; i < funcDefs.size(); ++i) {
    const Definition &def = *funcDefs[i];
    HirFunction &fn = outModule.functions[i];
    const std::string ownerPath = extractOwnerStructPath(def, ctx.structPaths);
    if (!ownerPath.empty()) {
      if (const auto sIt = ctx.structDefIdByPath.find(ownerPath);
          sIt != ctx.structDefIdByPath.end()) {
        fn.ownerStructDefId = sIt->second;
      }
    }
    fn.returnTypeId = resolveDefinitionReturnTypeId(ctx, def);
    for (const std::string &argText : def.instanceTemplateArgs) {
      const TypeId tid = internResolvedTypeText(ctx, argText, def.namespacePrefix);
      if (tid != InvalidTypeId) {
        fn.specializationTypeArgs.push_back(tid);
      }
    }
    std::vector<TypeId> paramTypes;
    paramTypes.reserve(def.parameters.size());
    for (const Expr &param : def.parameters) {
      const std::string pNs =
          param.namespacePrefix().empty() ? def.namespacePrefix : param.namespacePrefix();
      paramTypes.push_back(resolveBindingTypeId(ctx, param, pNs, {}));
    }
    ctx.functionParamTypeIdsByDefId.insert_or_assign(fn.id, std::move(paramTypes));
  }

  // Pass 2c: Lower function bodies.
  for (size_t i = 0; i < funcDefs.size(); ++i) {
    if (!lowerFunctionDefinition(ctx, *funcDefs[i], outModule.functions[i])) {
      return false;
    }
  }

  // Pass 2d: Lower executions.
  for (size_t i = 0; i < program.executions.size(); ++i) {
    if (!lowerExecutionEntry(ctx, program.executions[i], outModule.executions[i])) {
      return false;
    }
  }

  // Pass 3: Keep the call targets of nodes the lowering folded into their parent.
  {
    std::unordered_set<uint64_t> placedNodeIds;
    placedNodeIds.reserve(outModule.exprs.size() + outModule.stmts.size());
    for (const HirExpr &expr : outModule.exprs) {
      placedNodeIds.insert(expr.semanticNodeId);
    }
    for (const HirStmt &stmt : outModule.stmts) {
      placedNodeIds.insert(stmt.semanticNodeId);
    }
    const auto &lookups = ctx.semanticProgram.publishedRoutingLookups;
    const auto keepUnplaced = [&](const auto &byExpr) {
      for (const auto &entry : byExpr) {
        const uint64_t nodeId = entry.first;
        if (nodeId == 0 || placedNodeIds.count(nodeId) > 0 ||
            outModule.unplacedCallTargets.count(nodeId) > 0) {
          continue;
        }
        HirResolvedCallTargets targets = ctx.resolveCallTargets(nodeId);
        if (!targets.empty()) {
          outModule.unplacedCallTargets.emplace(nodeId, targets);
        }
      }
    };
    keepUnplaced(lookups.directCallTargetIdsByExpr);
    keepUnplaced(lookups.methodCallTargetIdsByExpr);
    keepUnplaced(lookups.bridgePathChoiceIdsByExpr);
    keepUnplaced(lookups.directCallStdlibSurfaceIdsByExpr);
    keepUnplaced(lookups.methodCallStdlibSurfaceIdsByExpr);
    keepUnplaced(lookups.bridgePathChoiceStdlibSurfaceIdsByExpr);
  }

  return true;
}

} // namespace primec
