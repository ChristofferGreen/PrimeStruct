#include "primec/runtime/VmTestRunner.h"

#include "primec/runtime/Vm.h"
#include "primec/runtime/VmOsHost.h"

#include <string_view>

namespace primec {
namespace {

VmTestRunResult runWithCoverage(const IrModule &module,
                                const std::vector<std::string> &foreignLinkArgs) {
  VmTestRunResult result;
  result.hits.resize(module.functions.size());
  for (size_t index = 0; index < module.functions.size(); ++index) {
    result.hits[index].assign(module.functions[index].instructions.size(), 0);
  }
  VmDebugSession session;
  session.setForeignLinkArgs(foreignLinkArgs);
  const std::vector<std::string_view> args;
  if (!session.start(module, result.error, args, vmOsHostFunctions())) {
    return result;
  }
  VmDebugHooks hooks;
  hooks.userData = &result;
  hooks.beforeInstruction = [](const VmDebugInstructionHookEvent &event, void *userData) {
    auto &run = *static_cast<VmTestRunResult *>(userData);
    const size_t function = event.snapshot.functionIndex;
    const size_t instruction = event.snapshot.instructionPointer;
    if (function < run.hits.size() && instruction < run.hits[function].size()) {
      ++run.hits[function][instruction];
    }
  };
  session.setHooks(hooks);
  while (true) {
    VmDebugStopReason reason = VmDebugStopReason::Step;
    if (!session.continueExecution(reason, result.error)) {
      return result;
    }
    if (reason == VmDebugStopReason::Exit) {
      result.completed = true;
      result.exitCode = static_cast<int>(static_cast<int32_t>(session.snapshot().result));
      return result;
    }
  }
}

} // namespace

VmTestRunResult runVmTest(const IrModule &module,
                          bool collectCoverage,
                          const std::vector<std::string> &foreignLinkArgs) {
  if (collectCoverage) {
    return runWithCoverage(module, foreignLinkArgs);
  }
  VmTestRunResult result;
  Vm vm;
  vm.setForeignLinkArgs(foreignLinkArgs);
  uint64_t value = 0;
  const std::vector<std::string_view> args;
  result.completed = vm.execute(module, value, result.error, args, vmOsHostFunctions());
  if (result.completed) {
    result.exitCode = static_cast<int>(static_cast<int32_t>(value));
  }
  return result;
}

} // namespace primec
