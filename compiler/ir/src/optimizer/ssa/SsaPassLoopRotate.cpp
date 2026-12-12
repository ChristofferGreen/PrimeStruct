#include "SsaPasses.h"

#include "SsaEditor.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace primec::ir_opt {
namespace {

// The integer comparison that is true exactly when `op` is false.
std::optional<IrOpcode> invertedComparison(IrOpcode op) {
  switch (op) {
  case IrOpcode::CmpEqI32:
    return IrOpcode::CmpNeI32;
  case IrOpcode::CmpNeI32:
    return IrOpcode::CmpEqI32;
  case IrOpcode::CmpLtI32:
    return IrOpcode::CmpGeI32;
  case IrOpcode::CmpGeI32:
    return IrOpcode::CmpLtI32;
  case IrOpcode::CmpLeI32:
    return IrOpcode::CmpGtI32;
  case IrOpcode::CmpGtI32:
    return IrOpcode::CmpLeI32;
  case IrOpcode::CmpEqI64:
    return IrOpcode::CmpNeI64;
  case IrOpcode::CmpNeI64:
    return IrOpcode::CmpEqI64;
  case IrOpcode::CmpLtI64:
    return IrOpcode::CmpGeI64;
  case IrOpcode::CmpGeI64:
    return IrOpcode::CmpLtI64;
  case IrOpcode::CmpLeI64:
    return IrOpcode::CmpGtI64;
  case IrOpcode::CmpGtI64:
    return IrOpcode::CmpLeI64;
  case IrOpcode::CmpLtU64:
    return IrOpcode::CmpGeU64;
  case IrOpcode::CmpGeU64:
    return IrOpcode::CmpLtU64;
  case IrOpcode::CmpLeU64:
    return IrOpcode::CmpGtU64;
  case IrOpcode::CmpGtU64:
    return IrOpcode::CmpLeU64;
  default:
    return std::nullopt;
  }
}

bool isPurePush(const SsaInstruction &instruction) {
  return instruction.kind == SsaInstructionKind::Op &&
         (instruction.op == IrOpcode::LoadLocal || instruction.op == IrOpcode::PushI32 ||
          instruction.op == IrOpcode::PushI64);
}

// A loop whose test sits in its header block:
//
//   H:  v1 = push a; v2 = push b; c = Cmp v1, v2; cond_br c, Body, Exit
//       ...
//   L:  br H                                        (Exit is the block after L)
//
// runs a taken jump per iteration on top of the test. Rotated, the back edge is the test itself, with the comparison
// inverted so that the branch leaves the loop when the original condition fails:
//
//   L:  v1' = push a; v2' = push b; c' = InvertedCmp v1', v2'; cond_br c', Exit, Body
//
// The header stays for the first entry. Only a header of two pure pushes and one integer comparison qualifies, so the
// copy is as cheap as the jump it replaces.
struct Rotation {
  SsaBlockId latch = 0;
  SsaBlockId header = 0;
  IrOpcode inverted = IrOpcode::CmpEqI32;
};

std::vector<Rotation> findRotations(const SsaFunction &function) {
  std::vector<Rotation> rotations;
  for (SsaBlockId latch = 1; latch < function.blocks.size(); ++latch) {
    const SsaTerminator &back = function.blocks[latch].terminator;
    if (back.kind != SsaTerminatorKind::Br || !back.onTrue.args.empty() ||
        back.onTrue.block >= latch) {
      continue;
    }
    const SsaBlockId header = back.onTrue.block;
    const SsaBlock &test = function.blocks[header];
    const SsaTerminator &branch = test.terminator;
    if (header == 0 || !test.params.empty() || test.instructions.size() != 3 ||
        branch.kind != SsaTerminatorKind::CondBr || !branch.onTrue.args.empty() ||
        !branch.onFalse.args.empty() || branch.onFalse.block != latch + 1 ||
        branch.onTrue.block == header ||
        (branch.onTrue.block == latch && function.blocks[latch].instructions.empty())) {
      continue;
    }
    const SsaInstruction &first = test.instructions[0];
    const SsaInstruction &second = test.instructions[1];
    const SsaInstruction &compare = test.instructions[2];
    if (!isPurePush(first) || !isPurePush(second) || compare.kind != SsaInstructionKind::Op ||
        compare.operands.size() != 2 || compare.operands[0] != first.result ||
        compare.operands[1] != second.result || branch.value != compare.result) {
      continue;
    }
    const std::optional<IrOpcode> inverted = invertedComparison(compare.op);
    if (!inverted.has_value()) {
      continue;
    }
    rotations.push_back({latch, header, *inverted});
  }
  return rotations;
}

void rotate(SsaFunction &function, const Rotation &rotation) {
  const SsaBlock header = function.blocks[rotation.header];
  SsaBlock &latch = function.blocks[rotation.latch];
  const uint32_t debugId = latch.terminator.debugId;
  std::vector<SsaValueId> copies;
  for (const SsaInstruction &original : header.instructions) {
    SsaInstruction copy = original;
    copy.debugId = debugId;
    copy.result = function.addValue(function.values[original.result].type, false, 0, 0);
    for (SsaValueId &operand : copy.operands) {
      for (size_t index = 0; index < copies.size(); ++index) {
        if (operand == header.instructions[index].result) {
          operand = copies[index];
        }
      }
    }
    copies.push_back(copy.result);
    latch.instructions.push_back(std::move(copy));
  }
  latch.instructions.back().op = rotation.inverted;
  SsaTerminator &test = latch.terminator;
  test.kind = SsaTerminatorKind::CondBr;
  test.value = copies.back();
  test.onTrue = {header.terminator.onFalse.block, {}};
  test.onFalse = {header.terminator.onTrue.block, {}};
}

} // namespace

bool runLoopRotateSsa(SsaFunction &function,
                      const SsaModule &,
                      const IrPassContext &,
                      bool &changed,
                      std::string &error) {
  changed = false;
  if (function.droppedUnreachableCode) {
    return true; // "the block after the loop" is a layout notion, and the layout is not intact
  }
  const std::vector<Rotation> rotations = findRotations(function);
  if (rotations.empty()) {
    return true;
  }
  for (const Rotation &rotation : rotations) {
    rotate(function, rotation);
  }
  changed = true;
  SsaEditor editor(function);
  editor.markChanged();
  return editor.apply(error);
}

} // namespace primec::ir_opt
