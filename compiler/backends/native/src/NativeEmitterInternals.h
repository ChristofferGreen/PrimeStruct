#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <functional>
#include <string>
#include <array>
#include <string_view>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir/IrNativeTextHost.h"
#include "primec/runtime/VmTextHeap.h"
#include "NativeEmitterArm64PureOps.h"
#include "NativeRuntimeBlobData.h"
#include "runtime/PrimeRtLayout.h"
#include "NativeEmitterRegAlloc.h"
#include "NativeEmitterArm64SimdReg.h"
#include "primec/ir/IrSimd.h"

#if defined(__APPLE__)
#include <signal.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#endif

namespace primec::native_emitter {

constexpr uint64_t PageSize =
#if defined(__arm64__) || defined(__aarch64__)
    0x4000;
#else
    0x1000;
#endif
constexpr uint64_t PageZeroSize = 0x100000000ull;
constexpr uint64_t TextVmAddr = 0x100000000ull;
#if defined(__APPLE__)
constexpr uint32_t PrintScratchBytes = 32;
constexpr uint32_t PrintScratchSlots = (PrintScratchBytes + 15) / 16;
#endif
#if defined(__APPLE__)
constexpr uint64_t SysRead = SYS_read;
constexpr uint64_t SysWrite = SYS_write;
constexpr uint64_t SysOpen = SYS_open;
constexpr uint64_t SysClose = SYS_close;
constexpr uint64_t SysFsync = SYS_fsync;
constexpr uint64_t SysExit = SYS_exit;
#else
constexpr uint64_t SysRead = 0;
constexpr uint64_t SysWrite = 0;
constexpr uint64_t SysOpen = 0;
constexpr uint64_t SysClose = 0;
constexpr uint64_t SysFsync = 0;
constexpr uint64_t SysExit = 0;
#endif
constexpr uint64_t HeapHeaderMagic = 0x5053484541503031ull;
// The header magic of a byte region (HeapAllocBytes): the same block layout as a slot allocation, but
// HeapRealloc counts its size in bytes.
constexpr uint64_t HeapHeaderMagicBytes = 0x5053484541503032ull;
// arm64 (NativeEmitterInternalsArm64Heap.h): the magics of pooled blocks of the two kinds (a mapped block's magic
// plus 2) and of a pooled block on a free list, the largest pooled block (slots, header included), the pool's
// chunk size and its size classes, and the allocator state in the data segment (chunk cursor and end, then one
// free-list head per class).
constexpr uint64_t HeapHeaderMagicPooled = HeapHeaderMagic + 2;
constexpr uint64_t HeapHeaderMagicPooledBytes = HeapHeaderMagicBytes + 2;
constexpr uint64_t HeapHeaderMagicFree = 0x5053484541503046ull;
// The magic of a text block in a string arena: it is never freed one by one, and its arena's end makes it free.
constexpr uint64_t HeapHeaderMagicArena = HeapHeaderMagicBytes + 4;
constexpr uint64_t HeapStateBytes = PRT_STATE_BYTES;

// The runtime blob (runtime/PrimeRt.c) is written against the same layout (runtime/PrimeRtLayout.h).
static_assert(HeapHeaderMagic == PRT_HEAP_HEADER_MAGIC, "runtime blob heap magic");
static_assert(HeapHeaderMagicBytes == PRT_HEAP_HEADER_MAGIC_BYTES,
              "runtime blob heap magic of byte regions");
static_assert(HeapHeaderMagicPooled == PRT_HEAP_HEADER_MAGIC_POOLED,
              "runtime blob pooled heap magic");
static_assert(HeapHeaderMagicPooledBytes == PRT_HEAP_HEADER_MAGIC_POOLED_BYTES,
              "runtime blob pooled byte magic");
static_assert(HeapHeaderMagicFree == PRT_HEAP_HEADER_MAGIC_FREE, "runtime blob free magic");
static_assert(IrSlotBytes == PRT_SLOT_BYTES, "runtime blob slot size");

// A word of the embedded runtime blob that needs the final address of the data segment or of the code: the page or
// page offset of the allocator state (`value` is the byte offset into it) or of a byte of the code (`value` is
// that byte's offset from the start of the code).
struct RuntimeReloc {
  size_t word = 0; // the word index in the emitted code
  native_runtime::RelocKind kind = native_runtime::RelocKind::Page21;
  native_runtime::RelocTarget target = native_runtime::RelocTarget::State;
  int64_t value = 0;
};

inline uint64_t alignTo(uint64_t value, uint64_t alignment) {
  if (alignment == 0) {
    return value;
  }
  uint64_t mask = alignment - 1;
  return (value + mask) & ~mask;
}

struct Arm64InstrumentationCounters {
  uint64_t valueStackPushCount = 0;
  uint64_t valueStackPopCount = 0;
  uint64_t spillCount = 0;
  uint64_t reloadCount = 0;
};

// The word buffer of Arm64Emitter. A value-stack pop may erase the push before it
// (Arm64Emitter::emitReloadReg), which shifts every word after the push, so the push may only be
// erased while nobody has read a word index since it was written. Every read of size() (labels,
// branch sites, checkpoints, instruction offsets, whichever accessor a template uses) and every
// resize() ends that window; only the fusion itself goes through the non-observing accessors.
class Arm64CodeWords {
public:
  size_t size() const {
    fusionEnd_ = SIZE_MAX;
    return words_.size();
  }
  void resize(size_t count) {
    fusionEnd_ = SIZE_MAX;
    words_.resize(count);
  }
  void push_back(uint32_t word) {
    words_.push_back(word);
  }
  // Writes a word at an index read earlier (a branch patch); no index moves.
  void patch(size_t index, uint32_t word) {
    if (index < words_.size()) {
      words_[index] = word;
    }
  }
  std::vector<uint32_t>::const_iterator begin() const {
    return words_.begin();
  }
  std::vector<uint32_t>::const_iterator end() const {
    return words_.end();
  }

  // The fusion window: opened at the current end after a push or a fused pop, open while no
  // word was added and no index read since.
  void openFusionWindow() {
    fusionEnd_ = words_.size();
  }
  void closeFusionWindow() {
    fusionEnd_ = SIZE_MAX;
  }
  bool fusionWindowOpen() const {
    return fusionEnd_ == words_.size();
  }
  // The index the next word gets, without closing the window: only for the fusion's own record
  // of the push it may erase.
  size_t nextIndexForFusion() const {
    return words_.size();
  }
  void eraseFusedPush(size_t index) {
    words_.erase(words_.begin() + static_cast<std::ptrdiff_t>(index));
  }

private:
  std::vector<uint32_t> words_;
  mutable size_t fusionEnd_ = SIZE_MAX;
};

class Arm64Emitter {
public:
  static constexpr uint32_t MaxLdrStrOffsetBytes = 0xFFFu * 8u;

  void setValueStackCacheEnabled(bool enabled) {
    valueStackCacheEnabled_ = enabled;
    if (!valueStackCacheEnabled_) {
      hasValueStackCache_ = false;
    }
  }

  void flushValueStackCachePublic() {
    flushValueStackCache();
  }

  bool beginFunction(uint64_t frameSize, bool resetValueStack, std::string &error) {
    (void)error;
    hasValueStackCache_ = false;
    frameSize_ = frameSize;
    if (frameSize_ > 0) {
      emitAdjustSp(frameSize_, false);
    }
    emit(encodeAddRegImm(27, 31, 0));
    if (resetValueStack) {
      if (frameSize_ == 0) {
        emit(encodeAddRegImm(28, 27, 0));
      } else if (frameSize_ <= 4095) {
        emit(encodeAddRegImm(28, 27, static_cast<uint16_t>(frameSize_)));
      } else {
        emitMovImm64(9, frameSize_);
        emit(encodeAddReg(28, 27, 9));
      }
    }
    return true;
  }

  void emitCaptureEntryArgs() {
    emitMovReg(19, 0);
    emitMovReg(20, 1);
  }

  void emitMovRegPublic(uint8_t rd, uint8_t rn) {
    emitMovReg(rd, rn);
  }

  void emitPushI32(int32_t value) {
    emitPushImm64(static_cast<uint64_t>(static_cast<int64_t>(value)));
  }

  void emitPushI64(uint64_t value) {
    emitPushImm64(value);
  }

  void emitPushF32(uint32_t bits) {
    emitPushImm64(bits);
  }

  void emitPushF64(uint64_t bits) {
    emitPushImm64(bits);
  }

  // A pushed integer constant feeding AddI*/SubI* or an integer comparison, as the instruction's
  // immediate operand: `add`/`sub` of a 12-bit immediate (or `#imm, lsl #12`, or the
  // negated constant through the other instruction), `cmp`/`cmn` for the comparisons. A constant 0
  // added or subtracted emits nothing. False, with nothing emitted, for any other opcode or a
  // constant without such an encoding.
  bool tryEmitImmediateOperand(IrOpcode op, uint64_t constant);

  // For encoder tests (tests/support/NativeEmitterEncodings.h).
  void emitMovImm64Public(uint8_t rd, uint64_t value) {
    emitMovImm64(rd, value);
  }
  void emitWordPublic(uint32_t word) {
    emit(word);
  }
  void patchWordPublic(size_t index, uint32_t word) {
    patchWord(index, word);
  }
  void recordHeapAllocCallPublic(size_t site) {
    heapAllocCalls_.push_back(site);
  }
  void recordHeapFreeCallPublic(size_t site) {
    heapFreeCalls_.push_back(site);
  }
  void emitAdjustSpPublic(uint64_t amount, bool add) {
    emitAdjustSp(amount, add);
  }
  void emitPushRegPublic(uint8_t reg) {
    emitPushReg(reg);
  }
  void emitPopRegPublic(uint8_t reg) {
    emitPopReg(reg);
  }
  void setSimdWideSlots(bool enabled) {
    simdWideSlots_ = enabled;
  }
  void emitHeapStateAddressPublic(uint8_t reg = 9) {
    emitHeapStateAddress(reg);
  }
  // Reads the buffer size directly, as a template might instead of currentWordIndex(): pins that
  // such a read also keeps a pending push in place.
  size_t codeWordCountPublic() const {
    return code_.size();
  }

  void emitLoadLocal(uint32_t index) {
    if (simdWideSlots_) {
      flushValueStackCache();
      emitMovImm64(1, localOffset(index));
      emit(encodeAddReg(1, 27, 1));
      emit(0x3DC00020u); // LDR q0, [x1]
      emit(0x3C9F0F80u); // STR q0, [x28, #-16]!
      return;
    }
    emitLoadLocalToReg(0, index);
    emitPushReg(0);
  }

  void emitLoadLocalToReg(uint8_t reg, uint32_t index) {
    uint64_t offset = localOffset(index);
    if (offset <= MaxLdrStrOffsetBytes) {
      emit(encodeLdrRegBase(reg, 27, static_cast<uint16_t>(offset)));
    } else {
      uint8_t tmp = (reg == 1) ? 2 : 1;
      emitMovImm64(tmp, offset);
      emit(encodeAddReg(tmp, 27, tmp));
      emit(encodeLdrRegBase(reg, tmp, 0));
    }
  }

  void emitAddressOfLocal(uint32_t index) {
    uint64_t offset = localOffset(index);
    if (offset <= 4095) {
      emit(encodeAddRegImm(0, 27, static_cast<uint16_t>(offset)));
    } else {
      emitMovImm64(1, offset);
      emit(encodeAddReg(0, 27, 1));
    }
    emitPushReg(0);
  }

  void emitStoreLocal(uint32_t index) {
    if (simdWideSlots_) {
      flushValueStackCache();
      emit(0x3CC10780u); // LDR q0, [x28], #16
      emitMovImm64(1, localOffset(index));
      emit(encodeAddReg(1, 27, 1));
      emit(0x3D800020u); // STR q0, [x1]
      return;
    }
    emitPopReg(0);
    emitStoreLocalFromReg(index, 0);
  }

  // A frame slot past the reach of `str` is addressed through `tmp` (x1, or x2 when storing
  // x1, unless given): the prologue of a function taking register arguments passes x17.
  void emitStoreLocalFromReg(uint32_t index, uint8_t reg, uint8_t tmp = 0xFF) {
    uint64_t offset = localOffset(index);
    if (offset <= MaxLdrStrOffsetBytes) {
      emit(encodeStrRegBase(reg, 27, static_cast<uint16_t>(offset)));
    } else {
      if (tmp == 0xFF) {
        tmp = (reg == 1) ? 2 : 1;
      }
      emitMovImm64(tmp, offset);
      emit(encodeAddReg(tmp, 27, tmp));
      emit(encodeStrRegBase(reg, tmp, 0));
    }
  }

  void emitLoadIndirect() {
    emitPopReg(0);
    emit(encodeLdrRegBase(1, 0, 0));
    emitPushReg(1);
  }

  void emitStoreIndirect() {
    emitPopReg(0);
    emitPopReg(1);
    emit(encodeStrRegBase(0, 1, 0));
    emitPushReg(0);
  }

  void emitHeapAlloc();
  void emitHeapFree();
  void emitHeapRealloc();
  // Byte memory: a zeroed region of the popped byte count (0 for a count of 0), a byte load that
  // zero-extends, a byte store that leaves the stored byte, and the u8 wrap.
  void emitHeapAllocBytes();
  // The heap routines every heap instruction calls (NativeEmitterInternalsArm64Heap.h), emitted once after the
  // functions when any heap instruction was; the ADRP/ADD pairs that address the allocator state need the data
  // segment's address (heapStateFixups).
  void emitHeapRuntime();
  void emitHeapRuntimeFromBlob();
  void embedRuntimeBlob(const native_runtime::Variant &variant,
                        std::array<size_t, native_runtime::EntryCount> &entries);
  bool usesHeapRuntime() const {
    return !heapAllocCalls_.empty() || !heapFreeCalls_.empty() || !heapReallocCalls_.empty() ||
           !arenaCalls_.empty() || !textCalls_.empty();
  }
  // Tasks on pthreads (NativeEmitterInternalsArm64Tasks.h): a threaded module (one with TaskSpawn) locks its heap
  // routines and emits the spawn and wait routines.
  void setThreaded(bool threaded) {
    threaded_ = threaded;
  }
  bool threaded() const {
    return threaded_;
  }
  bool emitTaskSpawn(uint32_t parameterCount, size_t targetFunction, std::string &error);
  // Calls through function addresses (NativeEmitterInternalsArm64Indirect.h): one call site, and the dispatch routine
  // with its table once the functions are emitted.
  bool emitIndirectCall(uint64_t parameterCount, bool returnsValue, std::string &error);
  bool hasIndirectCalls() const {
    return !indirectCallSites_.empty();
  }
  void emitIndirectCallRuntime(const std::vector<size_t> &functionOffsets,
                               const std::vector<uint32_t> &parameterCounts,
                               const std::vector<bool> &emitted);
  // C callbacks (NativeEmitterInternalsArm64Callbacks.h): the code that turns a function address in `reg` into the
  // trampoline C calls, and the trampolines and tables once the functions are emitted.
  void emitCallbackPointer(uint8_t reg, const std::string &signature);
  bool hasCallbacks() const {
    return !callbackSignatures_.empty();
  }
  void emitCallbackRuntime(const std::vector<size_t> &functionOffsets,
                           const std::vector<uint32_t> &parameterCounts,
                           const std::vector<bool> &emitted);
  void emitTaskWait();
  // Per-thread allocator states (NativeEmitterInternalsArm64RuntimeBlob.h).
  void emitThreadHeapInit();
  void emitThreadHeapRuntime();
  void emitSaveVolatileRegisters();
  void emitRestoreVolatileRegisters();
  // One atomic, lock, condition or task opcode; `imm` is the opcode's immediate and `spawnedParameters` the parameter
  // count of the function a TaskSpawn starts.
  bool
  emitConcurrencyOpcode(IrOpcode op, uint64_t imm, uint32_t spawnedParameters, std::string &error);
  void emitAtomic(IrOpcode op, uint64_t width);
  // Locks and conditions (NativeEmitterInternalsArm64Sync.h): a synchronized module (one with a lock or condition
  // opcode) initializes the program's wait state in its entry function and emits the routines.
  void setSynchronized(bool synchronized) {
    sync_ = synchronized;
  }
  bool synchronized() const {
    return sync_;
  }
  void emitSyncInit();
  void emitMutexLock();
  void emitMutexUnlock();
  void emitConditionWait();
  void emitConditionNotify();
  void emitSyncRuntime();
  // The bytes of runtime state in the data segment: the allocator state, then the heap lock of a threaded or
  // synchronized module, then the wait state of a synchronized one.
  uint64_t runtimeStateBytes() const {
    if (!usesHeapRuntime() && !sync_) {
      return 0;
    }
    if (textStats_ || arenas_ || foreignRegions_) {
      // The counters (arm64_text::StatBytes), and the word of the foreign region table.
      return HeapStateBytes + 192 + 96 + (foreignRegions_ ? 8 : 0);
    }
    return HeapStateBytes + ((threaded_ || sync_) ? 48 : 0) + (sync_ ? PRT_SYNC_BYTES : 0);
  }
  // A module that asks for the string heap's statistics or limit: text blocks count themselves in the data segment
  // (set before any code is emitted).
  void setTextStats(bool textStats) {
    textStats_ = textStats;
  }
  // A module that opens string arenas (set before any code is emitted): its text blocks come from the innermost
  // arena's region while one is open (NativeEmitterInternalsArm64Arena.h). A threaded module's arenas only count.
  void setArenas(bool arenas) {
    arenas_ = arenas;
  }
  // A threaded module that has a `SharedString`: its arenas only count (NativeEmitterInternalsArm64Arena.h).
  void setSharedText(bool sharedText) {
    sharedText_ = sharedText;
  }
  bool arenaCountOnly() const {
    return threaded_ && sharedText_;
  }
  void emitInnermostArena();
  void emitArenaBegin();
  void emitArenaEnd();
  void emitArenaRuntime();
  void emitTaskRuntime(std::vector<std::pair<size_t, size_t>> &callFixups,
                       std::vector<std::pair<size_t, std::string>> &slotLoads);
  const std::vector<size_t> &heapStateFixups() const {
    return heapStateFixups_;
  }
  const std::vector<RuntimeReloc> &runtimeRelocs() const {
    return runtimeRelocs_;
  }
  const std::vector<std::pair<size_t, std::string>> &runtimeSlotLoads() const {
    return runtimeSlotLoads_;
  }
  // An imported C function (CallHost): see NativeEmitterInternalsArm64Host.h.
  struct HostCallSite {
    const std::vector<IrHostValueKind> *parameters = nullptr;
    IrHostValueKind returnKind = IrHostValueKind::Void;
    uint64_t stringTableDelta = 0; // the string table's offset from the string data
    std::vector<size_t> *stringTableFixups = nullptr;
    size_t *slotFixup = nullptr; // out: the word index of the slot load's ADRP
  };
  bool emitHostCall(const HostCallSite &site, std::string &error);
  // A C function of an `[extern(abi="c")]` declaration (CallForeign): see NativeEmitterInternalsArm64Foreign.h.
  struct ForeignCallSite {
    const IrForeignImport *import = nullptr;
    const IrModule *module = nullptr;
    size_t *slotFixup = nullptr; // out: the word index of the slot load's ADRP
  };
  bool emitForeignCall(const ForeignCallSite &site, std::string &error);
  void emitStoreBytes(uint8_t reg, uint8_t base, uint32_t offset, uint32_t bytes);
  bool emitLoadWidth(IrForeignValueKind kind, std::string &error);
  bool emitStoreWidth(IrForeignValueKind kind, std::string &error);
  size_t emitHostSlotLoad(uint8_t reg);
  void emitHostTextResult();
  void emitTextCopyOfReg13();
  // `__pstext_file_size`, `_file_read` and `_file_write` (NativeFileHost) as calls of the C library through
  // `bindSymbol(name, slotLoadWordIndex)`, which the caller records as an imported symbol with its slot fixup.
  void emitTextFileHost(NativeFileHost kind,
                        const std::function<void(const char *, size_t)> &bindSymbol);
  void emitTextArgument(uint32_t argcLocalIndex, uint32_t argvLocalIndex);
  // The string heap functions (`__pstext_*`, primec/ir/IrNativeTextHost.h): a text block is a byte
  // region sized by the VM's size classes, with its capacity in the block header.
  void emitTextAlloc(bool faultOnLimit = false);
  void emitTextFree();
  void emitTextCounters(bool setLimit);
  // The allocation and counter functions of the string heap: alloc, try-alloc, statistic and limit.
  void emitTextHeapHost(NativeTextHost kind);
  void emitFaultMessage(std::string_view message);
  void emitTextCapacity();
  void emitTextUsable();
  void emitTextLength();
  void emitTextBlockSize();
  // The bulk byte operations (`__pstext_move`, `_fill`, `_compare`, `_find`) as byte loops over raw addresses.
  void emitTextMove();
  void emitTextFill();
  void emitTextCompare();
  void emitTextFind();
  void emitLoadU8();
  void emitStoreU8();
  // A module with foreign byte regions: the byte accesses and bulk text operations resolve an address with
  // bit 63 set through the runtime blob (rt_foreign_resolve). `reg` holds the address and is replaced by the machine
  // address of the `count` bytes in `countReg` (a store when `write`); both must be x12-x15, which the blob keeps.
  void emitForeignResolveReg(uint8_t reg, uint8_t countReg, bool write);
  void emitForeignTestRegion();
  void emitForeignTestRelease();
  void emitForeignView();
  void emitForeignRelease();
  void setForeignRegions(bool foreignRegions) {
    foreignRegions_ = foreignRegions;
  }
  // The register form does not resolve foreign region addresses: the templates do.
  bool refusesRegisterForm(IrOpcode op) const {
    return foreignRegions_ &&
           (op == IrOpcode::LoadU8 || op == IrOpcode::StoreU8 || op == IrOpcode::CallHost);
  }
  void emitZextU8() {
    emitPopReg(0);
    emit(0x53001C00u); // UXTB w0, w0
    emitPushReg(0);
  }

  void emitDup();
  void emitPop();
  void emitAdd();
  void emitSub();
  void emitMul();
  void emitDiv();
  void emitDivU();
  void emitDivisorCheck(uint8_t reg);
  void emitNeg();
  void emitSextI32();            // low 32 bits of the top operand, sign-extended (SXTW)
  void emitBitwise(IrOpcode op); // AndI32 .. ShrU64: the two top operands combined
  void emitAddF32();
  void emitSubF32();
  void emitMulF32();
  void emitDivF32();
  void emitNegF32();
  void emitAddF64();
  void emitSubF64();
  void emitMulF64();
  void emitDivF64();
  void emitNegF64();
  void emitFma(bool isF64); // FMADD: a * b + c rounded once; pops c, b, a
  void emitCmpEq();
  void emitCmpNe();
  void emitCmpLt();
  void emitCmpLe();
  void emitCmpGt();
  void emitCmpGe();
  void emitCmpLtU();
  void emitCmpLeU();
  void emitCmpGtU();
  void emitCmpGeU();
  void emitCmpEqF32();
  void emitCmpNeF32();
  void emitCmpLtF32();
  void emitCmpLeF32();
  void emitCmpGtF32();
  void emitCmpGeF32();
  void emitCmpEqF64();
  void emitCmpNeF64();
  void emitCmpLtF64();
  void emitCmpLeF64();
  void emitCmpGtF64();
  void emitCmpGeF64();
  void emitConvertI32ToF32();
  void emitConvertI32ToF64();
  void emitConvertI64ToF32();
  void emitConvertI64ToF64();
  void emitConvertU64ToF32();
  void emitConvertU64ToF64();
  void emitConvertF32ToI32();
  void emitConvertF32ToI64();
  void emitConvertF32ToU64();
  void emitConvertF64ToI32();
  void emitConvertF64ToI64();
  void emitConvertF64ToU64();
  void emitConvertF32ToF64();
  void emitConvertF64ToF32();
  size_t emitJumpPlaceholder();
  size_t emitCallPlaceholder();
  size_t emitJumpIfZeroPlaceholder();
  void patchJump(size_t index, int32_t offsetWords);
  void patchCall(size_t index, int32_t offsetWords);
  void patchJumpIfZero(size_t index, int32_t offsetWords);
  void emitPushReg0();

  // Every label, branch site and instruction offset is read here; like any read of the buffer
  // size it ends the window in which a push may be fused with the pop that follows it
  // (Arm64CodeWords, emitReloadReg).
  size_t currentWordIndex() const {
    return code_.size();
  }

  void emitReturn();
  void emitReturnVoid();
  void emitReturnWithLink(uint32_t linkLocalIndex);
  void emitReturnVoidWithLink(uint32_t linkLocalIndex);
  void emitReturnWithFrameAndLink(uint32_t frameLocalIndex, uint32_t linkLocalIndex);
  void emitReturnVoidWithFrameAndLink(uint32_t frameLocalIndex, uint32_t linkLocalIndex);
  // `Trap`: ends the program with `code` from any frame (the exit syscall; output is already written).
  void emitTrap(int32_t code);

  void emitPrintSigned(uint32_t scratchOffset, uint32_t scratchBytes, bool newline, uint64_t fd);
  void emitPrintSignedRegFromValue(uint32_t scratchOffset,
                                   uint32_t scratchBytes,
                                   bool newline,
                                   uint8_t fdReg);
  void emitPrintUnsigned(uint32_t scratchOffset, uint32_t scratchBytes, bool newline, uint64_t fd);
  void emitPrintUnsignedRegFromValue(uint32_t scratchOffset,
                                     uint32_t scratchBytes,
                                     bool newline,
                                     uint8_t fdReg);
  size_t emitPrintStringPlaceholder(uint64_t lengthBytes,
                                    uint32_t scratchOffset,
                                    bool newline,
                                    uint64_t fd);
  size_t emitPrintStringDynamicPlaceholder(uint64_t offsetTableDelta,
                                           uint64_t offsetTableSize,
                                           uint32_t scratchOffset,
                                           bool newline,
                                           uint64_t fd);
  size_t emitPrintStringPlaceholderReg(uint64_t lengthBytes,
                                       uint32_t scratchOffset,
                                       bool newline,
                                       uint8_t fdReg);
  size_t emitFileOpenPlaceholder(uint64_t flags, uint64_t mode);
  size_t emitFileOpenDynamicPlaceholder(uint64_t offsetTableDelta, uint64_t flags, uint64_t mode);
  // `__pstext_literal`: pops a string index and pushes the address of its bytes in the string table.
  size_t emitTextLiteral(uint64_t offsetTableDelta);
  void emitOpenResultFromSyscall();
  void emitFileWriteI32(uint32_t scratchOffset, uint32_t scratchBytes);
  void emitFileWriteI64(uint32_t scratchOffset, uint32_t scratchBytes);
  void emitFileWriteU64(uint32_t scratchOffset, uint32_t scratchBytes);
  size_t emitFileWriteStringPlaceholder(uint64_t lengthBytes, uint32_t scratchOffset);
  size_t emitFileWriteStringDynamicPlaceholder(uint64_t offsetTableDelta, uint64_t offsetTableSize);
  void emitFileWriteByte(uint32_t scratchOffset);
  void emitFileReadByte(uint32_t localIndex, uint32_t scratchOffset);
  void emitFileWriteNewline(uint32_t scratchOffset);
  void emitFileClose();
  void emitFileFlush();
  size_t emitLoadStringBytePlaceholder();
  size_t emitLoadStringLengthPlaceholder(uint64_t offsetTableSize);
  void emitPrintArgv(uint32_t argcLocalIndex,
                     uint32_t argvLocalIndex,
                     uint32_t scratchOffset,
                     bool newline,
                     uint64_t fd);

  void patchAdr(size_t index, uint8_t rd, int32_t deltaBytes) {
    uint64_t instrAddr = codeBaseOffset_ + static_cast<uint64_t>(index) * 4;
    uint64_t targetAddr = instrAddr + static_cast<int64_t>(deltaBytes);
    uint64_t instrPage = instrAddr & ~0xFFFull;
    uint64_t targetPage = targetAddr & ~0xFFFull;
    int64_t pageDelta = static_cast<int64_t>(targetPage) - static_cast<int64_t>(instrPage);
    int32_t pageImm = static_cast<int32_t>(pageDelta >> 12);
    patchWord(index, encodeAdrp(rd, pageImm));
    uint16_t lo12 = static_cast<uint16_t>(targetAddr & 0xFFFu);
    patchWord(index + 1, encodeAddRegImm(rd, rd, lo12));
  }

  void setCodeBaseOffset(uint32_t offsetBytes) {
    codeBaseOffset_ = offsetBytes;
  }

  std::vector<uint8_t> finalize() const {
    std::vector<uint8_t> bytes;
    bytes.reserve(code_.size() * 4);
    for (uint32_t word : code_) {
      bytes.push_back(static_cast<uint8_t>(word & 0xFF));
      bytes.push_back(static_cast<uint8_t>((word >> 8) & 0xFF));
      bytes.push_back(static_cast<uint8_t>((word >> 16) & 0xFF));
      bytes.push_back(static_cast<uint8_t>((word >> 24) & 0xFF));
    }
    return bytes;
  }

  const Arm64InstrumentationCounters &instrumentationCounters() const {
    return counters_;
  }

  // Register-allocated function bodies (NativeEmitterRegAlloc.h,
  // NativeEmitterInternalsArm64RegAlloc.h).
  void setRegisterAllocationEnabled(bool enabled) {
    registerAllocationEnabled_ = enabled;
  }
  bool registerAllocationEnabled() const {
    return registerAllocationEnabled_;
  }
  void setRegisterAllocationFarBranches(bool enabled) {
    registerAllocationFarBranches_ = enabled;
  }
  bool registerAllocationFarBranches() const {
    return registerAllocationFarBranches_;
  }
  struct RegAllocHooks {
    // Emits instruction `index` with its ordinary template on the memory value stack.
    std::function<bool(size_t index)> emitTemplate;
    std::function<void(size_t fixupIndex, uint32_t stringIndex)> recordStringFixup;
    // Conditional branches take two words (b.cond over a b) and reach the whole image instead of
    // +-1 MB. The emitter sets `branchOutOfRange` and fails when a one-word branch cannot reach
    // its target; the caller rolls the function back (checkpoint) and emits it again this way.
    bool farBranches = false;
    bool *branchOutOfRange = nullptr;
    // The first Arm64RegAllocArgumentRegisters arguments arrive in x0-x7 instead of on the
    // value stack (every caller is register-allocated).
    bool argumentsInRegisters = false;
    std::function<bool(uint64_t target)> calleeTakesRegisterArguments;
    std::function<bool(size_t fixupIndex, uint64_t target)> recordCallFixup;
  };
  // Emits `fn`'s body from `plan` (after beginFunction and the prologue's local stores). Spill
  // slot k and the save slot of register r are the frame slots of pseudo-locals
  // spillBaseLocal + k and spillBaseLocal + plan.spillSlotCount + r.
  bool emitRegisterAllocatedFunction(const IrFunction &fn,
                                     const RegAllocFunctionPlan &plan,
                                     uint32_t spillBaseLocal,
                                     uint32_t frameLocalIndex,
                                     uint32_t linkLocalIndex,
                                     std::vector<size_t> &instOffsets,
                                     const RegAllocHooks &hooks,
                                     std::string &error);
  // The emitter state a register-allocated function can change, to emit it again.
  struct Checkpoint {
    size_t codeSize = 0;
    size_t heapAllocCalls = 0;
    size_t heapFreeCalls = 0;
    size_t heapReallocCalls = 0;
    size_t heapStateFixups = 0;
    size_t arenaCalls = 0;
    size_t textCalls = 0;
    size_t taskSpawnCalls = 0;
    size_t taskWaitCalls = 0;
    size_t threadHeapInitCalls = 0;
    size_t syncCalls[4] = {0, 0, 0, 0};
    size_t syncInitCalls = 0;
    Arm64InstrumentationCounters counters;
  };
  Checkpoint checkpoint() const {
    return {code_.size(),
            heapAllocCalls_.size(),
            heapFreeCalls_.size(),
            heapReallocCalls_.size(),
            heapStateFixups_.size(),
            arenaCalls_.size(),
            textCalls_.size(),
            taskSpawnCalls_.size(),
            taskWaitCalls_.size(),
            threadHeapInitCalls_.size(),
            {mutexLockCalls_.size(),
             mutexUnlockCalls_.size(),
             conditionWaitCalls_.size(),
             conditionNotifyCalls_.size()},
            syncInitCalls_.size(),
            counters_};
  }
  void rollBack(const Checkpoint &point) {
    code_.resize(point.codeSize);
    heapAllocCalls_.resize(point.heapAllocCalls);
    heapFreeCalls_.resize(point.heapFreeCalls);
    heapReallocCalls_.resize(point.heapReallocCalls);
    heapStateFixups_.resize(point.heapStateFixups);
    arenaCalls_.resize(point.arenaCalls);
    textCalls_.resize(point.textCalls);
    taskSpawnCalls_.resize(point.taskSpawnCalls);
    taskWaitCalls_.resize(point.taskWaitCalls);
    threadHeapInitCalls_.resize(point.threadHeapInitCalls);
    mutexLockCalls_.resize(point.syncCalls[0]);
    mutexUnlockCalls_.resize(point.syncCalls[1]);
    conditionWaitCalls_.resize(point.syncCalls[2]);
    conditionNotifyCalls_.resize(point.syncCalls[3]);
    syncInitCalls_.resize(point.syncInitCalls);
    counters_ = point.counters;
  }

private:
  enum class CondCode : uint8_t {
    Eq = 0x0,
    Ne = 0x1,
    Hs = 0x2,
    Lo = 0x3,
    Mi = 0x4, // negative: a float "less than" that is false when unordered
    Pl = 0x5,
    Hi = 0x8,
    Ls = 0x9,
    Ge = 0xA,
    Lt = 0xB,
    Gt = 0xC,
    Le = 0xD,
  };

  static CondCode invertCond(CondCode cond) {
    switch (cond) {
    case CondCode::Eq:
      return CondCode::Ne;
    case CondCode::Ne:
      return CondCode::Eq;
    case CondCode::Hs:
      return CondCode::Lo;
    case CondCode::Lo:
      return CondCode::Hs;
    case CondCode::Mi:
      return CondCode::Pl;
    case CondCode::Pl:
      return CondCode::Mi;
    case CondCode::Hi:
      return CondCode::Ls;
    case CondCode::Ls:
      return CondCode::Hi;
    case CondCode::Ge:
      return CondCode::Lt;
    case CondCode::Lt:
      return CondCode::Ge;
    case CondCode::Gt:
      return CondCode::Le;
    case CondCode::Le:
      return CondCode::Gt;
    }
    return CondCode::Ne;
  }

  void emit(uint32_t word);
  void patchWord(size_t index, uint32_t word);

  void emitBinaryOp(uint32_t opWord);
  void emitFloatBinaryOp(IrOpcode op);
  void emitFloatUnaryOp(bool isF64);
  // The condition code of a comparison opcode, from arm64_pure::compareKind.
  static CondCode conditionOf(IrOpcode op);
  void emitCompareAndPushFloat(IrOpcode op);
  void emitConvertIntToFloat(IrOpcode op);
  void emitConvertFloatToInt(IrOpcode op);
  void emitConvertFloatToFloat(IrOpcode op);
  void emitCompareRegZero(uint8_t reg);
  void emitCompareReg(uint8_t left, uint8_t right);
  // A template's own conditional branch: one `b.cond` word, patched to a target inside the same
  // template (always within its +-1 MB reach).
  size_t emitCondBranchPlaceholder(CondCode cond);
  void patchCondBranch(size_t index, int32_t offsetWords, CondCode cond);
  // A conditional branch to an IR target, which may lie past that reach: `b.cond` and a `b`,
  // patched to `b.cond target; b next` or, when far, `b.!cond next; b target`.
  size_t emitFarCondBranchPlaceholder(CondCode cond);
  void patchFarCondBranch(size_t index, int32_t offsetWords, CondCode cond);
  size_t emitCbzPlaceholder(uint8_t reg);
  void patchCbz(size_t index, uint8_t reg, int32_t offsetWords);
  void emitCompareAndPush(CondCode cond);

  void emitPushReg(uint8_t reg);
  void emitPopReg(uint8_t reg);
  void emitMovImm64(uint8_t rd, uint64_t value);
  void emitPushImm64(uint64_t value);
  void emitCompareFlagsAndPush(CondCode cond);
  void emitAdjustSp(uint64_t amount, bool add);
  static bool addSubImmediate(uint64_t value, uint16_t &imm12, bool &shifted);
  static bool encodeLogicalImmediate64(uint64_t value, uint32_t &field);
  size_t emitAdrPlaceholder(uint8_t rd);
  void emitMovReg(uint8_t rd, uint8_t rn);
  void emitAddRegImm(uint8_t rd, uint8_t rn, uint16_t imm);
  void emitSubRegImm(uint8_t rd, uint8_t rn, uint16_t imm);
  void emitAddReg(uint8_t rd, uint8_t rn, uint8_t rm);
  void emitAddsReg(uint8_t rd, uint8_t rn, uint8_t rm);
  void emitSubReg(uint8_t rd, uint8_t rn, uint8_t rm);
  void emitMulReg(uint8_t rd, uint8_t rn, uint8_t rm);
  void emitUdivReg(uint8_t rd, uint8_t rn, uint8_t rm);
  void emitHeapStateAddress(uint8_t reg = 9);

  void emitStrbRegBase(uint8_t rt, uint8_t rn, uint16_t offsetBytes);
  void emitWriteSyscall(uint64_t fd, uint8_t bufferReg, uint8_t lengthReg);
  void emitWriteSyscallReg(uint8_t fdReg, uint8_t bufferReg, uint8_t lengthReg);
  void emitReadSyscallReg(uint8_t fdReg, uint8_t bufferReg, uint8_t lengthReg);
  void emitWriteNewline(uint64_t fd, uint32_t scratchOffset);
  void emitWriteNewlineReg(uint8_t fdReg, uint32_t scratchOffset);
  void emitLoadFrameOffset(uint8_t rd, uint32_t offsetBytes);
  void emitAddOffset(uint8_t rd, uint8_t rn, uint32_t offsetBytes);
  void emitPrintUnsignedInternal(uint32_t scratchOffset,
                                 uint32_t scratchBytes,
                                 bool includeSign,
                                 uint8_t signReg,
                                 bool newline,
                                 uint64_t fd);
  void emitPrintUnsignedInternalReg(uint32_t scratchOffset,
                                    uint32_t scratchBytes,
                                    bool includeSign,
                                    uint8_t signReg,
                                    bool newline,
                                    uint8_t fdReg);

  // FMADD d0, d0, d1, d2 and s0, s0, s1, s2: d0 = d0 * d1 + d2 with one rounding.
  static constexpr uint32_t kFmaddD0D0D1D2 = 0x1f410800;
  static constexpr uint32_t kFmaddS0S0S1S2 = 0x1f010800;

  static uint32_t encodeAddSpImm(uint16_t imm);
  static uint32_t encodeSubSpImm(uint16_t imm);
  static uint32_t encodeAddSpImmShifted(uint16_t imm);
  static uint32_t encodeSubSpImmShifted(uint16_t imm);
  static constexpr uint32_t AddImmBase = 0x91000000;
  static constexpr uint32_t AddsImmBase = 0xB1000000;
  static constexpr uint32_t SubImmBase = 0xD1000000;
  static constexpr uint32_t SubsImmBase = 0xF1000000;
  static uint32_t
  encodeAddSubImm(uint32_t base, uint8_t rd, uint8_t rn, uint16_t imm, bool shifted);
  static uint32_t encodeAddRegImm(uint8_t rd, uint8_t rn, uint16_t imm);
  static uint32_t encodeSubRegImm(uint8_t rd, uint8_t rn, uint16_t imm);
  static uint32_t encodeStrRegBase(uint8_t rt, uint8_t rn, uint16_t offsetBytes);
  static uint32_t encodeLdrRegBase(uint8_t rt, uint8_t rn, uint16_t offsetBytes);
  static uint32_t encodeAddReg(uint8_t rd, uint8_t rn, uint8_t rm);
  static uint32_t encodeAddsReg(uint8_t rd, uint8_t rn, uint8_t rm);
  static uint32_t encodeSubReg(uint8_t rd, uint8_t rn, uint8_t rm);
  static uint32_t encodeSubsReg(uint8_t rd, uint8_t rn, uint8_t rm);
  static uint32_t encodeMulReg(uint8_t rd, uint8_t rn, uint8_t rm);
  static uint32_t encodeSdivReg(uint8_t rd, uint8_t rn, uint8_t rm);
  static uint32_t encodeUdivReg(uint8_t rd, uint8_t rn, uint8_t rm);
  static uint32_t encodeMovz(uint8_t rd, uint16_t imm, uint8_t shift);
  static uint32_t encodeMovk(uint8_t rd, uint16_t imm, uint8_t shift);
  static uint32_t encodeMovn(uint8_t rd, uint16_t imm, uint8_t shift);
  static uint32_t encodeMovnW(uint8_t rd, uint16_t imm, uint8_t shift);
  static uint32_t encodeOrrImm64(uint8_t rd, uint8_t rn, uint32_t logicalField);
  static uint32_t encodeFmovDX(uint8_t d, uint8_t x);
  static uint32_t encodeFmovXD(uint8_t x, uint8_t d);
  static uint32_t encodeFmovSW(uint8_t s, uint8_t w);
  static uint32_t encodeFmovWS(uint8_t w, uint8_t s);
  static uint32_t encodeAdr(uint8_t rd, int32_t imm21);
  static uint32_t encodeAdrp(uint8_t rd, int32_t imm21);
  static uint32_t encodeB(int32_t imm26);
  static uint32_t encodeBl(int32_t imm26);
  static uint32_t encodeBCond(int32_t imm19, uint8_t cond);
  static uint32_t encodeCbz(uint8_t rt, int32_t imm19);
  static uint32_t encodeStrbRegBase(uint8_t rt, uint8_t rn, uint16_t offsetBytes);
  static uint32_t encodeLdrbRegBase(uint8_t rt, uint8_t rn, uint16_t offsetBytes);
  static uint32_t encodeSvc();
  static uint32_t encodeRet();
  static uint64_t localOffset(uint32_t index);
  void emitSpillReg(uint8_t reg);
  void emitReloadReg(uint8_t reg);
  void flushValueStackCache();

  Arm64CodeWords code_;
  uint64_t frameSize_ = 0;
  uint64_t codeBaseOffset_ = 0;
  Arm64InstrumentationCounters counters_;
  static constexpr uint8_t valueStackCacheReg_ = 26;
  // Pushes a pop may still turn into a move (emitReloadReg): while code_'s fusion window is open,
  // the words since the run began are only these pushes (`str reg, [x28, #-16]!`, by word index)
  // and the moves earlier pops became. Any other word or any read of a word index closes it.
  struct PendingSpill {
    size_t word = 0;
    uint8_t reg = 0;
  };
  std::vector<PendingSpill> pendingSpills_;
  std::vector<uint8_t> pendingMoveTargets_;
  bool hasValueStackCache_ = false;
  bool valueStackCacheEnabled_ = true;
  // The BL sites of the heap instructions, patched to the routines by emitHeapRuntime, and the state fixups.
  std::vector<size_t> heapAllocCalls_;
  std::vector<size_t> heapFreeCalls_;
  std::vector<size_t> heapReallocCalls_;
  std::vector<size_t> heapStateFixups_;
  // The BL sites of the text allocation routines of the runtime blob (the block size with its guards, and the
  // statistics of a block made), patched with the heap sites by emitHeapRuntime.
  enum class TextRoutine {
    Size,
    Count,
    Block,
    Free,
    Stat,
    Limit,
    ForeignResolve,
    ForeignTestRegion,
    ForeignTestRelease,
    ForeignView,
    ForeignRelease
  };
  std::vector<std::pair<size_t, TextRoutine>> textCalls_;
  // The runtime blob a module without threads embeds (NativeEmitterInternalsArm64RuntimeBlob.h): the words it
  // patches once the data segment's address is known, and the slot loads of the stubs for the library functions
  // it imports.
  std::vector<RuntimeReloc> runtimeRelocs_;
  std::vector<std::pair<size_t, std::string>> runtimeSlotLoads_;
  // The BL sites of TaskSpawn (with the spawned function and its parameter count) and TaskWait.
  struct TaskSpawnCall {
    size_t site = 0;
    size_t function = 0;
    uint32_t parameterCount = 0;
  };
  std::vector<TaskSpawnCall> taskSpawnCalls_;
  std::vector<size_t> taskWaitCalls_;
  // The BL sites of CallIndirect, patched to the dispatch routine by emitIndirectCallRuntime.
  std::vector<size_t> indirectCallSites_;
  // The distinct signatures of the callbacks, and the ADR of each table load, patched by emitCallbackRuntime.
  std::vector<std::string> callbackSignatures_;
  std::vector<std::pair<size_t, size_t>> callbackTableSites_;
  bool threaded_ = false;
  bool simdWideSlots_ = false;
  bool sharedText_ = false;
  bool textStats_ = false;
  bool foreignRegions_ = false;
  bool arenas_ = false;
  // The BL sites of the arena routines (begin, end, a text block's allocation and the lookup of the innermost arena of
  // a threaded module), patched by emitArenaRuntime to the entry points of the embedded arena blob.
  enum class ArenaRoutine { Begin, End, Alloc, Current };
  std::vector<std::pair<size_t, ArenaRoutine>> arenaCalls_;
  // Per-thread allocator states: the BL sites of the entry's init, and the word index of each entry point of the
  // embedded runtime blobs.
  std::vector<size_t> threadHeapInitCalls_;
  std::array<size_t, native_runtime::EntryCount> blobEntries_{};
  std::array<size_t, native_runtime::EntryCount> arenaEntries_{};
  size_t blobEntry(native_runtime::Entry which) const {
    return blobEntries_[static_cast<size_t>(which)];
  }
  // Locks and conditions: the BL sites of the four opcodes and the entries of the routines the task routines share.
  std::vector<size_t> mutexLockCalls_;
  std::vector<size_t> mutexUnlockCalls_;
  std::vector<size_t> conditionWaitCalls_;
  std::vector<size_t> conditionNotifyCalls_;
  std::vector<size_t> syncInitCalls_;
  bool sync_ = false;
  std::array<size_t, native_runtime::EntryCount> syncEntries_{};
  size_t syncEntry(native_runtime::SyncEntry which) const {
    return syncEntries_[static_cast<size_t>(which)];
  }
  bool registerAllocationEnabled_ = false;
  bool registerAllocationFarBranches_ = false;
};

#include "NativeEmitterInternalsArm64Encodings.h"
#include "NativeEmitterInternalsArm64Arithmetic.h"
#include "NativeEmitterInternalsArm64Core.h"
#include "NativeEmitterInternalsArm64Io.h"
#include "NativeEmitterInternalsArm64Host.h"
#include "NativeEmitterInternalsArm64Foreign.h"
#include "NativeEmitterInternalsArm64FileHost.h"
#include "NativeEmitterInternalsArm64RuntimeBlob.h"
#include "NativeEmitterInternalsArm64Heap.h"
#include "NativeEmitterInternalsArm64Arena.h"
#include "NativeEmitterInternalsArm64Tasks.h"
#include "NativeEmitterInternalsArm64Indirect.h"
#include "NativeEmitterInternalsArm64Callbacks.h"
#include "NativeEmitterInternalsArm64Sync.h"
#include "NativeEmitterInternalsArm64FloatRegisters.h"
#include "NativeEmitterInternalsArm64RegAlloc.h"

bool computeMaxStackDepth(const IrFunction &fn,
                          const IrModule &module,
                          int64_t &maxDepth,
                          std::string &error);

bool writeBinaryFile(const std::string &path, const std::vector<uint8_t> &data, std::string &error);

// Writable data of a Mach-O image (the `__DATA` segment): one 8-byte pointer slot per imported function,
// which dyld binds from libSystem at load, followed by `stateBytes` of zeroed runtime state. Slot `i`
// is at the segment's address + 8 * i and the state at + 8 * imports.size().
//
// `dylibs` are further libraries the image loads (LC_LOAD_DYLIB paths, such as
// "@executable_path/libps_ui_appkit.dylib"). With any, the imports bind by flat lookup, so each symbol is
// taken from whichever loaded library has it (libSystem first).
struct MachOSymbol {
  std::string name;
  uint64_t codeOffset = 0; // byte offset from start of __TEXT,__text
  bool external = false;
};

struct MachODebugLineEntry {
  uint64_t codeOffset = 0; // byte offset from start of __TEXT,__text
  std::string file;
  uint32_t line = 0;
};

struct MachOData {
  std::vector<std::string> imports; // C symbol names, without the leading underscore
  uint64_t stateBytes = 0;
  std::vector<std::string> dylibs;
  std::vector<MachOSymbol> symbols;
  std::vector<MachODebugLineEntry> debugLines;
  uint64_t codeEndOffset = 0; // byte offset of the end of emitted functions
};

bool buildMachO(const std::vector<uint8_t> &code,
                std::vector<uint8_t> &image,
                std::string &error,
                const MachOData *data = nullptr);

#if defined(__APPLE__)
uint32_t computeMachOCodeOffset(const MachOData *data = nullptr);
// The VM address of the data segment of an image whose code starts at `codeOffset` and is `codeSize`
// bytes long (code first, then the segment on the next page).
uint64_t machODataVmAddr(uint32_t codeOffset, uint64_t codeSize);
#endif

} // namespace primec::native_emitter
