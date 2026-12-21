#ifndef PRIMESTRUCT_NATIVE_RUNTIME_STATE_H
#define PRIMESTRUCT_NATIVE_RUNTIME_STATE_H

/* What the translation units of the native runtime share: the integer types, the allocator and wait state of the
   data segment (`rt_state`, at the address the emitter patches in), the exit on a fault and the imports every unit
   uses. */

#include "PrimeRtLayout.h"

typedef unsigned long long u64;
typedef unsigned char u8;

#define EXPORT __attribute__((visibility("default")))
#define IMPORT extern __attribute__((visibility("hidden")))

IMPORT long write(int descriptor, const void *bytes, u64 length);
IMPORT void _exit(int code);

#define PROT_READ_WRITE 3
#define MAP_PRIVATE_ANON 0x1002
#define MAP_FAILED_ADDRESS (~0ull)

IMPORT void *
mmap(void *address, u64 length, int protection, int flags, int descriptor, long offset);
IMPORT int munmap(void *address, u64 length);

/* The wait state of locks and conditions of a module that has them: the gate (a pthread_mutex_t), the condition
   variable (a pthread_cond_t), the sleeper count, the threads that run program code, those that found what they wait
   for unchanged since the last signal, and the signal count. */
typedef struct SyncState {
  u8 gate[PRT_SYNC_GATE_BYTES];
  u8 changed[PRT_SYNC_CONDITION_BYTES];
  u64 sleepers;
  u64 live;
  u64 blocked;
  u64 round;
} SyncState;

_Static_assert(sizeof(SyncState) == PRT_SYNC_BYTES, "the wait state is as big as the emitter's");

/* An allocator state: the chunk cursor and end, one free-list head per size class, and what a threaded module adds. */
typedef struct HeapState {
  u64 cursor;
  u64 end;
  u64 freeHeads[PRT_POOL_CLASS_COUNT];
  u64 remoteHead;
  u64 poolLink;
} HeapState;

typedef struct RtState {
  HeapState heap;
  u64 lock;
  u64 key;
  u64 reserved;
  u64 poolHead;
  SyncState sync;
  u64 limit;
  u64 held;
  u64 allocations;
  u64 largeBlocks;
  u64 largeBytes;
  u64 chunks;
  u64 slotBlocks;
  u64 freeBytes;
  u64 arenaDepth;
  u64 arenaBytes;
  u64 arenaCurrent;
  u64 arenaFree;
  u64 foreign;
} RtState;

_Static_assert(__builtin_offsetof(HeapState, remoteHead) == PRT_REMOTE_HEAD_OFFSET,
               "remote head offset");
_Static_assert(__builtin_offsetof(HeapState, poolLink) == PRT_POOL_LINK_OFFSET, "pool link offset");
_Static_assert(sizeof(HeapState) == PRT_STATE_BYTES + 16,
               "a state ends with the remote head and the pool link");
_Static_assert(__builtin_offsetof(RtState, lock) == PRT_LOCK_OFFSET, "pool lock offset");
_Static_assert(__builtin_offsetof(RtState, key) == PRT_KEY_OFFSET, "pthread key offset");
_Static_assert(__builtin_offsetof(RtState, poolHead) == PRT_POOL_HEAD_OFFSET, "pool head offset");
_Static_assert(__builtin_offsetof(RtState, sync) == PRT_RUNTIME_WORDS_END,
               "the wait state follows");
_Static_assert(__builtin_offsetof(RtState, chunks) == PRT_STAT_CHUNKS_OFFSET,
               "chunk counter offset");
_Static_assert(__builtin_offsetof(RtState, slotBlocks) == PRT_STAT_SLOT_BLOCKS_OFFSET,
               "slot block counter offset");
_Static_assert(__builtin_offsetof(RtState, freeBytes) == PRT_STAT_FREE_BYTES_OFFSET,
               "free byte counter offset");

_Static_assert(__builtin_offsetof(RtState, arenaDepth) == PRT_STAT_ARENA_DEPTH_OFFSET,
               "arena depth counter offset");
_Static_assert(__builtin_offsetof(RtState, arenaBytes) == PRT_STAT_ARENA_BYTES_OFFSET,
               "arena byte counter offset");
_Static_assert(__builtin_offsetof(RtState, arenaCurrent) == PRT_STAT_ARENA_CURRENT_OFFSET,
               "innermost arena offset");
_Static_assert(__builtin_offsetof(RtState, arenaFree) == PRT_STAT_ARENA_FREE_OFFSET,
               "free arena region list offset");

_Static_assert(__builtin_offsetof(RtState, foreign) == PRT_STAT_FOREIGN_OFFSET,
               "foreign region table offset");

IMPORT RtState rt_state;

/* The two words of an allocator state that belong to the string arenas of its thread: the data segment's state keeps
   them among the counters, the state of a spawned thread (a zeroed page) at the same offset. */
typedef struct __attribute__((may_alias)) ArenaFields {
  u64 current;
  u64 freeRegions;
} ArenaFields;

#if PRT_STATS
#define COUNT(field, delta) __atomic_fetch_add(&rt_state.field, (u64)(delta), __ATOMIC_SEQ_CST)
#else
#define COUNT(field, delta) ((void)0)
#endif

static inline void fault(const char *message, u64 length) {
  write(2, message, length);
  _exit(PRT_FAULT_EXIT_CODE);
}

#define FAULT(text)                                                                                \
  do {                                                                                             \
    static const char message[] = text;                                                            \
    fault(message, sizeof message - 1);                                                            \
  } while (0)

/* `bytes` of zeroed memory mapped from the system, or 0. */
static inline u64 *mapBytes(u64 bytes) {
  void *address = mmap(0, bytes, PROT_READ_WRITE, MAP_PRIVATE_ANON, -1, 0);
  return (u64)address == MAP_FAILED_ADDRESS ? 0 : (u64 *)address;
}

#if PRT_THREADED
IMPORT void *pthread_getspecific(u64 key);

/* The allocator state of the running thread: the one its pthread key names (rt_thread_init gives the main thread the
   data segment's state, rt_thread_start every spawned thread a state of its own). */
static inline HeapState *currentState(void) {
  HeapState *state = (HeapState *)pthread_getspecific(rt_state.key);
  if (state == 0) {
    FAULT("heap used on a thread the program did not start\n");
  }
  return state;
}
#else
static inline HeapState *currentState(void) {
  return &rt_state.heap;
}
#endif

/* The string arena fields of the running thread. */
static inline ArenaFields *arenaFields(void) {
  return (ArenaFields *)((u8 *)currentState() + PRT_STAT_ARENA_CURRENT_OFFSET);
}

#endif
