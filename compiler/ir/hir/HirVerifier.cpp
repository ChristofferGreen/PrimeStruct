#include "primec/hir/HirVerifier.h"

#include <string>
#include <unordered_set>
#include <vector>

namespace primec {
namespace {

struct VerifyContext {
  const HirModule &module;
  std::string &error;
  std::unordered_set<HirExprId> activeExprs;
  std::unordered_set<HirStmtId> activeStmts;
  std::string currentScope;
  const std::vector<HirLocalDecl> *activeLocals = nullptr;

  bool fail(const std::string &msg) {
    error = "HIR verification failed";
    if (!currentScope.empty()) {
      error += " in " + currentScope;
    }
    error += ": " + msg;
    return false;
  }

  bool checkTypeId(TypeId id, std::string_view context) {
    if (id == InvalidTypeId || module.types.resolve(id) == nullptr) {
      return fail(std::string("invalid TypeId in ") + std::string(context));
    }
    return true;
  }

  bool checkNonEmptySymbol(SymbolId id, std::string_view context) {
    if (id == InvalidSymbolId || module.symbols.resolve(id).empty()) {
      return fail(std::string("missing SymbolId in ") + std::string(context));
    }
    return true;
  }
};

bool verifyExpr(VerifyContext &ctx, HirExprId exprId);
bool verifyStmt(VerifyContext &ctx, HirStmtId stmtId);

bool verifyExpr(VerifyContext &ctx, HirExprId exprId) {
  if (exprId == InvalidHirExprId || ctx.module.findExpr(exprId) == nullptr) {
    return ctx.fail("out-of-range HirExprId");
  }
  if (!ctx.activeExprs.insert(exprId).second) {
    return ctx.fail("cycle in HirExpr graph");
  }
  struct ScopeGuard {
    std::unordered_set<HirExprId> &set;
    HirExprId id;
    ~ScopeGuard() {
      set.erase(id);
    }
  } guard{ctx.activeExprs, exprId};

  const HirExpr &expr = *ctx.module.findExpr(exprId);
  if (!ctx.checkTypeId(expr.typeId, "HirExpr")) {
    return false;
  }

  const bool ok = std::visit(
      [&](const auto &payload) -> bool {
        using T = std::decay_t<decltype(payload)>;
        if constexpr (std::is_same_v<T, HirIntLiteralExpr> ||
                      std::is_same_v<T, HirBoolLiteralExpr>) {
          return true;
        } else if constexpr (std::is_same_v<T, HirFloatLiteralExpr> ||
                             std::is_same_v<T, HirStringLiteralExpr>) {
          return payload.textId != InvalidSymbolId;
        } else if constexpr (std::is_same_v<T, HirLocalRefExpr>) {
          if (ctx.activeLocals == nullptr || payload.localId == InvalidLocalId ||
              static_cast<size_t>(payload.localId) > ctx.activeLocals->size()) {
            return ctx.fail("unresolved LocalId in HirLocalRefExpr");
          }
          return ctx.checkNonEmptySymbol(payload.nameId, "HirLocalRefExpr");
        } else if constexpr (std::is_same_v<T, HirDefRefExpr>) {
          if (payload.defId == InvalidDefId || ctx.module.findDefRef(payload.defId) == nullptr) {
            return ctx.fail("invalid DefId in HirDefRefExpr");
          }
          return ctx.checkNonEmptySymbol(payload.pathId, "HirDefRefExpr");
        } else if constexpr (std::is_same_v<T, HirTypeRefExpr>) {
          return ctx.checkTypeId(payload.referencedTypeId, "HirTypeRefExpr");
        } else if constexpr (std::is_same_v<T, HirFieldAccessExpr>) {
          const HirStruct *st = ctx.module.findStruct(payload.ownerStructDefId);
          if (st == nullptr) {
            return ctx.fail("invalid struct/field reference in HirFieldAccessExpr");
          }
          if (st->category == HirStructCategory::Enum) {
            if (!payload.isStatic || payload.fieldIndex >= st->enumEntries.size()) {
              return ctx.fail("invalid struct/field reference in HirFieldAccessExpr");
            }
          } else if (payload.fieldIndex >= st->fields.size()) {
            return ctx.fail("invalid struct/field reference in HirFieldAccessExpr");
          }
          if (payload.receiver == InvalidHirExprId) {
            return ctx.fail("missing receiver in HirFieldAccessExpr");
          }
          if (!verifyExpr(ctx, payload.receiver)) {
            return false;
          }
          return ctx.checkNonEmptySymbol(payload.fieldNameId, "HirFieldAccessExpr");
        } else if constexpr (std::is_same_v<T, HirConstructExpr>) {
          const HirStruct *st = ctx.module.findStruct(payload.structDefId);
          if (st == nullptr) {
            return ctx.fail("invalid structDefId in HirConstructExpr");
          }
          if (payload.sumVariantIndex.has_value()) {
            if (st->category != HirStructCategory::Sum ||
                *payload.sumVariantIndex >= st->sumVariants.size()) {
              return ctx.fail("sumVariantIndex out of range in HirConstructExpr");
            }
          }
          for (HirExprId argId : payload.args) {
            if (!verifyExpr(ctx, argId)) {
              return false;
            }
          }
          for (HirStmtId stmtId : payload.bodyStmts) {
            if (!verifyStmt(ctx, stmtId)) {
              return false;
            }
          }
          return ctx.checkNonEmptySymbol(payload.structPathId, "HirConstructExpr");
        } else if constexpr (std::is_same_v<T, HirCallExpr>) {
          if (ctx.module.findFunction(payload.calleeDefId) == nullptr) {
            return ctx.fail("invalid calleeDefId in HirCallExpr");
          }
          for (TypeId tid : payload.explicitTypeArgs) {
            if (!ctx.checkTypeId(tid, "HirCallExpr::explicitTypeArgs")) {
              return false;
            }
          }
          for (HirExprId argId : payload.args) {
            if (!verifyExpr(ctx, argId)) {
              return false;
            }
          }
          for (HirStmtId stmtId : payload.bodyStmts) {
            if (!verifyStmt(ctx, stmtId)) {
              return false;
            }
          }
          return ctx.checkNonEmptySymbol(payload.calleePathId, "HirCallExpr");
        } else if constexpr (std::is_same_v<T, HirBuiltinCallExpr>) {
          if (!ctx.checkNonEmptySymbol(payload.builtinNameId, "HirBuiltinCallExpr")) {
            return false;
          }
          for (TypeId tid : payload.explicitTypeArgs) {
            if (!ctx.checkTypeId(tid, "HirBuiltinCallExpr::explicitTypeArgs")) {
              return false;
            }
          }
          for (HirExprId argId : payload.args) {
            if (!verifyExpr(ctx, argId)) {
              return false;
            }
          }
          for (HirStmtId stmtId : payload.bodyStmts) {
            if (!verifyStmt(ctx, stmtId)) {
              return false;
            }
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirBlockExpr>) {
          for (HirStmtId stmtId : payload.stmts) {
            if (!verifyStmt(ctx, stmtId)) {
              return false;
            }
          }
          if (payload.valueExpr != InvalidHirExprId && !verifyExpr(ctx, payload.valueExpr)) {
            return false;
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirIfExpr>) {
          if (!verifyExpr(ctx, payload.condition) || !verifyExpr(ctx, payload.thenExpr)) {
            return false;
          }
          if (payload.elseExpr != InvalidHirExprId && !verifyExpr(ctx, payload.elseExpr)) {
            return false;
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirMatchExpr>) {
          if (!verifyExpr(ctx, payload.scrutinee)) {
            return false;
          }
          for (const auto &c : payload.cases) {
            if (!c.isElse && !verifyExpr(ctx, c.pattern)) {
              return false;
            }
            if (!verifyExpr(ctx, c.body)) {
              return false;
            }
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirPickExpr>) {
          const HirStruct *sum = ctx.module.findStruct(payload.sumDefId);
          if (sum == nullptr || sum->category != HirStructCategory::Sum) {
            return ctx.fail("invalid sumDefId in HirPickExpr");
          }
          if (!verifyExpr(ctx, payload.scrutinee)) {
            return false;
          }
          for (const auto &arm : payload.arms) {
            if (arm.variantIndex >= sum->sumVariants.size()) {
              return ctx.fail("pick arm variantIndex out of range");
            }
            if (arm.payloadLocalId != InvalidLocalId &&
                (ctx.activeLocals == nullptr ||
                 static_cast<size_t>(arm.payloadLocalId) > ctx.activeLocals->size())) {
              return ctx.fail("pick arm payloadLocalId out of range");
            }
            if (!verifyExpr(ctx, arm.body)) {
              return false;
            }
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirLambdaExpr>) {
          if (!ctx.checkTypeId(payload.resultTypeId, "HirLambdaExpr::resultTypeId")) {
            return false;
          }
          for (LocalId paramId : payload.paramLocalIds) {
            if (ctx.activeLocals == nullptr || paramId == InvalidLocalId ||
                static_cast<size_t>(paramId) > ctx.activeLocals->size()) {
              return ctx.fail("unresolved paramLocalId in HirLambdaExpr");
            }
          }
          for (HirStmtId stmtId : payload.initCaptureStmts) {
            if (!verifyStmt(ctx, stmtId)) {
              return false;
            }
          }
          for (HirStmtId stmtId : payload.bodyStmts) {
            if (!verifyStmt(ctx, stmtId)) {
              return false;
            }
          }
          if (payload.valueExpr != InvalidHirExprId && !verifyExpr(ctx, payload.valueExpr)) {
            return false;
          }
          return true;
        } else {
          return false;
        }
      },
      expr.payload);
  return ok;
}

bool verifyStmt(VerifyContext &ctx, HirStmtId stmtId) {
  if (stmtId == InvalidHirStmtId || ctx.module.findStmt(stmtId) == nullptr) {
    return ctx.fail("out-of-range HirStmtId");
  }
  if (!ctx.activeStmts.insert(stmtId).second) {
    return ctx.fail("cycle in HirStmt graph");
  }
  struct ScopeGuard {
    std::unordered_set<HirStmtId> &set;
    HirStmtId id;
    ~ScopeGuard() {
      set.erase(id);
    }
  } guard{ctx.activeStmts, stmtId};

  const HirStmt &stmt = *ctx.module.findStmt(stmtId);
  return std::visit(
      [&](const auto &payload) -> bool {
        using T = std::decay_t<decltype(payload)>;
        if constexpr (std::is_same_v<T, HirBindingStmt>) {
          if (ctx.activeLocals == nullptr || payload.localId == InvalidLocalId ||
              static_cast<size_t>(payload.localId) > ctx.activeLocals->size()) {
            return ctx.fail("invalid localId in HirBindingStmt");
          }
          for (HirExprId argId : payload.initArgs) {
            if (!verifyExpr(ctx, argId)) {
              return false;
            }
          }
          for (HirStmtId subId : payload.initBodyStmts) {
            if (!verifyStmt(ctx, subId)) {
              return false;
            }
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirExprStmt>) {
          return verifyExpr(ctx, payload.expr);
        } else if constexpr (std::is_same_v<T, HirReturnStmt>) {
          return payload.value == InvalidHirExprId || verifyExpr(ctx, payload.value);
        } else if constexpr (std::is_same_v<T, HirBlockStmt>) {
          for (HirStmtId subId : payload.stmts) {
            if (!verifyStmt(ctx, subId)) {
              return false;
            }
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirIfStmt>) {
          if (!verifyExpr(ctx, payload.condition)) {
            return false;
          }
          for (HirStmtId subId : payload.thenStmts) {
            if (!verifyStmt(ctx, subId)) {
              return false;
            }
          }
          for (HirStmtId subId : payload.elseStmts) {
            if (!verifyStmt(ctx, subId)) {
              return false;
            }
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirLoopStmt>) {
          if (payload.initStmt != InvalidHirStmtId && !verifyStmt(ctx, payload.initStmt)) {
            return false;
          }
          if (payload.conditionBindingStmt != InvalidHirStmtId &&
              !verifyStmt(ctx, payload.conditionBindingStmt)) {
            return false;
          }
          if (!verifyExpr(ctx, payload.conditionOrCount)) {
            return false;
          }
          if (payload.stepStmt != InvalidHirStmtId && !verifyStmt(ctx, payload.stepStmt)) {
            return false;
          }
          for (HirStmtId subId : payload.bodyStmts) {
            if (!verifyStmt(ctx, subId)) {
              return false;
            }
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirMatchStmt>) {
          if (!verifyExpr(ctx, payload.scrutinee)) {
            return false;
          }
          for (const auto &c : payload.cases) {
            if (!c.isElse && !verifyExpr(ctx, c.pattern)) {
              return false;
            }
            if (!verifyExpr(ctx, c.body)) {
              return false;
            }
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirPickStmt>) {
          const HirStruct *sum = ctx.module.findStruct(payload.sumDefId);
          if (sum == nullptr || sum->category != HirStructCategory::Sum) {
            return ctx.fail("invalid sumDefId in HirPickStmt");
          }
          if (!verifyExpr(ctx, payload.scrutinee)) {
            return false;
          }
          for (const auto &arm : payload.arms) {
            if (arm.variantIndex >= sum->sumVariants.size()) {
              return ctx.fail("pick arm variantIndex out of range");
            }
            if (arm.payloadLocalId != InvalidLocalId &&
                (ctx.activeLocals == nullptr ||
                 static_cast<size_t>(arm.payloadLocalId) > ctx.activeLocals->size())) {
              return ctx.fail("pick arm payloadLocalId out of range");
            }
            if (!verifyExpr(ctx, arm.body)) {
              return false;
            }
          }
          return true;
        } else if constexpr (std::is_same_v<T, HirLambdaExpr>) {
          if (!ctx.checkTypeId(payload.resultTypeId, "HirLambdaExpr::resultTypeId")) {
            return false;
          }
          for (LocalId paramId : payload.paramLocalIds) {
            if (ctx.activeLocals == nullptr || paramId == InvalidLocalId ||
                static_cast<size_t>(paramId) > ctx.activeLocals->size()) {
              return ctx.fail("unresolved paramLocalId in HirLambdaExpr");
            }
          }
          for (HirStmtId stmtId : payload.initCaptureStmts) {
            if (!verifyStmt(ctx, stmtId)) {
              return false;
            }
          }
          for (HirStmtId stmtId : payload.bodyStmts) {
            if (!verifyStmt(ctx, stmtId)) {
              return false;
            }
          }
          if (payload.valueExpr != InvalidHirExprId && !verifyExpr(ctx, payload.valueExpr)) {
            return false;
          }
          return true;
        } else {
          return false;
        }
      },
      stmt.payload);
}

// The AST facts name their children by node id: each id must have its own entry, and a transform must be named.
bool verifyAstFacts(VerifyContext &ctx) {
  const HirModule &module = ctx.module;
  const auto checkChildren = [&](const std::vector<uint64_t> &ids, std::string_view what) {
    for (const uint64_t id : ids) {
      if (id != 0 && module.astNode(id) == nullptr) {
        return ctx.fail(std::string("HirModule::astNodes has no entry for a ") + std::string(what));
      }
    }
    return true;
  };
  const auto checkTransforms = [&](const std::vector<HirAstTransform> &transforms,
                                   std::string_view what) {
    for (const HirAstTransform &transform : transforms) {
      if (!ctx.checkNonEmptySymbol(transform.nameId, what)) {
        return false;
      }
    }
    return true;
  };
  if (!module.astNodeIdConflicts.empty()) {
    ctx.currentScope = "HirModule::astNodes";
    return ctx.fail("semanticNodeId " + std::to_string(module.astNodeIdConflicts.front()) +
                    " names two different AST nodes");
  }
  for (const auto &[id, node] : module.astNodes) {
    ctx.currentScope = "HirModule::astNodes";
    if (id == 0 || !checkChildren(node.argNodeIds, "call argument") ||
        !checkChildren(node.bodyArgumentNodeIds, "body argument") ||
        !checkTransforms(node.transforms, "HirAstNode transform name")) {
      return ctx.fail("an AST node entry is not keyed by a node id or names a missing child");
    }
    if (!node.argNameIds.empty() && node.argNameIds.size() != node.argNodeIds.size()) {
      return ctx.fail("an AST node has labels for a different number of arguments");
    }
  }
  for (const auto &[id, callable] : module.astCallables) {
    ctx.currentScope = "HirModule::astCallables";
    if (id == 0 || !checkChildren(callable.parameterNodeIds, "parameter") ||
        !checkChildren(callable.statementNodeIds, "statement") ||
        (callable.returnNodeId != 0 && module.astNode(callable.returnNodeId) == nullptr) ||
        !checkTransforms(callable.transforms, "HirAstCallable transform name") ||
        !ctx.checkNonEmptySymbol(callable.fullPathId, "HirAstCallable::fullPathId")) {
      return ctx.fail("an AST callable entry is not keyed by a node id or names a missing child");
    }
  }
  ctx.currentScope.clear();
  return true;
}

} // namespace

bool verifyHirModule(const HirModule &module, std::string &errorOut) {
  errorOut.clear();
  VerifyContext ctx{module, errorOut, {}, {}, {}, nullptr};

  if (module.hasSoftwareNumericType &&
      !ctx.checkNonEmptySymbol(module.firstSoftwareNumericTypeId,
                               "HirModule::firstSoftwareNumericTypeId")) {
    return false;
  }
  if ((module.hasRuntimeReflectionPath || module.runtimeReflectionUsesObjectTable) &&
      !ctx.checkNonEmptySymbol(module.firstRuntimeReflectionPathId,
                               "HirModule::firstRuntimeReflectionPathId")) {
    return false;
  }
  for (const auto &[aliasId, targetId] : module.importAliasTargets) {
    if (!ctx.checkNonEmptySymbol(aliasId, "HirModule::importAliasTargets key") ||
        !ctx.checkNonEmptySymbol(targetId, "HirModule::importAliasTargets value")) {
      return false;
    }
  }
  if (module.entryDefId != InvalidDefId && module.findFunction(module.entryDefId) == nullptr) {
    return ctx.fail("entryDefId does not refer to a valid HirFunction");
  }

  for (const HirStruct &st : module.structs) {
    ctx.currentScope = std::string(module.resolveSymbol(st.fullPathId));
    ctx.activeLocals = &st.fieldInitLocals;
    if (st.id == InvalidDefId || module.findStruct(st.id) != &st) {
      return ctx.fail("struct DefId table mismatch");
    }
    if (!ctx.checkNonEmptySymbol(st.fullPathId, "HirStruct::fullPathId") ||
        !ctx.checkTypeId(st.selfTypeId, "HirStruct::selfTypeId")) {
      return false;
    }
    for (size_t i = 0; i < st.fieldInitLocals.size(); ++i) {
      const HirLocalDecl &loc = st.fieldInitLocals[i];
      if (loc.localId != static_cast<LocalId>(i + 1)) {
        return ctx.fail("non-contiguous LocalId in HirStruct::fieldInitLocals");
      }
      if (!ctx.checkNonEmptySymbol(loc.nameId, "HirStruct fieldInitLocal nameId") ||
          !ctx.checkTypeId(loc.typeId, "HirStruct fieldInitLocal typeId")) {
        return false;
      }
    }
    for (size_t i = 0; i < st.fields.size(); ++i) {
      const HirStructField &f = st.fields[i];
      if (!ctx.checkNonEmptySymbol(f.nameId, "HirStructField::nameId") ||
          !ctx.checkTypeId(f.typeId, "HirStructField::typeId")) {
        return false;
      }
      if (f.fieldIndex != i) {
        return ctx.fail("non-contiguous fieldIndex on HirStructField");
      }
      for (HirExprId argId : f.defaultInitArgs) {
        if (!verifyExpr(ctx, argId)) {
          return false;
        }
      }
      for (HirStmtId stmtId : f.defaultInitBodyStmts) {
        if (!verifyStmt(ctx, stmtId)) {
          return false;
        }
      }
    }
    for (const HirSumVariant &v : st.sumVariants) {
      if (!ctx.checkNonEmptySymbol(v.nameId, "HirSumVariant::nameId")) {
        return false;
      }
      if (v.hasPayload && !ctx.checkTypeId(v.payloadTypeId, "HirSumVariant::payloadTypeId")) {
        return false;
      }
    }
  }

  for (const HirFunction &fn : module.functions) {
    ctx.currentScope = std::string(module.resolveSymbol(fn.fullPathId));
    ctx.activeLocals = &fn.locals;
    if (fn.id == InvalidDefId || module.findFunction(fn.id) != &fn) {
      return ctx.fail("function DefId table mismatch");
    }
    if (!ctx.checkNonEmptySymbol(fn.fullPathId, "HirFunction::fullPathId") ||
        !ctx.checkTypeId(fn.returnTypeId, "HirFunction::returnTypeId")) {
      return false;
    }
    if (fn.ownerStructDefId != InvalidDefId && module.findStruct(fn.ownerStructDefId) == nullptr) {
      return ctx.fail("invalid ownerStructDefId on HirFunction");
    }
    for (size_t i = 0; i < fn.locals.size(); ++i) {
      const HirLocalDecl &loc = fn.locals[i];
      if (loc.localId != static_cast<LocalId>(i + 1)) {
        return ctx.fail("non-contiguous LocalId in HirFunction::locals");
      }
      if (!ctx.checkNonEmptySymbol(loc.nameId, "HirLocalDecl::nameId") ||
          !ctx.checkTypeId(loc.typeId, "HirLocalDecl::typeId")) {
        return false;
      }
      for (HirExprId argId : loc.defaultInitArgs) {
        if (!verifyExpr(ctx, argId)) {
          return false;
        }
      }
      for (HirStmtId stmtId : loc.defaultInitBodyStmts) {
        if (!verifyStmt(ctx, stmtId)) {
          return false;
        }
      }
    }
    for (LocalId paramId : fn.paramLocalIds) {
      if (fn.findLocal(paramId) == nullptr) {
        return ctx.fail("invalid paramLocalId in HirFunction");
      }
    }
    for (HirStmtId stmtId : fn.bodyStmts) {
      if (!verifyStmt(ctx, stmtId)) {
        return false;
      }
    }
    if (fn.returnExpr != InvalidHirExprId && !verifyExpr(ctx, fn.returnExpr)) {
      return false;
    }
  }

  for (const HirExecution &exec : module.executions) {
    ctx.currentScope = std::string(module.resolveSymbol(exec.fullPathId));
    ctx.activeLocals = &exec.locals;
    if (exec.id == InvalidDefId || module.findExecution(exec.id) != &exec) {
      return ctx.fail("execution DefId table mismatch");
    }
    if (!ctx.checkNonEmptySymbol(exec.fullPathId, "HirExecution::fullPathId")) {
      return false;
    }
    for (size_t i = 0; i < exec.locals.size(); ++i) {
      const HirLocalDecl &loc = exec.locals[i];
      if (loc.localId != static_cast<LocalId>(i + 1)) {
        return ctx.fail("non-contiguous LocalId in HirExecution::locals");
      }
      if (!ctx.checkNonEmptySymbol(loc.nameId, "HirExecution local nameId") ||
          !ctx.checkTypeId(loc.typeId, "HirExecution local typeId")) {
        return false;
      }
    }
    for (HirExprId argId : exec.arguments) {
      if (!verifyExpr(ctx, argId)) {
        return false;
      }
    }
    for (HirStmtId stmtId : exec.bodyStmts) {
      if (!verifyStmt(ctx, stmtId)) {
        return false;
      }
    }
  }

  for (HirExprId id = 1; id <= module.exprs.size(); ++id) {
    const HirExpr *e = module.findExpr(id);
    if (e == nullptr || !ctx.checkTypeId(e->typeId, "HirModule::exprs")) {
      return false;
    }
  }

  return verifyAstFacts(ctx);
}

} // namespace primec
