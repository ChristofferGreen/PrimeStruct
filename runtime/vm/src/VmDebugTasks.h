#pragma once

#include "primec/runtime/Vm.h"
#include "primec/runtime/VmAllocationTable.h"

#include "VmExecution.h"
#include "VmForeignCall.h"
#include "VmHeapHelpers.h"
#include "VmIoHelpers.h"
#include "VmTaskScheduler.h"

namespace primec {

// Serves one kernel step from the session's own heap, argv and host bindings,
// so debug sessions run exactly the dispatch `Vm::execute` runs.
class VmDebugKernelHost final : public vm_detail::VmKernelHost {
public:
  VmDebugKernelHost(uint64_t argCount,
                    const std::vector<std::string_view> *args,
                    const VmHostFunctions *hostFunctions,
                    VmHeapCore &heap,
                    VmTextHeap &textHeap,
                    VmAllocationTable *allocations,
                    const VmForeignBridge *foreignBridge = nullptr)
      : argCount_(argCount), args_(args), hostFunctions_(hostFunctions), heap_(heap),
        textHeap_(textHeap), allocations_(allocations), foreignBridge_(foreignBridge) {
  }

  uint64_t argumentCount() const override {
    return argCount_;
  }
  uint64_t slotBytes() const override {
    return IrSlotBytes;
  }
  size_t maxCallDepth() const override {
    return 4096;
  }

  bool resolveIndirectAddress(uint64_t address,
                              std::vector<uint64_t> &locals,
                              uint64_t *&slot,
                              std::string &error) override {
    return vm_detail::resolveIndirectAddress(address, slotBytes(), locals, heap_, slot, error);
  }
  bool resolveAtomicAddress(uint64_t address,
                            std::vector<uint64_t> &locals,
                            uint64_t *&slot,
                            std::string &error) override {
    return vm_detail::resolveAtomicAddress(address, slotBytes(), locals, heap_, slot, error);
  }
  bool allocateHeapSlots(uint64_t slotCount, uint64_t &address, std::string &error) override {
    if (!heap_.allocate(slotCount, address, error)) {
      return false;
    }
    allocations_->recordAllocation(address);
    return true;
  }
  bool allocateHeapBytes(uint64_t byteCount, uint64_t &address, std::string &error) override {
    if (!heap_.allocateBytes(byteCount, address, error)) {
      return false;
    }
    allocations_->recordAllocation(address);
    return true;
  }
  bool loadHeapByte(uint64_t address,
                    std::vector<uint64_t> &locals,
                    uint8_t &value,
                    std::string &error) override {
    return vm_detail::loadHeapByte(address, slotBytes(), locals, heap_, value, error);
  }
  bool storeHeapByte(uint64_t address,
                     std::vector<uint64_t> &locals,
                     uint8_t value,
                     std::string &error) override {
    return vm_detail::storeHeapByte(address, slotBytes(), locals, heap_, value, error);
  }
  bool loadWidthMemory(IrForeignValueKind kind,
                       uint64_t address,
                       uint64_t &value,
                       std::string &error) override {
    return vm_detail::loadWidthMemory(kind, address, heap_, value, error);
  }
  bool storeWidthMemory(IrForeignValueKind kind,
                        uint64_t address,
                        uint64_t value,
                        std::string &error) override {
    return vm_detail::storeWidthMemory(kind, address, heap_, value, error);
  }
  bool loadHeapSimd128(uint64_t address,
                       std::vector<uint64_t> &locals,
                       uint8_t alignExp,
                       Simd128 &value,
                       std::string &error) override {
    return vm_detail::loadHeapSimd128(address, slotBytes(), locals, heap_, alignExp, value, error);
  }
  bool storeHeapSimd128(uint64_t address,
                        std::vector<uint64_t> &locals,
                        uint8_t alignExp,
                        Simd128 value,
                        std::string &error) override {
    return vm_detail::storeHeapSimd128(address, slotBytes(), locals, heap_, alignExp, value, error);
  }
  bool freeHeapSlots(uint64_t address, std::string &error) override {
    if (!heap_.release(address, error)) {
      return false;
    }
    allocations_->recordFree(address);
    return true;
  }
  bool reallocHeapSlots(uint64_t address,
                        uint64_t slotCount,
                        uint64_t &newAddress,
                        std::string &error) override {
    if (!heap_.reallocate(address, slotCount, newAddress, error)) {
      return false;
    }
    allocations_->recordRealloc(address, newAddress);
    return true;
  }
  bool handlePrintInstruction(const IrModule &module,
                              const IrInstruction &inst,
                              std::vector<uint64_t> &stack,
                              std::string &error) override {
    return vm_detail::handlePrintOpcode(module, inst, stack, args_, error);
  }
  bool handleFileInstruction(const IrModule &module,
                             const IrInstruction &inst,
                             std::vector<uint64_t> &stack,
                             std::vector<uint64_t> &locals,
                             std::string &error) override {
    return vm_detail::handleFileOpcode(module, inst, stack, locals, error);
  }
  bool handleForeignCall(const IrModule &module,
                         const IrInstruction &inst,
                         std::vector<uint64_t> &stack,
                         std::vector<vm_detail::VmKernelFrame> &frames,
                         std::string &error) override {
    if (foreignBridge_ == nullptr) {
      error = "foreign function is called, but this debug session has no foreign bridge";
      return false;
    }
    return vm_detail::callForeignThroughBridge(
        *foreignBridge_, module, inst, stack, frames, *this, heap_, error);
  }
  bool handleHostCall(const IrModule &module,
                      const IrInstruction &inst,
                      std::vector<uint64_t> &stack,
                      std::string &error) override {
    vm_detail::TextHeapContext text{&heap_, &textHeap_};
    return vm_detail::handleVmHostCall(hostFunctions_, module, inst, stack, error, &text);
  }

private:
  uint64_t argCount_ = 0;
  const std::vector<std::string_view> *args_ = nullptr;
  const VmHostFunctions *hostFunctions_ = nullptr;
  VmHeapCore &heap_;
  VmTextHeap &textHeap_;
  VmAllocationTable *allocations_;
  const VmForeignBridge *foreignBridge_ = nullptr;
};

// The task scheduler of a debug session on a program with tasks, with the host it steps on.
struct VmDebugTasks {
  VmDebugTasks(const IrModule &module,
               uint64_t argCount,
               const std::vector<std::string_view> *args,
               const VmHostFunctions *hostFunctions,
               VmHeapCore &heap,
               VmTextHeap &textHeap,
               VmAllocationTable *allocations,
               const std::vector<size_t> &localCounts,
               std::optional<uint64_t> seed,
               const VmForeignBridge *foreignBridge = nullptr)
      : host(argCount, args, hostFunctions, heap, textHeap, allocations, foreignBridge),
        scheduler(module, host, localCounts, seed) {
  }
  VmDebugKernelHost host;
  vm_detail::VmSteppedTasks scheduler;
};

} // namespace primec
