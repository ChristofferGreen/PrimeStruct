#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/support/CStringLiteral.h"

#include "primec/ir/IrCfg.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrPureSemantics.h"

#include "IrToCppHostImports.h"
#include "IrToOptCppExpressionStack.h"
#include "IrToOptCppFieldCopies.h"
#include "IrToOptCppRuntime.h"
#include "primec/runtime/VmHeapArenas.h"
#include "primec/runtime/VmHeapCore.h"
#include "primec/runtime/VmTextHeap.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace primec {
namespace {

using optcpp::pureExpression;

// Whether a pure opcode works on float slots, which the emitter does not evaluate itself.
bool isFloatPureOpcode(IrOpcode op) {
  const IrOpcodeInfo *info = irOpcodeInfo(op);
  const std::string_view name = info != nullptr ? info->name : "";
  return name.find("F32") != std::string_view::npos || name.find("F64") != std::string_view::npos;
}

std::string hex(uint64_t value) {
  std::ostringstream out;
  out << "UINT64_C(0x" << std::hex << value << ")";
  return out.str();
}

// The slot the VM leaves for a constant push.
uint64_t pushedSlot(const IrInstruction &instruction) {
  if (instruction.op == IrOpcode::PushI32) {
    return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(instruction.imm)));
  }
  return instruction.imm;
}

std::string opcodeName(IrOpcode op) {
  const IrOpcodeInfo *info = irOpcodeInfo(op);
  return info != nullptr ? info->name : "Unknown";
}

const char *fileOpenMode(IrOpcode op) {
  switch (op) {
  case IrOpcode::FileOpenWrite:
  case IrOpcode::FileOpenWriteDynamic:
    return "1";
  case IrOpcode::FileOpenAppend:
  case IrOpcode::FileOpenAppendDynamic:
    return "2";
  default:
    return "0";
  }
}

std::string functionSymbol(size_t index) {
  return "ps_f" + std::to_string(index);
}

// The function a task's thread enters: it unpacks the task block's arguments into the call.
std::string taskEntrySymbol(size_t index) {
  return "ps_t" + std::to_string(index);
}

// The function an indirect call of `parameterCount` parameters enters: it picks the callee from the address.
std::string indirectCallSymbol(uint64_t parameterCount) {
  return "ps_call_indirect_" + std::to_string(parameterCount);
}

// The code behind CallIndirect and CallIndirectVoid (docs/spec/vm-design.md, Function addresses): one function per
// parameter count an indirect call passes, a switch over every function that takes that many parameters, and the
// faults of the VM for the addresses that name none. A module without indirect calls gets nothing.
void emitIndirectCallRuntime(std::ostringstream &source, const IrModule &module) {
  std::set<uint64_t> parameterCounts;
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &instruction : function.instructions) {
      if (instruction.op == IrOpcode::CallIndirect || instruction.op == IrOpcode::CallIndirectVoid) {
        parameterCounts.insert(instruction.imm);
      }
    }
  }
  if (parameterCounts.empty()) {
    return;
  }
  source << "const uint32_t ps_function_parameters[] = {";
  for (const IrFunction &function : module.functions) {
    source << function.parameterCount << ", ";
  }
  source << "};\nconst char *const ps_function_names[] = {";
  for (const IrFunction &function : module.functions) {
    source << cStringLiteral(function.name) << ", ";
  }
  source << "};\n[[noreturn]] void ps_indirect_call_fault(uint64_t address, uint64_t passed) {\n"
         << "  if (address == 0) {\n    ps_fault(\"indirect call through a null function address\");\n  }\n"
         << "  if (address > " << module.functions.size()
         << ") {\n    ps_fault(\"indirect call through an invalid function address\");\n  }\n"
         << "  const size_t target = static_cast<size_t>(address - 1);\n"
         << "  ps_fault(std::string(\"indirect call passes \") + std::to_string(passed) + \" parameters to \" +\n"
         << "           ps_function_names[target] + \", which takes \" +\n"
         << "           std::to_string(ps_function_parameters[target]));\n}\n";
  for (const uint64_t parameterCount : parameterCounts) {
    source << "uint64_t " << indirectCallSymbol(parameterCount) << "(Rt &rt, uint64_t address";
    for (uint64_t i = 0; i < parameterCount; ++i) {
      source << ", uint64_t a" << i;
    }
    source << ") {\n  switch (address) {\n";
    for (size_t index = 0; index < module.functions.size(); ++index) {
      if (module.functions[index].parameterCount != parameterCount) {
        continue;
      }
      source << "  case " << index + 1 << ": return " << functionSymbol(index) << "(rt";
      for (uint64_t i = 0; i < parameterCount; ++i) {
        source << ", a" << i;
      }
      source << ");\n";
    }
    source << "  default: ps_indirect_call_fault(address, " << parameterCount << ");\n  }\n}\n";
  }
  source << "\n";
}

bool moduleUsesTasks(const IrModule &module) {
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &instruction : function.instructions) {
      if (instruction.op == IrOpcode::TaskSpawn || instruction.op == IrOpcode::TaskWait) {
        return true;
      }
    }
  }
  return false;
}

bool moduleUsesAtomics(const IrModule &module) {
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &instruction : function.instructions) {
      if (instruction.op == IrOpcode::AtomicLoad || instruction.op == IrOpcode::AtomicStore ||
          instruction.op == IrOpcode::AtomicAdd || instruction.op == IrOpcode::AtomicExchange ||
          instruction.op == IrOpcode::AtomicCompareExchange) {
        return true;
      }
    }
  }
  return false;
}

bool moduleUsesMutexes(const IrModule &module) {
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &instruction : function.instructions) {
      if (instruction.op == IrOpcode::MutexLock || instruction.op == IrOpcode::MutexUnlock) {
        return true;
      }
    }
  }
  return false;
}

bool moduleUsesConditions(const IrModule &module) {
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &instruction : function.instructions) {
      if (instruction.op == IrOpcode::ConditionWait ||
          instruction.op == IrOpcode::ConditionNotify) {
        return true;
      }
    }
  }
  return false;
}

std::string parameterList(uint32_t count, bool withTypes) {
  std::string out = withTypes ? "Rt &rt" : "rt";
  for (uint32_t i = 0; i < count; ++i) {
    out += withTypes ? ", uint64_t a" : ", a";
    out += std::to_string(i);
  }
  return out;
}

class FunctionEmitter {
public:
  FunctionEmitter(const IrModule &module, size_t index, bool usesTasks, std::ostringstream &out)
      : module_(module), index_(index), function_(module.functions[index]), usesTasks_(usesTasks),
        out_(out) {
  }

  bool emit(std::string &error) {
    IrCfg cfg;
    IrCfgError cfgError;
    if (!buildIrCfg(function_, module_, cfg, cfgError)) {
      if (cfgError.kind == IrCfgErrorKind::InvalidJumpTarget) {
        error = "optexe found jump target out of range in " + function_.name + " at instruction " +
                std::to_string(cfgError.instructionIndex);
      } else if (cfgError.kind == IrCfgErrorKind::UnsupportedOpcode) {
        error = "optexe found unsupported opcode " + opcodeName(cfgError.opcode) + " in " +
                function_.name + " at instruction " + std::to_string(cfgError.instructionIndex);
      } else {
        error = "optexe cannot analyze " + function_.name + " at instruction " +
                std::to_string(cfgError.instructionIndex) + " (" + opcodeName(cfgError.opcode) +
                "): inconsistent or underflowing operand stack";
      }
      return false;
    }

    out_ << "uint64_t " << functionSymbol(index_) << "("
         << parameterList(function_.parameterCount, true) << ") {\n";
    // The arguments are the callee's initial stack: first pushed is slot 0.
    const int64_t slotCount = cfg.maxStackDepth;
    if (slotCount > 0) {
      out_ << "  uint64_t ";
      for (int64_t slot = 0; slot < slotCount; ++slot) {
        out_ << (slot == 0 ? "" : ", ") << "s" << slot << " = "
             << (slot < static_cast<int64_t>(function_.parameterCount) ? "a" + std::to_string(slot)
                                                                       : "0");
      }
      out_ << ";\n";
    }
    // Locals are scalars unless the function can address its frame (AddressOfLocal) or reads through an address
    // (LoadIndirect/StoreIndirect, which resolve against this frame first).
    localCount_ = 0;
    frameMode_ = false;
    addressable_ = false;
    for (const IrInstruction &instruction : function_.instructions) {
      switch (instruction.op) {
      case IrOpcode::LoadLocal:
      case IrOpcode::StoreLocal:
        localCount_ = std::max<uint32_t>(localCount_, static_cast<uint32_t>(instruction.imm) + 1);
        break;
      case IrOpcode::AddressOfLocal:
        localCount_ = std::max<uint32_t>(localCount_, static_cast<uint32_t>(instruction.imm) + 1);
        frameMode_ = true;
        addressable_ = true;
        break;
      case IrOpcode::LoadIndirect:
      case IrOpcode::StoreIndirect:
      case IrOpcode::LoadU8:
      case IrOpcode::StoreU8:
      case IrOpcode::AtomicLoad:
      case IrOpcode::AtomicStore:
      case IrOpcode::AtomicAdd:
      case IrOpcode::AtomicExchange:
      case IrOpcode::AtomicCompareExchange:
      case IrOpcode::MutexLock:
      case IrOpcode::MutexUnlock:
      case IrOpcode::ConditionWait:
      case IrOpcode::ConditionNotify:
        frameMode_ = true;
        break;
      default:
        break;
      }
    }
    if (frameMode_) {
      out_ << "  uint64_t frame[" << std::max<uint32_t>(localCount_, 1) << "] = {};\n";
      // The slot an address names, for the loads and stores of the folded statements.
      out_ << "#define PS_R(address) ps_resolve(rt, " << frameArgs() << ", (address))\n";
      out_ << "#define PS_FRAME_ARGS " << frameArgs() << "\n";
    } else if (localCount_ > 0) {
      out_ << "  uint64_t ";
      for (uint32_t local = 0; local < localCount_; ++local) {
        out_ << (local == 0 ? "" : ", ") << "l" << local << " = 0";
      }
      out_ << ";\n";
    }
    out_ << "  if (rt.depth >= PsMaxCallDepth) {\n    ps_fault(\"VM call stack overflow\");\n  }\n";
    out_ << "  ++rt.depth;\n";
    // Locals are numbered as in the VM: this frame's first local follows the caller's last. A frame whose locals
    // have addresses is registered, so a callee can reach them through those addresses.
    if (localCount_ > 0) {
      out_ << "  const uint64_t psBase = rt.localsTop;\n";
      out_ << "  rt.localsTop = psBase + " << localCount_ << ";\n";
    }
    if (addressable_) {
      out_ << "  rt.frames[rt.frameCount++] = PsFrameRef{psBase, " << localCount_ << ", frame};\n";
    }

    stack_ = std::make_unique<optcpp::ExpressionStack>(out_, static_cast<size_t>(slotCount));
    // A label is written only where an emitted jump goes; the C++ compiler has no use for the others.
    std::set<uint64_t> jumpTargets;
    for (const IrCfgBlock &block : cfg.blocks) {
      if (!block.reachable) {
        continue;
      }
      for (size_t i = block.start; i < block.end; ++i) {
        const IrInstruction &jump = function_.instructions[i];
        if (jump.op == IrOpcode::Jump || jump.op == IrOpcode::JumpIfZero) {
          jumpTargets.insert(jump.imm);
        }
      }
    }
    for (const IrCfgBlock &block : cfg.blocks) {
      if (!block.reachable) {
        continue;
      }
      if (jumpTargets.count(block.start) != 0) {
        out_ << "L" << block.start << ":;\n";
      }
      int64_t depth = block.entryDepth;
      for (size_t i = block.start; i < block.end; ++i) {
        const bool nextIsPop =
            i + 1 < block.end && function_.instructions[i + 1].op == IrOpcode::Pop;
        if (!emitFoldedInstruction(function_.instructions[i], depth, nextIsPop) &&
            !emitInstruction(function_.instructions[i], depth, error)) {
          return false;
        }
        IrStackEffect effect;
        computeIrStackEffect(function_.instructions[i], module_, effect);
        depth += static_cast<int64_t>(effect.pushes) - static_cast<int64_t>(effect.pops);
      }
      // The next block starts from the slot variables.
      stack_->materializeBelow(depth);
    }
    // Falling off the end, or jumping to it, is a fault in the VM too.
    if (jumpTargets.count(function_.instructions.size()) != 0) {
      out_ << "L" << function_.instructions.size() << ":;\n";
    }
    out_ << "  ps_fault(\"missing return in IR function " << function_.name << "\");\n";
    if (frameMode_) {
      out_ << "#undef PS_R\n#undef PS_FRAME_ARGS\n";
    }
    out_ << "}\n\n";
    return true;
  }

private:
  std::string slot(int64_t depth) const {
    return "s" + std::to_string(depth);
  }

  void line(const std::string &text) {
    out_ << "  " << text << "\n";
  }

  // Epilogue shared by every return: pop the frame, then yield the slot value.
  void emitReturn(const std::string &value) {
    if (addressable_) {
      line("--rt.frameCount;");
    }
    if (localCount_ > 0) {
      line("rt.localsTop = psBase;");
    }
    line("--rt.depth;");
    line("return " + value + ";");
  }

  // This frame's first local and local count for ps_resolve: an unaddressable frame matches no address itself.
  std::string frameArgs() const {
    return addressable_ ? "frame, psBase, " + std::to_string(localCount_) : "frame, 0, 0";
  }

  std::string local(uint64_t index) const {
    return frameMode_ ? "frame[" + std::to_string(index) + "]" : "l" + std::to_string(index);
  }

  std::string stringRef(const std::string &index) const {
    return "ps_string(ps_strings, PsStringCount, " + index + ")";
  }

  std::string label(uint64_t target) const {
    return "L" + std::to_string(target);
  }

  // The operations whose operands and result stay expressions (ExpressionStack). Returns false for any other
  // operation, which the generic path below writes over slot variables.
  bool emitFoldedInstruction(const IrInstruction &instruction, int64_t depth, bool nextIsPop) {
    const IrOpcode op = instruction.op;
    optcpp::ExpressionStack &stack = *stack_;
    if (isIrPureOpcode(op)) {
      const int64_t arity = irPureOpcodeArity(op) == 2 ? 2 : 1;
      const int64_t base = depth - arity;
      uint64_t lhs = 0;
      uint64_t rhs = 0;
      uint64_t folded = 0;
      // An integer operation of constants is a constant (floats are left to the host, as the VM leaves them).
      if (stack.literal(base, lhs) && (arity == 1 || stack.literal(base + 1, rhs)) &&
          !isFloatPureOpcode(op) && irPureEvalIsPortable(op, lhs, rhs) &&
          evalPureOpcode(op, lhs, rhs, folded) == IrPureEval::Ok) {
        stack.consume(base);
        stack.consume(depth - 1);
        stack.pushLiteral(base, folded);
        return true;
      }
      stack.prepareOperands(base, arity);
      // A shift takes the type of its left operand, so a constant there is a 64-bit literal.
      const bool shift = op == IrOpcode::ShlI64 || op == IrOpcode::ShrI64 || op == IrOpcode::ShrU64;
      std::string expr;
      pureExpression(op,
                     shift ? stack.wideOperand(base) : stack.operand(base),
                     arity == 2 ? stack.operand(base + 1) : std::string(),
                     expr);
      stack.combine(base, arity, std::move(expr), false, optcpp::pureOpcodeMayFault(op));
      return true;
    }
    switch (op) {
    case IrOpcode::PushI32:
    case IrOpcode::PushI64:
    case IrOpcode::PushF32:
    case IrOpcode::PushF64:
      stack.pushLiteral(depth, pushedSlot(instruction));
      return true;
    case IrOpcode::AddressOfLocal:
      stack.push(depth, "PS_L(" + std::to_string(instruction.imm + 1) + ")", false, false);
      return true;
    case IrOpcode::LoadLocal:
      stack.push(depth, local(instruction.imm), true, false);
      return true;
    case IrOpcode::Dup: {
      uint64_t value = 0;
      if (stack.literal(depth - 1, value)) {
        stack.pushLiteral(depth, value);
      } else if (stack.isConstant(depth - 1)) {
        stack.push(depth, stack.operand(depth - 1), false, false);
      } else {
        stack.materialize(depth - 1);
        stack.push(depth, slot(depth - 1), false, false, depth - 1);
      }
      return true;
    }
    case IrOpcode::Pop:
      stack.drop(depth - 1);
      return true;
    case IrOpcode::LoadIndirect:
      stack.combine(depth - 1, 1, "*PS_R(" + stack.operand(depth - 1) + ")", true, true);
      return true;
    case IrOpcode::StoreLocal:
      stack.materializeMemoryReadersBelow(depth - 1);
      line(local(instruction.imm) + " = " + stack.operand(depth - 1) + ";");
      stack.consume(depth - 1);
      return true;
    case IrOpcode::StoreIndirect: {
      // The stored value stays on the stack; a Pop usually follows and drops it.
      const int64_t address = depth - 2;
      const int64_t value = depth - 1;
      stack.prepareOperands(address, 2);
      stack.materializeMemoryReadersBelow(address);
      if (!nextIsPop && !stack.isConstant(value)) {
        stack.materialize(value);
      }
      const std::string valueText = stack.operand(value);
      line("*PS_R(" + stack.operand(address) + ") = " + valueText + ";");
      uint64_t literalValue = 0;
      const bool isLiteral = stack.literal(value, literalValue);
      const bool constantValue = stack.isConstant(value);
      stack.consume(address);
      stack.consume(value);
      if (isLiteral && !nextIsPop) {
        stack.pushLiteral(address, literalValue);
      } else if (!nextIsPop) {
        stack.push(address, valueText, false, false, constantValue ? -1 : value);
      }
      return true;
    }
    case IrOpcode::JumpIfZero:
      stack.materializeBelow(depth - 1);
      line("if (" + stack.operand(depth - 1) + " == 0) goto " + label(instruction.imm) + ";");
      stack.consume(depth - 1);
      return true;
    case IrOpcode::Call:
    case IrOpcode::CallVoid: {
      if (instruction.imm >= module_.functions.size()) {
        return false;
      }
      // The arguments are expressions; the values below them are written out, since the callee may write memory.
      const IrFunction &callee = module_.functions[static_cast<size_t>(instruction.imm)];
      const int64_t base = depth - static_cast<int64_t>(callee.parameterCount);
      stack.materializeBelow(base);
      stack.prepareOperands(base, static_cast<int64_t>(callee.parameterCount));
      std::string call = functionSymbol(static_cast<size_t>(instruction.imm)) + "(rt";
      for (int64_t at = base; at < depth; ++at) {
        call += ", " + stack.operand(at);
        stack.consume(at);
      }
      call += ")";
      line(op == IrOpcode::Call ? slot(base) + " = " + call + ";" : call + ";");
      return true;
    }
    default:
      return false;
    }
  }

  bool emitInstruction(const IrInstruction &instruction, int64_t depth, std::string &error) {
    const IrOpcode op = instruction.op;
    // Every other operation reads its operands from the slot variables.
    stack_->materializeBelow(depth);
    if (isIrFmaOpcode(op)) {
      // One fused multiply-add: std::fma is the host's fused instruction and equals evalFmaOpcode (IrPureSemantics.h).
      const bool isF32 = op == IrOpcode::FmaF32;
      const std::string conversion = isF32 ? "ps_f32(" : "ps_f64(";
      line(slot(depth - 3) + " = " + (isF32 ? "ps_slot_f32" : "ps_slot_f64") + "(std::fma(" +
           conversion + slot(depth - 3) + "), " + conversion + slot(depth - 2) + "), " +
           conversion + slot(depth - 1) + ")));");
      return true;
    }
    switch (op) {
    case IrOpcode::PushArgc:
      line(slot(depth) +
           " = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(rt.argc)));");
      return true;
    case IrOpcode::Jump:
      line("goto " + label(instruction.imm) + ";");
      return true;
    case IrOpcode::Trap:
      // With tasks the program leaves without running static destructors and atexit handlers, which would run
      // while the other threads still do (as a fault leaves, see ps_fault).
      line("std::fflush(stdout);");
      line(std::string(usesTasks_ ? "std::_Exit(" : "std::exit(") +
           std::to_string(static_cast<int>(static_cast<int32_t>(instruction.imm))) + ");");
      return true;
    case IrOpcode::TaskSpawn: {
      if (instruction.imm >= module_.functions.size()) {
        line("ps_fault(\"invalid task function in IR\");");
        return true;
      }
      const IrFunction &callee = module_.functions[static_cast<size_t>(instruction.imm)];
      const int64_t base = depth - static_cast<int64_t>(callee.parameterCount);
      std::string args = "{0";
      for (uint32_t i = 0; i < callee.parameterCount; ++i) {
        args += ", " + slot(base + i);
      }
      line("{");
      line("  const uint64_t targs[] = " + args + "};");
      line("  " + slot(base) + " = ps_task_spawn(rt, " +
           taskEntrySymbol(static_cast<size_t>(instruction.imm)) + ", targs + 1, " +
           std::to_string(callee.parameterCount) + ");");
      line("}");
      return true;
    }
    case IrOpcode::TaskWait:
      line(slot(depth - 1) + " = ps_task_wait(" + slot(depth - 1) + ");");
      return true;
    case IrOpcode::AtomicLoad:
    case IrOpcode::AtomicStore:
    case IrOpcode::AtomicAdd:
    case IrOpcode::AtomicExchange:
    case IrOpcode::AtomicCompareExchange: {
      if (instruction.imm != 32u && instruction.imm != 64u) {
        line("ps_fault(\"invalid atomic width in IR\");");
        return true;
      }
      const std::string narrow = instruction.imm == 32u ? "true" : "false";
      const auto cell = [&](int64_t addressDepth) {
        return "ps_resolve_atomic(rt, " + frameArgs() + ", " + slot(addressDepth) + ")";
      };
      switch (instruction.op) {
      case IrOpcode::AtomicLoad:
        line(slot(depth - 1) + " = ps_atomic_load(" + cell(depth - 1) + ", " + narrow + ");");
        break;
      case IrOpcode::AtomicStore:
        line("ps_atomic_store(" + cell(depth - 2) + ", " + slot(depth - 1) + ", " + narrow + ");");
        break;
      case IrOpcode::AtomicAdd:
        line(slot(depth - 2) + " = ps_atomic_add(" + cell(depth - 2) + ", " + slot(depth - 1) +
             ", " + narrow + ");");
        break;
      case IrOpcode::AtomicExchange:
        line(slot(depth - 2) + " = ps_atomic_exchange(" + cell(depth - 2) + ", " + slot(depth - 1) +
             ", " + narrow + ");");
        break;
      default:
        line(slot(depth - 3) + " = ps_atomic_compare_exchange(" + cell(depth - 3) + ", " +
             slot(depth - 2) + ", " + slot(depth - 1) + ", " + narrow + ");");
        break;
      }
      return true;
    }
    case IrOpcode::MutexLock:
    case IrOpcode::MutexUnlock:
      line(
          std::string(instruction.op == IrOpcode::MutexLock ? "ps_mutex_lock" : "ps_mutex_unlock") +
          "(rt, ps_resolve(rt, " + frameArgs() + ", " + slot(depth - 1) + "));");
      return true;
    case IrOpcode::ConditionWait:
      line("ps_condition_wait(rt, ps_resolve(rt, " + frameArgs() + ", " + slot(depth - 2) +
           "), ps_resolve(rt, " + frameArgs() + ", " + slot(depth - 1) + "));");
      return true;
    case IrOpcode::ConditionNotify:
      line("ps_condition_notify(ps_resolve(rt, " + frameArgs() + ", " + slot(depth - 1) + "));");
      return true;
    case IrOpcode::ReturnVoid:
      emitReturn("0");
      return true;
    case IrOpcode::ReturnI32:
      emitReturn("static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(" +
                 slot(depth - 1) + ")))");
      return true;
    case IrOpcode::ReturnI64:
    case IrOpcode::ReturnF64:
      emitReturn(slot(depth - 1));
      return true;
    case IrOpcode::ReturnF32:
      emitReturn("static_cast<uint64_t>(static_cast<uint32_t>(" + slot(depth - 1) + "))");
      return true;
    case IrOpcode::Call:
    case IrOpcode::CallVoid: {
      if (instruction.imm >= module_.functions.size()) {
        error = "optexe found an invalid call target in " + function_.name;
        return false;
      }
      return true; // a valid target is a folded call
    }
    case IrOpcode::FunctionAddress:
      if (instruction.imm >= module_.functions.size()) {
        error = "optexe found an invalid function address in " + function_.name;
        return false;
      }
      // The address of function imm is imm + 1, so that 0 names no function.
      line(slot(depth) + " = " + hex(instruction.imm + 1) + ";");
      return true;
    case IrOpcode::CallIndirect:
    case IrOpcode::CallIndirectVoid: {
      // The address is the deepest of the call's `imm + 1` slots, the parameters follow it.
      const int64_t parameterCount = static_cast<int64_t>(instruction.imm);
      const int64_t base = depth - parameterCount - 1;
      std::string call = indirectCallSymbol(instruction.imm) + "(rt, " + slot(base);
      for (int64_t i = 0; i < parameterCount; ++i) {
        call += ", " + slot(base + 1 + i);
      }
      call += ")";
      if (op == IrOpcode::CallIndirect) {
        line(slot(base) + " = " + call + ";");
      } else {
        line(call + ";");
      }
      return true;
    }
    case IrOpcode::CallHost: {
      if (instruction.imm >= module_.hostImports.size()) {
        error = "optexe found an invalid host import in " + function_.name;
        return false;
      }
      const IrHostImport &import = module_.hostImports[static_cast<size_t>(instruction.imm)];
      const int64_t base = depth - static_cast<int64_t>(import.parameters.size());
      const std::string_view textName = textHostFunctionName(import.name);
      if (!textName.empty()) {
        // The runtime answers the `__pstext_*` functions itself (string heap and entry arguments).
        std::string answer;
        if (textName == "__pstext_argument") {
          answer = "ps_text_argument(rt, " + slot(base) + ")";
        } else if (textName == "__pstext_move" && import.parameters.size() == 3 &&
                   import.returnKind == IrHostValueKind::Void) {
          line("ps_text_move(rt, " + slot(base) + ", " + slot(base + 1) + ", " + slot(base + 2) +
               ");");
          return true;
        } else if (textName == "__pstext_alloc" && import.parameters.size() == 1 &&
                   import.returnKind != IrHostValueKind::Void) {
          line(slot(base) + " = ps_text_alloc(rt, " + slot(base) + ");");
          return true;
        } else if (textName == "__pstext_capacity" && import.parameters.size() == 1 &&
                   import.returnKind != IrHostValueKind::Void) {
          line(slot(base) + " = ps_text_capacity(rt, " + slot(base) + ");");
          return true;
        } else if (textName == "__pstext_free" && import.parameters.size() == 1 &&
                   import.returnKind == IrHostValueKind::Void) {
          line("ps_text_free(rt, " + slot(base) + ");");
          return true;
        } else if (textName == "__pstext_literal") {
          answer = "ps_text_literal(rt, ps_strings, PsStringCount, " + slot(base) + ")";
          if (import.returnKind == IrHostValueKind::Void) {
            line("  " + answer + ";");
          } else {
            line("  " + slot(base) + " = " + answer + ";");
          }
          return true;
        } else {
          std::string args = "{0";
          for (size_t i = 0; i < import.parameters.size(); ++i) {
            args += ", " + slot(base + static_cast<int64_t>(i));
          }
          line("{");
          line("  const uint64_t targs[] = " + args + "};");
          answer = "ps_text_call(rt, " + cStringLiteral(std::string(textName)) + ", targs + 1)";
        }
        if (import.returnKind == IrHostValueKind::Void) {
          line("  " + answer + ";");
        } else {
          line("  " + slot(base) + " = " + answer + ";");
        }
        if (textName != "__pstext_argument") {
          line("}");
        }
        return true;
      }
      std::string call = "::" + import.name + "(";
      for (size_t i = 0; i < import.parameters.size(); ++i) {
        const std::string argSlot = slot(base + static_cast<int64_t>(i));
        std::string arg;
        switch (import.parameters[i]) {
        case IrHostValueKind::I32:
          arg = "static_cast<int32_t>(" + argSlot + ")";
          break;
        case IrHostValueKind::I64:
          arg = "ps_s64(" + argSlot + ")";
          break;
        case IrHostValueKind::U64:
          arg = argSlot;
          break;
        case IrHostValueKind::F32:
          arg = "ps_f32(" + argSlot + ")";
          break;
        case IrHostValueKind::F64:
          arg = "ps_f64(" + argSlot + ")";
          break;
        case IrHostValueKind::Bool:
          arg = "(" + argSlot + " != 0)";
          break;
        case IrHostValueKind::String:
          arg = "ps_host_text(ps_strings, PsStringCount, " + argSlot + ")";
          break;
        case IrHostValueKind::U8:
          arg = "static_cast<uint8_t>(" + argSlot + ")";
          break;
        case IrHostValueKind::Text:
          arg = "ps_host_text_arg(rt, ps_strings, PsStringCount, " + argSlot + ")";
          break;
        case IrHostValueKind::BytePointer:
          // The length is the next parameter (semantics requires a `u64` there).
          if (i + 1 >= import.parameters.size() || import.parameters[i + 1] != IrHostValueKind::U64) {
            error = "optexe found a byte pointer host parameter without a u64 length in " + function_.name;
            return false;
          }
          arg = "ps_host_bytes(rt, " + argSlot + ", " + slot(base + static_cast<int64_t>(i) + 1) + ")";
          break;
        case IrHostValueKind::Void:
          error = "optexe found a void host parameter in " + function_.name;
          return false;
        }
        call += (i == 0 ? "" : ", ") + arg;
      }
      call += ")";
      const std::string result = slot(base);
      switch (import.returnKind) {
      case IrHostValueKind::Void:
        line(call + ";");
        break;
      case IrHostValueKind::I32:
        line(result + " = static_cast<uint64_t>(static_cast<int64_t>(" + call + "));");
        break;
      case IrHostValueKind::I64:
        line(result + " = static_cast<uint64_t>(" + call + ");");
        break;
      case IrHostValueKind::U64:
        line(result + " = " + call + ";");
        break;
      case IrHostValueKind::F32:
        line(result + " = ps_slot_f32(" + call + ");");
        break;
      case IrHostValueKind::F64:
        line(result + " = ps_slot_f64(" + call + ");");
        break;
      case IrHostValueKind::Bool:
        line(result + " = (" + call + ") ? 1u : 0u;");
        break;
      case IrHostValueKind::U8:
        line(result + " = static_cast<uint64_t>(" + call + ");");
        break;
      case IrHostValueKind::Text:
        line(result + " = ps_host_text_result(rt, " + call + ");");
        break;
      case IrHostValueKind::String:
        error = "optexe found a host function returning text in " + function_.name;
        return false;
      case IrHostValueKind::BytePointer:
        error = "optexe found a host function returning a byte pointer in " + function_.name;
        return false;
      }
      return true;
    }
    case IrOpcode::PrintI32:
      line("ps_emit(std::to_string(static_cast<int32_t>(" + slot(depth - 1) + ")), " +
           std::to_string(decodePrintFlags(instruction.imm)) + ");");
      return true;
    case IrOpcode::PrintI64:
      line("ps_emit(std::to_string(ps_s64(" + slot(depth - 1) + ")), " +
           std::to_string(decodePrintFlags(instruction.imm)) + ");");
      return true;
    case IrOpcode::PrintU64:
      line("ps_emit(std::to_string(" + slot(depth - 1) + "), " +
           std::to_string(decodePrintFlags(instruction.imm)) + ");");
      return true;
    case IrOpcode::PrintString: {
      const uint64_t stringIndex = decodePrintStringIndex(instruction.imm);
      if (stringIndex >= module_.stringTable.size()) {
        line("ps_fault(\"invalid string index in IR\");");
        return true;
      }
      // A line's newline is part of the literal, so the line goes out in one call (see ps_emit_line).
      const uint64_t flags = decodePrintFlags(instruction.imm);
      const std::string text = module_.stringTable[static_cast<size_t>(stringIndex)] +
                               ((flags & PrintFlagNewline) != 0 ? "\n" : "");
      line("ps_emit(" + cStringLiteral(text) + ", " + std::to_string(text.size()) + ", " +
           std::to_string(flags & ~static_cast<uint64_t>(PrintFlagNewline)) + ");");
      return true;
    }
    case IrOpcode::HeapAlloc:
      line(slot(depth - 1) + " = ps_heap_alloc(rt, " + slot(depth - 1) + ");");
      return true;
    case IrOpcode::HeapAllocBytes:
      line(slot(depth - 1) + " = ps_heap_alloc_bytes(rt, " + slot(depth - 1) + ");");
      return true;
    case IrOpcode::LoadU8:
      line(slot(depth - 1) + " = ps_load_u8(rt, " + frameArgs() + ", " + slot(depth - 1) + ");");
      return true;
    case IrOpcode::StoreU8:
      line(slot(depth - 2) + " = ps_store_u8(rt, " + frameArgs() + ", " + slot(depth - 2) + ", " +
           slot(depth - 1) + ");");
      return true;
    case IrOpcode::HeapFree:
      line("ps_heap_free(rt, " + slot(depth - 1) + ");");
      return true;
    case IrOpcode::HeapRealloc:
      line(slot(depth - 2) + " = ps_heap_realloc(rt, " + slot(depth - 2) + ", " + slot(depth - 1) +
           ");");
      return true;
    case IrOpcode::LoadStringByte:
    case IrOpcode::LoadStringByteDynamic: {
      const bool dynamic = op == IrOpcode::LoadStringByteDynamic;
      const std::string position = slot(depth - 1);
      const std::string stringIndex = dynamic ? slot(depth - 2) : std::to_string(instruction.imm);
      line("{");
      line("  const PsString &text = " + stringRef(stringIndex) + ";");
      line("  if (" + position +
           " >= text.size) {\n    ps_fault(\"string index out of bounds in IR\");\n  }");
      line("  " + slot(dynamic ? depth - 2 : depth - 1) +
           " = static_cast<uint64_t>(static_cast<uint8_t>(text.data[" + position + "]));");
      line("}");
      return true;
    }
    case IrOpcode::LoadStringLength:
      line(slot(depth - 1) + " = static_cast<uint64_t>(" + stringRef(slot(depth - 1)) + ".size);");
      return true;
    case IrOpcode::PrintStringDynamic: {
      line("{");
      line("  const PsString &text = " + stringRef(slot(depth - 1)) + ";");
      line("  ps_emit(text.data, text.size, " + std::to_string(decodePrintFlags(instruction.imm)) +
           ");");
      line("}");
      return true;
    }
    case IrOpcode::PrintArgv:
    case IrOpcode::PrintArgvUnsafe:
      line("ps_print_argv(rt, " + slot(depth - 1) + ", " +
           std::to_string(decodePrintFlags(instruction.imm)) + ", " +
           (op == IrOpcode::PrintArgvUnsafe ? "true" : "false") + ");");
      return true;
    case IrOpcode::FileOpenRead:
    case IrOpcode::FileOpenWrite:
    case IrOpcode::FileOpenAppend:
      line(slot(depth) + " = ps_file_open(" + stringRef(std::to_string(instruction.imm)) + ", " +
           fileOpenMode(op) + ");");
      return true;
    case IrOpcode::FileOpenReadDynamic:
    case IrOpcode::FileOpenWriteDynamic:
    case IrOpcode::FileOpenAppendDynamic:
      line(slot(depth - 1) + " = ps_file_open(" + stringRef(slot(depth - 1)) + ", " +
           fileOpenMode(op) + ");");
      return true;
    case IrOpcode::FileClose:
      line(slot(depth - 1) + " = ps_file_close(" + slot(depth - 1) + ");");
      return true;
    case IrOpcode::FileFlush:
      line(slot(depth - 1) + " = ps_file_flush(" + slot(depth - 1) + ");");
      return true;
    case IrOpcode::FileReadByte:
      // The VM sizes its locals from Load/Store/AddressOf only, so a read
      // target beyond them is its "invalid local index" fault.
      if (instruction.imm >= localCount_) {
        line("ps_fault(\"invalid local index in IR\");");
      } else {
        line(slot(depth - 1) + " = ps_file_read_byte(" + slot(depth - 1) + ", " +
             local(instruction.imm) + ");");
      }
      return true;
    case IrOpcode::FileWriteI32:
      line(slot(depth - 2) + " = ps_file_write_text(" + slot(depth - 2) +
           ", std::to_string(static_cast<int32_t>(" + slot(depth - 1) + ")));");
      return true;
    case IrOpcode::FileWriteI64:
      line(slot(depth - 2) + " = ps_file_write_text(" + slot(depth - 2) +
           ", std::to_string(ps_s64(" + slot(depth - 1) + ")));");
      return true;
    case IrOpcode::FileWriteU64:
      line(slot(depth - 2) + " = ps_file_write_text(" + slot(depth - 2) + ", std::to_string(" +
           slot(depth - 1) + "));");
      return true;
    case IrOpcode::FileWriteString:
      line("{");
      line("  const PsString &text = " + stringRef(std::to_string(instruction.imm)) + ";");
      line("  " + slot(depth - 1) + " = ps_write_all(" + slot(depth - 1) +
           ", text.data, text.size);");
      line("}");
      return true;
    case IrOpcode::FileWriteStringDynamic:
      line("{");
      line("  const PsString &text = " + stringRef(slot(depth - 1)) + ";");
      line("  " + slot(depth - 2) + " = ps_write_all(" + slot(depth - 2) +
           ", text.data, text.size);");
      line("}");
      return true;
    case IrOpcode::FileWriteByte:
      line(slot(depth - 2) + " = ps_file_write_byte(" + slot(depth - 2) + ", " + slot(depth - 1) +
           ");");
      return true;
    case IrOpcode::FileWriteNewline:
      line(slot(depth - 1) + " = ps_file_write_newline(" + slot(depth - 1) + ");");
      return true;
    default:
      error =
          "optexe does not support opcode " + opcodeName(op) + " yet (in " + function_.name + ")";
      return false;
    }
  }

  const IrModule &module_;
  size_t index_;
  const IrFunction &function_;
  bool usesTasks_ = false;
  std::ostringstream &out_;
  std::unique_ptr<optcpp::ExpressionStack> stack_;
  uint32_t localCount_ = 0;
  bool frameMode_ = false;
  bool addressable_ = false;
};

} // namespace

std::string_view optCppRuntimeHeaders() {
  return OptCppRuntimeHeaders;
}

bool IrToOptCppEmitter::emitSource(const IrModule &module,
                                   std::string &out,
                                   std::string &error) const {
  error.clear();
  if (module.entryIndex < 0 || static_cast<size_t>(module.entryIndex) >= module.functions.size()) {
    error = "invalid IR entry index";
    return false;
  }
  if (module.functions[static_cast<size_t>(module.entryIndex)].parameterCount != 0) {
    error = "optexe requires an entry function without parameters";
    return false;
  }
  if (!validateHostImportsForCpp(module, error)) {
    return false;
  }
  std::ostringstream source;
  // The `[host]` functions are plain C functions supplied at link time, so they are
  // declared before the runtime opens its unnamed namespace.
  source << optCppRuntimeHeaders() << hostImportDeclarations(module.hostImports) << "namespace {\n"
         << VmHeapCoreSource << "\n"
         << VmTextHeapSource << "\n"
         << VmHeapArenasSource << "\n"
         << OptCppRuntimePreamble;
  source << "namespace {\n\n";
  source << "const PsString ps_strings[] = {";
  for (const std::string &text : module.stringTable) {
    source << "{" << cStringLiteral(text) << ", " << text.size() << "}, ";
  }
  if (module.stringTable.empty()) {
    source << "{nullptr, 0}";
  }
  source << "};\nconstexpr size_t PsStringCount = " << module.stringTable.size() << ";\n\n";
  for (size_t i = 0; i < module.functions.size(); ++i) {
    source << "uint64_t " << functionSymbol(i) << "("
           << parameterList(module.functions[i].parameterCount, true) << ");\n";
  }
  source << "\n";
  // A module without atomic, mutex or condition opcodes gets none of this either. A lock is an atomic slot, and a
  // condition is waited on with a lock held.
  const bool usesConditions = moduleUsesConditions(module);
  const bool usesMutexes = usesConditions || moduleUsesMutexes(module);
  const bool usesTasks = moduleUsesTasks(module);
  if (usesMutexes || usesTasks) {
    source << OptCppWaitRuntime;
  }
  if (usesMutexes || moduleUsesAtomics(module)) {
    source << OptCppAtomicRuntime;
  }
  if (usesMutexes) {
    source << OptCppMutexRuntime;
  }
  if (usesConditions) {
    source << OptCppConditionRuntime;
  }
  // A module without task opcodes gets none of this, so a single-threaded program's source keeps its shape.
  if (usesTasks) {
    source << OptCppTaskRuntime;
    std::vector<bool> spawned(module.functions.size(), false);
    for (const IrFunction &function : module.functions) {
      for (const IrInstruction &instruction : function.instructions) {
        if (instruction.op == IrOpcode::TaskSpawn && instruction.imm < module.functions.size()) {
          spawned[static_cast<size_t>(instruction.imm)] = true;
        }
      }
    }
    for (size_t i = 0; i < module.functions.size(); ++i) {
      if (!spawned[i]) {
        continue;
      }
      const uint32_t parameterCount = module.functions[i].parameterCount;
      source << "uint64_t " << taskEntrySymbol(i) << "(Rt &rt, const uint64_t *"
             << (parameterCount > 0 ? "a" : "") << ") {\n  return " << functionSymbol(i) << "(rt";
      for (uint32_t parameter = 0; parameter < parameterCount; ++parameter) {
        source << ", a[" << parameter << "]";
      }
      source << ");\n}\n";
    }
    source << "\n";
  }
  emitIndirectCallRuntime(source, module);
  // The address of local `index` of this frame (its first local follows the caller's last).
  source << "#define PS_L(index) ((psBase + UINT64_C(index)) * PsSlotBytes)\n\n";
  bool definedFieldCopies = false;
  for (size_t i = 0; i < module.functions.size(); ++i) {
    std::ostringstream functionText;
    FunctionEmitter emitter(module, i, usesTasks, functionText);
    if (!emitter.emit(error)) {
      return false;
    }
    // A struct copy is one statement per field in the function; runs of them become one macro statement.
    bool usedFieldCopies = false;
    const std::string compacted = optcpp::compactFieldCopies(functionText.str(), usedFieldCopies);
    if (usedFieldCopies && !definedFieldCopies) {
      source << optcpp::FieldCopyMacro << "\n";
      definedFieldCopies = true;
    }
    source << compacted;
  }
  source << "} // namespace\n\n";
  source << "int main(int argc, char **argv) {\n";
  // The arenas live until the process ends: threads may still use their heaps while main returns.
  source << "  VmHeapArenas &arenas = *new VmHeapArenas();\n";
  source << "  Rt rt{argc, argv, 0, arenas.main().core, arenas.main().text, arenas};\n";
  if (usesTasks) {
    // The entry function's return ends the program while tasks may still run, so it leaves the way a Trap does.
    source << "  const int code = static_cast<int>(static_cast<int32_t>("
           << functionSymbol(static_cast<size_t>(module.entryIndex)) << "(rt)));\n";
    source << "  std::fflush(stdout);\n";
    source << "  std::fflush(stderr);\n";
    source << "  std::_Exit(code);\n";
  } else {
    source << "  return static_cast<int>(static_cast<int32_t>("
           << functionSymbol(static_cast<size_t>(module.entryIndex)) << "(rt)));\n";
  }
  source << "}\n";
  out = source.str();
  return true;
}

} // namespace primec
