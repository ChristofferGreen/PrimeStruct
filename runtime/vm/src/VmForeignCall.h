#pragma once

#include "primec/ir/Ir.h"
#include "primec/runtime/VmExecutionKernel.h"
#include "primec/runtime/VmForeignBridge.h"
#include "primec/runtime/VmHeapCore.h"

#include <string>
#include <vector>

namespace primec::vm_detail {

// Executes IrOpcode::CallForeign through `bridge`: pops the import's parameters from `stack`, calls the C function, and
// pushes its result unless it returns void. `host` resolves the VM addresses of the arguments against `frames`, `heap`
// answers byte-region addresses. Shared by the run host and the debug host; the threading rules of an import belong to
// the caller (only a run with task threads has any).
bool callForeignThroughBridge(const VmForeignBridge &bridge,
                              const IrModule &module,
                              const IrInstruction &inst,
                              std::vector<uint64_t> &stack,
                              std::vector<VmKernelFrame> &frames,
                              VmKernelHost &host,
                              VmHeapCore &heap,
                              std::string &error);

} // namespace primec::vm_detail
