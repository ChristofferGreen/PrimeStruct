#include "IrToOptCppCallbacks.h"

#include "primec/ir/ForeignCallCode.h"
#include "primec/ir/ForeignCppImports.h"
#include "IrToOptCppNames.h"

#include <algorithm>
#include <set>

namespace primec::optcpp {

std::string callbackPointerSymbol(size_t id) {
  return "ps_c_fn_" + std::to_string(id);
}

void emitCallbackDeclarations(std::ostringstream &source, const SsaModule &module) {
  const std::vector<std::string> signatures = callbackSignatures(module.foreignImports);
  if (signatures.empty()) {
    return;
  }
  source << "extern Rt *ps_callback_rt;\n";
  for (size_t id = 0; id < signatures.size(); ++id) {
    source << "void *" << callbackPointerSymbol(id) << "(Rt &rt, uint64_t address);\n";
  }
  source << "\n";
}

void emitCallbackRuntime(std::ostringstream &source, const SsaModule &module) {
  const std::vector<std::string> signatures = callbackSignatures(module.foreignImports);
  if (signatures.empty()) {
    return;
  }
  source << "Rt *ps_callback_rt = nullptr;\n";
  for (size_t id = 0; id < signatures.size(); ++id) {
    const std::vector<IrForeignValueKind> kinds = parseCallbackSignature(signatures[id]);
    const size_t parameterCount = kinds.size() - 1;
    const IrForeignValueKind returnKind = kinds.front();
    std::vector<size_t> targets;
    for (size_t index = 0; index < module.functions.size(); ++index) {
      if (module.functions[index].parameterTypes.size() != parameterCount) {
        continue;
      }
      targets.push_back(index);
      source << (returnKind == IrForeignValueKind::Void ? "void" : foreignCType(returnKind))
             << " ps_cb_" << id << "_" << index << "(";
      for (size_t p = 0; p < parameterCount; ++p) {
        source << (p == 0 ? "" : ", ") << foreignCType(kinds[p + 1]) << " a" << p;
      }
      source << ") {\n  const uint64_t result = " << functionSymbol(index) << "(*ps_callback_rt";
      for (size_t p = 0; p < parameterCount; ++p) {
        source << ", " << widenCallbackValue(kinds[p + 1], "a" + std::to_string(p));
      }
      source << ");\n";
      if (returnKind == IrForeignValueKind::Void) {
        source << "  (void)result;\n";
      } else {
        source << "  return " << narrowCallbackValue(returnKind, "result") << ";\n";
      }
      source << "}\n";
    }
    source << "void *" << callbackPointerSymbol(id)
           << "(Rt &rt, uint64_t address) {\n  ps_callback_rt = &rt;\n"
           << "  switch (address) {\n";
    for (const size_t index : targets) {
      source << "  case " << index + 1 << ": return reinterpret_cast<void *>(&ps_cb_" << id << "_"
             << index << ");\n";
    }
    source << "  default: ps_fault(\"a C callback names no function that takes " << parameterCount
           << " parameters\");\n  }\n}\n";
  }
  source << "\n";
}

} // namespace primec::optcpp
