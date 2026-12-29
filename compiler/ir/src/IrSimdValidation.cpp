#include "IrSimdValidation.h"

#include "primec/ir/IrSimd.h"

namespace primec {
namespace {

bool failSimdInstruction(size_t functionIndex,
                         const IrFunction &function,
                         size_t instructionIndex,
                         const std::string &message,
                         std::string &error) {
  error = "function " + std::to_string(functionIndex) + " (" + function.name + ") instruction " +
          std::to_string(instructionIndex) + ": " + message;
  return false;
}

} // namespace

bool validateSimdInstruction(size_t functionIndex,
                             const IrFunction &function,
                             size_t instructionIndex,
                             const IrInstruction &inst,
                             IrValidationTarget target,
                             std::string &error) {
  if (!isSimdOpcode(inst.op)) {
    return true;
  }
  if (target != IrValidationTarget::Any && target != IrValidationTarget::Serialized &&
      target != IrValidationTarget::Vm && target != IrValidationTarget::OptCpp &&
      target != IrValidationTarget::Native && target != IrValidationTarget::Wasm &&
      target != IrValidationTarget::WasmBrowser) {
    return failSimdInstruction(functionIndex,
                               function,
                               instructionIndex,
                               "SIMD opcodes are not yet supported by this backend target",
                               error);
  }
  switch (inst.op) {
  case IrOpcode::SimdSplat:
  case IrOpcode::SimdSelect: {
    SimdLaneType laneType = SimdLaneType::F32x4;
    if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
      return failSimdInstruction(functionIndex,
                                 function,
                                 instructionIndex,
                                 "invalid SIMD lane type immediate",
                                 error);
    }
    return true;
  }
  case IrOpcode::SimdExtractLane:
  case IrOpcode::SimdReplaceLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(inst.imm, decoded)) {
      return failSimdInstruction(functionIndex,
                                 function,
                                 instructionIndex,
                                 "invalid SIMD lane index immediate",
                                 error);
    }
    return true;
  }
  case IrOpcode::SimdLoad:
  case IrOpcode::SimdStore: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(inst.imm, decoded)) {
      return failSimdInstruction(functionIndex,
                                 function,
                                 instructionIndex,
                                 "invalid SIMD memory immediate",
                                 error);
    }
    return true;
  }
  case IrOpcode::SimdUnary: {
    SimdOpImm<SimdUnaryOp> decoded{};
    if (!unpackSimdUnaryImm(inst.imm, decoded)) {
      return failSimdInstruction(functionIndex,
                                 function,
                                 instructionIndex,
                                 "invalid SIMD unary immediate",
                                 error);
    }
    return true;
  }
  case IrOpcode::SimdBinary: {
    SimdOpImm<SimdBinaryOp> decoded{};
    if (!unpackSimdBinaryImm(inst.imm, decoded)) {
      return failSimdInstruction(functionIndex,
                                 function,
                                 instructionIndex,
                                 "invalid SIMD binary immediate",
                                 error);
    }
    return true;
  }
  case IrOpcode::SimdTernary: {
    SimdOpImm<SimdTernaryOp> decoded{};
    if (!unpackSimdTernaryImm(inst.imm, decoded)) {
      return failSimdInstruction(functionIndex,
                                 function,
                                 instructionIndex,
                                 "invalid SIMD ternary immediate",
                                 error);
    }
    return true;
  }
  case IrOpcode::SimdCmp: {
    SimdOpImm<SimdCmpOp> decoded{};
    if (!unpackSimdCmpImm(inst.imm, decoded)) {
      return failSimdInstruction(functionIndex,
                                 function,
                                 instructionIndex,
                                 "invalid SIMD compare immediate",
                                 error);
    }
    return true;
  }
  case IrOpcode::SimdShuffle:
    // Every 64-bit value encodes 16 valid 4-bit byte indices (0..15).
    return true;
  default:
    return true;
  }
}

bool validateSimdFunction(size_t functionIndex,
                          const IrFunction &function,
                          IrValidationTarget target,
                          std::string &error) {
  for (size_t instructionIndex = 0; instructionIndex < function.instructions.size();
       ++instructionIndex) {
    if (!validateSimdInstruction(
            functionIndex, function, instructionIndex, function.instructions[instructionIndex], target, error)) {
      return false;
    }
  }
  return true;
}

} // namespace primec
