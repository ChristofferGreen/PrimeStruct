#include "primec/runtime/Vm.h"

#include "VmExecution.h"

#include "primec/runtime/VmForeignBridge.h"

namespace primec {

namespace {
const VmOutputSink *sinkOrNull(const VmOutputSink &sink) {
  return sink.write != nullptr ? &sink : nullptr;
}
} // namespace

bool Vm::execute(const IrModule &module, uint64_t &result, std::string &error, uint64_t argCount) const {
  std::unique_ptr<VmForeignBridge> bridge;
  if (!prepareForeignBridge(module, bridge, error)) {
    return false;
  }
  return vm_detail::executeVmModule(module,
                                    result,
                                    error,
                                    argCount,
                                    nullptr,
                                    nullptr,
                                    sinkOrNull(outputSink_),
                                    cancelFlag_,
                                    scheduleSeed_,
                                    taskThreads_,
                                    syncLogOrNull(),
                                    bridge.get());
}

bool Vm::execute(const IrModule &module,
                 uint64_t &result,
                 std::string &error,
                 const std::vector<std::string_view> &args) const {
  std::unique_ptr<VmForeignBridge> bridge;
  if (!prepareForeignBridge(module, bridge, error)) {
    return false;
  }
  return vm_detail::executeVmModule(module,
                                    result,
                                    error,
                                    static_cast<uint64_t>(args.size()),
                                    &args,
                                    nullptr,
                                    sinkOrNull(outputSink_),
                                    cancelFlag_,
                                    scheduleSeed_,
                                    taskThreads_,
                                    syncLogOrNull(),
                                    bridge.get());
}

bool Vm::execute(const IrModule &module,
                 uint64_t &result,
                 std::string &error,
                 const std::vector<std::string_view> &args,
                 const VmHostFunctions &hostFunctions) const {
  std::unique_ptr<VmForeignBridge> bridge;
  if (!prepareForeignBridge(module, bridge, error)) {
    return false;
  }
  return vm_detail::executeVmModule(module,
                                    result,
                                    error,
                                    static_cast<uint64_t>(args.size()),
                                    &args,
                                    &hostFunctions,
                                    sinkOrNull(outputSink_),
                                    cancelFlag_,
                                    scheduleSeed_,
                                    taskThreads_,
                                    syncLogOrNull(),
                                    bridge.get());
}

bool Vm::executeSsa(const SsaModule &ssa,
                    const IrModule &psir,
                    uint64_t &result,
                    std::string &error,
                    const std::vector<std::string_view> &args,
                    const VmHostFunctions &hostFunctions) const {
  std::unique_ptr<VmForeignBridge> bridge;
  if (!prepareForeignBridge(psir, bridge, error)) {
    return false;
  }
  return vm_detail::executeVmModule(psir,
                                    result,
                                    error,
                                    static_cast<uint64_t>(args.size()),
                                    &args,
                                    &hostFunctions,
                                    sinkOrNull(outputSink_),
                                    cancelFlag_,
                                    scheduleSeed_,
                                    taskThreads_,
                                    syncLogOrNull(),
                                    bridge.get(),
                                    &ssa);
}

bool Vm::prepareForeignBridge(const IrModule &module,
                              std::unique_ptr<VmForeignBridge> &bridge,
                              std::string &error) const {
  if (module.foreignImports.empty()) {
    return true;
  }
  bool calls = false;
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &instruction : function.instructions) {
      calls = calls || instruction.op == IrOpcode::CallForeign;
    }
  }
  if (!calls) {
    return true;
  }
  VmForeignBridgeOptions options;
  options.linkArgs = foreignLinkArgs_;
  options.cacheDir = foreignBridgeCacheDir_;
  bridge = VmForeignBridge::build(module, options, error);
  return bridge != nullptr;
}

const vm_detail::VmSyncLogPaths *Vm::syncLogOrNull() const {
  return syncLog_.record.empty() && syncLog_.replay.empty() ? nullptr : &syncLog_;
}

} // namespace primec
