#include "SsaPasses.h"

#include "SsaEditor.h"

#include <cstdint>
#include <limits>
#include <map>
#include <vector>

namespace primec::ir_opt {
namespace {

struct CanonicalInstruction {
  SsaInstructionKind kind = SsaInstructionKind::Op;
  IrOpcode op = IrOpcode::PushI32;
  uint64_t imm = 0;
  bool isStringLiteral = false;
  SsaType resultType = SsaType::Void;
  std::vector<uint32_t> operands;

  auto operator<=>(const CanonicalInstruction &) const = default;
};

struct CanonicalBlock {
  std::vector<CanonicalInstruction> instructions;
  SsaTerminatorKind terminatorKind = SsaTerminatorKind::None;
  uint64_t terminatorImm = 0;
  uint32_t terminatorValue = std::numeric_limits<uint32_t>::max();

  auto operator<=>(const CanonicalBlock &) const = default;
};

bool isTerminalKind(SsaTerminatorKind kind) {
  return kind == SsaTerminatorKind::Ret || kind == SsaTerminatorKind::RetVoid ||
         kind == SsaTerminatorKind::Trap;
}

bool canonicalizeBlock(const SsaFunction &function, SsaBlockId blockId, CanonicalBlock &out) {
  const SsaBlock &block = function.blocks[blockId];
  if (blockId == 0 || !block.params.empty() || !isTerminalKind(block.terminator.kind)) {
    return false;
  }

  out = {};
  out.instructions.reserve(block.instructions.size());

  const auto localIndex = [&](SsaValueId value, uint32_t currentLimit, uint32_t &index) {
    if (value >= function.values.size()) {
      return false;
    }
    const SsaValue &entry = function.values[value];
    if (entry.isBlockParam || entry.block != blockId || entry.index >= currentLimit) {
      return false;
    }
    index = entry.index;
    return true;
  };

  for (size_t i = 0; i < block.instructions.size(); ++i) {
    const SsaInstruction &instruction = block.instructions[i];
    CanonicalInstruction canon;
    canon.kind = instruction.kind;
    canon.op = instruction.op;
    canon.imm = instruction.imm;
    canon.isStringLiteral = instruction.isStringLiteral;
    canon.resultType =
        instruction.result != SsaNoValue ? function.values[instruction.result].type : SsaType::Void;
    canon.operands.reserve(instruction.operands.size());
    for (const SsaValueId operand : instruction.operands) {
      uint32_t index = 0;
      if (!localIndex(operand, static_cast<uint32_t>(i), index)) {
        return false;
      }
      canon.operands.push_back(index);
    }
    out.instructions.push_back(std::move(canon));
  }

  out.terminatorKind = block.terminator.kind;
  out.terminatorImm = block.terminator.imm;
  if (block.terminator.value != SsaNoValue) {
    uint32_t index = 0;
    if (!localIndex(
            block.terminator.value, static_cast<uint32_t>(block.instructions.size()), index)) {
      return false;
    }
    out.terminatorValue = index;
  }
  return true;
}

} // namespace

bool runTailMergeSsa(SsaFunction &function,
                     const SsaModule &,
                     const IrPassContext &,
                     bool &changed,
                     std::string &error) {
  changed = false;
  if (function.blocks.size() < 3) {
    return true;
  }

  std::map<CanonicalBlock, SsaBlockId> canonical;
  std::vector<SsaBlockId> redirect(function.blocks.size(), SsaNoBlock);
  bool anyDuplicate = false;

  for (SsaBlockId blockId = 1; blockId < function.blocks.size(); ++blockId) {
    CanonicalBlock key;
    if (!canonicalizeBlock(function, blockId, key)) {
      continue;
    }
    const auto [it, inserted] = canonical.emplace(std::move(key), blockId);
    if (!inserted) {
      redirect[blockId] = it->second;
      anyDuplicate = true;
    }
  }
  if (!anyDuplicate) {
    return true;
  }

  for (SsaBlock &block : function.blocks) {
    SsaTerminator &terminator = block.terminator;
    if (terminator.kind == SsaTerminatorKind::Br || terminator.kind == SsaTerminatorKind::CondBr) {
      if (terminator.onTrue.block < redirect.size() &&
          redirect[terminator.onTrue.block] != SsaNoBlock) {
        terminator.onTrue.block = redirect[terminator.onTrue.block];
        changed = true;
      }
    }
    if (terminator.kind == SsaTerminatorKind::CondBr) {
      if (terminator.onFalse.block < redirect.size() &&
          redirect[terminator.onFalse.block] != SsaNoBlock) {
        terminator.onFalse.block = redirect[terminator.onFalse.block];
        changed = true;
      }
    }
  }

  if (!changed) {
    return true;
  }
  ssaRemoveUnreachableBlocks(function);
  SsaEditor editor(function);
  editor.markChanged();
  return editor.apply(error);
}

} // namespace primec::ir_opt
