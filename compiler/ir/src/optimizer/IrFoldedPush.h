#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

#include "primec/ir/Ir.h"
#include "primec/ir/IrPureSemantics.h"

namespace primec::ir_opt {

inline bool isNanF32(uint64_t slot) {
  return std::isnan(std::bit_cast<float>(static_cast<uint32_t>(slot)));
}
inline bool isNanF64(uint64_t slot) {
  return std::isnan(std::bit_cast<double>(slot));
}

inline bool fitsInt32(uint64_t slot) {
  return static_cast<int64_t>(slot) == static_cast<int64_t>(static_cast<int32_t>(slot));
}

// The push that reproduces `result`, typed like the opcode's result so wasm's
// typed stack and the native emitter see the same kind of value as before.
// Refuses results that are not safe to bake in: an I32 result outside the
// 32-bit range (backends differ on overflow there) and NaNs (their bit
// pattern depends on the host that computed them).
inline bool foldedPush(IrOpcode op, uint64_t result, IrOpcode &pushOp, uint64_t &imm) {
  switch (op) {
  case IrOpcode::AddI32:
  case IrOpcode::SubI32:
  case IrOpcode::MulI32:
  case IrOpcode::DivI32:
  case IrOpcode::NegI32:
  case IrOpcode::ConvertI64ToI32:
  case IrOpcode::AndI32:
  case IrOpcode::OrI32:
  case IrOpcode::XorI32:
  case IrOpcode::ShlI32:
  case IrOpcode::ShrI32:
  case IrOpcode::ConvertF32ToI32:
  case IrOpcode::ConvertF64ToI32:
    if (!fitsInt32(result)) {
      return false;
    }
    pushOp = IrOpcode::PushI32;
    imm = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(result)));
    return true;
  case IrOpcode::AddI64:
  case IrOpcode::SubI64:
  case IrOpcode::MulI64:
  case IrOpcode::DivI64:
  case IrOpcode::DivU64:
  case IrOpcode::NegI64:
  case IrOpcode::AndI64:
  case IrOpcode::OrI64:
  case IrOpcode::XorI64:
  case IrOpcode::ShlI64:
  case IrOpcode::ShrI64:
  case IrOpcode::ShrU64:
  case IrOpcode::ConvertF32ToI64:
  case IrOpcode::ConvertF64ToI64:
  case IrOpcode::ConvertF32ToU64:
  case IrOpcode::ConvertF64ToU64:
    pushOp = IrOpcode::PushI64;
    imm = result;
    return true;
  case IrOpcode::AddF32:
  case IrOpcode::SubF32:
  case IrOpcode::MulF32:
  case IrOpcode::DivF32:
  case IrOpcode::NegF32:
  case IrOpcode::FmaF32:
  case IrOpcode::ConvertI32ToF32:
  case IrOpcode::ConvertI64ToF32:
  case IrOpcode::ConvertU64ToF32:
  case IrOpcode::ConvertF64ToF32:
    if (isNanF32(result)) {
      return false;
    }
    pushOp = IrOpcode::PushF32;
    imm = result;
    return true;
  case IrOpcode::AddF64:
  case IrOpcode::SubF64:
  case IrOpcode::MulF64:
  case IrOpcode::DivF64:
  case IrOpcode::NegF64:
  case IrOpcode::FmaF64:
  case IrOpcode::ConvertI32ToF64:
  case IrOpcode::ConvertI64ToF64:
  case IrOpcode::ConvertU64ToF64:
  case IrOpcode::ConvertF32ToF64:
    if (isNanF64(result)) {
      return false;
    }
    pushOp = IrOpcode::PushF64;
    imm = result;
    return true;
  default:
    break;
  }
  if (irPureOpcodeArity(op) == 2) {
    // The remaining binary opcodes are the comparisons: a 0/1 boolean.
    pushOp = IrOpcode::PushI32;
    imm = result;
    return true;
  }
  return false;
}

} // namespace primec::ir_opt
