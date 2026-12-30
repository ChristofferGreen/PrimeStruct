#include "SsaPasses.h"

#include "primec/ir/IrOperandTable.h"

#include <limits>
#include <vector>

namespace primec::ir_opt {

bool runDeadFunctionsSsaModule(SsaModule &module,
                               const IrPassContext &,
                               bool &changed,
                               std::vector<size_t> &changedFunctions,
                               std::string &error) {
  changed = false;
  changedFunctions.clear();
  const size_t functionCount = module.functions.size();
  if (functionCount == 0 || module.entryIndex < 0 ||
      static_cast<size_t>(module.entryIndex) >= functionCount) {
    return true;
  }

  std::vector<bool> reachable(functionCount, false);
  std::vector<size_t> worklist;
  const size_t entry = static_cast<size_t>(module.entryIndex);
  reachable[entry] = true;
  worklist.push_back(entry);

  while (!worklist.empty()) {
    const size_t current = worklist.back();
    worklist.pop_back();
    const SsaFunction &function = module.functions[current];
    if (function.computeDispatchInfo.isDispatchWrapper) {
      for (size_t k = 0; k < functionCount; ++k) {
        if (!reachable[k] &&
            module.functions[k].name == function.computeDispatchInfo.kernelFunctionName) {
          reachable[k] = true;
          worklist.push_back(k);
        }
      }
    }
    if (function.isImport || function.blocks.empty()) {
      continue;
    }
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        if (inst.kind != SsaInstructionKind::Op ||
            irOperandClass(inst.op) != IrOperandClass::Function) {
          continue;
        }
        if (inst.imm >= functionCount) {
          continue;
        }
        const size_t target = static_cast<size_t>(inst.imm);
        if (!reachable[target]) {
          reachable[target] = true;
          worklist.push_back(target);
        }
      }
    }
  }

  size_t kept = 0;
  for (const bool r : reachable) {
    if (r) {
      ++kept;
    }
  }
  if (kept == functionCount) {
    return true;
  }

  constexpr size_t Unmapped = std::numeric_limits<size_t>::max();
  std::vector<size_t> remap(functionCount, Unmapped);
  std::vector<SsaFunction> compacted;
  compacted.reserve(kept);
  for (size_t i = 0; i < functionCount; ++i) {
    if (reachable[i]) {
      remap[i] = compacted.size();
      compacted.push_back(std::move(module.functions[i]));
    }
  }

  module.entryIndex = static_cast<int32_t>(remap[entry]);
  for (SsaFunction &function : compacted) {
    for (SsaBlock &block : function.blocks) {
      for (SsaInstruction &inst : block.instructions) {
        if (inst.kind != SsaInstructionKind::Op ||
            irOperandClass(inst.op) != IrOperandClass::Function) {
          continue;
        }
        const size_t oldTarget = static_cast<size_t>(inst.imm);
        if (oldTarget >= remap.size() || remap[oldTarget] == Unmapped) {
          error = "dce-funcs encountered unmapped function target in " + function.name;
          return false;
        }
        inst.imm = remap[oldTarget];
      }
    }
  }

  module.functions = std::move(compacted);
  changed = true;
  changedFunctions.reserve(module.functions.size());
  for (size_t i = 0; i < module.functions.size(); ++i) {
    changedFunctions.push_back(i);
  }
  return true;
}

} // namespace primec::ir_opt
