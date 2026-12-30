#include "primec/backend/IrToOptCppShards.h"

#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/ir/ForeignCppImports.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/runtime/VmHeapArenas.h"
#include "primec/runtime/VmHeapCore.h"
#include "primec/runtime/VmTextHeap.h"
#include "primec/support/CStringLiteral.h"

#include "IrToCppHostImports.h"
#include "IrToOptCppCallbacks.h"
#include "IrToOptCppComputeMetal.h"
#include "IrToOptCppFieldCopies.h"
#include "IrToOptCppNames.h"
#include "IrToOptCppRuntime.h"
#include "IrToOptCppShaders.h"
#include "IrToOptCppSimd.h"
#include "IrToOptCppSsaFunction.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace primec {
namespace {

using optcpp::functionSymbol;
using optcpp::indirectCallSymbol;
using optcpp::taskEntrySymbol;

constexpr size_t kAutoShardMinFunctions = 32;
constexpr size_t kAutoShardMinInstructions = 4000;
constexpr size_t kDefaultMaxShards = 8;

bool moduleUses(const SsaModule &module, std::initializer_list<IrOpcode> ops) {
  for (const SsaFunction &function : module.functions) {
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        if (instruction.kind == SsaInstructionKind::Op &&
            std::find(ops.begin(), ops.end(), instruction.op) != ops.end()) {
          return true;
        }
      }
    }
  }
  return false;
}

std::set<uint64_t> collectIndirectCallArities(const SsaModule &module) {
  std::set<uint64_t> parameterCounts;
  for (const SsaFunction &function : module.functions) {
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        if (instruction.kind == SsaInstructionKind::Op &&
            (instruction.op == IrOpcode::CallIndirect ||
             instruction.op == IrOpcode::CallIndirectVoid)) {
          parameterCounts.insert(instruction.imm);
        }
      }
    }
  }
  return parameterCounts;
}

void emitIndirectCallDeclarations(std::ostringstream &header, const SsaModule &module) {
  const std::set<uint64_t> parameterCounts = collectIndirectCallArities(module);
  if (parameterCounts.empty()) {
    return;
  }
  for (const uint64_t parameterCount : parameterCounts) {
    header << "uint64_t " << indirectCallSymbol(parameterCount) << "(Rt &rt, uint64_t address";
    for (uint64_t i = 0; i < parameterCount; ++i) {
      header << ", uint64_t a" << i;
    }
    header << ");\n";
  }
  header << "\n";
}

void emitIndirectCallDefinitions(std::ostringstream &source, const SsaModule &module) {
  const std::set<uint64_t> parameterCounts = collectIndirectCallArities(module);
  if (parameterCounts.empty()) {
    return;
  }
  source << "const uint32_t ps_function_parameters[] = {";
  for (const SsaFunction &function : module.functions) {
    source << function.parameterTypes.size() << ", ";
  }
  source << "};\nconst char *const ps_function_names[] = {";
  for (const SsaFunction &function : module.functions) {
    source << cStringLiteral(function.name) << ", ";
  }
  source << "};\n[[noreturn]] void ps_indirect_call_fault(uint64_t address, uint64_t passed) {\n"
         << "  if (address == 0) {\n    ps_fault(\"indirect call through a null function "
            "address\");\n  }\n"
         << "  if (address > " << module.functions.size()
         << ") {\n    ps_fault(\"indirect call through an invalid function address\");\n  }\n"
         << "  const size_t target = static_cast<size_t>(address - 1);\n"
         << "  ps_fault(std::string(\"indirect call passes \") + std::to_string(passed) + \" "
            "parameters to \" +\n"
         << "           ps_function_names[target] + \", which takes \" +\n"
         << "           std::to_string(ps_function_parameters[target]));\n}\n";
  for (const uint64_t parameterCount : parameterCounts) {
    source << "uint64_t " << indirectCallSymbol(parameterCount) << "(Rt &rt, uint64_t address";
    for (uint64_t i = 0; i < parameterCount; ++i) {
      source << ", uint64_t a" << i;
    }
    source << ") {\n  switch (address) {\n";
    for (size_t index = 0; index < module.functions.size(); ++index) {
      if (module.functions[index].parameterTypes.size() != parameterCount) {
        continue;
      }
      source << "  case " << index + 1 << ": return " << functionSymbol(index) << "(rt";
      for (uint64_t i = 0; i < parameterCount; ++i) {
        source << ", a" << i;
      }
      source << ");\n";
    }
    source << "  default: ps_indirect_call_fault(address, " << parameterCount << ");\n  }\n}\n";
  }
  source << "\n";
}

void replaceAll(std::string &text, std::string_view from, std::string_view to) {
  size_t pos = 0;
  while ((pos = text.find(from, pos)) != std::string::npos) {
    text.replace(pos, from.size(), to);
    pos += to.size();
  }
}

// Rewrites the shared runtime preamble text for inclusion in `shared.hpp`: strips its closing
// `} // namespace` (since sharded mode keeps everything at global scope for external linkage) and
// marks the few non-inline runtime functions `inline` so every TU shares one merged definition
// (including function-local statics such as `faulted`, `waits`, and `tasks`).
std::string makeHeaderSafeRuntimePreamble(std::string_view text) {
  std::string result(text);
  const std::string_view closingNs = "\n} // namespace\n";
  const size_t nsPos = result.rfind(closingNs);
  if (nsPos != std::string::npos) {
    result.erase(nsPos, closingNs.size() - 1);
  }
  static constexpr std::array<std::pair<std::string_view, std::string_view>, 14> kInlineRewrites = {
      {
          {"[[noreturn]] void ps_fault(", "[[noreturn]] inline void ps_fault("},
          {"[[gnu::noinline]] void ps_emit_line(", "[[gnu::noinline]] inline void ps_emit_line("},
          {"[[gnu::noinline, gnu::pure]] uint64_t *ps_resolve_outer(",
           "[[gnu::noinline, gnu::pure]] inline uint64_t *ps_resolve_outer("},
          {"[[gnu::noinline]] void ps_copy_fields(",
           "[[gnu::noinline]] inline void ps_copy_fields("},
          {"[[noreturn]] void ps_byte_fault(", "[[noreturn]] inline void ps_byte_fault("},
          {"[[gnu::noinline]] uint8_t *ps_byte_at(",
           "[[gnu::noinline]] inline uint8_t *ps_byte_at("},
          {"\nPsWaits &ps_waits() {", "\ninline PsWaits &ps_waits() {"},
          {"\nPsTasks &ps_tasks() {", "\ninline PsTasks &ps_tasks() {"},
          {"\nvoid *ps_task_main(void *raw) {", "\ninline void *ps_task_main(void *raw) {"},
          {"\nuint64_t ps_task_spawn(Rt &rt,", "\ninline uint64_t ps_task_spawn(Rt &rt,"},
          {"\nuint64_t ps_task_wait(uint64_t handle) {",
           "\ninline uint64_t ps_task_wait(uint64_t handle) {"},
          {"[[gnu::noinline]] void ps_mutex_lock_slow(",
           "[[gnu::noinline]] inline void ps_mutex_lock_slow("},
          {"[[gnu::noinline]] void ps_condition_wait(",
           "[[gnu::noinline]] inline void ps_condition_wait("},
          {"\nvoid ps_condition_notify(", "\ninline void ps_condition_notify("},
      }};
  for (const auto &[from, to] : kInlineRewrites) {
    replaceAll(result, from, to);
  }
  return result;
}

size_t parseShardEnvOverride() {
  const char *env = std::getenv("PRIMESTRUCT_OPTEXE_SHARDS");
  if (env == nullptr || env[0] == '\0') {
    return 0;
  }
  char *end = nullptr;
  const long value = std::strtol(env, &end, 10);
  if (end == env || *end != '\0' || value <= 0) {
    return 0;
  }
  return static_cast<size_t>(value);
}

} // namespace

size_t ssaFunctionInstructionCount(const SsaFunction &function) {
  size_t total = 0;
  for (const SsaBlock &block : function.blocks) {
    total += block.instructions.size();
  }
  return total;
}

size_t resolveOptExeShardCount(const SsaModule &module) {
  const size_t functionCount = module.functions.size();
  if (functionCount <= 1) {
    return 1;
  }
  const size_t envOverride = parseShardEnvOverride();
  if (envOverride == 1) {
    return 1;
  }
  if (envOverride >= 2) {
    return std::min(envOverride, functionCount);
  }
  if (functionCount < kAutoShardMinFunctions) {
    return 1;
  }
  size_t totalInstructions = 0;
  for (const SsaFunction &function : module.functions) {
    totalInstructions += ssaFunctionInstructionCount(function);
    if (totalInstructions >= kAutoShardMinInstructions) {
      const unsigned hw = std::thread::hardware_concurrency();
      const size_t target =
          std::clamp<size_t>(hw == 0 ? 4u : static_cast<size_t>(hw), 2u, kDefaultMaxShards);
      return std::min(target, functionCount);
    }
  }
  return 1;
}

std::vector<std::vector<size_t>> partitionFunctionsForShards(const SsaModule &module,
                                                             size_t shardCount) {
  const size_t functionCount = module.functions.size();
  if (functionCount == 0) {
    return {};
  }
  const size_t actualShards = std::clamp<size_t>(shardCount, 1u, functionCount);
  std::vector<size_t> order(functionCount);
  std::iota(order.begin(), order.end(), 0);
  std::vector<size_t> weights(functionCount, 0);
  for (size_t i = 0; i < functionCount; ++i) {
    weights[i] = ssaFunctionInstructionCount(module.functions[i]);
  }
  // Greedy LPT (longest processing time first) keeps shards evenly balanced even when a single
  // generated function is much larger than the rest.
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    return weights[a] > weights[b];
  });
  std::vector<std::vector<size_t>> buckets(actualShards);
  std::vector<size_t> bucketLoads(actualShards, 0);
  for (const size_t fnIndex : order) {
    size_t minBucket = 0;
    for (size_t b = 1; b < actualShards; ++b) {
      if (bucketLoads[b] < bucketLoads[minBucket]) {
        minBucket = b;
      }
    }
    buckets[minBucket].push_back(fnIndex);
    bucketLoads[minBucket] += weights[fnIndex];
  }
  for (auto &bucket : buckets) {
    std::sort(bucket.begin(), bucket.end());
  }
  return buckets;
}

bool emitOptCppSharded(const SsaModule &module,
                       size_t shardCount,
                       const IrModule *foreignChecks,
                       OptCppShardedModule &out,
                       std::string &error) {
  error.clear();
  out = {};
  if (module.entryIndex < 0 || static_cast<size_t>(module.entryIndex) >= module.functions.size()) {
    error = "invalid IR entry index";
    return false;
  }
  if (!module.functions[static_cast<size_t>(module.entryIndex)].parameterTypes.empty()) {
    error = "optexe requires an entry function without parameters";
    return false;
  }
  if (!validateHostImportsForCpp(module.hostImports, error) ||
      !validateForeignImportsForCpp(module.foreignImports, error) ||
      !optcpp::validateOptCppSimdAbi(module, error)) {
    return false;
  }

  const bool usesConditions =
      moduleUses(module, {IrOpcode::ConditionWait, IrOpcode::ConditionNotify});
  const bool usesMutexes =
      usesConditions || moduleUses(module, {IrOpcode::MutexLock, IrOpcode::MutexUnlock});
  const bool usesTasks = moduleUses(module, {IrOpcode::TaskSpawn, IrOpcode::TaskWait});
  const bool usesAtomics = moduleUses(module,
                                      {IrOpcode::AtomicLoad,
                                       IrOpcode::AtomicStore,
                                       IrOpcode::AtomicAdd,
                                       IrOpcode::AtomicExchange,
                                       IrOpcode::AtomicCompareExchange});

  std::vector<bool> spawned(module.functions.size(), false);
  if (usesTasks) {
    for (const SsaFunction &function : module.functions) {
      for (const SsaBlock &block : function.blocks) {
        for (const SsaInstruction &instruction : block.instructions) {
          if (instruction.kind == SsaInstructionKind::Op && instruction.op == IrOpcode::TaskSpawn &&
              instruction.imm < module.functions.size()) {
            spawned[static_cast<size_t>(instruction.imm)] = true;
          }
        }
      }
    }
  }

  // ---- shared.hpp ----
  std::ostringstream header;
  header << "#pragma once\n\n";
  if (foreignChecks != nullptr && !foreignChecks->foreignStructChecks.empty()) {
    header << optCppForeignStructHeaders(*foreignChecks);
  }
  header << optCppRuntimeHeaders();
  optcpp::emitComputeMetalHeaders(header, module);
  header << hostImportDeclarations(module.hostImports)
         << foreignImportDeclarations(module.foreignImports) << VmHeapCoreSource << "\n"
         << VmTextBlockSizeSource << "\n"
         << VmTextHeapSource << "\n"
         << VmHeapArenasSource << "\n"
         << makeHeaderSafeRuntimePreamble(OptCppRuntimePreamble) << "\n";
  header << "extern const PsString ps_strings[];\n"
         << "inline constexpr size_t PsStringCount = " << module.stringTable.size() << ";\n\n";
  for (size_t i = 0; i < module.functions.size(); ++i) {
    header << "uint64_t " << functionSymbol(i) << "("
           << optcpp::parameterList(
                  static_cast<uint32_t>(module.functions[i].parameterTypes.size()), true)
           << ");\n";
  }
  header << "\n";
  if (usesMutexes || usesTasks) {
    header << makeHeaderSafeRuntimePreamble(OptCppWaitRuntime);
  }
  if (usesMutexes || usesAtomics) {
    header << makeHeaderSafeRuntimePreamble(OptCppAtomicRuntime);
  }
  if (usesMutexes) {
    header << makeHeaderSafeRuntimePreamble(OptCppMutexRuntime);
  }
  if (usesConditions) {
    header << makeHeaderSafeRuntimePreamble(OptCppConditionRuntime);
  }
  if (optcpp::moduleUsesSimd(module)) {
    header << optcpp::optCppSimdRuntimePreamble() << "\n";
  }
  if (usesTasks) {
    header << makeHeaderSafeRuntimePreamble(OptCppTaskRuntime);
    for (size_t i = 0; i < module.functions.size(); ++i) {
      if (spawned[i]) {
        header << "uint64_t " << taskEntrySymbol(i) << "(Rt &rt, const uint64_t *);\n";
      }
    }
    header << "\n";
  }
  emitIndirectCallDeclarations(header, module);
  optcpp::emitCallbackDeclarations(header, module);
  optcpp::emitShaderRuntimePreamble(header, module, /*externSampler=*/true);
  optcpp::emitComputeMetalDeclarations(header, module);
  header << "#define PS_L(index) ((psBase + UINT64_C(index)) * PsSlotBytes)\n"
         << optcpp::FieldCopyMacro << "\n";
  out.sharedHeader = header.str();

  // ---- runtime.cpp ----
  std::ostringstream runtime;
  runtime << "#include \"shared.hpp\"\n\n";
  runtime << "const PsString ps_strings[] = {";
  for (const std::string &text : module.stringTable) {
    runtime << "{" << cStringLiteral(text) << ", " << text.size() << "}, ";
  }
  if (module.stringTable.empty()) {
    runtime << "{nullptr, 0}";
  }
  runtime << "};\n\n";
  if (usesTasks) {
    for (size_t i = 0; i < module.functions.size(); ++i) {
      if (!spawned[i]) {
        continue;
      }
      const uint32_t parameterCount =
          static_cast<uint32_t>(module.functions[i].parameterTypes.size());
      runtime << "uint64_t " << taskEntrySymbol(i) << "(Rt &rt, const uint64_t *"
              << (parameterCount > 0 ? "a" : "") << ") {\n  return " << functionSymbol(i) << "(rt";
      for (uint32_t parameter = 0; parameter < parameterCount; ++parameter) {
        runtime << ", a[" << parameter << "]";
      }
      runtime << ");\n}\n";
    }
    runtime << "\n";
  }
  emitIndirectCallDefinitions(runtime, module);
  optcpp::emitCallbackRuntime(runtime, module);
  optcpp::emitShaderSamplerDefinition(runtime, module);
  optcpp::emitComputeMetalRuntime(runtime, module);
  if (!optcpp::emitShaderDescriptors(runtime, module, error)) {
    return false;
  }
  runtime << "int main(int argc, char **argv) {\n";
  runtime << "  VmHeapArenas &arenas = *new VmHeapArenas();\n";
  runtime << "  Rt rt{argc, argv, 0, arenas.main().core, arenas.main().text, arenas};\n";
  if (usesTasks) {
    runtime << "  const int code = static_cast<int>(static_cast<int32_t>("
            << functionSymbol(static_cast<size_t>(module.entryIndex)) << "(rt)));\n";
    runtime << "  std::fflush(stdout);\n";
    runtime << "  std::fflush(stderr);\n";
    runtime << "  std::_Exit(code);\n";
  } else {
    runtime << "  return static_cast<int>(static_cast<int32_t>("
            << functionSymbol(static_cast<size_t>(module.entryIndex)) << "(rt)));\n";
  }
  runtime << "}\n";
  if (foreignChecks != nullptr && !foreignChecks->foreignStructChecks.empty()) {
    runtime << "\n" << optCppForeignStructAsserts(*foreignChecks);
  }
  out.runtimeUnit = runtime.str();

  // ---- shard_<0..K-1>.cpp ----
  std::unordered_map<uint32_t, const IrInstructionSourceMapEntry *> sourceMap;
  sourceMap.reserve(module.instructionSourceMap.size());
  for (const IrInstructionSourceMapEntry &entry : module.instructionSourceMap) {
    if (entry.debugId != 0 && entry.line > 0 && !entry.sourceUnit.empty()) {
      sourceMap[entry.debugId] = &entry;
    }
  }
  const auto *sourceMapPtr = sourceMap.empty() ? nullptr : &sourceMap;

  const auto buckets = partitionFunctionsForShards(module, shardCount);
  out.funcUnits.reserve(buckets.size());
  for (const auto &bucket : buckets) {
    std::ostringstream unit;
    unit << "#include \"shared.hpp\"\n\n";
    for (const size_t fnIndex : bucket) {
      if (optcpp::tryEmitShaderTextureSampleOverride(unit, module, fnIndex)) {
        continue;
      }
      if (optcpp::tryEmitComputeSyncOverride(unit, module, fnIndex)) {
        continue;
      }
      std::ostringstream functionText;
      optcpp::SsaFunctionEmitter emitter(module, fnIndex, usesTasks, functionText, sourceMapPtr);
      if (!emitter.emit(error)) {
        return false;
      }
      bool usedFieldCopies = false;
      std::string compacted = optcpp::compactFieldCopies(functionText.str(), usedFieldCopies);
      const std::string prelude = optcpp::computeDispatchWrapperPrelude(module, fnIndex);
      if (!prelude.empty()) {
        const size_t brace = compacted.find("{\n");
        if (brace != std::string::npos) {
          compacted.insert(brace + 2, prelude);
        }
      }
      unit << compacted;
    }
    out.funcUnits.push_back(unit.str());
  }
  return true;
}

bool emitOptCppShardedFromIr(const IrModule &module,
                             size_t shardCount,
                             const IrModule *foreignChecks,
                             OptCppShardedModule &out,
                             std::string &error) {
  error.clear();
  if (module.entryIndex < 0 || static_cast<size_t>(module.entryIndex) >= module.functions.size()) {
    error = "invalid IR entry index";
    return false;
  }
  SsaModule ssa;
  if (!convertPsirToSsa(module, ssa, error)) {
    error = "optexe cannot convert the IR to SSA: " + error;
    return false;
  }
  return emitOptCppSharded(ssa, shardCount, foreignChecks, out, error);
}

} // namespace primec
