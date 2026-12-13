#pragma once

// String arenas on the arm64 native backend (`StringArena`, `__pstext_arena_begin` and `__pstext_arena_end`).
//
// While an arena is open every text block comes from a bump region of the innermost arena instead of the pool, and
// ending the arena gives all of its blocks back at once. The routines are C (runtime/PrimeRtArena.c, compiled into
// the runtime blob, NativeEmitterInternalsArm64RuntimeBlob.h; the file's comment describes the regions, the magic of
// an arena block and the fault of text used after its arena ended). The emitter keeps the BL sites of begin, end,
// the allocation of a text block and the lookup of the innermost arena, and points them at the blob once it is
// embedded after the functions.
//
// A threaded module gives every thread arenas of its own, as the VM gives every task thread a text heap of its own:
// the innermost arena and the list of free regions live in the allocator state of the running thread, and the counters
// stay the program's. A threaded module that also has a `SharedString` (its owner count is shared between threads and
// the last owner may be on another thread than the arena that holds the text) keeps its arenas counting only
// (`arenaCountOnly`): its text blocks stay in the pool.

static_assert(arm64_text::ArenaDepthOffset == PRT_STAT_ARENA_DEPTH_OFFSET,
              "runtime blob arena depth counter");
static_assert(arm64_text::ArenaBytesOffset == PRT_STAT_ARENA_BYTES_OFFSET,
              "runtime blob arena byte counter");
static_assert(arm64_text::ArenaCurrentOffset == PRT_STAT_ARENA_CURRENT_OFFSET,
              "runtime blob innermost arena");
static_assert(arm64_text::ArenaFreeRegionsOffset == PRT_STAT_ARENA_FREE_OFFSET,
              "runtime blob arena region list");
static_assert(arm64_text::LargeThreshold == PRT_LARGE_THRESHOLD,
              "runtime blob large block threshold");
static_assert(HeapHeaderMagicArena == PRT_HEAP_HEADER_MAGIC_ARENA,
              "runtime blob arena block magic");

// x3 = the innermost arena of the running thread (0 when none is open). The data segment's state holds it in a module
// without threads; a threaded module asks the blob (every volatile register but x12-x15 changes).
inline void Arm64Emitter::emitInnermostArena() {
  if (threaded_) {
    arenaCalls_.emplace_back(currentWordIndex(), ArenaRoutine::Current);
    emit(encodeBl(0));
    emitMovReg(3, 0);
    return;
  }
  emitHeapStateAddress();
  emit(encodeLdrRegBase(3, 9, static_cast<uint16_t>(arm64_text::ArenaCurrentOffset)));
}

inline void Arm64Emitter::emitArenaBegin() {
  if (arenaCountOnly()) {
    if (textStats_) {
      emitHeapStateAddress();
      emitAddRegImm(2, 9, static_cast<uint16_t>(arm64_text::ArenaDepthOffset));
      emitMovImm64(1, 1);
      emit(arm64_atomics::ldaddal(1, 3, 2));
    }
    return;
  }
  arenaCalls_.emplace_back(currentWordIndex(), ArenaRoutine::Begin);
  emit(encodeBl(0));
}

inline void Arm64Emitter::emitArenaEnd() {
  if (arenaCountOnly()) {
    if (textStats_) {
      emitHeapStateAddress();
      emitAddRegImm(2, 9, static_cast<uint16_t>(arm64_text::ArenaDepthOffset));
      emitMovImm64(1, ~0ull);
      emit(arm64_atomics::ldaddal(1, 3, 2));
    }
    return;
  }
  arenaCalls_.emplace_back(currentWordIndex(), ArenaRoutine::End);
  emit(encodeBl(0));
}

// The arena routines of the runtime blob (the variant of the module's statistics and threads), embedded once after the
// functions when any call to them was emitted.
inline void Arm64Emitter::emitArenaRuntime() {
  using namespace native_runtime;
  if (arenaCalls_.empty()) {
    return;
  }
  embedRuntimeBlob(threaded_ ? (textStats_ ? ArenaStatsThreadedVariant : ArenaPlainThreadedVariant)
                             : (textStats_ ? ArenaStatsVariant : ArenaPlainVariant),
                   arenaEntries_);
  for (const auto &[site, routine] : arenaCalls_) {
    const ArenaEntry entry = routine == ArenaRoutine::Begin   ? ArenaEntry::ArenaBegin
                             : routine == ArenaRoutine::End   ? ArenaEntry::ArenaEnd
                             : routine == ArenaRoutine::Alloc ? ArenaEntry::ArenaAlloc
                                                              : ArenaEntry::ArenaCurrent;
    patchWord(site,
              encodeBl(static_cast<int32_t>(arenaEntries_[static_cast<size_t>(entry)]) -
                       static_cast<int32_t>(site)));
  }
}
