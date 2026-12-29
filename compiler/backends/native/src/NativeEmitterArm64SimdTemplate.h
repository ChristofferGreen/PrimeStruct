#pragma once

#include "primec/ir/Ir.h"
#include "runtime/PrimeRtLayout.h"

#include <cstddef>
#include <string>
#include <vector>

namespace primec {
struct SsaModule;
}

namespace primec::native_emitter {

class Arm64Emitter;

// Layout of the lazily-allocated SIMD byte-allocation bounds table (64 KiB payload)
// stored in `RtState::reserved` (offset PRT_STATE_BYTES + 32):
//   slot 0 (offset  0): u64 high-water entry count, u64 reserved (0)
//   slots 1..4 (offsets 16..79): 4-slot MRU cache of (u64 base, u64 requestedSize) pairs
//   slots 5..4095 (offsets 80..65535): main table of (u64 base, u64 requestedSize) pairs
inline constexpr uint32_t SimdAllocTableStateOffset = PRT_STATE_BYTES + 32;
inline constexpr uint64_t SimdAllocTableSlots = 4096;
inline constexpr uint64_t SimdAllocTableSlotBytes = 16;
inline constexpr uint64_t SimdAllocTableMruSlots = 4;
inline constexpr uint64_t SimdAllocTableMruOffset = SimdAllocTableSlotBytes;
inline constexpr uint64_t SimdAllocTableFirstEntrySlot = 1 + SimdAllocTableMruSlots;
inline constexpr uint64_t SimdAllocTableEntriesOffset =
    SimdAllocTableFirstEntrySlot * SimdAllocTableSlotBytes;
inline constexpr uint64_t SimdAllocTableMaxEntries =
    SimdAllocTableSlots - SimdAllocTableFirstEntrySlot;

bool arm64ModuleUsesSimdMemory(const IrModule &module);

bool emitArm64SimdAllocBytesTracked(Arm64Emitter &emitter);
bool emitArm64SimdFreeTracked(Arm64Emitter &emitter);
bool emitArm64SimdReallocTracked(Arm64Emitter &emitter);

bool emitArm64SimdTemplateOp(Arm64Emitter &emitter,
                             const IrInstruction &inst,
                             bool simdMemoryTracked,
                             std::string &error);

bool tryEmitArm64SimdTemplateHook(Arm64Emitter &emitter,
                                  const IrInstruction &inst,
                                  bool simdMemoryTracked,
                                  bool &handled,
                                  std::string &error);

bool arm64SimdPrologue(Arm64Emitter &emitter,
                       const IrModule &module,
                       const SsaModule *ssa,
                       size_t functionIndex,
                       bool isEntryFunction,
                       std::vector<size_t> &instOffsetsOut,
                       bool &handled,
                       std::string &error);

} // namespace primec::native_emitter
