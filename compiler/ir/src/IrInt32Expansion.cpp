#include "primec/ir/IrInt32Expansion.h"

#include <algorithm>
#include <vector>

namespace primec {

namespace {

} // namespace

IrOpcode irInt32ArithmeticWideForm(IrOpcode op) {
  switch (op) {
  case IrOpcode::AddI32:
    return IrOpcode::AddI64;
  case IrOpcode::SubI32:
    return IrOpcode::SubI64;
  case IrOpcode::MulI32:
    return IrOpcode::MulI64;
  case IrOpcode::DivI32:
    return IrOpcode::DivI64;
  case IrOpcode::NegI32:
    return IrOpcode::NegI64;
  default:
    return op;
  }
}

namespace {

bool isInt32Arithmetic(IrOpcode op) {
  return irInt32ArithmeticWideForm(op) != op;
}

void expandFunction(IrFunction &function) {
  const size_t count = function.instructions.size();
  // The new index of each original instruction; an I32 operation becomes two instructions.
  std::vector<size_t> newIndex(count + 1, 0);
  size_t next = 0;
  for (size_t i = 0; i < count; ++i) {
    newIndex[i] = next;
    next += isInt32Arithmetic(function.instructions[i].op) ? 2 : 1;
  }
  newIndex[count] = next;
  std::vector<IrInstruction> out;
  out.reserve(next);
  for (const IrInstruction &instruction : function.instructions) {
    IrInstruction copy = instruction;
    if (isInt32Arithmetic(instruction.op)) {
      copy.op = irInt32ArithmeticWideForm(instruction.op);
      out.push_back(copy);
      copy.op = IrOpcode::ConvertI64ToI32;
      copy.imm = 0;
      out.push_back(copy);
      continue;
    }
    if ((copy.op == IrOpcode::Jump || copy.op == IrOpcode::JumpIfZero) && copy.imm <= count) {
      copy.imm = newIndex[static_cast<size_t>(copy.imm)];
    }
    out.push_back(copy);
  }
  function.instructions = std::move(out);
}

} // namespace

bool irModuleHasInt32Arithmetic(const IrModule &module) {
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &instruction : function.instructions) {
      if (isInt32Arithmetic(instruction.op)) {
        return true;
      }
    }
  }
  return false;
}

void expandInt32Arithmetic(IrModule &module) {
  for (IrFunction &function : module.functions) {
    const bool has = std::any_of(function.instructions.begin(),
                                 function.instructions.end(),
                                 [](const IrInstruction &instruction) { return isInt32Arithmetic(instruction.op); });
    if (has) {
      expandFunction(function);
    }
  }
}

} // namespace primec
