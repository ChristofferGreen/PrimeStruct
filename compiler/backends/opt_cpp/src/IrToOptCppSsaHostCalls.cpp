#include "IrToOptCppSsaFunction.h"

#include "IrToCppHostImports.h"
#include "primec/runtime/VmTextHeap.h"
#include "primec/support/CStringLiteral.h"

#include <string_view>

namespace primec::optcpp {

// The `__pstext_*` host functions are answered by the generated program's runtime (string heap and entry arguments).
bool SsaFunctionEmitter::emitTextHostCall(const SsaInstruction &instruction,
                                          const IrHostImport &import,
                                          std::string_view textName,
                                          const std::vector<std::string> &a) {
  const bool hasResult = import.returnKind != IrHostValueKind::Void;
  if (textName == "__pstext_argument") {
    defineStatement(instruction, "ps_text_argument(rt, " + a[0] + ")");
    return true;
  }
  if (textName == "__pstext_move" && import.parameters.size() == 3 && !hasResult) {
    line("ps_text_move(rt, " + a[0] + ", " + a[1] + ", " + a[2] + ");");
    return true;
  }
  if (textName == "__pstext_alloc" && import.parameters.size() == 1 && hasResult) {
    defineStatement(instruction, "ps_text_alloc(rt, " + a[0] + ")");
    return true;
  }
  if (textName == "__pstext_capacity" && import.parameters.size() == 1 && hasResult) {
    defineStatement(instruction, "ps_text_capacity(rt, " + a[0] + ")");
    return true;
  }
  if (textName == "__pstext_free" && import.parameters.size() == 1 && !hasResult) {
    line("ps_text_free(rt, " + a[0] + ");");
    return true;
  }
  if (textName == "__pstext_literal") {
    defineStatement(instruction, "ps_text_literal(rt, ps_strings, PsStringCount, " + a[0] + ")");
    return true;
  }
  std::string args = "{0";
  for (const std::string &argument : a) {
    args += ", " + argument;
  }
  line("{");
  line("  const uint64_t targs[] = " + args + "};");
  const std::string call =
      "ps_text_call(rt, " + cStringLiteral(std::string(textName)) + ", targs + 1)";
  const std::string result = resultVariable(instruction);
  line("  " + (result.empty() || !hasResult ? std::string() : result + " = ") + call + ";");
  line("}");
  return true;
}

bool SsaFunctionEmitter::emitHostCall(const SsaInstruction &instruction,
                                      const std::vector<std::string> &a,
                                      std::string &error) {
  if (instruction.imm >= module_.hostImports.size()) {
    error = "optexe found an invalid host import in " + function_.name;
    return false;
  }
  const IrHostImport &import = module_.hostImports[static_cast<size_t>(instruction.imm)];
  const std::string_view textName = textHostFunctionName(import.name);
  if (!textName.empty()) {
    return emitTextHostCall(instruction, import, textName, a);
  }
  // A byte pointer takes its length from the next argument, which is then read twice: the arguments are pinned.
  bool pinned = false;
  for (const IrHostValueKind kind : import.parameters) {
    pinned = pinned || kind == IrHostValueKind::BytePointer;
  }
  std::vector<std::string> arguments = a;
  if (pinned) {
    line("{");
    std::string pins = "  const uint64_t ";
    for (size_t i = 0; i < a.size(); ++i) {
      pins += (i == 0 ? "" : ", ") + ("h" + std::to_string(i)) + " = " + a[i];
      arguments[i] = "h" + std::to_string(i);
    }
    line(pins + ";");
  }
  std::string call = "::" + import.name + "(";
  for (size_t i = 0; i < import.parameters.size(); ++i) {
    const std::string &argSlot = arguments[i];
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
        error =
            "optexe found a byte pointer host parameter without a u64 length in " + function_.name;
        return false;
      }
      arg = "ps_host_bytes(rt, " + argSlot + ", " + arguments[i + 1] + ")";
      break;
    case IrHostValueKind::Void:
      error = "optexe found a void host parameter in " + function_.name;
      return false;
    }
    call += (i == 0 ? "" : ", ") + arg;
  }
  call += ")";
  std::string value;
  switch (import.returnKind) {
  case IrHostValueKind::Void:
    break;
  case IrHostValueKind::I32:
    value = "static_cast<uint64_t>(static_cast<int64_t>(" + call + "))";
    break;
  case IrHostValueKind::I64:
    value = "static_cast<uint64_t>(" + call + ")";
    break;
  case IrHostValueKind::U64:
    value = call;
    break;
  case IrHostValueKind::F32:
    value = "ps_slot_f32(" + call + ")";
    break;
  case IrHostValueKind::F64:
    value = "ps_slot_f64(" + call + ")";
    break;
  case IrHostValueKind::Bool:
    value = "(" + call + ") ? 1u : 0u";
    break;
  case IrHostValueKind::U8:
    value = "static_cast<uint64_t>(" + call + ")";
    break;
  case IrHostValueKind::Text:
    value = "ps_host_text_result(rt, " + call + ")";
    break;
  case IrHostValueKind::String:
    error = "optexe found a host function returning text in " + function_.name;
    return false;
  case IrHostValueKind::BytePointer:
    error = "optexe found a host function returning a byte pointer in " + function_.name;
    return false;
  }
  const bool resultRead = instruction.result != SsaNoValue && useCount_[instruction.result] != 0;
  if (import.returnKind == IrHostValueKind::Void || !resultRead) {
    line(call + ";");
  } else if (pinned) {
    const std::string result = resultVariable(instruction);
    line("  " + (result.empty() ? std::string() : result + " = ") + value + ";");
  } else {
    defineStatement(instruction, value);
  }
  if (pinned) {
    line("}");
  }
  return true;
}

} // namespace primec::optcpp
