#include "IrTargetValidationHelpers.h"

#include "primec/ir/IrNativeTextHost.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrSimd.h"

#include <limits>
#include <sstream>
#include <unordered_set>

namespace primec {
namespace {

bool failSimdMessage(size_t functionIndex,
                     const std::string &functionName,
                     size_t instructionIndex,
                     const std::string &message,
                     std::string &error) {
  error = "function " + std::to_string(functionIndex) + " (" + functionName + ") instruction " +
          std::to_string(instructionIndex) + ": " + message;
  return false;
}

std::string foreignCallProblemFor(const std::vector<IrForeignImport> &foreignImports,
                                  uint64_t imm,
                                  IrValidationTarget target) {
  switch (target) {
  case IrValidationTarget::Vm:
    break;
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
  if (imm >= foreignImports.size()) {
    return "invalid foreign import index";
  }
  if (foreignImports[static_cast<size_t>(imm)].parameters.size() > TargetMaxForeignParameterCount) {
    return "foreign import parameter count exceeds supported limit";
  }
  return "";
}

std::string widthMemoryProblemFor(IrOpcode op, uint64_t imm, IrValidationTarget target) {
  const char *name = op == IrOpcode::LoadWidth ? "LoadWidth" : "StoreWidth";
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
  if (imm == 0 || imm > IrForeignValueKindMax) {
    return std::string(name) + " has an invalid memory kind";
  }
  return "";
}

std::string localBytesProblemFor(IrValidationTarget target) {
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

} // namespace

bool isWasmTarget(IrValidationTarget target) {
  return target == IrValidationTarget::Wasm || target == IrValidationTarget::WasmBrowser;
}

bool isGlslTarget(IrValidationTarget target) {
  return target == IrValidationTarget::Glsl;
}

const char *wasmTargetName(IrValidationTarget target) {
  if (target == IrValidationTarget::WasmBrowser) {
    return "wasm-browser";
  }
  return "wasm";
}

bool isAtomicOpcode(IrOpcode op) {
  return op == IrOpcode::AtomicLoad || op == IrOpcode::AtomicStore || op == IrOpcode::AtomicAdd ||
         op == IrOpcode::AtomicExchange || op == IrOpcode::AtomicCompareExchange;
}

bool isMutexOpcode(IrOpcode op) {
  return op == IrOpcode::MutexLock || op == IrOpcode::MutexUnlock;
}

bool isConditionOpcode(IrOpcode op) {
  return op == IrOpcode::ConditionWait || op == IrOpcode::ConditionNotify;
}

const char *atomicRejectingBackendName(IrValidationTarget target) {
  switch (target) {
  case IrValidationTarget::Native:
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    return nullptr;
#else
    return "native";
#endif
  case IrValidationTarget::Wasm:
    return "wasm";
  case IrValidationTarget::WasmBrowser:
    return "wasm-browser";
  case IrValidationTarget::Glsl:
    return "glsl";
  default:
    return nullptr;
  }
}

bool isByteOpcode(IrOpcode op) {
  return op == IrOpcode::HeapAllocBytes || op == IrOpcode::LoadU8 || op == IrOpcode::StoreU8 ||
         op == IrOpcode::ZextU8;
}

bool byteOpcodeRefusedFor(IrOpcode op, IrValidationTarget target) {
  if (!isByteOpcode(op)) {
    return false;
  }
  return !isWasmTarget(target);
}

bool nativeEmitsByteMemory() {
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  return true;
#else
  return false;
#endif
}

bool isGlslOpcodeAllowed(IrOpcode op) {
  const IrOpcodeInfo *info = irOpcodeInfo(op);
  return info != nullptr && info->glsl;
}

bool isWasmOpcodeAllowedForTarget(IrOpcode op, IrValidationTarget target) {
  const IrOpcodeInfo *info = irOpcodeInfo(op);
  if (info == nullptr) {
    return false;
  }
  return target == IrValidationTarget::WasmBrowser ? info->wasmBrowser : info->wasm;
}

const char *wasmOpcodeFeature(IrOpcode op) {
  switch (op) {
  case IrOpcode::LoadStringByte:
  case IrOpcode::LoadStringByteDynamic:
  case IrOpcode::LoadStringLength:
    return "reading a byte or the length of a string";
  case IrOpcode::CallHost:
    return "a host function call";
  case IrOpcode::TaskSpawn:
  case IrOpcode::TaskWait:
    return "tasks";
  case IrOpcode::AtomicLoad:
  case IrOpcode::AtomicStore:
  case IrOpcode::AtomicAdd:
  case IrOpcode::AtomicExchange:
  case IrOpcode::AtomicCompareExchange:
    return "atomic operations";
  case IrOpcode::MutexLock:
  case IrOpcode::MutexUnlock:
    return "mutex locks";
  case IrOpcode::ConditionWait:
  case IrOpcode::ConditionNotify:
    return "condition variables";
  default:
    break;
  }
  const IrOpcodeInfo *info = irOpcodeInfo(op);
  if (info != nullptr && info->wasm && !info->wasmBrowser) {
    return "console and file output and program arguments, which need `--wasm-profile wasi`";
  }
  return "";
}

std::string wasmUnsupportedOpcodeMessage(IrOpcode op, IrValidationTarget target) {
  std::string message =
      "unsupported opcode for " + std::string(wasmTargetName(target)) + " target";
  const IrOpcodeInfo *info = irOpcodeInfo(op);
  if (info != nullptr) {
    message += std::string(": ") + info->name;
    const std::string feature = wasmOpcodeFeature(op);
    if (!feature.empty()) {
      message += " (" + feature + ")";
    }
  }
  return message;
}

std::string
refusedOpcodeSuffix(IrOpcode op, IrValidationTarget target, const std::string &hostName) {
  const IrOpcodeInfo *info = irOpcodeInfo(op);
  if (info == nullptr) {
    return "";
  }
  std::string suffix = std::string(": ") + info->name;
  if (!hostName.empty()) {
    suffix += " of " + hostName;
  }
  if (isWasmTarget(target)) {
    const std::string feature = wasmOpcodeFeature(op);
    if (!feature.empty()) {
      suffix += " (" + feature + ")";
    }
  }
  return suffix;
}

bool failTargetFunction(size_t functionIndex,
                        const std::string &functionName,
                        const std::string &detail,
                        std::string &error) {
  std::ostringstream out;
  out << "invalid IR function";
  if (!functionName.empty()) {
    out << " " << functionName;
  } else {
    out << " #" << functionIndex;
  }
  out << ": " << detail;
  error = out.str();
  return false;
}

bool failTargetInstruction(size_t functionIndex,
                           const std::string &functionName,
                           size_t instructionIndex,
                           const std::string &detail,
                           std::string &error) {
  std::ostringstream out;
  out << "invalid IR instruction " << instructionIndex << " in ";
  if (!functionName.empty()) {
    out << functionName;
  } else {
    out << "function #" << functionIndex;
  }
  out << ": " << detail;
  error = out.str();
  return false;
}

bool validateTargetPrintFlags(size_t functionIndex,
                              const std::string &functionName,
                              size_t instructionIndex,
                              uint64_t imm,
                              std::string &error) {
  if ((imm & ~PrintFlagMask) != 0) {
    return failTargetInstruction(
        functionIndex, functionName, instructionIndex, "invalid print flags", error);
  }
  return true;
}

bool validateTargetStringIndex(size_t functionIndex,
                               const std::string &functionName,
                               size_t instructionIndex,
                               uint64_t stringIndex,
                               size_t stringCount,
                               IrValidationTarget target,
                               std::string &error) {
  if (stringIndex >= stringCount) {
    return failTargetInstruction(
        functionIndex, functionName, instructionIndex, "invalid string index", error);
  }
  if (target == IrValidationTarget::Native &&
      stringIndex > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())) {
    return failTargetInstruction(functionIndex,
                                 functionName,
                                 instructionIndex,
                                 "native string index exceeds 32-bit limit",
                                 error);
  }
  return true;
}

bool validateTargetFunctionMetadata(size_t functionIndex,
                                    const std::string &functionName,
                                    const IrExecutionMetadata &metadata,
                                    IrValidationTarget target,
                                    std::string &error) {
  if (metadata.schedulingScope != IrSchedulingScope::Default) {
    return failTargetFunction(functionIndex, functionName, "unsupported scheduling scope", error);
  }
  if ((metadata.instrumentationFlags & ~InstrumentationTailExecution) != 0u) {
    return failTargetFunction(
        functionIndex, functionName, "unsupported instrumentation flags", error);
  }
  if ((metadata.effectMask & ~TargetKnownEffectMask) != 0u) {
    return failTargetFunction(functionIndex, functionName, "unsupported effect mask bits", error);
  }
  if ((metadata.capabilityMask & ~TargetKnownEffectMask) != 0u) {
    return failTargetFunction(
        functionIndex, functionName, "unsupported capability mask bits", error);
  }
  if (isWasmTarget(target)) {
    const uint64_t allowedMask = target == IrValidationTarget::WasmBrowser
                                     ? TargetKnownWasmBrowserEffectMask
                                     : TargetKnownWasmWasiEffectMask;
    if ((metadata.effectMask & ~allowedMask) != 0u) {
      return failTargetFunction(functionIndex,
                                functionName,
                                "unsupported effect mask bits for " +
                                    std::string(wasmTargetName(target)) + " target",
                                error);
    }
    if ((metadata.capabilityMask & ~allowedMask) != 0u) {
      return failTargetFunction(functionIndex,
                                functionName,
                                "unsupported capability mask bits for " +
                                    std::string(wasmTargetName(target)) + " target",
                                error);
    }
  }
  if (isGlslTarget(target)) {
    if ((metadata.effectMask & TargetGlslRejectedEffectMask) != 0u) {
      return failTargetFunction(
          functionIndex, functionName, "unsupported effect mask bits for glsl target", error);
    }
    if ((metadata.capabilityMask & TargetGlslRejectedEffectMask) != 0u) {
      return failTargetFunction(
          functionIndex, functionName, "unsupported capability mask bits for glsl target", error);
    }
  }
  return true;
}

bool validateTargetTrapAllowed(size_t functionIndex,
                               const std::string &functionName,
                               size_t instructionIndex,
                               IrValidationTarget target,
                               std::string &error) {
  if (target != IrValidationTarget::Vm && target != IrValidationTarget::Serialized &&
      target != IrValidationTarget::OptCpp && target != IrValidationTarget::Cpp &&
      target != IrValidationTarget::Native && !isWasmTarget(target)) {
    return failTargetInstruction(functionIndex,
                                 functionName,
                                 instructionIndex,
                                 "traps are only supported by the vm, native, C++ and wasm targets "
                                 "and serialized bytecode",
                                 error);
  }
  return true;
}

bool validateTargetConcurrencyOpcode(size_t functionIndex,
                                     const std::string &functionName,
                                     size_t instructionIndex,
                                     IrOpcode op,
                                     IrValidationTarget target,
                                     const char *backendName,
                                     std::string &error) {
  if (target == IrValidationTarget::Wasm || backendName == nullptr) {
    return true;
  }
  if (isConditionOpcode(op)) {
    return failTargetInstruction(functionIndex,
                                 functionName,
                                 instructionIndex,
                                 "channel operations are not supported by the " +
                                     std::string(backendName) + " backend" +
                                     refusedOpcodeSuffix(op, target),
                                 error);
  }
  if (isAtomicOpcode(op) || isMutexOpcode(op)) {
    return failTargetInstruction(functionIndex,
                                 functionName,
                                 instructionIndex,
                                 std::string(isMutexOpcode(op) ? "mutex" : "atomic") +
                                     " operations are not supported by the " +
                                     std::string(backendName) + " backend" +
                                     refusedOpcodeSuffix(op, target),
                                 error);
  }
  return true;
}

bool validateTargetImportTables(const std::vector<IrHostImport> &hostImports,
                                const std::vector<IrForeignImport> &foreignImports,
                                std::string &error) {
  std::unordered_set<std::string> importNames;
  for (const IrHostImport &import : hostImports) {
    if (import.name.empty()) {
      error = "empty IR host import name";
      return false;
    }
    if (!importNames.insert(import.name).second) {
      error = "duplicate IR host import name: " + import.name;
      return false;
    }
  }
  for (const IrForeignImport &import : foreignImports) {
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

std::string validateTargetForeignOpcode(const std::vector<IrForeignImport> &foreignImports,
                                        IrOpcode op,
                                        uint64_t imm,
                                        IrValidationTarget target) {
  switch (op) {
  case IrOpcode::CallForeign:
    return foreignCallProblemFor(foreignImports, imm, target);
  case IrOpcode::LoadWidth:
  case IrOpcode::StoreWidth:
    return widthMemoryProblemFor(op, imm, target);
  case IrOpcode::AddressOfLocalBytes:
    return localBytesProblemFor(target);
  default:
    return "";
  }
}

bool validateTargetSimdOpcode(size_t functionIndex,
                              const std::string &functionName,
                              size_t instructionIndex,
                              IrOpcode op,
                              uint64_t imm,
                              IrValidationTarget target,
                              std::string &error) {
  if (!isSimdOpcode(op)) {
    return true;
  }
  if (target != IrValidationTarget::Any && target != IrValidationTarget::Serialized &&
      target != IrValidationTarget::Vm && target != IrValidationTarget::OptCpp &&
      target != IrValidationTarget::Native && target != IrValidationTarget::Wasm &&
      target != IrValidationTarget::WasmBrowser) {
    return failSimdMessage(functionIndex,
                           functionName,
                           instructionIndex,
                           "SIMD opcodes are not yet supported by this backend target",
                           error);
  }
  switch (op) {
  case IrOpcode::SimdSplat:
  case IrOpcode::SimdSelect: {
    SimdLaneType laneType = SimdLaneType::F32x4;
    if (!unpackSimdLaneTypeImm(imm, laneType)) {
      return failSimdMessage(
          functionIndex, functionName, instructionIndex, "invalid SIMD lane type immediate", error);
    }
    return true;
  }
  case IrOpcode::SimdExtractLane:
  case IrOpcode::SimdReplaceLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(imm, decoded)) {
      return failSimdMessage(functionIndex,
                             functionName,
                             instructionIndex,
                             "invalid SIMD lane index immediate",
                             error);
    }
    return true;
  }
  case IrOpcode::SimdLoad:
  case IrOpcode::SimdStore: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(imm, decoded)) {
      return failSimdMessage(
          functionIndex, functionName, instructionIndex, "invalid SIMD memory immediate", error);
    }
    return true;
  }
  case IrOpcode::SimdUnary: {
    SimdOpImm<SimdUnaryOp> decoded{};
    if (!unpackSimdUnaryImm(imm, decoded)) {
      return failSimdMessage(
          functionIndex, functionName, instructionIndex, "invalid SIMD unary immediate", error);
    }
    return true;
  }
  case IrOpcode::SimdBinary: {
    SimdOpImm<SimdBinaryOp> decoded{};
    if (!unpackSimdBinaryImm(imm, decoded)) {
      return failSimdMessage(
          functionIndex, functionName, instructionIndex, "invalid SIMD binary immediate", error);
    }
    return true;
  }
  case IrOpcode::SimdTernary: {
    SimdOpImm<SimdTernaryOp> decoded{};
    if (!unpackSimdTernaryImm(imm, decoded)) {
      return failSimdMessage(
          functionIndex, functionName, instructionIndex, "invalid SIMD ternary immediate", error);
    }
    return true;
  }
  case IrOpcode::SimdCmp: {
    SimdOpImm<SimdCmpOp> decoded{};
    if (!unpackSimdCmpImm(imm, decoded)) {
      return failSimdMessage(
          functionIndex, functionName, instructionIndex, "invalid SIMD compare immediate", error);
    }
    return true;
  }
  case IrOpcode::SimdShuffle:
    return true;
  default:
    return true;
  }
}

bool validateTargetInstructionCommon(size_t functionIndex,
                                     const std::string &functionName,
                                     size_t instructionIndex,
                                     IrOpcode op,
                                     uint64_t imm,
                                     bool isStringLiteral,
                                     size_t stringCount,
                                     const std::vector<IrHostImport> &hostImports,
                                     const std::vector<IrForeignImport> &foreignImports,
                                     IrValidationTarget target,
                                     std::string &error) {
  const uint8_t opcodeValue = static_cast<uint8_t>(op);
  if (opcodeValue < TargetMinOpcode || opcodeValue > TargetMaxOpcode) {
    return failTargetInstruction(
        functionIndex, functionName, instructionIndex, "unsupported opcode", error);
  }
  if (isStringLiteral) {
    if (op != IrOpcode::PushI32 && op != IrOpcode::PushI64) {
      return failTargetInstruction(functionIndex,
                                   functionName,
                                   instructionIndex,
                                   "string literal mark on a non-push",
                                   error);
    }
    if (imm >= stringCount) {
      return failTargetInstruction(
          functionIndex, functionName, instructionIndex, "invalid string index", error);
    }
  }
  if (op == IrOpcode::Trap &&
      !validateTargetTrapAllowed(functionIndex, functionName, instructionIndex, target, error)) {
    return false;
  }
  if ((op == IrOpcode::FunctionAddress || op == IrOpcode::CallIndirect ||
       op == IrOpcode::CallIndirectVoid) &&
      !irTargetRunsIndirectCalls(target)) {
    const IrOpcodeInfo *info = irOpcodeInfo(op);
    return failTargetInstruction(
        functionIndex,
        functionName,
        instructionIndex,
        std::string("calls through function addresses are not supported by this target: ") +
            (info != nullptr ? info->name : "FunctionAddress") +
            " (the vm, arm64 native, Wasm, the C++ targets and serialized bytecode run them)",
        error);
  }
  if ((op == IrOpcode::TaskSpawn || op == IrOpcode::TaskWait) &&
      target != IrValidationTarget::Vm && target != IrValidationTarget::Serialized &&
      target != IrValidationTarget::OptCpp &&
      !(target == IrValidationTarget::Native && nativeEmitsByteMemory())) {
    return failTargetInstruction(
        functionIndex,
        functionName,
        instructionIndex,
        "task opcodes are only supported by the vm, optimized C++ and arm64 native targets "
        "and serialized bytecode",
        error);
  }
  if (const std::string problem = validateTargetForeignOpcode(foreignImports, op, imm, target);
      !problem.empty()) {
    return failTargetInstruction(functionIndex, functionName, instructionIndex, problem, error);
  }
  if (op == IrOpcode::CallHost) {
    const bool nativeHost = target == IrValidationTarget::Native && nativeEmitsByteMemory();
    const NativeTextHost nativeText =
        nativeHost && imm < hostImports.size()
            ? nativeTextHost(hostImports[static_cast<size_t>(imm)].name)
            : NativeTextHost::NotText;
    const bool nativeFile =
        nativeHost && imm < hostImports.size() &&
        nativeFileHost(hostImports[static_cast<size_t>(imm)].name) != NativeFileHost::None;
    if (nativeText == NativeTextHost::Unsupported && !nativeFile) {
      return failTargetInstruction(
          functionIndex,
          functionName,
          instructionIndex,
          "string heap function is not available on the native backend yet",
          error);
    }
    const NativeTextHost wasmTextKind =
        isWasmTarget(target) && imm < hostImports.size()
            ? nativeTextHost(hostImports[static_cast<size_t>(imm)].name)
            : NativeTextHost::NotText;
    const bool wasmStat =
        wasmTextKind == NativeTextHost::Stat || wasmTextKind == NativeTextHost::Alloc ||
        wasmTextKind == NativeTextHost::TryAlloc || wasmTextKind == NativeTextHost::Free ||
        wasmTextKind == NativeTextHost::Capacity || wasmTextKind == NativeTextHost::Length ||
        wasmTextKind == NativeTextHost::Usable || wasmTextKind == NativeTextHost::SetLimit ||
        wasmTextKind == NativeTextHost::ArenaBegin || wasmTextKind == NativeTextHost::ArenaEnd ||
        wasmTextKind == NativeTextHost::Move || wasmTextKind == NativeTextHost::Fill ||
        wasmTextKind == NativeTextHost::Compare || wasmTextKind == NativeTextHost::Find ||
        (target == IrValidationTarget::Wasm &&
         (wasmTextKind == NativeTextHost::Literal || wasmTextKind == NativeTextHost::Argument)) ||
        (isWasmTarget(target) && imm < hostImports.size() &&
         floatTextHost(hostImports[static_cast<size_t>(imm)].name) != FloatTextHost::None);
    if (!nativeHost && !wasmStat && target != IrValidationTarget::Vm &&
        target != IrValidationTarget::Serialized && target != IrValidationTarget::Cpp &&
        target != IrValidationTarget::OptCpp) {
      const bool wasmText = isWasmTarget(target) && imm < hostImports.size() &&
                            nativeTextHost(hostImports[static_cast<size_t>(imm)].name) !=
                                NativeTextHost::NotText;
      return failTargetInstruction(
          functionIndex,
          functionName,
          instructionIndex,
          "host calls are only supported by the vm target, the C++ targets "
          "and serialized bytecode" +
              refusedOpcodeSuffix(op,
                                  target,
                                  imm < hostImports.size()
                                      ? hostImports[static_cast<size_t>(imm)].name
                                      : std::string()) +
              (wasmText ? "; this string heap function (hashing, whole-file reads "
                          "and writes, directory "
                          "listing) is not available on wasm: run the program on the vm, the "
                          "native backend or "
                          "`optexe`"
                        : "") +
              (wasmText && target == IrValidationTarget::WasmBrowser &&
                       (wasmTextKind == NativeTextHost::Literal ||
                        wasmTextKind == NativeTextHost::Argument)
                   ? ": the browser profile has no data segments or `args_get`, so a literal "
                     "(`__pstext_literal`) or an entry argument (`__pstext_argument`) needs the "
                     "WASI profile"
                   : ""),
          error);
    }
    if (imm >= hostImports.size()) {
      return failTargetInstruction(
          functionIndex, functionName, instructionIndex, "invalid host import index", error);
    }
    const IrHostImport &hostImport = hostImports[static_cast<size_t>(imm)];
    if (hostImport.parameters.size() > TargetMaxCallParameterCount) {
      return failTargetInstruction(functionIndex,
                                   functionName,
                                   instructionIndex,
                                   "host import parameter count exceeds supported limit",
                                   error);
    }
  }
  if (target != IrValidationTarget::Any && target != IrValidationTarget::Vm &&
      target != IrValidationTarget::Serialized && target != IrValidationTarget::OptCpp &&
      target != IrValidationTarget::Cpp &&
      !(target == IrValidationTarget::Native && nativeEmitsByteMemory()) &&
      byteOpcodeRefusedFor(op, target)) {
    return failTargetInstruction(functionIndex,
                                 functionName,
                                 instructionIndex,
                                 "u8 and byte memory opcodes are only supported by the vm, the C++ "
                                 "emitters and the arm64 native backend" +
                                     refusedOpcodeSuffix(op, target),
                                 error);
  }
  if (isWasmTarget(target) && op != IrOpcode::CallHost &&
      !isWasmOpcodeAllowedForTarget(op, target)) {
    return failTargetInstruction(functionIndex,
                                 functionName,
                                 instructionIndex,
                                 wasmUnsupportedOpcodeMessage(op, target),
                                 error);
  }
  if (isGlslTarget(target) && !isGlslOpcodeAllowed(op)) {
    return failTargetInstruction(functionIndex,
                                 functionName,
                                 instructionIndex,
                                 "unsupported opcode for glsl target",
                                 error);
  }
  switch (op) {
  case IrOpcode::PushI64: {
    const int64_t value = static_cast<int64_t>(imm);
    if (target == IrValidationTarget::Glsl &&
        (value < std::numeric_limits<int32_t>::min() ||
         value > std::numeric_limits<int32_t>::max())) {
      return failTargetInstruction(functionIndex,
                                   functionName,
                                   instructionIndex,
                                   "glsl i64 literal out of i32 range",
                                   error);
    }
    break;
  }
  case IrOpcode::CallIndirect:
  case IrOpcode::CallIndirectVoid:
    if (imm > TargetMaxCallParameterCount) {
      return failTargetInstruction(functionIndex,
                                   functionName,
                                   instructionIndex,
                                   "indirect call parameter count exceeds supported limit",
                                   error);
    }
    break;
  case IrOpcode::AtomicLoad:
  case IrOpcode::AtomicStore:
  case IrOpcode::AtomicAdd:
  case IrOpcode::AtomicExchange:
  case IrOpcode::AtomicCompareExchange:
    if (imm != 32u && imm != 64u) {
      return failTargetInstruction(functionIndex,
                                   functionName,
                                   instructionIndex,
                                   "atomic width must be 32 or 64",
                                   error);
    }
    break;
  case IrOpcode::LoadLocal:
  case IrOpcode::StoreLocal:
  case IrOpcode::AddressOfLocal:
  case IrOpcode::AddressOfLocalBytes:
  case IrOpcode::FileReadByte:
    if (imm > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())) {
      return failTargetInstruction(functionIndex,
                                   functionName,
                                   instructionIndex,
                                   "local index exceeds 32-bit limit",
                                   error);
    }
    if (target == IrValidationTarget::Glsl && imm > TargetMaxGlslLocalIndex) {
      return failTargetInstruction(functionIndex,
                                   functionName,
                                   instructionIndex,
                                   "local index exceeds glsl local-slot limit",
                                   error);
    }
    break;
  case IrOpcode::PrintI32:
  case IrOpcode::PrintI64:
  case IrOpcode::PrintU64:
  case IrOpcode::PrintStringDynamic:
  case IrOpcode::PrintArgv:
  case IrOpcode::PrintArgvUnsafe:
    if (!validateTargetPrintFlags(functionIndex, functionName, instructionIndex, imm, error)) {
      return false;
    }
    break;
  case IrOpcode::PrintString:
    if (!validateTargetStringIndex(functionIndex,
                                   functionName,
                                   instructionIndex,
                                   decodePrintStringIndex(imm),
                                   stringCount,
                                   target,
                                   error)) {
      return false;
    }
    break;
  case IrOpcode::FileOpenRead:
  case IrOpcode::FileOpenWrite:
  case IrOpcode::FileOpenAppend:
  case IrOpcode::FileWriteString:
  case IrOpcode::LoadStringByte:
    if (!validateTargetStringIndex(
            functionIndex, functionName, instructionIndex, imm, stringCount, target, error)) {
      return false;
    }
    break;
  default:
    break;
  }
  return true;
}

} // namespace primec
