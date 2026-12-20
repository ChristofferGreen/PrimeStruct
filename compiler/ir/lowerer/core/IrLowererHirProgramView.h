#pragma once

#include "core/IrLowererHirDefinitionTable.h"
#include "core/IrLowererHirDefinitionView.h"

#include <cstddef>
#include <iterator>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace primec::ir_lowerer {

// The definitions of a program, each read as a `HirDefinitionView`. Iteration yields views by value.
class HirDefinitionViewRange {
public:
  class Iterator {
  public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = HirDefinitionView;
    using difference_type = std::ptrdiff_t;
    using pointer = void;
    using reference = HirDefinitionView;

    Iterator(const HirDefinitionViewRange *owner, size_t index) : owner_(owner), index_(index) {
    }
    HirDefinitionView operator*() const {
      return HirDefinitionView(*owner_->at(index_));
    }
    Iterator &operator++() {
      ++index_;
      return *this;
    }
    bool operator==(const Iterator &other) const {
      return index_ == other.index_;
    }
    bool operator!=(const Iterator &other) const {
      return index_ != other.index_;
    }

  private:
    const HirDefinitionViewRange *owner_;
    size_t index_;
  };

  HirDefinitionViewRange(const std::vector<Definition> &definitions) : definitions_(&definitions) {}
  // The definitions the HIR states, in the order of `definitions` (the program's own for one it cannot state).
  HirDefinitionViewRange(const std::vector<Definition> &definitions,
                         const HirDefinitionTable &table)
      : definitions_(&definitions), table_(&table) {
  }

  Iterator begin() const {
    return Iterator(this, 0);
  }
  Iterator end() const {
    return Iterator(this, definitions_->size());
  }
  size_t size() const { return definitions_->size(); }
  bool empty() const { return definitions_->empty(); }
  const Definition *at(size_t index) const {
    return table_ != nullptr ? table_->at(index) : definitions_->data() + index;
  }

  // The definitions in the form the syntax component's helpers take.
  const std::vector<Definition> &toVector() const { return *definitions_; }

private:
  const std::vector<Definition> *definitions_;
  const HirDefinitionTable *table_ = nullptr;
};

// What the lowerer reads of a `Program`: its definitions and its imports. Made implicitly from a `Program`, so a caller
// that holds one passes it as it is, and the lowerer files never name the type. Made with the HIR of the program, its
// definitions are the ones the HIR states.
class HirProgramView {
public:
  HirProgramView(const Program &program)
      : definitions(program.definitions), imports(program.imports), program_(&program) {}
  HirProgramView(const Program &program, const HirModule &module)
      : table_(std::make_unique<HirDefinitionTable>(program.definitions, module)),
        definitions(program.definitions, *table_), imports(program.imports), program_(&program) {
  }
  HirProgramView(const HirProgramView &) = delete;
  HirProgramView &operator=(const HirProgramView &) = delete;

  // The table of the definitions the HIR stated; null for a view made from the program alone.
  const HirDefinitionTable *table() const {
    return table_.get();
  }

private:
  // Declared before `definitions`, which refers to it.
  std::unique_ptr<HirDefinitionTable> table_;

public:
  HirDefinitionViewRange definitions;
  const std::vector<std::string> &imports;

  const Program &toProgram() const { return *program_; }

private:
  const Program *program_;
};

} // namespace primec::ir_lowerer
