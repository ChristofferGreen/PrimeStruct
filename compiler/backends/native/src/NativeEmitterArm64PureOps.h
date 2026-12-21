#pragma once

// The arm64 encoding of each pure numeric IR opcode (primec/ir/IrPureSemantics.h), in one place. Both the stack
// templates (NativeEmitterInternalsArm64Arithmetic.h) and the register-allocated emitter
// (NativeEmitterInternalsArm64RegAlloc.h) take the condition code of every comparison and the instruction word of
// every float operation and conversion from here, so a change to what an opcode computes is made once. Registers
// are arguments: the templates use x0/x1 and d0/d1, the register-allocated emitter whatever it assigned.

#include <cstdint>

#include "primec/ir/Ir.h"

namespace primec::native_emitter::arm64_pure {

// The ftype bit of a float instruction on d registers (s registers leave it clear).
constexpr uint32_t DoubleType = 1u << 22;

// A comparison opcode: the AArch64 condition field under which it is true, and whether it compares floats. An
// `fcmp` of an unordered pair (a NaN operand) sets NZCV to 0011, which the signed LT and LE conditions would read as
// true, so a float less-than is MI (0x4) and less-or-equal LS (0x9): every float comparison but `!=` is false on a
// NaN, as on the VM.
struct CompareKind {
  uint8_t cond = 0;
  bool isFloat = false;
  bool isF64 = false;
};

constexpr uint8_t CondEq = 0x0;
constexpr uint8_t CondNe = 0x1;
constexpr uint8_t CondHs = 0x2;
constexpr uint8_t CondLo = 0x3;
constexpr uint8_t CondMi = 0x4;
constexpr uint8_t CondHi = 0x8;
constexpr uint8_t CondLs = 0x9;
constexpr uint8_t CondGe = 0xA;
constexpr uint8_t CondLt = 0xB;
constexpr uint8_t CondGt = 0xC;
constexpr uint8_t CondLe = 0xD;

inline bool compareKind(IrOpcode op, CompareKind &kind) {
  kind = CompareKind{};
  switch (op) {
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpEqI64:
    kind.cond = CondEq;
    return true;
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpNeI64:
    kind.cond = CondNe;
    return true;
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLtI64:
    kind.cond = CondLt;
    return true;
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpLeI64:
    kind.cond = CondLe;
    return true;
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGtI64:
    kind.cond = CondGt;
    return true;
  case IrOpcode::CmpGeI32:
  case IrOpcode::CmpGeI64:
    kind.cond = CondGe;
    return true;
  case IrOpcode::CmpLtU64:
    kind.cond = CondLo;
    return true;
  case IrOpcode::CmpLeU64:
    kind.cond = CondLs;
    return true;
  case IrOpcode::CmpGtU64:
    kind.cond = CondHi;
    return true;
  case IrOpcode::CmpGeU64:
    kind.cond = CondHs;
    return true;
  case IrOpcode::CmpEqF32:
  case IrOpcode::CmpEqF64:
    kind.cond = CondEq;
    break;
  case IrOpcode::CmpNeF32:
  case IrOpcode::CmpNeF64:
    kind.cond = CondNe;
    break;
  case IrOpcode::CmpLtF32:
  case IrOpcode::CmpLtF64:
    kind.cond = CondMi;
    break;
  case IrOpcode::CmpLeF32:
  case IrOpcode::CmpLeF64:
    kind.cond = CondLs;
    break;
  case IrOpcode::CmpGtF32:
  case IrOpcode::CmpGtF64:
    kind.cond = CondGt;
    break;
  case IrOpcode::CmpGeF32:
  case IrOpcode::CmpGeF64:
    kind.cond = CondGe;
    break;
  default:
    return false;
  }
  kind.isFloat = true;
  kind.isF64 = op == IrOpcode::CmpEqF64 || op == IrOpcode::CmpNeF64 || op == IrOpcode::CmpLtF64 ||
               op == IrOpcode::CmpLeF64 || op == IrOpcode::CmpGtF64 || op == IrOpcode::CmpGeF64;
  return true;
}

inline uint32_t registerFields(uint8_t rd, uint8_t rn, uint8_t rm) {
  return (static_cast<uint32_t>(rm) << 16) | (static_cast<uint32_t>(rn) << 5) | rd;
}

inline bool isF64Opcode(IrOpcode op) {
  switch (op) {
  case IrOpcode::AddF64:
  case IrOpcode::SubF64:
  case IrOpcode::MulF64:
  case IrOpcode::DivF64:
  case IrOpcode::NegF64:
    return true;
  default:
    return false;
  }
}

// FADD, FSUB, FMUL or FDIV `rd, rn, rm` of the opcode's width.
inline uint32_t floatBinaryWord(IrOpcode op, uint8_t rd, uint8_t rn, uint8_t rm) {
  uint32_t base = 0x1E201800u; // FDIV
  if (op == IrOpcode::AddF32 || op == IrOpcode::AddF64) {
    base = 0x1E202800u;
  } else if (op == IrOpcode::SubF32 || op == IrOpcode::SubF64) {
    base = 0x1E203800u;
  } else if (op == IrOpcode::MulF32 || op == IrOpcode::MulF64) {
    base = 0x1E200800u;
  }
  return base | (isF64Opcode(op) ? DoubleType : 0u) | registerFields(rd, rn, rm);
}

// FNEG rd, rn.
inline uint32_t floatNegWord(bool isF64, uint8_t rd, uint8_t rn) {
  return 0x1E214000u | (isF64 ? DoubleType : 0u) | registerFields(rd, rn, 0);
}

// FCMP rn, rm; with `againstZero`, FCMP rn, #0.0.
inline uint32_t floatCompareWord(bool isF64, uint8_t rn, uint8_t rm, bool againstZero) {
  return (againstZero ? 0x1E202008u : 0x1E202000u) | (isF64 ? DoubleType : 0u) |
         registerFields(0, rn, againstZero ? 0 : rm);
}

// SCVTF or UCVTF `rd` (a float register), `rn` (x register): the whole 64-bit register converts, an i32 being
// sign-extended in its slot.
inline uint32_t intToFloatWord(IrOpcode op, uint8_t rd, uint8_t rn) {
  const bool isUnsigned = op == IrOpcode::ConvertU64ToF32 || op == IrOpcode::ConvertU64ToF64;
  const bool toF64 = op == IrOpcode::ConvertI32ToF64 || op == IrOpcode::ConvertI64ToF64 ||
                     op == IrOpcode::ConvertU64ToF64;
  return (isUnsigned ? 0x9E230000u : 0x9E220000u) | (toF64 ? DoubleType : 0u) |
         registerFields(rd, rn, 0);
}

// FCVTZS or FCVTZU `rd` (x register, or w for an i32 result), `rn` (a float register of the source width). They
// truncate toward zero, saturate at the destination's limits and map NaN to 0, the conversion rule of every backend
// (docs/spec/type-system.md, Numeric Conversions). An i32 result uses the 32-bit destination so it saturates at the
// i32 limits; the caller follows it with sextWord to give it the slot form of an i32.
inline bool floatToIntIsI32(IrOpcode op) {
  return op == IrOpcode::ConvertF32ToI32 || op == IrOpcode::ConvertF64ToI32;
}
inline bool floatToIntIsF64(IrOpcode op) {
  return op == IrOpcode::ConvertF64ToI32 || op == IrOpcode::ConvertF64ToI64 ||
         op == IrOpcode::ConvertF64ToU64;
}
inline uint32_t floatToIntWord(IrOpcode op, bool fromF64, uint8_t rd, uint8_t rn) {
  const bool isUnsigned = op == IrOpcode::ConvertF32ToU64 || op == IrOpcode::ConvertF64ToU64;
  const uint32_t base =
      floatToIntIsI32(op) ? 0x1E380000u : (isUnsigned ? 0x9E390000u : 0x9E380000u);
  return base | (fromF64 ? DoubleType : 0u) | registerFields(rd, rn, 0);
}

// FCVT between s and d registers: f32 to f64 and f64 to f32.
inline uint32_t floatToFloatWord(IrOpcode op, uint8_t rd, uint8_t rn) {
  return (op == IrOpcode::ConvertF32ToF64 ? 0x1E22C000u : 0x1E624000u) | registerFields(rd, rn, 0);
}

// SXTW rd, wn: the slot form of an i32 (ConvertI64ToI32).
inline uint32_t sextWord(uint8_t rd, uint8_t rn) {
  return 0x93407C00u | registerFields(rd, rn, 0);
}

// UXTB wd, wn: the slot form of a u8 (ConvertI64ToU8).
inline uint32_t zextByteWord(uint8_t rd, uint8_t rn) {
  return 0x53001C00u | registerFields(rd, rn, 0);
}

} // namespace primec::native_emitter::arm64_pure
