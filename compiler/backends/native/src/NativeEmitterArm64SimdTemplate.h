#pragma once

#include "primec/ir/Ir.h"

#include <cstddef>
#include <string>
#include <vector>

namespace primec {
struct SsaModule;
}

namespace primec::native_emitter {

class Arm64Emitter;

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
