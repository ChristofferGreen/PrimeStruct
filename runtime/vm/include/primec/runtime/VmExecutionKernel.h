#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec::vm_detail {

// The files of a run's synchronization-order log (docs/spec/vm-design.md, Synchronization record and replay): a
// non-empty `record` is written by a `--vm-threads` run, a non-empty `replay` is read by a run on the deterministic
// scheduler. The two are never both set.
struct VmSyncLogPaths {
  std::string record;
  std::string replay;
};

struct VmKernelFrame;

class VmKernelHost {
public:
  virtual ~VmKernelHost() = default;

  virtual uint64_t argumentCount() const = 0;
  virtual uint64_t slotBytes() const = 0;
  virtual size_t maxCallDepth() const = 0;
  // A host that can be cancelled answers the flag a run polls (null: never cancelled; see Vm::setCancelFlag).
  virtual const std::atomic<bool> *cancelFlag() const { return nullptr; }
  // The schedule of a module with tasks (docs/spec/vm-design.md, Tasks): none is the eager default, a seed picks the
  // next task at every switch point with a generator seeded by it.
  virtual std::optional<uint64_t> scheduleSeed() const {
    return std::nullopt;
  }

  // The sync-order log files of the run (null: none).
  virtual const VmSyncLogPaths *syncLogPaths() const {
    return nullptr;
  }

  // Threads mode (--vm-threads; docs/spec/vm-design.md, Tasks on threads): a host that answers true runs each task on
  // a thread of its own with a heap and string heap of its own, and is called from several threads at once.
  virtual bool runsTasksOnThreads() const {
    return false;
  }
  // Called by the spawning thread for the task it is about to start: the heap the task allocates from, as an opaque
  // token (null with `error` set when none can be had).
  virtual void *acquireTaskHeap(std::string &error) {
    error = "task threads are not supported by this VM host";
    return nullptr;
  }
  // The first thing a task thread does: its heap calls then use `heap`. The calling thread of a run is the main task
  // and needs no call (it uses the first arena).
  virtual void enterTaskHeap(void *heap) {
    (void)heap;
  }
  // Gives the heap back, when its task ended or never started: its live blocks stay valid, and a later task reuses
  // the arena.
  virtual void releaseTaskHeap(void *heap) {
    (void)heap;
  }

  virtual bool resolveIndirectAddress(uint64_t address,
                                      std::vector<uint64_t> &locals,
                                      uint64_t *&slot,
                                      std::string &error) = 0;
  // The 8-byte cell an atomic opcode works on: what resolveIndirectAddress answers, and also an 8-byte aligned address
  // of a byte region (the owner count inside a SharedString's text block). A host whose heap has no byte regions keeps
  // this default.
  virtual bool resolveAtomicAddress(uint64_t address,
                                    std::vector<uint64_t> &locals,
                                    uint64_t *&slot,
                                    std::string &error) {
    return resolveIndirectAddress(address, locals, slot, error);
  }
  virtual bool allocateHeapSlots(uint64_t slotCount,
                                 uint64_t &address,
                                 std::string &error) = 0;
  // Byte memory (HeapAllocBytes, LoadU8, StoreU8). Hosts without a byte heap keep these
  // defaults, which fault with a diagnostic.
  virtual bool allocateHeapBytes(uint64_t byteCount, uint64_t &address, std::string &error) {
    (void)byteCount;
    (void)address;
    error = "byte memory is not supported by this VM host";
    return false;
  }
  virtual bool loadHeapByte(uint64_t address, std::vector<uint64_t> &locals, uint8_t &value, std::string &error) {
    (void)address;
    (void)locals;
    (void)value;
    error = "byte memory is not supported by this VM host";
    return false;
  }
  virtual bool storeHeapByte(uint64_t address, std::vector<uint64_t> &locals, uint8_t value, std::string &error) {
    (void)address;
    (void)locals;
    (void)value;
    error = "byte memory is not supported by this VM host";
    return false;
  }
  // Width-sized C-layout memory access (LoadWidth, StoreWidth) supporting both VM tagged byte
  // regions and raw machine addresses.
  virtual bool
  loadWidthMemory(IrForeignValueKind kind, uint64_t address, uint64_t &value, std::string &error) {
    (void)kind;
    (void)address;
    (void)value;
    error = "width memory access is not supported by this VM host";
    return false;
  }
  virtual bool
  storeWidthMemory(IrForeignValueKind kind, uint64_t address, uint64_t value, std::string &error) {
    (void)kind;
    (void)address;
    (void)value;
    error = "width memory access is not supported by this VM host";
    return false;
  }
  // 128-bit SIMD memory access (SimdLoad, SimdStore). Hosts with a byte heap override these to
  // validate null, alignment, and bounds via checkSimdMemoryAccess and transfer 16 little-endian bytes.
  virtual bool loadHeapSimd128(uint64_t address,
                               std::vector<uint64_t> &locals,
                               uint8_t alignExp,
                               Simd128 &value,
                               std::string &error) {
    (void)address;
    (void)locals;
    (void)alignExp;
    (void)value;
    error = "SIMD memory access is not supported by this VM host";
    return false;
  }
  virtual bool storeHeapSimd128(uint64_t address,
                                std::vector<uint64_t> &locals,
                                uint8_t alignExp,
                                Simd128 value,
                                std::string &error) {
    (void)address;
    (void)locals;
    (void)alignExp;
    (void)value;
    error = "SIMD memory access is not supported by this VM host";
    return false;
  }
  virtual bool freeHeapSlots(uint64_t address, std::string &error) = 0;
  virtual bool reallocHeapSlots(uint64_t address,
                                uint64_t slotCount,
                                uint64_t &newAddress,
                                std::string &error) = 0;

  virtual bool handlePrintInstruction(const IrModule &module,
                                      const IrInstruction &inst,
                                      std::vector<uint64_t> &stack,
                                      std::string &error) = 0;
  virtual bool handleFileInstruction(const IrModule &module,
                                     const IrInstruction &inst,
                                     std::vector<uint64_t> &stack,
                                     std::vector<uint64_t> &locals,
                                     std::string &error) = 0;
  // Executes IrOpcode::CallForeign: pops the import's parameters from `stack` and pushes its result. `frames` are the
  // live frames, which resolve the VM addresses of the arguments. A host without a foreign bridge keeps this default.
  virtual bool handleForeignCall(const IrModule &module,
                                 const IrInstruction &inst,
                                 std::vector<uint64_t> &stack,
                                 std::vector<VmKernelFrame> &frames,
                                 std::string &error) {
    (void)module;
    (void)inst;
    (void)stack;
    (void)frames;
    error = "CallForeign is not supported by this VM host";
    return false;
  }
  // Executes IrOpcode::CallHost. Hosts that cannot serve host calls keep this
  // default, which faults with a diagnostic.
  virtual bool handleHostCall(const IrModule &module,
                              const IrInstruction &inst,
                              std::vector<uint64_t> &stack,
                              std::string &error) {
    (void)module;
    (void)inst;
    (void)stack;
    error = "host calls are not supported by this VM host";
    return false;
  }
};

// One activation record of the kernel (and of debug sessions, which step the
// same kernel).
struct VmKernelFrame {
  const IrFunction *function = nullptr;
  size_t functionIndex = 0;
  std::vector<uint64_t> locals;
  // The frame's first local in the run's one numbering of all live locals: the caller's base plus the caller's
  // local count. A local address is (localsBase + index) * slot bytes, so it names the same slot in every frame.
  size_t localsBase = 0;
  size_t ip = 0;
  bool returnValueToCaller = false;
};

enum class VmKernelStepOutcome { Continue, Exit, Fault };

// What a single step did to the call stack, for debug hooks. `functionIndex` is
// the callee for Call and the popped function for Return/Exit.
enum class VmKernelStepKind { Other, Call, Return, Exit };

struct VmKernelStepEvent {
  VmKernelStepKind kind = VmKernelStepKind::Other;
  size_t functionIndex = 0;
  bool returnsValueToCaller = false;
};

// Number of local slots the function needs (highest local index used + 1).
size_t computeVmKernelLocalCount(const IrFunction &function);

// Executes exactly one instruction of the top frame. `localCounts[i]` is the
// local slot count of function i. On Exit the final value is stored in
// `result` and `frames` is left as is.
VmKernelStepOutcome stepVmKernel(const IrModule &module,
                                 VmKernelHost &host,
                                 std::vector<uint64_t> &stack,
                                 std::vector<VmKernelFrame> &frames,
                                 const std::vector<size_t> &localCounts,
                                 uint64_t &result,
                                 VmKernelStepEvent &event,
                                 std::string &error);

bool executeVmKernel(const IrModule &module,
                     VmKernelHost &host,
                     uint64_t &result,
                     std::string &error,
                     const SsaModule *ssa = nullptr);

bool isVmKernelPrintOpcode(IrOpcode op);
bool isVmKernelFileOpcode(IrOpcode op);

} // namespace primec::vm_detail
