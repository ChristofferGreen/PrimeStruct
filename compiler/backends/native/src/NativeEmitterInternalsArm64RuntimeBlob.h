#pragma once

// The runtime blob (runtime/PrimeRt.c compiled to arm64 machine code, NativeRuntimeBlobData.h) embedded in the code of
// an executable. The emitter copies the words of the variant the module needs after its functions, binds the
// library functions the blob imports to stubs, and points the BL sites of the heap instructions at the blob's entry
// points. What depends on addresses the emitter learns later (the page of the allocator state, a string of the blob)
// is left as a RuntimeReloc for the image builder.
//
// A call into the blob is the call of the hand-written routine it replaces: the same registers carry the arguments
// and the result, the callee keeps x19-x28, x12-x15 (the text templates hold values there across a heap call; the
// blob is compiled without them) and every float register, and the stack pointer stays 16-byte aligned. A stub for
// an imported function saves x12-x15 and the link register around the library call for the same reason.

static_assert(arm64_text::ChunksOffset == PRT_STAT_CHUNKS_OFFSET, "runtime blob chunk counter");
static_assert(arm64_text::SlotBlocksOffset == PRT_STAT_SLOT_BLOCKS_OFFSET, "runtime blob slot block counter");
static_assert(arm64_text::FreeBytesOffset == PRT_STAT_FREE_BYTES_OFFSET, "runtime blob free byte counter");

// The routines of the module's blob variant, emitted once after the functions (a module without threads; the
// threaded heap is NativeEmitterInternalsArm64Heap.h).
inline void Arm64Emitter::emitHeapRuntimeFromBlob() {
  using namespace native_runtime;
  const Variant &variant = textStats_ ? StatsVariant : PlainVariant;

  // One stub per imported function: save x12-x15 and the link register, call through the dyld-bound slot, restore.
  std::vector<size_t> stubs;
  for (size_t index = 0; index < variant.importCount; ++index) {
    stubs.push_back(currentWordIndex());
    emit(arm64_tasks::stpPreIndexSp(12, 13, 48));
    emit(arm64_tasks::stpOffset(14, 15, 31, 16));
    emit(arm64_tasks::stpOffset(30, 31, 31, 32));
    runtimeSlotLoads_.emplace_back(emitHostSlotLoad(16), variant.imports[index]);
    emit(0xD63F0200u); // BLR x16
    emit(arm64_tasks::ldpOffset(30, 31, 31, 32));
    emit(arm64_tasks::ldpOffset(14, 15, 31, 16));
    emit(arm64_tasks::ldpPostIndexSp(12, 13, 48));
    emit(encodeRet());
  }

  const size_t start = currentWordIndex();
  for (size_t index = 0; index < variant.wordCount; ++index) {
    emit(variant.words[index]);
  }
  for (size_t index = 0; index < variant.relocCount; ++index) {
    const Reloc &reloc = variant.relocs[index];
    const size_t site = start + reloc.word;
    if (reloc.kind == RelocKind::Branch26) {
      patchWord(site,
                encodeBl(static_cast<int32_t>(stubs[static_cast<size_t>(reloc.value)]) -
                         static_cast<int32_t>(site)));
      continue;
    }
    const int64_t value = reloc.target == RelocTarget::Blob
                              ? reloc.value + static_cast<int64_t>(start * 4)
                              : reloc.value;
    runtimeRelocs_.push_back({site, reloc.kind, reloc.target, value});
  }

  const auto entry = [&](Entry which) {
    return start + variant.entries[static_cast<size_t>(which)];
  };
  const auto patchCalls = [&](const std::vector<size_t> &sites, size_t target) {
    for (const size_t site : sites) {
      patchWord(site, encodeBl(static_cast<int32_t>(target) - static_cast<int32_t>(site)));
    }
  };
  patchCalls(heapAllocCalls_, entry(Entry::HeapAlloc));
  patchCalls(heapFreeCalls_, entry(Entry::HeapFree));
  patchCalls(heapReallocCalls_, entry(Entry::HeapRealloc));
}
