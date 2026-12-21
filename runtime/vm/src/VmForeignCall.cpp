#include "VmForeignCall.h"

#include "VmKernelLocalize.h"
#include "VmTaskScheduler.h"

#include <algorithm>
#include <string>

namespace primec::vm_detail {

namespace {

// Runs function `functionIndex` for a C callback on a new frame above the foreign call's frame, on the same operand
// stack: the arguments are pushed as a Call would leave them, and the kernel steps until that frame returns. The result
// slot is the value the function returns. A fault, or a function that ends the program (a trap), fails the callback with
// the text in `error`; the bridge then makes C return without entering the VM again.
bool runForeignCallback(const IrModule &module,
                        VmKernelHost &host,
                        std::vector<uint64_t> &stack,
                        std::vector<VmKernelFrame> &frames,
                        uint64_t functionIndex,
                        const uint64_t *arguments,
                        size_t argumentCount,
                        bool returnsValue,
                        std::vector<size_t> &localCounts,
                        uint64_t &result,
                        std::string &error) {
  if (functionIndex >= module.functions.size()) {
    error = "a C callback names no function";
    return false;
  }
  const IrFunction &function = module.functions[static_cast<size_t>(functionIndex)];
  if (frames.size() >= host.maxCallDepth()) {
    error = "call depth exceeded in a C callback";
    return false;
  }
  const size_t depth = frames.size();
  const size_t stackBase = stack.size();
  for (size_t i = 0; i < argumentCount; ++i) {
    stack.push_back(arguments[i]);
  }
  VmKernelFrame callee;
  callee.localsBase = frames.back().localsBase + frames.back().locals.size();
  callee.functionIndex = static_cast<size_t>(functionIndex);
  callee.function = &function;
  callee.returnValueToCaller = returnsValue;
  frames.push_back(std::move(callee));
  if (localCounts.empty()) {
    localCounts.reserve(module.functions.size());
    for (const IrFunction &each : module.functions) {
      localCounts.push_back(computeVmKernelLocalCount(each));
    }
  }
  frames.back().locals.assign(localCounts[static_cast<size_t>(functionIndex)], 0);
  uint64_t programResult = 0;
  VmKernelStepEvent event;
  while (frames.size() > depth) {
    const VmKernelStepOutcome outcome = stepVmKernelUntracked(
        module, host, stack, frames, localCounts, programResult, event, error);
    if (outcome == VmKernelStepOutcome::Fault) {
      frames.resize(depth);
      stack.resize(std::min(stack.size(), stackBase));
      return false;
    }
    if (outcome == VmKernelStepOutcome::Exit) {
      error = "the program ended with code " + std::to_string(static_cast<int32_t>(programResult)) +
              " inside a C callback";
      frames.resize(depth);
      stack.resize(std::min(stack.size(), stackBase));
      return false;
    }
  }
  result = 0;
  if (returnsValue && stack.size() > stackBase) {
    result = stack.back();
    stack.pop_back();
  }
  stack.resize(stackBase);
  return true;
}

} // namespace

bool callForeignThroughBridge(const VmForeignBridge &bridge,
                              const IrModule &module,
                              const IrInstruction &inst,
                              std::vector<uint64_t> &stack,
                              std::vector<VmKernelFrame> &frames,
                              VmKernelHost &host,
                              VmHeapCore &heap,
                              std::string &error) {
  if (inst.imm >= module.foreignImports.size()) {
    error = "invalid foreign import index in IR";
    return false;
  }
  const IrForeignImport &import = module.foreignImports[static_cast<size_t>(inst.imm)];
  const size_t count = import.parameters.size();
  if (stack.size() < count) {
    error = "IR stack underflow on foreign call " + import.symbol;
    return false;
  }
  const size_t base = stack.size() - count;
  struct Access {
    VmKernelHost *host;
    VmHeapCore *heap;
    std::vector<VmKernelFrame> *frames;
    const IrModule *module;
    std::vector<uint64_t> *stack;
    std::vector<size_t> localCounts;
    std::string fault;
  } access{&host, &heap, &frames, &module, &stack, {}, {}};
  VmForeignAccess view;
  view.context = &access;
  view.bytes = [](void *context, uint64_t address, uint64_t length) -> uint8_t * {
    auto &self = *static_cast<Access *>(context);
    return self.heap->byteSpan(address, length, true);
  };
  view.readBytes = [](void *context, uint64_t address, uint64_t length) -> const uint8_t * {
    auto &self = *static_cast<Access *>(context);
    return self.heap->byteSpan(address, length, false);
  };
  view.slot = [](void *context, uint64_t address) -> uint64_t * {
    auto &self = *static_cast<Access *>(context);
    std::vector<uint64_t> *locals = nullptr;
    localizeVmAddress(*self.frames, self.host->slotBytes(), address, locals);
    uint64_t *cell = nullptr;
    std::string ignored;
    return self.host->resolveIndirectAddress(address, *locals, cell, ignored) ? cell : nullptr;
  };
  view.call = [](void *context,
                 uint64_t functionIndex,
                 const uint64_t *arguments,
                 size_t argumentCount,
                 bool returnsValue,
                 uint64_t *result,
                 const char **fault) -> bool {
    auto &self = *static_cast<Access *>(context);
    if (!runForeignCallback(*self.module,
                            *self.host,
                            *self.stack,
                            *self.frames,
                            functionIndex,
                            arguments,
                            argumentCount,
                            returnsValue,
                            self.localCounts,
                            *result,
                            self.fault)) {
      *fault = self.fault.c_str();
      return false;
    }
    return true;
  };
  uint64_t result = 0;
  if (!bridge.call(static_cast<size_t>(inst.imm), view, stack.data() + base, result, error)) {
    return false;
  }
  stack.resize(base);
  if (import.returnKind != IrForeignValueKind::Void) {
    stack.push_back(result);
  }
  return true;
}

} // namespace primec::vm_detail
