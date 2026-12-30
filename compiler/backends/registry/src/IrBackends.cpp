#include "primec/backend/IrBackends.h"

#include "primec/backend/ExternalTooling.h"
#include "primec/backend/IrBackendProfiles.h"
#include "primec/ir/ForeignCppThunks.h"
#include "primec/ir/IrSerializer.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/backend/IrToOptCppShards.h"
#include "primec/backend/IrToGlslEmitter.h"
#include "primec/backend/NativeEmitter.h"
#include "primec/support/ProcessRunner.h"
#include "primec/support/TempPaths.h"
#include "primec/runtime/Vm.h"
#include "primec/runtime/VmOsHost.h"
#include "primec/backend/WasmEmitter.h"

#include <cstdlib>
#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace primec {
namespace {

bool writeBinaryFile(const std::string &path, const std::vector<uint8_t> &data) {
  std::ofstream out(path, std::ios::binary);
  if (!out.is_open()) {
    return false;
  }
  out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
  return static_cast<bool>(out);
}

bool writeTextFile(const std::string &path, const std::string &data) {
  std::ofstream out(path);
  if (!out.is_open()) {
    return false;
  }
  out << data;
  return static_cast<bool>(out);
}

std::string injectComputeLayout(const std::string &glslSource) {
  const std::string layoutLine = "layout(local_size_x = 1, local_size_y = 1, local_size_z = 1) in;\n";
  size_t versionPos = glslSource.find("#version");
  if (versionPos == std::string::npos) {
    return "#version 450\n" + layoutLine + glslSource;
  }
  size_t lineEnd = glslSource.find('\n', versionPos);
  if (lineEnd == std::string::npos) {
    return glslSource + "\n" + layoutLine;
  }
  return glslSource.substr(0, lineEnd + 1) + layoutLine + glslSource.substr(lineEnd + 1);
}

template <typename ModuleT>
void enqueueComputeKernelIfDispatch(const ModuleT &m,
                                    std::size_t idx,
                                    std::vector<bool> &reach,
                                    std::deque<std::size_t> &pending) {
  const auto &fn = m.functions[idx];
  if (!fn.computeDispatchInfo.isDispatchWrapper)
    return;
  for (std::size_t k = 0; k < m.functions.size(); ++k)
    if (!reach[k] && m.functions[k].name == fn.computeDispatchInfo.kernelFunctionName)
      reach[k] = true, pending.push_back(k);
}

IrModule pruneIrModuleToReachableFunctions(const IrModule &module) {
  const std::size_t functionCount = module.functions.size();
  if (functionCount == 0 || module.entryIndex < 0 ||
      static_cast<std::size_t>(module.entryIndex) >= functionCount) {
    return module;
  }

  std::vector<bool> reachable(functionCount, false);
  std::deque<std::size_t> pending;
  const std::size_t entryIndex = static_cast<std::size_t>(module.entryIndex);
  reachable[entryIndex] = true;
  pending.push_back(entryIndex);

  while (!pending.empty()) {
    const std::size_t functionIndex = pending.front();
    pending.pop_front();
    const auto &function = module.functions[functionIndex];
    enqueueComputeKernelIfDispatch(module, functionIndex, reachable, pending);
    for (const auto &instruction : function.instructions) {
      if (instruction.op != IrOpcode::Call && instruction.op != IrOpcode::CallVoid &&
          instruction.op != IrOpcode::TaskSpawn && instruction.op != IrOpcode::FunctionAddress) {
        continue;
      }
      const std::size_t targetIndex = static_cast<std::size_t>(instruction.imm);
      if (targetIndex >= functionCount || reachable[targetIndex]) {
        continue;
      }
      reachable[targetIndex] = true;
      pending.push_back(targetIndex);
    }
  }

  std::vector<int32_t> oldToNew(functionCount, -1);
  IrModule pruned;
  pruned.stringTable = module.stringTable;
  pruned.structLayouts = module.structLayouts;
  pruned.instructionSourceMap = module.instructionSourceMap;
  pruned.functions.reserve(functionCount);
  for (std::size_t oldIndex = 0; oldIndex < functionCount; ++oldIndex) {
    if (!reachable[oldIndex]) {
      continue;
    }
    oldToNew[oldIndex] = static_cast<int32_t>(pruned.functions.size());
    pruned.functions.push_back(module.functions[oldIndex]);
  }

  pruned.entryIndex = oldToNew[entryIndex];
  // Host imports the surviving functions call, renumbered in first-use order, so a program
  // is only asked for the host functions it can actually reach.
  std::vector<int32_t> hostOldToNew(module.hostImports.size(), -1);
  std::vector<int32_t> foreignOldToNew(module.foreignImports.size(), -1);
  for (auto &function : pruned.functions) {
    for (auto &instruction : function.instructions) {
      if (instruction.op == IrOpcode::CallForeign) {
        const std::size_t oldImport = static_cast<std::size_t>(instruction.imm);
        if (oldImport < foreignOldToNew.size()) {
          if (foreignOldToNew[oldImport] < 0) {
            foreignOldToNew[oldImport] = static_cast<int32_t>(pruned.foreignImports.size());
            pruned.foreignImports.push_back(module.foreignImports[oldImport]);
          }
          instruction.imm = static_cast<uint64_t>(foreignOldToNew[oldImport]);
        }
        continue;
      }
      if (instruction.op == IrOpcode::CallHost) {
        const std::size_t oldImport = static_cast<std::size_t>(instruction.imm);
        if (oldImport < hostOldToNew.size()) {
          if (hostOldToNew[oldImport] < 0) {
            hostOldToNew[oldImport] = static_cast<int32_t>(pruned.hostImports.size());
            pruned.hostImports.push_back(module.hostImports[oldImport]);
          }
          instruction.imm = static_cast<uint64_t>(hostOldToNew[oldImport]);
        }
        continue;
      }
      if (instruction.op != IrOpcode::Call && instruction.op != IrOpcode::CallVoid &&
          instruction.op != IrOpcode::TaskSpawn && instruction.op != IrOpcode::FunctionAddress) {
        continue;
      }
      const std::size_t oldTarget = static_cast<std::size_t>(instruction.imm);
      if (oldTarget >= oldToNew.size() || oldToNew[oldTarget] < 0) {
        continue;
      }
      instruction.imm = static_cast<uint64_t>(oldToNew[oldTarget]);
    }
  }

  return pruned;
}

SsaModule pruneSsaModuleToReachableFunctions(const SsaModule &module) {
  const std::size_t functionCount = module.functions.size();
  if (functionCount == 0 || module.entryIndex < 0 ||
      static_cast<std::size_t>(module.entryIndex) >= functionCount) {
    return module;
  }
  const auto callsFunction = [](const SsaInstruction &instruction) {
    return instruction.kind == SsaInstructionKind::Op &&
           (instruction.op == IrOpcode::Call || instruction.op == IrOpcode::CallVoid ||
            instruction.op == IrOpcode::TaskSpawn || instruction.op == IrOpcode::FunctionAddress);
  };
  std::vector<bool> reachable(functionCount, false);
  std::deque<std::size_t> pending;
  reachable[static_cast<std::size_t>(module.entryIndex)] = true;
  pending.push_back(static_cast<std::size_t>(module.entryIndex));
  while (!pending.empty()) {
    const std::size_t functionIndex = pending.front();
    pending.pop_front();
    const auto &function = module.functions[functionIndex];
    enqueueComputeKernelIfDispatch(module, functionIndex, reachable, pending);
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        if (!callsFunction(instruction)) {
          continue;
        }
        const std::size_t target = static_cast<std::size_t>(instruction.imm);
        if (target < functionCount && !reachable[target]) {
          reachable[target] = true;
          pending.push_back(target);
        }
      }
    }
  }
  std::vector<int32_t> oldToNew(functionCount, -1);
  SsaModule pruned;
  pruned.schemaVersion = module.schemaVersion;
  pruned.stringTable = module.stringTable;
  pruned.structLayouts = module.structLayouts;
  pruned.instructionSourceMap = module.instructionSourceMap;
  pruned.stringPushesMarked = module.stringPushesMarked;
  for (std::size_t oldIndex = 0; oldIndex < functionCount; ++oldIndex) {
    if (reachable[oldIndex]) {
      oldToNew[oldIndex] = static_cast<int32_t>(pruned.functions.size());
      pruned.functions.push_back(module.functions[oldIndex]);
    }
  }
  pruned.entryIndex = oldToNew[static_cast<std::size_t>(module.entryIndex)];
  std::vector<int32_t> hostOldToNew(module.hostImports.size(), -1);
  std::vector<int32_t> foreignOldToNew(module.foreignImports.size(), -1);
  for (SsaFunction &function : pruned.functions) {
    for (SsaBlock &block : function.blocks) {
      for (SsaInstruction &instruction : block.instructions) {
        if (instruction.kind != SsaInstructionKind::Op) {
          continue;
        }
        if (instruction.op == IrOpcode::CallForeign) {
          const std::size_t oldImport = static_cast<std::size_t>(instruction.imm);
          if (oldImport < foreignOldToNew.size()) {
            if (foreignOldToNew[oldImport] < 0) {
              foreignOldToNew[oldImport] = static_cast<int32_t>(pruned.foreignImports.size());
              pruned.foreignImports.push_back(module.foreignImports[oldImport]);
            }
            instruction.imm = static_cast<uint64_t>(foreignOldToNew[oldImport]);
          }
        } else if (instruction.op == IrOpcode::CallHost) {
          const std::size_t oldImport = static_cast<std::size_t>(instruction.imm);
          if (oldImport < hostOldToNew.size()) {
            if (hostOldToNew[oldImport] < 0) {
              hostOldToNew[oldImport] = static_cast<int32_t>(pruned.hostImports.size());
              pruned.hostImports.push_back(module.hostImports[oldImport]);
            }
            instruction.imm = static_cast<uint64_t>(hostOldToNew[oldImport]);
          }
        } else if (callsFunction(instruction)) {
          const std::size_t oldTarget = static_cast<std::size_t>(instruction.imm);
          if (oldTarget < oldToNew.size() && oldToNew[oldTarget] >= 0) {
            instruction.imm = static_cast<uint64_t>(oldToNew[oldTarget]);
          }
        }
      }
    }
  }
  return pruned;
}

// The C++ of the reachable part of a module: from its SSA form when the pipeline has one, else from the PSIR.
bool emitPrunedCppSource(IrToOptCppEmitter &emitter,
                         const IrModule *psir,
                         const SsaModule *ssa,
                         const IrModule *checks,
                         std::string &cppSource,
                         std::string &error) {
  const bool emitted =
      ssa != nullptr
          ? emitter.emitSsaSource(pruneSsaModuleToReachableFunctions(*ssa), cppSource, error)
          : emitter.emitSource(pruneIrModuleToReachableFunctions(*psir), cppSource, error);
  if (emitted && checks != nullptr && !checks->foreignStructChecks.empty()) {
    // The headers of the `layout(c)` structs come first, their `static_assert`s after the program.
    cppSource = optCppForeignStructHeaders(*checks) + cppSource + "\n" +
                optCppForeignStructAsserts(*checks);
  }
  return emitted;
}

// Whether the program names a C header, to check a `layout(c)` struct against it or to declare a foreign function.
bool usesForeignHeader(const IrModule *module) {
  if (module == nullptr) {
    return false;
  }
  if (!module->foreignStructChecks.empty()) {
    return true;
  }
  for (const IrForeignImport &import : module->foreignImports) {
    if (!import.header.empty()) {
      return true;
    }
  }
  return false;
}

// The link arguments of the host C++ compile: --link-arg, plus the source file's directory when the program names a
// C header, so `header="name.h"` is found next to the source.
std::vector<std::string> hostLinkArgs(const IrBackendEmitOptions &options, const IrModule *checks) {
  std::vector<std::string> args = options.linkArgs;
  if (usesForeignHeader(checks) && !options.inputPath.empty()) {
    args.push_back(
        "-I" +
        std::filesystem::absolute(std::filesystem::path(options.inputPath)).parent_path().string());
  }
  return args;
}

class VmIrBackend final : public IrBackend {
public:
  std::string_view emitKind() const override {
    return "vm";
  }

  const IrBackendDiagnostics &diagnostics() const override {
    return vmIrBackendDiagnostics();
  }

  IrValidationTarget validationTarget(const Options & /*options*/) const override {
    return IrValidationTarget::Vm;
  }

  bool requiresOutputPath() const override {
    return false;
  }

  void normalizeLoweringError(std::string &error) const override {
    normalizeVmLoweringError(error);
  }

  bool emit(const IrModule &module,
            const IrBackendEmitOptions &options,
            IrBackendEmitResult &result,
            std::string &error) const override {
    Vm vm;
    std::vector<std::string_view> args;
    args.reserve(1 + options.programArgs.size());
    args.push_back(options.inputPath);
    for (const auto &arg : options.programArgs) {
      args.push_back(arg);
    }
    vm.setScheduleSeed(options.vmScheduleSeed);
    vm.setTaskThreads(options.vmThreads);
    vm.setSyncRecordPath(options.vmRecordSyncPath);
    vm.setSyncReplayPath(options.vmReplaySyncPath);
    vm.setForeignLinkArgs(hostLinkArgs(options, &module));
    uint64_t vmResult = 0;
    if (!vm.execute(module, vmResult, error, args, vmOsHostFunctions())) {
      return false;
    }
    result.exitCode = static_cast<int>(static_cast<int32_t>(vmResult));
    return true;
  }

  bool emitsFromSsa() const override {
    return true;
  }

  bool emitSsa(const SsaModule &ssa,
               const IrModule &psir,
               const IrBackendEmitOptions &options,
               IrBackendEmitResult &result,
               std::string &error) const override {
    Vm vm;
    std::vector<std::string_view> args;
    args.reserve(1 + options.programArgs.size());
    args.push_back(options.inputPath);
    for (const auto &arg : options.programArgs) {
      args.push_back(arg);
    }
    vm.setScheduleSeed(options.vmScheduleSeed);
    vm.setTaskThreads(options.vmThreads);
    vm.setSyncRecordPath(options.vmRecordSyncPath);
    vm.setSyncReplayPath(options.vmReplaySyncPath);
    vm.setForeignLinkArgs(hostLinkArgs(options, &psir));
    uint64_t vmResult = 0;
    if (!vm.executeSsa(ssa, psir, vmResult, error, args, vmOsHostFunctions())) {
      return false;
    }
    result.exitCode = static_cast<int>(static_cast<int32_t>(vmResult));
    return true;
  }
};

class NativeIrBackend final : public IrBackend {
public:
  std::string_view emitKind() const override {
    return "native";
  }

  const IrBackendDiagnostics &diagnostics() const override {
    static constexpr IrBackendDiagnostics Diagnostics = {
        .loweringDiagnosticCode = DiagnosticCode::LoweringError,
        .validationDiagnosticCode = DiagnosticCode::LoweringError,
        .inliningDiagnosticCode = DiagnosticCode::LoweringError,
        .emitDiagnosticCode = DiagnosticCode::EmitError,
        .loweringErrorPrefix = "Native lowering error: ",
        .validationErrorPrefix = "Native IR validation error: ",
        .inliningErrorPrefix = "Native IR inlining error: ",
        .emitErrorPrefix = "Native emit error: ",
        .backendTag = "native",
        .loweringBackendName = "native",
    };
    return Diagnostics;
  }

  IrValidationTarget validationTarget(const Options & /*options*/) const override {
    return IrValidationTarget::Native;
  }

  bool requiresOutputPath() const override {
    return true;
  }

  bool emitsFromSsa() const override {
    return true;
  }

  bool emit(const IrModule &module,
            const IrBackendEmitOptions &options,
            IrBackendEmitResult &result,
            std::string &error) const override {
    return emitFrom(module, nullptr, options, result, error);
  }

  // The functions the register allocator plans are planned and walked as SSA; the module is what the others, the
  // frame layouts and the call targets are read from.
  bool emitSsa(const SsaModule &ssa,
               const IrModule &psir,
               const IrBackendEmitOptions &options,
               IrBackendEmitResult &result,
               std::string &error) const override {
    return emitFrom(psir, &ssa, options, result, error);
  }

private:
  bool emitFrom(const IrModule &module,
                const SsaModule *ssa,
                const IrBackendEmitOptions &options,
                IrBackendEmitResult &result,
                std::string &error) const {
    // A C++ import becomes a C thunk in a shared library built next to the executable, which the executable binds.
    IrModule loweredStorage;
    const IrModule *nativeModule = &module;
    std::string bridgeLibrary;
    if (moduleHasCppForeignImports(module)) {
      loweredStorage = module;
      std::string thunkSource;
      if (!lowerCppImportsToThunks(loweredStorage, nullptr, thunkSource, error)) {
        return false;
      }
      bridgeLibrary = std::filesystem::absolute(options.outputPath + ".cppbridge.dylib").string();
      if (!compileCppThunkLibrary(
              thunkSource, hostLinkArgs(options, &module), bridgeLibrary, error)) {
        return false;
      }
      nativeModule = &loweredStorage;
    }
    NativeEmitter nativeEmitter;
    NativeEmitterOptions emitterOptions;
    emitterOptions.ssa = ssa;
    emitterOptions.promoteLocals = options.optimizationLevel >= 1;
    emitterOptions.deferOperands = options.optimizationLevel >= 1;
    emitterOptions.registerAllocation = options.optimizationLevel >= 2;
    // --link-arg names the libraries the host functions come from: for the native backend, the .dylib ones.
    for (const std::string &arg : options.linkArgs) {
      if (arg.size() > 6 && arg.compare(arg.size() - 6, 6, ".dylib") == 0) {
        emitterOptions.dylibs.push_back(arg);
      }
    }
    if (!bridgeLibrary.empty()) {
      emitterOptions.dylibs.push_back(bridgeLibrary);
    }
    NativeEmitterInstrumentation instrumentation;
    const bool emitted =
        nativeEmitter.emitExecutable(*nativeModule,
                                     options.outputPath,
                                     error,
                                     options.collectReport ? &instrumentation : nullptr,
                                     emitterOptions);
    if (emitted && options.collectReport) {
      result.report = formatNativeRegisterAllocationReport(instrumentation);
    }
    return emitted;
  }
};

class SerializeIrBackend final : public IrBackend {
public:
  std::string_view emitKind() const override {
    return "ir";
  }

  const IrBackendDiagnostics &diagnostics() const override {
    static constexpr IrBackendDiagnostics Diagnostics = {
        .loweringDiagnosticCode = DiagnosticCode::LoweringError,
        .validationDiagnosticCode = DiagnosticCode::IrSerializeError,
        .inliningDiagnosticCode = DiagnosticCode::IrSerializeError,
        .emitDiagnosticCode = DiagnosticCode::IrSerializeError,
        .loweringErrorPrefix = "IR lowering error: ",
        .validationErrorPrefix = "IR validation error: ",
        .inliningErrorPrefix = "IR inlining error: ",
        .emitErrorPrefix = "IR serialize error: ",
        .backendTag = "ir",
        .loweringBackendName = "IR",
    };
    return Diagnostics;
  }

  // A `.psir` file is VM bytecode: every consumer loads it for the VM (`Script::loadBytecode`, `primevm`,
  // `--link`, library archives), so the module is lowered for the VM, with real calls and tasks.
  IrValidationTarget validationTarget(const Options & /*options*/) const override {
    return IrValidationTarget::Vm;
  }

  bool requiresOutputPath() const override {
    return true;
  }

  // The module is written from the typed SSA form the optimizer ran on, converted back to PSIR: a value with several
  // readers has a local slot where the lowering had a Dup. A module no pass ran on in SSA is written as it is.
  bool emitsFromSsa() const override {
    return true;
  }

  bool emitSsaNeedsPsir() const override {
    return false;
  }

  bool emit(const IrModule &module,
            const IrBackendEmitOptions &options,
            IrBackendEmitResult & /*result*/,
            std::string &error) const override {
    return write(module, options, error);
  }

  bool emitSsa(const SsaModule &module,
               const IrModule &psir,
               const IrBackendEmitOptions &options,
               IrBackendEmitResult & /*result*/,
               std::string &error) const override {
    IrModule converted;
    if (!convertSsaToPsir(module, converted, error)) {
      return false;
    }
    (void)psir;
    return write(converted, options, error);
  }

private:
  static bool
  write(const IrModule &module, const IrBackendEmitOptions &options, std::string &error) {
    std::vector<uint8_t> data;
    if (!serializeIr(module, data, error)) {
      return false;
    }
    if (!writeBinaryFile(options.outputPath, data)) {
      error = options.outputPath;
      return false;
    }
    return true;
  }
};

class WasmIrBackend final : public IrBackend {
public:
  std::string_view emitKind() const override {
    return "wasm";
  }

  const IrBackendDiagnostics &diagnostics() const override {
    static constexpr IrBackendDiagnostics Diagnostics = {
        .loweringDiagnosticCode = DiagnosticCode::LoweringError,
        .validationDiagnosticCode = DiagnosticCode::LoweringError,
        .inliningDiagnosticCode = DiagnosticCode::LoweringError,
        .emitDiagnosticCode = DiagnosticCode::EmitError,
        .loweringErrorPrefix = "Wasm lowering error: ",
        .validationErrorPrefix = "Wasm IR validation error: ",
        .inliningErrorPrefix = "Wasm IR inlining error: ",
        .emitErrorPrefix = "Wasm emit error: ",
        .backendTag = "wasm",
        .loweringBackendName = "wasm",
    };
    return Diagnostics;
  }

  IrValidationTarget validationTarget(const Options &options) const override {
    return options.wasmProfile == "browser" ? IrValidationTarget::WasmBrowser : IrValidationTarget::Wasm;
  }

  bool requiresOutputPath() const override {
    return true;
  }

  bool emitsFromSsa() const override {
    return true;
  }

  bool emitSsaNeedsPsir() const override {
    return false;
  }

  bool emit(const IrModule &module,
            const IrBackendEmitOptions &options,
            IrBackendEmitResult & /*result*/,
            std::string &error) const override {
    WasmEmitter wasmEmitter;
    wasmEmitter.browserProfile = options.wasmBrowserProfile;
    wasmEmitter.structureAllFunctions = std::getenv("PRIMEC_WASM_PATTERNS") == nullptr;
    std::vector<uint8_t> data;
    if (!wasmEmitter.emitModule(module, data, error)) {
      return false;
    }
    if (!writeBinaryFile(options.outputPath, data)) {
      error = options.outputPath;
      return false;
    }
    return true;
  }

  bool emitSsa(const SsaModule &ssa,
               const IrModule &psir,
               const IrBackendEmitOptions &options,
               IrBackendEmitResult & /*result*/,
               std::string &error) const override {
    WasmEmitter wasmEmitter;
    wasmEmitter.browserProfile = options.wasmBrowserProfile;
    wasmEmitter.structureAllFunctions = std::getenv("PRIMEC_WASM_PATTERNS") == nullptr;
    std::vector<uint8_t> data;
    if (!wasmEmitter.emitModuleFromSsa(psir, ssa, data, error)) {
      return false;
    }
    if (!writeBinaryFile(options.outputPath, data)) {
      error = options.outputPath;
      return false;
    }
    return true;
  }
};

class GlslIrBackend final : public IrBackend {
public:
  std::string_view emitKind() const override {
    return "glsl-ir";
  }

  const IrBackendDiagnostics &diagnostics() const override {
    static constexpr IrBackendDiagnostics Diagnostics = {
        .loweringDiagnosticCode = DiagnosticCode::LoweringError,
        .validationDiagnosticCode = DiagnosticCode::LoweringError,
        .inliningDiagnosticCode = DiagnosticCode::LoweringError,
        .emitDiagnosticCode = DiagnosticCode::EmitError,
        .loweringErrorPrefix = "GLSL-IR lowering error: ",
        .validationErrorPrefix = "GLSL-IR validation error: ",
        .inliningErrorPrefix = "GLSL-IR inlining error: ",
        .emitErrorPrefix = "GLSL-IR emit error: ",
        .backendTag = "glsl-ir",
        .loweringBackendName = "GLSL",
    };
    return Diagnostics;
  }

  IrValidationTarget validationTarget(const Options & /*options*/) const override {
    return IrValidationTarget::Glsl;
  }

  bool requiresOutputPath() const override {
    return true;
  }

  bool emit(const IrModule &module,
            const IrBackendEmitOptions &options,
            IrBackendEmitResult & /*result*/,
            std::string &error) const override {
    IrToGlslEmitter emitter;
    std::string glslSource;
    if (!emitter.emitSource(module, glslSource, error)) {
      error = "ir-to-glsl failed: " + error;
      return false;
    }
    if (!writeTextFile(options.outputPath, glslSource)) {
      error = options.outputPath;
      return false;
    }
    return true;
  }
};

class SpirvIrBackend final : public IrBackend {
public:
  std::string_view emitKind() const override {
    return "spirv-ir";
  }

  const IrBackendDiagnostics &diagnostics() const override {
    static constexpr IrBackendDiagnostics Diagnostics = {
        .loweringDiagnosticCode = DiagnosticCode::LoweringError,
        .validationDiagnosticCode = DiagnosticCode::LoweringError,
        .inliningDiagnosticCode = DiagnosticCode::LoweringError,
        .emitDiagnosticCode = DiagnosticCode::EmitError,
        .loweringErrorPrefix = "SPIR-V IR lowering error: ",
        .validationErrorPrefix = "SPIR-V IR validation error: ",
        .inliningErrorPrefix = "SPIR-V IR inlining error: ",
        .emitErrorPrefix = "SPIR-V IR emit error: ",
        .backendTag = "spirv-ir",
        .loweringBackendName = "SPIR-V",
    };
    return Diagnostics;
  }

  IrValidationTarget validationTarget(const Options & /*options*/) const override {
    return IrValidationTarget::Glsl;
  }

  bool requiresOutputPath() const override {
    return true;
  }

  bool emit(const IrModule &module,
            const IrBackendEmitOptions &options,
            IrBackendEmitResult & /*result*/,
            std::string &error) const override {
    IrToGlslEmitter emitter;
    std::string glslSource;
    if (!emitter.emitSource(module, glslSource, error)) {
      error = "ir-to-glsl failed: " + error;
      return false;
    }

    const std::string spirvSource = injectComputeLayout(glslSource);
    const ProcessRunner &processRunner = systemProcessRunner();
    std::string toolName;
    if (!findSpirvCompiler(processRunner, toolName)) {
      error = "glslangValidator or glslc not found";
      return false;
    }

    const std::filesystem::path tempPath = primecUniqueTempFile("spirv_ir", ".comp");
    if (!writeTextFile(tempPath.string(), spirvSource)) {
      error = tempPath.string();
      return false;
    }

    const bool ok = compileSpirv(processRunner, toolName, tempPath, options.outputPath);
    std::error_code ec;
    std::filesystem::remove(tempPath, ec);
    if (!ok) {
      error = "tool invocation failed";
      return false;
    }
    return true;
  }
};

class CppIrBackend final : public IrBackend {
public:
  std::string_view emitKind() const override {
    return "cpp-ir";
  }

  const IrBackendDiagnostics &diagnostics() const override {
    static constexpr IrBackendDiagnostics Diagnostics = {
        .loweringDiagnosticCode = DiagnosticCode::LoweringError,
        .validationDiagnosticCode = DiagnosticCode::LoweringError,
        .inliningDiagnosticCode = DiagnosticCode::LoweringError,
        .emitDiagnosticCode = DiagnosticCode::EmitError,
        .loweringErrorPrefix = "C++ IR lowering error: ",
        .validationErrorPrefix = "C++ IR validation error: ",
        .inliningErrorPrefix = "C++ IR inlining error: ",
        .emitErrorPrefix = "C++ IR emit error: ",
        .backendTag = "cpp-ir",
        .loweringBackendName = "C++",
    };
    return Diagnostics;
  }

  IrValidationTarget validationTarget(const Options & /*options*/) const override {
    return IrValidationTarget::Cpp;
  }

  bool requiresOutputPath() const override {
    return true;
  }

  bool emitsFromSsa() const override {
    return true;
  }

  bool emitSsaNeedsPsir() const override {
    return false;
  }

  bool emit(const IrModule &module,
            const IrBackendEmitOptions &options,
            IrBackendEmitResult &result,
            std::string &error) const override {
    return emitFrom(&module, nullptr, &module, options, result, error);
  }

  bool emitSsa(const SsaModule &module,
               const IrModule &psir,
               const IrBackendEmitOptions &options,
               IrBackendEmitResult &result,
               std::string &error) const override {
    return emitFrom(nullptr, &module, &psir, options, result, error);
  }

private:
  bool emitFrom(const IrModule *psir,
                const SsaModule *ssa,
                const IrModule *checks,
                const IrBackendEmitOptions &options,
                IrBackendEmitResult & /*result*/,
                std::string &error) const {
    std::string cppSource;
    IrToOptCppEmitter emitter;
    if (!emitPrunedCppSource(emitter, psir, ssa, checks, cppSource, error)) {
      if (error.empty()) {
        error = "ir-to-cpp failed without diagnostic";
      }
      error = "ir-to-cpp failed: " + error;
      return false;
    }
    if (!writeTextFile(options.outputPath, cppSource)) {
      error = options.outputPath;
      return false;
    }
    return true;
  }
};

class ExeIrBackend final : public IrBackend {
public:
  std::string_view emitKind() const override {
    return "exe-ir";
  }

  const IrBackendDiagnostics &diagnostics() const override {
    static constexpr IrBackendDiagnostics Diagnostics = {
        .loweringDiagnosticCode = DiagnosticCode::LoweringError,
        .validationDiagnosticCode = DiagnosticCode::LoweringError,
        .inliningDiagnosticCode = DiagnosticCode::LoweringError,
        .emitDiagnosticCode = DiagnosticCode::EmitError,
        .loweringErrorPrefix = "EXE IR lowering error: ",
        .validationErrorPrefix = "EXE IR validation error: ",
        .inliningErrorPrefix = "EXE IR inlining error: ",
        .emitErrorPrefix = "EXE IR emit error: ",
        .backendTag = "exe-ir",
        .loweringBackendName = "exe",
    };
    return Diagnostics;
  }

  IrValidationTarget validationTarget(const Options & /*options*/) const override {
    return IrValidationTarget::Cpp;
  }

  bool requiresOutputPath() const override {
    return true;
  }

  bool emitsFromSsa() const override {
    return true;
  }

  bool emitSsaNeedsPsir() const override {
    return false;
  }

  bool emit(const IrModule &module,
            const IrBackendEmitOptions &options,
            IrBackendEmitResult &result,
            std::string &error) const override {
    return emitFrom(&module, nullptr, &module, options, result, error);
  }

  bool emitSsa(const SsaModule &module,
               const IrModule &psir,
               const IrBackendEmitOptions &options,
               IrBackendEmitResult &result,
               std::string &error) const override {
    return emitFrom(nullptr, &module, &psir, options, result, error);
  }

private:
  bool emitFrom(const IrModule *psir,
                const SsaModule *ssa,
                const IrModule *checks,
                const IrBackendEmitOptions &options,
                IrBackendEmitResult & /*result*/,
                std::string &error) const {
    const std::filesystem::path outputPath(options.outputPath);
    std::filesystem::path cppPath = outputPath;
    cppPath.replace_extension(".cpp");

    std::string cppSource;
    IrToOptCppEmitter emitter;
    if (!emitPrunedCppSource(emitter, psir, ssa, checks, cppSource, error)) {
      if (error.empty()) {
        error = "ir-to-cpp failed without diagnostic";
      }
      error = "ir-to-cpp failed: " + error;
      return false;
    }
    if (!writeTextFile(cppPath.string(), cppSource)) {
      error = cppPath.string();
      return false;
    }

    const ProcessRunner &processRunner = systemProcessRunner();
    if (!compileCppExecutableOptimized(processRunner,
                                       cppPath,
                                       outputPath,
                                       options.optimizationLevel,
                                       hostLinkArgs(options, checks))) {
      error = "Failed to compile output executable";
      return false;
    }
    return true;
  }
};

class OptCppIrBackend final : public IrBackend {
public:
  std::string_view emitKind() const override {
    return "optcpp-ir";
  }

  const IrBackendDiagnostics &diagnostics() const override {
    static constexpr IrBackendDiagnostics Diagnostics = {
        .loweringDiagnosticCode = DiagnosticCode::LoweringError,
        .validationDiagnosticCode = DiagnosticCode::LoweringError,
        .inliningDiagnosticCode = DiagnosticCode::LoweringError,
        .emitDiagnosticCode = DiagnosticCode::EmitError,
        .loweringErrorPrefix = "Optimized C++ IR lowering error: ",
        .validationErrorPrefix = "Optimized C++ IR validation error: ",
        .inliningErrorPrefix = "Optimized C++ IR inlining error: ",
        .emitErrorPrefix = "Optimized C++ IR emit error: ",
        .backendTag = "optcpp-ir",
        .loweringBackendName = "optimized C++",
    };
    return Diagnostics;
  }

  IrValidationTarget validationTarget(const Options & /*options*/) const override {
    return IrValidationTarget::OptCpp;
  }

  bool requiresOutputPath() const override {
    return true;
  }

  bool emitsFromSsa() const override {
    return true;
  }

  bool emitSsaNeedsPsir() const override {
    return false;
  }

  bool emit(const IrModule &module,
            const IrBackendEmitOptions &options,
            IrBackendEmitResult &result,
            std::string &error) const override {
    return emitFrom(&module, nullptr, &module, options, result, error);
  }

  bool emitSsa(const SsaModule &module,
               const IrModule &psir,
               const IrBackendEmitOptions &options,
               IrBackendEmitResult &result,
               std::string &error) const override {
    return emitFrom(nullptr, &module, &psir, options, result, error);
  }

private:
  bool emitFrom(const IrModule *psir,
                const SsaModule *ssa,
                const IrModule *checks,
                const IrBackendEmitOptions &options,
                IrBackendEmitResult & /*result*/,
                std::string &error) const {
    IrToOptCppEmitter emitter;
    std::string cppSource;
    if (!emitPrunedCppSource(emitter, psir, ssa, checks, cppSource, error)) {
      if (error.empty()) {
        error = "ir-to-optcpp failed without diagnostic";
      }
      error = "ir-to-optcpp failed: " + error;
      return false;
    }
    if (!writeTextFile(options.outputPath, cppSource)) {
      error = options.outputPath;
      return false;
    }
    return true;
  }
};

class OptExeIrBackend final : public IrBackend {
public:
  std::string_view emitKind() const override {
    return "optexe-ir";
  }

  const IrBackendDiagnostics &diagnostics() const override {
    static constexpr IrBackendDiagnostics Diagnostics = {
        .loweringDiagnosticCode = DiagnosticCode::LoweringError,
        .validationDiagnosticCode = DiagnosticCode::LoweringError,
        .inliningDiagnosticCode = DiagnosticCode::LoweringError,
        .emitDiagnosticCode = DiagnosticCode::EmitError,
        .loweringErrorPrefix = "Optimized EXE IR lowering error: ",
        .validationErrorPrefix = "Optimized EXE IR validation error: ",
        .inliningErrorPrefix = "Optimized EXE IR inlining error: ",
        .emitErrorPrefix = "Optimized EXE IR emit error: ",
        .backendTag = "optexe-ir",
        .loweringBackendName = "optimized exe",
    };
    return Diagnostics;
  }

  IrValidationTarget validationTarget(const Options & /*options*/) const override {
    return IrValidationTarget::OptCpp;
  }

  bool requiresOutputPath() const override {
    return true;
  }

  bool emitsFromSsa() const override {
    return true;
  }

  bool emitSsaNeedsPsir() const override {
    return false;
  }

  bool emit(const IrModule &module,
            const IrBackendEmitOptions &options,
            IrBackendEmitResult &result,
            std::string &error) const override {
    return emitFrom(&module, nullptr, &module, options, result, error);
  }

  bool emitSsa(const SsaModule &module,
               const IrModule &psir,
               const IrBackendEmitOptions &options,
               IrBackendEmitResult &result,
               std::string &error) const override {
    return emitFrom(nullptr, &module, &psir, options, result, error);
  }

private:
  bool emitFrom(const IrModule *psir,
                const SsaModule *ssa,
                const IrModule *checks,
                const IrBackendEmitOptions &options,
                IrBackendEmitResult & /*result*/,
                std::string &error) const {
    const std::filesystem::path outputPath(options.outputPath);
    const ProcessRunner &processRunner = systemProcessRunner();
    std::vector<std::string> linkArgs = hostLinkArgs(options, checks);

    SsaModule convertedSsa;
    const SsaModule *effectiveSsa = ssa;
    SsaModule prunedSsa;
    if (effectiveSsa != nullptr) {
      prunedSsa = pruneSsaModuleToReachableFunctions(*effectiveSsa);
      effectiveSsa = &prunedSsa;
    } else if (psir != nullptr) {
      const IrModule prunedPsir = pruneIrModuleToReachableFunctions(*psir);
      if (prunedPsir.entryIndex < 0 ||
          static_cast<std::size_t>(prunedPsir.entryIndex) >= prunedPsir.functions.size()) {
        error = "ir-to-optcpp failed: invalid IR entry index";
        return false;
      }
      if (!convertPsirToSsa(prunedPsir, convertedSsa, error)) {
        error = "ir-to-optcpp failed: optexe cannot convert the IR to SSA: " + error;
        return false;
      }
      effectiveSsa = &convertedSsa;
    }

#if defined(__APPLE__)
    if (effectiveSsa != nullptr) {
      const auto isComputeFn = [](const SsaFunction &fn) {
        return fn.computeInfo.isCompute || fn.computeDispatchInfo.isDispatchWrapper ||
               fn.name == "/__ps_gpu_sync" || fn.name == "/__ps_gpu_has_raytracing";
      };
      if (std::any_of(
              effectiveSsa->functions.begin(), effectiveSsa->functions.end(), isComputeFn)) {
        linkArgs.insert(linkArgs.end(), {"-framework", "Metal", "-framework", "Foundation"});
      }
    }
#endif

    const size_t shardCount = effectiveSsa != nullptr ? resolveOptExeShardCount(*effectiveSsa) : 1;
    if (shardCount >= 2) {
      OptCppShardedModule sharded;
      if (!emitOptCppSharded(*effectiveSsa, shardCount, checks, sharded, error)) {
        if (error.empty()) {
          error = "ir-to-optcpp failed without diagnostic";
        }
        error = "ir-to-optcpp failed: " + error;
        return false;
      }
      if (!compileCppShardedExecutableOptimized(
              processRunner, sharded, outputPath, options.hostOptimizationLevel, linkArgs, error)) {
        if (error.empty()) {
          error = "Failed to compile output executable";
        }
        return false;
      }
      return true;
    }

    std::filesystem::path cppPath = outputPath;
    cppPath.replace_extension(".cpp");

    IrToOptCppEmitter emitter;
    std::string cppSource;
    const bool emitted = effectiveSsa != nullptr
                             ? emitter.emitSsaSource(*effectiveSsa, cppSource, error)
                             : emitPrunedCppSource(emitter, psir, ssa, checks, cppSource, error);
    if (emitted && effectiveSsa != nullptr && checks != nullptr &&
        !checks->foreignStructChecks.empty()) {
      cppSource = optCppForeignStructHeaders(*checks) + cppSource + "\n" +
                  optCppForeignStructAsserts(*checks);
    }
    if (!emitted) {
      if (error.empty()) {
        error = "ir-to-optcpp failed without diagnostic";
      }
      error = "ir-to-optcpp failed: " + error;
      return false;
    }
    if (!writeTextFile(cppPath.string(), cppSource)) {
      error = cppPath.string();
      return false;
    }

    if (!compileCppExecutableOptimized(
            processRunner, cppPath, outputPath, options.hostOptimizationLevel, linkArgs)) {
      error = "Failed to compile output executable";
      return false;
    }
    return true;
  }
};

const std::array<const IrBackend *, 10> &registeredBackends() {
  static const VmIrBackend VmBackend;
  static const NativeIrBackend NativeBackend;
  static const SerializeIrBackend IrBackendImpl;
  static const WasmIrBackend WasmBackend;
  static const GlslIrBackend GlslBackend;
  static const SpirvIrBackend SpirvBackend;
  static const CppIrBackend CppBackend;
  static const ExeIrBackend ExeBackend;
  static const OptCppIrBackend OptCppBackend;
  static const OptExeIrBackend OptExeBackend;
  static const std::array<const IrBackend *, 10> Backends = {
      &VmBackend,
      &NativeBackend,
      &IrBackendImpl,
      &WasmBackend,
      &GlslBackend,
      &SpirvBackend,
      &CppBackend,
      &ExeBackend,
      &OptCppBackend,
      &OptExeBackend,
  };
  return Backends;
}

} // namespace

void IrBackend::normalizeLoweringError(std::string &error) const {
  normalizeLoweringBackendName(error, diagnostics());
}

bool IrBackend::emitSsa(const SsaModule &,
                        const IrModule &psir,
                        const IrBackendEmitOptions &options,
                        IrBackendEmitResult &result,
                        std::string &error) const {
  return emit(psir, options, result, error);
}

const IrBackend *findIrBackend(std::string_view emitKind) {
  const auto &backends = registeredBackends();
  for (const IrBackend *backend : backends) {
    if (backend->emitKind() == emitKind) {
      return backend;
    }
  }
  return nullptr;
}

std::vector<std::string_view> listIrBackendKinds() {
  std::vector<std::string_view> kinds;
  const auto &backends = registeredBackends();
  kinds.reserve(backends.size());
  for (const IrBackend *backend : backends) {
    kinds.push_back(backend->emitKind());
  }
  return kinds;
}

} // namespace primec
