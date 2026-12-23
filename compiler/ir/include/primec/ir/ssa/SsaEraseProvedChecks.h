#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "primec/ir/ssa/SsaModule.h"
#include "primec/ir/ssa/SsaRangeAnalysis.h"

namespace primec {

// Opt-in proved runtime check erasure over a verified SsaModule consuming Tier 1 (SsaRangeAnalysis)
// discharge facts. For every reachable Bounds or Contract `cond_br` whose fault edge is proved
// infeasible, replaces the branch with an unconditional `br` to the safe target, drops dead pure
// condition chains and unreachable fault blocks, and re-runs verifySsaModule when anything changed.
// Unproved checks and exact division semantics (including DivI32/DivI64/DivU64 instructions) are
// preserved unchanged.
bool eraseProvedSsaChecks(SsaModule &module,
                          const SsaRangeOptions &options,
                          bool &changed,
                          std::string &error,
                          std::vector<size_t> *changedFunctions = nullptr);

} // namespace primec
