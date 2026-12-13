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

#define PRT_SLOT_BYTES 16
#define PRT_POOL_MAX_SLOTS 2048
#define PRT_POOL_CHUNK_BYTES (256 * 1024)
#define PRT_POOL_CLASS_COUNT 39

/* The allocator state: the chunk cursor and end, then one free-list head per size class. */
#define PRT_STATE_BYTES (16 + 8 * PRT_POOL_CLASS_COUNT)
/* The string heap's counters follow the state, the lock and the wait state (NativeEmitterInternalsArm64Encodings.h). */
#define PRT_STAT_OFFSET (PRT_STATE_BYTES + 192)
#define PRT_STAT_CHUNKS_OFFSET (PRT_STAT_OFFSET + 40)
#define PRT_STAT_SLOT_BLOCKS_OFFSET (PRT_STAT_OFFSET + 48)
#define PRT_STAT_FREE_BYTES_OFFSET (PRT_STAT_OFFSET + 56)

/* The exit code of a heap fault (a double free, a realloc of a freed block), as the VM's heap faults. */
#define PRT_FAULT_EXIT_CODE 3

#endif
