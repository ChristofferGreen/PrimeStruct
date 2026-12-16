#include "HirLowererInternal.h"

#include "primec/support/CallNames.h"
#include "primec/support/MathNames.h"
#include "primec/support/TypeText.h"

#include <algorithm>

namespace primec::hir_detail {

namespace {

bool isSimpleExprCall(const Expr &expr, std::string_view target) {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall ||
      expr.name().empty()) {
    return false;
  }
  return isSingleSegmentName(expr.name(), target);
}

bool isBlockEnvelopeExpr(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall) {
    return false;
  }
  if (!expr.args().empty() || !expr.templateArgs().empty()) {
    return false;
  }
  for (const auto &argName : expr.argNames()) {
    if (argName.has_value()) {
      return false;
    }
  }
  return expr.hasBodyArguments || !expr.bodyArguments().empty();
}

bool isSyntheticValueBinding(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call || !expr.isBinding || expr.isMethodCall ||
      expr.name() != "block") {
    return false;
  }
  if (expr.args().size() != 1 || !expr.templateArgs().empty() || !expr.transforms().empty()) {
    return false;
  }
  if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return false;
  }
  for (const auto &argName : expr.argNames()) {
    if (argName.has_value()) {
      return false;
    }
  }
  return true;
}

std::string resolvePathWithScope(const HirLowerContext &ctx,
                                 std::string_view rawName,
                                 std::string_view namespacePrefix) {
  if (rawName.empty()) {
    return {};
  }
  const std::string name(rawName);
  if (name.front() == '/') {
    return name;
  }
  if (!namespacePrefix.empty()) {
    std::string scope(namespacePrefix);
    if (scope.front() != '/') {
      scope.insert(scope.begin(), '/');
    }
    while (!scope.empty()) {
      const std::string candidate = (scope == "/" ? std::string() : scope) + "/" + name;
      if (ctx.functionDefIdByPath.count(candidate) > 0 ||
          ctx.structDefIdByPath.count(candidate) > 0 ||
          ctx.overloadCandidatesByBase.count(candidate) > 0) {
        return candidate;
      }
      if (scope == "/") {
        break;
      }
      const size_t slash = scope.find_last_of('/');
      scope = (slash == 0) ? "/" : scope.substr(0, slash);
    }
  }
  const std::string rooted = "/" + name;
  if (ctx.functionDefIdByPath.count(rooted) > 0 || ctx.structDefIdByPath.count(rooted) > 0 ||
      ctx.overloadCandidatesByBase.count(rooted) > 0) {
    return rooted;
  }
  if (const auto aliasIt = ctx.importAliases.find(name); aliasIt != ctx.importAliases.end()) {
    return aliasIt->second;
  }
  return {};
}

bool lowerNameExpr(HirLowerContext &ctx, const Expr &expr, HirExprId &exprIdOut) {
  HirExpr hir;
  hir.span = {expr.sourceLine, expr.sourceColumn};
  hir.semanticNodeId = expr.semanticNodeId;

  const std::string &name = expr.name();
  if (const LocalId localId = ctx.localScope.lookup(name); localId != InvalidLocalId) {
    const HirLocalDecl *decl = ctx.localScope.findDecl(localId);
    hir.typeId =
        (decl != nullptr && decl->typeId != InvalidTypeId) ? decl->typeId : ctx.builtins.i32Id;
    hir.payload = HirLocalRefExpr{localId, ctx.intern(name)};
    exprIdOut = ctx.addExpr(std::move(hir));
    return true;
  }

  if (expr.semanticNodeId != 0) {
    if (const auto bIt = ctx.facts.bindingByExprId.find(expr.semanticNodeId);
        bIt != ctx.facts.bindingByExprId.end() && bIt->second != nullptr) {
      const auto &bf = *bIt->second;
      const std::string siteKind =
          resolveSemanticSymbol(ctx.semanticProgram, bf.siteKind, bf.siteKindId);
      if (siteKind == "local-reference" || siteKind == "parameter-reference") {
        HirLocalDecl synth;
        synth.nameId = ctx.intern(name);
        synth.scopePathId = ctx.intern(ctx.currentScopePath);
        synth.isParam = (siteKind == "parameter-reference");
        synth.isMutable = bf.isMutable;
        synth.isEntryArgString = bf.isEntryArgString;
        synth.isUnsafeReference = bf.isUnsafeReference;
        const std::string typeText =
            resolveSemanticSymbol(ctx.semanticProgram, bf.bindingTypeText, bf.bindingTypeTextId);
        synth.typeId =
            lookupSemanticResultTypeId(ctx, typeText, bf.bindingTypeId, ctx.currentNamespacePrefix);
        if (synth.typeId == InvalidTypeId) {
          synth.typeId = ctx.builtins.i32Id;
        }
        synth.span = hir.span;
        synth.semanticNodeId = expr.semanticNodeId;
        const LocalId newId = ctx.localScope.declare(std::move(synth), name);
        hir.typeId = ctx.localScope.findDecl(newId)->typeId;
        hir.payload = HirLocalRefExpr{newId, ctx.intern(name)};
        exprIdOut = ctx.addExpr(std::move(hir));
        return true;
      }
    }
  }

  if (name == "this" && ctx.currentOwnerStructDefId != InvalidDefId) {
    if (const HirStruct *owner = ctx.module.findStruct(ctx.currentOwnerStructDefId)) {
      HirLocalDecl thisDecl;
      thisDecl.nameId = ctx.intern("this");
      thisDecl.typeId = owner->selfTypeId;
      thisDecl.scopePathId = ctx.intern(ctx.currentScopePath);
      thisDecl.isImplicitThis = true;
      thisDecl.span = hir.span;
      const LocalId lid = ctx.localScope.declare(std::move(thisDecl), "this");
      hir.typeId = owner->selfTypeId;
      hir.payload = HirLocalRefExpr{lid, ctx.intern("this")};
      exprIdOut = ctx.addExpr(std::move(hir));
      return true;
    }
  }

  std::string mathConst;
  if (classifyMathName(name, mathConst, {ctx.hasMathImport}, MathFamily::Constant)) {
    hir.typeId = ctx.builtins.f64Id;
    hir.payload = HirBuiltinCallExpr{
        .category = HirBuiltinCategory::Math,
        .builtinNameId = ctx.intern(mathConst),
    };
    exprIdOut = ctx.addExpr(std::move(hir));
    return true;
  }

  const std::string scopePrefix =
      expr.namespacePrefix().empty() ? ctx.currentNamespacePrefix : expr.namespacePrefix();
  const std::string resolvedPath = resolvePathWithScope(ctx, name, scopePrefix);
  if (!resolvedPath.empty()) {
    if (const auto sIt = ctx.structDefIdByPath.find(resolvedPath);
        sIt != ctx.structDefIdByPath.end()) {
      const HirStruct *st = ctx.module.findStruct(sIt->second);
      hir.typeId = (st != nullptr && st->selfTypeId != InvalidTypeId)
                       ? st->selfTypeId
                       : internResolvedTypeText(ctx, resolvedPath, scopePrefix);
      hir.payload = HirTypeRefExpr{hir.typeId, sIt->second, ctx.intern(resolvedPath)};
      exprIdOut = ctx.addExpr(std::move(hir));
      return true;
    }
    if (const DefId fnId = matchFunctionCandidate(ctx, expr, resolvedPath, {}, {}, InvalidTypeId);
        fnId != InvalidDefId) {
      const HirFunction *fn = ctx.module.findFunction(fnId);
      hir.typeId = (fn != nullptr && fn->returnTypeId != InvalidTypeId) ? fn->returnTypeId
                                                                        : ctx.builtins.voidId;
      hir.payload = HirDefRefExpr{fnId, ctx.intern(resolvedPath)};
      exprIdOut = ctx.addExpr(std::move(hir));
      return true;
    }
  }

  if (const TypeId tid = internResolvedTypeText(ctx, name, scopePrefix); tid != InvalidTypeId) {
    if (const CanonicalType *ct = ctx.module.resolveType(tid);
        ct != nullptr && ct->kind != TypeKind::Named) {
      hir.typeId = tid;
      hir.payload = HirTypeRefExpr{tid, InvalidDefId, ctx.intern(name)};
      exprIdOut = ctx.addExpr(std::move(hir));
      return true;
    }
  }

  ctx.error = "unresolved identifier during HIR lowering: " + name + " in " + ctx.currentScopePath;
  return false;
}

bool lowerFieldAccessExpr(HirLowerContext &ctx, const Expr &expr, HirExprId &exprIdOut) {
  if (expr.args().size() != 1) {
    ctx.error = "field access requires receiver argument in HIR lowering: " + expr.name();
    return false;
  }
  HirExprId recvId = InvalidHirExprId;
  if (!lowerExprToHir(ctx, expr.args().front(), recvId)) {
    return false;
  }
  const HirExpr *recvExpr = ctx.getExpr(recvId);
  if (recvExpr == nullptr) {
    return false;
  }
  const bool isStatic = std::holds_alternative<HirTypeRefExpr>(recvExpr->payload);
  const std::string ownerPath = extractStructPathFromTypeId(ctx, recvExpr->typeId);
  if (ownerPath.empty()) {
    ctx.error =
        "field access receiver has no resolved struct type in HIR lowering: " + expr.name() +
        " in " + ctx.currentScopePath;
    return false;
  }
  const auto structIdIt = ctx.structDefIdByPath.find(ownerPath);
  if (structIdIt == ctx.structDefIdByPath.end()) {
    ctx.error = "field access owner struct missing in HIR: " + ownerPath;
    return false;
  }
  const HirStruct *st = ctx.module.findStruct(structIdIt->second);
  if (st == nullptr) {
    ctx.error = "field access owner struct missing in HIR: " + ownerPath;
    return false;
  }

  if (isStatic && st->category == HirStructCategory::Enum) {
    const auto enumMapIt = ctx.enumEntryIndexByPathAndName.find(ownerPath);
    if (enumMapIt == ctx.enumEntryIndexByPathAndName.end()) {
      ctx.error = "enum entries missing in HIR: " + ownerPath;
      return false;
    }
    const auto enumIdxIt = enumMapIt->second.find(expr.name());
    if (enumIdxIt == enumMapIt->second.end() || enumIdxIt->second >= st->enumEntries.size()) {
      ctx.error = "enum entry '" + expr.name() + "' missing on HIR enum " + ownerPath;
      return false;
    }
    HirExpr hir;
    hir.typeId = st->selfTypeId;
    hir.span = {expr.sourceLine, expr.sourceColumn};
    hir.semanticNodeId = expr.semanticNodeId;
    hir.payload = HirFieldAccessExpr{
        .receiver = recvId,
        .ownerStructDefId = structIdIt->second,
        .fieldIndex = enumIdxIt->second,
        .fieldNameId = ctx.intern(expr.name()),
        .isStatic = true,
    };
    exprIdOut = ctx.addExpr(std::move(hir));
    return true;
  }

  const auto fieldMapIt = ctx.structFieldIndexByPathAndName.find(ownerPath);
  if (fieldMapIt == ctx.structFieldIndexByPathAndName.end()) {
    ctx.error = "field access owner struct missing in HIR: " + ownerPath;
    return false;
  }
  const auto fieldIdxIt = fieldMapIt->second.find(expr.name());
  if (fieldIdxIt == fieldMapIt->second.end()) {
    ctx.error = "field '" + expr.name() + "' missing on HIR struct " + ownerPath;
    return false;
  }
  if (fieldIdxIt->second >= st->fields.size()) {
    ctx.error = "field index out of range on HIR struct " + ownerPath;
    return false;
  }

  HirExpr hir;
  hir.typeId = st->fields[fieldIdxIt->second].typeId != InvalidTypeId
                   ? st->fields[fieldIdxIt->second].typeId
                   : ctx.builtins.i32Id;
  hir.span = {expr.sourceLine, expr.sourceColumn};
  hir.semanticNodeId = expr.semanticNodeId;
  hir.payload = HirFieldAccessExpr{
      .receiver = recvId,
      .ownerStructDefId = structIdIt->second,
      .fieldIndex = fieldIdxIt->second,
      .fieldNameId = ctx.intern(expr.name()),
      .isStatic = isStatic,
  };
  exprIdOut = ctx.addExpr(std::move(hir));
  return true;
}

bool lowerIfExpr(HirLowerContext &ctx, const Expr &expr, HirExprId &exprIdOut) {
  if (expr.args().size() < 2) {
    ctx.error = "if expression requires condition and then branch in HIR lowering";
    return false;
  }
  HirExprId condId = InvalidHirExprId;
  if (!lowerExprToHir(ctx, expr.args()[0], condId)) {
    return false;
  }
  HirExprId thenId = InvalidHirExprId;
  if (!lowerControlFlowBlockExpr(ctx, expr.args()[1], true, thenId)) {
    return false;
  }
  HirExprId elseId = InvalidHirExprId;
  if (expr.args().size() >= 3) {
    if (!lowerControlFlowBlockExpr(ctx, expr.args()[2], true, elseId)) {
      return false;
    }
  } else if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    Expr syntheticBlock(Expr::Kind::Call);
    syntheticBlock.setName("else");
    syntheticBlock.hasBodyArguments = true;
    syntheticBlock.mutableBodyArguments() = expr.bodyArguments();
    if (!lowerControlFlowBlockExpr(ctx, syntheticBlock, true, elseId)) {
      return false;
    }
  }
  TypeId resType = ctx.builtins.voidId;
  if (const HirExpr *t = ctx.getExpr(thenId); t != nullptr && t->typeId != InvalidTypeId &&
                                              t->typeId != ctx.builtins.voidId &&
                                              t->typeId != ctx.builtins.neverId) {
    resType = t->typeId;
  } else if (elseId != InvalidHirExprId) {
    if (const HirExpr *e = ctx.getExpr(elseId); e != nullptr && e->typeId != InvalidTypeId) {
      resType = e->typeId;
    }
  }
  HirExpr hir;
  hir.typeId = resType;
  hir.span = {expr.sourceLine, expr.sourceColumn};
  hir.semanticNodeId = expr.semanticNodeId;
  hir.payload = HirIfExpr{condId, thenId, elseId};
  exprIdOut = ctx.addExpr(std::move(hir));
  return true;
}

bool lowerArmBodyBlockExpr(HirLowerContext &ctx,
                             const Expr &armContainer,
                             HirExprId &bodyExprIdOut) {
  HirBlockExpr blockPayload;
  TypeId valueTypeId = ctx.builtins.voidId;
  if (!lowerBlockBodyStatementsAndValue(ctx,
                                        armContainer.bodyArguments(),
                                        blockPayload.stmts,
                                        blockPayload.valueExpr,
                                        valueTypeId,
                                        true)) {
    return false;
  }
  HirExpr hir;
  hir.typeId = valueTypeId;
  hir.span = {armContainer.sourceLine, armContainer.sourceColumn};
  hir.semanticNodeId = armContainer.semanticNodeId;
  hir.payload = std::move(blockPayload);
  bodyExprIdOut = ctx.addExpr(std::move(hir));
  return true;
}

bool lowerMatchCasesToHir(HirLowerContext &ctx,
                          const Expr &expr,
                          std::vector<HirMatchCase> &casesOut,
                          TypeId &resultTypeOut) {
  casesOut.clear();
  resultTypeOut = ctx.builtins.voidId;
  for (size_t i = 1; i < expr.args().size(); ++i) {
    const Expr &arm = expr.args()[i];
    HirMatchCase matchCase;
    if (isSimpleExprCall(arm, "else")) {
      matchCase.isElse = true;
      if (!arm.args().empty()) {
        if (!lowerControlFlowBlockExpr(ctx, arm.args().front(), true, matchCase.body)) {
          return false;
        }
      } else {
        if (!lowerArmBodyBlockExpr(ctx, arm, matchCase.body)) {
          return false;
        }
      }
    } else if (isSimpleExprCall(arm, "case")) {
      if (arm.args().empty()) {
        ctx.error = "match case missing pattern in HIR lowering";
        return false;
      }
      if (!lowerExprToHir(ctx, arm.args().front(), matchCase.pattern)) {
        return false;
      }
      if (arm.args().size() >= 2) {
        if (!lowerControlFlowBlockExpr(ctx, arm.args()[1], true, matchCase.body)) {
          return false;
        }
      } else {
        if (!lowerArmBodyBlockExpr(ctx, arm, matchCase.body)) {
          return false;
        }
      }
    } else {
      matchCase.isElse = (i + 1 == expr.args().size());
      if (!lowerControlFlowBlockExpr(ctx, arm, true, matchCase.body)) {
        return false;
      }
    }
    if (resultTypeOut == ctx.builtins.voidId || resultTypeOut == ctx.builtins.neverId) {
      if (const HirExpr *body = ctx.getExpr(matchCase.body);
          body != nullptr && body->typeId != InvalidTypeId && body->typeId != ctx.builtins.voidId &&
          body->typeId != ctx.builtins.neverId) {
        resultTypeOut = body->typeId;
      }
    }
    casesOut.push_back(std::move(matchCase));
  }
  return true;
}

bool lowerPickArmsToHir(HirLowerContext &ctx,
                        const Expr &expr,
                        DefId &sumDefIdOut,
                        HirExprId &scrutineeIdOut,
                        std::vector<HirPickArm> &armsOut,
                        TypeId &resultTypeOut) {
  if (expr.args().size() != 1) {
    ctx.error = "pick requires exactly one scrutinee expression in HIR lowering";
    return false;
  }
  if (!lowerExprToHir(ctx, expr.args().front(), scrutineeIdOut)) {
    return false;
  }
  const HirExpr *scrutinee = ctx.getExpr(scrutineeIdOut);
  const std::string sumPath =
      scrutinee != nullptr ? extractStructPathFromTypeId(ctx, scrutinee->typeId) : std::string{};
  const auto sumIt = ctx.structDefIdByPath.find(sumPath);
  if (sumIt == ctx.structDefIdByPath.end()) {
    ctx.error = "pick scrutinee does not resolve to a sum type in HIR lowering: " + sumPath;
    return false;
  }
  sumDefIdOut = sumIt->second;
  const HirStruct *sumStruct = ctx.module.findStruct(sumDefIdOut);
  if (sumStruct == nullptr || sumStruct->category != HirStructCategory::Sum) {
    ctx.error = "pick target is not a sum struct in HIR: " + sumPath;
    return false;
  }

  armsOut.clear();
  resultTypeOut = ctx.builtins.voidId;
  for (const Expr &armExpr : expr.bodyArguments()) {
    uint32_t variantIdx = 0;
    const auto varMapIt = ctx.sumVariantIndexByPathAndName.find(sumPath);
    if (varMapIt == ctx.sumVariantIndexByPathAndName.end()) {
      ctx.error = "sum variants missing in HIR: " + sumPath;
      return false;
    }
    const auto varIdxIt = varMapIt->second.find(armExpr.name());
    if (varIdxIt == varMapIt->second.end() || varIdxIt->second >= sumStruct->sumVariants.size()) {
      ctx.error = "unknown pick variant '" + armExpr.name() + "' on " + sumPath;
      return false;
    }
    variantIdx = varIdxIt->second;
    const HirSumVariant &variant = sumStruct->sumVariants[variantIdx];

    ctx.localScope.pushFrame();
    HirPickArm armOut;
    armOut.variantIndex = variantIdx;
    armOut.variantNameId = variant.nameId;
    if (variant.hasPayload && !armExpr.args().empty()) {
      const Expr &payloadParam = armExpr.args().front();
      HirLocalDecl decl;
      decl.nameId = ctx.intern(payloadParam.name());
      decl.typeId = variant.payloadTypeId;
      decl.scopePathId = ctx.intern(ctx.currentScopePath);
      extractBindingModifiers(payloadParam, decl);
      decl.span = {payloadParam.sourceLine, payloadParam.sourceColumn};
      decl.semanticNodeId = payloadParam.semanticNodeId;
      armOut.payloadLocalId = ctx.localScope.declare(std::move(decl), payloadParam.name());
    }
    HirBlockExpr armBlockPayload;
    TypeId armTypeId = ctx.builtins.voidId;
    // An arm of a variant without a payload carries its statements as one block envelope argument.
    const Expr &armBody =
        (!variant.hasPayload && armExpr.bodyArguments().empty() && armExpr.args().size() == 1 &&
         isBlockEnvelopeExpr(armExpr.args().front()))
            ? armExpr.args().front()
            : armExpr;
    // An arm of a variant without a payload whose body is one plain expression (`none { vector<i32>{} }`) holds that
    // expression as its only argument and no body arguments: it is the value of the arm.
    const bool armIsSingleValue = !variant.hasPayload && armExpr.bodyArguments().empty() &&
                                  armExpr.args().size() == 1 && &armBody == &armExpr;
    if (armIsSingleValue) {
      if (!lowerExprToHir(ctx, armExpr.args().front(), armBlockPayload.valueExpr)) {
        ctx.localScope.popFrame();
        return false;
      }
      if (const HirExpr *val = ctx.getExpr(armBlockPayload.valueExpr);
          val != nullptr && val->typeId != InvalidTypeId) {
        armTypeId = val->typeId;
      }
    } else if (!lowerBlockBodyStatementsAndValue(ctx,
                                                 armBody.bodyArguments(),
                                                 armBlockPayload.stmts,
                                                 armBlockPayload.valueExpr,
                                                 armTypeId,
                                                 false)) {
      ctx.localScope.popFrame();
      return false;
    }
    ctx.localScope.popFrame();

    HirExpr armBlockHir;
    armBlockHir.typeId = armTypeId;
    armBlockHir.span = {armExpr.sourceLine, armExpr.sourceColumn};
    armBlockHir.semanticNodeId = armExpr.semanticNodeId;
    armBlockHir.payload = std::move(armBlockPayload);
    armOut.body = ctx.addExpr(std::move(armBlockHir));

    if (resultTypeOut == ctx.builtins.voidId || resultTypeOut == ctx.builtins.neverId) {
      if (const HirExpr *body = ctx.getExpr(armOut.body);
          body != nullptr && body->typeId != InvalidTypeId && body->typeId != ctx.builtins.voidId &&
          body->typeId != ctx.builtins.neverId) {
        resultTypeOut = body->typeId;
      }
    }
    armsOut.push_back(std::move(armOut));
  }
  return true;
}

} // namespace

TypeId findExpectedExprTypeIdFromFacts(HirLowerContext &ctx, const Expr &expr) {
  if (expr.semanticNodeId == 0) {
    return InvalidTypeId;
  }
  if (const auto qIt = ctx.facts.queryByExprId.find(expr.semanticNodeId);
      qIt != ctx.facts.queryByExprId.end() && qIt->second != nullptr) {
    const auto &qf = *qIt->second;
    const std::string qText =
        resolveSemanticSymbol(ctx.semanticProgram, qf.queryTypeText, qf.queryTypeTextId);
    if (const TypeId tid =
            lookupSemanticResultTypeId(ctx, qText, qf.queryTypeId, ctx.currentNamespacePrefix);
        tid != InvalidTypeId) {
      return tid;
    }
    const std::string bText =
        resolveSemanticSymbol(ctx.semanticProgram, qf.bindingTypeText, qf.bindingTypeTextId);
    if (const TypeId tid =
            lookupSemanticResultTypeId(ctx, bText, qf.bindingTypeId, ctx.currentNamespacePrefix);
        tid != InvalidTypeId) {
      return tid;
    }
  }
  if (const auto bIt = ctx.facts.bindingByExprId.find(expr.semanticNodeId);
      bIt != ctx.facts.bindingByExprId.end() && bIt->second != nullptr) {
    const auto &bf = *bIt->second;
    const std::string bText =
        resolveSemanticSymbol(ctx.semanticProgram, bf.bindingTypeText, bf.bindingTypeTextId);
    if (const TypeId tid =
            lookupSemanticResultTypeId(ctx, bText, bf.bindingTypeId, ctx.currentNamespacePrefix);
        tid != InvalidTypeId) {
      return tid;
    }
  }
  return InvalidTypeId;
}

HirResolvedCallTargets HirLowerContext::resolveCallTargets(uint64_t semanticNodeId) {
  HirResolvedCallTargets out;
  if (semanticNodeId == 0) {
    return out;
  }
  const auto internPath = [&](std::optional<SymbolId> pathId) -> SymbolId {
    if (!pathId.has_value() || *pathId == InvalidSymbolId) {
      return InvalidSymbolId;
    }
    const std::string_view path = semanticProgramResolveCallTargetString(semanticProgram, *pathId);
    return path.empty() ? InvalidSymbolId : intern(path);
  };
  out.directPathId =
      internPath(semanticProgramLookupPublishedDirectCallTargetId(semanticProgram, semanticNodeId));
  out.directSurfaceId = semanticProgramLookupPublishedDirectCallTargetStdlibSurfaceId(
      semanticProgram, semanticNodeId);
  out.methodPathId =
      internPath(semanticProgramLookupPublishedMethodCallTargetId(semanticProgram, semanticNodeId));
  out.methodSurfaceId = semanticProgramLookupPublishedMethodCallTargetStdlibSurfaceId(
      semanticProgram, semanticNodeId);
  out.bridgeChoicePathId =
      internPath(semanticProgramLookupPublishedBridgePathChoiceId(semanticProgram, semanticNodeId));
  out.bridgeChoiceSurfaceId = semanticProgramLookupPublishedBridgePathChoiceStdlibSurfaceId(
      semanticProgram, semanticNodeId);
  return out;
}

std::string resolveCallTargetPathFromFacts(const HirLowerContext &ctx,
                                           const Expr &expr,
                                           const std::vector<HirExprId> &argIds) {
  std::string spPath;
  if (expr.semanticNodeId != 0) {
    if (!expr.isMethodCall) {
      if (const auto it = ctx.facts.bridgeChoiceByExprId.find(expr.semanticNodeId);
          it != ctx.facts.bridgeChoiceByExprId.end() && it->second != nullptr) {
        spPath = resolveSemanticSymbol(ctx.semanticProgram, {}, it->second->chosenPathId);
      }
      if (spPath.empty()) {
        if (const auto it = ctx.facts.directCallByExprId.find(expr.semanticNodeId);
            it != ctx.facts.directCallByExprId.end() && it->second != nullptr) {
          spPath = resolveSemanticSymbol(ctx.semanticProgram, {}, it->second->resolvedPathId);
        }
      }
    } else {
      if (const auto it = ctx.facts.methodCallByExprId.find(expr.semanticNodeId);
          it != ctx.facts.methodCallByExprId.end() && it->second != nullptr) {
        spPath = resolveSemanticSymbol(ctx.semanticProgram, {}, it->second->resolvedPathId);
      }
    }
    if (spPath.empty()) {
      if (const auto it = ctx.facts.queryByExprId.find(expr.semanticNodeId);
          it != ctx.facts.queryByExprId.end() && it->second != nullptr) {
        spPath = resolveSemanticSymbol(ctx.semanticProgram, {}, it->second->resolvedPathId);
      }
    }
  }

  if (!spPath.empty()) {
    const std::string &astResolved = expr.resolvedCallPath();
    if (!astResolved.empty() && astResolved != spPath && astResolved.size() > spPath.size() + 2 &&
        astResolved.compare(0, spPath.size(), spPath) == 0 &&
        astResolved.compare(spPath.size(), 2, "__") == 0) {
      return astResolved;
    }
    return spPath;
  }

  if (!expr.resolvedCallPath().empty()) {
    return expr.resolvedCallPath();
  }

  if (expr.isMethodCall && !argIds.empty()) {
    if (const HirExpr *recv = ctx.getExpr(argIds.front())) {
      const std::string ownerStruct = extractStructPathFromTypeId(ctx, recv->typeId);
      if (!ownerStruct.empty()) {
        const std::string candidate = ownerStruct + "/" + expr.name();
        if (ctx.functionDefIdByPath.count(candidate) > 0 ||
            ctx.overloadCandidatesByBase.count(candidate) > 0) {
          return candidate;
        }
      }
    }
  }

  const std::string scopePrefix =
      expr.namespacePrefix().empty() ? ctx.currentNamespacePrefix : expr.namespacePrefix();
  return resolvePathWithScope(ctx, expr.name(), scopePrefix);
}

std::optional<StdlibSurfaceId> findStdlibSurfaceForExpr(const HirLowerContext &ctx,
                                                        const Expr &expr) {
  if (expr.semanticNodeId == 0) {
    return std::nullopt;
  }
  if (!expr.isMethodCall) {
    if (const auto it = ctx.facts.directCallByExprId.find(expr.semanticNodeId);
        it != ctx.facts.directCallByExprId.end() && it->second != nullptr) {
      return it->second->stdlibSurfaceId;
    }
    if (const auto it = ctx.facts.bridgeChoiceByExprId.find(expr.semanticNodeId);
        it != ctx.facts.bridgeChoiceByExprId.end() && it->second != nullptr) {
      return it->second->stdlibSurfaceId;
    }
  } else {
    if (const auto it = ctx.facts.methodCallByExprId.find(expr.semanticNodeId);
        it != ctx.facts.methodCallByExprId.end() && it->second != nullptr) {
      return it->second->stdlibSurfaceId;
    }
  }
  return std::nullopt;
}

bool lowerExplicitTemplateArgs(HirLowerContext &ctx,
                               const Expr &expr,
                               std::vector<TypeId> &typeArgsOut) {
  typeArgsOut.clear();
  typeArgsOut.reserve(expr.templateArgs().size());
  const std::string scopePrefix =
      expr.namespacePrefix().empty() ? ctx.currentNamespacePrefix : expr.namespacePrefix();
  for (const std::string &rawArg : expr.templateArgs()) {
    TypeId tid = internResolvedTypeText(ctx, rawArg, scopePrefix);
    if (tid == InvalidTypeId) {
      ctx.error = "failed to resolve template type argument in HIR lowering: " + rawArg;
      return false;
    }
    typeArgsOut.push_back(tid);
  }
  return true;
}

bool lowerBlockBodyStatementsAndValue(HirLowerContext &ctx,
                                      const std::vector<Expr> &items,
                                      std::vector<HirStmtId> &stmtsOut,
                                      HirExprId &valueExprOut,
                                      TypeId &valueTypeOut,
                                      bool pushScope) {
  stmtsOut.clear();
  valueExprOut = InvalidHirExprId;
  valueTypeOut = ctx.builtins.voidId;

  if (pushScope) {
    ctx.localScope.pushFrame();
  }
  for (size_t i = 0; i < items.size(); ++i) {
    const Expr &item = items[i];
    if (isSyntheticValueBinding(item)) {
      HirExprId valId = InvalidHirExprId;
      if (!lowerExprToHir(ctx, item.args().front(), valId)) {
        if (pushScope) {
          ctx.localScope.popFrame();
        }
        return false;
      }
      valueExprOut = valId;
      if (const HirExpr *val = ctx.getExpr(valId); val != nullptr && val->typeId != InvalidTypeId) {
        valueTypeOut = val->typeId;
      }
      continue;
    }
    const bool isLast = (i + 1 == items.size());
    if (isLast && isSimpleExprCall(item, call_names::Return) && item.args().size() <= 1) {
      HirStmtId stmtId = InvalidHirStmtId;
      if (!lowerStmtToHir(ctx, item, stmtId)) {
        if (pushScope) {
          ctx.localScope.popFrame();
        }
        return false;
      }
      stmtsOut.push_back(stmtId);
      if (item.args().size() == 1) {
        if (const HirStmt *st = ctx.module.findStmt(stmtId)) {
          if (const auto *ret = std::get_if<HirReturnStmt>(&st->payload);
              ret != nullptr && ret->value != InvalidHirExprId) {
            valueExprOut = ret->value;
            if (const HirExpr *v = ctx.getExpr(ret->value)) {
              valueTypeOut = v->typeId;
            }
          }
        }
      }
      continue;
    }
    const bool isValueIf = isSimpleExprCall(item, call_names::If) &&
                           (item.args().size() >= 3 || item.hasBodyArguments ||
                            !item.bodyArguments().empty());
    if (isLast && !item.isBinding &&
        (!isSimpleExprCall(item, call_names::If) || isValueIf) &&
        !isSimpleExprCall(item, call_names::Loop) && !isSimpleExprCall(item, call_names::While) &&
        !isSimpleExprCall(item, call_names::For) && !isSimpleExprCall(item, call_names::Repeat)) {
      HirExprId valId = InvalidHirExprId;
      if (!lowerExprToHir(ctx, item, valId)) {
        if (pushScope) {
          ctx.localScope.popFrame();
        }
        return false;
      }
      valueExprOut = valId;
      if (const HirExpr *val = ctx.getExpr(valId); val != nullptr && val->typeId != InvalidTypeId) {
        valueTypeOut = val->typeId;
      }
      continue;
    }
    HirStmtId stmtId = InvalidHirStmtId;
    if (!lowerStmtToHir(ctx, item, stmtId)) {
      if (pushScope) {
        ctx.localScope.popFrame();
      }
      return false;
    }
    stmtsOut.push_back(stmtId);
  }
  if (pushScope) {
    ctx.localScope.popFrame();
  }
  return true;
}

bool lowerControlFlowBlockExpr(HirLowerContext &ctx,
                               const Expr &blockEnvelope,
                               bool expectValue,
                               HirExprId &blockExprIdOut) {
  if (!isBlockEnvelopeExpr(blockEnvelope) && !isSimpleExprCall(blockEnvelope, call_names::Block)) {
    return lowerExprToHir(ctx, blockEnvelope, blockExprIdOut);
  }

  HirBlockExpr blockPayload;
  TypeId valueTypeId = ctx.builtins.voidId;
  if (expectValue) {
    if (!lowerBlockBodyStatementsAndValue(ctx,
                                          blockEnvelope.bodyArguments(),
                                          blockPayload.stmts,
                                          blockPayload.valueExpr,
                                          valueTypeId,
                                          true)) {
      return false;
    }
  } else {
    if (!lowerBlockStmtsToHir(ctx, blockEnvelope.bodyArguments(), blockPayload.stmts, true)) {
      return false;
    }
  }

  HirExpr hir;
  hir.typeId = valueTypeId;
  hir.span = {blockEnvelope.sourceLine, blockEnvelope.sourceColumn};
  hir.semanticNodeId = blockEnvelope.semanticNodeId;
  hir.payload = std::move(blockPayload);
  blockExprIdOut = ctx.addExpr(std::move(hir));
  return true;
}

bool lowerExprToHir(HirLowerContext &ctx, const Expr &expr, HirExprId &exprIdOut) {
  switch (expr.kind()) {
  case Expr::Kind::Literal: {
    HirExpr hir;
    hir.typeId = internResolvedTypeText(ctx, expr.integerTypeName(), ctx.currentNamespacePrefix);
    hir.span = {expr.sourceLine, expr.sourceColumn};
    hir.semanticNodeId = expr.semanticNodeId;
    hir.payload = HirIntLiteralExpr{
        .value = expr.literalValue(),
        .width = static_cast<uint8_t>(expr.intWidth),
        .isUnsigned = expr.isUnsigned,
        .hasImplicitSuffix = expr.hasImplicitSuffix,
    };
    exprIdOut = ctx.addExpr(std::move(hir));
    return true;
  }
  case Expr::Kind::BoolLiteral: {
    HirExpr hir;
    hir.typeId = ctx.builtins.boolId;
    hir.span = {expr.sourceLine, expr.sourceColumn};
    hir.semanticNodeId = expr.semanticNodeId;
    hir.payload = HirBoolLiteralExpr{expr.boolValue};
    exprIdOut = ctx.addExpr(std::move(hir));
    return true;
  }
  case Expr::Kind::FloatLiteral: {
    HirExpr hir;
    hir.typeId = (expr.floatWidth == 64) ? ctx.builtins.f64Id : ctx.builtins.f32Id;
    hir.span = {expr.sourceLine, expr.sourceColumn};
    hir.semanticNodeId = expr.semanticNodeId;
    hir.payload = HirFloatLiteralExpr{
        .textId = ctx.intern(expr.floatValue()),
        .width = static_cast<uint8_t>(expr.floatWidth),
    };
    exprIdOut = ctx.addExpr(std::move(hir));
    return true;
  }
  case Expr::Kind::StringLiteral: {
    HirExpr hir;
    hir.typeId = ctx.builtins.stringId;
    hir.span = {expr.sourceLine, expr.sourceColumn};
    hir.semanticNodeId = expr.semanticNodeId;
    hir.payload = HirStringLiteralExpr{ctx.intern(expr.stringValue())};
    exprIdOut = ctx.addExpr(std::move(hir));
    return true;
  }
  case Expr::Kind::Name:
    return lowerNameExpr(ctx, expr, exprIdOut);
  case Expr::Kind::Call:
    break;
  }

  if (expr.isLambda) {
    return lowerLambdaExpr(ctx, expr, {}, exprIdOut);
  }
  if (expr.isFieldAccess) {
    return lowerFieldAccessExpr(ctx, expr, exprIdOut);
  }
  if (const HirStruct *sumStruct = tryResolveSumTargetForExpr(ctx, expr)) {
    return lowerSumConstructExpr(ctx, expr, *sumStruct, exprIdOut);
  }
  if (!expr.isMethodCall && isSimpleExprCall(expr, call_names::If)) {
    return lowerIfExpr(ctx, expr, exprIdOut);
  }
  if (!expr.isMethodCall && isSimpleExprCall(expr, call_names::Block) && expr.args().empty()) {
    return lowerControlFlowBlockExpr(ctx, expr, true, exprIdOut);
  }
  if (!expr.isMethodCall && isSimpleExprCall(expr, call_names::Match)) {
    HirExprId scrutineeId = InvalidHirExprId;
    if (expr.args().empty() || !lowerExprToHir(ctx, expr.args().front(), scrutineeId)) {
      return false;
    }
    std::vector<HirMatchCase> cases;
    TypeId resType = ctx.builtins.voidId;
    if (!lowerMatchCasesToHir(ctx, expr, cases, resType)) {
      return false;
    }
    HirExpr hir;
    hir.typeId = resType;
    hir.span = {expr.sourceLine, expr.sourceColumn};
    hir.semanticNodeId = expr.semanticNodeId;
    hir.payload = HirMatchExpr{scrutineeId, std::move(cases)};
    exprIdOut = ctx.addExpr(std::move(hir));
    return true;
  }
  if (!expr.isMethodCall && isSimpleExprCall(expr, call_names::Pick) &&
      (expr.hasBodyArguments || !expr.bodyArguments().empty())) {
    DefId sumDefId = InvalidDefId;
    HirExprId scrutineeId = InvalidHirExprId;
    std::vector<HirPickArm> arms;
    TypeId resType = ctx.builtins.voidId;
    if (!lowerPickArmsToHir(ctx, expr, sumDefId, scrutineeId, arms, resType)) {
      return false;
    }
    HirExpr hir;
    hir.typeId = resType;
    hir.span = {expr.sourceLine, expr.sourceColumn};
    hir.semanticNodeId = expr.semanticNodeId;
    hir.payload = HirPickExpr{scrutineeId, sumDefId, std::move(arms)};
    exprIdOut = ctx.addExpr(std::move(hir));
    return true;
  }
  if (isBlockEnvelopeExpr(expr) && expr.name().empty()) {
    return lowerControlFlowBlockExpr(ctx, expr, true, exprIdOut);
  }

  std::vector<TypeId> explicitTypeArgs;
  if (!lowerExplicitTemplateArgs(ctx, expr, explicitTypeArgs)) {
    return false;
  }

  std::vector<HirExprId> argIds;
  argIds.reserve(expr.args().size());
  for (size_t i = 0; i < expr.args().size(); ++i) {
    const Expr &arg = expr.args()[i];
    HirExprId argId = InvalidHirExprId;
    if (arg.isLambda) {
      std::vector<TypeId> expectedLambdaParams;
      extractResultLambdaExpectedParamTypes(ctx, expr, argIds, expectedLambdaParams);
      if (!lowerLambdaExpr(ctx, arg, expectedLambdaParams, argId)) {
        return false;
      }
    } else if (!lowerExprToHir(ctx, arg, argId)) {
      if (i == 0 && expr.isMethodCall && arg.kind() == Expr::Kind::Name &&
          (arg.name() == "Result" || arg.name() == "File" || arg.name() == "FileError" ||
           ctx.facts.methodCallByExprId.count(expr.semanticNodeId) > 0 ||
           ctx.facts.queryByExprId.count(expr.semanticNodeId) > 0)) {
        ctx.error.clear();
        const std::string scopePrefix =
            arg.namespacePrefix().empty() ? ctx.currentNamespacePrefix : arg.namespacePrefix();
        TypeId refTypeId = internResolvedTypeText(ctx, arg.name(), scopePrefix);
        if (refTypeId == InvalidTypeId) {
          refTypeId = ctx.builtins.voidId;
        }
        HirExpr typeRef;
        typeRef.typeId = refTypeId;
        typeRef.span = {arg.sourceLine, arg.sourceColumn};
        typeRef.semanticNodeId = arg.semanticNodeId;
        typeRef.payload = HirTypeRefExpr{refTypeId, InvalidDefId, ctx.intern(arg.name())};
        argId = ctx.addExpr(std::move(typeRef));
      } else {
        return false;
      }
    }
    argIds.push_back(argId);
  }

  std::vector<SymbolId> argNameIds;
  argNameIds.reserve(expr.argNames().size());
  for (const auto &argName : expr.argNames()) {
    argNameIds.push_back(argName.has_value() ? ctx.intern(*argName) : InvalidSymbolId);
  }

  std::vector<HirStmtId> bodyStmts;
  if (!expr.bodyArguments().empty()) {
    if (!lowerBlockStmtsToHir(ctx, expr.bodyArguments(), bodyStmts, true)) {
      return false;
    }
  }

  const std::string resolvedPath = resolveCallTargetPathFromFacts(ctx, expr, argIds);
  const auto surfaceId = findStdlibSurfaceForExpr(ctx, expr);

  if (expr.isBraceConstructor ||
      (!resolvedPath.empty() && ctx.structDefIdByPath.count(resolvedPath) > 0 &&
       ctx.functionDefIdByPath.count(resolvedPath) == 0)) {
    const auto structIt = ctx.structDefIdByPath.find(resolvedPath);
    if (structIt != ctx.structDefIdByPath.end()) {
      const HirStruct *st = ctx.module.findStruct(structIt->second);
      HirExpr hir;
      hir.typeId = (st != nullptr && st->selfTypeId != InvalidTypeId)
                       ? st->selfTypeId
                       : internResolvedTypeText(ctx, resolvedPath, ctx.currentNamespacePrefix);
      if (!explicitTypeArgs.empty() && st != nullptr && st->specializationTypeArgs.empty()) {
        // Template arguments on the name of a struct that takes none name another type (`File<Read>(..)` next to a
        // struct `File`): the value has the type as spelled.
        std::string spelled = expr.name() + "<";
        for (size_t i = 0; i < explicitTypeArgs.size(); ++i) {
          spelled += (i == 0 ? "" : ", ") + std::string(ctx.module.typeText(explicitTypeArgs[i]));
        }
        spelled += ">";
        if (const TypeId spelledId =
                internResolvedTypeText(ctx, spelled, ctx.currentNamespacePrefix);
            spelledId != InvalidTypeId) {
          hir.typeId = spelledId;
        }
      }
      hir.span = {expr.sourceLine, expr.sourceColumn};
      hir.semanticNodeId = expr.semanticNodeId;
      hir.payload = HirConstructExpr{
          .structDefId = structIt->second,
          .structPathId = ctx.intern(resolvedPath),
          .args = std::move(argIds),
          .argNames = std::move(argNameIds),
          .bodyStmts = std::move(bodyStmts),
          .hasBodyArguments = expr.hasBodyArguments,
      };
      exprIdOut = ctx.addExpr(std::move(hir));
      return true;
    }
  }

  const TypeId expectedRetType = findExpectedExprTypeIdFromFacts(ctx, expr);
  const DefId calleeDefId =
      resolvedPath.empty()
          ? InvalidDefId
          : matchFunctionCandidate(
                ctx, expr, resolvedPath, explicitTypeArgs, argIds, expectedRetType);
  if (calleeDefId != InvalidDefId) {
    const HirFunction *callee = ctx.module.findFunction(calleeDefId);
    TypeId retType = (callee != nullptr) ? callee->returnTypeId : InvalidTypeId;
    if (retType == InvalidTypeId ||
        (retType == ctx.builtins.voidId && expectedRetType != InvalidTypeId &&
         expectedRetType != ctx.builtins.voidId)) {
      retType = expectedRetType != InvalidTypeId
                    ? expectedRetType
                    : inferBuiltinCallTypeId(ctx, expr, resolvedPath, explicitTypeArgs, argIds);
    }
    HirExpr hir;
    hir.typeId = retType;
    hir.span = {expr.sourceLine, expr.sourceColumn};
    hir.semanticNodeId = expr.semanticNodeId;
    hir.payload = HirCallExpr{
        .calleeDefId = calleeDefId,
        .calleePathId = callee != nullptr ? callee->fullPathId : ctx.intern(resolvedPath),
        .explicitTypeArgs = std::move(explicitTypeArgs),
        .args = std::move(argIds),
        .argNames = std::move(argNameIds),
        .bodyStmts = std::move(bodyStmts),
        .hasBodyArguments = expr.hasBodyArguments,
        .isMethodCall = expr.isMethodCall,
        .isSpread = expr.isSpread,
        .stdlibSurfaceId = surfaceId,
    };
    exprIdOut = ctx.addExpr(std::move(hir));
    return true;
  }

  const std::string builtinName = !resolvedPath.empty() ? resolvedPath : expr.name();
  const TypeId builtinType =
      inferBuiltinCallTypeId(ctx, expr, builtinName, explicitTypeArgs, argIds);
  HirExpr hir;
  hir.typeId = builtinType;
  hir.span = {expr.sourceLine, expr.sourceColumn};
  hir.semanticNodeId = expr.semanticNodeId;
  hir.payload = HirBuiltinCallExpr{
      .category = classifyBuiltinCategory(ctx, builtinName),
      .builtinNameId = ctx.intern(builtinName),
      .explicitTypeArgs = std::move(explicitTypeArgs),
      .args = std::move(argIds),
      .argNames = std::move(argNameIds),
      .bodyStmts = std::move(bodyStmts),
      .hasBodyArguments = expr.hasBodyArguments,
      .isMethodCall = expr.isMethodCall,
      .isSpread = expr.isSpread,
      .stdlibSurfaceId = surfaceId,
  };
  exprIdOut = ctx.addExpr(std::move(hir));
  return true;
}

} // namespace primec::hir_detail
