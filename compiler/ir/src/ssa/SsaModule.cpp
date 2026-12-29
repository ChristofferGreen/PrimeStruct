#include "primec/ir/ssa/SsaModule.h"

namespace primec {

const char *ssaTypeName(SsaType type) {
  switch (type) {
  case SsaType::Void:
    return "void";
  case SsaType::I32:
    return "i32";
  case SsaType::I64:
    return "i64";
  case SsaType::U64:
    return "u64";
  case SsaType::U8:
    return "u8";
  case SsaType::F32:
    return "f32";
  case SsaType::F64:
    return "f64";
  case SsaType::Bool:
    return "bool";
  case SsaType::Ptr:
    return "ptr";
  case SsaType::F32x4:
    return "f32x4";
  case SsaType::I32x4:
    return "i32x4";
  case SsaType::I16x8:
    return "i16x8";
  case SsaType::U8x16:
    return "u8x16";
  }
  return "void";
}

SsaValueId
SsaFunction::addValue(SsaType type, bool isBlockParam, SsaBlockId block, uint32_t index) {
  SsaValue value;
  value.type = type;
  value.isBlockParam = isBlockParam;
  value.block = block;
  value.index = index;
  values.push_back(value);
  return static_cast<SsaValueId>(values.size() - 1);
}

std::vector<SsaBlockId> ssaSuccessors(const SsaBlock &block) {
  switch (block.terminator.kind) {
  case SsaTerminatorKind::Br:
    return {block.terminator.onTrue.block};
  case SsaTerminatorKind::CondBr:
    return {block.terminator.onTrue.block, block.terminator.onFalse.block};
  case SsaTerminatorKind::None:
  case SsaTerminatorKind::Ret:
  case SsaTerminatorKind::RetVoid:
  case SsaTerminatorKind::Trap:
  case SsaTerminatorKind::End:
    return {};
  }
  return {};
}

bool ssaIsTrivialConstant(const SsaInstruction &instruction) {
  if (instruction.kind != SsaInstructionKind::Op || instruction.isStringLiteral) {
    return false;
  }
  switch (instruction.op) {
  case IrOpcode::PushI32:
  case IrOpcode::PushI64:
  case IrOpcode::PushF32:
  case IrOpcode::PushF64:
    return true;
  default:
    return false;
  }
}

} // namespace primec
