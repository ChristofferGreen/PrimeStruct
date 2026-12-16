#include "IrToOptCppSsaFunction.h"

namespace primec::optcpp {

namespace {

// The C++ argument for the slot expression `slot`: a slot holds the value widened to 64 bits.
std::string foreignArgument(IrForeignValueKind kind, const std::string &slot) {
  switch (kind) {
  case IrForeignValueKind::I8:
    return "static_cast<int8_t>(" + slot + ")";
  case IrForeignValueKind::I16:
    return "static_cast<int16_t>(" + slot + ")";
  case IrForeignValueKind::I32:
    return "static_cast<int32_t>(" + slot + ")";
  case IrForeignValueKind::I64:
    return "ps_s64(" + slot + ")";
  case IrForeignValueKind::U8:
    return "static_cast<uint8_t>(" + slot + ")";
  case IrForeignValueKind::U16:
    return "static_cast<uint16_t>(" + slot + ")";
  case IrForeignValueKind::U32:
    return "static_cast<uint32_t>(" + slot + ")";
  case IrForeignValueKind::U64:
    return slot;
  case IrForeignValueKind::F32:
    return "ps_f32(" + slot + ")";
  case IrForeignValueKind::F64:
    return "ps_f64(" + slot + ")";
  case IrForeignValueKind::Bool:
    return "(" + slot + " != 0)";
  case IrForeignValueKind::Void:
  case IrForeignValueKind::Pointer:
    break;
  }
  return "";
}

// The slot value of the result `call`: a signed integer widens by its sign, an unsigned one by zeros.
std::string foreignResult(IrForeignValueKind kind, const std::string &call) {
  switch (kind) {
  case IrForeignValueKind::I8:
  case IrForeignValueKind::I16:
  case IrForeignValueKind::I32:
  case IrForeignValueKind::I64:
    return "static_cast<uint64_t>(static_cast<int64_t>(" + call + "))";
  case IrForeignValueKind::U8:
  case IrForeignValueKind::U16:
  case IrForeignValueKind::U32:
    return "static_cast<uint64_t>(" + call + ")";
  case IrForeignValueKind::U64:
    return call;
  case IrForeignValueKind::F32:
    return "ps_slot_f32(" + call + ")";
  case IrForeignValueKind::F64:
    return "ps_slot_f64(" + call + ")";
  case IrForeignValueKind::Bool:
    return "(" + call + ") ? 1u : 0u";
  case IrForeignValueKind::Void:
  case IrForeignValueKind::Pointer:
    break;
  }
  return "";
}

} // namespace

bool SsaFunctionEmitter::emitForeignCall(const SsaInstruction &instruction,
                                         const std::vector<std::string> &a,
                                         std::string &error) {
  if (instruction.imm >= module_.foreignImports.size()) {
    error = "optexe found an invalid foreign import in " + function_.name;
    return false;
  }
  const IrForeignImport &import = module_.foreignImports[static_cast<size_t>(instruction.imm)];
  if (a.size() != import.parameters.size()) {
    error = "optexe found a foreign call with the wrong argument count in " + function_.name;
    return false;
  }
  std::string call = "::" + import.symbol + "(";
  for (size_t i = 0; i < a.size(); ++i) {
    const std::string argument = foreignArgument(import.parameters[i], a[i]);
    if (argument.empty()) {
      error = "optexe cannot pass a parameter of foreign function " + import.symbol + " yet";
      return false;
    }
    call += (i == 0 ? "" : ", ") + argument;
  }
  call += ")";
  const bool resultRead = instruction.result != SsaNoValue && useCount_[instruction.result] != 0;
  if (import.returnKind == IrForeignValueKind::Void || !resultRead) {
    line(call + ";");
    return true;
  }
  const std::string value = foreignResult(import.returnKind, call);
  if (value.empty()) {
    error = "optexe cannot return a value of foreign function " + import.symbol + " yet";
    return false;
  }
  defineStatement(instruction, value);
  return true;
}

} // namespace primec::optcpp
