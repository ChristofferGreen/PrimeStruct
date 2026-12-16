#include "primec/hir/HirIndex.h"

namespace primec {

namespace {

void indexLocals(const std::vector<HirLocalDecl> &decls,
                 std::unordered_map<uint64_t, const HirLocalDecl *> &out) {
  for (const HirLocalDecl &decl : decls) {
    if (decl.semanticNodeId != 0) {
      out.emplace(decl.semanticNodeId, &decl);
    }
  }
}

} // namespace

HirIndex::HirIndex(const HirModule &module) : module_(&module) {
  exprs_.reserve(module.exprs.size());
  for (const HirExpr &expr : module.exprs) {
    if (expr.semanticNodeId != 0) {
      exprs_.emplace(expr.semanticNodeId, &expr);
    }
  }
  stmts_.reserve(module.stmts.size());
  for (const HirStmt &stmt : module.stmts) {
    if (stmt.semanticNodeId != 0) {
      stmts_.emplace(stmt.semanticNodeId, &stmt);
    }
  }
  for (const HirStruct &entry : module.structs) {
    indexLocals(entry.fieldInitLocals, locals_);
  }
  for (const HirFunction &function : module.functions) {
    indexLocals(function.locals, locals_);
  }
  for (const HirExecution &execution : module.executions) {
    indexLocals(execution.locals, locals_);
  }
}

const HirExpr *HirIndex::findExpr(uint64_t semanticNodeId) const noexcept {
  const auto it = exprs_.find(semanticNodeId);
  return it == exprs_.end() ? nullptr : it->second;
}

const HirStmt *HirIndex::findStmt(uint64_t semanticNodeId) const noexcept {
  const auto it = stmts_.find(semanticNodeId);
  return it == stmts_.end() ? nullptr : it->second;
}

const HirResolvedCallTargets *HirIndex::findCallTargets(uint64_t semanticNodeId) const noexcept {
  if (const HirExpr *expr = findExpr(semanticNodeId)) {
    return &expr->callTargets;
  }
  if (const HirStmt *stmt = findStmt(semanticNodeId)) {
    return &stmt->callTargets;
  }
  const auto it = module_->unplacedCallTargets.find(semanticNodeId);
  return it == module_->unplacedCallTargets.end() ? nullptr : &it->second;
}

const HirLocalDecl *HirIndex::findLocal(uint64_t semanticNodeId) const noexcept {
  const auto it = locals_.find(semanticNodeId);
  return it == locals_.end() ? nullptr : it->second;
}

} // namespace primec
