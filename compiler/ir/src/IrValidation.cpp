#include "primec/ir/IrValidation.h"

#include "primec/ir/IrCfg.h"
#include "IrForeignValidation.h"
#include "IrSimdValidation.h"
#include "primec/ir/IrNativeTextHost.h"
#include "primec/ir/IrOpcodeTable.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec {
namespace {

constexpr uint8_t MinOpcode = IrOpcodeMin;
constexpr uint8_t MaxOpcode = IrOpcodeMax;
constexpr uint64_t MaxGlslLocalIndex = 1023;
constexpr uint32_t MaxCallParameterCount = 4096;
constexpr uint64_t MaxValidationLocalSlots = 1ull << 20;
constexpr uint64_t MaxValidationLocalAnalysisBytes = 512ull * 1024ull * 1024ull;

bool exceedsValidationLocalBitBudget(size_t blockCount, uint64_t frameSlots) {
  if (frameSlots > MaxValidationLocalSlots) {
    return true;
  }
  if (frameSlots == 0 || blockCount == 0) {
    return false;
  }
  const uint64_t wordsPerBlock = (frameSlots + 63u) / 64u;
  const uint64_t bytesPerBlock = wordsPerBlock * sizeof(uint64_t);
  return static_cast<uint64_t>(blockCount) > MaxValidationLocalAnalysisBytes / bytesPerBlock;
}
constexpr uint64_t KnownEffectMask =
    EffectIoOut | EffectIoErr | EffectHeapAlloc | EffectPathSpaceNotify | EffectPathSpaceInsert |
    EffectPathSpaceTake | EffectFileWrite | EffectGpuDispatch | EffectPathSpaceBind |
    EffectPathSpaceSchedule | EffectFileRead | EffectTask | EffectNetIo | EffectAtomic |
    EffectLock | EffectChannel | EffectBuildRun | EffectFfi;
constexpr uint64_t KnownWasmWasiEffectMask = EffectIoOut | EffectIoErr | EffectHeapAlloc |
                                             EffectFileWrite | EffectFileRead | EffectTask |
                                             EffectAtomic | EffectLock | EffectChannel;
constexpr uint64_t KnownWasmBrowserEffectMask = 0ull;
// Effects a shader can never have: GLSL has no sockets.
constexpr uint64_t GlslRejectedEffectMask = EffectNetIo;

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

// The atomic opcodes (docs/spec/vm-design.md, Atomics): the VM, serialized bytecode and the C++ targets (a module
// that uses them is emitted by the optimized emitter) run them.
bool isAtomicOpcode(IrOpcode op) {
  return op == IrOpcode::AtomicLoad || op == IrOpcode::AtomicStore || op == IrOpcode::AtomicAdd ||
         op == IrOpcode::AtomicExchange || op == IrOpcode::AtomicCompareExchange;
}

// The mutex opcodes (docs/spec/vm-design.md, Mutexes) run where the atomic ones do.
bool isMutexOpcode(IrOpcode op) {
  return op == IrOpcode::MutexLock || op == IrOpcode::MutexUnlock;
}

// The condition opcodes (docs/spec/vm-design.md, Conditions), which a `/std/sync` Channel waits with.
bool isConditionOpcode(IrOpcode op) {
  return op == IrOpcode::ConditionWait || op == IrOpcode::ConditionNotify;
}

// The backend a module with atomic, mutex or condition opcodes is rejected for, or nullptr for a target that runs them.
const char *atomicRejectingBackendName(IrValidationTarget target) {
  switch (target) {
  case IrValidationTarget::Native:
    // arm64 native runs atomics, locks and conditions; the x86_64 emitter does not.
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

// The byte-memory opcodes and the u8 wrap step: the VM, the C++ emitters (a module that uses them is emitted by the
// optimized emitter) and the arm64 native emitter run them; the other backends reject them.
bool isByteOpcode(IrOpcode op) {
  return op == IrOpcode::HeapAllocBytes || op == IrOpcode::LoadU8 || op == IrOpcode::StoreU8 ||
         op == IrOpcode::ZextU8;
}

// Whether `op` is refused by the target as a byte-memory opcode. The Wasm targets lower all four (byte regions, the u8
// access of byte regions and slots, the u8 wrap).
bool byteOpcodeRefusedFor(IrOpcode op, IrValidationTarget target) {
  if (!isByteOpcode(op)) {
    return false;
  }
  return !isWasmTarget(target);
}

// Whether the native emitter of this build emits byte memory: only its arm64 emitter does.
constexpr bool nativeEmitsByteMemory() {
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  return true;
#else
  return false;
#endif
}

// Both predicates read the per-target flags of the opcode table.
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

// The language feature that needs an opcode Wasm does not lower, for the message of the validation error; empty when the
// opcode is not tied to one feature.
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

// "unsupported opcode for wasm target: HeapAlloc (heap memory, needed by ...)".
std::string wasmUnsupportedOpcodeMessage(IrOpcode op, IrValidationTarget target) {
  std::string message = "unsupported opcode for " + std::string(wasmTargetName(target)) + " target";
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

// ": AtomicAdd (atomic operations)" after a refusal that names a group of opcodes; the feature is the one the Wasm
// message gives, so only a Wasm target has it.
// `hostName` is the host function a CallHost refusal calls; it follows the opcode name
// ("CallHost of ps_os_random_bytes").
std::string
refusedOpcodeSuffix(IrOpcode op, IrValidationTarget target, const std::string &hostName = "") {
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

bool failFunction(size_t functionIndex,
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

bool failInstruction(size_t functionIndex,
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

bool validatePrintFlags(size_t functionIndex,
                        const std::string &functionName,
                        size_t instructionIndex,
                        uint64_t imm,
                        std::string &error) {
  if ((imm & ~PrintFlagMask) != 0) {
    return failInstruction(functionIndex, functionName, instructionIndex, "invalid print flags", error);
  }
  return true;
}

bool validateStringIndex(size_t functionIndex,
                         const std::string &functionName,
                         size_t instructionIndex,
                         uint64_t stringIndex,
                         size_t stringCount,
                         IrValidationTarget target,
                         std::string &error) {
  if (stringIndex >= stringCount) {
    return failInstruction(functionIndex, functionName, instructionIndex, "invalid string index", error);
  }
  if (target == IrValidationTarget::Native &&
      stringIndex > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())) {
    return failInstruction(functionIndex, functionName, instructionIndex, "native string index exceeds 32-bit limit", error);
  }
  return true;
}

bool validateFunction(const IrModule &module,
                      size_t functionIndex,
                      const IrFunction &function,
                      IrValidationTarget target,
                      std::string &error) {
  if (function.name.empty()) {
    return failFunction(functionIndex, function.name, "empty function name", error);
  }
  if (function.instructions.empty()) {
    return failFunction(functionIndex, function.name, "no instructions", error);
  }
  if (function.metadata.schedulingScope != IrSchedulingScope::Default) {
    return failFunction(functionIndex, function.name, "unsupported scheduling scope", error);
  }
  if ((function.metadata.instrumentationFlags & ~InstrumentationTailExecution) != 0u) {
    return failFunction(functionIndex, function.name, "unsupported instrumentation flags", error);
  }
  if ((function.metadata.effectMask & ~KnownEffectMask) != 0u) {
    return failFunction(functionIndex, function.name, "unsupported effect mask bits", error);
  }
  if ((function.metadata.capabilityMask & ~KnownEffectMask) != 0u) {
    return failFunction(functionIndex, function.name, "unsupported capability mask bits", error);
  }
  if (isWasmTarget(target)) {
    const uint64_t allowedMask =
        target == IrValidationTarget::WasmBrowser ? KnownWasmBrowserEffectMask : KnownWasmWasiEffectMask;
    if ((function.metadata.effectMask & ~allowedMask) != 0u) {
      return failFunction(functionIndex,
                          function.name,
                          "unsupported effect mask bits for " + std::string(wasmTargetName(target)) + " target",
                          error);
    }
    if ((function.metadata.capabilityMask & ~allowedMask) != 0u) {
      return failFunction(functionIndex,
                          function.name,
                          "unsupported capability mask bits for " + std::string(wasmTargetName(target)) + " target",
                          error);
    }
  }
  if (isGlslTarget(target)) {
    if ((function.metadata.effectMask & GlslRejectedEffectMask) != 0u) {
      return failFunction(functionIndex, function.name, "unsupported effect mask bits for glsl target", error);
    }
    if ((function.metadata.capabilityMask & GlslRejectedEffectMask) != 0u) {
      return failFunction(functionIndex, function.name, "unsupported capability mask bits for glsl target", error);
    }
  }

  for (size_t instructionIndex = 0; instructionIndex < function.instructions.size(); ++instructionIndex) {
    const IrInstruction &inst = function.instructions[instructionIndex];
    const uint8_t opcodeValue = static_cast<uint8_t>(inst.op);
    if (opcodeValue < MinOpcode || opcodeValue > MaxOpcode) {
      return failInstruction(functionIndex, function.name, instructionIndex, "unsupported opcode", error);
    }
    if (inst.isStringLiteral) {
      if (inst.op != IrOpcode::PushI32 && inst.op != IrOpcode::PushI64) {
        return failInstruction(functionIndex,
                               function.name,
                               instructionIndex,
                               "string literal mark on a non-push",
                               error);
      }
      if (inst.imm >= module.stringTable.size()) {
        return failInstruction(
            functionIndex, function.name, instructionIndex, "invalid string index", error);
      }
    }
    if (inst.op == IrOpcode::Trap && target != IrValidationTarget::Vm &&
        target != IrValidationTarget::Serialized && target != IrValidationTarget::OptCpp &&
        target != IrValidationTarget::Cpp && target != IrValidationTarget::Native &&
        !isWasmTarget(target)) {
      return failInstruction(functionIndex,
                             function.name,
                             instructionIndex,
                             "traps are only supported by the vm, native, C++ and wasm targets "
                             "and serialized bytecode",
                             error);
    }
    if ((inst.op == IrOpcode::FunctionAddress || inst.op == IrOpcode::CallIndirect ||
         inst.op == IrOpcode::CallIndirectVoid) &&
        !irTargetRunsIndirectCalls(target)) {
      const IrOpcodeInfo *info = irOpcodeInfo(inst.op);
      return failInstruction(
          functionIndex,
          function.name,
          instructionIndex,
          std::string("calls through function addresses are not supported by this target: ") +
              (info != nullptr ? info->name : "FunctionAddress") +
              " (the vm, arm64 native, Wasm, the C++ targets and serialized bytecode run them)",
          error);
    }
    if ((inst.op == IrOpcode::TaskSpawn || inst.op == IrOpcode::TaskWait) &&
        target != IrValidationTarget::Vm && target != IrValidationTarget::Serialized &&
        target != IrValidationTarget::OptCpp &&
        !(target == IrValidationTarget::Native && nativeEmitsByteMemory())) {
      return failInstruction(
          functionIndex,
          function.name,
          instructionIndex,
          "task opcodes are only supported by the vm, optimized C++ and arm64 native targets "
          "and serialized bytecode",
          error);
    }
    if (const std::string problem = foreignOpcodeProblem(module, inst, target); !problem.empty()) {
      return failInstruction(functionIndex, function.name, instructionIndex, problem, error);
    }
    if (inst.op == IrOpcode::CallHost) {
      // The arm64 native backend answers the string heap functions itself and imports any other host function
      // as a C function by name.
      const bool nativeHost = target == IrValidationTarget::Native && nativeEmitsByteMemory();
      const NativeTextHost nativeText = nativeHost && inst.imm < module.hostImports.size()
                                            ? nativeTextHost(module.hostImports[static_cast<size_t>(inst.imm)].name)
                                            : NativeTextHost::NotText;
      const bool nativeFile =
          nativeHost && inst.imm < module.hostImports.size() &&
          nativeFileHost(module.hostImports[static_cast<size_t>(inst.imm)].name) !=
              NativeFileHost::None;
      if (nativeText == NativeTextHost::Unsupported && !nativeFile) {
        return failInstruction(functionIndex,
                               function.name,
                               instructionIndex,
                               "string heap function is not available on the native backend yet",
                               error);
      }
      // A Wasm module answers the string heap functions itself (`__pstext_stat`, `__pstext_alloc`, `_try_alloc`, `_free`,
      // `_capacity`, `_length`, `_usable`, `_set_limit`, `_arena_begin`, `_arena_end`, `_move`, `_fill`, `_compare` and
      // `_find`, and on the WASI profile `_literal` and `_argument`); every other host function is refused.
      const NativeTextHost wasmTextKind =
          isWasmTarget(target) && inst.imm < module.hostImports.size()
              ? nativeTextHost(module.hostImports[static_cast<size_t>(inst.imm)].name)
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
          (isWasmTarget(target) && inst.imm < module.hostImports.size() &&
           floatTextHost(module.hostImports[static_cast<size_t>(inst.imm)].name) !=
               FloatTextHost::None);
      if (!nativeHost && !wasmStat && target != IrValidationTarget::Vm &&
          target != IrValidationTarget::Serialized && target != IrValidationTarget::Cpp &&
          target != IrValidationTarget::OptCpp) {
        const bool wasmText =
            isWasmTarget(target) && inst.imm < module.hostImports.size() &&
            nativeTextHost(module.hostImports[static_cast<size_t>(inst.imm)].name) !=
                NativeTextHost::NotText;
        return failInstruction(
            functionIndex,
            function.name,
            instructionIndex,
            "host calls are only supported by the vm target, the C++ targets "
            "and serialized bytecode" +
                refusedOpcodeSuffix(inst.op,
                                    target,
                                    inst.imm < module.hostImports.size()
                                        ? module.hostImports[static_cast<size_t>(inst.imm)].name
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
      if (inst.imm >= module.hostImports.size()) {
        return failInstruction(functionIndex, function.name, instructionIndex, "invalid host import index", error);
      }
      const IrHostImport &hostImport = module.hostImports[static_cast<size_t>(inst.imm)];
      if (hostImport.parameters.size() > MaxCallParameterCount) {
        return failInstruction(
            functionIndex, function.name, instructionIndex, "host import parameter count exceeds supported limit", error);
      }
    }
    if (target != IrValidationTarget::Any && target != IrValidationTarget::Vm &&
        target != IrValidationTarget::Serialized && target != IrValidationTarget::OptCpp &&
        target != IrValidationTarget::Cpp &&
        !(target == IrValidationTarget::Native && nativeEmitsByteMemory()) &&
        byteOpcodeRefusedFor(inst.op, target)) {
      return failInstruction(functionIndex,
                             function.name,
                             instructionIndex,
                             "u8 and byte memory opcodes are only supported by the vm, the C++ "
                             "emitters and the arm64 native backend" +
                                 refusedOpcodeSuffix(inst.op, target),
                             error);
    }
    if (isWasmTarget(target) && inst.op != IrOpcode::CallHost &&
        !isWasmOpcodeAllowedForTarget(inst.op, target)) {
      return failInstruction(functionIndex,
                             function.name,
                             instructionIndex,
                             wasmUnsupportedOpcodeMessage(inst.op, target),
                             error);
    }
    if (isGlslTarget(target) && !isGlslOpcodeAllowed(inst.op)) {
      return failInstruction(functionIndex, function.name, instructionIndex, "unsupported opcode for glsl target", error);
    }
    switch (inst.op) {
      case IrOpcode::PushI64: {
        const int64_t value = static_cast<int64_t>(inst.imm);
        if (target == IrValidationTarget::Glsl &&
            (value < std::numeric_limits<int32_t>::min() || value > std::numeric_limits<int32_t>::max())) {
          return failInstruction(functionIndex, function.name, instructionIndex, "glsl i64 literal out of i32 range", error);
        }
        break;
      }
      case IrOpcode::JumpIfZero:
      case IrOpcode::Jump:
        if (inst.imm > function.instructions.size()) {
          return failInstruction(functionIndex, function.name, instructionIndex, "invalid jump target", error);
        }
        break;
      case IrOpcode::Call:
      case IrOpcode::CallVoid:
        if (inst.imm >= module.functions.size()) {
          return failInstruction(functionIndex, function.name, instructionIndex, "invalid call target", error);
        }
        if (module.functions[static_cast<size_t>(inst.imm)].parameterCount > MaxCallParameterCount) {
          return failInstruction(
              functionIndex, function.name, instructionIndex, "call target parameter count exceeds supported limit", error);
        }
        break;
      case IrOpcode::FunctionAddress:
        if (inst.imm >= module.functions.size()) {
          return failInstruction(
              functionIndex, function.name, instructionIndex, "invalid function address target", error);
        }
        break;
      case IrOpcode::CallIndirect:
      case IrOpcode::CallIndirectVoid:
        if (inst.imm > MaxCallParameterCount) {
          return failInstruction(functionIndex,
                                 function.name,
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
        if (inst.imm != 32u && inst.imm != 64u) {
          return failInstruction(functionIndex,
                                 function.name,
                                 instructionIndex,
                                 "atomic width must be 32 or 64",
                                 error);
        }
        break;
      case IrOpcode::TaskSpawn:
        if (inst.imm >= module.functions.size()) {
          return failInstruction(
              functionIndex, function.name, instructionIndex, "invalid task function", error);
        }
        if (module.functions[static_cast<size_t>(inst.imm)].parameterCount >
            MaxCallParameterCount) {
          return failInstruction(functionIndex,
                                 function.name,
                                 instructionIndex,
                                 "task function parameter count exceeds supported limit",
                                 error);
        }
        break;
      case IrOpcode::LoadLocal:
      case IrOpcode::StoreLocal:
      case IrOpcode::AddressOfLocal:
      case IrOpcode::AddressOfLocalBytes:
      case IrOpcode::FileReadByte:
        if (inst.imm > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())) {
          return failInstruction(functionIndex, function.name, instructionIndex, "local index exceeds 32-bit limit", error);
        }
        if (target == IrValidationTarget::Glsl && inst.imm > MaxGlslLocalIndex) {
          return failInstruction(functionIndex, function.name, instructionIndex, "local index exceeds glsl local-slot limit", error);
        }
        break;
      case IrOpcode::PrintI32:
      case IrOpcode::PrintI64:
      case IrOpcode::PrintU64:
      case IrOpcode::PrintStringDynamic:
      case IrOpcode::PrintArgv:
      case IrOpcode::PrintArgvUnsafe:
        if (!validatePrintFlags(functionIndex, function.name, instructionIndex, inst.imm, error)) {
          return false;
        }
        break;
      case IrOpcode::PrintString:
        if (!validateStringIndex(functionIndex,
                                 function.name,
                                 instructionIndex,
                                 decodePrintStringIndex(inst.imm),
                                 module.stringTable.size(),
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
        if (!validateStringIndex(functionIndex,
                                 function.name,
                                 instructionIndex,
                                 inst.imm,
                                 module.stringTable.size(),
                                 target,
                                 error)) {
          return false;
        }
        break;
      case IrOpcode::LoadStringLength:
        break;
      default:
        break;
    }
  }
  return true;
}

// Every reachable instruction must find the operands it consumes, and paths that
// meet at a block must arrive with the same operand-stack depth. The shared CFG
// (IrCfg.h) propagates the depth from the entry, which starts at the function's
// parameter count; unreachable code is not analyzed.
// One bit per tracked local slot, 64 to a word: the frame-address and task-handle analyses merge whole local sets at
// every CFG edge, and a function inlined from a long body has thousands of locals and blocks. A bit past the end reads
// as clear, so a set grows only as far as the highest tracked slot it holds.
class LocalBits {
public:
  bool test(size_t index) const {
    const size_t word = index >> 6;
    return word < words_.size() && ((words_[word] >> (index & 63)) & 1u) != 0;
  }
  void set(size_t index, bool value) {
    const size_t word = index >> 6;
    if (word >= words_.size()) {
      if (!value) {
        return;
      }
      words_.resize(word + 1, 0);
    }
    const uint64_t mask = uint64_t{1} << (index & 63);
    if (value) {
      words_[word] |= mask;
    } else {
      words_[word] &= ~mask;
    }
  }
  // this |= other; true when a bit turned on.
  bool orWith(const LocalBits &other) {
    if (other.words_.size() > words_.size()) {
      words_.resize(other.words_.size(), 0);
    }
    uint64_t added = 0;
    for (size_t w = 0; w < other.words_.size(); ++w) {
      const uint64_t next = words_[w] | other.words_[w];
      added |= next ^ words_[w];
      words_[w] = next;
    }
    return added != 0;
  }
  // this &= other; true when a bit turned off.
  bool andWith(const LocalBits &other) {
    uint64_t removed = 0;
    for (size_t w = 0; w < words_.size(); ++w) {
      const uint64_t next = words_[w] & (w < other.words_.size() ? other.words_[w] : 0);
      removed |= next ^ words_[w];
      words_[w] = next;
    }
    return removed != 0;
  }

private:
  std::vector<uint64_t> words_;
};

// The local slots an analysis tracks, numbered in the order a tracked value (a frame address, a task handle) is first
// stored into one. A slot that never receives one always reads as untracked, so the bit sets of every block are as
// wide as the slots that matter, not as the frame (TODO-6931: a function of many inlined calls has thousands of slots
// and blocks, and a frame-wide set per block exceeded the analysis budget).
class TrackedSlots {
public:
  static constexpr size_t None = std::numeric_limits<size_t>::max();
  size_t find(uint64_t slot) const {
    const auto it = indices_.find(slot);
    return it == indices_.end() ? None : it->second;
  }
  size_t add(uint64_t slot) {
    return indices_.emplace(slot, indices_.size()).first->second;
  }
  size_t count() const {
    return indices_.size();
  }

private:
  std::unordered_map<uint64_t, size_t> indices_;
};

// Stores the top operand into a local slot of a tracking analysis: a tracked value makes the slot tracked. False when
// the tracked slots outgrow the analysis budget.
bool storeTrackedLocal(
    uint64_t slot, bool tracked, size_t blockCount, TrackedSlots &slots, LocalBits &locals) {
  size_t index = slots.find(slot);
  if (index == TrackedSlots::None) {
    if (!tracked) {
      return true;
    }
    index = slots.add(slot);
    if (exceedsValidationLocalBitBudget(blockCount, slots.count())) {
      return false;
    }
  }
  locals.set(index, tracked);
  return true;
}

bool loadTrackedLocal(uint64_t slot, const TrackedSlots &slots, const LocalBits &locals) {
  const size_t index = slots.find(slot);
  return index != TrackedSlots::None && locals.test(index);
}

// The blocks a forward dataflow analysis still has to visit, lowest index first. Blocks are numbered in code order, so
// a forward edge goes to a higher index: visiting the lowest pending block first lets every predecessor merge into a
// block before the block runs, and a block is revisited only when a loop edge changes its entry. A LIFO stack revisits
// blocks once per change that travels along each path, which is quadratic in a long function with many joins.
class BlockWorklist {
public:
  explicit BlockWorklist(size_t blockCount) : queued_(blockCount, false) {
  }
  bool empty() const {
    return pending_.empty();
  }
  void push(size_t block) {
    if (!queued_[block]) {
      queued_[block] = true;
      pending_.push(block);
    }
  }
  size_t pop() {
    const size_t block = pending_.top();
    pending_.pop();
    queued_[block] = false;
    return block;
  }

private:
  std::priority_queue<size_t, std::vector<size_t>, std::greater<size_t>> pending_;
  std::vector<bool> queued_;
};

bool validateStackBalance(const IrModule &module,
                          size_t functionIndex,
                          const IrFunction &function,
                          std::string &error) {
  IrCfg cfg;
  IrCfgError cfgError;
  if (buildIrCfg(function, module, cfg, cfgError)) {
    return true;
  }
  const char *message = "operand stack is inconsistent";
  switch (cfgError.kind) {
  case IrCfgErrorKind::StackUnderflow:
    message = "operand stack underflow";
    break;
  case IrCfgErrorKind::InvalidDup:
    message = "dup with an empty operand stack";
    break;
  case IrCfgErrorKind::InconsistentDepth:
    message = "paths reach this block with different operand stack depths";
    break;
  case IrCfgErrorKind::InvalidJumpTarget:
    message = "invalid jump target";
    break;
  case IrCfgErrorKind::UnsupportedOpcode:
    message = "unsupported opcode";
    break;
  case IrCfgErrorKind::None:
    break;
  }
  return failInstruction(functionIndex, function.name, cfgError.instructionIndex, message, error);
}

// A called function's frame is gone once it returns, so an address of it must not be its result: a struct result goes
// back through the caller's block, whose address came in as a parameter (docs/spec/vm-design.md, Real calls). A
// forward analysis over the CFG marks every operand and local that may hold an address of this frame: an
// AddressOfLocal, copied through locals and Dup, and moved by any amount with AddI*/SubI*. A Return of such a value
// fails. Addresses stored in memory and read back are not followed; the lowering never stores a frame address into a
// struct result. Only functions that take an address are analyzed.
bool validateNoOwnFrameAddressReturn(const IrModule &module,
                                     size_t functionIndex,
                                     const IrFunction &function,
                                     std::string &error) {
  uint64_t frameSlots = 0;
  bool takesAddress = false;
  bool returnsValue = false;
  for (const IrInstruction &inst : function.instructions) {
    if (inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes) {
      takesAddress = true;
    }
    returnsValue = returnsValue || inst.op == IrOpcode::ReturnI32 || inst.op == IrOpcode::ReturnI64;
    if (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
        inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes) {
      const uint64_t slotsNeeded = inst.imm == std::numeric_limits<uint64_t>::max()
                                       ? std::numeric_limits<uint64_t>::max()
                                       : inst.imm + 1;
      frameSlots = std::max(frameSlots, slotsNeeded);
    }
  }
  if (!takesAddress || !returnsValue) {
    return true;
  }
  IrCfg cfg;
  IrCfgError cfgError;
  if (!buildIrCfg(function, module, cfg, cfgError)) {
    return true; // validateStackBalance reports it
  }
  struct State {
    LocalBits locals;
    std::vector<bool> stack;
  };
  if (cfg.blocks.empty()) {
    return true;
  }
  if (frameSlots > MaxValidationLocalSlots) {
    return failFunction(
        functionIndex, function.name, "local-slot analysis exceeds supported limit", error);
  }
  TrackedSlots slots;
  std::vector<State> entry(cfg.blocks.size());
  std::vector<bool> seen(cfg.blocks.size(), false);
  entry[0].stack.assign(function.parameterCount, false);
  seen[0] = true;
  BlockWorklist worklist(cfg.blocks.size());
  worklist.push(0);
  while (!worklist.empty()) {
    const size_t b = worklist.pop();
    State state = entry[b];
    const IrCfgBlock &block = cfg.blocks[b];
    for (size_t i = block.start; i < block.end; ++i) {
      const IrInstruction &inst = function.instructions[i];
      auto &stack = state.stack;
      switch (inst.op) {
      case IrOpcode::AddressOfLocal:
      case IrOpcode::AddressOfLocalBytes:
        stack.push_back(true);
        continue;
      case IrOpcode::LoadLocal:
        stack.push_back(loadTrackedLocal(inst.imm, slots, state.locals));
        continue;
      case IrOpcode::StoreLocal:
        if (!storeTrackedLocal(inst.imm, stack.back(), cfg.blocks.size(), slots, state.locals)) {
          return failFunction(
              functionIndex, function.name, "local-slot analysis exceeds supported limit", error);
        }
        stack.pop_back();
        continue;
      case IrOpcode::Dup:
        stack.push_back(stack.back());
        continue;
      case IrOpcode::AddI32:
      case IrOpcode::AddI64:
      case IrOpcode::SubI32:
      case IrOpcode::SubI64: {
        const bool address = stack[stack.size() - 1] || stack[stack.size() - 2];
        stack.pop_back();
        stack.back() = address;
        continue;
      }
      case IrOpcode::ReturnI32:
      case IrOpcode::ReturnI64:
        if (stack.back()) {
          return failInstruction(functionIndex,
                                 function.name,
                                 i,
                                 "a called function returns an address of its own frame",
                                 error);
        }
        break;
      default:
        break;
      }
      IrStackEffect effect;
      if (!computeIrStackEffect(inst, module, effect)) {
        return true;
      }
      stack.resize(stack.size() - effect.pops);
      stack.insert(stack.end(), effect.pushes, false);
    }
    for (const size_t successor : block.successors) {
      if (!seen[successor]) {
        entry[successor] = state;
        seen[successor] = true;
        worklist.push(successor);
        continue;
      }
      State &into = entry[successor];
      bool changed = false;
      changed = into.locals.orWith(state.locals);
      for (size_t k = 0; k < into.stack.size() && k < state.stack.size(); ++k) {
        if (state.stack[k] && !into.stack[k]) {
          into.stack[k] = true;
          changed = true;
        }
      }
      if (changed) {
        worklist.push(successor);
      }
    }
  }
  return true;
}

// A TaskWait consumes the handle a TaskSpawn pushed (docs/spec/vm-design.md, Tasks). A forward must-analysis over
// the CFG tracks which operands and locals hold a handle on every path: a TaskSpawn result, copied through locals and
// Dup. Any other value reaching a TaskWait fails. Only functions with a TaskWait are analyzed.
bool validateTaskWaitOperands(const IrModule &module,
                              size_t functionIndex,
                              const IrFunction &function,
                              std::string &error) {
  uint64_t frameSlots = 0;
  bool waits = false;
  for (const IrInstruction &inst : function.instructions) {
    waits = waits || inst.op == IrOpcode::TaskWait;
    if (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
        inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes) {
      const uint64_t slotsNeeded = inst.imm == std::numeric_limits<uint64_t>::max()
                                       ? std::numeric_limits<uint64_t>::max()
                                       : inst.imm + 1;
      frameSlots = std::max(frameSlots, slotsNeeded);
    }
  }
  if (!waits) {
    return true;
  }
  IrCfg cfg;
  IrCfgError cfgError;
  if (!buildIrCfg(function, module, cfg, cfgError) || cfg.blocks.empty()) {
    return true; // validateStackBalance reports it
  }
  if (frameSlots > MaxValidationLocalSlots) {
    return failFunction(
        functionIndex, function.name, "local-slot analysis exceeds supported limit", error);
  }
  TrackedSlots slots;
  struct State {
    LocalBits locals;
    std::vector<bool> stack;
  };
  std::vector<State> entry(cfg.blocks.size());
  std::vector<bool> seen(cfg.blocks.size(), false);
  entry[0].stack.assign(function.parameterCount, false);
  seen[0] = true;
  BlockWorklist worklist(cfg.blocks.size());
  worklist.push(0);
  while (!worklist.empty()) {
    const size_t b = worklist.pop();
    State state = entry[b];
    const IrCfgBlock &block = cfg.blocks[b];
    for (size_t i = block.start; i < block.end; ++i) {
      const IrInstruction &inst = function.instructions[i];
      auto &stack = state.stack;
      switch (inst.op) {
      case IrOpcode::LoadLocal:
        stack.push_back(loadTrackedLocal(inst.imm, slots, state.locals));
        continue;
      case IrOpcode::StoreLocal:
        if (!storeTrackedLocal(inst.imm, stack.back(), cfg.blocks.size(), slots, state.locals)) {
          return failFunction(
              functionIndex, function.name, "local-slot analysis exceeds supported limit", error);
        }
        stack.pop_back();
        continue;
      case IrOpcode::Dup:
        stack.push_back(stack.back());
        continue;
      case IrOpcode::TaskWait:
        if (!stack.back()) {
          return failInstruction(
              functionIndex, function.name, i, "task wait operand is not a task handle", error);
        }
        stack.back() = false;
        continue;
      default:
        break;
      }
      IrStackEffect effect;
      if (!computeIrStackEffect(inst, module, effect)) {
        return true;
      }
      stack.resize(stack.size() - effect.pops);
      stack.insert(stack.end(), effect.pushes, inst.op == IrOpcode::TaskSpawn);
    }
    for (const size_t successor : block.successors) {
      if (!seen[successor]) {
        entry[successor] = state;
        seen[successor] = true;
        worklist.push(successor);
        continue;
      }
      // A value is a handle at a join only when it is one on every path into it.
      State &into = entry[successor];
      bool changed = false;
      changed = into.locals.andWith(state.locals);
      for (size_t k = 0; k < into.stack.size() && k < state.stack.size(); ++k) {
        if (into.stack[k] && !state.stack[k]) {
          into.stack[k] = false;
          changed = true;
        }
      }
      if (changed) {
        worklist.push(successor);
      }
    }
  }
  return true;
}

// GLSL/shader targets fundamentally forbid recursive function calls (direct
// or mutual) - unlike the VM/native/C++/wasm backends, there is no call-stack
// mechanism to bound recursion depth. Detects a cycle in the Call/CallVoid
// graph iteratively (no native recursion, consistent with this codebase's
// stack-overflow-safety convention for compiler-internal graph walks).
bool findGlslRecursionCycle(const IrModule &module, std::string &error) {
  std::vector<std::vector<size_t>> calleesOf(module.functions.size());
  for (size_t caller = 0; caller < module.functions.size(); ++caller) {
    for (const IrInstruction &inst : module.functions[caller].instructions) {
      if ((inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid) &&
          inst.imm < module.functions.size()) {
        calleesOf[caller].push_back(static_cast<size_t>(inst.imm));
      }
    }
  }

  enum class VisitState : uint8_t { Unvisited, OnStack, Done };
  std::vector<VisitState> state(module.functions.size(), VisitState::Unvisited);
  for (size_t start = 0; start < module.functions.size(); ++start) {
    if (state[start] != VisitState::Unvisited) {
      continue;
    }
    std::vector<std::pair<size_t, size_t>> frames;
    frames.push_back({start, 0});
    state[start] = VisitState::OnStack;
    while (!frames.empty()) {
      const size_t node = frames.back().first;
      size_t &nextEdge = frames.back().second;
      if (nextEdge < calleesOf[node].size()) {
        const size_t callee = calleesOf[node][nextEdge];
        ++nextEdge;
        if (state[callee] == VisitState::OnStack) {
          failFunction(node,
                       module.functions[node].name,
                       "glsl target does not support recursive function calls (calls " +
                           module.functions[callee].name + ")",
                       error);
          return true;
        }
        if (state[callee] == VisitState::Unvisited) {
          state[callee] = VisitState::OnStack;
          frames.push_back({callee, 0});
        }
      } else {
        state[node] = VisitState::Done;
        frames.pop_back();
      }
    }
  }
  return false;
}

} // namespace

bool irTargetRunsIndirectCalls(IrValidationTarget target) {
  switch (target) {
  case IrValidationTarget::Any:
  case IrValidationTarget::Serialized:
  case IrValidationTarget::Vm:
  case IrValidationTarget::OptCpp:
  case IrValidationTarget::Cpp:
  case IrValidationTarget::Wasm:
  case IrValidationTarget::WasmBrowser:
    return true;
  case IrValidationTarget::Native:
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    return true;
#else
    return false;
#endif
  default:
    return false;
  }
}

bool validateIrModule(const IrModule &module,
                      IrValidationTarget target,
                      std::string &error,
                      bool allowImports) {
  error.clear();

  if (module.entryIndex < 0 || static_cast<size_t>(module.entryIndex) >= module.functions.size()) {
    error = "invalid IR entry index";
    return false;
  }
  if (target == IrValidationTarget::Native &&
      module.stringTable.size() > static_cast<size_t>(std::numeric_limits<uint32_t>::max())) {
    error = "native string table exceeds 32-bit limit";
    return false;
  }

  if (!validateImportTables(module, error)) {
    return false;
  }

  // Checked before anything else about a function, so the message names the backend rather than an effect bit.
  if (const char *backendName = atomicRejectingBackendName(target)) {
    // A channel is built from a lock and conditions: a module with a condition opcode is rejected as one with
    // channels, wherever its first lock operation is.
    for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
      const IrFunction &function = module.functions[functionIndex];
      for (size_t instructionIndex = 0; instructionIndex < function.instructions.size();
           ++instructionIndex) {
        const IrOpcode conditionOp = function.instructions[instructionIndex].op;
        // The WASI profile runs the lock and condition opcodes on one thread (docs/spec/vm-design.md, Mutexes).
        if (isConditionOpcode(conditionOp) && target != IrValidationTarget::Wasm) {
          return failInstruction(functionIndex,
                                 function.name,
                                 instructionIndex,
                                 "channel operations are not supported by the " +
                                     std::string(backendName) + " backend" +
                                     refusedOpcodeSuffix(conditionOp, target),
                                 error);
        }
      }
    }
    for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
      const IrFunction &function = module.functions[functionIndex];
      for (size_t instructionIndex = 0; instructionIndex < function.instructions.size();
           ++instructionIndex) {
        const IrOpcode op = function.instructions[instructionIndex].op;
        // The WASI profile runs the atomic opcodes as plain memory operations (docs/spec/vm-design.md, Atomics).
        if (target != IrValidationTarget::Wasm && (isAtomicOpcode(op) || isMutexOpcode(op))) {
          return failInstruction(functionIndex,
                                 function.name,
                                 instructionIndex,
                                 std::string(isMutexOpcode(op) ? "mutex" : "atomic") +
                                     " operations are not supported by the " +
                                     std::string(backendName) + " backend" +
                                     refusedOpcodeSuffix(op, target),
                                 error);
        }
      }
    }
  }

  std::unordered_set<std::string> functionNames;
  functionNames.reserve(module.functions.size());
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    const IrFunction &function = module.functions[functionIndex];
    if (!functionNames.insert(function.name).second) {
      error = "duplicate IR function name: " + function.name;
      return false;
    }
    if (function.isImport && allowImports) {
      continue;
    }
    if (function.isImport) {
      // An import has no body; linking (primec/ir/IrLinker.h) replaces it, and nothing runs a module that has one.
      error = "IR function " + function.name + " is an import of library " +
              function.importLibrary + " that was not linked";
      return false;
    }
    if (!validateSimdFunction(functionIndex, function, target, error) ||
        !validateFunction(module, functionIndex, function, target, error)) {
      return false;
    }
    if (!validateStackBalance(module, functionIndex, function, error)) {
      return false;
    }
    if (!validateTaskWaitOperands(module, functionIndex, function, error)) {
      return false;
    }
  }

  std::vector<bool> called(module.functions.size(), false);
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &inst : function.instructions) {
      if ((inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid ||
           inst.op == IrOpcode::TaskSpawn || inst.op == IrOpcode::FunctionAddress) &&
          inst.imm < module.functions.size()) {
        called[static_cast<size_t>(inst.imm)] = true;
      }
    }
  }
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    if (called[functionIndex] &&
        !validateNoOwnFrameAddressReturn(
            module, functionIndex, module.functions[functionIndex], error)) {
      return false;
    }
  }

  if (isGlslTarget(target) && findGlslRecursionCycle(module, error)) {
    return false;
  }

  return true;
}

} // namespace primec
