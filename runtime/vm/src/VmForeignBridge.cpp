#include "primec/runtime/VmForeignBridge.h"

#include "primec/ir/ForeignCallCode.h"
#include "primec/ir/ForeignCppImports.h"
#include "primec/ir/ForeignCppThunks.h"
#include "primec/support/Hash.h"
#include "primec/support/ProcessRunner.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <system_error>

#if defined(__unix__) || defined(__APPLE__)
#include <dlfcn.h>
#include <unistd.h>
#define PRIMEC_VM_BRIDGE_AVAILABLE 1
#endif

namespace primec {

namespace {

// The imports the code reachable from the entry calls, so a module that links a large C surface compiles only what a
// run can call. Function addresses and task starts count as reachable calls.
struct Reachable {
  std::set<size_t> imports;
  // The functions whose address the reachable code takes: the ones a C callback can name.
  std::set<size_t> addressTaken;
};

Reachable reachableForeign(const IrModule &module) {
  Reachable found;
  std::set<size_t> &imports = found.imports;
  std::vector<bool> seen(module.functions.size(), false);
  std::vector<size_t> pending;
  const auto reach = [&](uint64_t index) {
    if (index < seen.size() && !seen[static_cast<size_t>(index)]) {
      seen[static_cast<size_t>(index)] = true;
      pending.push_back(static_cast<size_t>(index));
    }
  };
  if (module.entryIndex >= 0) {
    reach(static_cast<uint64_t>(module.entryIndex));
  }
  while (!pending.empty()) {
    const size_t at = pending.back();
    pending.pop_back();
    for (const IrInstruction &instruction : module.functions[at].instructions) {
      switch (instruction.op) {
      case IrOpcode::Call:
      case IrOpcode::CallVoid:
      case IrOpcode::TaskSpawn:
        reach(instruction.imm);
        break;
      case IrOpcode::FunctionAddress:
        reach(instruction.imm); // the address is imm + 1, the function index is imm
        found.addressTaken.insert(static_cast<size_t>(instruction.imm));
        break;
      case IrOpcode::CallForeign:
        imports.insert(static_cast<size_t>(instruction.imm));
        break;
      default:
        break;
      }
    }
  }
  return found;
}

std::string bridgeFunctionName(size_t importIndex) {
  return "psb_call_" + std::to_string(importIndex);
}

const char *BridgePrelude = R"(
namespace {
struct PsAccess {
  void *context;
  uint8_t *(*bytes)(void *context, uint64_t address, uint64_t length);
  const uint8_t *(*readBytes)(void *context, uint64_t address, uint64_t length);
  uint64_t *(*slot)(void *context, uint64_t address);
  bool (*call)(void *context, uint64_t functionIndex, const uint64_t *arguments, size_t count, bool returnsValue,
               uint64_t *result, const char **fault);
};
struct PsFault {
  const char *message;
};
using Rt = const PsAccess;
[[noreturn]] inline void ps_fault(const char *message) { throw PsFault{message}; }
inline float ps_f32(uint64_t raw) { return std::bit_cast<float>(static_cast<uint32_t>(raw)); }
inline uint64_t ps_slot_f32(float value) { return static_cast<uint64_t>(std::bit_cast<uint32_t>(value)); }
inline double ps_f64(uint64_t raw) { return std::bit_cast<double>(raw); }
inline uint64_t ps_slot_f64(double value) { return std::bit_cast<uint64_t>(value); }
inline int64_t ps_s64(uint64_t value) { return static_cast<int64_t>(value); }
// The bytes of a byte-region address, all in one live region (address 0 with length 0 is null).
inline uint8_t *ps_host_bytes(Rt &rt, uint64_t address, uint64_t length) {
  if (address == 0 && length == 0) {
    return nullptr;
  }
  uint8_t *first = rt.bytes(rt.context, address, length);
  if (first == nullptr) {
    ps_fault("invalid byte pointer passed to foreign function");
  }
  return first;
}
// The same for a pointer C only reads: a read-only foreign byte region answers it.
inline const uint8_t *ps_host_read_bytes(Rt &rt, uint64_t address, uint64_t length) {
  if (address == 0 && length == 0) {
    return nullptr;
  }
  const uint8_t *first = rt.readBytes(rt.context, address, length);
  if (first == nullptr) {
    ps_fault("invalid byte pointer passed to foreign function");
  }
  return first;
}
// The 8-byte cell of a VM slot address (a VM local or heap slot a struct or out parameter lives in).
inline uint64_t *ps_slot(Rt &rt, uint64_t address) {
  uint64_t *cell = rt.slot(rt.context, address);
  if (cell == nullptr) {
    ps_fault("invalid slot address passed to foreign function");
  }
  return cell;
}
// The access of the foreign call in progress on this thread, and the fault a C callback raised: C cannot be unwound
// through, so a callback that faults makes every later callback of the call return at once, and the call fails when C
// returns.
thread_local const PsAccess *ps_callback_access = nullptr;
thread_local const char *ps_callback_fault = nullptr;
} // namespace
#define PS_R(address) ps_slot(rt, (address))
)";

std::string cacheDirectory(const VmForeignBridgeOptions &options) {
  if (!options.cacheDir.empty()) {
    return options.cacheDir;
  }
  if (const char *environment = std::getenv("PRIMEC_VM_BRIDGE_DIR");
      environment != nullptr && *environment != '\0') {
    return environment;
  }
  std::error_code ec;
  const std::filesystem::path temp = std::filesystem::temp_directory_path(ec);
  return (temp / "primec-vm-bridge").string();
}

// The C function pointers of the callback signatures: for each function the code takes the address of and that has as
// many parameters as the signature, a trampoline that widens the C arguments to slots and calls back into the VM, and
// `ps_c_fn_<id>(rt, address)`, which turns a function address (index + 1) into the trampoline's pointer.
std::string emitCallbackTrampolines(const IrModule &module,
                                    const std::vector<std::string> &signatures,
                                    const std::set<size_t> &addressTaken) {
  std::string source;
  for (size_t id = 0; id < signatures.size(); ++id) {
    const std::vector<IrForeignValueKind> kinds = parseCallbackSignature(signatures[id]);
    const size_t count = kinds.size() - 1;
    const IrForeignValueKind returnKind = kinds.front();
    const bool returns = returnKind != IrForeignValueKind::Void;
    const std::string returnType = returns ? foreignCType(returnKind) : "void";
    std::vector<size_t> targets;
    for (const size_t index : addressTaken) {
      if (index >= module.functions.size() || module.functions[index].parameterCount != count) {
        continue;
      }
      targets.push_back(index);
      source += returnType + " ps_cb_" + std::to_string(id) + "_" + std::to_string(index) + "(";
      for (size_t p = 0; p < count; ++p) {
        source +=
            std::string(p == 0 ? "" : ", ") + foreignCType(kinds[p + 1]) + " a" + std::to_string(p);
      }
      source += ") {\n  if (ps_callback_fault != nullptr) {\n    return" +
                std::string(returns ? " static_cast<" + returnType + ">(0)" : "") +
                ";\n  }\n  const uint64_t arguments[" + std::to_string(count + 1) + "] = {";
      for (size_t p = 0; p < count; ++p) {
        source += widenCallbackValue(kinds[p + 1], "a" + std::to_string(p)) + ", ";
      }
      source += "0};\n  uint64_t result = 0;\n  const char *fault = nullptr;\n";
      source += "  if (!ps_callback_access->call(ps_callback_access->context, " +
                std::to_string(index) + ", arguments, " + std::to_string(count) + ", " +
                (returns ? "true" : "false") +
                ", &result, &fault)) {\n    ps_callback_fault = fault != nullptr ? fault : \"C "
                "callback faulted\";\n    return" +
                std::string(returns ? " static_cast<" + returnType + ">(0)" : "") + ";\n  }\n";
      source += returns ? "  return " + narrowCallbackValue(returnKind, "result") + ";\n}\n"
                        : "  (void)result;\n}\n";
    }
    source += "void *ps_c_fn_" + std::to_string(id) +
              "(Rt &rt, uint64_t address) {\n  (void)rt;\n  switch (address) {\n";
    for (const size_t index : targets) {
      source += "  case " + std::to_string(index + 1) +
                ": return reinterpret_cast<void *>(&ps_cb_" + std::to_string(id) + "_" +
                std::to_string(index) + ");\n";
    }
    source += "  default: ps_fault(\"a C callback names no function that takes " +
              std::to_string(count) + " parameters\");\n  }\n}\n";
  }
  return source + "\n";
}

} // namespace

std::string VmForeignBridge::generateSource(const IrModule &original, std::string &error) {
  const Reachable reachableAll = reachableForeign(original);
  const std::set<size_t> &reachable = reachableAll.imports;
  if (reachable.empty()) {
    error = "the module calls no foreign function";
    return "";
  }
  // A C++ import becomes a C thunk (defined in this bridge) for the reachable ones only.
  IrModule lowered;
  std::string thunkSource;
  const bool hasCpp = moduleHasCppForeignImports(original);
  if (hasCpp) {
    lowered = original;
    if (!lowerCppImportsToThunks(lowered, &reachable, thunkSource, error)) {
      return "";
    }
  }
  const IrModule &module = hasCpp ? lowered : original;
  std::vector<IrForeignImport> used;
  for (const size_t index : reachable) {
    if (index >= module.foreignImports.size()) {
      error = "invalid foreign import index in IR";
      return "";
    }
    used.push_back(module.foreignImports[index]);
  }
  if (!validateForeignImportsForCpp(used, error)) {
    const std::string prefix = "optexe ";
    if (error.rfind(prefix, 0) == 0) {
      error = "the VM " + error.substr(prefix.size());
    }
    return "";
  }
  std::string source = "#include <bit>\n#include <cstdint>\n#include <cstring>\n\n";
  source += thunkSource;
  source += foreignImportDeclarations(used);
  source += BridgePrelude;
  source += "\n";
  const std::vector<std::string> signatures = callbackSignatures(used);
  source += emitCallbackTrampolines(module, signatures, reachableAll.addressTaken);
  for (const size_t index : reachable) {
    const IrForeignImport &import = module.foreignImports[index];
    std::vector<std::string> arguments;
    for (size_t i = 0; i < import.parameters.size(); ++i) {
      arguments.push_back("args[" + std::to_string(i) + "]");
    }
    ForeignCallCode code;
    const ForeignCallbackPointer callbackPointer = [&](const std::string &signature,
                                                       const std::string &slot,
                                                       std::string &expression,
                                                       std::string &) {
      const size_t id = static_cast<size_t>(
          std::find(signatures.begin(), signatures.end(), signature) - signatures.begin());
      expression = "ps_c_fn_" + std::to_string(id) + "(rt, " + slot + ")";
      return true;
    };
    if (!buildForeignCall(import, arguments, true, callbackPointer, code, error)) {
      const std::string optexe = "optexe ";
      if (error.rfind(optexe, 0) == 0) {
        error = "the VM " + error.substr(optexe.size());
      } else if (error.find("takes a callback") != std::string::npos) {
        error =
            "foreign function " + import.symbol + " takes a callback, which the VM cannot pass yet";
      }
      return "";
    }
    source +=
        "extern \"C\" int " + bridgeFunctionName(index) +
        "(const PsAccess *access, const uint64_t *args, uint64_t *result, const char **fault) {\n";
    source += "  const PsAccess &rt = *access;\n  (void)rt;\n  (void)args;\n  ps_callback_access = "
              "access;\n  ps_callback_fault = nullptr;\n  try {\n    uint64_t "
              "psv = 0;\n    {\n";
    source += "      " + code.declarations + "\n      " + code.copyIn + "\n";
    if (!code.resultStorage.empty()) {
      source += "      " + code.resultStorage + " = " + code.call + ";\n";
    } else if (!code.value.empty()) {
      source += "      psv = " + code.value + ";\n";
    } else {
      source += "      " + code.call + ";\n";
    }
    source += "      " + code.copyOut + "\n    }\n";
    source += "    if (ps_callback_fault != nullptr) {\n      *fault = ps_callback_fault;\n      "
              "return 0;\n    }\n";
    source += "    *result = psv;\n    return 1;\n";
    source += "  } catch (const PsFault &problem) {\n    *fault = problem.message;\n    return "
              "0;\n  }\n}\n\n";
  }
  return source;
}

std::unique_ptr<VmForeignBridge> VmForeignBridge::build(const IrModule &module,
                                                        const VmForeignBridgeOptions &options,
                                                        std::string &error) {
#if !defined(PRIMEC_VM_BRIDGE_AVAILABLE)
  (void)module;
  (void)options;
  error = "this host cannot load a foreign bridge library";
  return nullptr;
#else
  const std::string source = generateSource(module, error);
  if (source.empty()) {
    return nullptr;
  }
  std::string keyText = source;
  for (const std::string &argument : options.linkArgs) {
    keyText += "\n" + argument;
  }
  const std::string key = [&] {
    char text[17];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(fnv1a64(keyText)));
    return std::string(text);
  }();
  const std::filesystem::path directory = cacheDirectory(options);
  std::error_code ec;
  std::filesystem::create_directories(directory, ec);
  if (ec) {
    error = "cannot create the foreign bridge cache " + directory.string() + ": " + ec.message();
    return nullptr;
  }
  const std::filesystem::path library = directory / ("bridge_" + key + ".dylib");
  if (!std::filesystem::exists(library)) {
    // Compile next to the result and rename, so a concurrent run never loads a half-written library.
    const std::string unique = std::to_string(static_cast<long long>(getpid()));
    const std::filesystem::path sourcePath = directory / ("bridge_" + key + "_" + unique + ".cpp");
    const std::filesystem::path partial = directory / ("bridge_" + key + "_" + unique + ".tmp");
    {
      std::ofstream out(sourcePath);
      out << source;
      if (!out) {
        error = "cannot write the foreign bridge source " + sourcePath.string();
        return nullptr;
      }
    }
    std::vector<std::string> command = {"clang++",
                                        "-std=c++23",
                                        "-O1",
                                        "-shared",
                                        "-fPIC",
                                        "-ffp-contract=off",
                                        sourcePath.string(),
                                        "-o",
                                        partial.string()};
    command.insert(command.end(), options.linkArgs.begin(), options.linkArgs.end());
    const bool compiled = systemProcessRunner().run(command) == 0;
    std::filesystem::remove(sourcePath, ec);
    if (!compiled) {
      std::filesystem::remove(partial, ec);
      error = "the foreign bridge library did not compile (does a header or library named by the "
              "program exist, and is "
              "a C++ compiler on the path?)";
      return nullptr;
    }
    std::filesystem::rename(partial, library, ec);
    if (ec) {
      std::filesystem::remove(partial, ec);
      if (!std::filesystem::exists(library)) {
        error = "cannot store the foreign bridge library " + library.string();
        return nullptr;
      }
    }
  }
  std::unique_ptr<VmForeignBridge> bridge(new VmForeignBridge());
  bridge->library_ = dlopen(library.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (bridge->library_ == nullptr) {
    const char *reason = dlerror();
    error = std::string("cannot load the foreign bridge library: ") +
            (reason != nullptr ? reason : "unknown error");
    return nullptr;
  }
  bridge->functions_.assign(module.foreignImports.size(), nullptr);
  for (const size_t index : reachableForeign(module).imports) {
    void *symbol = dlsym(bridge->library_, bridgeFunctionName(index).c_str());
    if (symbol == nullptr) {
      error = "the foreign bridge library lacks " + bridgeFunctionName(index);
      return nullptr;
    }
    bridge->functions_[index] = reinterpret_cast<CallFunction>(symbol);
  }
  return bridge;
#endif
}

VmForeignBridge::~VmForeignBridge() {
#if defined(PRIMEC_VM_BRIDGE_AVAILABLE)
  if (library_ != nullptr) {
    dlclose(library_);
  }
#endif
}

bool VmForeignBridge::call(size_t importIndex,
                           const VmForeignAccess &access,
                           const uint64_t *arguments,
                           uint64_t &result,
                           std::string &error) const {
  if (importIndex >= functions_.size() || functions_[importIndex] == nullptr) {
    error = "foreign import " + std::to_string(importIndex) + " is not part of the foreign bridge";
    return false;
  }
  const char *fault = nullptr;
  result = 0;
  if (functions_[importIndex](&access, arguments, &result, &fault) == 0) {
    error = fault != nullptr ? fault : "foreign call faulted";
    return false;
  }
  return true;
}

} // namespace primec
