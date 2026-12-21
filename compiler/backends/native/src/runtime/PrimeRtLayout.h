#ifndef PRIMESTRUCT_NATIVE_RUNTIME_LAYOUT_H
#define PRIMESTRUCT_NATIVE_RUNTIME_LAYOUT_H

/* The layout the native runtime (PrimeRt.c) and the arm64 emitter agree on: the header words of heap blocks and the
   allocator state in the data segment of an executable. Plain C, so both a C translation unit and the C++ emitter
   include it; the emitter checks its own constants against it. */

#define PRT_HEAP_HEADER_MAGIC 0x5053484541503031ull
#define PRT_HEAP_HEADER_MAGIC_BYTES 0x5053484541503032ull
#define PRT_HEAP_HEADER_MAGIC_POOLED 0x5053484541503033ull
#define PRT_HEAP_HEADER_MAGIC_POOLED_BYTES 0x5053484541503034ull
#define PRT_HEAP_HEADER_MAGIC_FREE 0x5053484541503046ull
/* A block of a string arena: freeing it does nothing, the arena's end gives it back. */
#define PRT_HEAP_HEADER_MAGIC_ARENA (PRT_HEAP_HEADER_MAGIC_BYTES + 4)

#define PRT_SLOT_BYTES 16
#define PRT_POOL_MAX_SLOTS 2048
#define PRT_POOL_CHUNK_BYTES (256 * 1024)
#define PRT_POOL_CLASS_COUNT 39

/* The allocator state: the chunk cursor and end, then one free-list head per size class. */
#define PRT_STATE_BYTES (16 + 8 * PRT_POOL_CLASS_COUNT)
/* A threaded module adds to every allocator state the head of the blocks other threads freed to it (a list linked
   through the first slot of each block) and the link of the state pool; the data segment's state then keeps the pool
   lock, the pthread key of the thread states, a reserved word and the head of the pool of states that ended. */
#define PRT_REMOTE_HEAD_OFFSET PRT_STATE_BYTES
#define PRT_POOL_LINK_OFFSET (PRT_STATE_BYTES + 8)
#define PRT_LOCK_OFFSET (PRT_STATE_BYTES + 16)
#define PRT_KEY_OFFSET (PRT_STATE_BYTES + 24)
#define PRT_POOL_HEAD_OFFSET (PRT_STATE_BYTES + 40)
#define PRT_RUNTIME_WORDS_END (PRT_STATE_BYTES + 48)
/* The wait state of locks and conditions follows: the sizes of a pthread_mutex_t and a pthread_cond_t of the system
   (the C library initializes them) and the words after them. */
#define PRT_SYNC_GATE_BYTES 64
#define PRT_SYNC_CONDITION_BYTES 48
#define PRT_SYNC_BYTES 144
/* The word of a task block (NativeEmitterInternalsArm64Encodings.h) a finished thread sets. */
#define PRT_TASK_DONE_OFFSET 32
/* A state of a spawned thread is a zeroed page; a chunk of a threaded module is aligned to its size and starts with
   the word that names the state that owns it. */
#define PRT_STATE_PAGE_BYTES 4096
#define PRT_CHUNK_SHIFT 18
#define PRT_CHUNK_HEADER_BYTES 16

/* The string heap's counters follow the state, the lock and the wait state (NativeEmitterInternalsArm64Encodings.h). */
#define PRT_STAT_OFFSET (PRT_STATE_BYTES + 192)
#define PRT_STAT_CHUNKS_OFFSET (PRT_STAT_OFFSET + 40)
#define PRT_STAT_SLOT_BLOCKS_OFFSET (PRT_STAT_OFFSET + 48)
#define PRT_STAT_FREE_BYTES_OFFSET (PRT_STAT_OFFSET + 56)
/* Then the string arenas that are open, the text bytes their blocks hold, the innermost arena (0 for none) and the list
   of arena regions that are free to reuse; the last two are in the state of every thread at the same offsets. */
#define PRT_STAT_ARENA_DEPTH_OFFSET (PRT_STAT_OFFSET + 64)
#define PRT_STAT_ARENA_BYTES_OFFSET (PRT_STAT_OFFSET + 72)
#define PRT_STAT_ARENA_CURRENT_OFFSET (PRT_STAT_OFFSET + 80)
#define PRT_STAT_ARENA_FREE_OFFSET (PRT_STAT_OFFSET + 88)
/* A module with foreign byte regions adds one word: the table of its registered regions, mapped on the
   first registration (0 before). */
#define PRT_STAT_FOREIGN_OFFSET (PRT_STAT_OFFSET + 96)

/* Foreign byte regions: the address of a region's first byte is the VM's (VmHeapCore::registerForeign): Tag (bit 63) |
   generation << 48 | ByteRegionBit (bit 47) | arena 63 << 41 | region number << 32 | byte offset. A byte access whose
   address has bit 63 set goes through rt_foreign_resolve, which answers the machine address or stops the program. */
#define PRT_FOREIGN_MAX_REGIONS 512
#define PRT_FOREIGN_ENTRY_BYTES 32
#define PRT_FOREIGN_TABLE_BYTES (PRT_FOREIGN_MAX_REGIONS * PRT_FOREIGN_ENTRY_BYTES)

/* The regions of a string arena: the standard size, and the header every region starts with. A text block above the
   large threshold counts as a large block in the statistics. */
#define PRT_ARENA_REGION_BYTES (256 * 1024)
#define PRT_ARENA_HEADER_BYTES 64
#define PRT_LARGE_THRESHOLD (64 * 1024)

/* The exit code of a heap fault (a double free, a realloc of a freed block), as the VM's heap faults. */
#define PRT_FAULT_EXIT_CODE 3

#endif
