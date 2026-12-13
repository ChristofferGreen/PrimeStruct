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

// A module with threads (TaskSpawn) embeds the variant whose allocator states are per thread: every thread has a state
// of its own, so the routines take no lock (docs/architecture/MultithreadingPrototype.md, Heaps). The main thread keeps
// the data segment's state; a spawned thread takes one from a pool when it starts and gives it back when it ends
// (rt_thread_start and rt_thread_end, which the thread entries call). The running thread's state is found through a
// pthread key that every thread sets, so no machine code reads the thread pointer register of the system.

static_assert(arm64_theap::RemoteHeadOffset == PRT_REMOTE_HEAD_OFFSET, "runtime blob remote head");
static_assert(arm64_theap::PoolLinkOffset == PRT_POOL_LINK_OFFSET, "runtime blob pool link");
static_assert(arm64_theap::LockOffset == PRT_LOCK_OFFSET, "runtime blob pool lock");
static_assert(arm64_theap::KeyOffset == PRT_KEY_OFFSET, "runtime blob pthread key");
static_assert(arm64_theap::PoolHeadOffset == PRT_POOL_HEAD_OFFSET, "runtime blob state pool");
static_assert(arm64_theap::RuntimeBytes == PRT_RUNTIME_WORDS_END - PRT_STATE_BYTES,
              "runtime blob words");
static_assert(arm64_theap::StatePageBytes == PRT_STATE_PAGE_BYTES, "runtime blob state page");
static_assert(arm64_theap::ChunkShift == PRT_CHUNK_SHIFT, "runtime blob chunk alignment");
static_assert(arm64_tasks::BlockDone == PRT_TASK_DONE_OFFSET, "runtime blob task block");
static_assert(arm64_theap::RuntimeBytes + PRT_SYNC_BYTES == PRT_STAT_OFFSET - PRT_STATE_BYTES,
              "runtime blob wait state");

// The routines of the module's heap blob variant, emitted once after the functions (the heap routines of a module
// without threads; a threaded module's are emitted with its task routines, which call them).
inline void Arm64Emitter::emitHeapRuntimeFromBlob() {
  using namespace native_runtime;
  embedRuntimeBlob(threaded_ ? (textStats_ ? StatsThreadedVariant : PlainThreadedVariant)
                             : (textStats_ ? StatsVariant : PlainVariant),
                   blobEntries_);
}

// Copies the code of `variant` after the code emitted so far, binds its imports and relocations, and records the word
// index of each of its entry points in `entries`.
inline void
Arm64Emitter::embedRuntimeBlob(const native_runtime::Variant &variant,
                               std::array<size_t, native_runtime::EntryCount> &entries) {
  using namespace native_runtime;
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
      // The compiler may leave a call as a tail call (B): keep the opcode, point it at the import's stub.
      const int32_t delta = static_cast<int32_t>(stubs[static_cast<size_t>(reloc.value)]) -
                            static_cast<int32_t>(site);
      patchWord(site,
                (variant.words[reloc.word] & 0xFC000000u) |
                    (static_cast<uint32_t>(delta) & 0x03FFFFFFu));
      continue;
    }
    const int64_t value = reloc.target == RelocTarget::Blob
                              ? reloc.value + static_cast<int64_t>(start * 4)
                              : reloc.value;
    runtimeRelocs_.push_back({site, reloc.kind, reloc.target, value});
  }

  for (size_t which = 0; which < EntryCount; ++which) {
    entries[which] = variant.entries[which] == AbsentEntry ? 0 : start + variant.entries[which];
  }
}

// Saves x0-x17 and the link register in 144 bytes below sp, restores them (the caller of an entry point of the
// blob keeps its registers: the blob is C, which clobbers the volatile ones).
inline void Arm64Emitter::emitSaveVolatileRegisters() {
  using namespace arm64_tasks;
  emit(subSpImm(144));
  emit(stpOffset(0, 1, 31, 0));
  emit(stpOffset(2, 3, 31, 16));
  emit(stpOffset(4, 5, 31, 32));
  emit(stpOffset(6, 7, 31, 48));
  emit(stpOffset(8, 9, 31, 64));
  emit(stpOffset(10, 11, 31, 80));
  emit(stpOffset(12, 13, 31, 96));
  emit(stpOffset(14, 15, 31, 112));
  emit(stpOffset(16, 17, 31, 128));
  emit(encodeStrRegBase(30, 31, 144 - 8));
}

inline void Arm64Emitter::emitRestoreVolatileRegisters() {
  using namespace arm64_tasks;
  emit(ldpOffset(0, 1, 31, 0));
  emit(ldpOffset(2, 3, 31, 16));
  emit(ldpOffset(4, 5, 31, 32));
  emit(ldpOffset(6, 7, 31, 48));
  emit(ldpOffset(8, 9, 31, 64));
  emit(ldpOffset(10, 11, 31, 80));
  emit(ldpOffset(12, 13, 31, 96));
  emit(ldpOffset(14, 15, 31, 112));
  emit(ldpOffset(16, 17, 31, 128));
  emit(encodeLdrRegBase(30, 31, 144 - 8));
  emit(addSpImm(144));
}

// x9 = the allocator state of the running thread. Entered with BL; the caller keeps its link register in x16 (the
// arena routines have no other free register for it). Clobbers x9 and x11; every other register survives. A
// shim around rt_cur_state.
inline void Arm64Emitter::emitHeapResolveState() {
  heapCurStateCalls_.push_back(currentWordIndex() + 1);
  emitMovReg(16, 30);
  emit(encodeBl(0));
  emitMovReg(30, 16);
}

// The entry function of a threaded module: the main thread's key and state (rt_thread_init), with every register the
// entry's prologue holds kept.
inline void Arm64Emitter::emitThreadHeapInit() {
  emitSaveVolatileRegisters();
  threadHeapInitCalls_.push_back(currentWordIndex());
  emit(encodeBl(0));
  emitRestoreVolatileRegisters();
}

// A threaded module's blob, the lookup shim the arena routines call, and the patches of the init sites.
inline void Arm64Emitter::emitThreadHeapRuntime() {
  if (!threaded_) {
    return;
  }
  emitHeapRuntimeFromBlob();
  using native_runtime::Entry;
  const auto toEntry = [&](Entry which) {
    return static_cast<int32_t>(blobEntry(which)) - static_cast<int32_t>(currentWordIndex());
  };
  heapCurState_ = currentWordIndex();
  emitSaveVolatileRegisters();
  emit(encodeBl(toEntry(Entry::CurState)));
  emit(encodeStrRegBase(0, 31, 72)); // the result replaces the saved x9
  emitRestoreVolatileRegisters();
  emit(encodeRet());
  for (const size_t site : threadHeapInitCalls_) {
    patchWord(
        site,
        encodeBl(static_cast<int32_t>(blobEntry(Entry::ThreadInit)) - static_cast<int32_t>(site)));
  }
}
