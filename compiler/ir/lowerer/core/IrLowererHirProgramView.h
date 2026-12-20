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
      return HirDefinitionView(owner_->at(index_));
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

  Iterator begin() const {
    return Iterator(this, 0);
  }
  Iterator end() const {
    return Iterator(this, definitions_->size());
  }
  size_t size() const { return definitions_->size(); }
  bool empty() const { return definitions_->empty(); }
  const Definition &at(size_t index) const {
    return (*definitions_)[index];
  }

  // The definitions in the form the syntax component's helpers take.
  const std::vector<Definition> &toVector() const { return *definitions_; }

private:
  const std::vector<Definition> *definitions_;
};

// What the lowerer reads of a program: its definitions and its imports. Made implicitly from a `Program` (a test that
// calls a lowerer function on a program it built), or from the HIR of the program, whose definitions are built from
// `HirModule::astCallables` and whose imports are the module's.
class HirProgramView {
public:
  HirProgramView(const Program &program)
      : definitions(program.definitions), imports(program.imports) {
  }
  // A `HirLoweringScope` for the module must be alive.
  explicit HirProgramView(const HirModule &module)
      : table_(std::make_unique<HirDefinitionTable>(module)), ownedImports_(importsOf(module)),
        definitions(table_->toVector()), imports(ownedImports_) {
  }
  HirProgramView(const HirProgramView &) = delete;
  HirProgramView &operator=(const HirProgramView &) = delete;

private:
  static std::vector<std::string> importsOf(const HirModule &module) {
    std::vector<std::string> out;
    out.reserve(module.imports.size());
    for (const SymbolId id : module.imports) {
      out.push_back(module.symbolText(id));
    }
    return out;
  }

  // Declared before `definitions` and `imports`, which refer to them.
  std::unique_ptr<HirDefinitionTable> table_;
  std::vector<std::string> ownedImports_;

public:
  HirDefinitionViewRange definitions;
  const std::vector<std::string> &imports;
};

} // namespace primec::ir_lowerer
