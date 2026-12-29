#pragma once

#include "NativeEmitterRegAlloc.h"
#include "primec/ir/Ir.h"

#include <cstdint>
#include <string>

namespace primec::native_emitter {

class Arm64Emitter;

// Register-mode NEON lowering for ARM64 register-allocated functions.
// Reads operands directly from their allocated registers/spill slots and writes results
// directly back without touching the x28 value stack.
bool emitArm64SimdRegOp(Arm64Emitter &emitter,
                        const IrInstruction &inst,
                        const RegAllocInstruction &planInst,
                        const RegAllocFunctionPlan &plan,
                        uint32_t spillBaseLocal,
                        std::string &error);

// 16-byte aligned frame load/store for a `Vec` register (slot offset = local * 16).
void emitArm64VecFrameLoad(Arm64Emitter &emitter, uint8_t vt, uint32_t local);
void emitArm64VecFrameStore(Arm64Emitter &emitter, uint8_t vt, uint32_t local);
void emitArm64VecCopy(Arm64Emitter &emitter, uint8_t vd, uint8_t vn);

} // namespace primec::native_emitter
