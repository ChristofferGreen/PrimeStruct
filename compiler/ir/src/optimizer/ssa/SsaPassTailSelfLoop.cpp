#include "SsaPasses.h"

#include "SsaEditor.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include <algorithm>
#include <vector>

namespace primec::ir_opt {
namespace {

bool hasLocalAddressEscape(const SsaFunction &function) {
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &instruction : block.instructions) {
      if (instruction.kind == SsaInstructionKind::Op &&
          (instruction.op == IrOpcode::AddressOfLocal ||
           instruction.op == IrOpcode::AddressOfLocalBytes)) {
        return true;
      }
    }
  }
  return false;
}

bool isTailSelfCall(const SsaFunction &function, size_t selfIndex, const SsaBlock &block) {
  if (block.instructions.empty()) {
    return false;
  }
  const SsaInstruction &last = block.instructions.back();
  if (last.kind != SsaInstructionKind::Op || last.imm != selfIndex ||
      last.operands.size() != function.parameterTypes.size()) {
    return false;
  }
  if (function.returnType != SsaType::Void) {
    return last.op == IrOpcode::Call && last.result != SsaNoValue &&
           function.values[last.result].type == function.returnType &&
           block.terminator.kind == SsaTerminatorKind::Ret && block.terminator.value == last.result;
  }
  return (last.op == IrOpcode::CallVoid || last.op == IrOpcode::Call) &&
         last.result == SsaNoValue && block.terminator.kind == SsaTerminatorKind::RetVoid;
}

bool findPrologueEnd(const SsaFunction &function, size_t &prologueEnd) {
  const SsaBlock &entry = function.blocks[0];
  const size_t paramCount = function.parameterTypes.size();
  if (entry.params.size() != paramCount) {
    return false;
  }
  prologueEnd = 0;
  if (paramCount == 0) {
    return true;
  }

  std::vector<int64_t> paramSlot(function.values.size(), -1);
  for (size_t i = 0; i < paramCount; ++i) {
    paramSlot[entry.params[i]] = static_cast<int64_t>(i);
  }
  const auto isParam = [&](SsaValueId value) {
    return value != SsaNoValue && value < paramSlot.size() && paramSlot[value] >= 0;
  };

  for (size_t blockId = 0; blockId < function.blocks.size(); ++blockId) {
    const SsaBlock &block = function.blocks[blockId];
    for (size_t idx = 0; idx < block.instructions.size(); ++idx) {
      const SsaInstruction &instruction = block.instructions[idx];
      for (const SsaValueId operand : instruction.operands) {
        if (!isParam(operand)) {
          continue;
        }
        if (blockId != 0 || instruction.kind != SsaInstructionKind::Op ||
            instruction.op != IrOpcode::StoreLocal || instruction.operands.size() != 1 ||
            instruction.imm != static_cast<uint64_t>(paramSlot[operand])) {
          return false;
        }
        prologueEnd = std::max(prologueEnd, idx + 1);
      }
    }
    if (isParam(block.terminator.value)) {
      return false;
    }
    for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
      for (const SsaValueId arg : edge->args) {
        if (isParam(arg)) {
          return false;
        }
      }
    }
  }

  for (size_t idx = 0; idx < prologueEnd; ++idx) {
    const SsaInstruction &instruction = entry.instructions[idx];
    if (instruction.kind != SsaInstructionKind::Op || instruction.op != IrOpcode::StoreLocal ||
        instruction.operands.size() != 1 || !isParam(instruction.operands[0]) ||
        instruction.imm != static_cast<uint64_t>(paramSlot[instruction.operands[0]])) {
      return false;
    }
  }
  return true;
}

void remapTarget(SsaBranchTarget &target) {
  if (target.block != SsaNoBlock && target.block >= 1) {
    target.block += 1;
  }
}

} // namespace

bool runTailSelfLoopSsa(SsaFunction &function,
                        const SsaModule &module,
                        const IrPassContext &,
                        bool &changed,
                        std::string &error) {
  changed = false;
  if (function.isImport || function.blocks.empty()) {
    return true;
  }

  size_t selfIndex = SsaNoFunction;
  for (size_t i = 0; i < module.functions.size(); ++i) {
    if (&module.functions[i] == &function) {
      selfIndex = i;
      break;
    }
  }
  if (selfIndex == SsaNoFunction) {
    return true;
  }

  if (hasLocalAddressEscape(function)) {
    return true;
  }

  std::vector<SsaBlockId> sites;
  for (SsaBlockId blockId = 0; blockId < function.blocks.size(); ++blockId) {
    if (isTailSelfCall(function, selfIndex, function.blocks[blockId])) {
      sites.push_back(blockId);
    }
  }
  if (sites.empty()) {
    return true;
  }

  size_t prologueEnd = 0;
  if (!findPrologueEnd(function, prologueEnd)) {
    return true;
  }

  // Remap existing block references >= 1 to make room for the new loop-header block at index 1.
  for (SsaBlock &block : function.blocks) {
    SsaTerminator &terminator = block.terminator;
    if (terminator.kind == SsaTerminatorKind::Br || terminator.kind == SsaTerminatorKind::CondBr) {
      remapTarget(terminator.onTrue);
    }
    if (terminator.kind == SsaTerminatorKind::CondBr) {
      remapTarget(terminator.onFalse);
    }
  }

  SsaBlock header;
  SsaBlock &entry = function.blocks[0];
  header.instructions.assign(entry.instructions.begin() + static_cast<std::ptrdiff_t>(prologueEnd),
                             entry.instructions.end());
  header.terminator = std::move(entry.terminator);

  entry.instructions.resize(prologueEnd);
  entry.terminator = {};
  entry.terminator.kind = SsaTerminatorKind::Br;
  entry.terminator.onTrue.block = 1;
  entry.terminator.debugId = header.terminator.debugId;

  function.blocks.insert(function.blocks.begin() + 1, std::move(header));

  // Every original tail-call site block shifted by +1 (including block 0, now header at index 1).
  const size_t paramCount = function.parameterTypes.size();
  for (const SsaBlockId originalSite : sites) {
    SsaBlock &site = function.blocks[originalSite + 1];
    SsaInstruction call = std::move(site.instructions.back());
    site.instructions.pop_back();
    const uint32_t debugId = call.debugId;

    for (size_t i = 0; i < paramCount; ++i) {
      SsaInstruction store;
      store.kind = SsaInstructionKind::Op;
      store.op = IrOpcode::StoreLocal;
      store.imm = i;
      store.debugId = debugId;
      store.operands.push_back(call.operands[i]);
      store.result = SsaNoValue;
      site.instructions.push_back(std::move(store));
    }

    site.terminator = {};
    site.terminator.kind = SsaTerminatorKind::Br;
    site.terminator.onTrue.block = 1;
    site.terminator.debugId = debugId;
  }

  changed = true;
  SsaEditor editor(function);
  editor.markChanged();
  return editor.apply(error);
}

} // namespace primec::ir_opt
