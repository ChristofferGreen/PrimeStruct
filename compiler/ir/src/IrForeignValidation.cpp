#include "IrForeignValidation.h"

#include <unordered_set>

namespace primec {

bool validateImportTables(const IrModule &module, std::string &error) {
  std::unordered_set<std::string> importNames;
  for (const IrHostImport &import : module.hostImports) {
    if (import.name.empty()) {
      error = "empty IR host import name";
      return false;
    }
    if (!importNames.insert(import.name).second) {
      error = "duplicate IR host import name: " + import.name;
      return false;
    }
  }
  for (const IrForeignImport &import : module.foreignImports) {
    if (import.symbol.empty()) {
      error = "empty IR foreign import symbol";
      return false;
    }
    if (import.abi != "c" && import.abi != "cpp") {
      error = "IR foreign import " + import.symbol + " has an unknown abi: " + import.abi;
      return false;
    }
    for (const IrForeignValueKind kind : import.parameters) {
      if (kind == IrForeignValueKind::Void) {
        error = "IR foreign import " + import.symbol + " has a void parameter";
        return false;
      }
    }
  }
  return true;
}

std::string foreignCallProblem(const IrModule &module,
                               const IrInstruction &instruction,
                               IrValidationTarget target) {
  switch (target) {
  case IrValidationTarget::Vm:
    break; // the VM calls C through the bridge library it builds for the module (runtime/vm VmForeignBridge.h)
  case IrValidationTarget::Native:
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    break;
#else
    return "CallForeign needs the arm64 native backend: the x86_64 native backend has no C calling "
           "convention "
           "for foreign calls yet";
#endif
  case IrValidationTarget::Cpp:
    return "CallForeign is not supported on the simple C++ emitters yet";
  default:
    break;
  }
  if (instruction.imm >= module.foreignImports.size()) {
    return "invalid foreign import index";
  }
  if (module.foreignImports[static_cast<size_t>(instruction.imm)].abi == "cpp" &&
      (target == IrValidationTarget::Vm || target == IrValidationTarget::Native)) {
    return "a foreign function of abi cpp needs the optcpp or optexe emitters: the VM and native "
           "backends have no "
           "C++ bridge yet";
  }
  if (module.foreignImports[static_cast<size_t>(instruction.imm)].parameters.size() >
      MaxForeignParameterCount) {
    return "foreign import parameter count exceeds supported limit";
  }
  return "";
}

std::string widthMemoryProblem(const IrInstruction &instruction, IrValidationTarget target) {
  const char *name = instruction.op == IrOpcode::LoadWidth ? "LoadWidth" : "StoreWidth";
  switch (target) {
  case IrValidationTarget::Vm:
    break;
  case IrValidationTarget::Native:
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    break;
#else
    return std::string(name) + " needs the arm64 native backend";
#endif
  case IrValidationTarget::Cpp:
    return std::string(name) + " is not supported on the simple C++ emitters yet";
  default:
    break;
  }
  if (instruction.imm == 0 || instruction.imm > IrForeignValueKindMax) {
    return std::string(name) + " has an invalid memory kind";
  }
  return "";
}

std::string localBytesProblem(IrValidationTarget target) {
  switch (target) {
  case IrValidationTarget::Vm:
    return "";
  case IrValidationTarget::Native:
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    return "";
#else
    return "AddressOfLocalBytes needs the arm64 native backend";
#endif
  case IrValidationTarget::Cpp:
    return "AddressOfLocalBytes is not supported on the simple C++ emitters yet";
  default:
    return "";
  }
}

std::string foreignOpcodeProblem(const IrModule &module,
                                 const IrInstruction &instruction,
                                 IrValidationTarget target) {
  switch (instruction.op) {
  case IrOpcode::CallForeign:
    return foreignCallProblem(module, instruction, target);
  case IrOpcode::LoadWidth:
  case IrOpcode::StoreWidth:
    return widthMemoryProblem(instruction, target);
  case IrOpcode::AddressOfLocalBytes:
    return localBytesProblem(target);
  default:
    return "";
  }
}

} // namespace primec
