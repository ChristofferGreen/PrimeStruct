#pragma once

#include "VmFastKernelProgram.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/ssa/SsaModule.h"
#include "primec/runtime/VmExecutionKernel.h"

#include <cstdint>
#include <string>
#include <vector>

namespace primec::vm_detail {

inline bool isSimdSsaType(SsaType type) {
  return type == SsaType::F32x4 || type == SsaType::I32x4 || type == SsaType::I16x8 ||
         type == SsaType::U8x16;
}

// Separate 128-bit virtual register table for SIMD SSA values, so scalar `locals` stay 64-bit
// and non-SIMD functions pay zero allocation or copy overhead.
struct SimdSsaSlots {
  bool hasSimd = false;
  std::vector<uint32_t> reg;
  uint32_t nextSlot = 0;
  uint32_t scratchSlot = UINT32_MAX;

  uint32_t ensureScratch();
};

// Scans `fn` and assigns distinct `Simd128` register slots for every SIMD SSA value.
// Returns false if an unsupported SIMD ABI boundary (entry parameter or return value) is present.
bool assignSimdSsaSlots(const SsaFunction &fn, SimdSsaSlots &slots);

// True if `edge` carries any SIMD block parameter needing a copy.
bool hasSimdEdgeCopies(const SsaFunction &fn,
                       const SsaBranchTarget &edge,
                       const SimdSsaSlots &slots);

// Emits cycle-safe parallel copies for any SIMD block arguments on `edge`.
bool emitSimdParallelEdgeCopies(const SsaFunction &fn,
                                const SsaBranchTarget &edge,
                                SimdSsaSlots &slots,
                                FastFunction &out);

// Emits a `FastOpSsaSimdCopy` if `src != dst`.
void emitSsaSimdCopy(uint32_t src, uint32_t dst, FastFunction &out);

// Lowers one SIMD SSA instruction (`isSimdOpcode(inst.op)`) into `FastOpSsaSimd` + `FastSimdDesc`.
bool emitSsaSimdInstruction(const SsaFunction &fn,
                            const SsaInstruction &inst,
                            const std::vector<uint32_t> &scalarReg,
                            const SimdSsaSlots &slots,
                            FastFunction &out);

// Executes a single decoded `FastSimdDesc` using `IrSimdSemantics.h` and `VmKernelHost`.
bool executeFastSimdOp(const FastSimdDesc &desc,
                       uint64_t *locals,
                       Simd128 *simdLocals,
                       VmKernelHost &host,
                       std::vector<uint64_t> &noLocals,
                       std::string &error);

// Updates the SIMD local frame pointer when entering a callee (no-op for non-SIMD callees).
inline void enterFastSimdFrame(std::vector<Simd128> &arena,
                               size_t &base,
                               Simd128 *&locals,
                               size_t callerCount,
                               size_t calleeCount) {
  if (calleeCount == 0) {
    return;
  }
  base += callerCount;
  if (arena.size() < base + calleeCount) {
    arena.resize(base + calleeCount, Simd128{});
  }
  std::fill_n(arena.data() + base, calleeCount, Simd128{});
  locals = arena.data() + base;
}

} // namespace primec::vm_detail
