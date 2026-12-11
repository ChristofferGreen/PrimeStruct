#pragma once

#include <memory>

#include "primec/hir/HirIndex.h"

namespace primec::ir_lowerer {

// The typed HIR of the program being lowered, for the helpers that read a fact of an AST node (its type, its call
// target, its local) from the HIR. While a HirLoweringScope is alive on this thread, `currentHirIndex()` returns the
// index of the scope's module, built on the first call and shared after; it returns null when the scope holds no
// module (a lowering of a hand-built program) or no scope is alive. A scope inside a scope keeps the outer one.
class HirLoweringScope {
 public:
  explicit HirLoweringScope(const HirModule *module);
  ~HirLoweringScope();
  HirLoweringScope(const HirLoweringScope &) = delete;
  HirLoweringScope &operator=(const HirLoweringScope &) = delete;

 private:
  bool installed_ = false;
};

const HirIndex *currentHirIndex();

} // namespace primec::ir_lowerer
