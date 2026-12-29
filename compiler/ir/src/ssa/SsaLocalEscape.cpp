#include "primec/ir/ssa/SsaLocalEscape.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <unordered_map>
#include <vector>

namespace primec {
namespace {

uint32_t clampSlot(uint64_t index) {
  return static_cast<uint32_t>(std::min<uint64_t>(index, std::numeric_limits<uint32_t>::max() - 1));
}

bool isComparisonOpcode(IrOpcode op) {
  switch (op) {
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGeI32:
  case IrOpcode::CmpEqI64:
  case IrOpcode::CmpNeI64:
  case IrOpcode::CmpLtI64:
  case IrOpcode::CmpLeI64:
  case IrOpcode::CmpGtI64:
  case IrOpcode::CmpGeI64:
  case IrOpcode::CmpLtU64:
  case IrOpcode::CmpLeU64:
  case IrOpcode::CmpGtU64:
  case IrOpcode::CmpGeU64:
    return true;
  default:
    return false;
  }
}

std::optional<int64_t> foreignValueByteWidth(uint64_t imm) {
  if (imm == 0 || imm > IrForeignValueKindMax) {
    return std::nullopt;
  }
  switch (static_cast<IrForeignValueKind>(imm)) {
  case IrForeignValueKind::Bool:
  case IrForeignValueKind::I8:
  case IrForeignValueKind::U8:
    return 1;
  case IrForeignValueKind::I16:
  case IrForeignValueKind::U16:
    return 2;
  case IrForeignValueKind::I32:
  case IrForeignValueKind::U32:
  case IrForeignValueKind::F32:
    return 4;
  case IrForeignValueKind::I64:
  case IrForeignValueKind::U64:
  case IrForeignValueKind::F64:
  case IrForeignValueKind::Pointer:
    return 8;
  case IrForeignValueKind::Void:
    break;
  }
  return std::nullopt;
}

bool checkedAddI64(int64_t a, int64_t b, int64_t &out) {
  return !__builtin_add_overflow(a, b, &out);
}

bool checkedSubI64(int64_t a, int64_t b, int64_t &out) {
  return !__builtin_sub_overflow(a, b, &out);
}

struct ValueUse {
  enum class Kind : uint8_t {
    Instruction,
    BlockArg,
    Terminator,
  };
  Kind kind = Kind::Instruction;
  SsaBlockId block = SsaNoBlock;
  uint32_t index = 0;        // Instruction index (Instruction) or param index (BlockArg).
  uint32_t operandIndex = 0; // Operand index (Instruction).
};

struct AddressRoot {
  SsaValueId value = SsaNoValue;
  uint32_t slot = 0;
};

struct AddressWorkItem {
  SsaValueId value = SsaNoValue;
  int64_t byteOffset = 0;
};

IrLocalEscapeInfo pinAllSlots(IrLocalEscapeInfo info) {
  info.pinnedSlots.clear();
  info.pinnedSlots.reserve(info.localCount);
  for (uint32_t slot = 0; slot < info.localCount; ++slot) {
    info.pinnedSlots.push_back(slot);
  }
  return info;
}

void finalizePinnedSlots(IrLocalEscapeInfo &info, std::vector<uint32_t> &pinned) {
  std::sort(pinned.begin(), pinned.end());
  pinned.erase(std::unique(pinned.begin(), pinned.end()), pinned.end());
  info.pinnedSlots = std::move(pinned);
}

// Records the slot(s) touched by an access of `byteWidth` bytes at `byteOffset`.
// Returns false when the access is negative, unaligned (for full-slot ops), or out of frame.
bool noteTouchedSlots(int64_t byteOffset,
                      int64_t byteWidth,
                      bool requireSlotAlignment,
                      uint32_t localCount,
                      std::vector<uint32_t> &pinned) {
  constexpr int64_t SlotBytes = static_cast<int64_t>(IrSlotBytes);
  if (byteOffset < 0 || byteWidth <= 0) {
    return false;
  }
  if (requireSlotAlignment && (byteOffset % SlotBytes) != 0) {
    return false;
  }
  int64_t lastByte = 0;
  if (!checkedAddI64(byteOffset, byteWidth - 1, lastByte)) {
    return false;
  }
  const int64_t firstSlot = byteOffset / SlotBytes;
  const int64_t lastSlot = lastByte / SlotBytes;
  if (firstSlot < 0 || lastSlot < firstSlot ||
      static_cast<uint64_t>(lastSlot) >= static_cast<uint64_t>(localCount)) {
    return false;
  }
  for (int64_t slot = firstSlot; slot <= lastSlot; ++slot) {
    pinned.push_back(static_cast<uint32_t>(slot));
  }
  return true;
}

} // namespace

IrLocalEscapeInfo ssaLocalEscape(const SsaFunction &function) {
  IrLocalEscapeInfo info;
  std::vector<uint32_t> pinned;
  std::vector<AddressRoot> addressRoots;
  bool hasAddressOfLocalBytes = false;

  const auto noteSlot = [&info](uint32_t slot) {
    info.localCount = std::max<uint32_t>(info.localCount, slot + 1);
  };

  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &instruction : block.instructions) {
      if (instruction.kind != SsaInstructionKind::Op) {
        continue;
      }
      switch (instruction.op) {
      case IrOpcode::LoadLocal:
      case IrOpcode::StoreLocal:
        noteSlot(clampSlot(instruction.imm));
        break;
      case IrOpcode::AddressOfLocal: {
        const uint32_t slot = clampSlot(instruction.imm);
        noteSlot(slot);
        info.lowestAddressedSlot =
            info.addressTaken ? std::min(info.lowestAddressedSlot, slot) : slot;
        info.addressTaken = true;
        if (instruction.result != SsaNoValue) {
          addressRoots.push_back({instruction.result, slot});
        }
        break;
      }
      case IrOpcode::AddressOfLocalBytes: {
        const uint32_t slot = clampSlot(instruction.imm);
        noteSlot(slot);
        info.lowestAddressedSlot =
            info.addressTaken ? std::min(info.lowestAddressedSlot, slot) : slot;
        info.addressTaken = true;
        hasAddressOfLocalBytes = true;
        break;
      }
      case IrOpcode::FileReadByte: {
        const uint32_t slot = clampSlot(instruction.imm);
        noteSlot(slot);
        pinned.push_back(slot);
        break;
      }
      default:
        break;
      }
    }
  }

  if (!info.addressTaken) {
    finalizePinnedSlots(info, pinned);
    return info;
  }

  // Keep AddressOfLocalBytes conservative (machine byte layout differs across backends).
  if (hasAddressOfLocalBytes) {
    return pinAllSlots(std::move(info));
  }

  const size_t valueCount = function.values.size();
  std::vector<std::optional<int64_t>> intConstants(valueCount, std::nullopt);
  std::vector<SsaValueId> castSource(valueCount, SsaNoValue);
  std::vector<std::vector<ValueUse>> valueUses(valueCount);

  const auto resolveIntConstant = [&](SsaValueId value) -> std::optional<int64_t> {
    for (int depth = 0; depth < 8 && value != SsaNoValue && value < valueCount; ++depth) {
      if (intConstants[value].has_value()) {
        return intConstants[value];
      }
      if (castSource[value] == SsaNoValue) {
        return std::nullopt;
      }
      value = castSource[value];
    }
    return std::nullopt;
  };

  const auto addUse = [&valueUses](SsaValueId value, const ValueUse &use) {
    if (value != SsaNoValue && value < valueUses.size()) {
      valueUses[value].push_back(use);
    }
  };

  for (size_t blockId = 0; blockId < function.blocks.size(); ++blockId) {
    const SsaBlock &block = function.blocks[blockId];
    for (size_t instIdx = 0; instIdx < block.instructions.size(); ++instIdx) {
      const SsaInstruction &instruction = block.instructions[instIdx];
      if (instruction.kind == SsaInstructionKind::Cast && instruction.operands.size() == 1 &&
          instruction.result != SsaNoValue && instruction.result < valueCount) {
        castSource[instruction.result] = instruction.operands[0];
      } else if (instruction.kind == SsaInstructionKind::Op && !instruction.isStringLiteral &&
                 instruction.result != SsaNoValue && instruction.result < valueCount) {
        if (instruction.op == IrOpcode::PushI32) {
          intConstants[instruction.result] =
              static_cast<int64_t>(static_cast<int32_t>(instruction.imm));
        } else if (instruction.op == IrOpcode::PushI64) {
          intConstants[instruction.result] = static_cast<int64_t>(instruction.imm);
        }
      }
      for (size_t opIdx = 0; opIdx < instruction.operands.size(); ++opIdx) {
        addUse(instruction.operands[opIdx],
               {ValueUse::Kind::Instruction,
                static_cast<SsaBlockId>(blockId),
                static_cast<uint32_t>(instIdx),
                static_cast<uint32_t>(opIdx)});
      }
    }

    const SsaTerminator &term = block.terminator;
    if (term.value != SsaNoValue) {
      addUse(term.value, {ValueUse::Kind::Terminator, static_cast<SsaBlockId>(blockId), 0, 0});
    }
    const auto addTargetArgs = [&](const SsaBranchTarget &target) {
      if (target.block == SsaNoBlock || target.block >= function.blocks.size()) {
        return;
      }
      for (size_t argIdx = 0; argIdx < target.args.size(); ++argIdx) {
        addUse(target.args[argIdx],
               {ValueUse::Kind::BlockArg, target.block, static_cast<uint32_t>(argIdx), 0});
      }
    };
    addTargetArgs(term.onTrue);
    addTargetArgs(term.onFalse);
  }

  // Cap total work across all roots so pathological CFGs degrade cleanly to pinning all slots.
  const size_t visitBudget = std::max<size_t>(4096u, valueCount * 8u);
  size_t totalVisits = 0;
  std::unordered_map<SsaValueId, int64_t> knownOffsets;
  std::vector<AddressWorkItem> worklist;

  for (const AddressRoot &root : addressRoots) {
    knownOffsets.clear();
    worklist.clear();

    const int64_t baseOffset = static_cast<int64_t>(static_cast<uint64_t>(root.slot) * IrSlotBytes);
    knownOffsets.emplace(root.value, baseOffset);
    worklist.push_back({root.value, baseOffset});

    while (!worklist.empty()) {
      if (++totalVisits > visitBudget) {
        return pinAllSlots(std::move(info));
      }
      const AddressWorkItem item = worklist.back();
      worklist.pop_back();

      if (item.value >= valueUses.size()) {
        continue;
      }

      const auto enqueue = [&](SsaValueId nextValue, int64_t nextOffset) -> bool {
        if (nextValue == SsaNoValue || nextValue >= valueCount) {
          return true;
        }
        const auto [it, inserted] = knownOffsets.emplace(nextValue, nextOffset);
        if (!inserted) {
          // A different offset reaching the same value (e.g. a loop-carried address with a
          // non-zero stride) means we cannot assign a single constant offset to it.
          return it->second == nextOffset;
        }
        worklist.push_back({nextValue, nextOffset});
        return true;
      };

      for (const ValueUse &use : valueUses[item.value]) {
        if (use.kind == ValueUse::Kind::BlockArg) {
          const SsaBlock &targetBlock = function.blocks[use.block];
          if (use.index >= targetBlock.params.size()) {
            return pinAllSlots(std::move(info));
          }
          if (!enqueue(targetBlock.params[use.index], item.byteOffset)) {
            return pinAllSlots(std::move(info));
          }
          continue;
        }

        if (use.kind == ValueUse::Kind::Terminator) {
          // Ret (and any other terminator reading the address) escapes or is conservatively pinned.
          return pinAllSlots(std::move(info));
        }

        const SsaInstruction &inst = function.blocks[use.block].instructions[use.index];
        if (inst.kind == SsaInstructionKind::Cast) {
          if (!enqueue(inst.result, item.byteOffset)) {
            return pinAllSlots(std::move(info));
          }
          continue;
        }

        if (isComparisonOpcode(inst.op)) {
          // Pointer/integer equality or ordering comparison does not dereference or escape.
          continue;
        }

        switch (inst.op) {
        case IrOpcode::AddI64: {
          if (inst.operands.size() != 2 || inst.result == SsaNoValue) {
            return pinAllSlots(std::move(info));
          }
          const uint32_t otherIdx = use.operandIndex == 0 ? 1u : 0u;
          const SsaValueId otherVal = inst.operands[otherIdx];
          const std::optional<int64_t> delta = resolveIntConstant(otherVal);
          if (!delta.has_value()) {
            return pinAllSlots(std::move(info));
          }
          int64_t nextOffset = 0;
          if (!checkedAddI64(item.byteOffset, *delta, nextOffset)) {
            return pinAllSlots(std::move(info));
          }
          if (!enqueue(inst.result, nextOffset)) {
            return pinAllSlots(std::move(info));
          }
          break;
        }
        case IrOpcode::SubI64: {
          if (inst.operands.size() != 2 || use.operandIndex != 0 || inst.result == SsaNoValue) {
            return pinAllSlots(std::move(info));
          }
          const SsaValueId otherVal = inst.operands[1];
          const std::optional<int64_t> delta = resolveIntConstant(otherVal);
          if (!delta.has_value()) {
            return pinAllSlots(std::move(info));
          }
          int64_t nextOffset = 0;
          if (!checkedSubI64(item.byteOffset, *delta, nextOffset)) {
            return pinAllSlots(std::move(info));
          }
          if (!enqueue(inst.result, nextOffset)) {
            return pinAllSlots(std::move(info));
          }
          break;
        }
        case IrOpcode::LoadIndirect: {
          if (use.operandIndex != 0 || !noteTouchedSlots(item.byteOffset,
                                                         static_cast<int64_t>(IrSlotBytes),
                                                         /*requireSlotAlignment=*/true,
                                                         info.localCount,
                                                         pinned)) {
            return pinAllSlots(std::move(info));
          }
          break;
        }
        case IrOpcode::StoreIndirect: {
          // Operand 0 is the destination pointer; operand 1 is the value being stored (escapes!).
          if (use.operandIndex != 0 || !noteTouchedSlots(item.byteOffset,
                                                         static_cast<int64_t>(IrSlotBytes),
                                                         /*requireSlotAlignment=*/true,
                                                         info.localCount,
                                                         pinned)) {
            return pinAllSlots(std::move(info));
          }
          break;
        }
        case IrOpcode::LoadU8:
        case IrOpcode::StoreU8: {
          if (use.operandIndex != 0 || !noteTouchedSlots(item.byteOffset,
                                                         1,
                                                         /*requireSlotAlignment=*/false,
                                                         info.localCount,
                                                         pinned)) {
            return pinAllSlots(std::move(info));
          }
          break;
        }
        case IrOpcode::LoadWidth:
        case IrOpcode::StoreWidth: {
          if (use.operandIndex != 0) {
            return pinAllSlots(std::move(info));
          }
          const auto width = foreignValueByteWidth(inst.imm);
          if (!width.has_value() || !noteTouchedSlots(item.byteOffset,
                                                      *width,
                                                      /*requireSlotAlignment=*/false,
                                                      info.localCount,
                                                      pinned)) {
            return pinAllSlots(std::move(info));
          }
          break;
        }
        default:
          // Call, CallIndirect, StoreLocal, Atomic*, Heap*, File*, Print*, or any unknown op.
          return pinAllSlots(std::move(info));
        }
      }
    }
  }

  finalizePinnedSlots(info, pinned);
  return info;
}

} // namespace primec
