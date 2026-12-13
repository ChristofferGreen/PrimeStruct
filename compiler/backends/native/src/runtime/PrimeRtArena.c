/* The native runtime: the string arenas of an arm64 executable the emitter writes (`--emit=native`), as C with a C ABI,
   compiled by scripts/codegen/generate_native_runtime_blob.py like PrimeRt.c.

   While an arena is open every text block comes from a bump region of the innermost arena instead of the pool, and
   ending the arena gives all of its blocks back at once. The regions are mapped from the system; the allocator state
   holds the innermost arena (its first region is its record, which links to the enclosing arena) and the list of
   regions free to reuse (ArenaFields, in the state of the running thread: a threaded module gives every thread arenas
   of its own, as the VM gives every task thread a text heap of its own).

   A block of an arena has its own header magic (PRT_HEAP_HEADER_MAGIC_ARENA): freeing it does nothing. Ending the arena
   writes the free magic into every block it made and takes all access away from its regions (`mprotect` with no
   access), so text used after its arena ended is a fault: a read, a write or a free of it stops the program with the
   VM's text for a byte address outside any live region (exit code 3), instead of reading or corrupting what a later
   arena wrote there. A region of the standard size stays mapped, protected, on the free list; the next arena that takes
   it gives its access back first (a use of the old text after that sees the new arena's text, as the VM's recycled
   chunks do). A larger region, made for one block that did not fit, is unmapped, so a loop of arenas with large text
   runs in bounded memory; a use of such text faults the same way. The handler that reports the fault (`SIGBUS` and
   `SIGSEGV`) is installed when a region is first mapped. */

#include "PrimeRtState.h"

#define PROT_NONE 0
#define SIGNAL_BUS 10
#define SIGNAL_SEGV 11

IMPORT int mprotect(void *address, u64 length, int protection);

/* The system's `struct sigaction`: the handler, the mask and the flags. */
typedef struct SignalAction {
  void (*handler)(int);
  unsigned mask;
  int flags;
} SignalAction;

IMPORT int sigaction(int signal, const SignalAction *action, SignalAction *previous);

/* A region of an arena starts with this header; the first one (the arena's record) also holds the arena's state. The
   blocks follow the header, each with the pool's block header (a magic word, then its size) and 16-byte aligned. */
typedef struct Region {
  u64 next;   /* the older region of the arena (0 for the first) */
  u64 bytes;  /* the region's size */
  u64 used;   /* where its blocks end, set when the arena moves on or ends */
  u64 parent; /* record: the enclosing arena */
  u64 bump;   /* record: the next free byte of the newest region */
  u64 end;    /* record: the end of the newest region */
  u64 newest; /* record: the newest region */
  u64 dirty;  /* a used-before region: its blocks are zeroed when handed out */
} Region;

_Static_assert(sizeof(Region) == PRT_ARENA_HEADER_BYTES, "a region header is as big as the layout says");

#if PRT_THREADED
/* The innermost arena of the running thread, for the text allocation of the emitter (it keeps the arena in the state of
   each thread). 0 when none is open. */
EXPORT u64 rt_arena_current(void) { return arenaFields()->current; }
#endif

/* A free standard region with its access given back (its link is read after), or 0. */
static Region *takeFreeRegion(ArenaFields *fields) {
  Region *region = (Region *)fields->freeRegions;
  if (region != 0) {
    mprotect(region, PRT_ARENA_REGION_BYTES, PROT_READ_WRITE);
    fields->freeRegions = region->next;
  }
  return region;
}

/* Reports text used after its arena ended, as the VM does. */
static void faultHandler(int signal) {
  (void)signal;
  FAULT("VM error: invalid byte address in IR\n");
}

static void installFaultHandler(void) {
  SignalAction action;
  action.handler = faultHandler;
  action.mask = 0;
  action.flags = 0;
  sigaction(SIGNAL_BUS, &action, 0);
  sigaction(SIGNAL_SEGV, &action, 0);
}

/* A region (a free one, or a new mapping) becomes the innermost arena's record. */
EXPORT void rt_arena_begin(void) {
  ArenaFields *fields = arenaFields();
  u64 dirty = 1;
  Region *region = takeFreeRegion(fields);
  if (region == 0) {
    region = (Region *)mapBytes(PRT_ARENA_REGION_BYTES);
    if (region == 0) {
      FAULT("string arena could not be made: out of memory\n");
    }
    installFaultHandler();
    dirty = 0;
  }
  region->parent = fields->current;
  region->next = 0;
  region->used = 0;
  region->bytes = PRT_ARENA_REGION_BYTES;
  region->bump = (u64)region + PRT_ARENA_HEADER_BYTES;
  region->end = (u64)region + PRT_ARENA_REGION_BYTES;
  region->newest = (u64)region;
  region->dirty = dirty;
  fields->current = (u64)region;
  COUNT(arenaDepth, 1);
}

/* Every block of the innermost arena becomes free, its standard regions go on the free list, larger ones are
   unmapped. */
EXPORT void rt_arena_end(void) {
  ArenaFields *fields = arenaFields();
  Region *record = (Region *)fields->current;
  if (record == 0) {
    FAULT("string arena ended without one being open\n");
  }
  fields->current = record->parent;
  Region *region = (Region *)record->newest;
  region->used = record->bump;
#if PRT_STATS
  u64 held = 0;       /* the text bytes the blocks held */
  u64 largeBlocks = 0; /* the blocks above the large threshold */
  u64 largeBytes = 0;  /* and their bytes */
#endif
  while (region != 0) {
    Region *older = (Region *)region->next;
    const u64 used = region->used;
    u64 block = (u64)region + PRT_ARENA_HEADER_BYTES;
    while (block < used) {
      const u64 bytes = ((u64 *)block)[1];
      ((u64 *)block)[0] = PRT_HEAP_HEADER_MAGIC_FREE;
#if PRT_STATS
      const u64 text = bytes - PRT_SLOT_BYTES;
      held += text;
      if (text > PRT_LARGE_THRESHOLD) {
        largeBlocks += 1;
        largeBytes += text;
      }
#endif
      block += (bytes + PRT_SLOT_BYTES - 1) & ~(u64)(PRT_SLOT_BYTES - 1);
    }
    if (region->bytes != PRT_ARENA_REGION_BYTES) {
      munmap(region, region->bytes);
    } else {
      region->next = fields->freeRegions;
      fields->freeRegions = (u64)region;
      /* Text of the arena used from here on faults. */
      mprotect(region, PRT_ARENA_REGION_BYTES, PROT_NONE);
    }
    region = older;
  }
  COUNT(held, -held);
  COUNT(arenaBytes, -held);
  COUNT(largeBlocks, -largeBlocks);
  COUNT(largeBytes, -largeBytes);
  COUNT(arenaDepth, -1);
}

/* `slots` text slots (at least 1) from the innermost arena, zeroed when the region was used before; `textBytes` is the
   text size, which the statistics count. 0 when no region can be mapped. Returns the address after the 16-byte header
   of the block. */
EXPORT u64 rt_arena_alloc(u64 unused, u64 slots, u64 textBytes) {
  (void)unused;
  (void)textBytes;
  ArenaFields *fields = arenaFields();
  Region *record = (Region *)fields->current;
  const u64 blockBytes = slots * PRT_SLOT_BYTES + PRT_SLOT_BYTES; /* the header included */
  u64 block = record->bump;
  if (block + blockBytes > record->end) {
    /* The newest region is full: a free standard region, or a new mapping (as large as the block needs). */
    const u64 needed = blockBytes + PRT_ARENA_HEADER_BYTES;
    u64 size = PRT_ARENA_REGION_BYTES;
    u64 dirty = 0;
    Region *region = 0;
    if (needed > size) {
      size = needed;
    } else {
      region = takeFreeRegion(fields);
      dirty = 1;
    }
    if (region == 0) {
      region = (Region *)mapBytes(size);
      if (region == 0) {
        return 0;
      }
      dirty = 0;
    }
    Region *newest = (Region *)record->newest;
    newest->used = record->bump;
    region->next = (u64)newest;
    region->bytes = size;
    region->dirty = dirty;
    region->used = 0;
    record->newest = (u64)region;
    record->end = (u64)region + size;
    block = (u64)region + PRT_ARENA_HEADER_BYTES;
  }
  record->bump = block + blockBytes;
  ((u64 *)block)[0] = PRT_HEAP_HEADER_MAGIC_ARENA;
  ((u64 *)block)[1] = blockBytes;
  u64 *payload = (u64 *)(block + PRT_SLOT_BYTES);
  if (((Region *)record->newest)->dirty != 0) {
    for (u64 i = 0; i < slots * 2; ++i) {
      payload[i] = 0;
    }
  }
  COUNT(arenaBytes, textBytes);
  return (u64)payload;
}
