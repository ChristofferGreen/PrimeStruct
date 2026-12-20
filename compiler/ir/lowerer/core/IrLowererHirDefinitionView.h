#pragma once

#include "core/IrLowererHirExprView.h"
#include "primec/frontend/FrontendSyntax.h"
#include "primec/semantics/FunctionAddressDefinitions.h"
#include "primec/semantics/HostDefinitions.h"
#include "primec/semantics/ImportedDefinitions.h"
#include "primec/hir/HirContractClauses.h"
#include <unordered_map>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace primec::ir_lowerer {

class HirDefinitionPtr;

// The read API the lowerer uses on `Definition`: the members keep the spelling of `Definition`'s members, so a lowerer
// function that took `const Definition &` reads the same names from a view. The view answers from the definition it
// was made from; the expression-typed members are views themselves, so no lowerer function sees an `Expr` vector.
class HirDefinitionView {
public:
  // A view of the definition itself: what a lowerer function gets for the `const Definition &` it took before.
  HirDefinitionView(const Definition &definition);

  // The definition for a step that hands it to a helper of the syntax or semantics components (those still take
  // `const Definition &`).
  const Definition &toDefinition() const noexcept {
    return *definition_;
  }
  // Both views stand for the same definition (the node itself, not an equal one).
  bool sameDefinition(const HirDefinitionView &other) const noexcept {
    return definition_ == other.definition_;
  }

  const std::string &name;
  const std::string &fullPath;
  const std::string &namespacePrefix;
  HirExprTransforms transforms;
  const std::vector<ContractClause> &contractClauses;
  HirExprStrings templateArgs;
  const std::vector<bool> &templateArgIsPack;
  const std::vector<TemplatePackBinding> &templatePackBindings;
  HirExprViewRange parameters;
  HirExprViewRange statements;
  const std::vector<SumVariant> &sumVariants;
  HirExprPtr returnExpr;
  bool hasReturnStatement = false;
  bool isNested = false;
  bool isGeneratedLambdaClosure = false;
  bool lambdaDeclaresEffects = false;
  bool isGeneratedFunctionCall = false;
  const std::vector<std::string> &functionStatedEffects;
  bool isGeneratedFunctionForwarder = false;
  bool isGeneratedFunctionBox = false;
  int sourceLine = 0;
  int sourceColumn = 0;
  int sourceEndLine = 0;
  int sourceEndColumn = 0;
  uint64_t semanticNodeId = 0;
  const std::string &instanceOfTemplate;
  const std::vector<std::string> &instanceTemplateArgs;
  const std::string &instanceRequestedBy;

private:
  const Definition *definition_;
};

// A definition or none: what the lowerer held as `const Definition *`.
class HirDefinitionPtr {
public:
  // `ptr->member` reads through a view made for that expression; the members refer into the definition itself.
  class Arrow {
  public:
    explicit Arrow(const Definition &definition) : view_(definition) {
    }
    const HirDefinitionView *operator->() const noexcept {
      return &view_;
    }

  private:
    HirDefinitionView view_;
  };

  HirDefinitionPtr() = default;
  HirDefinitionPtr(std::nullptr_t) {
  }
  HirDefinitionPtr(const HirDefinitionView &view) : definition_(&view.toDefinition()) {
  }
  HirDefinitionPtr(const Definition *definition) : definition_(definition) {
  }
  explicit operator bool() const noexcept {
    return definition_ != nullptr;
  }
  Arrow operator->() const noexcept {
    return Arrow(*definition_);
  }
  HirDefinitionView operator*() const noexcept {
    return HirDefinitionView(*definition_);
  }
  friend bool operator==(const HirDefinitionPtr &left, const HirDefinitionPtr &right) noexcept {
    return left.definition_ == right.definition_;
  }
  friend bool operator!=(const HirDefinitionPtr &left, const HirDefinitionPtr &right) noexcept {
    return left.definition_ != right.definition_;
  }
  friend bool operator<(const HirDefinitionPtr &left, const HirDefinitionPtr &right) noexcept {
    return std::less<const Definition *>{}(left.definition_, right.definition_);
  }

private:
  const Definition *definition_ = nullptr;
};

// The helpers of the semantics component that read a definition, over a view.
inline bool isIndirectCallDefinition(const HirDefinitionView &definition) {
  return primec::isIndirectCallDefinition(definition.toDefinition());
}
inline bool isFunctionAddressDefinition(const HirDefinitionView &definition) {
  return primec::isFunctionAddressDefinition(definition.toDefinition());
}
inline std::string functionAddressTarget(const HirDefinitionView &definition) {
  return primec::functionAddressTarget(definition.toDefinition());
}
inline bool isImportedDefinition(const HirDefinitionView &definition) {
  return primec::isImportedDefinition(definition.toDefinition());
}

inline bool isHostDefinition(const HirDefinitionView &definition) {
  return primec::isHostDefinition(definition.toDefinition());
}
inline std::string importedLibraryName(const HirDefinitionView &definition) {
  return primec::importedLibraryName(definition.toDefinition());
}
inline bool collectRequirementContractChecks(const HirDefinitionView &definition,
                                             std::vector<ContractCheck> &checksOut,
                                             std::string &error) {
  return primec::collectRequirementContractChecks(definition.toDefinition(), checksOut, error);
}
inline bool collectEnsureContractChecks(const HirDefinitionView &definition,
                                        std::vector<ContractCheck> &checksOut,
                                        std::string &error) {
  return primec::collectEnsureContractChecks(definition.toDefinition(), checksOut, error);
}

// The definition map in the form the syntax component's helpers take.
inline std::unordered_map<std::string, const Definition *>
toDefinitionPointerMap(const std::unordered_map<std::string, HirDefinitionPtr> &defMap) {
  std::unordered_map<std::string, const Definition *> out;
  out.reserve(defMap.size());
  for (const auto &entry : defMap) {
    out.emplace(entry.first, &entry.second->toDefinition());
  }
  return out;
}

} // namespace primec::ir_lowerer

template <> struct std::hash<primec::ir_lowerer::HirDefinitionPtr> {
  size_t operator()(const primec::ir_lowerer::HirDefinitionPtr &ptr) const noexcept {
    return ptr ? std::hash<const primec::Definition *>{}(&ptr->toDefinition()) : 0;
  }
};
