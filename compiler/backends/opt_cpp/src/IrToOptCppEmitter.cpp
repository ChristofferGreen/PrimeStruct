#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/support/CStringLiteral.h"

#include "primec/ir/ssa/SsaFromPsir.h"

#include "primec/ir/ForeignCppImports.h"
#include "IrToCppHostImports.h"
#include "IrToOptCppCallbacks.h"
#include "IrToOptCppComputeMetal.h"
#include "IrToOptCppFieldCopies.h"
#include "IrToOptCppNames.h"
#include "IrToOptCppRuntime.h"
#include "IrToOptCppShaders.h"
#include "IrToOptCppSimd.h"
#include "IrToOptCppSsaFunction.h"
#include "primec/runtime/VmHeapArenas.h"
#include "primec/runtime/VmHeapCore.h"
#include "primec/runtime/VmTextHeap.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace primec {
namespace {

using optcpp::functionSymbol;
using optcpp::indirectCallSymbol;
using optcpp::taskEntrySymbol;

// Whether some instruction of the module is one of `ops`.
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

// The code behind CallIndirect and CallIndirectVoid (docs/spec/vm-design.md, Function addresses): one function per
// parameter count an indirect call passes, a switch over every function that takes that many parameters, and the
// faults of the VM for the addresses that name none. A module without indirect calls gets nothing.
void emitIndirectCallRuntime(std::ostringstream &source, const SsaModule &module) {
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

} // namespace

bool IrToOptCppEmitter::emitSource(const IrModule &module,
                                   std::string &out,
                                   std::string &error) const {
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
  return emitSsaSource(ssa, out, error);
}

bool IrToOptCppEmitter::emitSsaSource(const SsaModule &module,
                                      std::string &out,
                                      std::string &error) const {
  error.clear();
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
  std::ostringstream source;
  // The `[host]` functions are plain C functions supplied at link time, so they are
  // declared before the runtime opens its unnamed namespace.
  source << optCppRuntimeHeaders();
  optcpp::emitComputeMetalHeaders(source, module);
  source << hostImportDeclarations(module.hostImports)
         << foreignImportDeclarations(module.foreignImports) << "namespace {\n"
         << VmHeapCoreSource << "\n"
         << VmTextBlockSizeSource << "\n"
         << VmTextHeapSource << "\n"
         << VmHeapArenasSource << "\n"
         << OptCppRuntimePreamble;
  source << "namespace {\n\n";
  source << "const PsString ps_strings[] = {";
  for (const std::string &text : module.stringTable) {
    source << "{" << cStringLiteral(text) << ", " << text.size() << "}, ";
  }
  if (module.stringTable.empty()) {
    source << "{nullptr, 0}";
  }
  source << "};\nconstexpr size_t PsStringCount = " << module.stringTable.size() << ";\n\n";
  for (size_t i = 0; i < module.functions.size(); ++i) {
    source << "uint64_t " << functionSymbol(i) << "("
           << optcpp::parameterList(
                  static_cast<uint32_t>(module.functions[i].parameterTypes.size()), true)
           << ");\n";
  }
  source << "\n";
  // A module without atomic, mutex or condition opcodes gets none of this either. A lock is an atomic slot, and a
  // condition is waited on with a lock held.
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
  if (usesMutexes || usesTasks) {
    source << OptCppWaitRuntime;
  }
  if (usesMutexes || usesAtomics) {
    source << OptCppAtomicRuntime;
  }
  if (usesMutexes) {
    source << OptCppMutexRuntime;
  }
  if (usesConditions) {
    source << OptCppConditionRuntime;
  }
  if (optcpp::moduleUsesSimd(module)) {
    source << optcpp::optCppSimdRuntimePreamble() << "\n";
  }
  // A module without task opcodes gets none of this, so a single-threaded program's source keeps its shape.
  if (usesTasks) {
    source << OptCppTaskRuntime;
    std::vector<bool> spawned(module.functions.size(), false);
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
    for (size_t i = 0; i < module.functions.size(); ++i) {
      if (!spawned[i]) {
        continue;
      }
      const uint32_t parameterCount =
          static_cast<uint32_t>(module.functions[i].parameterTypes.size());
      source << "uint64_t " << taskEntrySymbol(i) << "(Rt &rt, const uint64_t *"
             << (parameterCount > 0 ? "a" : "") << ") {\n  return " << functionSymbol(i) << "(rt";
      for (uint32_t parameter = 0; parameter < parameterCount; ++parameter) {
        source << ", a[" << parameter << "]";
      }
      source << ");\n}\n";
    }
    source << "\n";
  }
  emitIndirectCallRuntime(source, module);
  optcpp::emitCallbackRuntime(source, module);
  optcpp::emitShaderRuntimePreamble(source, module);
  optcpp::emitComputeMetalDeclarations(source, module);
  optcpp::emitComputeMetalRuntime(source, module);
  // The address of local `index` of this frame (its first local follows the caller's last).
  source << "#define PS_L(index) ((psBase + UINT64_C(index)) * PsSlotBytes)\n\n";
  std::unordered_map<uint32_t, const IrInstructionSourceMapEntry *> sourceMap;
  sourceMap.reserve(module.instructionSourceMap.size());
  for (const IrInstructionSourceMapEntry &entry : module.instructionSourceMap) {
    if (entry.debugId != 0 && entry.line > 0 && !entry.sourceUnit.empty()) {
      sourceMap[entry.debugId] = &entry;
    }
  }
  const auto *sourceMapPtr = sourceMap.empty() ? nullptr : &sourceMap;
  bool definedFieldCopies = false;
  for (size_t i = 0; i < module.functions.size(); ++i) {
    if (optcpp::tryEmitShaderTextureSampleOverride(source, module, i)) {
      continue;
    }
    if (optcpp::tryEmitComputeSyncOverride(source, module, i)) {
      continue;
    }
    std::ostringstream functionText;
    optcpp::SsaFunctionEmitter emitter(module, i, usesTasks, functionText, sourceMapPtr);
    if (!emitter.emit(error)) {
      return false;
    }
    // A struct copy is one statement per field in the function; runs of them become one macro statement.
    bool usedFieldCopies = false;
    std::string compacted = optcpp::compactFieldCopies(functionText.str(), usedFieldCopies);
    const std::string prelude = optcpp::computeDispatchWrapperPrelude(module, i);
    if (!prelude.empty()) {
      const size_t brace = compacted.find("{\n");
      if (brace != std::string::npos) {
        compacted.insert(brace + 2, prelude);
      }
    }
    if (usedFieldCopies && !definedFieldCopies) {
      source << optcpp::FieldCopyMacro << "\n";
      definedFieldCopies = true;
    }
    source << compacted;
  }
  if (!optcpp::emitShaderDescriptors(source, module, error)) {
    return false;
  }
  source << "} // namespace\n\n";
  source << "int main(int argc, char **argv) {\n";
  // The arenas live until the process ends: threads may still use their heaps while main returns.
  source << "  VmHeapArenas &arenas = *new VmHeapArenas();\n";
  source << "  Rt rt{argc, argv, 0, arenas.main().core, arenas.main().text, arenas};\n";
  if (usesTasks) {
    // The entry function's return ends the program while tasks may still run, so it leaves the way a Trap does.
    source << "  const int code = static_cast<int>(static_cast<int32_t>("
           << functionSymbol(static_cast<size_t>(module.entryIndex)) << "(rt)));\n";
    source << "  std::fflush(stdout);\n";
    source << "  std::fflush(stderr);\n";
    source << "  std::_Exit(code);\n";
  } else {
    source << "  return static_cast<int>(static_cast<int32_t>("
           << functionSymbol(static_cast<size_t>(module.entryIndex)) << "(rt)));\n";
  }
  source << "}\n";
  out = source.str();
  return true;
}

std::string_view optCppRuntimeHeaders() {
  return OptCppRuntimeHeaders;
}

} // namespace primec
