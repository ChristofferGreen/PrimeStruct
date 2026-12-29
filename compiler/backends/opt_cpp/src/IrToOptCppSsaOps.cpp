#include "IrToOptCppSsaFunction.h"

#include "IrToOptCppNames.h"
#include "IrToOptCppShaders.h"
#include "IrToOptCppPureExpressions.h"
#include "IrToOptCppSimd.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrPureSemantics.h"
#include "primec/support/CStringLiteral.h"

#include <string_view>

namespace primec::optcpp {

namespace {

// Whether a pure opcode works on float slots, which the emitter does not evaluate itself.
bool isFloatPureOpcode(IrOpcode op) {
  const IrOpcodeInfo *info = irOpcodeInfo(op);
  const std::string_view name = info != nullptr ? info->name : "";
  return name.find("F32") != std::string_view::npos || name.find("F64") != std::string_view::npos;
}

// The slot the VM leaves for a constant push.
uint64_t pushedSlot(const SsaInstruction &instruction) {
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

} // namespace

std::string SsaFunctionEmitter::resultVariable(const SsaInstruction &instruction) {
  if (instruction.result == SsaNoValue || useCount_[instruction.result] == 0) {
    return "";
  }
  declared_.insert(instruction.result);
  bindNamed(instruction.result, variable(instruction.result));
  return variable(instruction.result);
}

bool SsaFunctionEmitter::emitInstruction(const SsaInstruction &instruction, std::string &error) {
  if (instruction.kind == SsaInstructionKind::Cast) {
    if (instruction.operands.size() == 1 && instruction.result != SsaNoValue &&
        isOptCppSimdType(function_.values[instruction.result].type) !=
            isOptCppSimdType(function_.values[instruction.operands[0]].type)) {
      error = "optexe cannot cast between scalar and SIMD values in " + function_.name;
      return false;
    }
    emitCast(instruction);
    return true;
  }
  bool handled = false;
  if (!emitExpression(instruction, handled, error)) {
    return false;
  }
  return handled || emitEffect(instruction, error);
}

// A cast keeps the 64-bit slot, so the result is the operand under another type.
void SsaFunctionEmitter::emitCast(const SsaInstruction &instruction) {
  if (instruction.operands.empty() || instruction.result == SsaNoValue) {
    return;
  }
  const SsaValueId operand = instruction.operands[0];
  const EmittedValue::Kind kind = values_[operand].kind;
  if (kind == EmittedValue::Kind::Literal || kind == EmittedValue::Kind::Named) {
    values_[instruction.result] = values_[operand];
    return;
  }
  settle(instruction.operands, false, values_[operand].mayFault);
  const OperandText text = take(instruction.operands);
  defineExpression(instruction.result, text.text[0], text.readsMemory, text.mayFault, text.refs);
}

// The operations whose operands and result stay expressions: nothing here writes memory or has an effect.
bool SsaFunctionEmitter::emitExpression(const SsaInstruction &instruction,
                                        bool &handled,
                                        std::string &error) {
  const IrOpcode op = instruction.op;
  handled = true;
  if (isSimdOpcode(op)) {
    // Lower SIMD ops with explicit ordering for loads/stores and faults.
    std::string expr;
    bool isEffect = false;
    bool readsMemory = false;
    bool mayFault = false;
    settle(instruction.operands, op == IrOpcode::SimdStore, op == IrOpcode::SimdLoad);
    const OperandText args = take(instruction.operands);
    if (!emitOptCppSimdOp(instruction, args.text, expr, isEffect, readsMemory, mayFault, error)) {
      return false;
    }
    if (isEffect) {
      defineStatement(instruction, expr);
    } else {
      defineExpression(instruction.result,
                       expr,
                       readsMemory || args.readsMemory,
                       mayFault || args.mayFault,
                       args.refs);
    }
    return true;
  }
  if (isIrPureOpcode(op)) {
    const size_t arity = irPureOpcodeArity(op) == 2 ? 2 : 1;
    if (instruction.operands.size() != arity) {
      error = "optexe found an operation with the wrong operand count in " + function_.name;
      return false;
    }
    uint64_t lhs = 0;
    uint64_t rhs = 0;
    uint64_t folded = 0;
    // An integer operation of constants is a constant (floats are left to the host, as the VM leaves them).
    if (isLiteral(instruction.operands[0], lhs) &&
        (arity == 1 || isLiteral(instruction.operands[1], rhs)) && !isFloatPureOpcode(op) &&
        irPureEvalIsPortable(op, lhs, rhs) &&
        evalPureOpcode(op, lhs, rhs, folded) == IrPureEval::Ok) {
      defineLiteral(instruction.result, folded);
      return true;
    }
    bool operandMayFault = false;
    for (const SsaValueId operand : instruction.operands) {
      operandMayFault = operandMayFault || values_[operand].mayFault;
    }
    const bool mayFault = pureOpcodeMayFault(op);
    settle(instruction.operands, false, mayFault || operandMayFault);
    // A shift takes the type of its left operand, so a constant there is a 64-bit literal.
    const bool shift = op == IrOpcode::ShlI64 || op == IrOpcode::ShrI64 || op == IrOpcode::ShrU64;
    const OperandText text = take(instruction.operands, shift);
    std::string expression;
    pureExpression(op, text.text[0], arity == 2 ? text.text[1] : std::string(), expression);
    defineExpression(
        instruction.result, expression, text.readsMemory, text.mayFault || mayFault, text.refs);
    return true;
  }
  if (isIrFmaOpcode(op)) {
    if (instruction.operands.size() != 3) {
      error = "optexe found an operation with the wrong operand count in " + function_.name;
      return false;
    }
    bool operandMayFault = false;
    for (const SsaValueId operand : instruction.operands) {
      operandMayFault = operandMayFault || values_[operand].mayFault;
    }
    settle(instruction.operands, false, operandMayFault);
    const OperandText text = take(instruction.operands);
    // One fused multiply-add: std::fma is the host's fused instruction and equals evalFmaOpcode (IrPureSemantics.h).
    const bool isF32 = op == IrOpcode::FmaF32;
    const std::string conversion = isF32 ? "ps_f32(" : "ps_f64(";
    defineExpression(instruction.result,
                     std::string(isF32 ? "ps_slot_f32" : "ps_slot_f64") + "(std::fma(" +
                         conversion + text.text[0] + "), " + conversion + text.text[1] + "), " +
                         conversion + text.text[2] + ")))",
                     text.readsMemory,
                     text.mayFault,
                     text.refs);
    return true;
  }
  switch (op) {
  case IrOpcode::PushI32:
  case IrOpcode::PushI64:
  case IrOpcode::PushF32:
  case IrOpcode::PushF64:
    defineLiteral(instruction.result, pushedSlot(instruction));
    return true;
  case IrOpcode::PushArgc:
    defineExpression(instruction.result,
                     "static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(rt.argc)))",
                     false,
                     false,
                     {});
    return true;
  case IrOpcode::FunctionAddress:
    if (instruction.imm >= module_.functions.size()) {
      error = "optexe found an invalid function address in " + function_.name;
      return false;
    }
    if (module_.functions[static_cast<size_t>(instruction.imm)].shaderInfo.stage !=
        IrShaderStage::None) {
      defineExpression(instruction.result,
                       "static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&" +
                           shaderDescriptorSymbol(static_cast<size_t>(instruction.imm)) + "))",
                       false,
                       false,
                       {});
      return true;
    }
    // The address of function imm is imm + 1, so that 0 names no function.
    defineLiteral(instruction.result, instruction.imm + 1);
    return true;
  case IrOpcode::AddressOfLocal:
    defineExpression(
        instruction.result, "PS_L(" + std::to_string(instruction.imm + 1) + ")", false, false, {});
    return true;
  case IrOpcode::AddressOfLocalBytes:
    defineExpression(instruction.result,
                     "static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&" +
                         local(instruction.imm) + "))",
                     false,
                     false,
                     {});
    return true;
  case IrOpcode::LoadLocal:
    defineExpression(instruction.result, local(instruction.imm), true, false, {});
    return true;
  case IrOpcode::LoadWidth: {
    if (instruction.imm == 0 || instruction.imm > IrForeignValueKindMax) {
      error = "optexe found an invalid LoadWidth kind in " + function_.name;
      return false;
    }
    settle(instruction.operands, false, true);
    const OperandText text = take(instruction.operands);
    defineExpression(
        instruction.result,
        widthLoadExpression(static_cast<IrForeignValueKind>(instruction.imm), text.text[0]),
        true,
        true,
        text.refs);
    return true;
  }
  case IrOpcode::LoadIndirect:
  case IrOpcode::LoadU8: {
    settle(instruction.operands, false, true);
    const OperandText text = take(instruction.operands);
    defineExpression(instruction.result,
                     op == IrOpcode::LoadIndirect
                         ? "*PS_R(" + text.text[0] + ")"
                         : "ps_load_u8(rt, " + frameArgs() + ", " + text.text[0] + ")",
                     true,
                     true,
                     text.refs);
    return true;
  }
  default:
    break;
  }
  handled = false;
  return true;
}

bool SsaFunctionEmitter::emitEffect(const SsaInstruction &instruction, std::string &error) {
  const IrOpcode op = instruction.op;
  settle(instruction.operands, true, false);
  // A store whose value is read again hands out the stored value, so it is written to its variable first.
  if ((op == IrOpcode::StoreIndirect || op == IrOpcode::StoreWidth) &&
      instruction.result != SsaNoValue && useCount_[instruction.result] != 0 &&
      instruction.operands.size() == 2 &&
      values_[instruction.operands[1]].kind == EmittedValue::Kind::Pending) {
    flush(instruction.operands[1]);
  }
  const OperandText taken = take(instruction.operands);
  const std::vector<std::string> &a = taken.text;
  const std::string flags = std::to_string(decodePrintFlags(instruction.imm));
  switch (op) {
  case IrOpcode::StoreLocal:
    line(local(instruction.imm) + " = " + a[0] + ";");
    return true;
  case IrOpcode::StoreIndirect:
    line("*PS_R(" + a[0] + ") = " + a[1] + ";");
    if (instruction.result != SsaNoValue) {
      values_[instruction.result] = values_[instruction.operands[1]];
    }
    return true;
  case IrOpcode::StoreWidth:
    if (instruction.imm == 0 || instruction.imm > IrForeignValueKindMax) {
      error = "optexe found an invalid StoreWidth kind in " + function_.name;
      return false;
    }
    line(widthStoreStatement(static_cast<IrForeignValueKind>(instruction.imm), a[0], a[1]));
    if (instruction.result != SsaNoValue) {
      values_[instruction.result] = values_[instruction.operands[1]];
    }
    return true;
  case IrOpcode::Call:
  case IrOpcode::CallVoid: {
    if (instruction.imm >= module_.functions.size()) {
      error = "optexe found an invalid call target in " + function_.name;
      return false;
    }
    std::string call = functionSymbol(static_cast<size_t>(instruction.imm)) + "(rt";
    for (const std::string &argument : a) {
      call += ", " + argument;
    }
    defineStatement(instruction, call + ")");
    return true;
  }
  case IrOpcode::CallIndirect:
  case IrOpcode::CallIndirectVoid: {
    // The address is the first operand, the parameters follow it.
    std::string call = indirectCallSymbol(instruction.imm) + "(rt";
    for (const std::string &argument : a) {
      call += ", " + argument;
    }
    defineStatement(instruction, call + ")");
    return true;
  }
  case IrOpcode::CallHost:
    return emitHostCall(instruction, a, error);
  case IrOpcode::CallForeign:
    return emitForeignCall(instruction, a, error);
  case IrOpcode::TaskSpawn: {
    if (instruction.imm >= module_.functions.size()) {
      line("ps_fault(\"invalid task function in IR\");");
      return true;
    }
    std::string args = "{0";
    for (const std::string &argument : a) {
      args += ", " + argument;
    }
    line("{");
    line("  const uint64_t targs[] = " + args + "};");
    const std::string result = resultVariable(instruction);
    line("  " + (result.empty() ? std::string() : result + " = ") + "ps_task_spawn(rt, " +
         taskEntrySymbol(static_cast<size_t>(instruction.imm)) + ", targs + 1, " +
         std::to_string(a.size()) + ");");
    line("}");
    return true;
  }
  case IrOpcode::TaskWait:
    defineStatement(instruction, "ps_task_wait(" + a[0] + ")");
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
    const std::string cell = "ps_resolve_atomic(rt, " + frameArgs() + ", " + a[0] + ")";
    switch (op) {
    case IrOpcode::AtomicLoad:
      defineStatement(instruction, "ps_atomic_load(" + cell + ", " + narrow + ")");
      break;
    case IrOpcode::AtomicStore:
      line("ps_atomic_store(" + cell + ", " + a[1] + ", " + narrow + ");");
      break;
    case IrOpcode::AtomicAdd:
      defineStatement(instruction, "ps_atomic_add(" + cell + ", " + a[1] + ", " + narrow + ")");
      break;
    case IrOpcode::AtomicExchange:
      defineStatement(instruction,
                      "ps_atomic_exchange(" + cell + ", " + a[1] + ", " + narrow + ")");
      break;
    default:
      defineStatement(instruction,
                      "ps_atomic_compare_exchange(" + cell + ", " + a[1] + ", " + a[2] + ", " +
                          narrow + ")");
      break;
    }
    return true;
  }
  case IrOpcode::MutexLock:
  case IrOpcode::MutexUnlock:
    line(std::string(op == IrOpcode::MutexLock ? "ps_mutex_lock" : "ps_mutex_unlock") +
         "(rt, ps_resolve(rt, " + frameArgs() + ", " + a[0] + "));");
    return true;
  case IrOpcode::ConditionWait:
    line("ps_condition_wait(rt, ps_resolve(rt, " + frameArgs() + ", " + a[0] +
         "), ps_resolve(rt, " + frameArgs() + ", " + a[1] + "));");
    return true;
  case IrOpcode::ConditionNotify:
    line("ps_condition_notify(ps_resolve(rt, " + frameArgs() + ", " + a[0] + "));");
    return true;
  case IrOpcode::PrintI32:
    line("ps_emit(std::to_string(static_cast<int32_t>(" + a[0] + ")), " + flags + ");");
    return true;
  case IrOpcode::PrintI64:
    line("ps_emit(std::to_string(ps_s64(" + a[0] + ")), " + flags + ");");
    return true;
  case IrOpcode::PrintU64:
    line("ps_emit(std::to_string(" + a[0] + "), " + flags + ");");
    return true;
  case IrOpcode::PrintString: {
    const uint64_t stringIndex = decodePrintStringIndex(instruction.imm);
    if (stringIndex >= module_.stringTable.size()) {
      line("ps_fault(\"invalid string index in IR\");");
      return true;
    }
    // A line's newline is part of the literal, so the line goes out in one call (see ps_emit_line).
    const uint64_t printFlags = decodePrintFlags(instruction.imm);
    const std::string text = module_.stringTable[static_cast<size_t>(stringIndex)] +
                             ((printFlags & PrintFlagNewline) != 0 ? "\n" : "");
    line("ps_emit(" + cStringLiteral(text) + ", " + std::to_string(text.size()) + ", " +
         std::to_string(printFlags & ~static_cast<uint64_t>(PrintFlagNewline)) + ");");
    return true;
  }
  case IrOpcode::PrintStringDynamic:
    line("{");
    line("  const PsString &text = " + stringRef(a[0]) + ";");
    line("  ps_emit(text.data, text.size, " + flags + ");");
    line("}");
    return true;
  case IrOpcode::PrintArgv:
  case IrOpcode::PrintArgvUnsafe:
    line("ps_print_argv(rt, " + a[0] + ", " + flags + ", " +
         (op == IrOpcode::PrintArgvUnsafe ? "true" : "false") + ");");
    return true;
  case IrOpcode::HeapAlloc:
    defineStatement(instruction, "ps_heap_alloc(rt, " + a[0] + ")");
    return true;
  case IrOpcode::HeapAllocBytes:
    defineStatement(instruction, "ps_heap_alloc_bytes(rt, " + a[0] + ")");
    return true;
  case IrOpcode::StoreU8:
    defineStatement(instruction,
                    "ps_store_u8(rt, " + frameArgs() + ", " + a[0] + ", " + a[1] + ")");
    return true;
  case IrOpcode::HeapFree:
    line("ps_heap_free(rt, " + a[0] + ");");
    return true;
  case IrOpcode::HeapRealloc:
    defineStatement(instruction, "ps_heap_realloc(rt, " + a[0] + ", " + a[1] + ")");
    return true;
  case IrOpcode::LoadStringByte:
  case IrOpcode::LoadStringByteDynamic: {
    const bool dynamic = op == IrOpcode::LoadStringByteDynamic;
    const std::string result = resultVariable(instruction);
    line("{");
    if (dynamic) {
      line("  const uint64_t index = " + a[0] + ";");
    }
    line("  const uint64_t position = " + a[dynamic ? 1 : 0] + ";");
    line("  const PsString &text = " +
         stringRef(dynamic ? "index" : std::to_string(instruction.imm)) + ";");
    line(
        "  if (position >= text.size) {\n    ps_fault(\"string index out of bounds in IR\");\n  }");
    if (!result.empty()) {
      line("  " + result + " = static_cast<uint64_t>(static_cast<uint8_t>(text.data[position]));");
    }
    line("}");
    return true;
  }
  case IrOpcode::LoadStringLength:
    defineStatement(instruction, "static_cast<uint64_t>(" + stringRef(a[0]) + ".size)");
    return true;
  default:
    return emitFile(instruction, a, error);
  }
}

bool SsaFunctionEmitter::emitFile(const SsaInstruction &instruction,
                                  const std::vector<std::string> &a,
                                  std::string &error) {
  const IrOpcode op = instruction.op;
  switch (op) {
  case IrOpcode::FileOpenRead:
  case IrOpcode::FileOpenWrite:
  case IrOpcode::FileOpenAppend:
    defineStatement(instruction,
                    "ps_file_open(" + stringRef(std::to_string(instruction.imm)) + ", " +
                        fileOpenMode(op) + ")");
    return true;
  case IrOpcode::FileOpenReadDynamic:
  case IrOpcode::FileOpenWriteDynamic:
  case IrOpcode::FileOpenAppendDynamic:
    defineStatement(instruction, "ps_file_open(" + stringRef(a[0]) + ", " + fileOpenMode(op) + ")");
    return true;
  case IrOpcode::FileClose:
    defineStatement(instruction, "ps_file_close(" + a[0] + ")");
    return true;
  case IrOpcode::FileFlush:
    defineStatement(instruction, "ps_file_flush(" + a[0] + ")");
    return true;
  case IrOpcode::FileReadByte:
    // The VM sizes its locals from Load/Store/AddressOf only, so a read
    // target beyond them is its "invalid local index" fault.
    if (instruction.imm >= localCount_) {
      line("ps_fault(\"invalid local index in IR\");");
    } else {
      defineStatement(instruction,
                      "ps_file_read_byte(" + a[0] + ", " + local(instruction.imm) + ")");
    }
    return true;
  case IrOpcode::FileWriteI32:
    defineStatement(instruction,
                    "ps_file_write_text(" + a[0] + ", std::to_string(static_cast<int32_t>(" + a[1] +
                        ")))");
    return true;
  case IrOpcode::FileWriteI64:
    defineStatement(instruction,
                    "ps_file_write_text(" + a[0] + ", std::to_string(ps_s64(" + a[1] + ")))");
    return true;
  case IrOpcode::FileWriteU64:
    defineStatement(instruction, "ps_file_write_text(" + a[0] + ", std::to_string(" + a[1] + "))");
    return true;
  case IrOpcode::FileWriteString:
  case IrOpcode::FileWriteStringDynamic: {
    const bool dynamic = op == IrOpcode::FileWriteStringDynamic;
    const std::string result = resultVariable(instruction);
    line("{");
    line("  const PsString &text = " + stringRef(dynamic ? a[1] : std::to_string(instruction.imm)) +
         ";");
    line("  " + (result.empty() ? std::string() : result + " = ") + "ps_write_all(" + a[0] +
         ", text.data, text.size);");
    line("}");
    return true;
  }
  case IrOpcode::FileWriteByte:
    defineStatement(instruction, "ps_file_write_byte(" + a[0] + ", " + a[1] + ")");
    return true;
  case IrOpcode::FileWriteNewline:
    defineStatement(instruction, "ps_file_write_newline(" + a[0] + ")");
    return true;
  default:
    error = "optexe does not support opcode " + opcodeName(op) + " yet (in " + function_.name + ")";
    return false;
  }
}

} // namespace primec::optcpp
