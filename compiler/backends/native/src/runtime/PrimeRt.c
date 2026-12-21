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

#include "PrimeRtState.h"

/* The size classes of the string heap, the one definition the VM's VmTextHeap::blockSizeFor uses too. */
#define PRIMEC_TEXT_BLOCK_SIZE_BODY(...) __VA_ARGS__
#include "primec/runtime/VmTextBlockSize.inc"
#undef PRIMEC_TEXT_BLOCK_SIZE_BODY

#if PRT_THREADED
IMPORT int pthread_key_create(u64 *key, void *destructor);
IMPORT int pthread_setspecific(u64 key, const void *value);
#endif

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

#if PRT_THREADED

#define CHUNK_MASK (~((1ull << PRT_CHUNK_SHIFT) - 1))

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

/* The block size of a text allocation of `size` bytes (above 0), or 0 when it must not be made: the memory limit (with
   the statistics on, a limit of 0 means none) counts the bytes of live text blocks, and a block whose size, header and
   arena bookkeeping would wrap around is refused. A try-allocation (`faultOnLimit` 0) answers 0 and the other one
   stops the program with the VM's text. */
EXPORT u64 rt_text_size(u64 size, u64 faultOnLimit) {
  const u64 block = primecTextBlockSize(size);
#if PRT_STATS
  const u64 limit = rt_state.limit;
  if (limit != 0) {
    u64 held = 0;
    if (__builtin_add_overflow(rt_state.held, block, &held) || held > limit) {
      if (faultOnLimit != 0) {
        FAULT("string memory limit exceeded\n");
      }
      return 0;
    }
  }
#endif
  if (block + 256 < block) {
    if (faultOnLimit != 0) {
      FAULT("VM error: VM heap allocation overflow\n");
    }
    return 0;
  }
  return block;
}

/* A text block of `block` bytes was made at `payload`: the statistics count its bytes, one more block handed out and,
   above the large threshold, a large block. Returns `payload`. */
EXPORT u64 rt_text_count(u64 block, u64 payload) {
#if PRT_STATS
  COUNT(held, block);
  COUNT(allocations, 1);
  if (block > PRT_LARGE_THRESHOLD) {
    COUNT(largeBlocks, 1);
    COUNT(largeBytes, block);
  }
#else
  (void)block;
#endif
  return payload;
}

/* The block at `address` (0, and an address that is not a block, are ignored); a block that is free already is a
   fault. */
EXPORT u64 rt_heap_free(u64 address) {
  if (address == 0) {
    return 0;
  }
  if ((address >> 63) != 0) {
    FAULT("VM error: invalid heap free address: a foreign byte region is not a heap block\n");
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


/* ---- foreign (borrowed) byte regions -------------------------------------------------------------------
   Memory another owner holds, named by a tagged address (PrimeRtLayout.h) the byte accesses of a module that uses them
   send through rt_foreign_resolve. The table of regions is mapped on the first registration and kept in
   rt_state.foreign; it is not locked, so a module with threads registers regions from one thread at a time. */

typedef struct ForeignRegion {
  u64 base;
  u64 length;
  u64 generation;
  u64 flags; /* 1 live, 2 read-only, 4 the runtime owns the memory (a test region: unmapped on release) */
  u64 owner; /* the C++ object a view region borrows from (rt_foreign_view), 0 for none */
} ForeignRegion;

_Static_assert(sizeof(ForeignRegion) == PRT_FOREIGN_ENTRY_BYTES, "foreign table entry size");

#define FOREIGN_LIVE 1ull
#define FOREIGN_READ_ONLY 2ull
#define FOREIGN_OWNED 4ull
#define FOREIGN_ARENA_BITS (63ull << 41)

static ForeignRegion *foreignTable(void) {
  return (ForeignRegion *)rt_state.foreign;
}

static u64 appendText(char *out, u64 at, const char *text) {
  while (*text != 0) {
    out[at++] = *text++;
  }
  return at;
}

static u64 appendNumber(char *out, u64 at, u64 value) {
  char digits[24];
  u64 count = 0;
  do {
    digits[count++] = (char)('0' + value % 10);
    value /= 10;
  } while (value != 0);
  while (count != 0) {
    out[at++] = digits[--count];
  }
  return at;
}

/* The region a foreign address names, or a fault: released (not live, or another generation). */
static ForeignRegion *foreignRegionOf(u64 address) {
  const u64 number = (address >> 32) & (PRT_FOREIGN_MAX_REGIONS - 1);
  ForeignRegion *table = foreignTable();
  if (table == 0 || ((address >> 41) & 63) != 63 || (address & (1ull << 47)) == 0) {
    FAULT("VM error: invalid foreign byte region address\n");
  }
  ForeignRegion *region = table + number;
  if ((region->flags & FOREIGN_LIVE) == 0 || region->generation != ((address >> 48) & 0x7FFF)) {
    FAULT("VM error: foreign byte region was released\n");
  }
  return region;
}

/* The machine address of the `count` bytes at `address`: an address without bit 63 is a machine address already. A
   foreign one must name a live region and keep all of the bytes in it (and the region must be writable for a store);
   anything else stops the program with the VM's message. A count of 0 touches nothing. */
EXPORT u64 rt_foreign_resolve(u64 address, u64 count, u64 write) {
  if ((address >> 63) == 0 || count == 0) {
    return address;
  }
  ForeignRegion *region = foreignRegionOf(address);
  const u64 offset = address & 0xFFFFFFFFull;
  if (offset >= region->length || count > region->length - offset) {
    char message[160];
    u64 at = appendText(message, 0, "VM error: access past the end of a foreign byte region: ");
    at = appendNumber(message, at, count);
    at = appendText(message, at, " bytes at offset ");
    at = appendNumber(message, at, offset);
    at = appendText(message, at, " of ");
    at = appendNumber(message, at, region->length);
    message[at++] = '\n';
    fault(message, at);
  }
  if (write != 0 && (region->flags & FOREIGN_READ_ONLY) != 0) {
    FAULT("VM error: store to a read-only foreign byte region\n");
  }
  return region->base + offset;
}

/* Registers `length` bytes at `base` (the runtime's own mapping when `owned`): the address of the first byte, 0 for an
   empty region. */
static u64 foreignRegister(u64 base, u64 length, u64 flags) {
  if (length == 0) {
    return 0;
  }
  if (length >= (1ull << 32)) {
    FAULT("VM error: foreign byte region is too large\n");
  }
  ForeignRegion *table = foreignTable();
  if (table == 0) {
    table = (ForeignRegion *)mapBytes(PRT_FOREIGN_TABLE_BYTES);
    if (table == 0) {
      FAULT("VM error: no memory for the foreign byte region table\n");
    }
    for (u64 i = 0; i < PRT_FOREIGN_MAX_REGIONS; ++i) {
      table[i].generation = 1;
    }
    rt_state.foreign = (u64)table;
  }
  for (u64 number = 0; number < PRT_FOREIGN_MAX_REGIONS; ++number) {
    ForeignRegion *region = table + number;
    if ((region->flags & FOREIGN_LIVE) == 0) {
      region->base = base;
      region->length = length;
      region->flags = flags | FOREIGN_LIVE;
      return (1ull << 63) | (region->generation << 48) | (1ull << 47) | FOREIGN_ARENA_BITS | (number << 32);
    }
  }
  FAULT("VM error: too many foreign byte regions are registered\n");
  return 0;
}

/* Test only (`__pstext_foreign_test_region`): a mapping of `length` bytes, byte i holding 'a' + i % 26, registered. */
EXPORT u64 rt_foreign_test_region(u64 length, u64 readOnly) {
  if (length == 0) {
    return 0;
  }
  u8 *memory = (u8 *)mapBytes(length);
  if (memory == 0) {
    FAULT("VM error: no memory for a foreign byte region\n");
  }
  for (u64 i = 0; i < length; ++i) {
    memory[i] = (u8)('a' + i % 26);
  }
  return foreignRegister((u64)memory, length, FOREIGN_OWNED | (readOnly != 0 ? FOREIGN_READ_ONLY : 0));
}

/* The view a C++ object's member returned: a read-only region over `length` bytes at `base` that the object at `owner`
   holds. The same view of the same owner answers one region. A view past the i32 count of a StringView is a fault. */
EXPORT u64 rt_foreign_view(u64 owner, u64 base, u64 length) {
  if (length > 0x7FFFFFFFull) {
    FAULT("VM error: foreign byte region is too large\n");
  }
  if (length == 0) {
    return 0;
  }
  ForeignRegion *table = foreignTable();
  if (table != 0) {
    for (u64 number = 0; number < PRT_FOREIGN_MAX_REGIONS; ++number) {
      ForeignRegion *region = table + number;
      if ((region->flags & FOREIGN_LIVE) != 0 && region->owner == owner && region->base == base &&
          region->length == length) {
        return (1ull << 63) | (region->generation << 48) | (1ull << 47) | FOREIGN_ARENA_BITS | (number << 32);
      }
    }
  }
  const u64 address = foreignRegister(base, length, FOREIGN_READ_ONLY);
  foreignRegionOf(address)->owner = owner;
  return address;
}

static void foreignEndRegion(ForeignRegion *region) {
  if ((region->flags & FOREIGN_OWNED) != 0) {
    munmap((void *)region->base, region->length);
  }
  region->flags = 0;
  region->base = 0;
  region->length = 0;
  region->owner = 0;
  region->generation = (region->generation + 1) & 0x7FFF;
  if (region->generation == 0) {
    region->generation = 1;
  }
}

/* Ends every region of the C++ object at `owner` (the Destroy of its handle): their addresses fault from now on. */
EXPORT u64 rt_foreign_release(u64 owner) {
  ForeignRegion *table = foreignTable();
  if (table == 0 || owner == 0) {
    return 0;
  }
  for (u64 number = 0; number < PRT_FOREIGN_MAX_REGIONS; ++number) {
    ForeignRegion *region = table + number;
    if ((region->flags & FOREIGN_LIVE) != 0 && region->owner == owner) {
      foreignEndRegion(region);
    }
  }
  return 0;
}

/* Ends a region: its addresses fault from now on. Address 0 does nothing. */
EXPORT u64 rt_foreign_test_release(u64 address) {
  if (address == 0) {
    return 0;
  }
  if ((address >> 63) == 0) {
    FAULT("VM error: invalid foreign byte region release address\n");
  }
  ForeignRegion *region = foreignRegionOf(address);
  if ((address & 0xFFFFFFFFull) != 0) {
    FAULT("VM error: invalid foreign byte region release address\n");
  }
  foreignEndRegion(region);
  return 0;
}

/* The size of the text block at `address` (its total less the header), 0 for the null block and for an address that is
   not a text block (a slot block, a free block, anything else). A block of a string arena counts too. */
static u64 textBlockBytes(u64 address) {
  if (address == 0 || (address >> 63) != 0) {
    return 0;
  }
  const u64 *block = (const u64 *)address - 2;
  const u64 magic = block[0];
  if (magic != PRT_HEAP_HEADER_MAGIC_BYTES && magic != PRT_HEAP_HEADER_MAGIC_POOLED_BYTES &&
      magic != PRT_HEAP_HEADER_MAGIC_ARENA) {
    return 0;
  }
  return block[1] - PRT_SLOT_BYTES;
}

EXPORT u64 rt_text_block(u64 address) {
  return textBlockBytes(address);
}

/* A text block freed: the statistics give its bytes back (a null address, a free block, an address that is not a text
   block and a block of a string arena, whose end gives its bytes back, count nothing), then the heap frees it, ignoring
   or faulting on it as before. */
EXPORT u64 rt_text_free(u64 address) {
#if PRT_STATS
  const u64 block = textBlockBytes(address);
  if (block != 0 && ((const u64 *)address)[-2] != PRT_HEAP_HEADER_MAGIC_ARENA) {
    COUNT(held, 0 - block);
    if (block > PRT_LARGE_THRESHOLD) {
      COUNT(largeBlocks, ~0ull);
      COUNT(largeBytes, 0 - block);
    }
  }
#endif
  return rt_heap_free(address);
}

/* The string heap statistic number `which` (0 pool chunks, 1 bytes in use, 2 bytes of freed pool blocks, 3 large blocks,
   4 large bytes, 5 blocks handed out, 6 open arenas, 7 text bytes in open arenas, 8 live slot blocks); the others fault.
   The counters are 0 in a module that does not count. */
EXPORT u64 rt_text_stat(u64 which) {
  switch (which) {
  case 0:
    return rt_state.chunks;
  case 1:
    return rt_state.held;
  case 2:
    return rt_state.freeBytes;
  case 3:
    return rt_state.largeBlocks;
  case 4:
    return rt_state.largeBytes;
  case 5:
    return rt_state.allocations;
  case 6:
    return rt_state.arenaDepth;
  case 7:
    return rt_state.arenaBytes;
  case 8:
    return rt_state.slotBlocks;
  default:
    FAULT("string heap statistic is not available on the native backend\n");
    return 0;
  }
}

/* The string memory limit in bytes (0 for none). */
EXPORT u64 rt_text_limit(u64 limit) {
  rt_state.limit = limit;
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
  if ((address >> 63) != 0) {
    FAULT("VM error: invalid heap realloc address: a foreign byte region is not a heap block\n");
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
