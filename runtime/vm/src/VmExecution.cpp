#include "VmExecution.h"
#include "primec/runtime/VmForeignBridge.h"
#include "VmForeignCall.h"
#include "VmKernelLocalize.h"

#include "VmHeapHelpers.h"
#include "VmIoHelpers.h"
#include "VmThreadedTasks.h"
#include "primec/runtime/VmExecutionKernel.h"
#include "primec/runtime/VmHeapArenas.h"
#include "primec/runtime/VmTextHeap.h"

#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace primec::vm_detail {

bool handleVmHostCall(const VmHostFunctions *hostFunctions,
                      const IrModule &module,
                      const IrInstruction &inst,
                      std::vector<uint64_t> &stack,
                      std::string &error,
                      TextHeapContext *text,
                      std::mutex *hostLock,
                      const std::thread::id *mainThread) {
  if (inst.imm >= module.hostImports.size()) {
    error = "invalid host import index in IR";
    return false;
  }
  const IrHostImport &import = module.hostImports[static_cast<size_t>(inst.imm)];
  const std::string_view textName = textHostFunctionName(import.name);
  if (text != nullptr && !textName.empty()) {
    const size_t textArgCount = import.parameters.size();
    if (stack.size() < textArgCount) {
      error = "IR stack underflow on host call " + import.name;
      return false;
    }
    const size_t textBase = stack.size() - textArgCount;
    uint64_t textResult = 0;
    bool known = false;
    if (textName == "__pstext_argument") {
      // The entry argument at the index, copied into a fresh string-heap block (0 for none or empty).
      const int64_t index = static_cast<int32_t>(stack[textBase]);
      std::string_view argument;
      if (text->args != nullptr && index >= 0 && static_cast<size_t>(index) < text->args->size()) {
        argument = (*text->args)[static_cast<size_t>(index)];
      }
      if (!text->heap->allocate(*text->core, argument.size() + (argument.empty() ? 0 : 1), textResult, error)) {
        return false;
      }
      if (!argument.empty()) {
        std::copy(argument.begin(), argument.end(), reinterpret_cast<char *>(text->core->byteAt(textResult)));
      }
      stack.resize(textBase);
      stack.push_back(textResult);
      return true;
    }
    if (textName == "__pstext_literal") {
      // The address of a module string literal's bytes: the string index comes from the stack.
      const std::string *literal = nullptr;
      std::string lookupError;
      if (!resolveVmString(module, stack[textBase], literal, lookupError)) {
        error = "invalid string index passed to " + import.name;
        return false;
      }
      if (!text->heap->literal(*text->core, stack[textBase], vmStringCount(module), literal->data(), literal->size(),
                               textResult, error)) {
        return false;
      }
      stack.resize(textBase);
      stack.push_back(textResult);
      return true;
    }
    if (textName == "__pstext_print" && text->output != nullptr && textArgCount == 3) {
      // Printed run-time text goes where the print instructions write (the run's output sink).
      const uint64_t length = stack[textBase + 1];
      const uint8_t *first = length == 0 ? nullptr : text->core->byteSpan(stack[textBase], length);
      if (length != 0 && first == nullptr) {
        error = "invalid text range: " + std::to_string(length) + " bytes at " +
                std::to_string(stack[textBase]);
        return false;
      }
      writePrintedText(
          std::string_view(reinterpret_cast<const char *>(first), static_cast<size_t>(length)),
          stack[textBase + 2],
          text->output);
      stack.resize(textBase);
      return true;
    }
    if (!callTextHostFunction(*text->heap,
                              *text->core,
                              textName,
                              stack.data() + textBase,
                              textResult,
                              known,
                              error)) {
      return false;
    }
    if (known) {
      stack.resize(textBase);
      if (import.returnKind != IrHostValueKind::Void) {
        stack.push_back(textResult);
      }
      return true;
    }
  }
  const VmHostBinding *binding = hostFunctions != nullptr ? hostFunctions->find(import.name) : nullptr;
  if (binding == nullptr || (!binding->invoke && !binding->invokeString)) {
    error = unboundHostFunctionMessage(import);
    return false;
  }
  // Threads mode: a host function runs one at a time unless it is registered reentrant, and a main-thread-only one
  // faults off the main thread (the `__pstext_*` functions above work on the calling thread's own string heap and
  // take no part in it).
  std::unique_lock<std::mutex> hostGuard;
  if (hostLock != nullptr) {
    if (binding->threading == VmHostThreading::MainThreadOnly) {
      if (mainThread != nullptr && std::this_thread::get_id() != *mainThread) {
        error = import.name + " called off the main thread";
        return false;
      }
    } else if (binding->threading == VmHostThreading::Serialized) {
      hostGuard = std::unique_lock<std::mutex>(*hostLock);
    }
  }
  const size_t argCount = import.parameters.size();
  if (stack.size() < argCount) {
    error = "IR stack underflow on host call " + import.name;
    return false;
  }
  const size_t base = stack.size() - argCount;
  // Text parameters: the host receives a pointer to a string_view over the NUL-terminated bytes (valid for
  // the duration of the call); `textViews` keeps those views at stable addresses.
  std::vector<std::string_view> textViews;
  textViews.reserve(argCount);
  for (size_t i = 0; i < argCount; ++i) {
    if (import.parameters[i] == IrHostValueKind::Text) {
      uint64_t &slot = stack[base + i];
      std::string_view view;
      const std::string *literal = nullptr;
      std::string literalError;
      if (slot != 0 && !VmHeapCore::isByteAddress(slot) &&
          resolveVmString(module, slot, literal, literalError)) {
        view = *literal;
      } else if (slot == 0) {
        view = std::string_view();
      } else if (text != nullptr && text->core != nullptr && VmHeapCore::isByteAddress(slot)) {
        uint64_t remaining = 0;
        const uint8_t *first = text->core->byteRegion(slot, remaining);
        if (first == nullptr) {
          error = "invalid text address passed to host function " + import.name;
          return false;
        }
        if (text->heap != nullptr) {
          uint64_t textBlockBytes = 0;
          std::string ignored;
          if (textBlockSize(*text->heap, *text->core, slot, textBlockBytes, ignored) &&
              textBlockBytes < remaining) {
            remaining = textBlockBytes;
          }
        }
        const uint8_t *end = first + remaining;
        const uint8_t *last = first;
        while (last != end && *last != 0) {
          ++last;
        }
        view = std::string_view(reinterpret_cast<const char *>(first),
                                static_cast<size_t>(last - first));
      } else {
        error = "invalid text passed to host function " + import.name;
        return false;
      }
      textViews.push_back(view);
      slot = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&textViews.back()));
      continue;
    }
    if (import.parameters[i] == IrHostValueKind::BytePointer) {
      // A byte buffer: the host receives a `uint8_t *` to the first of the `length` bytes (the next parameter), all
      // in one live byte region, as `optexe` passes it; address 0 with length 0 is null.
      const bool hasLength = i + 1 < argCount && import.parameters[i + 1] == IrHostValueKind::U64;
      if (!hasLength || text == nullptr) {
        error = "invalid byte pointer passed to host function " + import.name;
        return false;
      }
      uint64_t &slot = stack[base + i];
      const uint64_t length = stack[base + i + 1];
      if (slot == 0 && length == 0) {
        continue;
      }
      uint8_t *first = text->core->byteSpan(slot, length, true);
      if (first == nullptr) {
        error = "invalid byte pointer passed to host function " + import.name;
        return false;
      }
      slot = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(first));
      continue;
    }
    if (import.parameters[i] == IrHostValueKind::String) {
      uint64_t &slot = stack[base + i];
      const std::string *text = nullptr;
      std::string lookupError;
      if (!resolveVmString(module, slot, text, lookupError)) {
        error = "invalid string index passed to host function " + import.name;
        return false;
      }
      slot = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(text));
    }
  }
  uint64_t result = 0;
  std::string hostError;
  bool ok = false;
  if (import.returnKind == IrHostValueKind::String) {
    error = "host function " + import.name + " returns a string, which a host cannot do; it returns text as a String";
    return false;
  }
  const bool returnsText = import.returnKind == IrHostValueKind::Text && binding->invokeString;
  if (returnsText && text == nullptr) {
    error = "host function " + import.name + " returns text, which this VM host does not support";
    return false;
  }
  try {
    if (returnsText) {
      std::string produced;
      ok = binding->invokeString(stack.data() + base, produced, hostError);
      if (ok) {
        // The text becomes a fresh string-heap block (0 for empty text) that the program owns.
        std::string allocateError;
        if (!text->heap->allocate(*text->core, produced.size() + (produced.empty() ? 0 : 1), result, allocateError)) {
          ok = false;
          hostError = allocateError;
        } else if (!produced.empty()) {
          uint8_t *block = text->core->byteAt(result);
          std::copy(produced.begin(), produced.end(), reinterpret_cast<char *>(block));
        }
      }
    } else {
      ok = binding->invoke(stack.data() + base, result, hostError);
    }
  } catch (const std::exception &exception) {
    hostError = std::string("exception: ") + exception.what();
  } catch (...) {
    hostError = "unknown exception";
  }
  if (!ok) {
    error = "host function " + import.name + " failed" + (hostError.empty() ? "" : ": " + hostError);
    return false;
  }
  stack.resize(base);
  switch (import.returnKind) {
  case IrHostValueKind::Void:
    break;
  case IrHostValueKind::I32:
    stack.push_back(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(result))));
    break;
  case IrHostValueKind::Bool:
    stack.push_back(result != 0 ? 1u : 0u);
    break;
  case IrHostValueKind::U8:
    stack.push_back(result & 0xFFull);
    break;
  case IrHostValueKind::I64:
  case IrHostValueKind::U64:
  case IrHostValueKind::F64:
  case IrHostValueKind::String:
  case IrHostValueKind::Text:
  case IrHostValueKind::BytePointer:
    stack.push_back(result);
    break;
  case IrHostValueKind::F32:
    stack.push_back(result & 0xFFFFFFFFull);
    break;
  }
  return true;
}

namespace {

class RuntimeVmKernelHost final : public VmKernelHost {
public:
  RuntimeVmKernelHost(uint64_t argCount,
                      const std::vector<std::string_view> *args,
                      const VmHostFunctions *hostFunctions,
                      const VmOutputSink *outputSink,
                      const std::atomic<bool> *cancel,
                      std::optional<uint64_t> scheduleSeed,
                      bool taskThreads,
                      const VmSyncLogPaths *syncLog,
                      const VmForeignBridge *foreignBridge)
      : argCount_(argCount), hostFunctions_(hostFunctions), args_(args), outputSink_(outputSink),
        cancel_(cancel), scheduleSeed_(scheduleSeed), syncLog_(syncLog),
        foreignBridge_(foreignBridge) {
    if (taskThreads) {
      arenas_ = std::make_unique<VmHeapArenas>();
    }
  }

  const std::atomic<bool> *cancelFlag() const override { return cancel_; }
  std::optional<uint64_t> scheduleSeed() const override {
    return scheduleSeed_;
  }

  const VmSyncLogPaths *syncLogPaths() const override {
    return syncLog_;
  }

  uint64_t argumentCount() const override { return argCount_; }
  uint64_t slotBytes() const override { return IrSlotBytes; }
  size_t maxCallDepth() const override { return 4096; }

  bool runsTasksOnThreads() const override {
    return arenas_ != nullptr;
  }
  void *acquireTaskHeap(std::string &error) override {
    return arenas_->acquire(error);
  }
  void enterTaskHeap(void *heap) override {
    threadBinding() = {this, static_cast<VmHeapArena *>(heap)};
  }
  void releaseTaskHeap(void *heap) override {
    arenas_->release(static_cast<VmHeapArena *>(heap));
  }

  bool resolveIndirectAddress(uint64_t address,
                              std::vector<uint64_t> &locals,
                              uint64_t *&slot,
                              std::string &error) override {
    return vm_detail::resolveIndirectAddress(address, slotBytes(), locals, core(), slot, error);
  }
  bool resolveAtomicAddress(uint64_t address,
                            std::vector<uint64_t> &locals,
                            uint64_t *&slot,
                            std::string &error) override {
    return vm_detail::resolveAtomicAddress(address, slotBytes(), locals, core(), slot, error);
  }

  bool allocateHeapSlots(uint64_t slotCount, uint64_t &address, std::string &error) override {
    return core().allocate(slotCount, address, error);
  }

  bool allocateHeapBytes(uint64_t byteCount, uint64_t &address, std::string &error) override {
    return core().allocateBytes(byteCount, address, error);
  }

  bool loadHeapByte(uint64_t address, std::vector<uint64_t> &locals, uint8_t &value, std::string &error) override {
    return vm_detail::loadHeapByte(address, slotBytes(), locals, core(), value, error);
  }

  bool storeHeapByte(uint64_t address, std::vector<uint64_t> &locals, uint8_t value, std::string &error) override {
    return vm_detail::storeHeapByte(address, slotBytes(), locals, core(), value, error);
  }

  bool loadWidthMemory(IrForeignValueKind kind,
                       uint64_t address,
                       uint64_t &value,
                       std::string &error) override {
    return vm_detail::loadWidthMemory(kind, address, core(), value, error);
  }

  bool storeWidthMemory(IrForeignValueKind kind,
                        uint64_t address,
                        uint64_t value,
                        std::string &error) override {
    return vm_detail::storeWidthMemory(kind, address, core(), value, error);
  }

  bool loadHeapSimd128(uint64_t address,
                       std::vector<uint64_t> &locals,
                       uint8_t alignExp,
                       Simd128 &value,
                       std::string &error) override {
    return vm_detail::loadHeapSimd128(address, slotBytes(), locals, core(), alignExp, value, error);
  }

  bool storeHeapSimd128(uint64_t address,
                        std::vector<uint64_t> &locals,
                        uint8_t alignExp,
                        Simd128 value,
                        std::string &error) override {
    return vm_detail::storeHeapSimd128(
        address, slotBytes(), locals, core(), alignExp, value, error);
  }

  bool freeHeapSlots(uint64_t address, std::string &error) override {
    return core().release(address, error);
  }

  bool reallocHeapSlots(uint64_t address,
                        uint64_t slotCount,
                        uint64_t &newAddress,
                        std::string &error) override {
    return core().reallocate(address, slotCount, newAddress, error);
  }

  bool handlePrintInstruction(const IrModule &module,
                              const IrInstruction &inst,
                              std::vector<uint64_t> &stack,
                              std::string &error) override {
    const HostGuard guard(*this);
    return handlePrintOpcode(module, inst, stack, args_, error, outputSink_);
  }

  bool handleFileInstruction(const IrModule &module,
                             const IrInstruction &inst,
                             std::vector<uint64_t> &stack,
                             std::vector<uint64_t> &locals,
                             std::string &error) override {
    const HostGuard guard(*this);
    return handleFileOpcode(module, inst, stack, locals, error, outputSink_);
  }

  bool handleForeignCall(const IrModule &module,
                         const IrInstruction &inst,
                         std::vector<uint64_t> &stack,
                         std::vector<VmKernelFrame> &frames,
                         std::string &error) override {
    if (inst.imm >= module.foreignImports.size()) {
      error = "invalid foreign import index in IR";
      return false;
    }
    const IrForeignImport &import = module.foreignImports[static_cast<size_t>(inst.imm)];
    if (foreignBridge_ == nullptr) {
      error = "foreign function " + import.symbol + " is called, but this VM has no foreign bridge";
      return false;
    }
    // Task threads: a foreign function runs behind the host lock unless it is thread_safe, and main_thread_only ones
    // fault off the thread that started the run (the same rules as a host function of the embedder).
    std::unique_lock<std::mutex> guard;
    if (arenas_) {
      if (import.threading == IrForeignThreading::MainThreadOnly) {
        if (std::this_thread::get_id() != mainThread_) {
          error = import.symbol + " called off the main thread";
          return false;
        }
      } else if (import.threading == IrForeignThreading::Serialized) {
        guard = std::unique_lock<std::mutex>(hostLock_);
      }
    }
    return callForeignThroughBridge(
        *foreignBridge_, module, inst, stack, frames, *this, core(), error);
  }

  bool handleHostCall(const IrModule &module,
                      const IrInstruction &inst,
                      std::vector<uint64_t> &stack,
                      std::string &error) override {
    TextHeapContext text{&core(), &textHeap(), args_, outputSink_};
    return handleVmHostCall(hostFunctions_,
                            module,
                            inst,
                            stack,
                            error,
                            &text,
                            arenas_ ? &hostLock_ : nullptr,
                            &mainThread_);
  }

private:
  // The heap a thread binds in threads mode: the arena its task acquired, and the host it belongs to, so a stale
  // binding of an earlier run is never used. A thread without one (the run's calling thread) uses the first arena.
  struct ThreadBinding {
    const void *host = nullptr;
    VmHeapArena *arena = nullptr;
  };
  static ThreadBinding &threadBinding() {
    thread_local ThreadBinding binding;
    return binding;
  }
  VmHeapArena &arena() {
    const ThreadBinding &binding = threadBinding();
    return binding.host == this ? *binding.arena : arenas_->main();
  }
  VmHeapCore &core() {
    return arenas_ ? arena().core : heap_;
  }
  VmTextHeap &textHeap() {
    return arenas_ ? arena().text : textHeap_;
  }

  // Prints and file operations take the one host lock in threads mode, so a line is written by one thread at a time
  // and the output sink needs no lock of its own.
  class HostGuard {
  public:
    explicit HostGuard(RuntimeVmKernelHost &host) {
      if (host.arenas_) {
        lock_ = std::unique_lock<std::mutex>(host.hostLock_);
      }
    }

  private:
    std::unique_lock<std::mutex> lock_;
  };

  uint64_t argCount_ = 0;
  const VmHostFunctions *hostFunctions_ = nullptr;
  const std::vector<std::string_view> *args_ = nullptr;
  const VmOutputSink *outputSink_ = nullptr;
  const std::atomic<bool> *cancel_ = nullptr;
  std::optional<uint64_t> scheduleSeed_;
  const VmSyncLogPaths *syncLog_ = nullptr;
  const VmForeignBridge *foreignBridge_ = nullptr;
  VmHeapCore heap_;
  VmTextHeap textHeap_;
  // Threads mode only: one arena per task thread (arena 0 is the main task's), and the host lock.
  std::unique_ptr<VmHeapArenas> arenas_;
  std::mutex hostLock_;
  // The thread that started the run, which is the main task's: where a main-thread-only host function may run.
  std::thread::id mainThread_ = std::this_thread::get_id();
};

} // namespace

bool executeVmModule(const IrModule &module,
                     uint64_t &result,
                     std::string &error,
                     uint64_t argCount,
                     const std::vector<std::string_view> *args,
                     const VmHostFunctions *hostFunctions,
                     const VmOutputSink *outputSink,
                     const std::atomic<bool> *cancel,
                     std::optional<uint64_t> scheduleSeed,
                     bool taskThreads,
                     const VmSyncLogPaths *syncLog,
                     const VmForeignBridge *foreignBridge,
                     const SsaModule *ssa) {
  if (!module.hostImports.empty()) {
    // Not a function-local static: statics must not hold arena-allocated state.
    const VmHostFunctions noBindings;
    if (!(hostFunctions != nullptr ? *hostFunctions : noBindings)
             .verify(module, error, UnboundHostImports::ReportAtCall)) {
      return false;
    }
  }
  RuntimeVmKernelHost host(argCount,
                           args,
                           hostFunctions,
                           outputSink,
                           cancel,
                           scheduleSeed,
                           taskThreads,
                           syncLog,
                           foreignBridge);
  return executeVmKernel(module, host, result, error, ssa);
}

} // namespace primec::vm_detail
