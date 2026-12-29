#pragma once

#include <cstdint>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// The set of types an operand may have: one bit per SsaType.
using SsaTypeMask = uint16_t;

constexpr SsaTypeMask ssaMaskOf(SsaType type) {
  return static_cast<SsaTypeMask>(1u << static_cast<unsigned>(type));
}

// The integer types a value is tested, indexed or counted with: where PSIR reads a slot as "an integer" (a branch
// condition, a shift count, a file handle, a string index) and does not care which width the producer used.
constexpr SsaTypeMask SsaMaskIntLike = ssaMaskOf(SsaType::I32) | ssaMaskOf(SsaType::I64) |
                                       ssaMaskOf(SsaType::U64) | ssaMaskOf(SsaType::U8) |
                                       ssaMaskOf(SsaType::Bool);
// The 128-bit portable SIMD vector types.
constexpr SsaTypeMask SsaMaskSimd = ssaMaskOf(SsaType::F32x4) | ssaMaskOf(SsaType::I32x4) |
                                    ssaMaskOf(SsaType::I16x8) | ssaMaskOf(SsaType::U8x16);
// Every type a value can have.
constexpr SsaTypeMask SsaMaskAnyValue = SsaMaskIntLike | ssaMaskOf(SsaType::F32) |
                                        ssaMaskOf(SsaType::F64) | ssaMaskOf(SsaType::Ptr) |
                                        SsaMaskSimd;

constexpr bool ssaMaskHas(SsaTypeMask mask, SsaType type) {
  return (mask & ssaMaskOf(type)) != 0;
}

enum class SsaResultKind : uint8_t {
  // The instruction produces no value.
  None,
  // The result has exactly `SsaOpSignature::result`.
  Fixed,
  // The result type is chosen by whoever builds the instruction: PSIR does not say what a local or an indirect load
  // holds. Any type but Void.
  Free,
  // The result has the type of operand `SsaOpSignature::resultOperand` (the value a StoreIndirect leaves).
  SameAsOperand,
};

struct SsaOpSignature {
  // One mask per operand, in the order the operands were pushed on the PSIR stack.
  std::vector<SsaTypeMask> operands;
  SsaResultKind resultKind = SsaResultKind::None;
  SsaType result = SsaType::Void;
  uint32_t resultOperand = 0;
};

enum class SsaSignatureStatus : uint8_t {
  Ok,
  // An opcode with no instruction form: Dup and Pop (the operand stack is gone), the jumps, the returns and Trap (they
  // are terminators).
  NoInstructionForm,
  // The immediate names a function, host import or operand count that does not exist, so the signature is not known.
  BadImmediate,
};

// The operand and result types of the instruction `op` with immediate `imm` in `module`. Calls, task spawns and host
// calls take them from the callee; the others from the opcode.
SsaSignatureStatus
ssaOpSignature(const SsaModule &module, IrOpcode op, uint64_t imm, SsaOpSignature &out);

// The type of the value a host function takes or returns (`Void` for a kind without a value).
SsaType ssaTypeOfHostKind(IrHostValueKind kind);

} // namespace primec
