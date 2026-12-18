#include "VmForeignCall.h"

#include "VmKernelLocalize.h"

namespace primec::vm_detail {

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
  } access{&host, &heap, &frames};
  VmForeignAccess view;
  view.context = &access;
  view.bytes = [](void *context, uint64_t address, uint64_t length) -> uint8_t * {
    auto &self = *static_cast<Access *>(context);
    return self.heap->byteSpan(address, length);
  };
  view.slot = [](void *context, uint64_t address) -> uint64_t * {
    auto &self = *static_cast<Access *>(context);
    std::vector<uint64_t> *locals = nullptr;
    localizeVmAddress(*self.frames, self.host->slotBytes(), address, locals);
    uint64_t *cell = nullptr;
    std::string ignored;
    return self.host->resolveIndirectAddress(address, *locals, cell, ignored) ? cell : nullptr;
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
