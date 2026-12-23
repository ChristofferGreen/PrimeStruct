#include "SsaPasses.h"

#include "SsaEditor.h"
#include "primec/ir/IrPureSemantics.h"

#include <bit>
#include <cstdint>
#include <vector>

namespace primec::ir_opt {
namespace {

// Rounds of rewriting and clean-up; a rewrite can expose another (a removed `+ 0` leaves a push nobody reads).
constexpr int MaxSweeps = 16;

bool isComparison(IrOpcode op) {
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
  case IrOpcode::CmpEqF32:
  case IrOpcode::CmpNeF32:
  case IrOpcode::CmpLtF32:
  case IrOpcode::CmpLeF32:
  case IrOpcode::CmpGtF32:
  case IrOpcode::CmpGeF32:
  case IrOpcode::CmpEqF64:
  case IrOpcode::CmpNeF64:
  case IrOpcode::CmpLtF64:
  case IrOpcode::CmpLeF64:
  case IrOpcode::CmpGtF64:
  case IrOpcode::CmpGeF64:
    return true;
  default:
    return false;
  }
}

bool isDivision(IrOpcode op) {
  return op == IrOpcode::DivI32 || op == IrOpcode::DivI64 || op == IrOpcode::DivU64;
}

// True when the opcode leaves a value that is already a sign-extended 32-bit integer, so a following SextI32 changes
// nothing.
bool producesCanonicalI32(IrOpcode op) {
  switch (op) {
  case IrOpcode::PushI32:
  case IrOpcode::SextI32:
  case IrOpcode::ShlI32:
  case IrOpcode::ShrI32:
  case IrOpcode::ConvertF32ToI32:
  case IrOpcode::ConvertF64ToI32:
  case IrOpcode::LoadStringByte:
  case IrOpcode::LoadStringByteDynamic:
    return true;
  default:
    return isComparison(op);
  }
}

// Safe wrapper around ssaDefinition that never reads pending (unapplied) values from editor.
const SsaInstruction *peepholeDef(const SsaFunction &function,
                                  const SsaEditor &editor,
                                  SsaValueId value,
                                  bool throughCasts) {
  while (true) {
    if (editor.pending(value)) {
      return nullptr;
    }
    const SsaValue &entry = function.values[value];
    if (entry.isBlockParam) {
      return nullptr;
    }
    const SsaInstruction &instruction = function.blocks[entry.block].instructions[entry.index];
    if (throughCasts && instruction.kind == SsaInstructionKind::Cast) {
      if (instruction.operands.empty()) {
        return nullptr;
      }
      value = editor.resolve(instruction.operands[0]);
      continue;
    }
    return &instruction;
  }
}

bool getIntegerConstant(const SsaFunction &function,
                        const SsaEditor &editor,
                        SsaValueId value,
                        uint64_t &slot) {
  const SsaInstruction *definition = peepholeDef(function, editor, value, true);
  if (definition == nullptr || definition->kind != SsaInstructionKind::Op ||
      definition->isStringLiteral) {
    return false;
  }
  if (definition->op == IrOpcode::PushI32) {
    slot = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(definition->imm)));
    return true;
  }
  if (definition->op == IrOpcode::PushI64) {
    slot = definition->imm;
    return true;
  }
  return false;
}

bool isIntegerConstant(const SsaFunction &function,
                       const SsaEditor &editor,
                       SsaValueId value,
                       int64_t expected) {
  uint64_t slot = 0;
  return getIntegerConstant(function, editor, value, slot) &&
         slot == static_cast<uint64_t>(expected);
}

// Returns k when `slot == 2^k` and `1 <= k <= maxShift`, otherwise -1.
int powerOfTwoShift(uint64_t slot, int maxShift) {
  if (slot < 2 || (slot & (slot - 1)) != 0) {
    return -1;
  }
  const int shift = std::countr_zero(slot);
  return shift <= maxShift ? shift : -1;
}

bool producesZeroExtendedU8(const SsaFunction &function,
                            const SsaEditor &editor,
                            SsaValueId value) {
  const SsaInstruction *definition = peepholeDef(function, editor, value, true);
  if (definition == nullptr || definition->kind != SsaInstructionKind::Op ||
      definition->isStringLiteral) {
    return false;
  }
  switch (definition->op) {
  case IrOpcode::ZextU8:
  case IrOpcode::LoadStringByte:
  case IrOpcode::LoadStringByteDynamic:
    return true;
  case IrOpcode::PushI32:
  case IrOpcode::PushI64: {
    uint64_t slot = 0;
    return getIntegerConstant(function, editor, value, slot) && slot <= 255u;
  }
  default:
    return false;
  }
}

void rewriteToZero(SsaInstruction &instruction, IrOpcode pushOp, SsaEditor &editor) {
  instruction.kind = SsaInstructionKind::Op;
  instruction.op = pushOp;
  instruction.imm = 0;
  instruction.isStringLiteral = false;
  instruction.operands.clear();
  editor.markChanged();
}

// Rewrites an instruction to `shiftOp(base, PushI32 k)`.
void rewriteToShift(SsaBlockId blockId,
                    size_t index,
                    SsaInstruction &instruction,
                    IrOpcode shiftOp,
                    SsaValueId base,
                    int shift,
                    SsaEditor &editor) {
  const SsaValueId shiftValue = editor.newValue(SsaType::I32);
  SsaInstruction pushShift;
  pushShift.kind = SsaInstructionKind::Op;
  pushShift.op = IrOpcode::PushI32;
  pushShift.imm = static_cast<uint64_t>(static_cast<uint32_t>(shift));
  pushShift.debugId = instruction.debugId;
  pushShift.result = shiftValue;
  editor.insertBefore(blockId, index, std::move(pushShift));

  instruction.kind = SsaInstructionKind::Op;
  instruction.op = shiftOp;
  instruction.imm = 0;
  instruction.isStringLiteral = false;
  instruction.operands = {base, shiftValue};
  editor.markChanged();
}

// The value behind any Casts: the casts keep the slot, so what they read is what a comparison or a push produced.
SsaValueId stripCasts(const SsaFunction &function, const SsaEditor &editor, SsaValueId value) {
  while (true) {
    if (editor.pending(value)) {
      return value;
    }
    const SsaValue &entry = function.values[value];
    if (entry.isBlockParam) {
      return value;
    }
    const SsaInstruction &instruction = function.blocks[entry.block].instructions[entry.index];
    if (instruction.kind != SsaInstructionKind::Cast) {
      return value;
    }
    value = editor.resolve(instruction.operands[0]);
  }
}

bool isAddOrSub(IrOpcode op) {
  return op == IrOpcode::AddI32 || op == IrOpcode::AddI64 || op == IrOpcode::SubI32 ||
         op == IrOpcode::SubI64;
}

bool isMulOrDivide(IrOpcode op) {
  return op == IrOpcode::MulI32 || op == IrOpcode::MulI64 || isDivision(op);
}

// The value `instruction` can be read as instead of its result, or SsaNoValue.
SsaValueId identityValue(const SsaFunction &function,
                         const SsaInstruction &instruction,
                         const SsaEditor &editor) {
  if (instruction.kind != SsaInstructionKind::Op || instruction.result == SsaNoValue) {
    return SsaNoValue;
  }
  const auto operand = [&](size_t index) { return editor.resolve(instruction.operands[index]); };
  const IrOpcode op = instruction.op;
  if (op == IrOpcode::SextI32) {
    const SsaInstruction *definition = peepholeDef(function, editor, operand(0), true);
    if (definition != nullptr && definition->kind == SsaInstructionKind::Op &&
        producesCanonicalI32(definition->op)) {
      return operand(0); // the operand is already canonical
    }
    return SsaNoValue;
  }
  if (op == IrOpcode::ZextU8) {
    if (producesZeroExtendedU8(function, editor, operand(0))) {
      return operand(0); // already zero-extended to 0..255
    }
    return SsaNoValue;
  }
  if ((op == IrOpcode::CmpNeI32 || op == IrOpcode::CmpNeI64) &&
      isIntegerConstant(function, editor, operand(1), 0)) {
    // `cmp; push 0; ne` re-tests a boolean: a comparison already yields 0 or 1, so `x != 0` is `x`.
    const SsaValueId tested = stripCasts(function, editor, operand(0));
    const SsaInstruction *definition = peepholeDef(function, editor, tested, false);
    if (definition != nullptr && definition->kind == SsaInstructionKind::Op &&
        isComparison(definition->op)) {
      return tested;
    }
    return SsaNoValue;
  }
  if (isAddOrSub(op) && isIntegerConstant(function, editor, operand(1), 0)) {
    return operand(0); // x + 0, x - 0
  }
  if (isMulOrDivide(op) && isIntegerConstant(function, editor, operand(1), 1)) {
    return operand(0); // x * 1, x / 1
  }
  if (op == IrOpcode::AndI32 || op == IrOpcode::AndI64) {
    if (operand(0) == operand(1)) {
      return operand(0); // x & x
    }
    return SsaNoValue;
  }
  if (op == IrOpcode::OrI32 || op == IrOpcode::OrI64) {
    if (operand(0) == operand(1) || isIntegerConstant(function, editor, operand(1), 0)) {
      return operand(0); // x | x, x | 0
    }
    if (isIntegerConstant(function, editor, operand(0), 0)) {
      return operand(1); // 0 | x
    }
    return SsaNoValue;
  }
  if (op == IrOpcode::XorI32 || op == IrOpcode::XorI64) {
    if (isIntegerConstant(function, editor, operand(1), 0)) {
      return operand(0); // x ^ 0
    }
    if (isIntegerConstant(function, editor, operand(0), 0)) {
      return operand(1); // 0 ^ x
    }
    return SsaNoValue;
  }
  if (op == IrOpcode::NegI32 || op == IrOpcode::NegI64) {
    const SsaInstruction *definition = peepholeDef(function, editor, operand(0), false);
    if (definition != nullptr && definition->kind == SsaInstructionKind::Op &&
        definition->op == op) {
      return editor.resolve(definition->operands[0]); // -(-x)
    }
  }
  return SsaNoValue;
}

// Rewrites SextI32(MulI32(x, 2^k)) or SextI32(MulI32(2^k, x)) -> ShlI32(x, k) for k in 1..30.
// MulI32 computes a full 64-bit product (for address arithmetic), so only when wrapped by
// SextI32 is it bit-for-bit equal to ShlI32 (which truncates to 32 bits and sign-extends).
bool rewriteSextMul(SsaBlockId blockId,
                    size_t index,
                    SsaInstruction &instruction,
                    const SsaFunction &function,
                    SsaEditor &editor) {
  if (instruction.kind != SsaInstructionKind::Op || instruction.op != IrOpcode::SextI32 ||
      instruction.result == SsaNoValue) {
    return false;
  }
  const SsaValueId arg = editor.resolve(instruction.operands[0]);
  const SsaInstruction *def = peepholeDef(function, editor, arg, true);
  if (def == nullptr || def->kind != SsaInstructionKind::Op || def->op != IrOpcode::MulI32) {
    return false;
  }
  uint64_t slot = 0;
  const SsaValueId lhs = editor.resolve(def->operands[0]);
  const SsaValueId rhs = editor.resolve(def->operands[1]);
  if (getIntegerConstant(function, editor, rhs, slot)) {
    const int shift = powerOfTwoShift(slot, 30);
    if (shift > 0) {
      rewriteToShift(blockId, index, instruction, IrOpcode::ShlI32, lhs, shift, editor);
      return true;
    }
  }
  if (getIntegerConstant(function, editor, lhs, slot)) {
    const int shift = powerOfTwoShift(slot, 30);
    if (shift > 0) {
      rewriteToShift(blockId, index, instruction, IrOpcode::ShlI32, rhs, shift, editor);
      return true;
    }
  }
  return false;
}

// Rewrites constant-zero collapses and power-of-two strength reductions in place.
// Returns true when new instructions were inserted via editor.insertBefore.
bool rewriteAlgebraic(SsaBlockId blockId,
                      size_t index,
                      SsaInstruction &instruction,
                      const SsaFunction &function,
                      SsaEditor &editor) {
  if (instruction.kind != SsaInstructionKind::Op || instruction.result == SsaNoValue ||
      instruction.operands.size() != 2) {
    return false;
  }
  const IrOpcode op = instruction.op;
  const SsaValueId lhs = editor.resolve(instruction.operands[0]);
  const SsaValueId rhs = editor.resolve(instruction.operands[1]);

  // Constant-zero collapses (integer/bitwise only; never floats).
  switch (op) {
  case IrOpcode::MulI32:
  case IrOpcode::AndI32:
    if (isIntegerConstant(function, editor, lhs, 0) ||
        isIntegerConstant(function, editor, rhs, 0)) {
      rewriteToZero(instruction, IrOpcode::PushI32, editor);
      return false;
    }
    break;
  case IrOpcode::MulI64:
  case IrOpcode::AndI64:
    if (isIntegerConstant(function, editor, lhs, 0) ||
        isIntegerConstant(function, editor, rhs, 0)) {
      rewriteToZero(instruction, IrOpcode::PushI64, editor);
      return false;
    }
    break;
  case IrOpcode::SubI32:
  case IrOpcode::XorI32:
    if (lhs == rhs) {
      rewriteToZero(instruction, IrOpcode::PushI32, editor);
      return false;
    }
    break;
  case IrOpcode::SubI64:
  case IrOpcode::XorI64:
    if (lhs == rhs) {
      rewriteToZero(instruction, IrOpcode::PushI64, editor);
      return false;
    }
    break;
  default:
    break;
  }

  // Power-of-two strength reductions (exact on all 64-bit slots).
  if (op == IrOpcode::MulI32) {
    uint64_t slot = 0;
    SsaValueId base = SsaNoValue;
    int shift = -1;
    if (getIntegerConstant(function, editor, rhs, slot)) {
      shift = powerOfTwoShift(slot, 30);
      base = lhs;
    }
    if (shift <= 0 && getIntegerConstant(function, editor, lhs, slot)) {
      shift = powerOfTwoShift(slot, 30);
      base = rhs;
    }
    if (shift > 0) {
      // Bare MulI32 multiplies the full 64-bit slots (lowering uses it for address arithmetic),
      // so ShlI64 matches bit-for-bit on all inputs. Casts keep SSA types valid and emit nothing.
      const SsaValueId baseI64 = editor.newValue(SsaType::I64);
      SsaInstruction castIn;
      castIn.kind = SsaInstructionKind::Cast;
      castIn.op = IrOpcode::PushI32;
      castIn.debugId = instruction.debugId;
      castIn.operands = {base};
      castIn.result = baseI64;
      editor.insertBefore(blockId, index, std::move(castIn));

      const SsaValueId shiftValue = editor.newValue(SsaType::I32);
      SsaInstruction pushShift;
      pushShift.kind = SsaInstructionKind::Op;
      pushShift.op = IrOpcode::PushI32;
      pushShift.imm = static_cast<uint64_t>(static_cast<uint32_t>(shift));
      pushShift.debugId = instruction.debugId;
      pushShift.result = shiftValue;
      editor.insertBefore(blockId, index, std::move(pushShift));

      const SsaValueId shiftedI64 = editor.newValue(SsaType::I64);
      SsaInstruction shl;
      shl.kind = SsaInstructionKind::Op;
      shl.op = IrOpcode::ShlI64;
      shl.debugId = instruction.debugId;
      shl.operands = {baseI64, shiftValue};
      shl.result = shiftedI64;
      editor.insertBefore(blockId, index, std::move(shl));

      instruction.kind = SsaInstructionKind::Cast;
      instruction.op = IrOpcode::PushI32;
      instruction.imm = 0;
      instruction.isStringLiteral = false;
      instruction.operands = {shiftedI64};
      editor.markChanged();
      return true;
    }
  } else if (op == IrOpcode::MulI64) {
    uint64_t slot = 0;
    if (getIntegerConstant(function, editor, rhs, slot)) {
      const int shift = powerOfTwoShift(slot, 62);
      if (shift > 0) {
        rewriteToShift(blockId, index, instruction, IrOpcode::ShlI64, lhs, shift, editor);
        return true;
      }
    }
    if (getIntegerConstant(function, editor, lhs, slot)) {
      const int shift = powerOfTwoShift(slot, 62);
      if (shift > 0) {
        rewriteToShift(blockId, index, instruction, IrOpcode::ShlI64, rhs, shift, editor);
        return true;
      }
    }
  } else if (op == IrOpcode::DivU64) {
    // Only unsigned DivU64; signed DivI32/DivI64 round toward zero and must not become shifts.
    uint64_t slot = 0;
    if (getIntegerConstant(function, editor, rhs, slot)) {
      const int shift = powerOfTwoShift(slot, 63);
      if (shift > 0) {
        rewriteToShift(blockId, index, instruction, IrOpcode::ShrU64, lhs, shift, editor);
        return true;
      }
    }
  }

  return false;
}

bool sweep(SsaFunction &function, bool &changed, std::string &error) {
  SsaEditor editor(function);
  bool inserted = false;
  // Phase 1: identities and SextI32(MulI32(x, 2^k)) -> ShlI32(x, k) before bare MulI32 rewrites.
  for (size_t blockId = 0; blockId < function.blocks.size(); ++blockId) {
    SsaBlock &block = function.blocks[blockId];
    for (size_t index = 0; index < block.instructions.size(); ++index) {
      SsaInstruction &instruction = block.instructions[index];
      const SsaValueId identity = identityValue(function, instruction, editor);
      if (identity != SsaNoValue) {
        if (function.values[identity].type == function.values[instruction.result].type) {
          editor.replace(instruction.result, identity);
        } else {
          // The slot is the same; only how it is read differs. A Cast keeps that and emits
          // nothing.
          instruction.kind = SsaInstructionKind::Cast;
          instruction.op = IrOpcode::PushI32;
          instruction.imm = 0;
          instruction.isStringLiteral = false;
          instruction.operands = {identity};
          editor.markChanged();
        }
        continue;
      }
      if (rewriteSextMul(static_cast<SsaBlockId>(blockId), index, instruction, function, editor)) {
        inserted = true;
      }
    }
  }
  // Phase 2: constant-zero collapses and bare power-of-two strength reductions.
  if (!inserted) {
    for (size_t blockId = 0; blockId < function.blocks.size(); ++blockId) {
      SsaBlock &block = function.blocks[blockId];
      for (size_t index = 0; index < block.instructions.size(); ++index) {
        if (rewriteAlgebraic(static_cast<SsaBlockId>(blockId),
                             index,
                             block.instructions[index],
                             function,
                             editor)) {
          inserted = true;
        }
      }
    }
  }
  // ssaRemoveUnread only scans instructions already in blocks, not pending editor insertions.
  // Defer dead-code cleanup to the next sweep round when new instructions were inserted.
  if (!inserted) {
    ssaRemoveUnread(editor, nullptr);
  }
  changed = editor.changed();
  return editor.apply(error);
}

} // namespace

bool runPeepholeSsa(SsaFunction &function,
                    const SsaModule &,
                    const IrPassContext &,
                    bool &changed,
                    std::string &error) {
  changed = false;
  for (int round = 0; round < MaxSweeps; ++round) {
    bool swept = false;
    if (!sweep(function, swept, error)) {
      return false;
    }
    if (!swept) {
      break;
    }
    changed = true;
  }
  return true;
}

} // namespace primec::ir_opt
