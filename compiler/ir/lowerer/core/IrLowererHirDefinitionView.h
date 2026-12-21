#pragma once

#include "core/IrLowererHirExprView.h"
#include "primec/frontend/FrontendSyntax.h"
#include "primec/semantics/FunctionAddressDefinitions.h"
#include "primec/semantics/ExternDefinitions.h"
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

  // The identity of the definition (to compare views, to hand a pointer to the product validation that reads the tree
  // it checks).
  const Definition *definitionAddress() const noexcept {
    return definition_;
  }
  // A copy of the definition for a lowering step that rewrites it (adds a parameter): the definition counterpart of
  // `HirExprView::toExpr`.
  Definition toBuiltDefinition() const {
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
  friend class HirDefinitionPtr;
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
  HirDefinitionPtr(const HirDefinitionView &view) : definition_(view.definition_) {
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

  // The identity of the definition (a hash key, never a read).
  const Definition *definitionAddress() const noexcept {
    return definition_;
  }

private:
  const Definition *definition_ = nullptr;
};

// The markers a definition carries as transforms (host, imported, indirect_call, function_address, extern), read over
// the view's transforms.
inline std::optional<HirExprTransformView>
findDefinitionTransform(const HirDefinitionView &definition, std::string_view name) {
  for (const HirExprTransformView transform : definition.transforms) {
    if (transform.name == name) {
      return transform;
    }
  }
  return std::nullopt;
}
inline bool isIndirectCallDefinition(const HirDefinitionView &definition) {
  return findDefinitionTransform(definition, "indirect_call").has_value();
}
inline bool isFunctionAddressDefinition(const HirDefinitionView &definition) {
  return findDefinitionTransform(definition, "function_address").has_value();
}
// The path a function address definition names, or empty when the marker has no single argument (written as a string
// literal in source, as the bare path by the passes that generate the definition).
inline std::string functionAddressTarget(const HirDefinitionView &definition) {
  const std::optional<HirExprTransformView> transform =
      findDefinitionTransform(definition, "function_address");
  if (!transform.has_value() || transform->arguments.size() != 1) {
    return std::string();
  }
  const std::string argument = transform->arguments[0];
  if (!argument.empty() && argument.front() == '"') {
    const size_t close = argument.rfind('"');
    return close > 0 ? argument.substr(1, close - 1) : std::string();
  }
  return argument;
}
inline bool isImportedDefinition(const HirDefinitionView &definition) {
  return findDefinitionTransform(definition, "imported").has_value();
}
inline bool isHostDefinition(const HirDefinitionView &definition) {
  return findDefinitionTransform(definition, "host").has_value();
}
// The library an imported definition names, or empty when the marker has no single argument.
inline std::string importedLibraryName(const HirDefinitionView &definition) {
  const std::optional<HirExprTransformView> transform =
      findDefinitionTransform(definition, "imported");
  return transform.has_value() && transform->arguments.size() == 1
             ? std::string(transform->arguments[0])
             : std::string();
}
// A foreign declaration (`[extern]`, not a namespace) and its metadata.
inline bool isExternDefinition(const HirDefinitionView &definition) {
  return findDefinitionTransform(definition, "extern").has_value() &&
         !findDefinitionTransform(definition, "namespace").has_value();
}
inline semantics::ExternMetadata externMetadata(const HirDefinitionView &definition) {
  semantics::ExternMetadata metadata;
  if (!isExternDefinition(definition)) {
    return metadata;
  }
  metadata.isForeign = true;
  metadata.symbol = definition.name;
  metadata.abi = "c";
  metadata.trusted = findDefinitionTransform(definition, "trusted").has_value();
  metadata.threadSafe = findDefinitionTransform(definition, "thread_safe").has_value();
  metadata.mainThreadOnly = findDefinitionTransform(definition, "main_thread_only").has_value();
  const HirExprTransformView externTransform = *findDefinitionTransform(definition, "extern");
  for (size_t i = 0; i < externTransform.arguments.size(); ++i) {
    std::string key;
    std::string value;
    if (!semantics::splitExternKeyValue(externTransform.arguments[i], key, value)) {
      continue;
    }
    if (key == "symbol") {
      metadata.symbol = value;
    } else if (key == "abi") {
      metadata.abi = value;
    } else if (key == "lib") {
      metadata.lib = value;
    } else if (key == "header") {
      metadata.header = value;
    }
  }
  return metadata;
}
// The require/ensure transforms, the parameter names and the expression clauses of a definition, for the contract
// collectors of the HIR component.
inline ContractSource contractSourceOf(const HirDefinitionView &definition) {
  ContractSource source;
  source.fullPath = definition.fullPath;
  source.semanticNodeId = definition.semanticNodeId;
  for (const HirExprTransformView transform : definition.transforms) {
    if (transform.name == "require" || transform.name == "ensure") {
      source.transforms.push_back({transform.name, transform.arguments.toVector(), 0, 0});
    }
  }
  for (const HirExprView &parameter : definition.parameters) {
    source.parameterNames.push_back(parameter.name());
  }
  source.contractClauses = &definition.contractClauses;
  return source;
}
inline bool collectRequirementContractChecks(const HirDefinitionView &definition,
                                             std::vector<ContractCheck> &checksOut,
                                             std::string &error) {
  return primec::collectRequirementContractChecks(contractSourceOf(definition), checksOut, error);
}
inline bool collectEnsureContractChecks(const HirDefinitionView &definition,
                                        std::vector<ContractCheck> &checksOut,
                                        std::string &error) {
  return primec::collectEnsureContractChecks(contractSourceOf(definition), checksOut, error);
}

} // namespace primec::ir_lowerer

template <> struct std::hash<primec::ir_lowerer::HirDefinitionPtr> {
  size_t operator()(const primec::ir_lowerer::HirDefinitionPtr &ptr) const noexcept {
    return ptr ? std::hash<const primec::Definition *>{}(ptr.definitionAddress()) : 0;
  }
};
