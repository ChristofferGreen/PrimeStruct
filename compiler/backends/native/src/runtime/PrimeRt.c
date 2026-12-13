/* The native runtime: the heap routines of an arm64 executable the emitter writes (`--emit=native`), as C with a C
   ABI. scripts/codegen/generate_native_runtime_blob.py compiles this file for arm64 (position independent, no
   libraries, no floating point registers) into the machine code the emitter copies into the executable.
   The only things it reaches outside itself are the symbols listed in IMPORTS of the generator (the emitter binds
   them to libSystem) and `rt_state`, the allocator state in the data segment of the executable.

   The routines keep the layout of the allocator the emitter used to write by hand (PrimeRtLayout.h): a block has a
   16-byte header (a magic word, then its total bytes, header included); a block of up to PRT_POOL_MAX_SLOTS slots,
   header included, is rounded up to a size class and carved from 256 KiB chunks, a larger block has a mapping of its
   own. PRT_STATS counts the string heap's statistics (live slot blocks, bytes on the free lists, chunks mapped). */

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
IMPORT long write(int descriptor, const void *bytes, u64 length);
IMPORT void _exit(int code);

typedef struct RtState {
  u64 cursor;
  u64 end;
  u64 freeHeads[PRT_POOL_CLASS_COUNT];
  u8 other[PRT_STAT_OFFSET - PRT_STATE_BYTES];
  u64 limit;
  u64 held;
  u64 allocations;
  u64 largeBlocks;
  u64 largeBytes;
  u64 chunks;
  u64 slotBlocks;
  u64 freeBytes;
} RtState;

_Static_assert(__builtin_offsetof(RtState, other) == PRT_STATE_BYTES,
               "the state ends where the other state starts");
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
  u64 *block = (u64 *)rt_state.freeHeads[index];
  if (block != 0) {
    /* Reuse the class's first free block: unlink it (the link is its first slot) and zero its slots. */
    COUNT(freeBytes, -classBytes);
    rt_state.freeHeads[index] = block[2];
    u64 *payload = block + 2;
    for (u64 i = 0; i < (classSlots - 1) * 2; ++i) {
      payload[i] = 0;
    }
  } else {
    if (rt_state.cursor + classBytes > rt_state.end ||
        rt_state.cursor + classBytes < rt_state.cursor) {
      u64 *chunk = mapBytes(PRT_POOL_CHUNK_BYTES);
      if (chunk == 0) {
        return 0;
      }
      rt_state.cursor = (u64)chunk;
      rt_state.end = (u64)chunk + PRT_POOL_CHUNK_BYTES;
      COUNT(chunks, 1);
    }
    block = (u64 *)rt_state.cursor;
    rt_state.cursor += classBytes;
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
    block[2] = rt_state.freeHeads[index];
    rt_state.freeHeads[index] = (u64)block;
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
