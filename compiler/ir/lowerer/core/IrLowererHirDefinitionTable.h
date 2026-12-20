#pragma once

#include "core/IrLowererHirExprView.h"
#include "primec/hir/Hir.h"

#include <cstddef>
#include <vector>

namespace primec::ir_lowerer {

// The definitions of a program as the HIR states them (`HirModule::astCallables`), made once for a lowering. Slot `i`
// is definition `i`, built from its callable fact: names, transforms, template arguments, sum variants, contract
// clauses and flags. Its parameters (except for a definition with contracts, which carries them as expressions),
// statements and return expression are placeholders that carry the node id, so every view of them answers from the
// HIR. A scope of the HIR (`HirLoweringScope`) must be alive. Views of these definitions are not counted as AST reads.
class HirDefinitionTable {
public:
  explicit HirDefinitionTable(const HirModule &module);
  ~HirDefinitionTable();
  HirDefinitionTable(const HirDefinitionTable &) = delete;
  HirDefinitionTable &operator=(const HirDefinitionTable &) = delete;

  size_t size() const noexcept {
    return slots_.size();
  }
  const Definition *at(size_t index) const noexcept {
    return slots_[index];
  }
  // The definitions in the form the syntax component's helpers take.
  const std::vector<Definition> &toVector() const noexcept {
    return built_;
  }

  // The definition was built from the HIR by a table alive on this thread.
  static bool builtFromHir(const Definition *definition) noexcept;

private:
  std::vector<Definition> built_;
  std::vector<const Definition *> slots_;
  const Definition *outerBegin_ = nullptr;
  const Definition *outerEnd_ = nullptr;
};

} // namespace primec::ir_lowerer
