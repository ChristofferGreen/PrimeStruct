#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "primec/frontend/SemanticProduct.h"
#include "primec/frontend/SymbolInterner.h"
#include "primec/hir/Hir.h"

namespace primec {

// The call targets the semantic product published for the AST node `semanticNodeId`, with their paths interned in
// `symbols`. Empty when the product published none.
using MethodCallTargetsByNode =
    std::unordered_map<uint64_t, const SemanticProgramMethodCallTarget *>;

// The method call targets of the program keyed by the AST node they answer for.
MethodCallTargetsByNode indexMethodCallTargets(const SemanticProgram &semanticProgram);

HirResolvedCallTargets resolvePublishedCallTargets(const SemanticProgram &semanticProgram,
                                                   const MethodCallTargetsByNode &methodTargets,
                                                   SymbolInterner &symbols,
                                                   uint64_t semanticNodeId);

// Keeps in `module.unplacedCallTargets` the targets of every node the product published targets for and that is not in
// `placedNodeIds` (the nodes that have an expression or statement in the module).
void keepUnplacedCallTargets(HirModule &module,
                             const SemanticProgram &semanticProgram,
                             const MethodCallTargetsByNode &methodTargets,
                             const std::unordered_set<uint64_t> &placedNodeIds);

// Keeps in `module.publishedBindingTypes` the type text of every binding and local-auto fact of the program, in the
// product's spelling, and the position key of each binding fact.
void publishBindingTypes(HirModule &module, const SemanticProgram &semanticProgram);

// Keeps in `module.publishedFacts` a copy of the query, try, collection, array-extent, on-error, return, callable-summary and
// type-metadata facts of the program, under the keys the product publishes them by.
void publishFactCopies(HirModule &module, const SemanticProgram &semanticProgram);

// The key of `publishedBindingTypesByPosition`.
std::string bindingTypePositionKey(std::string_view name, int sourceLine, int sourceColumn);

// A module that holds only the published call targets and binding types of `semanticProgram`, every call node unplaced. For tests of
// lowerer helpers that read call targets from the HIR but build a program by hand instead of lowering one.
HirModule makeCallTargetsOnlyHirModule(const SemanticProgram &semanticProgram);

} // namespace primec
