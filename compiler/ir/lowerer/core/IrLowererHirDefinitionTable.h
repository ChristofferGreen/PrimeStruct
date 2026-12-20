#pragma once

#include "core/IrLowererHirExprView.h"
#include "primec/hir/Hir.h"

#include <cstddef>
#include <vector>

namespace primec::ir_lowerer {

// The definitions of a program as the HIR states them (`HirModule::astCallables`), made once for a lowering. Slot `i`
// is the definition `i` of the program: a definition built from its callable fact (names, transforms, template
// arguments, sum variants, flags; its parameters, statements and return expression are placeholders that carry the
// node id, so every view of them answers from the HIR), or the program's own definition when the HIR cannot state it
// (the callable does not match, a node of its body has no entry, or it carries contracts, which are read as written).
// Views of a definition the table built are not counted as AST reads.
class HirDefinitionTable {
public:
  HirDefinitionTable(const std::vector<Definition> &program, const HirModule &module);
  ~HirDefinitionTable();
  HirDefinitionTable(const HirDefinitionTable &) = delete;
  HirDefinitionTable &operator=(const HirDefinitionTable &) = delete;

  size_t size() const noexcept {
    return slots_.size();
  }
  const Definition *at(size_t index) const noexcept {
    return slots_[index];
  }
  // How many definitions the HIR stated.
  size_t statedByHir() const noexcept {
    return stated_;
  }

  // The definition was built from the HIR by a table alive on this thread.
  static bool builtFromHir(const Definition *definition) noexcept;

private:
  std::vector<Definition> built_;
  std::vector<const Definition *> slots_;
  size_t stated_ = 0;
  const Definition *outerBegin_ = nullptr;
  const Definition *outerEnd_ = nullptr;
};

} // namespace primec::ir_lowerer
