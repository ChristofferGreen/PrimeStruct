#include "IrToOptCppCallbacks.h"

#include "primec/ir/ForeignCppImports.h"
#include "IrToOptCppNames.h"

#include <algorithm>
#include <set>

namespace primec::optcpp {
namespace {

std::vector<IrForeignValueKind> parseSignature(const std::string &signature) {
  std::vector<IrForeignValueKind> kinds;
  size_t at = 0;
  while (at <= signature.size()) {
    const size_t comma = signature.find(',', at);
    const std::string part =
        signature.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
    kinds.push_back(static_cast<IrForeignValueKind>(std::stoi(part)));
    if (comma == std::string::npos) {
      break;
    }
    at = comma + 1;
  }
  return kinds;
}

// The slot value of the C value `expr` of `kind`, widened by its sign or by zeros.
std::string widenToSlot(IrForeignValueKind kind, const std::string &expr) {
  switch (kind) {
  case IrForeignValueKind::I8:
  case IrForeignValueKind::I16:
  case IrForeignValueKind::I32:
  case IrForeignValueKind::I64:
    return "static_cast<uint64_t>(static_cast<int64_t>(" + expr + "))";
  case IrForeignValueKind::Bool:
    return "(" + expr + " ? 1u : 0u)";
  case IrForeignValueKind::Pointer:
    return "static_cast<uint64_t>(reinterpret_cast<uintptr_t>(" + expr + "))";
  default:
    return "static_cast<uint64_t>(" + expr + ")";
  }
}

// The C value of kind `kind` the slot value `expr` holds.
std::string narrowFromSlot(IrForeignValueKind kind, const std::string &expr) {
  switch (kind) {
  case IrForeignValueKind::Bool:
    return "(" + expr + " != 0)";
  case IrForeignValueKind::Pointer:
    return "reinterpret_cast<void *>(static_cast<uintptr_t>(" + expr + "))";
  default:
    return "static_cast<" + std::string(foreignCType(kind)) + ">(" + expr + ")";
  }
}

} // namespace

std::vector<std::string> callbackSignatures(const std::vector<IrForeignImport> &imports) {
  std::set<std::string> found;
  for (const IrForeignImport &import : imports) {
    for (const std::string &pointee : import.parameterPointees) {
      if (!pointee.empty() && pointee.front() == '^') {
        found.insert(pointee.substr(1));
      }
    }
  }
  return {found.begin(), found.end()};
}

std::string callbackPointerSymbol(size_t id) {
  return "ps_c_fn_" + std::to_string(id);
}

void emitCallbackRuntime(std::ostringstream &source, const SsaModule &module) {
  const std::vector<std::string> signatures = callbackSignatures(module.foreignImports);
  if (signatures.empty()) {
    return;
  }
  source << "Rt *ps_callback_rt = nullptr;\n";
  for (size_t id = 0; id < signatures.size(); ++id) {
    const std::vector<IrForeignValueKind> kinds = parseSignature(signatures[id]);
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
        source << ", " << widenToSlot(kinds[p + 1], "a" + std::to_string(p));
      }
      source << ");\n";
      if (returnKind == IrForeignValueKind::Void) {
        source << "  (void)result;\n";
      } else {
        source << "  return " << narrowFromSlot(returnKind, "result") << ";\n";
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
