#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "VmFastKernelProgram.h"
#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"
#include "primec/runtime/VmExecutionKernel.h"

namespace primec::vm_detail {

// Compiles every function of `ssa` directly into VmFastKernel's dense register/bytecode form,
// assigning SSA values to virtual register slots above each function's frame local slots and
// emitting cycle-safe parallel edge copies on block edges instead of going through SsaToPsir
// stack-spills. `psir` provides metadata (function names, parameter counts, string table, host
// imports). Returns false when any function (or the entry) is not eligible for the fast loop.
bool prepareModuleFromSsa(const SsaModule &ssa,
                          const IrModule &psir,
                          std::vector<FastFunction> &functions,
                          bool forTasks = false);

// Executes `ssa` directly on the fast VM loop (`executed` is false when ineligible so the caller
// falls back to the PSIR fast kernel or step kernel).
bool executeVmFastKernelFromSsa(const SsaModule &ssa,
                                const IrModule &psir,
                                VmKernelHost &host,
                                uint64_t &result,
                                std::string &error,
                                bool &executed);

// False when PRIMEVM_KERNEL=psir is set to force the legacy SsaToPsir -> prepareModule path.
bool vmFastKernelUsesSsa();

} // namespace primec::vm_detail
