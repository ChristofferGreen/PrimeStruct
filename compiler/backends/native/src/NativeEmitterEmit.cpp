#include "primec/backend/NativeEmitter.h"
#include "NativeEmitterEmitInternal.h"
#include "NativeEmitterInternals.h"
#include "primec/ir/IrFmaExpansion.h"
#include "primec/ir/IrNativeTextHost.h"

#include <algorithm>
#include <cstdlib>
#include <fcntl.h>
#include <sstream>
#include <string_view>
#include <unordered_map>

namespace primec {
using namespace native_emitter;

std::string
formatNativeEmitterDebugDump(const NativeEmitterInstrumentation &instrumentation,
                             const NativeEmitterOptimizationInstrumentation &optimization) {
  std::vector<NativeEmitterFunctionInstrumentation> orderedFunctions = instrumentation.perFunction;
  std::stable_sort(orderedFunctions.begin(),
                   orderedFunctions.end(),
                   [](const NativeEmitterFunctionInstrumentation &lhs,
                      const NativeEmitterFunctionInstrumentation &rhs) {
                     if (lhs.functionIndex != rhs.functionIndex) {
                       return lhs.functionIndex < rhs.functionIndex;
                     }
                     return lhs.functionName < rhs.functionName;
                   });

  std::ostringstream out;
  out << "native_emitter_debug_v1\n";
  out << "[instrumentation]\n";
  out << "total_instruction_count=" << instrumentation.totalInstructionCount << '\n';
  out << "total_value_stack_push_count=" << instrumentation.totalValueStackPushCount << '\n';
  out << "total_value_stack_pop_count=" << instrumentation.totalValueStackPopCount << '\n';
  out << "total_spill_count=" << instrumentation.totalSpillCount << '\n';
  out << "total_reload_count=" << instrumentation.totalReloadCount << '\n';
  out << "function_count=" << orderedFunctions.size() << '\n';
  for (size_t i = 0; i < orderedFunctions.size(); ++i) {
    const auto &functionStats = orderedFunctions[i];
    out << "function[" << i << "].index=" << functionStats.functionIndex << '\n';
    out << "function[" << i << "].name=" << functionStats.functionName << '\n';
    out << "function[" << i << "].instruction_total=" << functionStats.instructionTotal << '\n';
    out << "function[" << i << "].value_stack_push_count=" << functionStats.valueStackPushCount
        << '\n';
    out << "function[" << i << "].value_stack_pop_count=" << functionStats.valueStackPopCount
        << '\n';
    out << "function[" << i << "].spill_count=" << functionStats.spillCount << '\n';
    out << "function[" << i << "].reload_count=" << functionStats.reloadCount << '\n';
  }
  out << "[optimization]\n";
  out << "applied=" << (optimization.applied ? 1 : 0) << '\n';
  out << "instruction_total_before=" << optimization.instructionTotalBefore << '\n';
  out << "instruction_total_after=" << optimization.instructionTotalAfter << '\n';
  out << "value_stack_push_count_before=" << optimization.valueStackPushCountBefore << '\n';
  out << "value_stack_push_count_after=" << optimization.valueStackPushCountAfter << '\n';
  out << "value_stack_pop_count_before=" << optimization.valueStackPopCountBefore << '\n';
  out << "value_stack_pop_count_after=" << optimization.valueStackPopCountAfter << '\n';
  out << "spill_count_before=" << optimization.spillCountBefore << '\n';
  out << "spill_count_after=" << optimization.spillCountAfter << '\n';
  out << "reload_count_before=" << optimization.reloadCountBefore << '\n';
  out << "reload_count_after=" << optimization.reloadCountAfter << '\n';
  return out.str();
}

std::string
formatNativeRegisterAllocationReport(const NativeEmitterInstrumentation &instrumentation) {
  std::vector<NativeEmitterFunctionInstrumentation> orderedFunctions = instrumentation.perFunction;
  std::stable_sort(orderedFunctions.begin(),
                   orderedFunctions.end(),
                   [](const NativeEmitterFunctionInstrumentation &lhs,
                      const NativeEmitterFunctionInstrumentation &rhs) {
                     return lhs.functionIndex < rhs.functionIndex;
                   });
  std::ostringstream out;
  out << "native_register_allocation_v1\n";
  size_t allocated = 0;
  for (const auto &functionStats : orderedFunctions) {
    if (functionStats.registerAllocated) {
      ++allocated;
    }
  }
  out << "functions=" << orderedFunctions.size() << " register_allocated=" << allocated << '\n';
  for (const auto &functionStats : orderedFunctions) {
    out << "function " << functionStats.functionName << ": ";
    if (functionStats.registerAllocated) {
      out << "registers spill_slots=" << functionStats.registerAllocationSpillSlots;
    } else {
      out << "template";
      if (!functionStats.registerAllocationFallback.empty()) {
        out << " (" << functionStats.registerAllocationFallback << ')';
      }
    }
    out << '\n';
  }
  return out.str();
}

bool NativeEmitter::emitExecutable(const IrModule &module,
                                   const std::string &outputPath,
                                   std::string &error) const {
  return emitExecutable(module, outputPath, error, nullptr, NativeEmitterOptions{});
}

bool NativeEmitter::emitExecutable(const IrModule &module,
                                   const std::string &outputPath,
                                   std::string &error,
                                   NativeEmitterInstrumentation *instrumentation) const {
  return emitExecutable(module, outputPath, error, instrumentation, NativeEmitterOptions{});
}

namespace {

// Emits `module` into an executable image (Mach-O or ELF), or, with `jit`, into an in-process
// image (x86_64 only).
bool buildNativeImage(const IrModule &module,
                      const NativeEmitterOptions &options,
                      NativeEmitterInstrumentation *instrumentation,
                      NativeJitImage *jit,
                      std::vector<uint8_t> &imageOut,
                      std::string &error) {
  if (instrumentation != nullptr) {
    *instrumentation = NativeEmitterInstrumentation{};
  }
#if !(defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))) &&                       \
    !(defined(__linux__) && defined(__x86_64__))
  (void)module;
  (void)options;
  (void)jit;
  (void)imageOut;
  error = "native backend is only supported on macOS/arm64 or Linux/x86_64";
  return false;
#else
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  if (jit != nullptr) {
    error = "native JIT is only supported on Linux/x86_64";
    return false;
  }
#endif
  if (module.entryIndex < 0 || static_cast<size_t>(module.entryIndex) >= module.functions.size()) {
    error = "invalid IR entry index";
    return false;
  }

  const size_t entryIndex = static_cast<size_t>(module.entryIndex);
  std::vector<NativeEmitterFunctionLayout> layouts(module.functions.size());
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    const IrFunction &fn = module.functions[functionIndex];
    NativeEmitterFunctionLayout &layout = layouts[functionIndex];
    for (const auto &inst : fn.instructions) {
      if (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
          inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes) {
        layout.localCount = std::max(layout.localCount, static_cast<size_t>(inst.imm) + 1);
      }
      if (inst.op == IrOpcode::PrintI32 || inst.op == IrOpcode::PrintI64 ||
          inst.op == IrOpcode::PrintU64 || inst.op == IrOpcode::PrintString ||
          inst.op == IrOpcode::PrintStringDynamic || inst.op == IrOpcode::PrintArgv ||
          inst.op == IrOpcode::PrintArgvUnsafe || inst.op == IrOpcode::FileWriteI32 ||
          inst.op == IrOpcode::FileWriteI64 || inst.op == IrOpcode::FileWriteU64 ||
          inst.op == IrOpcode::FileWriteStringDynamic || inst.op == IrOpcode::FileWriteByte ||
          inst.op == IrOpcode::FileWriteNewline) {
        layout.needsPrintScratch = true;
      }
      if (inst.op == IrOpcode::PrintArgv || inst.op == IrOpcode::PrintArgvUnsafe) {
        layout.needsArgc = true;
        layout.needsArgv = true;
      }
      if (inst.op == IrOpcode::PushArgc) {
        layout.needsArgc = true;
      }
      // The entry argument host function reads argc and argv from the function's locals.
      if (inst.op == IrOpcode::CallHost && inst.imm < module.hostImports.size() &&
          nativeTextHost(module.hostImports[static_cast<size_t>(inst.imm)].name) ==
              NativeTextHost::Argument) {
        layout.needsArgc = true;
        layout.needsArgv = true;
      }
    }
    {
      int64_t maxStack = 0;
      if (!computeMaxStackDepth(fn, module, maxStack, error)) {
        return false;
      }
    }
    if (layout.needsArgc) {
      layout.argcLocalIndex = static_cast<uint32_t>(layout.localCount);
      layout.localCount += 1;
    }
    if (layout.needsArgv) {
      layout.argvLocalIndex = static_cast<uint32_t>(layout.localCount);
      layout.localCount += 1;
    }
    layout.framePointerLocalIndex = static_cast<uint32_t>(layout.localCount);
    layout.localCount += 1;
    layout.linkLocalIndex = static_cast<uint32_t>(layout.localCount);
    layout.localCount += 1;
    layout.scratchSlots = layout.needsPrintScratch ? PrintScratchSlots : 0;
    layout.scratchBytes = layout.scratchSlots * 16;
    layout.scratchOffset = static_cast<uint32_t>(layout.localCount) * 16;
    layout.localsSize = static_cast<uint64_t>(layout.localCount + layout.scratchSlots) * 16;
    layout.frameSize = alignTo(layout.localsSize, 16);
  }

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  Arm64Emitter emitter;
#else
  X64Emitter emitter;
#endif
  emitter.setValueStackCacheEnabled(options.enableRegisterCache);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  // A module with TaskSpawn runs its tasks on pthreads and locks its heap (NativeEmitterInternalsArm64Tasks.h).
  for (const IrFunction &fn : module.functions) {
    for (const IrInstruction &inst : fn.instructions) {
      if (inst.op == IrOpcode::TaskSpawn) {
        emitter.setThreaded(true);
      }
      if (inst.op == IrOpcode::MutexLock || inst.op == IrOpcode::MutexUnlock ||
          inst.op == IrOpcode::ConditionWait || inst.op == IrOpcode::ConditionNotify) {
        emitter.setSynchronized(true);
      }
    }
  }
  // A `SharedString` keeps the arenas of a threaded module counting only. It is found by a function of
  // /std/text/shared and by an `AtomicAdd` (every owner count changes through one, and a caller always expands the
  // `Copy` and `Destroy` helpers), so expanding the other functions cannot hide it; a module with atomics of its own
  // is treated the same way.
  for (const IrFunction &fn : module.functions) {
    bool shared = fn.name.rfind("/std/text/shared/", 0) == 0;
    for (const IrInstruction &inst : fn.instructions) {
      shared = shared || inst.op == IrOpcode::AtomicAdd;
    }
    if (shared) {
      emitter.setSharedText(true);
      break;
    }
  }
  // A module that reads the string heap's statistics or sets its limit makes the text blocks count themselves.
  for (const IrHostImport &import : module.hostImports) {
    const NativeTextHost kind = nativeTextHost(import.name);
    if (kind == NativeTextHost::Stat || kind == NativeTextHost::SetLimit) {
      emitter.setTextStats(true);
    }
    if (kind == NativeTextHost::ArenaBegin || kind == NativeTextHost::ArenaEnd) {
      emitter.setArenas(true);
    }
    if (kind == NativeTextHost::ForeignTestRegion || kind == NativeTextHost::ForeignTestRelease ||
        kind == NativeTextHost::ForeignView || kind == NativeTextHost::ForeignRelease) {
      emitter.setForeignRegions(true);
    }
  }
#endif
  bool registerAllocation = options.registerAllocation;
  if (const char *forced = std::getenv("PRIMESTRUCT_NATIVE_REGALLOC"); forced != nullptr) {
    registerAllocation = std::string_view(forced) == "1";
  }
#if !(defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__)))
  emitter.setLocalPromotionEnabled(options.promoteLocals);
  emitter.setOperandDeferralEnabled(options.deferOperands);
  emitter.setRegisterAllocationEnabled(registerAllocation || jit != nullptr);
  emitter.setJitMode(jit != nullptr);
#else
  emitter.setRegisterAllocationEnabled(registerAllocation);
  // Testing: every register-allocated function with two-word conditional branches, the form a
  // function too large for one-word branches falls back to.
  if (const char *far = std::getenv("PRIMESTRUCT_NATIVE_REGALLOC_FAR_BRANCHES"); far != nullptr) {
    emitter.setRegisterAllocationFarBranches(std::string_view(far) == "1");
  }
#endif
  std::vector<NativeEmitterBranchFixup> branchFixups;
  std::vector<NativeEmitterCallFixup> callFixups;
  std::vector<NativeEmitterStringFixup> stringFixups;
  std::vector<size_t> stringTableFixups;
  NativeEmitterHostImports hostImports;
  std::vector<uint64_t> stringOffsets;
  std::vector<uint8_t> stringData;
  if (!module.stringTable.empty()) {
    stringOffsets.reserve(module.stringTable.size());
    for (const auto &text : module.stringTable) {
      stringOffsets.push_back(static_cast<uint64_t>(stringData.size()));
      stringData.insert(stringData.end(), text.begin(), text.end());
      stringData.push_back(0);
    }
  }
  const uint64_t stringDataPadding = alignTo(static_cast<uint64_t>(stringData.size()), 8) -
                                     static_cast<uint64_t>(stringData.size());
  const uint64_t stringTableOffsetDelta =
      static_cast<uint64_t>(stringData.size()) + stringDataPadding;
  const uint64_t stringOffsetTableSize =
      static_cast<uint64_t>(module.stringTable.size()) * sizeof(uint64_t);
  std::vector<size_t> functionOffsets(module.functions.size(), 0);
  std::vector<std::vector<size_t>> instOffsets(module.functions.size());
  // Only the functions a call reaches from the entry are emitted: lowering inlines most calls
  // (struct methods always, here), and a function inlined at every call site would otherwise
  // sit in the executable unused, once per level of a chain of inlined methods.
  std::vector<bool> reachable(module.functions.size(), false);
  std::vector<size_t> pending{entryIndex};
  reachable[entryIndex] = true;
  while (!pending.empty()) {
    const size_t caller = pending.back();
    pending.pop_back();
    for (const IrInstruction &inst : module.functions[caller].instructions) {
      if ((inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid ||
           inst.op == IrOpcode::TaskSpawn || inst.op == IrOpcode::FunctionAddress) &&
          inst.imm < module.functions.size() && !reachable[static_cast<size_t>(inst.imm)]) {
        reachable[static_cast<size_t>(inst.imm)] = true;
        pending.push_back(static_cast<size_t>(inst.imm));
      }
    }
  }
  std::vector<size_t> emitOrder;
  emitOrder.reserve(module.functions.size());
  emitOrder.push_back(entryIndex);
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    if (functionIndex != entryIndex && reachable[functionIndex]) {
      emitOrder.push_back(functionIndex);
    }
  }
  if (instrumentation != nullptr) {
    instrumentation->perFunction.resize(module.functions.size());
    for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
      auto &functionInstrumentation = instrumentation->perFunction[functionIndex];
      functionInstrumentation.functionIndex = functionIndex;
      functionInstrumentation.functionName = module.functions[functionIndex].name;
      functionInstrumentation.instructionTotal =
          module.functions[functionIndex].instructions.size();
    }
  }

  std::vector<IrFunction> emittedOpStreams;
  if (!emitNativeFunctions(module,
                           entryIndex,
                           layouts,
                           emitOrder,
                           emitter,
                           branchFixups,
                           callFixups,
                           stringFixups,
                           stringTableFixups,
                           stringTableOffsetDelta,
                           stringOffsetTableSize,
                           functionOffsets,
                           instOffsets,
                           hostImports,
                           instrumentation,
                           options.ssa,
                           error,
                           &emittedOpStreams)) {
    return false;
  }
#if !(defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__)))
  if (jit != nullptr) {
    jit->trampolineOffset = emitter.emitJitRuntime(functionOffsets[entryIndex]);
  }
#else
  // The task routines (spawn, thread entries, wait) call libSystem's pthread functions and the heap routines; the
  // heap routines follow them, and their allocator state takes the data segment's runtime state. The imported
  // functions of the routines (the slot loads of their stubs) take a slot of the data segment each.
  const auto registerSlotLoads = [&](const std::vector<std::pair<size_t, std::string>> &slotLoads) {
    for (const auto &[codeIndex, symbol] : slotLoads) {
      size_t slot = 0;
      while (slot < hostImports.symbols.size() && hostImports.symbols[slot] != symbol) {
        ++slot;
      }
      if (slot == hostImports.symbols.size()) {
        hostImports.symbols.push_back(symbol);
      }
      hostImports.fixups.push_back({codeIndex, slot});
    }
  };
  {
    std::vector<std::pair<size_t, size_t>> taskCallFixups;
    std::vector<std::pair<size_t, std::string>> taskSlotLoads;
    emitter.emitSyncRuntime();
    emitter.emitThreadHeapRuntime();
    emitter.emitTaskRuntime(taskCallFixups, taskSlotLoads);
    for (const auto &[codeIndex, function] : taskCallFixups) {
      callFixups.push_back({codeIndex, function});
    }
    registerSlotLoads(taskSlotLoads);
  }
  if (emitter.hasIndirectCalls()) {
    std::vector<uint32_t> parameterCounts;
    parameterCounts.reserve(module.functions.size());
    for (const IrFunction &function : module.functions) {
      parameterCounts.push_back(function.parameterCount);
    }
    emitter.emitIndirectCallRuntime(functionOffsets, parameterCounts, reachable);
  }
  if (emitter.hasCallbacks()) {
    std::vector<uint32_t> parameterCounts;
    parameterCounts.reserve(module.functions.size());
    for (const IrFunction &function : module.functions) {
      parameterCounts.push_back(function.parameterCount);
    }
    emitter.emitCallbackRuntime(functionOffsets, parameterCounts, reachable);
  }
  emitter.emitHeapRuntime();
  emitter.emitArenaRuntime();
  registerSlotLoads(emitter.runtimeSlotLoads());
#endif
  if (instrumentation != nullptr) {
    for (const auto &functionInstrumentation : instrumentation->perFunction) {
      instrumentation->totalInstructionCount += functionInstrumentation.instructionTotal;
      instrumentation->totalValueStackPushCount += functionInstrumentation.valueStackPushCount;
      instrumentation->totalValueStackPopCount += functionInstrumentation.valueStackPopCount;
      instrumentation->totalSpillCount += functionInstrumentation.spillCount;
      instrumentation->totalReloadCount += functionInstrumentation.reloadCount;
    }
  }

  // ARM64 branch/call immediates are 26 bits (word-granular, matching
  // Arm64Emitter's word-addressed code_); x86_64 jmp/call/jz rel32 is a
  // full signed 32-bit byte displacement. Both deltas below are computed
  // identically as targetOffset-minus-fixupPosition, in whichever unit
  // `currentWordIndex()` returns for the active backend (words for
  // ARM64, bytes for X64) - patchJump/patchCall/patchJumpIfZero already
  // absorb x86_64's relative-to-next-instruction "-4" correction
  // internally (see NativeEmitterInternalsX64Core.h), so this range check
  // and the patch calls themselves stay identical across backends.
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  constexpr int64_t kBranchMin = -(1LL << 25);
  constexpr int64_t kBranchMax = (1LL << 25) - 1;
#else
  constexpr int64_t kBranchMin = -(1LL << 31);
  constexpr int64_t kBranchMax = (1LL << 31) - 1;
#endif
  for (const auto &fixup : branchFixups) {
    const IrFunction &fn = module.functions[fixup.functionIndex];
    if (fixup.targetInst > fn.instructions.size()) {
      error = "native backend detected invalid jump target";
      return false;
    }
    int64_t targetOffset = static_cast<int64_t>(instOffsets[fixup.functionIndex][fixup.targetInst]);
    int64_t branchOffset = static_cast<int64_t>(fixup.codeIndex);
    int64_t delta = targetOffset - branchOffset;
    if (fixup.isConditional) {
      if (delta < kBranchMin || delta > kBranchMax) {
        error = "native backend jump offset out of range";
        return false;
      }
      emitter.patchJumpIfZero(fixup.codeIndex, static_cast<int32_t>(delta));
    } else {
      if (delta < kBranchMin || delta > kBranchMax) {
        error = "native backend jump offset out of range";
        return false;
      }
      emitter.patchJump(fixup.codeIndex, static_cast<int32_t>(delta));
    }
  }
  for (const auto &fixup : callFixups) {
    if (fixup.targetFunctionIndex >= module.functions.size()) {
      error = "native backend detected invalid call target";
      return false;
    }
    int64_t targetOffset = static_cast<int64_t>(functionOffsets[fixup.targetFunctionIndex]);
    int64_t branchOffset = static_cast<int64_t>(fixup.codeIndex);
    int64_t delta = targetOffset - branchOffset;
    if (delta < kBranchMin || delta > kBranchMax) {
      error = "native backend call offset out of range";
      return false;
    }
    emitter.patchCall(fixup.codeIndex, static_cast<int32_t>(delta));
  }

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  // The data segment of imported functions and the libraries to load add load commands, which move the code.
  MachOData machOData;
  machOData.imports = hostImports.symbols;
  machOData.dylibs = options.dylibs;
  machOData.stateBytes = emitter.runtimeStateBytes();
  machOData.symbols.reserve(emitOrder.size());
  for (const size_t functionIndex : emitOrder) {
    const bool isEntry = functionIndex == entryIndex;
    std::string symbolName = "_main";
    if (!isEntry) {
      symbolName = "_ps_";
      const std::string &raw = module.functions[functionIndex].name;
      size_t start = 0;
      while (start < raw.size() && raw[start] == '/') {
        ++start;
      }
      if (start == raw.size()) {
        symbolName += "fn" + std::to_string(functionIndex);
      } else {
        for (size_t c = start; c < raw.size(); ++c) {
          const unsigned char ch = static_cast<unsigned char>(raw[c]);
          const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                          (ch >= '0' && ch <= '9') || ch == '_';
          symbolName.push_back(ok ? static_cast<char>(ch) : '_');
        }
      }
    }
    machOData.symbols.push_back({std::move(symbolName),
                                 static_cast<uint64_t>(functionOffsets[functionIndex]) * 4,
                                 isEntry});
  }
  if (!module.instructionSourceMap.empty()) {
    std::unordered_map<uint32_t, const IrInstructionSourceMapEntry *> sourceMap;
    sourceMap.reserve(module.instructionSourceMap.size());
    for (const IrInstructionSourceMapEntry &entry : module.instructionSourceMap) {
      if (entry.debugId != 0 && entry.line > 0 && !entry.sourceUnit.empty()) {
        sourceMap[entry.debugId] = &entry;
      }
    }
    if (!sourceMap.empty()) {
      for (const size_t functionIndex : emitOrder) {
        const IrFunction &fn = (functionIndex < emittedOpStreams.size() &&
                                !emittedOpStreams[functionIndex].instructions.empty())
                                   ? emittedOpStreams[functionIndex]
                                   : module.functions[functionIndex];
        const std::vector<size_t> &offsets = instOffsets[functionIndex];
        if (offsets.size() < fn.instructions.size()) {
          continue;
        }
        const size_t fnStart = functionOffsets[functionIndex];
        const size_t fnEnd =
            offsets.size() > fn.instructions.size() ? offsets[fn.instructions.size()] : fnStart;
        machOData.codeEndOffset =
            std::max(machOData.codeEndOffset, static_cast<uint64_t>(fnEnd) * 4);
        for (size_t i = 0; i < fn.instructions.size(); ++i) {
          const uint32_t debugId = fn.instructions[i].debugId;
          if (debugId == 0) {
            continue;
          }
          const auto it = sourceMap.find(debugId);
          if (it == sourceMap.end()) {
            continue;
          }
          if (offsets[i] >= fnStart && (fnEnd == fnStart || offsets[i] < fnEnd)) {
            machOData.debugLines.push_back(
                {static_cast<uint64_t>(offsets[i]) * 4, it->second->sourceUnit, it->second->line});
          }
        }
      }
    }
  }
  uint32_t codeBaseOffset = computeMachOCodeOffset(&machOData);
  emitter.setCodeBaseOffset(codeBaseOffset);
#endif
  // X64 doesn't need codeBaseOffset: RIP-relative deltas (see patchAdr)
  // are position-independent, so no absolute-address/page-math step is
  // needed before resolving string fixups below.

  if (!stringFixups.empty() || !stringTableFixups.empty()) {
    // currentWordIndex() returns a word count on ARM64 (4 bytes/word) but
    // already a byte count on X64 - see NativeEmitterInternalsX64.h's
    // class comment on why the method name is kept for interface parity.
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    uint64_t codeSizeBytes = static_cast<uint64_t>(emitter.currentWordIndex()) * 4;
#else
    uint64_t codeSizeBytes = static_cast<uint64_t>(emitter.currentWordIndex());
#endif
    uint64_t stringBaseOffset = codeSizeBytes;
    uint64_t stringTableOffset = stringBaseOffset + stringTableOffsetDelta;
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    constexpr int64_t kAdrpMin = -(1LL << 20);
    constexpr int64_t kAdrpMax = (1LL << 20) - 1;
#endif
    for (const auto &fixup : stringFixups) {
      if (fixup.stringIndex >= module.stringTable.size()) {
        error = "native backend encountered invalid string fixup";
        return false;
      }
      int64_t targetOffset =
          static_cast<int64_t>(stringBaseOffset + stringOffsets[fixup.stringIndex]);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
      int64_t instrOffset = static_cast<int64_t>(fixup.codeIndex) * 4;
      int64_t instrAddr = static_cast<int64_t>(codeBaseOffset) + instrOffset;
      int64_t targetAddr = static_cast<int64_t>(codeBaseOffset) + targetOffset;
      int64_t delta = targetOffset - instrOffset;
      int64_t instrPage = instrAddr & ~0xFFFLL;
      int64_t targetPage = targetAddr & ~0xFFFLL;
      int64_t pageDelta = (targetPage - instrPage) >> 12;
      if (pageDelta < kAdrpMin || pageDelta > kAdrpMax) {
        error = "native backend string literal out of range";
        return false;
      }
#else
      int64_t instrOffset = static_cast<int64_t>(fixup.codeIndex);
      int64_t delta = targetOffset - instrOffset;
      if (delta < kBranchMin || delta > kBranchMax) {
        error = "native backend string literal out of range";
        return false;
      }
#endif
      emitter.patchAdr(fixup.codeIndex, 1, static_cast<int32_t>(delta));
    }
    for (size_t fixupIndex : stringTableFixups) {
      int64_t targetOffset = static_cast<int64_t>(stringTableOffset);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
      int64_t instrOffset = static_cast<int64_t>(fixupIndex) * 4;
      int64_t instrAddr = static_cast<int64_t>(codeBaseOffset) + instrOffset;
      int64_t targetAddr = static_cast<int64_t>(codeBaseOffset) + targetOffset;
      int64_t delta = targetOffset - instrOffset;
      int64_t instrPage = instrAddr & ~0xFFFLL;
      int64_t targetPage = targetAddr & ~0xFFFLL;
      int64_t pageDelta = (targetPage - instrPage) >> 12;
      if (pageDelta < kAdrpMin || pageDelta > kAdrpMax) {
        error = "native backend string table out of range";
        return false;
      }
#else
      int64_t instrOffset = static_cast<int64_t>(fixupIndex);
      int64_t delta = targetOffset - instrOffset;
      if (delta < kBranchMin || delta > kBranchMax) {
        error = "native backend string table out of range";
        return false;
      }
#endif
      emitter.patchAdr(fixupIndex, 1, static_cast<int32_t>(delta));
    }
  }

  std::vector<uint8_t> code = emitter.finalize();
  if (!stringData.empty()) {
    code.insert(code.end(), stringData.begin(), stringData.end());
    if (stringDataPadding > 0) {
      code.insert(code.end(), stringDataPadding, 0);
    }
    if (!module.stringTable.empty()) {
      for (uint64_t offset : stringOffsets) {
        for (size_t i = 0; i < sizeof(uint64_t); ++i) {
          code.push_back(static_cast<uint8_t>((offset >> (i * 8)) & 0xffu));
        }
      }
      for (const auto &text : module.stringTable) {
        uint64_t length = static_cast<uint64_t>(text.size());
        for (size_t i = 0; i < sizeof(uint64_t); ++i) {
          code.push_back(static_cast<uint8_t>((length >> (i * 8)) & 0xffu));
        }
      }
    }
  }
#if !(defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__)))
  if (jit != nullptr) {
    constexpr size_t PageBytes = 4096;
    const size_t dataOffset = static_cast<size_t>(alignTo(code.size(), PageBytes));
    code.resize(dataOffset + PageBytes, 0);
    emitter.patchJitData(code, dataOffset);
    jit->codeBytes = dataOffset;
    jit->dataOffset = dataOffset;
    // Every non-entry frame (its locals plus the return address and saved rbp) at the VM's
    // deepest call chain, the entry frame with its operand stack, and room for the templates
    // and the runtime calls (VmNativeJitHost, which prints and opens files).
    jit->stackBytes = emitter.entryFrameSize() +
                      (X64Emitter::JitMaxCallDepth + 1) * (emitter.maxFrameSize() + 16) +
                      1024 * 1024;
    jit->bytes = std::move(code);
    imageOut.clear();
    return true;
  }
#endif
  std::vector<uint8_t> image;
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  if (!hostImports.fixups.empty() || !emitter.heapStateFixups().empty() ||
      !emitter.runtimeRelocs().empty()) {
    // The pointer slots sit at the start of the data segment, which follows the code (all of it, string
    // table included, so the address is known only now). Point each slot load at its slot, and each
    // ADRP/ADD of the heap routines at the allocator state after the slots.
    const uint32_t codeOffset = computeMachOCodeOffset(&machOData);
    const uint64_t dataVmAddr = machODataVmAddr(codeOffset, code.size());
    constexpr int64_t AdrpMin = -(1LL << 20);
    constexpr int64_t AdrpMax = (1LL << 20) - 1;
    const auto readWord = [&](size_t index) {
      uint32_t word = 0;
      for (size_t i = 0; i < 4; ++i) {
        word |= static_cast<uint32_t>(code[index * 4 + i]) << (i * 8);
      }
      return word;
    };
    const auto writeWord = [&](size_t index, uint32_t word) {
      for (size_t i = 0; i < 4; ++i) {
        code[index * 4 + i] = static_cast<uint8_t>((word >> (i * 8)) & 0xFFu);
      }
    };
    for (const NativeEmitterHostFixup &fixup : hostImports.fixups) {
      const uint64_t slotAddr = dataVmAddr + fixup.slot * 8;
      const uint64_t pc = TextVmAddr + codeOffset + fixup.codeIndex * 4;
      const int64_t pages =
          (static_cast<int64_t>(slotAddr & ~0xFFFull) - static_cast<int64_t>(pc & ~0xFFFull)) >> 12;
      if (pages < AdrpMin || pages > AdrpMax) {
        error = "native backend host import out of range";
        return false;
      }
      const uint32_t adrp = readWord(fixup.codeIndex);
      writeWord(fixup.codeIndex,
                (adrp & ~((3u << 29) | (0x7FFFFu << 5))) |
                    ((static_cast<uint32_t>(pages) & 3u) << 29) |
                    (((static_cast<uint32_t>(pages) >> 2) & 0x7FFFFu) << 5));
      const uint32_t ldr = readWord(fixup.codeIndex + 1);
      writeWord(fixup.codeIndex + 1,
                (ldr & ~(0xFFFu << 10)) | (static_cast<uint32_t>((slotAddr & 0xFFFull) / 8) << 10));
    }
    const uint64_t stateAddr = dataVmAddr + machOData.imports.size() * 8;
    for (const size_t codeIndex : emitter.heapStateFixups()) {
      const uint64_t pc = TextVmAddr + codeOffset + codeIndex * 4;
      const int64_t pages =
          (static_cast<int64_t>(stateAddr & ~0xFFFull) - static_cast<int64_t>(pc & ~0xFFFull)) >>
          12;
      if (pages < AdrpMin || pages > AdrpMax) {
        error = "native backend heap state out of range";
        return false;
      }
      const uint32_t adrp = readWord(codeIndex);
      writeWord(codeIndex,
                (adrp & ~((3u << 29) | (0x7FFFFu << 5))) |
                    ((static_cast<uint32_t>(pages) & 3u) << 29) |
                    (((static_cast<uint32_t>(pages) >> 2) & 0x7FFFFu) << 5));
      const uint32_t add = readWord(codeIndex + 1);
      writeWord(codeIndex + 1,
                (add & ~(0xFFFu << 10)) | (static_cast<uint32_t>(stateAddr & 0xFFFull) << 10));
    }
    for (const RuntimeReloc &reloc : emitter.runtimeRelocs()) {
      const uint64_t target = reloc.target == native_runtime::RelocTarget::State
                                  ? stateAddr + static_cast<uint64_t>(reloc.value)
                                  : TextVmAddr + codeOffset + static_cast<uint64_t>(reloc.value);
      const uint32_t word = readWord(reloc.word);
      if (reloc.kind == native_runtime::RelocKind::Page21) {
        const uint64_t pc = TextVmAddr + codeOffset + reloc.word * 4;
        const int64_t pages =
            (static_cast<int64_t>(target & ~0xFFFull) - static_cast<int64_t>(pc & ~0xFFFull)) >> 12;
        if (pages < AdrpMin || pages > AdrpMax) {
          error = "native backend runtime data out of range";
          return false;
        }
        writeWord(reloc.word,
                  (word & ~((3u << 29) | (0x7FFFFu << 5))) |
                      ((static_cast<uint32_t>(pages) & 3u) << 29) |
                      (((static_cast<uint32_t>(pages) >> 2) & 0x7FFFFu) << 5));
        continue;
      }
      // A load or store with an unsigned scaled offset (its size in bits 31:30), or an ADD with an immediate.
      uint32_t offset = static_cast<uint32_t>(target & 0xFFFull);
      if ((word & 0x3B000000u) == 0x39000000u) {
        const uint32_t scale = word >> 30;
        if ((offset & ((1u << scale) - 1u)) != 0) {
          error = "native backend runtime data is not aligned";
          return false;
        }
        offset >>= scale;
      } else if ((word & 0xFF800000u) != 0x91000000u) {
        error = "native backend runtime data access is not an add or a load or store";
        return false;
      }
      writeWord(reloc.word, (word & ~(0xFFFu << 10)) | (offset << 10));
    }
  }
  if (!buildMachO(code, image, error, &machOData)) {
    return false;
  }
#else
  if (!buildElf(code, image, error)) {
    return false;
  }
#endif
  imageOut = std::move(image);
  return true;
#endif
}

} // namespace

bool NativeEmitter::emitExecutable(const IrModule &module,
                                   const std::string &outputPath,
                                   std::string &error,
                                   NativeEmitterInstrumentation *instrumentation,
                                   const NativeEmitterOptions &options) const {
  std::vector<uint8_t> image;
  const IrModule *source = &module;
#if !(defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__)))
  // x86_64 has no fused multiply-add emission yet (docs/spec/vm-design.md, Fused multiply-add): the opcodes become a
  // multiply and an add, which round twice.
  IrModule expanded;
  if (irModuleHasFusedMultiplyAdd(module)) {
    expanded = module;
    expandFusedMultiplyAdd(expanded);
    source = &expanded;
  }
#endif
  if (!buildNativeImage(*source, options, instrumentation, nullptr, image, error)) {
    return false;
  }
  return writeBinaryFile(outputPath, image, error);
}

bool NativeEmitter::emitJitImage(const IrModule &module,
                                 NativeJitImage &image,
                                 std::string &error) const {
  image = NativeJitImage{};
  NativeEmitterOptions options;
  options.promoteLocals = true;
  options.deferOperands = true;
  options.registerAllocation = true;
  std::vector<uint8_t> unused;
  return buildNativeImage(module, options, nullptr, &image, unused, error);
}

} // namespace primec
