#pragma once

// The arm64 slot heap (HeapAlloc, HeapAllocBytes, HeapRealloc, HeapFree): three routines emitted once after the
// program's functions, which every heap instruction calls with BL.
//
// A block keeps the 16-byte header it always had (a magic word, then the block's total bytes, header included), so
// realloc and the text helpers read the same layout. A block of up to HeapPoolMaxSlots slots, header included, is
// pooled: it is rounded up to a size class (exact up to 8 slots, then four classes per doubling) and carved from
// 256 KiB chunks mapped on demand, which blocks of every class share; a freed pooled block goes on its class's free
// list and the next allocation of that class takes it back, zeroed. A larger block has a mapping of its own, as every
// block had before, and is unmapped when freed. The allocator state (the chunk cursor and end, then one free-list head
// per class) lives in the writable data segment, at HeapStateBytes after the import slots.
//
// Calling convention: the routines read their arguments from x0-x2 and return in x0; they use x0-x17 (never x18,
// x19-x28 or sp), so the template code's state (frame, operand stack and value-stack cache registers) survives, and
// the caller's link register is already saved in its frame. A double free, or a realloc of a freed block, writes a
// message to stderr and exits with code 3, as the VM's heap faults do.
//
// The routines are C in the runtime blob (NativeEmitterInternalsArm64RuntimeBlob.h); a module with threads embeds the
// variant whose allocator states are per thread.

inline void Arm64Emitter::emitHeapAlloc() {
  emitPopReg(1);
  emitMovImm64(2, HeapHeaderMagic);
  heapAllocCalls_.push_back(currentWordIndex());
  emit(encodeBl(0));
  emitPushReg(0);
}

inline void Arm64Emitter::emitHeapAllocBytes() {
  emitPopReg(1);
  // Whole slots: (bytes + IrSlotBytes - 1) >> 4, so a count of 0 stays 0 (no allocation).
  static_assert(IrSlotBytes == 16, "emitHeapAllocBytes shifts by log2(IrSlotBytes)");
  emitAddRegImm(1, 1, static_cast<uint16_t>(IrSlotBytes - 1));
  emit(0xD344FC21u); // LSR x1, x1, #4
  emitMovImm64(2, HeapHeaderMagicBytes);
  heapAllocCalls_.push_back(currentWordIndex());
  emit(encodeBl(0));
  emitPushReg(0);
}

inline void Arm64Emitter::emitHeapFree() {
  emitPopReg(0);
  heapFreeCalls_.push_back(currentWordIndex());
  emit(encodeBl(0));
}

inline void Arm64Emitter::emitHeapRealloc() {
  emitPopReg(1);
  emitPopReg(0);
  heapReallocCalls_.push_back(currentWordIndex());
  emit(encodeBl(0));
  emitPushReg(0);
}

// `reg` (x9 by default) = the address of the data segment's allocator state (patched once the data segment's address
// is known).
inline void Arm64Emitter::emitHeapStateAddress(uint8_t reg) {
  heapStateFixups_.push_back(currentWordIndex());
  emit(encodeAdrp(reg, 0));
  emitAddRegImm(reg, reg, 0);
}

// The heap instructions' BL sites point at the routines of the runtime blob, which the emitter embedded after the
// functions (NativeEmitterInternalsArm64RuntimeBlob.h): the blob of a module with threads when the task routines were
// emitted, else the one a module that has heap instructions needs.
inline void Arm64Emitter::emitHeapRuntime() {
  if (!threaded_) {
    if (heapAllocCalls_.empty() && heapFreeCalls_.empty() && heapReallocCalls_.empty() &&
        textCalls_.empty()) {
      return;
    }
    emitHeapRuntimeFromBlob();
  }
  const auto patchCalls = [&](const std::vector<size_t> &sites, native_runtime::Entry which) {
    for (const size_t site : sites) {
      patchWord(site,
                encodeBl(static_cast<int32_t>(blobEntry(which)) - static_cast<int32_t>(site)));
    }
  };
  patchCalls(heapAllocCalls_, native_runtime::Entry::HeapAlloc);
  patchCalls(heapFreeCalls_, native_runtime::Entry::HeapFree);
  patchCalls(heapReallocCalls_, native_runtime::Entry::HeapRealloc);
  const auto textEntry = [](TextRoutine routine) {
    switch (routine) {
    case TextRoutine::Size:
      return native_runtime::Entry::TextSize;
    case TextRoutine::Count:
      return native_runtime::Entry::TextCount;
    case TextRoutine::Block:
      return native_runtime::Entry::TextBlock;
    case TextRoutine::Free:
      return native_runtime::Entry::TextFree;
    case TextRoutine::Stat:
      return native_runtime::Entry::TextStat;
    case TextRoutine::Limit:
      return native_runtime::Entry::TextLimit;
    case TextRoutine::ForeignResolve:
      return native_runtime::Entry::ForeignResolve;
    case TextRoutine::ForeignTestRegion:
      return native_runtime::Entry::ForeignTestRegion;
    case TextRoutine::ForeignTestRelease:
      return native_runtime::Entry::ForeignTestRelease;
    case TextRoutine::ForeignView:
      return native_runtime::Entry::ForeignView;
    case TextRoutine::ForeignRelease:
      return native_runtime::Entry::ForeignRelease;
    }
    return native_runtime::Entry::TextSize;
  };
  for (const auto &[site, routine] : textCalls_) {
    const size_t entry = blobEntry(textEntry(routine));
    patchWord(site, encodeBl(static_cast<int32_t>(entry) - static_cast<int32_t>(site)));
  }
}
