#include "SsaPasses.h"

#include "SsaEditor.h"

#include <cstdint>
#include <vector>

namespace primec::ir_opt {
namespace {

bool isIntegerComparison(IrOpcode op) {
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

// A local stepped by a constant under an integer comparison:
//
//   B:  c = Cmp a, b; cond_br c, S, J
//   S:  v = LoadLocal x; k = Push step; r = AddI64|SubI64 v, k; StoreLocal x, r; br J
//
// or its mem2reg-promoted block-parameter form (either branch polarity):
//
//   B:  c = Cmp a, b; cond_br c, S, J(base)       (or cond_br c, J(base), S)
//   S:  k = Push step; r = AddI64|SubI64 base, k; br J(r)
//
// becomes straight-line code that adds the comparison's 0 or 1 times the step:
//
//   B:  c = Cmp a, b; k = PushI64 +-step; m = MulI64 c', k; r = AddI64 m, base; br J(r)
//
// Only the comparison can reach the branch and only B enters S, so the tested value is exactly 0 or 1. Wrapping 64-bit
// arithmetic makes the two forms equal; a step of one loses its multiply in peephole.
struct Conversion {
  SsaBlockId block = 0;
  SsaBlockId guarded = 0;
  SsaBlockId join = 0;
  uint64_t stride = 0;
  bool isSsaPhi = false;
  bool invertCondition = false;
  size_t phiArgIndex = 0;
  SsaValueId baseValue = SsaNoValue;
};

bool tryDecodeStepStride(const SsaInstruction &step,
                         const SsaInstruction &arithmetic,
                         SsaValueId baseValue,
                         uint64_t &strideOut) {
  if (step.kind != SsaInstructionKind::Op || step.isStringLiteral ||
      (step.op != IrOpcode::PushI32 && step.op != IrOpcode::PushI64) ||
      arithmetic.kind != SsaInstructionKind::Op ||
      (arithmetic.op != IrOpcode::AddI64 && arithmetic.op != IrOpcode::SubI64) ||
      arithmetic.operands.size() != 2) {
    return false;
  }
  const bool normalOrder =
      arithmetic.operands[0] == baseValue && arithmetic.operands[1] == step.result;
  const bool swappedAddOrder = arithmetic.op == IrOpcode::AddI64 &&
                               arithmetic.operands[0] == step.result &&
                               arithmetic.operands[1] == baseValue;
  if (!normalOrder && !swappedAddOrder) {
    return false;
  }
  uint64_t stride =
      step.op == IrOpcode::PushI32
          ? static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(step.imm)))
          : step.imm;
  if (arithmetic.op == IrOpcode::SubI64) {
    stride = uint64_t{0} - stride;
  }
  strideOut = stride;
  return true;
}

std::vector<Conversion> findConversions(const SsaFunction &function) {
  std::vector<uint32_t> entries(function.blocks.size(), 0);
  for (const SsaBlock &block : function.blocks) {
    for (const SsaBlockId successor : ssaSuccessors(block)) {
      ++entries[successor];
    }
  }
  std::vector<Conversion> found;
  for (SsaBlockId blockId = 0; blockId < function.blocks.size(); ++blockId) {
    const SsaBlock &block = function.blocks[blockId];
    const SsaTerminator &branch = block.terminator;
    if (branch.kind != SsaTerminatorKind::CondBr || block.instructions.empty()) {
      continue;
    }
    const SsaInstruction &compare = block.instructions.back();
    if (compare.kind != SsaInstructionKind::Op || !isIntegerComparison(compare.op) ||
        compare.result != branch.value) {
      continue;
    }
    // Check both branch polarities for the SSA block-parameter form and normal polarity for LoadLocal/StoreLocal.
    for (int polarity = 0; polarity < 2; ++polarity) {
      const bool invert = (polarity == 1);
      const SsaBranchTarget &guardedEdge = invert ? branch.onFalse : branch.onTrue;
      const SsaBranchTarget &skipEdge = invert ? branch.onTrue : branch.onFalse;
      if (!guardedEdge.args.empty()) {
        continue;
      }
      const SsaBlockId guardedId = guardedEdge.block;
      const SsaBlockId joinId = skipEdge.block;
      if (guardedId == blockId || joinId == blockId || guardedId == joinId || guardedId == 0 ||
          entries[guardedId] != 1) {
        continue;
      }
      const SsaBlock &guarded = function.blocks[guardedId];
      if (!guarded.params.empty() || guarded.terminator.kind != SsaTerminatorKind::Br ||
          guarded.terminator.onTrue.block != joinId) {
        continue;
      }
      const SsaBlock &join = function.blocks[joinId];
      // Legacy LoadLocal/StoreLocal form (polarity 0 only).
      if (!invert && skipEdge.args.empty() && guarded.instructions.size() == 4 &&
          guarded.terminator.onTrue.args.empty() && join.params.empty()) {
        const SsaInstruction &load = guarded.instructions[0];
        const SsaInstruction &step = guarded.instructions[1];
        const SsaInstruction &arithmetic = guarded.instructions[2];
        const SsaInstruction &store = guarded.instructions[3];
        uint64_t stride = 0;
        if (load.kind == SsaInstructionKind::Op && load.op == IrOpcode::LoadLocal &&
            store.kind == SsaInstructionKind::Op && store.op == IrOpcode::StoreLocal &&
            store.imm == load.imm && store.operands.size() == 1 &&
            store.operands[0] == arithmetic.result &&
            tryDecodeStepStride(step, arithmetic, load.result, stride)) {
          found.push_back({blockId, guardedId, joinId, stride, false, false, 0, SsaNoValue});
          break;
        }
      }
      // mem2reg-promoted block-parameter form.
      const auto &guardedArgs = guarded.terminator.onTrue.args;
      if (!join.params.empty() && skipEdge.args.size() == join.params.size() &&
          guardedArgs.size() == join.params.size() && guarded.instructions.size() == 2) {
        size_t diffCount = 0;
        size_t diffIndex = 0;
        for (size_t i = 0; i < join.params.size(); ++i) {
          if (skipEdge.args[i] != guardedArgs[i]) {
            ++diffCount;
            diffIndex = i;
          }
        }
        if (diffCount != 1) {
          continue;
        }
        const SsaValueId baseValue = skipEdge.args[diffIndex];
        const SsaValueId updatedValue = guardedArgs[diffIndex];
        const SsaInstruction &step = guarded.instructions[0];
        const SsaInstruction &arithmetic = guarded.instructions[1];
        uint64_t stride = 0;
        if (baseValue != SsaNoValue && baseValue < function.values.size() &&
            function.values[baseValue].type == SsaType::I64 && arithmetic.result == updatedValue &&
            tryDecodeStepStride(step, arithmetic, baseValue, stride)) {
          found.push_back({blockId, guardedId, joinId, stride, true, invert, diffIndex, baseValue});
          break;
        }
      }
    }
  }
  return found;
}

SsaValueId append(SsaFunction &function,
                  SsaBlock &block,
                  SsaInstructionKind kind,
                  IrOpcode op,
                  uint64_t imm,
                  std::vector<SsaValueId> operands,
                  SsaType resultType,
                  uint32_t debugId) {
  SsaInstruction instruction;
  instruction.kind = kind;
  instruction.op = op;
  instruction.imm = imm;
  instruction.debugId = debugId;
  instruction.operands = std::move(operands);
  if (resultType != SsaType::Void) {
    instruction.result = function.addValue(resultType, false, 0, 0);
  }
  const SsaValueId result = instruction.result;
  block.instructions.push_back(std::move(instruction));
  return result;
}

void convert(SsaFunction &function, const Conversion &conversion) {
  SsaBlock &block = function.blocks[conversion.block];
  const SsaBlock guarded = function.blocks[conversion.guarded];
  const uint32_t debugId = block.terminator.debugId;
  const SsaValueId comparison = block.terminator.value;
  SsaValueId asInteger = append(function,
                                block,
                                SsaInstructionKind::Cast,
                                IrOpcode::PushI32,
                                0,
                                {comparison},
                                SsaType::I64,
                                debugId);
  if (conversion.invertCondition) {
    const SsaValueId one = append(
        function, block, SsaInstructionKind::Op, IrOpcode::PushI64, 1, {}, SsaType::I64, debugId);
    asInteger = append(function,
                       block,
                       SsaInstructionKind::Op,
                       IrOpcode::SubI64,
                       0,
                       {one, asInteger},
                       SsaType::I64,
                       debugId);
  }
  const SsaValueId stride = append(function,
                                   block,
                                   SsaInstructionKind::Op,
                                   IrOpcode::PushI64,
                                   conversion.stride,
                                   {},
                                   SsaType::I64,
                                   debugId);
  const SsaValueId scaled = append(function,
                                   block,
                                   SsaInstructionKind::Op,
                                   IrOpcode::MulI64,
                                   0,
                                   {asInteger, stride},
                                   SsaType::I64,
                                   debugId);
  if (conversion.isSsaPhi) {
    const SsaValueId sum = append(function,
                                  block,
                                  SsaInstructionKind::Op,
                                  IrOpcode::AddI64,
                                  0,
                                  {scaled, conversion.baseValue},
                                  SsaType::I64,
                                  guarded.instructions[1].debugId);
    std::vector<SsaValueId> newArgs =
        conversion.invertCondition ? block.terminator.onTrue.args : block.terminator.onFalse.args;
    newArgs[conversion.phiArgIndex] = sum;
    block.terminator.kind = SsaTerminatorKind::Br;
    block.terminator.value = SsaNoValue;
    block.terminator.onTrue = {conversion.join, std::move(newArgs)};
    block.terminator.onFalse = {};
    return;
  }
  const SsaInstruction &load = guarded.instructions[0];
  const SsaValueId current = append(function,
                                    block,
                                    SsaInstructionKind::Op,
                                    IrOpcode::LoadLocal,
                                    load.imm,
                                    {},
                                    function.values[load.result].type,
                                    guarded.instructions[0].debugId);
  const SsaValueId sum = append(function,
                                block,
                                SsaInstructionKind::Op,
                                IrOpcode::AddI64,
                                0,
                                {scaled, current},
                                SsaType::I64,
                                guarded.instructions[2].debugId);
  append(function,
         block,
         SsaInstructionKind::Op,
         IrOpcode::StoreLocal,
         load.imm,
         {sum},
         SsaType::Void,
         guarded.instructions[3].debugId);
  block.terminator.kind = SsaTerminatorKind::Br;
  block.terminator.value = SsaNoValue;
  block.terminator.onTrue = {conversion.join, {}};
  block.terminator.onFalse = {};
}

} // namespace

bool runIfConvertSsa(SsaFunction &function,
                     const SsaModule &,
                     const IrPassContext &,
                     bool &changed,
                     std::string &error) {
  changed = false;
  const std::vector<Conversion> conversions = findConversions(function);
  if (conversions.empty()) {
    return true;
  }
  for (const Conversion &conversion : conversions) {
    convert(function, conversion);
  }
  ssaRemoveUnreachableBlocks(function);
  changed = true;
  SsaEditor editor(function);
  editor.markChanged();
  return editor.apply(error);
}

} // namespace primec::ir_opt
