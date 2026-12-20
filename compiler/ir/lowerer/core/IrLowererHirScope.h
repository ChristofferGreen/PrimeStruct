#pragma once

#include <memory>

#include "core/IrLowererHirExprView.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/hir/HirIndex.h"

namespace primec::ir_lowerer {

// The typed HIR of the program being lowered, for the helpers that read a fact of an AST node (its type, its call
// target, its local) from the HIR. While a HirLoweringScope is alive on this thread, `currentHirIndex()` returns the
// index of the scope's module, built on the first call and shared after; it returns null when the scope holds no
// module (a lowering of a hand-built program) or no scope is alive. A scope inside a scope keeps the outer one.
class HirLoweringScope {
 public:
  explicit HirLoweringScope(const HirModule *module);
  explicit HirLoweringScope(const HirModule &module) : HirLoweringScope(&module) {
  }
  // A scope that replaces the outer one for its lifetime (a test that adds facts after a first scope).
  HirLoweringScope(const HirModule *module, bool replaceOuter);
  ~HirLoweringScope();
  HirLoweringScope(const HirLoweringScope &) = delete;
  HirLoweringScope &operator=(const HirLoweringScope &) = delete;

 private:
   bool installed_ = false;
   void *outer_ = nullptr;
   bool replaced_ = false;
};

const HirIndex *currentHirIndex();

} // namespace primec::ir_lowerer
