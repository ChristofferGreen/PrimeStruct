#pragma once

#include <memory>

#include "primec/ast/Ast.h"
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
  // The scope of a lowering that may have been given no module: with `module` null and a `semanticProgram`, the program is
  // lowered to a module the scope owns (a lowering that fails leaves the scope without one). A module that is passed wins.
  HirLoweringScope(const HirModule *module,
                   const Program &program,
                   const SemanticProgram *semanticProgram);
  ~HirLoweringScope();
  HirLoweringScope(const HirLoweringScope &) = delete;
  HirLoweringScope &operator=(const HirLoweringScope &) = delete;

 private:
   std::unique_ptr<HirModule> owned_;
   bool installed_ = false;
};

const HirIndex *currentHirIndex();

} // namespace primec::ir_lowerer
