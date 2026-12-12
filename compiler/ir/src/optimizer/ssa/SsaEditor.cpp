#include "SsaEditor.h"

#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrPureSemantics.h"

#include <algorithm>
#include <utility>

namespace primec::ir_opt {

SsaEditor::SsaEditor(SsaFunction &function)
    : function_(function), originalValues_(function.values.size()) {
  replacement_.assign(function.values.size(), SsaNoValue);
  erased_.resize(function.blocks.size());
  for (size_t block = 0; block < function.blocks.size(); ++block) {
    erased_[block].assign(function.blocks[block].instructions.size(), false);
  }
}

SsaValueId SsaEditor::resolve(SsaValueId value) const {
  while (value < replacement_.size() && replacement_[value] != SsaNoValue) {
    value = replacement_[value];
  }
  return value;
}

void SsaEditor::replace(SsaValueId from, SsaValueId to) {
  to = resolve(to);
  if (from == to) {
    return;
  }
  replacement_[from] = to;
  changed_ = true;
}

void SsaEditor::erase(SsaBlockId block, size_t index) {
  if (!erased_[block][index]) {
    erased_[block][index] = true;
    changed_ = true;
  }
}

SsaValueId SsaEditor::newValue(SsaType type) {
  // The block and index are set when the edits are applied.
  const SsaValueId id = function_.addValue(type, false, 0, 0);
  replacement_.push_back(SsaNoValue);
  return id;
}

void SsaEditor::insertBefore(SsaBlockId block, size_t index, SsaInstruction instruction) {
  insertions_.push_back({block, index, std::move(instruction)});
  changed_ = true;
}

bool SsaEditor::apply(std::string &error) {
  if (!changed_) {
    return true;
  }
  // Instructions are rebuilt block by block: survivors in order, the insertions placed before their anchor.
  std::stable_sort(
      insertions_.begin(), insertions_.end(), [](const Insertion &a, const Insertion &b) {
        return a.block != b.block ? a.block < b.block : a.index < b.index;
      });
  size_t nextInsertion = 0;
  for (size_t blockId = 0; blockId < function_.blocks.size(); ++blockId) {
    SsaBlock &block = function_.blocks[blockId];
    std::vector<SsaInstruction> rebuilt;
    rebuilt.reserve(block.instructions.size());
    for (size_t index = 0; index <= block.instructions.size(); ++index) {
      while (nextInsertion < insertions_.size() && insertions_[nextInsertion].block == blockId &&
             insertions_[nextInsertion].index == index) {
        rebuilt.push_back(std::move(insertions_[nextInsertion].instruction));
        ++nextInsertion;
      }
      if (index < block.instructions.size() && !erased_[blockId][index]) {
        rebuilt.push_back(std::move(block.instructions[index]));
      }
    }
    block.instructions = std::move(rebuilt);
  }

  // Number the values again in definition order, and read every use through the replacements.
  std::vector<SsaValueId> renumbered(function_.values.size(), SsaNoValue);
  std::vector<SsaValue> values;
  values.reserve(function_.values.size());
  const auto define = [&](SsaValueId old, bool isParam, SsaBlockId block, uint32_t index) {
    renumbered[old] = static_cast<SsaValueId>(values.size());
    SsaValue value = function_.values[old];
    value.isBlockParam = isParam;
    value.block = block;
    value.index = index;
    values.push_back(value);
  };
  for (size_t blockId = 0; blockId < function_.blocks.size(); ++blockId) {
    const SsaBlock &block = function_.blocks[blockId];
    for (size_t index = 0; index < block.params.size(); ++index) {
      define(block.params[index],
             true,
             static_cast<SsaBlockId>(blockId),
             static_cast<uint32_t>(index));
    }
    for (size_t index = 0; index < block.instructions.size(); ++index) {
      if (block.instructions[index].result != SsaNoValue) {
        define(block.instructions[index].result,
               false,
               static_cast<SsaBlockId>(blockId),
               static_cast<uint32_t>(index));
      }
    }
  }
  bool ok = true;
  const auto remap = [&](SsaValueId &value) {
    if (value == SsaNoValue) {
      return;
    }
    const SsaValueId target = renumbered[resolve(value)];
    if (target == SsaNoValue) {
      ok = false;
      return;
    }
    value = target;
  };
  for (SsaBlock &block : function_.blocks) {
    for (SsaValueId &param : block.params) {
      param = renumbered[param];
    }
    for (SsaInstruction &instruction : block.instructions) {
      for (SsaValueId &operand : instruction.operands) {
        remap(operand);
      }
      if (instruction.result != SsaNoValue) {
        instruction.result = renumbered[instruction.result];
      }
    }
    SsaTerminator &terminator = block.terminator;
    remap(terminator.value);
    for (SsaBranchTarget *edge : {&terminator.onTrue, &terminator.onFalse}) {
      for (SsaValueId &argument : edge->args) {
        remap(argument);
      }
    }
  }
  if (!ok) {
    error = "function " + function_.name +
            ": a value is read after the instruction that makes it was removed";
    return false;
  }
  function_.values = std::move(values);
  return true;
}

namespace {

bool isDivision(IrOpcode op) {
  return op == IrOpcode::DivI32 || op == IrOpcode::DivI64 || op == IrOpcode::DivU64;
}

// An instruction whose result is all it does: nothing observable is lost when nobody reads the result. Division is
// left out because it faults on zero, unless the divisor is the constant one.
bool isRemovableWhenUnused(const SsaFunction &function, const SsaInstruction &instruction) {
  if (instruction.kind == SsaInstructionKind::Cast) {
    return true;
  }
  switch (instruction.op) {
  case IrOpcode::PushI32:
  case IrOpcode::PushI64:
  case IrOpcode::PushF32:
  case IrOpcode::PushF64:
  case IrOpcode::PushArgc:
  case IrOpcode::LoadLocal:
  case IrOpcode::AddressOfLocal:
    return true;
  default:
    if (isDivision(instruction.op) && instruction.operands.size() == 2) {
      const SsaInstruction *divisor = ssaDefinition(function, instruction.operands[1], true);
      uint64_t slot = 0;
      return divisor != nullptr && ssaConstantSlot(*divisor, slot) && slot == 1;
    }
    return isIrPureOpcode(instruction.op);
  }
}

} // namespace

const SsaInstruction *
ssaDefinition(const SsaFunction &function, SsaValueId value, bool throughCasts) {
  while (true) {
    const SsaValue &entry = function.values[value];
    if (entry.isBlockParam) {
      return nullptr;
    }
    const SsaInstruction &instruction = function.blocks[entry.block].instructions[entry.index];
    if (throughCasts && instruction.kind == SsaInstructionKind::Cast) {
      value = instruction.operands[0];
      continue;
    }
    return &instruction;
  }
}

std::vector<SsaValueId> ssaTerminatorReads(const SsaTerminator &terminator) {
  std::vector<SsaValueId> reads;
  if (terminator.value != SsaNoValue) {
    reads.push_back(terminator.value);
  }
  reads.insert(reads.end(), terminator.onTrue.args.begin(), terminator.onTrue.args.end());
  reads.insert(reads.end(), terminator.onFalse.args.begin(), terminator.onFalse.args.end());
  return reads;
}

bool ssaConstantSlot(const SsaInstruction &instruction, uint64_t &slot) {
  if (instruction.kind != SsaInstructionKind::Op || instruction.isStringLiteral) {
    return false;
  }
  const IrOpCategory category = irOpcodeCategory(instruction.op);
  if (category != IrOpCategory::ConstInt && category != IrOpCategory::ConstFloat) {
    return false;
  }
  slot = instruction.op == IrOpcode::PushI32
             ? static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(instruction.imm)))
             : instruction.imm;
  return true;
}

// Removes the instructions nobody reads and whose only effect is their result, the ones the rewrites leave behind
// included. A removed instruction stops reading its operands, which can free those in turn.
void ssaRemoveUnread(SsaEditor &editor, const std::vector<SsaValueId> *seeds) {
  SsaFunction &function = editor.function();
  std::vector<uint32_t> reads(function.values.size(), 0);
  const auto count = [&](SsaValueId value) {
    if (value != SsaNoValue) {
      ++reads[editor.resolve(value)];
    }
  };
  for (size_t blockIndex = 0; blockIndex < function.blocks.size(); ++blockIndex) {
    const SsaBlock &block = function.blocks[blockIndex];
    for (size_t index = 0; index < block.instructions.size(); ++index) {
      if (editor.erased(static_cast<SsaBlockId>(blockIndex), index)) {
        continue; // an instruction that is already going reads nothing
      }
      for (const SsaValueId operand : block.instructions[index].operands) {
        count(operand);
      }
    }
    count(block.terminator.value);
    for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
      for (const SsaValueId argument : edge->args) {
        count(argument);
      }
    }
  }
  std::vector<SsaValueId> work;
  if (seeds != nullptr) {
    for (const SsaValueId seed : *seeds) {
      const SsaValueId root = editor.resolve(seed);
      if (reads[root] == 0) {
        work.push_back(root);
      }
    }
  } else {
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        if (instruction.result != SsaNoValue && reads[instruction.result] == 0) {
          work.push_back(instruction.result);
        }
      }
    }
  }
  while (!work.empty()) {
    const SsaValueId value = work.back();
    work.pop_back();
    const SsaValue &entry = function.values[value];
    if (editor.pending(value) || entry.isBlockParam || editor.erased(entry.block, entry.index)) {
      continue;
    }
    const SsaInstruction &instruction = function.blocks[entry.block].instructions[entry.index];
    if (!isRemovableWhenUnused(function, instruction)) {
      continue;
    }
    editor.erase(entry.block, entry.index);
    for (const SsaValueId operand : instruction.operands) {
      const SsaValueId root = editor.resolve(operand);
      if (--reads[root] == 0) {
        work.push_back(root);
      }
    }
  }
}

bool ssaRemoveUnreachableBlocks(SsaFunction &function) {
  std::vector<bool> reached(function.blocks.size(), false);
  std::vector<SsaBlockId> work = {0};
  reached[0] = true;
  while (!work.empty()) {
    const SsaBlockId block = work.back();
    work.pop_back();
    for (const SsaBlockId next : ssaSuccessors(function.blocks[block])) {
      if (!reached[next]) {
        reached[next] = true;
        work.push_back(next);
      }
    }
  }
  std::vector<SsaBlockId> renumbered(function.blocks.size(), SsaNoBlock);
  std::vector<SsaBlock> kept;
  for (size_t block = 0; block < function.blocks.size(); ++block) {
    if (reached[block]) {
      renumbered[block] = static_cast<SsaBlockId>(kept.size());
      kept.push_back(std::move(function.blocks[block]));
    }
  }
  if (kept.size() == function.blocks.size()) {
    function.blocks = std::move(kept);
    return false;
  }
  for (SsaBlock &block : kept) {
    SsaTerminator &terminator = block.terminator;
    if (terminator.kind == SsaTerminatorKind::Br || terminator.kind == SsaTerminatorKind::CondBr) {
      terminator.onTrue.block = renumbered[terminator.onTrue.block];
    }
    if (terminator.kind == SsaTerminatorKind::CondBr) {
      terminator.onFalse.block = renumbered[terminator.onFalse.block];
    }
  }
  function.blocks = std::move(kept);
  return true;
}

} // namespace primec::ir_opt
