#include "primec/ir/ssa/SsaPrinter.h"

#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrSimd.h"

#include <cstdio>

namespace primec {
namespace {

std::string valueName(const SsaFunction &function, SsaValueId id) {
  if (id >= function.values.size()) {
    return "%?";
  }
  return "%" + std::to_string(id);
}

std::string blockName(const SsaFunction &function, SsaBlockId id) {
  if (id >= function.blocks.size()) {
    return "b?";
  }
  return "b" + std::to_string(id);
}

std::string typedValue(const SsaFunction &function, SsaValueId id) {
  const char *type = id < function.values.size() ? ssaTypeName(function.values[id].type) : "?";
  return valueName(function, id) + ": " + type;
}

std::string hex(uint64_t value) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "0x%llx", static_cast<unsigned long long>(value));
  return buffer;
}

std::string operandList(const SsaFunction &function, const std::vector<SsaValueId> &ids) {
  std::string text;
  for (size_t index = 0; index < ids.size(); ++index) {
    text += index == 0 ? "" : ", ";
    text += valueName(function, ids[index]);
  }
  return text;
}

std::string target(const SsaFunction &function, const SsaBranchTarget &branch) {
  return blockName(function, branch.block) + "(" + operandList(function, branch.args) + ")";
}

// The immediate of an instruction as it reads best: a callee by name, a host function by name, a float as its bits, a
// pushed integer signed, anything else unsigned. Empty when the opcode has no immediate to show.
std::string immediateText(const SsaModule &module, const SsaInstruction &instruction) {
  const IrOpcode op = instruction.op;
  switch (op) {
  case IrOpcode::Call:
  case IrOpcode::CallVoid:
  case IrOpcode::TaskSpawn:
  case IrOpcode::FunctionAddress:
    if (instruction.imm < module.functions.size()) {
      return "@" + module.functions[static_cast<size_t>(instruction.imm)].name;
    }
    return "@?" + std::to_string(instruction.imm);
  case IrOpcode::CallForeign:
    if (instruction.imm < module.foreignImports.size()) {
      return "foreign(" + module.foreignImports[static_cast<size_t>(instruction.imm)].symbol + ")";
    }
    return "foreign(?" + std::to_string(instruction.imm) + ")";
  case IrOpcode::CallHost:
    if (instruction.imm < module.hostImports.size()) {
      return "host(" + module.hostImports[static_cast<size_t>(instruction.imm)].name + ")";
    }
    return "host(?" + std::to_string(instruction.imm) + ")";
  case IrOpcode::PushF32:
  case IrOpcode::PushF64:
    return "#" + hex(instruction.imm);
  case IrOpcode::PushI32:
  case IrOpcode::PushI64:
    if (instruction.isStringLiteral) {
      return "string#" + std::to_string(instruction.imm);
    }
    return "#" + std::to_string(static_cast<int64_t>(instruction.imm));
  case IrOpcode::LoadLocal:
  case IrOpcode::StoreLocal:
  case IrOpcode::AddressOfLocal:
  case IrOpcode::AddressOfLocalBytes:
    return "#" + std::to_string(instruction.imm);
  case IrOpcode::SimdSplat:
  case IrOpcode::SimdSelect: {
    SimdLaneType laneType = SimdLaneType::F32x4;
    return unpackSimdLaneTypeImm(instruction.imm, laneType) ? simdLaneTypeName(laneType)
                                                            : "invalid#" + hex(instruction.imm);
  }
  case IrOpcode::SimdExtractLane:
  case IrOpcode::SimdReplaceLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(instruction.imm, decoded)) {
      return "invalid#" + hex(instruction.imm);
    }
    return std::string(simdLaneTypeName(decoded.laneType)) + " lane#" +
           std::to_string(decoded.laneIndex);
  }
  case IrOpcode::SimdLoad:
  case IrOpcode::SimdStore: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(instruction.imm, decoded)) {
      return "invalid#" + hex(instruction.imm);
    }
    return std::string(simdLaneTypeName(decoded.laneType)) + " align#" +
           std::to_string(simdAlignmentBytes(decoded.alignExp));
  }
  case IrOpcode::SimdUnary: {
    SimdOpImm<SimdUnaryOp> decoded{};
    if (!unpackSimdUnaryImm(instruction.imm, decoded)) {
      return "invalid#" + hex(instruction.imm);
    }
    return std::string(simdLaneTypeName(decoded.laneType)) + "." + simdUnaryOpName(decoded.op);
  }
  case IrOpcode::SimdBinary: {
    SimdOpImm<SimdBinaryOp> decoded{};
    if (!unpackSimdBinaryImm(instruction.imm, decoded)) {
      return "invalid#" + hex(instruction.imm);
    }
    return std::string(simdLaneTypeName(decoded.laneType)) + "." + simdBinaryOpName(decoded.op);
  }
  case IrOpcode::SimdTernary: {
    SimdOpImm<SimdTernaryOp> decoded{};
    if (!unpackSimdTernaryImm(instruction.imm, decoded)) {
      return "invalid#" + hex(instruction.imm);
    }
    return std::string(simdLaneTypeName(decoded.laneType)) + "." + simdTernaryOpName(decoded.op);
  }
  case IrOpcode::SimdCmp: {
    SimdOpImm<SimdCmpOp> decoded{};
    if (!unpackSimdCmpImm(instruction.imm, decoded)) {
      return "invalid#" + hex(instruction.imm);
    }
    return std::string(simdLaneTypeName(decoded.laneType)) + "." + simdCmpOpName(decoded.op);
  }
  case IrOpcode::SimdShuffle:
    return "mask#" + hex(instruction.imm);
  default:
    return instruction.imm == 0 ? std::string() : "#" + std::to_string(instruction.imm);
  }
}

std::string instructionText(const SsaModule &module,
                            const SsaFunction &function,
                            const SsaInstruction &instruction) {
  std::string text;
  if (instruction.result != SsaNoValue) {
    text += typedValue(function, instruction.result) + " = ";
  }
  if (instruction.kind == SsaInstructionKind::Cast) {
    text += "cast " + operandList(function, instruction.operands);
    return text;
  }
  const IrOpcodeInfo *info = irOpcodeInfo(instruction.op);
  text += info != nullptr ? info->name
                          : "Opcode?" + std::to_string(static_cast<unsigned>(instruction.op));
  const std::string immediate = immediateText(module, instruction);
  if (!immediate.empty()) {
    text += " " + immediate;
  }
  if (!instruction.operands.empty()) {
    text += (immediate.empty() ? " " : ", ") + operandList(function, instruction.operands);
  }
  return text;
}

std::string terminatorText(const SsaFunction &function, const SsaTerminator &terminator) {
  switch (terminator.kind) {
  case SsaTerminatorKind::None:
    return "<no terminator>";
  case SsaTerminatorKind::Br:
    return "br " + target(function, terminator.onTrue);
  case SsaTerminatorKind::CondBr:
    return "cond_br " + valueName(function, terminator.value) + ", " +
           target(function, terminator.onTrue) + ", " + target(function, terminator.onFalse);
  case SsaTerminatorKind::Ret:
    return "ret " + valueName(function, terminator.value);
  case SsaTerminatorKind::RetVoid:
    return "ret_void";
  case SsaTerminatorKind::Trap:
    return "trap #" + std::to_string(terminator.imm);
  case SsaTerminatorKind::End:
    return "end";
  }
  return "<no terminator>";
}

std::string signatureText(const SsaFunction &function) {
  std::string text = "(";
  for (size_t index = 0; index < function.parameterTypes.size(); ++index) {
    text += index == 0 ? "" : ", ";
    text += ssaTypeName(function.parameterTypes[index]);
  }
  text += ") -> ";
  text += ssaTypeName(function.returnType);
  return text;
}

std::string blockHeader(const SsaFunction &function, size_t blockIndex, const SsaBlock &block) {
  std::string text = "b" + std::to_string(blockIndex) + "(";
  for (size_t index = 0; index < block.params.size(); ++index) {
    text += index == 0 ? "" : ", ";
    text += typedValue(function, block.params[index]);
  }
  return text + "):";
}

} // namespace

std::string formatSsaFunction(const SsaModule &module, size_t functionIndex) {
  const SsaFunction &function = module.functions[functionIndex];
  std::string text;
  if (function.isImport) {
    text += "import @" + function.name + signatureText(function) + " from \"" +
            function.importLibrary + "\"\n";
    return text;
  }
  text += "func @" + function.name + signatureText(function);
  if (function.metadata.effectMask != 0) {
    text += " effects=" + hex(function.metadata.effectMask);
  }
  if (function.metadata.capabilityMask != 0) {
    text += " capabilities=" + hex(function.metadata.capabilityMask);
  }
  text += " {\n";
  for (size_t blockIndex = 0; blockIndex < function.blocks.size(); ++blockIndex) {
    const SsaBlock &block = function.blocks[blockIndex];
    text += blockHeader(function, blockIndex, block) + "\n";
    for (const SsaInstruction &instruction : block.instructions) {
      text += "  " + instructionText(module, function, instruction) + "\n";
    }
    text += "  " + terminatorText(function, block.terminator) + "\n";
  }
  text += "}\n";
  return text;
}

std::string formatSsaModule(const SsaModule &module) {
  std::string text = "ssa.module entry=";
  if (module.entryIndex >= 0 && static_cast<size_t>(module.entryIndex) < module.functions.size()) {
    text += "@" + module.functions[static_cast<size_t>(module.entryIndex)].name;
  } else {
    text += "none";
  }
  text += " functions=" + std::to_string(module.functions.size()) + "\n";
  for (size_t index = 0; index < module.functions.size(); ++index) {
    text += formatSsaFunction(module, index);
  }
  return text;
}

} // namespace primec
