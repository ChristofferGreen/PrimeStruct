#include "HirLowererInternal.h"

#include "primec/support/CallNames.h"

namespace primec::hir_detail {

namespace {

bool isSimpleStmtCall(const Expr &expr, std::string_view target) {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall ||
      expr.name().empty()) {
    return false;
  }
  return isSingleSegmentName(expr.name(), target);
}

bool isBlockEnvelopeStmt(const Expr &expr) {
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

bool lowerBranchStmts(HirLowerContext &ctx,
                      const Expr &branchExpr,
                      std::vector<HirStmtId> &stmtsOut) {
  if (isBlockEnvelopeStmt(branchExpr) ||
      (isSimpleStmtCall(branchExpr, call_names::Block) && branchExpr.args().empty())) {
    return lowerBlockStmtsToHir(ctx, branchExpr.bodyArguments(), stmtsOut, true);
  }
  HirStmtId singleStmt = InvalidHirStmtId;
  if (!lowerStmtToHir(ctx, branchExpr, singleStmt)) {
    return false;
  }
  stmtsOut.push_back(singleStmt);
  return true;
}

} // namespace

bool lowerBlockStmtsToHir(HirLowerContext &ctx,
                          const std::vector<Expr> &stmts,
                          std::vector<HirStmtId> &outStmtIds,
                          bool pushScope) {
  outStmtIds.clear();
  outStmtIds.reserve(stmts.size());
  if (pushScope) {
    ctx.localScope.pushFrame();
  }
  for (const Expr &stmt : stmts) {
    HirStmtId stmtId = InvalidHirStmtId;
    if (!lowerStmtToHir(ctx, stmt, stmtId)) {
      if (pushScope) {
        ctx.localScope.popFrame();
      }
      return false;
    }
    outStmtIds.push_back(stmtId);
  }
  if (pushScope) {
    ctx.localScope.popFrame();
  }
  return true;
}

bool lowerStmtToHir(HirLowerContext &ctx, const Expr &stmt, HirStmtId &stmtIdOut) {
  HirStmt out;
  out.span = {stmt.sourceLine, stmt.sourceColumn};
  out.semanticNodeId = stmt.semanticNodeId;

  if (stmt.isBinding) {
    HirBindingStmt binding;
    const std::string nsPrefix =
        stmt.namespacePrefix().empty() ? ctx.currentNamespacePrefix : stmt.namespacePrefix();
    const TypeId preResolvedTypeId =
        tryResolveExplicitOrFactBindingTypeId(ctx, stmt, nsPrefix);
    binding.initArgs.reserve(stmt.args().size());
    for (const Expr &initArg : stmt.args()) {
      HirExprId argId = InvalidHirExprId;
      bool handled = false;
      if (preResolvedTypeId != InvalidTypeId && stmt.args().size() == 1) {
        if (!tryLowerSumInitializerForBinding(ctx, preResolvedTypeId, initArg, argId, handled)) {
          return false;
        }
      }
      if (!handled && !lowerExprToHir(ctx, initArg, argId)) {
        return false;
      }
      binding.initArgs.push_back(argId);
    }
    binding.initArgNames.reserve(stmt.argNames().size());
    for (const auto &argName : stmt.argNames()) {
      binding.initArgNames.push_back(argName.has_value() ? ctx.intern(*argName) : InvalidSymbolId);
    }
    if (!stmt.bodyArguments().empty()) {
      if (!lowerBlockStmtsToHir(ctx, stmt.bodyArguments(), binding.initBodyStmts, true)) {
        return false;
      }
    }
    binding.hasInitBodyArguments = stmt.hasBodyArguments;

    HirLocalDecl decl;
    decl.nameId = ctx.intern(stmt.name());
    decl.scopePathId = ctx.intern(ctx.currentScopePath);
    decl.typeId = (preResolvedTypeId != InvalidTypeId)
                      ? preResolvedTypeId
                      : resolveBindingTypeId(ctx, stmt, nsPrefix, binding.initArgs);
    extractBindingModifiers(stmt, decl);
    if (stmt.semanticNodeId != 0) {
      if (const auto bIt = ctx.facts.bindingByExprId.find(stmt.semanticNodeId);
          bIt != ctx.facts.bindingByExprId.end() && bIt->second != nullptr) {
        decl.isEntryArgString = bIt->second->isEntryArgString;
        decl.isUnsafeReference = bIt->second->isUnsafeReference;
        const std::string refRoot = resolveSemanticSymbol(
            ctx.semanticProgram, bIt->second->referenceRoot, bIt->second->referenceRootId);
        if (!refRoot.empty()) {
          decl.referenceRootId = ctx.intern(refRoot);
        }
      }
    }
    decl.span = out.span;
    decl.semanticNodeId = stmt.semanticNodeId;

    binding.localId = ctx.localScope.declare(std::move(decl), stmt.name());
    out.payload = std::move(binding);
    stmtIdOut = ctx.addStmt(std::move(out));
    return true;
  }

  if (!stmt.isMethodCall && isSimpleStmtCall(stmt, call_names::Return)) {
    HirReturnStmt ret;
    if (stmt.args().size() == 1) {
      if (!lowerExprToHir(ctx, stmt.args().front(), ret.value)) {
        return false;
      }
    } else if (!stmt.args().empty()) {
      ctx.error = "return statement expects 0 or 1 argument in HIR lowering";
      return false;
    }
    out.payload = std::move(ret);
    stmtIdOut = ctx.addStmt(std::move(out));
    return true;
  }

  if ((!stmt.isMethodCall && isSimpleStmtCall(stmt, call_names::Block) && stmt.args().empty()) ||
      (isBlockEnvelopeStmt(stmt) && stmt.name().empty())) {
    HirBlockStmt blk;
    if (!lowerBlockStmtsToHir(ctx, stmt.bodyArguments(), blk.stmts, true)) {
      return false;
    }
    out.payload = std::move(blk);
    stmtIdOut = ctx.addStmt(std::move(out));
    return true;
  }

  if (!stmt.isMethodCall && isSimpleStmtCall(stmt, call_names::If)) {
    if (stmt.args().size() < 2) {
      ctx.error = "if statement missing condition or branch in HIR lowering";
      return false;
    }
    HirIfStmt ifStmt;
    if (!lowerExprToHir(ctx, stmt.args()[0], ifStmt.condition)) {
      return false;
    }
    if (!lowerBranchStmts(ctx, stmt.args()[1], ifStmt.thenStmts)) {
      return false;
    }
    if (stmt.args().size() >= 3) {
      if (!lowerBranchStmts(ctx, stmt.args()[2], ifStmt.elseStmts)) {
        return false;
      }
    } else if (!stmt.bodyArguments().empty()) {
      if (!lowerBlockStmtsToHir(ctx, stmt.bodyArguments(), ifStmt.elseStmts, true)) {
        return false;
      }
    }
    out.payload = std::move(ifStmt);
    stmtIdOut = ctx.addStmt(std::move(out));
    return true;
  }

  if (!stmt.isMethodCall &&
      (isSimpleStmtCall(stmt, call_names::Loop) || isSimpleStmtCall(stmt, call_names::While) ||
       isSimpleStmtCall(stmt, call_names::Repeat))) {
    HirLoopStmt loop;
    if (isSimpleStmtCall(stmt, call_names::While)) {
      loop.kind = HirLoopKind::While;
    } else if (isSimpleStmtCall(stmt, call_names::Repeat)) {
      loop.kind = HirLoopKind::Repeat;
    } else {
      loop.kind = HirLoopKind::Loop;
    }
    if (stmt.args().empty()) {
      ctx.error = "loop/while/repeat statement missing count/condition in HIR lowering";
      return false;
    }
    if (!lowerExprToHir(ctx, stmt.args()[0], loop.conditionOrCount)) {
      return false;
    }
    if (stmt.args().size() >= 2) {
      if (!lowerBranchStmts(ctx, stmt.args()[1], loop.bodyStmts)) {
        return false;
      }
    } else if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      if (!lowerBlockStmtsToHir(ctx, stmt.bodyArguments(), loop.bodyStmts, true)) {
        return false;
      }
    } else {
      ctx.error = "loop/while/repeat statement missing body in HIR lowering";
      return false;
    }
    out.payload = std::move(loop);
    stmtIdOut = ctx.addStmt(std::move(out));
    return true;
  }

  if (!stmt.isMethodCall && isSimpleStmtCall(stmt, call_names::For)) {
    if (stmt.args().size() != 4) {
      ctx.error = "for statement requires init, condition, step, body in HIR lowering";
      return false;
    }
    ctx.localScope.pushFrame();
    HirLoopStmt loop;
    loop.kind = HirLoopKind::For;
    if (!lowerStmtToHir(ctx, stmt.args()[0], loop.initStmt)) {
      ctx.localScope.popFrame();
      return false;
    }
    if (stmt.args()[1].isBinding) {
      if (!lowerStmtToHir(ctx, stmt.args()[1], loop.conditionBindingStmt)) {
        ctx.localScope.popFrame();
        return false;
      }
      const HirStmt *condBindStmt = ctx.module.findStmt(loop.conditionBindingStmt);
      if (condBindStmt == nullptr) {
        ctx.localScope.popFrame();
        return false;
      }
      const auto *bindPayload = std::get_if<HirBindingStmt>(&condBindStmt->payload);
      const HirLocalDecl *decl =
          bindPayload != nullptr ? ctx.localScope.findDecl(bindPayload->localId) : nullptr;
      if (bindPayload == nullptr || decl == nullptr) {
        ctx.localScope.popFrame();
        return false;
      }
      HirExpr condRef;
      condRef.typeId = decl->typeId;
      condRef.span = {stmt.args()[1].sourceLine, stmt.args()[1].sourceColumn};
      condRef.semanticNodeId = stmt.args()[1].semanticNodeId;
      condRef.payload = HirLocalRefExpr{bindPayload->localId, decl->nameId};
      loop.conditionOrCount = ctx.addExpr(std::move(condRef));
    } else if (!lowerExprToHir(ctx, stmt.args()[1], loop.conditionOrCount)) {
      ctx.localScope.popFrame();
      return false;
    }
    if (!lowerStmtToHir(ctx, stmt.args()[2], loop.stepStmt)) {
      ctx.localScope.popFrame();
      return false;
    }
    if (!lowerBranchStmts(ctx, stmt.args()[3], loop.bodyStmts)) {
      ctx.localScope.popFrame();
      return false;
    }
    ctx.localScope.popFrame();
    out.payload = std::move(loop);
    stmtIdOut = ctx.addStmt(std::move(out));
    return true;
  }

  HirExprId exprId = InvalidHirExprId;
  if (!lowerExprToHir(ctx, stmt, exprId)) {
    return false;
  }
  out.payload = HirExprStmt{exprId};
  stmtIdOut = ctx.addStmt(std::move(out));
  return true;
}

} // namespace primec::hir_detail
