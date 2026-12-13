/* The native runtime: the heap routines of an arm64 executable the emitter writes (`--emit=native`), as C with a C
   ABI. scripts/codegen/generate_native_runtime_blob.py compiles this file for arm64 (position independent, no
   libraries, no floating point registers) into the machine code the emitter copies into the executable.
   The only things it reaches outside itself are the symbols listed in IMPORTS of the generator (the emitter binds
   them to libSystem) and `rt_state`, the allocator state in the data segment of the executable.

   The routines keep the layout of the allocator the emitter used to write by hand (PrimeRtLayout.h): a block has a
   16-byte header (a magic word, then its total bytes, header included); a block of up to PRT_POOL_MAX_SLOTS slots,
   header included, is rounded up to a size class and carved from 256 KiB chunks, a larger block has a mapping of its
   own. PRT_STATS counts the string heap's statistics (live slot blocks, bytes on the free lists, chunks mapped).

   With PRT_THREADED every thread allocates from a state of its own (the heap routines take no lock): the data
   segment's state belongs to the main thread, a spawned thread takes a zeroed page from a pool of states that ended
   (a block can outlive its thread, so a state is never unmapped). A thread finds its state through the pthread key
   that rt_thread_init creates and every thread sets once. Chunks are mapped aligned to their size and start with the
   word that names their owner, so the owner of a pooled block is found by masking its address; a block freed by
   another thread is pushed onto its owner's remote list (compare-and-swap) and the owner sorts it into its size
   classes when its free list of a class is empty. */

#include "PrimeRtLayout.h"

typedef unsigned long long u64;
typedef unsigned char u8;

#define EXPORT __attribute__((visibility("default")))
#define IMPORT extern __attribute__((visibility("hidden")))

#define PROT_READ_WRITE 3
#define MAP_PRIVATE_ANON 0x1002
#define MAP_FAILED_ADDRESS (~0ull)

IMPORT void *
mmap(void *address, u64 length, int protection, int flags, int descriptor, long offset);
IMPORT int munmap(void *address, u64 length);
#if PRT_THREADED
IMPORT int pthread_key_create(u64 *key, void *destructor);
IMPORT int pthread_setspecific(u64 key, const void *value);
IMPORT void *pthread_getspecific(u64 key);
#endif
IMPORT long write(int descriptor, const void *bytes, u64 length);
IMPORT void _exit(int code);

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
  u8 other[PRT_STAT_OFFSET - PRT_RUNTIME_WORDS_END];
  u64 limit;
  u64 held;
  u64 allocations;
  u64 largeBlocks;
  u64 largeBytes;
  u64 chunks;
  u64 slotBlocks;
  u64 freeBytes;
} RtState;

_Static_assert(__builtin_offsetof(HeapState, remoteHead) == PRT_REMOTE_HEAD_OFFSET, "remote head offset");
_Static_assert(__builtin_offsetof(HeapState, poolLink) == PRT_POOL_LINK_OFFSET, "pool link offset");
_Static_assert(sizeof(HeapState) == PRT_STATE_BYTES + 16, "a state ends with the remote head and the pool link");
_Static_assert(__builtin_offsetof(RtState, lock) == PRT_LOCK_OFFSET, "pool lock offset");
_Static_assert(__builtin_offsetof(RtState, key) == PRT_KEY_OFFSET, "pthread key offset");
_Static_assert(__builtin_offsetof(RtState, poolHead) == PRT_POOL_HEAD_OFFSET, "pool head offset");
_Static_assert(__builtin_offsetof(RtState, other) == PRT_RUNTIME_WORDS_END, "the other state follows");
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

static void fault(const char *message, u64 length) {
  write(2, message, length);
  _exit(PRT_FAULT_EXIT_CODE);
}

/* The size class of a block of `total` slots (2 to PRT_POOL_MAX_SLOTS, header included): the slot count itself up to
   8, then four classes per doubling. Returns the class's slot count and sets *index to its number. */
static u64 poolClass(u64 total, u64 *index) {
  if (total <= 8) {
    *index = total - 2;
    return total;
  }
  const u64 b = 63 - (u64)__builtin_clzll(total - 1);
  const u64 step = 1ull << (b - 2);
  const u64 base = 1ull << b;
  const u64 q = (total - base + step - 1) >> (b - 2);
  *index = 4 * b - 6 + q;
  return base + q * step;
}

static u64 *mapBytes(u64 bytes) {
  void *address = mmap(0, bytes, PROT_READ_WRITE, MAP_PRIVATE_ANON, -1, 0);
  return (u64)address == MAP_FAILED_ADDRESS ? 0 : (u64 *)address;
}

#if PRT_THREADED

#define CHUNK_MASK (~((1ull << PRT_CHUNK_SHIFT) - 1))

/* The allocator state of the running thread: the one its pthread key names (rt_thread_init gives the main thread the
   data segment's state, rt_thread_start every spawned thread a state of its own). */
static HeapState *currentState(void) {
  HeapState *state = (HeapState *)pthread_getspecific(rt_state.key);
  if (state == 0) {
    static const char message[] = "heap used on a thread the program did not start\n";
    fault(message, sizeof message - 1);
  }
  return state;
}

/* A chunk aligned to its size, its first word naming the state that owns it: map twice the size and give back the
   unaligned head and tail. Returns the chunk, or 0 when no memory can be mapped. */
static u64 mapChunk(HeapState *state) {
  const u64 size = PRT_POOL_CHUNK_BYTES;
  const u64 raw = (u64)mapBytes(2 * size);
  if (raw == 0) {
    return 0;
  }
  const u64 chunk = (raw + size - 1) & CHUNK_MASK;
  if (chunk != raw) {
    munmap((void *)raw, chunk - raw);
  }
  const u64 tail = raw + size - chunk;
  if (tail != 0) {
    munmap((void *)(chunk + size), tail);
  }
  *(u64 *)chunk = (u64)state;
  return chunk;
}

/* The blocks other threads freed to `state` go onto its free lists. */
static void drainRemote(HeapState *state) {
  if (__atomic_load_n(&state->remoteHead, __ATOMIC_RELAXED) == 0) {
    return;
  }
  u64 *block = (u64 *)__atomic_exchange_n(&state->remoteHead, 0, __ATOMIC_ACQ_REL);
  while (block != 0) {
    u64 *next = (u64 *)block[2];
    u64 index = 0;
    poolClass((block[1] + PRT_SLOT_BYTES - 1) / PRT_SLOT_BYTES, &index);
    block[2] = state->freeHeads[index];
    state->freeHeads[index] = (u64)block;
    block = next;
  }
}

#else

static HeapState *currentState(void) { return &rt_state.heap; }

#endif

/* `slots` slots (0 allocates nothing) of the kind `magic` (PRT_HEAP_HEADER_MAGIC or ..._BYTES), zeroed; 0 when no
   memory can be mapped. Returns the address after the 16-byte header. */
static u64 heapAlloc(u64 slots, u64 magic) {
  if (slots == 0) {
    return 0;
  }
  const u64 total = slots + 1;
  if (total > PRT_POOL_MAX_SLOTS) {
    const u64 bytes = total * PRT_SLOT_BYTES;
    u64 *block = mapBytes(bytes);
    if (block == 0) {
      return 0;
    }
    if (magic == PRT_HEAP_HEADER_MAGIC) {
      COUNT(slotBlocks, 1);
    }
    block[0] = magic;
    block[1] = bytes;
    return (u64)(block + 2);
  }
  u64 index = 0;
  const u64 classSlots = poolClass(total, &index);
  const u64 classBytes = classSlots * PRT_SLOT_BYTES;
  HeapState *state = currentState();
  u64 *block = (u64 *)state->freeHeads[index];
#if PRT_THREADED
  if (block == 0) {
    drainRemote(state);
    block = (u64 *)state->freeHeads[index];
  }
#endif
  if (block != 0) {
    /* Reuse the class's first free block: unlink it (the link is its first slot) and zero its slots. */
    COUNT(freeBytes, -classBytes);
    state->freeHeads[index] = block[2];
    u64 *payload = block + 2;
    for (u64 i = 0; i < (classSlots - 1) * 2; ++i) {
      payload[i] = 0;
    }
  } else {
    if (state->cursor + classBytes > state->end || state->cursor + classBytes < state->cursor) {
#if PRT_THREADED
      const u64 chunk = mapChunk(state);
      if (chunk == 0) {
        return 0;
      }
      state->cursor = chunk + PRT_CHUNK_HEADER_BYTES;
      state->end = chunk + PRT_POOL_CHUNK_BYTES;
#else
      u64 *chunk = mapBytes(PRT_POOL_CHUNK_BYTES);
      if (chunk == 0) {
        return 0;
      }
      state->cursor = (u64)chunk;
      state->end = (u64)chunk + PRT_POOL_CHUNK_BYTES;
#endif
      COUNT(chunks, 1);
    }
    block = (u64 *)state->cursor;
    state->cursor += classBytes;
  }
  if (magic == PRT_HEAP_HEADER_MAGIC) {
    COUNT(slotBlocks, 1);
  }
  block[0] = magic + 2;
  block[1] = classBytes;
  return (u64)(block + 2);
}

/* The emitter's templates pass the slot count in x1 and the magic in x2 (the first argument is the one they leave
   over from the hand-written routine). */
EXPORT u64 rt_heap_alloc(u64 unused, u64 slots, u64 magic) {
  (void)unused;
  return heapAlloc(slots, magic);
}

/* The block at `address` (0, and an address that is not a block, are ignored); a block that is free already is a
   fault. */
EXPORT u64 rt_heap_free(u64 address) {
  if (address == 0) {
    return 0;
  }
  u64 *block = (u64 *)address - 2;
  const u64 magic = block[0];
  if (magic == PRT_HEAP_HEADER_MAGIC || magic == PRT_HEAP_HEADER_MAGIC_BYTES) {
    if (magic == PRT_HEAP_HEADER_MAGIC) {
      COUNT(slotBlocks, -1);
    }
    munmap(block, block[1]);
  } else if (magic == PRT_HEAP_HEADER_MAGIC_POOLED || magic == PRT_HEAP_HEADER_MAGIC_POOLED_BYTES) {
    if (magic == PRT_HEAP_HEADER_MAGIC_POOLED) {
      COUNT(slotBlocks, -1);
    }
    /* A text block's size is its text block size plus the header, which may not be whole slots: round up. */
    u64 index = 0;
    const u64 classSlots = poolClass((block[1] + PRT_SLOT_BYTES - 1) / PRT_SLOT_BYTES, &index);
    COUNT(freeBytes, classSlots * PRT_SLOT_BYTES);
    (void)classSlots;
    HeapState *state = currentState();
#if PRT_THREADED
    HeapState *owner = *(HeapState **)((u64)block & CHUNK_MASK);
    if (owner != state) {
      /* Another thread's chunk: push the block onto its owner's remote list. */
      block[0] = PRT_HEAP_HEADER_MAGIC_FREE;
      u64 head = __atomic_load_n(&owner->remoteHead, __ATOMIC_RELAXED);
      do {
        block[2] = head;
      } while (!__atomic_compare_exchange_n(&owner->remoteHead, &head, (u64)block, 1, __ATOMIC_ACQ_REL,
                                            __ATOMIC_RELAXED));
      return 0;
    }
#endif
    block[2] = state->freeHeads[index];
    state->freeHeads[index] = (u64)block;
    block[0] = PRT_HEAP_HEADER_MAGIC_FREE;
  } else if (magic == PRT_HEAP_HEADER_MAGIC_FREE) {
    static const char message[] = "invalid heap free address: the block is already free\n";
    fault(message, sizeof message - 1);
  }
  return 0;
}

/* A block of the kind of the one at `address` (0 allocates slots) holding its leading slots, `count` slots (bytes
   for a byte region); the old block is freed. A count of 0 frees. 0 when there is no memory (the old block stays) or
   the address is not a block. */
EXPORT u64 rt_heap_realloc(u64 address, u64 count) {
  if (address == 0) {
    return heapAlloc(count, PRT_HEAP_HEADER_MAGIC);
  }
  if (count == 0) {
    return rt_heap_free(address);
  }
  u64 *block = (u64 *)address - 2;
  const u64 magic = block[0];
  u64 newSlots = count;
  u64 kind = PRT_HEAP_HEADER_MAGIC;
  if (magic == PRT_HEAP_HEADER_MAGIC_BYTES || magic == PRT_HEAP_HEADER_MAGIC_POOLED_BYTES) {
    /* A byte region counts bytes: the new size is the slots that hold them. */
    newSlots = (count + PRT_SLOT_BYTES - 1) / PRT_SLOT_BYTES;
    kind = PRT_HEAP_HEADER_MAGIC_BYTES;
  } else if (magic != PRT_HEAP_HEADER_MAGIC && magic != PRT_HEAP_HEADER_MAGIC_POOLED) {
    if (magic == PRT_HEAP_HEADER_MAGIC_FREE) {
      static const char message[] = "invalid heap realloc address: the block is free\n";
      fault(message, sizeof message - 1);
    }
    return 0;
  }
  u64 oldSlots = block[1] / PRT_SLOT_BYTES - 1;
  const u64 fresh = heapAlloc(newSlots, kind);
  if (fresh == 0) {
    return 0;
  }
  if (oldSlots > newSlots) {
    oldSlots = newSlots;
  }
  const u64 *from = (const u64 *)address;
  u64 *to = (u64 *)fresh;
  for (u64 i = 0; i < oldSlots * 2; ++i) {
    to[i] = from[i];
  }
  rt_heap_free(address);
  return fresh;
}

#if PRT_THREADED

/* The main thread, once, before anything allocates: the pthread key of the thread states, set for the main thread to
   the data segment's state. */
EXPORT void rt_thread_init(void) {
  pthread_key_create(&rt_state.key, 0);
  pthread_setspecific(rt_state.key, &rt_state.heap);
}

/* The allocator state of the running thread, for the arena routines of the emitter (they keep their fields in it). */
EXPORT u64 rt_cur_state(void) { return (u64)currentState(); }

static void lockPool(void) {
  u64 expected = 0;
  while (!__atomic_compare_exchange_n(&rt_state.lock, &expected, 1, 1, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
    expected = 0;
  }
}

static void unlockPool(void) { __atomic_store_n(&rt_state.lock, 0, __ATOMIC_RELEASE); }

/* A starting thread: a state from the pool of states that ended, else a fresh zeroed page, which the thread's
   pthread key then names. Returns the state (the thread gives it back with rt_thread_end). */
EXPORT u64 rt_thread_start(void) {
  lockPool();
  HeapState *state = (HeapState *)rt_state.poolHead;
  if (state != 0) {
    rt_state.poolHead = state->poolLink;
  }
  unlockPool();
  if (state == 0) {
    state = (HeapState *)mapBytes(PRT_STATE_PAGE_BYTES);
    if (state == 0) {
      static const char message[] = "task spawn failed: no memory for a thread heap\n";
      fault(message, sizeof message - 1);
    }
  }
  pthread_setspecific(rt_state.key, state);
  return (u64)state;
}

/* An ending thread gives its state back to the pool; its chunks and free lists stay with it. */
EXPORT void rt_thread_end(u64 address) {
  HeapState *state = (HeapState *)address;
  lockPool();
  state->poolLink = rt_state.poolHead;
  rt_state.poolHead = (u64)state;
  unlockPool();
}

#endif
