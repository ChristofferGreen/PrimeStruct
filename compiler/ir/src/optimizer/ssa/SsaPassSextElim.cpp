#include "SsaPasses.h"

#include "SsaEditor.h"
#include "primec/ir/ssa/SsaRangeAnalysis.h"

#include <cstdint>
#include <limits>
#include <vector>

namespace primec::ir_opt {
namespace {

bool functionHasSextI32(const SsaFunction &function) {
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::SextI32) {
        return true;
      }
    }
  }
  return false;
}

bool moduleHasSextI32(const SsaModule &module) {
  for (const SsaFunction &function : module.functions) {
    if (!function.isImport && functionHasSextI32(function)) {
      return true;
    }
  }
  return false;
}

bool fitsSignedI32(const SsaValueRange &range) {
  return range.min >= std::numeric_limits<int32_t>::min() &&
         range.max <= std::numeric_limits<int32_t>::max();
}

} // namespace

bool runSextElimSsaModule(SsaModule &module,
                          const IrPassContext &,
                          bool &changed,
                          std::vector<size_t> &changedFunctions,
                          std::string &error) {
  changed = false;
  changedFunctions.clear();
  if (!moduleHasSextI32(module)) {
    return true;
  }

  constexpr size_t MaxRangeBlocks = 256;
  constexpr size_t MaxRangeValues = 4096;
  SsaRangeOptions rangeOptions;
  rangeOptions.maxBlockVisits = 16;

  for (size_t fnIndex = 0; fnIndex < module.functions.size(); ++fnIndex) {
    SsaFunction &function = module.functions[fnIndex];
    if (function.isImport || function.blocks.empty() || !functionHasSextI32(function)) {
      continue;
    }
    if (function.blocks.size() > MaxRangeBlocks || function.values.size() > MaxRangeValues) {
      continue;
    }

    const SsaFunctionRangeFacts fnFacts = analyzeSsaFunctionRanges(module, fnIndex, rangeOptions);
    SsaEditor editor(function);
    bool fnChanged = false;

    for (size_t blockId = 0; blockId < function.blocks.size(); ++blockId) {
      SsaBlock &block = function.blocks[blockId];
      for (size_t instIdx = 0; instIdx < block.instructions.size(); ++instIdx) {
        SsaInstruction &inst = block.instructions[instIdx];
        if (inst.kind != SsaInstructionKind::Op || inst.op != IrOpcode::SextI32 ||
            inst.operands.size() != 1 || inst.result == SsaNoValue) {
          continue;
        }
        const SsaValueId operand = inst.operands[0];
        if (operand >= fnFacts.values.size() || !fitsSignedI32(fnFacts.values[operand])) {
          continue;
        }
        const SsaType operandType =
            operand < function.values.size() ? function.values[operand].type : SsaType::Void;
        const SsaType resultType = inst.result < function.values.size()
                                       ? function.values[inst.result].type
                                       : SsaType::Void;
        if (operandType == resultType) {
          editor.replace(inst.result, operand);
          editor.erase(static_cast<SsaBlockId>(blockId), instIdx);
          fnChanged = true;
        } else if (operandType != SsaType::Void && resultType == SsaType::I32) {
          // Bit-preserving Cast keeps SsaVerifier types exact while emitting no PSIR instruction.
          inst.kind = SsaInstructionKind::Cast;
          inst.imm = 0;
          editor.markChanged();
          fnChanged = true;
        }
      }
    }

    if (!fnChanged) {
      continue;
    }
    if (!editor.apply(error)) {
      return false;
    }
    changed = true;
    changedFunctions.push_back(fnFacts.function);
  }
  return true;
}

} // namespace primec::ir_opt
