#pragma once

#include <cstdint>
#include <unordered_map>

#include "primec/hir/Hir.h"

namespace primec {

// Finds the HIR node of an AST node. `HirExpr`, `HirStmt` and `HirLocalDecl` carry the `semanticNodeId` of the AST
// node they were lowered from; the index maps that id back to the node. When two HIR nodes carry one id (a lowering
// that copies an AST node into two places), the first node in module order is kept, so the answer is deterministic.
// The index borrows the module: the module must outlive it and stay unchanged.
class HirIndex {
 public:
  explicit HirIndex(const HirModule &module);

  const HirModule &module() const noexcept { return *module_; }

  const HirExpr *findExpr(uint64_t semanticNodeId) const noexcept;
  const HirStmt *findStmt(uint64_t semanticNodeId) const noexcept;
  // The call targets published for the AST node: those of its HIR expression or statement, else those kept for a
  // node the lowering folded into its parent. Null when the product published none.
  const HirResolvedCallTargets *findCallTargets(uint64_t semanticNodeId) const noexcept;
  // A parameter, local binding or struct field initializer local declared by the AST node.
  const HirLocalDecl *findLocal(uint64_t semanticNodeId) const noexcept;

  size_t exprCount() const noexcept { return exprs_.size(); }
  size_t stmtCount() const noexcept { return stmts_.size(); }
  size_t localCount() const noexcept { return locals_.size(); }

 private:
  const HirModule *module_;
  std::unordered_map<uint64_t, const HirExpr *> exprs_;
  std::unordered_map<uint64_t, const HirStmt *> stmts_;
  std::unordered_map<uint64_t, const HirLocalDecl *> locals_;
};

} // namespace primec
