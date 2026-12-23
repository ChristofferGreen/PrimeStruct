#include "SsaPasses.h"

#include "../IrFoldedPush.h"
#include "SsaEditor.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrPureSemantics.h"

#include <cstdint>
#include <vector>

namespace primec::ir_opt {
namespace {

SsaType pushResultType(IrOpcode pushOp) {
  switch (pushOp) {
  case IrOpcode::PushI32:
    return SsaType::I32;
  case IrOpcode::PushI64:
    return SsaType::I64;
  case IrOpcode::PushF32:
    return SsaType::F32;
  default:
    return SsaType::F64;
  }
}

struct Fold {
  SsaBlockId block;
  size_t index;
  IrOpcode pushOp;
  uint64_t imm;
  uint64_t slot;
};

class Folder {
public:
  explicit Folder(SsaFunction &function)
      : function_(function), known_(function.values.size(), false),
        slots_(function.values.size(), 0), reads_(function.values.size(), 0) {
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        for (const SsaValueId operand : instruction.operands) {
          ++reads_[operand];
        }
      }
      for (const SsaValueId operand : ssaTerminatorReads(block.terminator)) {
        ++reads_[operand];
      }
    }
  }

  // Finds the instructions to fold in the order they run, so a fold feeds the next one in the same round.
  void collect();
  bool any() const {
    return !folds_.empty();
  }
  // Rewrites them and removes the pushes nobody reads any more.
  bool apply(std::string &error);

private:
  bool constantSlot(SsaValueId value, uint64_t &slot) const;
  bool tryFold(SsaBlockId block, size_t index, const SsaInstruction &instruction);

  SsaFunction &function_;
  std::vector<bool> known_;
  std::vector<uint64_t> slots_;
  std::vector<uint32_t> reads_;
  std::vector<Fold> folds_;
};

// The slot a value holds when it is a constant: a folded result, or a push read through Casts.
bool Folder::constantSlot(SsaValueId value, uint64_t &slot) const {
  while (true) {
    if (known_[value]) {
      // The constant has to die with the fold: a value read elsewhere keeps its push, so nothing is gained.
      if (reads_[value] != 1) {
        return false;
      }
      slot = slots_[value];
      return true;
    }
    const SsaValue &entry = function_.values[value];
    if (entry.isBlockParam) {
      return false;
    }
    const SsaInstruction &instruction = function_.blocks[entry.block].instructions[entry.index];
    if (instruction.kind == SsaInstructionKind::Cast) {
      if (reads_[value] != 1) {
        return false;
      }
      value = instruction.operands[0];
      continue;
    }
    if (!ssaIsTrivialConstant(instruction) && reads_[value] != 1) {
      return false;
    }
    return ssaConstantSlot(instruction, slot);
  }
}

bool Folder::tryFold(SsaBlockId block, size_t index, const SsaInstruction &instruction) {
  if (instruction.kind != SsaInstructionKind::Op || instruction.result == SsaNoValue) {
    return false;
  }
  uint64_t result = 0;
  if (isIrFmaOpcode(instruction.op)) {
    uint64_t a = 0;
    uint64_t b = 0;
    uint64_t c = 0;
    if (instruction.operands.size() != 3 || !constantSlot(instruction.operands[0], a) ||
        !constantSlot(instruction.operands[1], b) || !constantSlot(instruction.operands[2], c)) {
      return false;
    }
    result = evalFmaOpcode(instruction.op, a, b, c);
  } else {
    const int arity = irPureOpcodeArity(instruction.op);
    if (arity == 0 || instruction.operands.size() != static_cast<size_t>(arity)) {
      return false;
    }
    uint64_t lhs = 0;
    uint64_t rhs = 0;
    if (!constantSlot(instruction.operands[0], lhs)) {
      return false;
    }
    if (arity == 2) {
      if (!constantSlot(instruction.operands[1], rhs)) {
        return false;
      }
    } else {
      rhs = lhs;
    }
    if (!irPureEvalIsPortable(instruction.op, lhs, rhs) ||
        evalPureOpcode(instruction.op, lhs, rhs, result) != IrPureEval::Ok) {
      return false;
    }
  }
  IrOpcode pushOp = IrOpcode::PushI64;
  uint64_t imm = 0;
  if (!foldedPush(instruction.op, result, pushOp, imm)) {
    return false;
  }
  known_[instruction.result] = true;
  slots_[instruction.result] = result;
  folds_.push_back({block, index, pushOp, imm, result});
  return true;
}

void Folder::collect() {
  for (size_t blockId = 0; blockId < function_.blocks.size(); ++blockId) {
    const SsaBlock &block = function_.blocks[blockId];
    for (size_t index = 0; index < block.instructions.size(); ++index) {
      tryFold(static_cast<SsaBlockId>(blockId), index, block.instructions[index]);
    }
  }
}

bool Folder::apply(std::string &error) {
  struct Insertion {
    SsaBlockId block;
    size_t index;
    SsaInstruction push;
  };
  SsaEditor editor(function_);
  std::vector<Insertion> insertions;
  std::vector<SsaValueId> seeds;
  for (const Fold &fold : folds_) {
    SsaInstruction &instruction = function_.blocks[fold.block].instructions[fold.index];
    for (const SsaValueId operand : instruction.operands) {
      seeds.push_back(operand);
    }
    const SsaType natural = pushResultType(fold.pushOp);
    SsaInstruction push;
    push.op = fold.pushOp;
    push.imm = fold.imm;
    push.debugId = instruction.debugId;
    if (function_.values[instruction.result].type == natural) {
      push.result = instruction.result;
      instruction = push;
      continue;
    }
    // The result keeps its type (a comparison is a bool, a push an i32): the push gets a value of its own and the
    // instruction becomes a Cast of it.
    const SsaValueId pushed = editor.newValue(natural);
    push.result = pushed;
    const SsaValueId result = instruction.result;
    instruction = SsaInstruction{};
    instruction.kind = SsaInstructionKind::Cast;
    instruction.debugId = push.debugId;
    instruction.operands = {pushed};
    instruction.result = result;
    insertions.push_back({fold.block, fold.index, std::move(push)});
  }
  ssaRemoveUnread(editor, &seeds);
  for (Insertion &insertion : insertions) {
    // A fold whose result a later fold consumed leaves its Cast unread and erased: its push has no reader either.
    if (editor.erased(insertion.block, insertion.index)) {
      continue;
    }
    editor.insertBefore(insertion.block, insertion.index, std::move(insertion.push));
  }
  return editor.apply(error);
}

} // namespace

bool runConstFoldSsa(SsaFunction &function,
                     const SsaModule &,
                     const IrPassContext &,
                     bool &changed,
                     std::string &error) {
  changed = false;
  Folder folder(function);
  folder.collect();
  if (!folder.any()) {
    return true;
  }
  if (!folder.apply(error)) {
    return false;
  }
  changed = true;
  return true;
}

} // namespace primec::ir_opt
