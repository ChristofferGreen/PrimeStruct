#include "VmFastKernelFromSsa.h"

#include "VmFastKernel.h"
#include "primec/ir/IrCfg.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/ssa/SsaLocalEscape.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

namespace primec::vm_detail {

bool vmFastKernelUsesSsa() {
  const char *selection = std::getenv("PRIMEVM_KERNEL");
  return selection == nullptr || std::string_view(selection) != "psir";
}

namespace {

bool isTaskSchedulerOpcode(IrOpcode op) {
  return op == IrOpcode::TaskSpawn || op == IrOpcode::TaskWait || op == IrOpcode::AtomicLoad ||
         op == IrOpcode::AtomicStore || op == IrOpcode::AtomicAdd ||
         op == IrOpcode::AtomicExchange || op == IrOpcode::AtomicCompareExchange ||
         op == IrOpcode::MutexLock || op == IrOpcode::MutexUnlock ||
         op == IrOpcode::ConditionWait || op == IrOpcode::ConditionNotify;
}

bool isFrameLocalOpcode(IrOpcode op) {
  return op == IrOpcode::LoadLocal || op == IrOpcode::StoreLocal ||
         op == IrOpcode::AddressOfLocal || op == IrOpcode::AddressOfLocalBytes ||
         op == IrOpcode::FileReadByte;
}

int ssaComparisonKind(IrOpcode op) {
  switch (op) {
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpEqI64:
    return 0;
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpNeI64:
    return 1;
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLtI64:
    return 2;
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpLeI64:
    return 3;
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGtI64:
    return 4;
  case IrOpcode::CmpGeI32:
  case IrOpcode::CmpGeI64:
    return 5;
  default:
    return -1;
  }
}

int flipComparisonKind(int kind) {
  switch (kind) {
  case 2:
    return 4;
  case 3:
    return 5;
  case 4:
    return 2;
  case 5:
    return 3;
  default:
    return kind;
  }
}

int negateComparisonKind(int kind) {
  switch (kind) {
  case 0:
    return 1; // Eq -> Ne
  case 1:
    return 0; // Ne -> Eq
  case 2:
    return 5; // Lt -> Ge
  case 3:
    return 4; // Le -> Gt
  case 4:
    return 3; // Gt -> Le
  case 5:
    return 2; // Ge -> Lt
  default:
    return kind;
  }
}

int ssaIntArithKind(IrOpcode op) {
  switch (op) {
  case IrOpcode::AddI32:
  case IrOpcode::AddI64:
    return 0;
  case IrOpcode::SubI32:
  case IrOpcode::SubI64:
    return 1;
  case IrOpcode::MulI32:
  case IrOpcode::MulI64:
    return 2;
  default:
    return -1;
  }
}

bool isI32ArithOpcode(IrOpcode op) {
  return op == IrOpcode::AddI32 || op == IrOpcode::SubI32 || op == IrOpcode::MulI32;
}

int ssaF64ArithKind(IrOpcode op) {
  switch (op) {
  case IrOpcode::AddF64:
    return 0;
  case IrOpcode::SubF64:
    return 1;
  case IrOpcode::MulF64:
    return 2;
  case IrOpcode::DivF64:
    return 3;
  default:
    return -1;
  }
}

bool fitsRegIndex(uint64_t value) {
  return value <= UINT32_MAX;
}

uint64_t integerConstValue(const SsaInstruction &inst) {
  return inst.op == IrOpcode::PushI32 ? sext32(inst.imm) : inst.imm;
}

bool isIntegerConstDef(const SsaFunction &fn, SsaValueId value, uint64_t &outValue) {
  if (value >= fn.values.size()) {
    return false;
  }
  const SsaValue &entry = fn.values[value];
  if (entry.isBlockParam) {
    return false;
  }
  const SsaInstruction &def = fn.blocks[entry.block].instructions[entry.index];
  if (def.kind != SsaInstructionKind::Op || def.isStringLiteral) {
    return false;
  }
  if (def.op == IrOpcode::PushI32) {
    outValue = sext32(def.imm);
    return true;
  }
  if (def.op == IrOpcode::PushI64) {
    outValue = def.imm;
    return true;
  }
  return false;
}

bool isF64ConstDef(const SsaFunction &fn, SsaValueId value, uint64_t &outValue) {
  if (value >= fn.values.size()) {
    return false;
  }
  const SsaValue &entry = fn.values[value];
  if (entry.isBlockParam) {
    return false;
  }
  const SsaInstruction &def = fn.blocks[entry.block].instructions[entry.index];
  if (def.kind != SsaInstructionKind::Op || def.isStringLiteral || def.op != IrOpcode::PushF64) {
    return false;
  }
  outValue = def.imm;
  return true;
}

uint16_t retFastOpForSsaType(SsaType type) {
  switch (type) {
  case SsaType::I32:
    return FastOpSsaRetI32;
  case SsaType::F32:
    return FastOpSsaRetF32;
  default:
    return FastOpSsaRetI64;
  }
}

struct JumpFixup {
  size_t instIndex = 0;
  uint32_t targetBlock = 0;
  bool targetInB = false;
};

struct EdgeMove {
  uint32_t dst = 0;
  uint32_t src = 0;
};

bool prepareFunctionFromSsa(const SsaModule &ssa,
                            const SsaFunction &fn,
                            const IrFunction &psirFn,
                            const IrModule &psir,
                            FastFunction &out,
                            bool forTasks) {
  if (fn.blocks.empty()) {
    return false;
  }

  // Validate basic structural requirements and compute frame local slot count.
  uint64_t frameLocalCount = 0;
  const size_t valueCount = fn.values.size();
  std::vector<uint32_t> useCount(valueCount, 0);
  std::vector<uint8_t> crossBlockOrBranchArg(valueCount, 0);

  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    const SsaBlock &block = fn.blocks[b];
    for (const SsaValueId param : block.params) {
      if (param >= valueCount) {
        return false;
      }
      crossBlockOrBranchArg[param] = 1;
    }
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.result != SsaNoValue && inst.result >= valueCount) {
        return false;
      }
      if (inst.kind == SsaInstructionKind::Op) {
        if (!forTasks && isTaskSchedulerOpcode(inst.op)) {
          return false;
        }
        if ((inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid) &&
            inst.imm >= ssa.functions.size()) {
          return false;
        }
        if (isFrameLocalOpcode(inst.op)) {
          if (!fitsRegIndex(inst.imm) || inst.imm == UINT32_MAX) {
            return false;
          }
          frameLocalCount = std::max(frameLocalCount, inst.imm + 1);
        }
      }
      for (const SsaValueId operand : inst.operands) {
        if (operand >= valueCount) {
          return false;
        }
        ++useCount[operand];
        if (fn.values[operand].block != static_cast<SsaBlockId>(b)) {
          crossBlockOrBranchArg[operand] = 1;
        }
      }
    }
    const SsaTerminator &term = block.terminator;
    if (term.kind == SsaTerminatorKind::None) {
      return false;
    }
    if (term.value != SsaNoValue) {
      if (term.value >= valueCount) {
        return false;
      }
      ++useCount[term.value];
      if (fn.values[term.value].block != static_cast<SsaBlockId>(b)) {
        crossBlockOrBranchArg[term.value] = 1;
      }
    }
    const auto checkTarget = [&](const SsaBranchTarget &target) -> bool {
      if (target.block >= fn.blocks.size()) {
        return false;
      }
      if (target.args.size() != fn.blocks[target.block].params.size()) {
        return false;
      }
      for (const SsaValueId arg : target.args) {
        if (arg >= valueCount) {
          return false;
        }
        ++useCount[arg];
        crossBlockOrBranchArg[arg] = 1;
      }
      return true;
    };
    if (term.kind == SsaTerminatorKind::Br) {
      if (!checkTarget(term.onTrue)) {
        return false;
      }
    } else if (term.kind == SsaTerminatorKind::CondBr) {
      if (term.value == SsaNoValue || !checkTarget(term.onTrue) || !checkTarget(term.onFalse)) {
        return false;
      }
    } else if (term.kind == SsaTerminatorKind::Ret) {
      if (term.value == SsaNoValue) {
        return false;
      }
    }
  }

  // Assign persistent virtual register slots above the frame's local slots so AddressOfLocal
  // keeps exact IrSlotBytes layout at indices [0, frameLocalCount).
  uint64_t nextSlot = frameLocalCount;
  std::vector<uint32_t> reg(valueCount, UINT32_MAX);
  for (size_t v = 0; v < valueCount; ++v) {
    if (crossBlockOrBranchArg[v] != 0) {
      if (!fitsRegIndex(nextSlot)) {
        return false;
      }
      reg[v] = static_cast<uint32_t>(nextSlot++);
    }
  }
  uint32_t scratchReg = UINT32_MAX;
  const uint64_t persistentEnd = nextSlot;
  std::vector<uint32_t> freeTempRegs;
  std::vector<uint32_t> remainingUses = useCount;

  const auto allocReg = [&](SsaValueId v) -> bool {
    if (v == SsaNoValue || reg[v] != UINT32_MAX) {
      return true;
    }
    if (!freeTempRegs.empty()) {
      reg[v] = freeTempRegs.back();
      freeTempRegs.pop_back();
      return true;
    }
    if (!fitsRegIndex(nextSlot)) {
      return false;
    }
    reg[v] = static_cast<uint32_t>(nextSlot++);
    return true;
  };
  const auto releaseUse = [&](SsaValueId v) {
    if (v == SsaNoValue || crossBlockOrBranchArg[v] != 0 || remainingUses[v] == 0) {
      return;
    }
    --remainingUses[v];
    if (remainingUses[v] == 0 && reg[v] != UINT32_MAX && reg[v] >= persistentEnd) {
      freeTempRegs.push_back(reg[v]);
    }
  };
  const auto ensureScratchReg = [&]() -> bool {
    if (scratchReg != UINT32_MAX) {
      return true;
    }
    if (!fitsRegIndex(nextSlot)) {
      return false;
    }
    scratchReg = static_cast<uint32_t>(nextSlot++);
    return true;
  };

  // Pre-compute backedge/branch-target coalescing and immediate-only constants so hot loops avoid
  // redundant FastOpSsaImm and FastOpSsaCopy dispatches.
  std::vector<uint32_t> immUseCount(valueCount, 0);
  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    const SsaBlock &block = fn.blocks[b];
    const SsaTerminator &term = block.terminator;
    const size_t instCount = block.instructions.size();

    size_t fusedCondCmpIndex = instCount;
    if (term.kind == SsaTerminatorKind::CondBr && instCount > 0) {
      const SsaValue &condDef = fn.values[term.value];
      if (!condDef.isBlockParam && condDef.block == static_cast<SsaBlockId>(b) &&
          condDef.index == instCount - 1 && useCount[term.value] == 1) {
        const SsaInstruction &condInst = block.instructions[condDef.index];
        if (condInst.kind == SsaInstructionKind::Op && condInst.operands.size() == 2 &&
            ssaComparisonKind(condInst.op) >= 0) {
          fusedCondCmpIndex = condDef.index;
          uint64_t c = 0;
          if (isIntegerConstDef(fn, condInst.operands[1], c)) {
            ++immUseCount[condInst.operands[1]];
          } else if (isIntegerConstDef(fn, condInst.operands[0], c)) {
            ++immUseCount[condInst.operands[0]];
          }
        }
      }
    }

    for (size_t i = 0; i < fusedCondCmpIndex; ++i) {
      const SsaInstruction &inst = block.instructions[i];
      if (inst.kind != SsaInstructionKind::Op || inst.operands.size() != 2 ||
          inst.result == SsaNoValue) {
        continue;
      }
      uint64_t c = 0;
      const int intArith = ssaIntArithKind(inst.op);
      if (intArith >= 0) {
        if (isIntegerConstDef(fn, inst.operands[1], c)) {
          ++immUseCount[inst.operands[1]];
        } else if ((intArith == 0 || intArith == 2) && isIntegerConstDef(fn, inst.operands[0], c)) {
          ++immUseCount[inst.operands[0]];
        }
        continue;
      }
      if (ssaF64ArithKind(inst.op) >= 0 && isF64ConstDef(fn, inst.operands[1], c)) {
        ++immUseCount[inst.operands[1]];
      }
    }
  }

  // Coalesce values defined in a block directly into the target block-parameter register of
  // `onTrue` (including induction vars used by both the loop-exit compare and the backedge arg,
  // e.g. `i_next = i - 1; cond = i_next > 0; cond_br cond, header(i_next)`) whenever the parameter
  // register is not read after the definition in that block or by another outgoing edge argument.
  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    const SsaBlock &block = fn.blocks[b];
    const SsaTerminator &term = block.terminator;
    if (term.kind != SsaTerminatorKind::Br && term.kind != SsaTerminatorKind::CondBr) {
      continue;
    }
    const SsaBranchTarget &edge = term.onTrue;
    const SsaBlock &target = fn.blocks[edge.block];
    for (size_t k = 0; k < edge.args.size(); ++k) {
      const SsaValueId arg = edge.args[k];
      const SsaValueId param = target.params[k];
      if (arg == param || reg[param] == UINT32_MAX) {
        continue;
      }
      const SsaValue &argDef = fn.values[arg];
      if (argDef.isBlockParam || argDef.block != static_cast<SsaBlockId>(b) ||
          reg[arg] != UINT32_MAX) {
        continue;
      }
      // Make sure argDef is not a constant push we might skip emitting.
      const SsaInstruction &defInst = block.instructions[argDef.index];
      if (defInst.kind == SsaInstructionKind::Op &&
          (defInst.op == IrOpcode::PushI32 || defInst.op == IrOpcode::PushI64 ||
           defInst.op == IrOpcode::PushF32 || defInst.op == IrOpcode::PushF64)) {
        continue;
      }
      // Only coalesce if `arg` is not used outside this block (other than on `edge` itself).
      // Verify `param` is not read by any instruction after `argDef.index`, not read by the
      // terminator condition, and not aliased to any other arg on either outgoing edge.
      bool safe = (useCount[arg] == 1);
      if (!safe && useCount[arg] == 2 && term.kind == SsaTerminatorKind::CondBr &&
          block.instructions.size() > 0) {
        const SsaInstruction &lastInst = block.instructions.back();
        if (lastInst.kind == SsaInstructionKind::Op && ssaComparisonKind(lastInst.op) >= 0) {
          for (const SsaValueId cmpOp : lastInst.operands) {
            if (cmpOp == arg) {
              safe = true;
              break;
            }
          }
        }
      }
      if (!safe) {
        continue;
      }
      for (size_t j = argDef.index + 1; j < block.instructions.size() && safe; ++j) {
        for (const SsaValueId op : block.instructions[j].operands) {
          if (op == param) {
            safe = false;
            break;
          }
        }
      }
      if (safe && term.value == param) {
        safe = false;
      }
      for (size_t j = 0; j < edge.args.size() && safe; ++j) {
        if (j != k && (edge.args[j] == param || reg[edge.args[j]] == reg[param])) {
          safe = false;
        }
      }
      if (safe && term.kind == SsaTerminatorKind::CondBr) {
        for (const SsaValueId otherArg : term.onFalse.args) {
          if (otherArg == param || reg[otherArg] == reg[param]) {
            safe = false;
            break;
          }
        }
      }
      if (safe) {
        reg[arg] = reg[param];
      }
    }
  }

  // Per-slot local-escape analysis so indirect memory ops and calls only invalidate slots whose
  // address can actually reach memory (AddressOfLocalBytes and FileReadByte are handled inside).
  const IrLocalEscapeInfo escape = ssaLocalEscape(fn);
  const auto isSlotPinned = [&escape](uint64_t slot) -> bool {
    return slot >= static_cast<uint64_t>(std::numeric_limits<uint32_t>::max()) ||
           escape.isPinned(static_cast<uint32_t>(slot));
  };

  // Intra-block LoadLocal forwarding and StoreLocal sink coalescing: when a local slot is not
  // clobbered between definition and use, read/write the frame slot directly and skip the copy.
  std::vector<uint8_t> skipLoadLocal(valueCount, 0);
  std::vector<std::vector<uint8_t>> skipStoreLocal(fn.blocks.size());
  const auto mayClobberSlot = [&](const SsaInstruction &inst, uint64_t slot) -> bool {
    if (inst.kind != SsaInstructionKind::Op) {
      return false;
    }
    if ((inst.op == IrOpcode::StoreLocal || inst.op == IrOpcode::FileReadByte) &&
        inst.imm == slot) {
      return true;
    }
    if (isSlotPinned(slot) &&
        (inst.op == IrOpcode::StoreIndirect || inst.op == IrOpcode::StoreU8 ||
         inst.op == IrOpcode::StoreWidth || inst.op == IrOpcode::Call ||
         inst.op == IrOpcode::CallVoid || inst.op == IrOpcode::CallIndirect ||
         inst.op == IrOpcode::CallIndirectVoid || inst.op == IrOpcode::CallHost)) {
      return true;
    }
    return false;
  };
  const auto mayReadSlot = [&](const SsaInstruction &inst, uint64_t slot) -> bool {
    if (inst.kind != SsaInstructionKind::Op) {
      return false;
    }
    if (inst.op == IrOpcode::LoadLocal && inst.imm == slot) {
      return true;
    }
    if (isSlotPinned(slot) &&
        (inst.op == IrOpcode::LoadIndirect || inst.op == IrOpcode::LoadU8 ||
         inst.op == IrOpcode::LoadWidth || inst.op == IrOpcode::Call ||
         inst.op == IrOpcode::CallVoid || inst.op == IrOpcode::CallIndirect ||
         inst.op == IrOpcode::CallIndirectVoid || inst.op == IrOpcode::CallHost)) {
      return true;
    }
    return false;
  };

  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    const SsaBlock &block = fn.blocks[b];
    const size_t instCount = block.instructions.size();
    skipStoreLocal[b].assign(instCount, 0);

    // 1. Forward `v = LoadLocal(slot)` when `v` stays inside this block and `slot` is unchanged
    //    until after the last instruction reading `v`.
    for (size_t i = 0; i < instCount; ++i) {
      const SsaInstruction &inst = block.instructions[i];
      if (inst.kind != SsaInstructionKind::Op || inst.op != IrOpcode::LoadLocal ||
          inst.result == SsaNoValue || crossBlockOrBranchArg[inst.result] != 0 ||
          reg[inst.result] != UINT32_MAX) {
        continue;
      }
      const uint64_t slot = inst.imm;
      const SsaValueId v = inst.result;
      size_t lastUse = i;
      for (size_t j = i + 1; j < instCount; ++j) {
        for (const SsaValueId op : block.instructions[j].operands) {
          if (op == v) {
            lastUse = j;
          }
        }
      }
      if (block.terminator.value == v) {
        lastUse = instCount;
      }
      if (lastUse == i) {
        continue;
      }
      bool safe = true;
      for (size_t j = i + 1; j < lastUse && safe; ++j) {
        if (mayClobberSlot(block.instructions[j], slot)) {
          safe = false;
        }
      }
      if (safe) {
        reg[v] = static_cast<uint32_t>(slot);
        skipLoadLocal[v] = 1;
      }
    }

    // 2. Sink `StoreLocal(slot, v)` directly into the producer `v` when `v` is immediately
    //    preceding (so `v`'s op writes directly to `slot` with zero intervening reads/writes).
    for (size_t i = 1; i < instCount; ++i) {
      const SsaInstruction &store = block.instructions[i];
      if (store.kind != SsaInstructionKind::Op || store.op != IrOpcode::StoreLocal ||
          store.operands.size() != 1) {
        continue;
      }
      const SsaValueId v = store.operands[0];
      const uint64_t slot = store.imm;
      const SsaValue &vDef = fn.values[v];
      if (vDef.isBlockParam || vDef.block != static_cast<SsaBlockId>(b) || vDef.index != i - 1 ||
          useCount[v] != 1 || reg[v] != UINT32_MAX) {
        continue;
      }
      const SsaInstruction &prod = block.instructions[i - 1];
      if (prod.kind != SsaInstructionKind::Op || prod.op == IrOpcode::LoadLocal ||
          prod.op == IrOpcode::PushI32 || prod.op == IrOpcode::PushI64 ||
          prod.op == IrOpcode::PushF32 || prod.op == IrOpcode::PushF64) {
        continue;
      }
      if (mayClobberSlot(prod, slot) || mayReadSlot(prod, slot)) {
        continue;
      }
      reg[v] = static_cast<uint32_t>(slot);
      skipStoreLocal[b][i] = 1;
    }
  }

  out.function = &psirFn;
  out.code.clear();
  out.switches.clear();
  out.ownedSourceInstructions.clear();

  size_t maxStackDepth = fn.parameterTypes.size();
  std::vector<uint32_t> blockStart(fn.blocks.size(), 0);
  std::vector<JumpFixup> fixups;

  const auto emitCopy = [&](uint32_t src, uint32_t dst) {
    if (src == dst) {
      return;
    }
    FastInst inst;
    inst.op = FastOpSsaCopy;
    inst.a = src;
    inst.b = dst;
    out.code.push_back(inst);
  };
  const auto emitImm = [&](uint32_t dst, uint64_t imm) {
    FastInst inst;
    inst.op = FastOpSsaImm;
    inst.a = dst;
    inst.imm = imm;
    out.code.push_back(inst);
  };
  const auto emitLoadLocal = [&](uint32_t slot) {
    FastInst inst;
    inst.op = static_cast<uint16_t>(IrOpcode::LoadLocal);
    inst.pops = 0;
    inst.pushes = 1;
    inst.imm = slot;
    out.code.push_back(inst);
  };
  const auto emitStoreLocal = [&](uint32_t slot) {
    FastInst inst;
    inst.op = static_cast<uint16_t>(IrOpcode::StoreLocal);
    inst.pops = 1;
    inst.pushes = 0;
    inst.imm = slot;
    out.code.push_back(inst);
  };
  const auto emitJumpToBlock = [&](uint32_t targetBlock) {
    FastInst inst;
    inst.op = static_cast<uint16_t>(IrOpcode::Jump);
    fixups.push_back({out.code.size(), targetBlock, false});
    out.code.push_back(inst);
  };

  const auto hasEdgeCopies = [&](const SsaBranchTarget &edge) -> bool {
    const SsaBlock &target = fn.blocks[edge.block];
    for (size_t i = 0; i < edge.args.size(); ++i) {
      if (reg[target.params[i]] != reg[edge.args[i]]) {
        return true;
      }
    }
    return false;
  };

  // Cycle-safe parallel copy using the Briggs/Hack algorithm with at most one scratch register.
  const auto emitParallelEdgeCopies = [&](const SsaBranchTarget &edge) -> bool {
    const SsaBlock &target = fn.blocks[edge.block];
    std::vector<EdgeMove> pending;
    pending.reserve(edge.args.size());
    for (size_t i = 0; i < edge.args.size(); ++i) {
      const uint32_t dst = reg[target.params[i]];
      const uint32_t src = reg[edge.args[i]];
      if (dst != src) {
        pending.push_back({dst, src});
      }
    }
    while (!pending.empty()) {
      size_t readyIndex = pending.size();
      for (size_t i = 0; i < pending.size(); ++i) {
        const uint32_t candidateDst = pending[i].dst;
        bool isSource = false;
        for (size_t j = 0; j < pending.size(); ++j) {
          if (pending[j].src == candidateDst) {
            isSource = true;
            break;
          }
        }
        if (!isSource) {
          readyIndex = i;
          break;
        }
      }
      if (readyIndex < pending.size()) {
        const EdgeMove move = pending[readyIndex];
        emitCopy(move.src, move.dst);
        pending.erase(pending.begin() + static_cast<ptrdiff_t>(readyIndex));
      } else {
        if (!ensureScratchReg()) {
          return false;
        }
        const uint32_t savedDst = pending.front().dst;
        emitCopy(savedDst, scratchReg);
        for (EdgeMove &move : pending) {
          if (move.src == savedDst) {
            move.src = scratchReg;
          }
        }
      }
    }
    return true;
  };

  // Entry parameters arrive on the operand stack in push order; pop them into their entry block
  // parameter registers in reverse order.
  const SsaBlock &entryBlock = fn.blocks[0];
  for (size_t p = entryBlock.params.size(); p > 0; --p) {
    emitStoreLocal(reg[entryBlock.params[p - 1]]);
  }

  // Emit all blocks in index order.
  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    const SsaBlock &block = fn.blocks[b];
    if (b != 0) {
      blockStart[b] = static_cast<uint32_t>(out.code.size());
    } else {
      blockStart[0] = 0;
    }

    const SsaTerminator &term = block.terminator;
    const size_t instCount = block.instructions.size();

    // Detect if the last instruction is a single-use integer comparison feeding CondBr directly.
    size_t fusedCondCmpIndex = instCount;
    int fusedCondCmpKind = -1;
    if (term.kind == SsaTerminatorKind::CondBr && instCount > 0) {
      const SsaValue &condDef = fn.values[term.value];
      if (!condDef.isBlockParam && condDef.block == static_cast<SsaBlockId>(b) &&
          condDef.index == instCount - 1 && useCount[term.value] == 1) {
        const SsaInstruction &condInst = block.instructions[condDef.index];
        if (condInst.kind == SsaInstructionKind::Op && condInst.operands.size() == 2) {
          const int cmpKind = ssaComparisonKind(condInst.op);
          if (cmpKind >= 0) {
            fusedCondCmpIndex = condDef.index;
            fusedCondCmpKind = cmpKind;
          }
        }
      }
    }

    for (size_t i = 0; i < instCount; ++i) {
      if (i == fusedCondCmpIndex) {
        break;
      }
      const SsaInstruction &inst = block.instructions[i];

      if (inst.kind == SsaInstructionKind::Cast) {
        if (inst.operands.size() != 1) {
          return false;
        }
        if (!allocReg(inst.result)) {
          return false;
        }
        emitCopy(reg[inst.operands[0]], reg[inst.result]);
        releaseUse(inst.operands[0]);
        continue;
      }

      const IrOpcode op = inst.op;

      // Constant pushes (including string literal indices). Skip emitting when every use of the
      // constant was folded into an immediate operand.
      if (op == IrOpcode::PushI32 || op == IrOpcode::PushI64 || op == IrOpcode::PushF32 ||
          op == IrOpcode::PushF64) {
        if (inst.result != SsaNoValue && immUseCount[inst.result] < useCount[inst.result]) {
          if (!allocReg(inst.result)) {
            return false;
          }
          emitImm(reg[inst.result], integerConstValue(inst));
        }
        continue;
      }

      // Frame local reads/writes directly as register copies (skip when coalesced above).
      if (op == IrOpcode::LoadLocal) {
        if (inst.result != SsaNoValue && skipLoadLocal[inst.result] == 0) {
          if (!allocReg(inst.result)) {
            return false;
          }
          emitCopy(static_cast<uint32_t>(inst.imm), reg[inst.result]);
        }
        continue;
      }
      if (op == IrOpcode::StoreLocal) {
        if (inst.operands.size() != 1) {
          return false;
        }
        if (skipStoreLocal[b][i] == 0) {
          emitCopy(reg[inst.operands[0]], static_cast<uint32_t>(inst.imm));
        }
        releaseUse(inst.operands[0]);
        continue;
      }

      // Dense three-address integer arithmetic (+ fused SextI32 and immediate forms).
      const int intArith = ssaIntArithKind(op);
      if (intArith >= 0 && inst.operands.size() == 2 && inst.result != SsaNoValue) {
        const SsaValueId lhs = inst.operands[0];
        const SsaValueId rhs = inst.operands[1];
        bool hasSext = false;
        SsaValueId dstValue = inst.result;
        if (isI32ArithOpcode(op) && i + 1 < fusedCondCmpIndex) {
          const SsaInstruction &next = block.instructions[i + 1];
          if (next.kind == SsaInstructionKind::Op && next.op == IrOpcode::SextI32 &&
              next.operands.size() == 1 && next.operands[0] == inst.result &&
              useCount[inst.result] == 1 && next.result != SsaNoValue) {
            hasSext = true;
            dstValue = next.result;
          }
        }
        if (!allocReg(dstValue)) {
          return false;
        }
        uint64_t constVal = 0;
        if (isIntegerConstDef(fn, rhs, constVal)) {
          FastInst fast;
          fast.op =
              static_cast<uint16_t>((hasSext ? FastOpSsaAddImmSext : FastOpSsaAddImm) + intArith);
          fast.a = reg[lhs];
          fast.b = reg[dstValue];
          fast.imm = constVal;
          out.code.push_back(fast);
        } else if ((intArith == 0 || intArith == 2) && isIntegerConstDef(fn, lhs, constVal)) {
          FastInst fast;
          fast.op =
              static_cast<uint16_t>((hasSext ? FastOpSsaAddImmSext : FastOpSsaAddImm) + intArith);
          fast.a = reg[rhs];
          fast.b = reg[dstValue];
          fast.imm = constVal;
          out.code.push_back(fast);
        } else {
          FastInst fast;
          fast.op = static_cast<uint16_t>((hasSext ? FastOpSsaAddSext : FastOpSsaAdd) + intArith);
          fast.a = reg[lhs];
          fast.b = reg[rhs];
          fast.imm = reg[dstValue];
          out.code.push_back(fast);
        }
        releaseUse(lhs);
        releaseUse(rhs);
        if (hasSext) {
          ++i;
        }
        continue;
      }

      // Dense three-address F64 arithmetic (+ immediate forms).
      const int f64Arith = ssaF64ArithKind(op);
      if (f64Arith >= 0 && inst.operands.size() == 2 && inst.result != SsaNoValue) {
        if (!allocReg(inst.result)) {
          return false;
        }
        uint64_t constVal = 0;
        if (isF64ConstDef(fn, inst.operands[1], constVal)) {
          FastInst fast;
          fast.op = static_cast<uint16_t>(FastOpSsaAddImmF64 + f64Arith);
          fast.a = reg[inst.operands[0]];
          fast.b = reg[inst.result];
          fast.imm = constVal;
          out.code.push_back(fast);
        } else {
          FastInst fast;
          fast.op = static_cast<uint16_t>(FastOpSsaAddF64 + f64Arith);
          fast.a = reg[inst.operands[0]];
          fast.b = reg[inst.operands[1]];
          fast.imm = reg[inst.result];
          out.code.push_back(fast);
        }
        releaseUse(inst.operands[0]);
        releaseUse(inst.operands[1]);
        continue;
      }
      if (op == IrOpcode::NegF64 && inst.operands.size() == 1 && inst.result != SsaNoValue) {
        if (!allocReg(inst.result)) {
          return false;
        }
        FastInst fast;
        fast.op = FastOpSsaNegF64;
        fast.a = reg[inst.operands[0]];
        fast.b = reg[inst.result];
        out.code.push_back(fast);
        releaseUse(inst.operands[0]);
        continue;
      }
      // Dense indirect load/store and 1-arg call.
      if (op == IrOpcode::LoadIndirect && inst.operands.size() == 1 && inst.result != SsaNoValue) {
        if (!allocReg(inst.result)) {
          return false;
        }
        FastInst fast;
        fast.op = FastOpSsaLoadIndirect;
        fast.a = reg[inst.operands[0]];
        fast.b = reg[inst.result];
        out.code.push_back(fast);
        releaseUse(inst.operands[0]);
        continue;
      }
      if (op == IrOpcode::StoreIndirect && inst.operands.size() == 2 && inst.result == SsaNoValue) {
        FastInst fast;
        fast.op = FastOpSsaStoreIndirect;
        fast.a = reg[inst.operands[0]];
        fast.b = reg[inst.operands[1]];
        out.code.push_back(fast);
        releaseUse(inst.operands[0]);
        releaseUse(inst.operands[1]);
        continue;
      }
      if (op == IrOpcode::Call && inst.operands.size() == 1 && inst.result != SsaNoValue) {
        maxStackDepth = std::max<size_t>(maxStackDepth, 1);
        FastInst call;
        call.op = FastOpSsaCall1;
        call.a = reg[inst.operands[0]];
        call.imm = inst.imm;
        out.code.push_back(call);
        if (!allocReg(inst.result)) {
          return false;
        }
        emitStoreLocal(reg[inst.result]);
        releaseUse(inst.operands[0]);
        continue;
      }

      if (op == IrOpcode::LoadStringByte && inst.operands.size() == 1 &&
          inst.result != SsaNoValue) {
        if (!allocReg(inst.result)) {
          return false;
        }
        FastInst fast;
        fast.op = FastOpSsaLoadStringByte;
        fast.a = reg[inst.operands[0]];
        fast.b = reg[inst.result];
        fast.imm = inst.imm;
        out.code.push_back(fast);
        releaseUse(inst.operands[0]);
        continue;
      }

      // General opcode fallback: push operands from virtual registers, run the shared opcode
      // handler, and store the result back into its virtual register.
      IrInstruction sourceInst;
      sourceInst.op = op;
      sourceInst.imm = inst.imm;
      sourceInst.debugId = inst.debugId;
      sourceInst.isStringLiteral = inst.isStringLiteral;

      IrStackEffect effect;
      if (!computeIrStackEffect(sourceInst, psir, effect) || effect.pops > UINT16_MAX ||
          effect.pushes > UINT16_MAX) {
        return false;
      }
      if (effect.pops != inst.operands.size()) {
        return false;
      }
      maxStackDepth = std::max(maxStackDepth, static_cast<size_t>(effect.pops));
      maxStackDepth = std::max(maxStackDepth, static_cast<size_t>(effect.pushes));

      for (const SsaValueId operand : inst.operands) {
        emitLoadLocal(reg[operand]);
      }

      out.ownedSourceInstructions.push_back(sourceInst);
      FastInst fast;
      fast.op = static_cast<uint16_t>(op);
      fast.pops = static_cast<uint16_t>(effect.pops);
      fast.pushes = static_cast<uint16_t>(effect.pushes);
      fast.imm = inst.imm;
      fast.source = &out.ownedSourceInstructions.back();
      out.code.push_back(fast);

      if (inst.result != SsaNoValue) {
        if (effect.pushes != 1) {
          return false;
        }
        if (!allocReg(inst.result)) {
          return false;
        }
        emitStoreLocal(reg[inst.result]);
      } else if (effect.pushes > 0) {
        for (size_t k = 0; k < effect.pushes; ++k) {
          FastInst pop;
          pop.op = static_cast<uint16_t>(IrOpcode::Pop);
          pop.pops = 1;
          pop.pushes = 0;
          out.code.push_back(pop);
        }
      }

      for (const SsaValueId operand : inst.operands) {
        releaseUse(operand);
      }
    }

    const uint32_t nextBlock = b + 1 < fn.blocks.size() ? static_cast<uint32_t>(b + 1) : UINT32_MAX;

    // Emit terminator.
    switch (term.kind) {
    case SsaTerminatorKind::Br: {
      if (!emitParallelEdgeCopies(term.onTrue)) {
        return false;
      }
      if (term.onTrue.block != nextBlock) {
        emitJumpToBlock(term.onTrue.block);
      }
      break;
    }
    case SsaTerminatorKind::CondBr: {
      const bool trueHasCopies = hasEdgeCopies(term.onTrue);
      const bool falseHasCopies = hasEdgeCopies(term.onFalse);

      // Invert compare-and-branch when `onTrue` needs no edge copies and either `onFalse` falls
      // through to the next block or `onTrue` is a loop backedge (`onTrue.block <= b`), turning
      // `JmpCmp + Jump` (2 dispatches) into a single `JmpCmp` (1 dispatch).
      const bool invertBranch = fusedCondCmpKind >= 0 && !trueHasCopies && !falseHasCopies &&
                                (term.onFalse.block == nextBlock || term.onTrue.block <= b);

      const size_t branchIndex = out.code.size();
      if (fusedCondCmpKind >= 0) {
        const SsaInstruction &cmpInst = block.instructions[fusedCondCmpIndex];
        const SsaValueId lhs = cmpInst.operands[0];
        const SsaValueId rhs = cmpInst.operands[1];
        const int emitKind =
            invertBranch ? negateComparisonKind(fusedCondCmpKind) : fusedCondCmpKind;
        const uint32_t branchTarget = invertBranch ? term.onTrue.block : term.onFalse.block;
        uint64_t constVal = 0;
        FastInst br;
        if (isIntegerConstDef(fn, rhs, constVal)) {
          br.op = static_cast<uint16_t>(FastOpSsaJmpCmpImmEq + emitKind);
          br.a = reg[lhs];
          br.imm = constVal;
          out.code.push_back(br);
          if (invertBranch || !falseHasCopies) {
            fixups.push_back({branchIndex, branchTarget, true});
          }
        } else if (isIntegerConstDef(fn, lhs, constVal)) {
          br.op = static_cast<uint16_t>(FastOpSsaJmpCmpImmEq + flipComparisonKind(emitKind));
          br.a = reg[rhs];
          br.imm = constVal;
          out.code.push_back(br);
          if (invertBranch || !falseHasCopies) {
            fixups.push_back({branchIndex, branchTarget, true});
          }
        } else {
          br.op = static_cast<uint16_t>(FastOpSsaJmpCmpEq + emitKind);
          br.a = reg[lhs];
          br.b = reg[rhs];
          out.code.push_back(br);
          if (invertBranch || !falseHasCopies) {
            fixups.push_back({branchIndex, branchTarget, false});
          }
        }
        releaseUse(lhs);
        releaseUse(rhs);
      } else {
        FastInst br;
        br.op = FastOpSsaJmpZero;
        br.a = reg[term.value];
        out.code.push_back(br);
        if (!falseHasCopies) {
          fixups.push_back({branchIndex, term.onFalse.block, true});
        }
        releaseUse(term.value);
      }

      if (invertBranch) {
        if (term.onFalse.block != nextBlock) {
          emitJumpToBlock(term.onFalse.block);
        }
        break;
      }

      if (trueHasCopies) {
        if (!emitParallelEdgeCopies(term.onTrue)) {
          return false;
        }
      }
      if (term.onTrue.block != nextBlock || falseHasCopies) {
        emitJumpToBlock(term.onTrue.block);
      }
      if (falseHasCopies) {
        const uint32_t falseStart = static_cast<uint32_t>(out.code.size());
        if (out.code[branchIndex].op == FastOpSsaJmpZero ||
            (out.code[branchIndex].op >= FastOpSsaJmpCmpImmEq &&
             out.code[branchIndex].op <= FastOpSsaJmpCmpImmGe)) {
          out.code[branchIndex].b = falseStart;
        } else {
          out.code[branchIndex].imm = falseStart;
        }
        if (!emitParallelEdgeCopies(term.onFalse)) {
          return false;
        }
        if (term.onFalse.block != nextBlock) {
          emitJumpToBlock(term.onFalse.block);
        }
      }
      break;
    }
    case SsaTerminatorKind::Ret: {
      FastInst ret;
      ret.op = retFastOpForSsaType(fn.returnType);
      ret.a = reg[term.value];
      out.code.push_back(ret);
      releaseUse(term.value);
      break;
    }
    case SsaTerminatorKind::RetVoid: {
      FastInst ret;
      ret.op = static_cast<uint16_t>(IrOpcode::ReturnVoid);
      out.code.push_back(ret);
      break;
    }
    case SsaTerminatorKind::Trap: {
      FastInst trap;
      trap.op = static_cast<uint16_t>(IrOpcode::Trap);
      trap.imm = term.imm;
      out.code.push_back(trap);
      break;
    }
    case SsaTerminatorKind::End: {
      FastInst end;
      end.op = FastOpMissingReturn;
      out.code.push_back(end);
      break;
    }
    case SsaTerminatorKind::None:
      return false;
    }
  }

  // Sentinel so falling off the end or jumping to it needs no bounds check.
  FastInst sentinel;
  sentinel.op = FastOpMissingReturn;
  out.code.push_back(sentinel);

  // Patch block jump fixups.
  for (const JumpFixup &fixup : fixups) {
    const uint32_t targetIp = blockStart[fixup.targetBlock];
    if (fixup.targetInB) {
      out.code[fixup.instIndex].b = targetIp;
    } else {
      out.code[fixup.instIndex].imm = targetIp;
    }
  }

  out.localCount = static_cast<size_t>(nextSlot);
  out.stackHeadroom = maxStackDepth + 2;
  return true;
}

} // namespace

bool prepareModuleFromSsa(const SsaModule &ssa,
                          const IrModule &psir,
                          std::vector<FastFunction> &functions,
                          bool forTasks) {
  if (ssa.entryIndex < 0 || static_cast<size_t>(ssa.entryIndex) >= ssa.functions.size()) {
    return false;
  }
  if (ssa.functions.size() != psir.functions.size()) {
    return false;
  }
  if (!ssa.functions[static_cast<size_t>(ssa.entryIndex)].parameterTypes.empty()) {
    return false;
  }
  if (!ssa.foreignImports.empty() || !psir.foreignImports.empty()) {
    return false;
  }
  functions.assign(ssa.functions.size(), FastFunction{});
  for (size_t i = 0; i < ssa.functions.size(); ++i) {
    if (!prepareFunctionFromSsa(
            ssa, ssa.functions[i], psir.functions[i], psir, functions[i], forTasks)) {
      return false;
    }
  }
  return true;
}

bool executeVmFastKernelFromSsa(const SsaModule &ssa,
                                const IrModule &psir,
                                VmKernelHost &host,
                                uint64_t &result,
                                std::string &error,
                                bool &executed) {
  executed = false;
  std::vector<FastFunction> functions;
  if (host.slotBytes() != IrSlotBytes || !prepareModuleFromSsa(ssa, psir, functions)) {
    return false;
  }
  executed = true;
  VmFastTask task;
  initVmFastTask(functions, static_cast<size_t>(ssa.entryIndex), {}, task);
  task.localsArena.resize(256, 0);
  VmFastRunOutcome outcome = VmFastRunOutcome::Finished;
  return runVmFastTask(psir, host, functions, task, false, result, outcome, error);
}

} // namespace primec::vm_detail
