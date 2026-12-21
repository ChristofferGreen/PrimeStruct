#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "primec/ast/Ast.h"

namespace primec {

// One runtime-checkable require(...) or ensure(...) contract on a definition, rebuilt as the comparison expression the
// normal expression emitter can lower.
struct ContractCheck {
  Expr predicate;
  std::string sourceText;
};

// What the contract collectors read of a definition: its path and node id, the `require`/`ensure` transforms with their
// arguments, the names of its parameters and its expression clauses. A caller that has no `Definition` (the lowerer
// reads the HIR) fills this in.
struct ContractSource {
  struct ContractTransform {
    std::string name;
    std::vector<std::string> arguments;
    int sourceLine = 0;
    int sourceColumn = 0;
  };
  std::string fullPath;
  uint64_t semanticNodeId = 0;
  std::vector<ContractTransform> transforms;
  std::vector<std::string> parameterNames;
  const std::vector<ContractClause> *contractClauses = nullptr;
};
ContractSource contractSourceOf(const Definition &definition);
bool collectRequirementContractChecks(const ContractSource &source,
                                      std::vector<ContractCheck> &checksOut,
                                      std::string &error);
bool collectEnsureContractChecks(const ContractSource &source,
                                 std::vector<ContractCheck> &checksOut,
                                 std::string &error);

// Collects the runtime-checkable require(...) contracts on a definition.
// Compile-time predicates (already discharged by semantic validation) are
// skipped. Returns false when a contract names a runtime operand this
// lowering slice cannot emit, so contracts never silently lose their check.
// A call operand of a predicate (`count(values)`) carries the node id `contractOperandNodeId` gives its position.
bool collectRequirementContractChecks(const Definition &definition,
                                      std::vector<ContractCheck> &checksOut,
                                      std::string &error);

// The runtime-checkable ensure(...) postconditions of a definition. A predicate over a name that is neither a
// parameter nor `result`, or one that is not a comparison, is an error: a postcondition has no compile-time discharge.
bool collectEnsureContractChecks(const Definition &definition,
                                 std::vector<ContractCheck> &checksOut,
                                 std::string &error);

// The semantic node id of operand `operandOrdinal` (0 left, 1 right) of argument `argumentOrdinal` of the
// `transformOrdinal`-th transform called `transformName` (both counted from 1) of the definition with node id
// `definitionNodeId`. Never 0, and distinct from the node ids the semantic phase assigns.
uint64_t contractOperandNodeId(uint64_t definitionNodeId,
                               std::string_view transformName,
                               size_t transformOrdinal,
                               size_t argumentOrdinal,
                               size_t operandOrdinal);

} // namespace primec
