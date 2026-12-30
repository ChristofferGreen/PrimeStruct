#pragma once

#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

#include <cstddef>
#include <string>
#include <vector>

namespace primec {

struct OptCppShardedModule {
  std::string sharedHeader;           // common preamble, Rt, helpers, extern tables, forward decls
  std::string runtimeUnit;            // string/constant tables, indirect/cb/shader runtime, main()
  std::vector<std::string> funcUnits; // K sharded function definition units (#include "shared.hpp")
};

// Returns the number of function shards to emit for `module`:
// - Respects `PRIMESTRUCT_OPTEXE_SHARDS`: "1" forces single-TU (returns 1); >= 2 forces sharding
//   (clamped to `max(1, module.functions.size())`).
// - Otherwise returns clamp(hardware_concurrency, 2, 8) when `module.functions.size() >= 32` and
//   total SSA instructions >= 4000 (clamped to `module.functions.size()`), else 1.
size_t resolveOptExeShardCount(const SsaModule &module);

// Total SSA instruction count across all blocks of a function.
size_t ssaFunctionInstructionCount(const SsaFunction &function);

// Partitions `module.functions` into `shardCount` buckets balanced by SSA instruction count using
// greedy LPT (longest processing time first) bin-packing.
std::vector<std::vector<size_t>> partitionFunctionsForShards(const SsaModule &module,
                                                             size_t shardCount);

// Emits a sharded C++ module (shared header + runtime unit + K function units).
// If `foreignChecks` is non-null, its headers are placed at the top of `sharedHeader` and its
// `static_assert`s at the end of `runtimeUnit`.
bool emitOptCppSharded(const SsaModule &module,
                       size_t shardCount,
                       const IrModule *foreignChecks,
                       OptCppShardedModule &out,
                       std::string &error);

// Same as `emitOptCppSharded`, converting PSIR to SSA first.
bool emitOptCppShardedFromIr(const IrModule &module,
                             size_t shardCount,
                             const IrModule *foreignChecks,
                             OptCppShardedModule &out,
                             std::string &error);

} // namespace primec
