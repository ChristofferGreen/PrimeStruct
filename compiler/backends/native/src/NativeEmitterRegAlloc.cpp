#include "NativeEmitterRegAlloc.h"

#include "primec/ir/IrSimd.h"
#include "primec/ir/IrVirtualRegisterLowering.h"

#include <algorithm>

namespace primec::native_emitter {

bool planNativeRegisterAllocation(const IrModule &module,
                                  size_t functionIndex,
                                  const std::vector<uint8_t> &pool,
                                  RegAllocFunctionPlan &out,
                                  std::string &error,
                                  bool promoteLocals,
                                  const RegAllocFloatRegisters &floatRegisters,
                                  const RegAllocSimdRegisters &simdRegisters) {
  out = {};
  error.clear();
  if (simdRegisters.pool.empty()) {
    for (const IrInstruction &inst : module.functions[functionIndex].instructions) {
      if (isSimdOpcode(inst.op)) {
        error = "register allocator skips functions with 128-bit SIMD opcodes";
        return false;
      }
    }
  }
  IrVirtualRegisterFunction registerForm;
  IrVirtualRegisterLoweringOptions options;
  options.promoteLocals = promoteLocals;
  if (!lowerIrFunctionToBlockVirtualRegisters(
          module, functionIndex, registerForm, error, options)) {
    return false;
  }
  RegAllocFolded folded;
  RegAllocFunctionPlan &plan = folded.plan;
  const size_t valueCount = registerForm.nextVirtualRegister;
  folded.valueCount = valueCount;
  std::vector<uint32_t> &canonical = folded.canonical;
  canonical.resize(valueCount);
  for (uint32_t value = 0; value < valueCount; ++value) {
    canonical[value] = value;
  }
  std::vector<bool> &isConstant = folded.isConstant;
  isConstant.assign(valueCount, false);
  std::vector<uint64_t> &constant = folded.constant;
  constant.assign(valueCount, 0);
  const auto canon = [&](uint32_t value) { return canonical[value]; };

  plan.blocks.resize(registerForm.blocks.size());
  for (size_t blockIndex = 0; blockIndex < registerForm.blocks.size(); ++blockIndex) {
    const IrVirtualRegisterBlock &in = registerForm.blocks[blockIndex];
    RegAllocBlock &block = plan.blocks[blockIndex];
    block.start = in.startInstructionIndex;
    block.end = in.endInstructionIndex;
    block.reachable = in.reachable;
    block.fallthroughBlock = blockIndex + 1;
    if (!in.reachable) {
      continue;
    }
    if (blockIndex == 0) {
      block.entryValues = in.entryRegisters;
      for (const IrVirtualRegisterLocalValue &local : in.entryLocals) {
        block.zeroValues.push_back(local.reg);
      }
    }
    block.instructions.reserve(in.instructions.size());
    for (size_t offset = 0; offset < in.instructions.size(); ++offset) {
      const IrVirtualRegisterInstruction &source = in.instructions[offset];
      RegAllocInstruction instruction;
      instruction.irIndex = in.startInstructionIndex + offset;
      const IrInstruction &ir = source.instruction;
      switch (ir.op) {
      case IrOpcode::PushI32:
        instruction.folded = true;
        isConstant[source.defRegisters.front()] = true;
        constant[source.defRegisters.front()] =
            static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(ir.imm)));
        break;
      case IrOpcode::PushF32:
        // Float constants are their bit patterns, as the templates push them.
        instruction.folded = true;
        isConstant[source.defRegisters.front()] = true;
        constant[source.defRegisters.front()] = static_cast<uint32_t>(ir.imm);
        break;
      case IrOpcode::PushI64:
      case IrOpcode::PushF64:
        instruction.folded = true;
        isConstant[source.defRegisters.front()] = true;
        constant[source.defRegisters.front()] = ir.imm;
        break;
      case IrOpcode::Dup:
        instruction.folded = true;
        canonical[source.defRegisters.front()] = canon(source.useRegisters.front());
        break;
      case IrOpcode::Pop:
        instruction.folded = true;
        break;
      default:
        if (ir.op == IrOpcode::LoadLocal && source.localUseRegister.has_value()) {
          instruction.folded = true;
          canonical[source.defRegisters.front()] = canon(*source.localUseRegister);
          break;
        }
        if (ir.op == IrOpcode::StoreLocal && source.localDefRegister.has_value()) {
          instruction.folded = true;
          canonical[*source.localDefRegister] = canon(source.useRegisters.front());
          break;
        }
        for (const uint32_t use : source.useRegisters) {
          instruction.uses.push_back(canon(use));
        }
        instruction.defs = source.defRegisters;
        break;
      }
      block.instructions.push_back(std::move(instruction));
    }
    for (const IrVirtualRegisterEdge &inEdge : in.successorEdges) {
      RegAllocEdge edge;
      edge.successorBlock = inEdge.successorBlockIndex;
      for (const IrVirtualRegisterEdgeMove &move : inEdge.stackMoves) {
        edge.moves.push_back({canon(move.sourceRegister), move.destinationRegister});
      }
      for (const IrVirtualRegisterLocalMove &move : inEdge.localMoves) {
        edge.moves.push_back({canon(move.sourceRegister), move.destinationRegister});
      }
      block.edges.push_back(std::move(edge));
    }
  }

  allocateRegisters(module.functions[functionIndex], folded, pool, floatRegisters, simdRegisters);
  out = std::move(folded.plan);
  return true;
}

std::vector<uint8_t> regAllocRegistersLiveAcross(const RegAllocFunctionPlan &plan,
                                                 size_t blockIndex,
                                                 size_t index,
                                                 uint8_t floatBase,
                                                 uint8_t vecBase) {
  std::vector<uint8_t> registers;
  const uint32_t use = regAllocUsePosition(index);
  const uint32_t def = regAllocDefPosition(index);
  for (const uint32_t value : plan.blocks[blockIndex].values) {
    const RegAllocLocation &location = plan.locations[value];
    if (plan.rangeStart[value] < use && plan.rangeEnd[value] > def) {
      if (location.kind == RegAllocLocationKind::Reg) {
        registers.push_back(location.reg);
      } else if (location.kind == RegAllocLocationKind::Xmm) {
        registers.push_back(static_cast<uint8_t>(floatBase + location.reg));
      } else if (location.kind == RegAllocLocationKind::Vec) {
        registers.push_back(static_cast<uint8_t>(vecBase + location.reg));
      }
    }
  }
  std::sort(registers.begin(), registers.end());
  registers.erase(std::unique(registers.begin(), registers.end()), registers.end());
  return registers;
}

std::vector<bool> planRegisterArguments(const IrModule &module,
                                        const std::vector<RegAllocFunctionPlan> &plans,
                                        const std::vector<bool> &registerAllocated,
                                        size_t entryIndex) {
  std::vector<bool> registerArguments(module.functions.size(), false);
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    registerArguments[functionIndex] = registerAllocated[functionIndex] &&
                                       functionIndex != entryIndex &&
                                       !plans[functionIndex].blocks.empty();
  }
  for (size_t caller = 0; caller < module.functions.size(); ++caller) {
    if (registerAllocated[caller]) {
      continue;
    }
    for (const IrInstruction &inst : module.functions[caller].instructions) {
      if ((inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid) &&
          inst.imm < module.functions.size()) {
        registerArguments[static_cast<size_t>(inst.imm)] = false;
      }
    }
  }
  // A spawned function takes its parameters from the value stack: its thread entry pushes them there, and a
  // function whose address is taken is called by a call through an address, which passes them there too.
  for (size_t caller = 0; caller < module.functions.size(); ++caller) {
    for (const IrInstruction &inst : module.functions[caller].instructions) {
      if ((inst.op == IrOpcode::TaskSpawn || inst.op == IrOpcode::FunctionAddress) &&
          inst.imm < module.functions.size()) {
        registerArguments[static_cast<size_t>(inst.imm)] = false;
      }
    }
  }
  return registerArguments;
}

} // namespace primec::native_emitter
