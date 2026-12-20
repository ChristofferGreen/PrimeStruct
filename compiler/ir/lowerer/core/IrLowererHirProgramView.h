#pragma once

#include "core/IrLowererHirDefinitionView.h"

#include <cstddef>
#include <iterator>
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

    explicit Iterator(const Definition *at) : at_(at) {}
    HirDefinitionView operator*() const { return HirDefinitionView(*at_); }
    Iterator &operator++() {
      ++at_;
      return *this;
    }
    bool operator==(const Iterator &other) const { return at_ == other.at_; }
    bool operator!=(const Iterator &other) const { return at_ != other.at_; }

  private:
    const Definition *at_;
  };

  HirDefinitionViewRange(const std::vector<Definition> &definitions) : definitions_(&definitions) {}

  Iterator begin() const { return Iterator(definitions_->data()); }
  Iterator end() const { return Iterator(definitions_->data() + definitions_->size()); }
  size_t size() const { return definitions_->size(); }
  bool empty() const { return definitions_->empty(); }

  // The definitions in the form the syntax component's helpers take.
  const std::vector<Definition> &toVector() const { return *definitions_; }

private:
  const std::vector<Definition> *definitions_;
};

// What the lowerer reads of a `Program`: its definitions and its imports. Made implicitly from a `Program`, so a caller
// that holds one passes it as it is, and the lowerer files never name the type.
class HirProgramView {
public:
  HirProgramView(const Program &program)
      : definitions(program.definitions), imports(program.imports), program_(&program) {}

  HirDefinitionViewRange definitions;
  const std::vector<std::string> &imports;

  const Program &toProgram() const { return *program_; }

private:
  const Program *program_;
};

} // namespace primec::ir_lowerer
