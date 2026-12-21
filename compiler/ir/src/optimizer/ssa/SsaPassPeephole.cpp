#include "SsaPasses.h"

#include "SsaEditor.h"
#include "primec/ir/IrPureSemantics.h"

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

// True when the opcode leaves a value that is already a sign-extended 32-bit integer, so a following ConvertI64ToI32 changes
// nothing.
bool producesCanonicalI32(IrOpcode op) {
  switch (op) {
  case IrOpcode::PushI32:
  case IrOpcode::ConvertI64ToI32:
  case IrOpcode::AddI32:
  case IrOpcode::SubI32:
  case IrOpcode::MulI32:
  case IrOpcode::DivI32:
  case IrOpcode::NegI32:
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

bool isIntegerConstant(const SsaFunction &function, SsaValueId value, int64_t expected) {
  const SsaInstruction *definition = ssaDefinition(function, value, true);
  if (definition == nullptr || definition->kind != SsaInstructionKind::Op ||
      definition->isStringLiteral) {
    return false;
  }
  if (definition->op == IrOpcode::PushI32) {
    return static_cast<int32_t>(definition->imm) == expected;
  }
  return definition->op == IrOpcode::PushI64 && static_cast<int64_t>(definition->imm) == expected;
}

// The value behind any Casts: the casts keep the slot, so what they read is what a comparison or a push produced.
SsaValueId stripCasts(const SsaFunction &function, SsaValueId value) {
  while (true) {
    const SsaValue &entry = function.values[value];
    if (entry.isBlockParam) {
      return value;
    }
    const SsaInstruction &instruction = function.blocks[entry.block].instructions[entry.index];
    if (instruction.kind != SsaInstructionKind::Cast) {
      return value;
    }
    value = instruction.operands[0];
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
  if (op == IrOpcode::ConvertI64ToI32) {
    const SsaInstruction *definition = ssaDefinition(function, operand(0), true);
    if (definition != nullptr && definition->kind == SsaInstructionKind::Op &&
        producesCanonicalI32(definition->op)) {
      return operand(0); // the operand is already canonical
    }
    return SsaNoValue;
  }
  if ((op == IrOpcode::CmpNeI32 || op == IrOpcode::CmpNeI64) &&
      isIntegerConstant(function, operand(1), 0)) {
    // `cmp; push 0; ne` re-tests a boolean: a comparison already yields 0 or 1, so `x != 0` is `x`.
    const SsaValueId tested = stripCasts(function, operand(0));
    const SsaInstruction *definition = ssaDefinition(function, tested, false);
    if (definition != nullptr && definition->kind == SsaInstructionKind::Op &&
        isComparison(definition->op)) {
      return tested;
    }
    return SsaNoValue;
  }
  if (isAddOrSub(op) && isIntegerConstant(function, operand(1), 0)) {
    return operand(0); // x + 0, x - 0
  }
  if (isMulOrDivide(op) && isIntegerConstant(function, operand(1), 1)) {
    return operand(0); // x * 1, x / 1
  }
  if (op == IrOpcode::NegI32 || op == IrOpcode::NegI64) {
    const SsaInstruction *definition = ssaDefinition(function, operand(0), false);
    if (definition != nullptr && definition->kind == SsaInstructionKind::Op &&
        definition->op == op) {
      return editor.resolve(definition->operands[0]); // -(-x)
    }
  }
  return SsaNoValue;
}

bool sweep(SsaFunction &function, bool &changed, std::string &error) {
  SsaEditor editor(function);
  for (SsaBlock &block : function.blocks) {
    for (SsaInstruction &instruction : block.instructions) {
      const SsaValueId identity = identityValue(function, instruction, editor);
      if (identity == SsaNoValue) {
        continue;
      }
      if (function.values[identity].type == function.values[instruction.result].type) {
        editor.replace(instruction.result, identity);
      } else {
        // The slot is the same; only how it is read differs. A Cast keeps that and emits nothing.
        instruction.kind = SsaInstructionKind::Cast;
        instruction.op = IrOpcode::PushI32;
        instruction.imm = 0;
        instruction.isStringLiteral = false;
        instruction.operands = {identity};
        editor.markChanged();
      }
    }
  }
  ssaRemoveUnread(editor, nullptr);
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
