#include "primec/ir/ssa/SsaBuilder.h"

#include <utility>

namespace primec {

SsaValueId ssaAddBlockParam(SsaFunction &function, SsaBlockId block, SsaType type) {
  const SsaValueId value = function.addValue(
      type, true, block, static_cast<uint32_t>(function.blocks[block].params.size()));
  function.blocks[block].params.push_back(value);
  return value;
}

SsaBlockId ssaAddBlock(SsaFunction &function, const std::vector<SsaType> &parameterTypes) {
  const SsaBlockId id = static_cast<SsaBlockId>(function.blocks.size());
  function.blocks.emplace_back();
  for (const SsaType type : parameterTypes) {
    ssaAddBlockParam(function, id, type);
  }
  return id;
}

SsaValueId ssaAppend(SsaFunction &function,
                     SsaBlockId block,
                     IrOpcode op,
                     uint64_t imm,
                     std::vector<SsaValueId> operands,
                     SsaType resultType,
                     uint32_t debugId) {
  SsaBlock &target = function.blocks[block];
  SsaInstruction instruction;
  instruction.op = op;
  instruction.imm = imm;
  instruction.debugId = debugId;
  instruction.operands = std::move(operands);
  if (resultType != SsaType::Void) {
    instruction.result = function.addValue(
        resultType, false, block, static_cast<uint32_t>(target.instructions.size()));
  }
  const SsaValueId result = instruction.result;
  target.instructions.push_back(std::move(instruction));
  return result;
}

SsaValueId
ssaAppendCast(SsaFunction &function, SsaBlockId block, SsaValueId operand, SsaType resultType) {
  SsaBlock &target = function.blocks[block];
  SsaInstruction instruction;
  instruction.kind = SsaInstructionKind::Cast;
  instruction.operands = {operand};
  instruction.result = function.addValue(
      resultType, false, block, static_cast<uint32_t>(target.instructions.size()));
  const SsaValueId result = instruction.result;
  target.instructions.push_back(std::move(instruction));
  return result;
}

void ssaSetBr(SsaFunction &function, SsaBlockId block, SsaBranchTarget target) {
  SsaTerminator &terminator = function.blocks[block].terminator;
  terminator = {};
  terminator.kind = SsaTerminatorKind::Br;
  terminator.onTrue = std::move(target);
}

void ssaSetCondBr(SsaFunction &function,
                  SsaBlockId block,
                  SsaValueId condition,
                  SsaBranchTarget onTrue,
                  SsaBranchTarget onFalse) {
  SsaTerminator &terminator = function.blocks[block].terminator;
  terminator = {};
  terminator.kind = SsaTerminatorKind::CondBr;
  terminator.value = condition;
  terminator.onTrue = std::move(onTrue);
  terminator.onFalse = std::move(onFalse);
}

void ssaSetRet(SsaFunction &function, SsaBlockId block, SsaValueId value) {
  SsaTerminator &terminator = function.blocks[block].terminator;
  terminator = {};
  terminator.kind = SsaTerminatorKind::Ret;
  terminator.value = value;
}

void ssaSetRetVoid(SsaFunction &function, SsaBlockId block) {
  SsaTerminator &terminator = function.blocks[block].terminator;
  terminator = {};
  terminator.kind = SsaTerminatorKind::RetVoid;
}

void ssaSetTrap(SsaFunction &function, SsaBlockId block, uint64_t exitCode) {
  SsaTerminator &terminator = function.blocks[block].terminator;
  terminator = {};
  terminator.kind = SsaTerminatorKind::Trap;
  terminator.imm = exitCode;
}

void ssaSetEnd(SsaFunction &function, SsaBlockId block) {
  SsaTerminator &terminator = function.blocks[block].terminator;
  terminator = {};
  terminator.kind = SsaTerminatorKind::End;
}

} // namespace primec
