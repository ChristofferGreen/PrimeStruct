#include "IrToOptCppCallbacks.h"
#include "IrToOptCppSsaFunction.h"
#include "primec/ir/ForeignCallCode.h"
#include "primec/ir/ForeignCppImports.h"

namespace primec::optcpp {

// The slot value of the `kind` value stored at the machine address expression `address`, read at its real width.
std::string widthLoadExpression(IrForeignValueKind kind, const std::string &address) {
  const IrForeignValueKind memory =
      kind == IrForeignValueKind::Pointer ? IrForeignValueKind::U64 : kind;
  const std::string type = foreignCType(memory);
  return "[&]() { " + type +
         " psv; std::memcpy(&psv, reinterpret_cast<const void *>(static_cast<uintptr_t>(" +
         address + ")), sizeof psv); return " + foreignResultExpression(memory, "psv") + "; }()";
}

// The statement that writes the slot `value` cut to the width of `kind` at the machine address expression `address`.
std::string
widthStoreStatement(IrForeignValueKind kind, const std::string &address, const std::string &value) {
  const IrForeignValueKind memory =
      kind == IrForeignValueKind::Pointer ? IrForeignValueKind::U64 : kind;
  const std::string type = foreignCType(memory);
  return "{ " + type + " psv = " + foreignArgumentExpression(memory, "(" + value + ")") +
         "; std::memcpy(reinterpret_cast<void *>(static_cast<uintptr_t>(" + address +
         ")), &psv, sizeof psv); }";
}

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
  const bool resultRead = instruction.result != SsaNoValue && useCount_[instruction.result] != 0;
  const std::vector<std::string> signatures = callbackSignatures(module_.foreignImports);
  const ForeignCallbackPointer callbackPointer = [&](const std::string &signature,
                                                     const std::string &slot,
                                                     std::string &expression,
                                                     std::string &) {
    const size_t id = static_cast<size_t>(
        std::find(signatures.begin(), signatures.end(), signature) - signatures.begin());
    expression = callbackPointerSymbol(id) + "(rt, " + slot + ")";
    return true;
  };
  ForeignCallCode code;
  if (!buildForeignCall(import, a, resultRead, callbackPointer, code, error)) {
    return false;
  }
  const std::string &call = code.call;
  const std::string &declarations = code.declarations;
  const std::string &copyIn = code.copyIn;
  const std::string &copyOut = code.copyOut;
  const std::string &resultStorage = code.resultStorage;
  const std::string &value = code.value;
  const bool returns = !value.empty();
  if (declarations.empty() && resultStorage.empty()) {
    if (!returns) {
      line(call + ";");
      return true;
    }
    defineStatement(instruction, value);
    return true;
  }
  if (returns && resultStorage.empty()) {
    // One expression, so no declaration sits where a `goto` of the function could jump over it.
    defineStatement(instruction,
                    "[&]() -> uint64_t { " + declarations + copyIn +
                        " const uint64_t psv = " + value + "; " + copyOut + " return psv; }()");
    return true;
  }
  const std::string resultName = "psr" + std::to_string(instruction.result);
  if (returns) {
    line("uint64_t " + resultName + " = 0;");
  }
  line("{");
  line(declarations);
  line(copyIn);
  if (!resultStorage.empty()) {
    line(resultStorage + " = " + call + ";");
  } else {
    line(returns ? resultName + " = " + value + ";" : call + ";");
  }
  line(copyOut);
  line("}");
  if (returns) {
    defineStatement(instruction, resultName);
  }
  return true;
}

} // namespace primec::optcpp
