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

IMPORT RtState rt_state;

#if PRT_STATS
#define COUNT(field, delta) __atomic_fetch_add(&rt_state.field, (u64)(delta), __ATOMIC_SEQ_CST)
#else
#define COUNT(field, delta) ((void)0)
#endif

static inline void fault(const char *message, u64 length) {
  write(2, message, length);
  _exit(PRT_FAULT_EXIT_CODE);
}

#endif
