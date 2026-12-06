#include "primec/ir/IrInliner.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrOperandTable.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <sstream>
#include <vector>

namespace primec {
namespace {

bool isReturnOpcode(IrOpcode opcode) {
  return irOpcodeCategory(opcode) == IrOpCategory::Return;
}

bool hasCallOpcode(const IrFunction &function) {
  for (const auto &instruction : function.instructions) {
    if (instruction.op == IrOpcode::Call || instruction.op == IrOpcode::CallVoid ||
        instruction.op == IrOpcode::CallIndirect || instruction.op == IrOpcode::CallIndirectVoid ||
        instruction.op == IrOpcode::TaskSpawn) {
      return true;
    }
  }
  return false;
}

bool hasControlFlowOpcode(const IrFunction &function) {
  for (const auto &instruction : function.instructions) {
    if (instruction.op == IrOpcode::Jump || instruction.op == IrOpcode::JumpIfZero ||
        instruction.op == IrOpcode::Trap) {
      return true;
    }
  }
  return false;
}

bool hasNonTerminalReturn(const IrFunction &function) {
  for (size_t index = 0; index + 1 < function.instructions.size(); ++index) {
    if (isReturnOpcode(function.instructions[index].op)) {
      return true;
    }
  }
  return false;
}

bool isLeafInlineable(const IrFunction &function) {
  return !hasCallOpcode(function) && !hasControlFlowOpcode(function) &&
         !hasNonTerminalReturn(function) && !function.instructions.empty() &&
         isReturnOpcode(function.instructions.back().op);
}

uint64_t computeLocalCount(const IrFunction &function) {
  uint64_t count = 0;
  for (const auto &instruction : function.instructions) {
    if (irOperandClass(instruction.op) == IrOperandClass::Local) {
      const uint64_t required = instruction.imm == std::numeric_limits<uint64_t>::max()
                                    ? instruction.imm
                                    : instruction.imm + 1;
      count = std::max(count, required);
    }
  }
  return count;
}

bool appendInlinedCallee(const IrFunction &callee,
                         uint64_t localBase,
                         bool pushReturnValue,
                         std::vector<IrInstruction> &out,
                         std::string &error) {
  if (callee.instructions.empty()) {
    error = "IR inlining requires callee instructions";
    return false;
  }
  if (!isReturnOpcode(callee.instructions.back().op)) {
    error = "IR inlining requires callee to end with return";
    return false;
  }
  if (hasNonTerminalReturn(callee)) {
    error = "IR inlining requires callee return to be terminal";
    return false;
  }

  for (const auto &instruction : callee.instructions) {
    if (irOperandClass(instruction.op) == IrOperandClass::Local) {
      if (instruction.imm > (std::numeric_limits<uint64_t>::max() - localBase)) {
        error = "IR inlining local index overflow";
        return false;
      }
      IrInstruction shifted = instruction;
      shifted.imm = instruction.imm + localBase;
      out.push_back(shifted);
      continue;
    }
    if (instruction.op == IrOpcode::ReturnVoid) {
      if (pushReturnValue) {
        IrInstruction pushZero{};
        pushZero.op = IrOpcode::PushI32;
        pushZero.imm = 0;
        pushZero.debugId = instruction.debugId;
        out.push_back(pushZero);
      }
      continue;
    }
    if (instruction.op == IrOpcode::ReturnI32 || instruction.op == IrOpcode::ReturnI64 ||
        instruction.op == IrOpcode::ReturnF32 || instruction.op == IrOpcode::ReturnF64) {
      if (!pushReturnValue) {
        IrInstruction popValue{};
        popValue.op = IrOpcode::Pop;
        popValue.imm = 0;
        popValue.debugId = instruction.debugId;
        out.push_back(popValue);
      }
      continue;
    }
    out.push_back(instruction);
  }
  return true;
}

} // namespace

bool inlineIrModuleCalls(IrModule &module, std::string &error) {
  error.clear();
  if (module.functions.empty()) {
    return true;
  }

  const size_t functionCount = module.functions.size();
  std::vector<uint64_t> localCounts(functionCount, 0);
  std::vector<bool> leafInlineable(functionCount, false);
  for (size_t index = 0; index < functionCount; ++index) {
    const auto &function = module.functions[index];
    localCounts[index] = computeLocalCount(function);
    leafInlineable[index] = isLeafInlineable(function);
  }

  const size_t maxPasses = functionCount * 2 + 1;
  for (size_t pass = 0; pass < maxPasses; ++pass) {
    bool changedInPass = false;

    for (size_t functionIndex = 0; functionIndex < functionCount; ++functionIndex) {
      IrFunction &function = module.functions[functionIndex];
      std::vector<IrInstruction> rewritten;
      rewritten.reserve(function.instructions.size());
      uint64_t nextLocal = localCounts[functionIndex];
      bool changedFunction = false;

      // Jump targets are instruction indices, and inlining a callee shifts every
      // later instruction, so remember where each original instruction landed.
      std::vector<uint64_t> newIndex(function.instructions.size() + 1, 0);
      for (size_t instructionIndex = 0; instructionIndex < function.instructions.size();
           ++instructionIndex) {
        const auto &instruction = function.instructions[instructionIndex];
        newIndex[instructionIndex] = rewritten.size();
        if (instruction.op != IrOpcode::Call && instruction.op != IrOpcode::CallVoid) {
          rewritten.push_back(instruction);
          continue;
        }
        if (instruction.imm >= functionCount) {
          std::ostringstream out;
          out << "IR inlining encountered invalid call target " << instruction.imm << " in "
              << module.functions[functionIndex].name;
          error = out.str();
          return false;
        }

        const size_t calleeIndex = static_cast<size_t>(instruction.imm);
        if (calleeIndex == functionIndex || !leafInlineable[calleeIndex]) {
          rewritten.push_back(instruction);
          continue;
        }

        if (localCounts[calleeIndex] > (std::numeric_limits<uint64_t>::max() - nextLocal)) {
          std::ostringstream out;
          out << "IR inlining failed for " << module.functions[calleeIndex].name
              << ": IR inlining local index overflow";
          error = out.str();
          return false;
        }
        const bool pushReturnValue = instruction.op == IrOpcode::Call;
        if (!appendInlinedCallee(module.functions[calleeIndex], nextLocal, pushReturnValue, rewritten, error)) {
          std::ostringstream out;
          out << "IR inlining failed for " << module.functions[calleeIndex].name << ": " << error;
          error = out.str();
          return false;
        }
        nextLocal += localCounts[calleeIndex];
        changedFunction = true;
      }

      if (changedFunction) {
        newIndex[function.instructions.size()] = rewritten.size();
        for (auto &instruction : rewritten) {
          if ((instruction.op == IrOpcode::Jump || instruction.op == IrOpcode::JumpIfZero) &&
              instruction.imm < newIndex.size()) {
            instruction.imm = newIndex[static_cast<size_t>(instruction.imm)];
          }
        }
        function.instructions = std::move(rewritten);
        localCounts[functionIndex] = nextLocal;
        leafInlineable[functionIndex] = isLeafInlineable(function);
        changedInPass = true;
      }
    }

    if (!changedInPass) {
      break;
    }
  }

  return true;
}

} // namespace primec
