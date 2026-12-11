#pragma once

// The purity level of each definition (docs/architecture/AiWorkflowPlan.md section 5.1, docs/spec/integration-and-tooling.md, Program
// Outline). The level comes from what a body uses, closed over the call graph, not from what it declares. The program
// outline, the purity lens and the `[pure]` check all read this one computation, so they cannot disagree.

#include "primec/ast/Ast.h"
#include "primec/semantics/EffectInference.h"

#include <map>
#include <optional>
#include <string>

namespace primec::semantics {

// Ordered from the best to the worst; a definition has the worst level that its body or anything it calls has.
enum class PurityLevel : int {
  Pure = 0,
  Allocates = 1,
  MutatesArguments = 2,
  MutatesGlobal = 3,
  TouchesWorld = 4,
};

// `pure`, `allocates`, `mutates_arguments`, `mutates_global` or `touches_world`.
const char *purityLevelName(PurityLevel level);

// The level of one effect: `heap_alloc` allocates, `global_write` mutates global state, every other effect (output, files,
// network, tasks, GPU, locks, atomics, channels) touches the world.
PurityLevel purityOfEffect(const std::string &effect);

// The level of every definition of `program` and the path of the definition responsible for it (itself when its own
// body makes the level, else the callee, followed down to where it starts; the first in path order on a tie).
// `graph` holds what each body demands directly and the definitions it calls (EffectChecker::effectDemands).
// Writes through parameters are found in the AST: an assignment, increment, decrement or collection mutator whose
// target is rooted at a `mut` or `Reference`/`Pointer` parameter or at the `this` of a `[mut]` method, or a call that
// hands such a root to a parameter the callee writes through. A `[host]` function touches the world.
std::map<std::string, DefinitionPurity> analyzePurity(const Program &program,
                                                      const EffectDemandGraph &graph);

// Where a definition writes through one of its parameters.
struct PurityOffense {
  std::string message;
  int line = 0;
  int column = 0;
};

// The first write through a parameter in the body of `definition`, in source order: an assignment or mutator on a
// writable root, or a call that hands one to a parameter the callee writes through. Nullopt when there is none (the
// level then comes from the effects the body demands, which the effect check names at the call).
std::optional<PurityOffense> explainImpurity(const Program &program,
                                             const EffectDemandGraph &graph,
                                             const Definition &definition);

} // namespace primec::semantics
