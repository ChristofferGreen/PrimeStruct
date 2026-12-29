#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

// Minimal label/block emitter seam over a function's linear instruction stream.
// Backed directly by IrFunction / std::vector<IrInstruction> with zero overhead
// so lowerer passes stop indexing instructions[...] or calling back()/pop_back() directly.
struct IrLowererFunctionEmitter {
  std::vector<IrInstruction> &instructions;

  explicit IrLowererFunctionEmitter(std::vector<IrInstruction> &target) : instructions(target) {}
  explicit IrLowererFunctionEmitter(IrFunction &function) : instructions(function.instructions) {}

  [[nodiscard]] size_t currentPosition() const { return instructions.size(); }
  [[nodiscard]] bool isEmpty() const { return instructions.empty(); }

  void emit(IrOpcode op, uint64_t imm = 0) { instructions.push_back({op, imm}); }
  void emit(const IrInstruction &inst) {
    instructions.push_back(inst);
  }

  [[nodiscard]] bool hasJumpTo(uint64_t target) const {
    for (const IrInstruction &inst : instructions) {
      if ((inst.op == IrOpcode::Jump || inst.op == IrOpcode::JumpIfZero) && inst.imm == target) {
        return true;
      }
    }
    return false;
  }

  [[nodiscard]] size_t emitJumpPlaceholder(IrOpcode op) {
    const size_t index = instructions.size();
    instructions.push_back({op, 0});
    return index;
  }

  void patchJump(size_t index, uint64_t target) { instructions[index].imm = target; }

  void patchJumpToHere(size_t index) {
    instructions[index].imm = static_cast<uint64_t>(instructions.size());
  }

  [[nodiscard]] const IrInstruction &at(size_t index) const { return instructions[index]; }

  [[nodiscard]] std::optional<IrOpcode> lastOpcode() const {
    if (instructions.empty()) {
      return std::nullopt;
    }
    return instructions.back().op;
  }

  [[nodiscard]] std::optional<IrInstruction> takeTrailingJumpIfMatches(IrOpcode op,
                                                                       size_t expectedIndex) {
    if (instructions.empty() || instructions.back().op != op ||
        expectedIndex + 1 != instructions.size()) {
      return std::nullopt;
    }
    const IrInstruction jump = instructions.back();
    instructions.pop_back();
    return jump;
  }

  void setDebugId(size_t index, uint32_t debugId) { instructions[index].debugId = debugId; }

  void rewriteReturnExitsToJump(size_t bodyStart, uint64_t target) {
    for (size_t i = bodyStart; i < instructions.size(); ++i) {
      IrInstruction &inst = instructions[i];
      if (inst.op == IrOpcode::ReturnI32 || inst.op == IrOpcode::ReturnI64) {
        inst = {IrOpcode::Jump, target};
      }
    }
  }
};

inline void patchJumpTarget(std::vector<IrInstruction> &instructions, size_t index, uint64_t target) {
  IrLowererFunctionEmitter(instructions).patchJump(index, target);
}

inline void patchJumpTarget(IrFunction &function, size_t index, uint64_t target) {
  IrLowererFunctionEmitter(function).patchJump(index, target);
}

inline void patchJumpToHere(std::vector<IrInstruction> &instructions, size_t index) {
  IrLowererFunctionEmitter(instructions).patchJumpToHere(index);
}

inline void patchJumpToHere(IrFunction &function, size_t index) {
  IrLowererFunctionEmitter(function).patchJumpToHere(index);
}

[[nodiscard]] inline const IrInstruction &instructionAt(const IrFunction &function, size_t index) {
  return function.instructions[index];
}

[[nodiscard]] inline const IrInstruction &instructionAt(
    const std::vector<IrInstruction> &instructions,
    size_t index) {
  return instructions[index];
}

[[nodiscard]] inline size_t emittedInstructionCount(const IrFunction &function) {
  return function.instructions.size();
}

[[nodiscard]] inline size_t
emittedInstructionCount(const std::vector<IrInstruction> &instructions) {
  return instructions.size();
}

} // namespace primec::ir_lowerer
