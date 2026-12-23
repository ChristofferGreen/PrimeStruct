#include "SsaPasses.h"

#include "SsaEditor.h"
#include "../../ssa/SsaRangeTransfer.h"
#include "primec/ir/ssa/SsaEraseProvedChecks.h"
#include "primec/ir/ssa/SsaRangeAnalysis.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include <vector>

namespace primec {

bool eraseProvedSsaChecks(SsaModule &module,
                          const SsaRangeOptions &options,
                          bool &changed,
                          std::string &error,
                          std::vector<size_t> *changedFunctions) {
  changed = false;
  if (changedFunctions != nullptr) {
    changedFunctions->clear();
  }

  const SsaRangeFacts facts = analyzeSsaRanges(module, options);
  for (const SsaFunctionRangeFacts &fnFacts : facts.functions) {
    if (fnFacts.function >= module.functions.size()) {
      continue;
    }
    SsaFunction &function = module.functions[fnFacts.function];
    bool functionChanged = false;
    std::vector<SsaValueId> seeds;

    for (const SsaDischargeFact &fact : fnFacts.obligations) {
      if (fact.status != SsaDischarge::Proved || !fact.reachable) {
        continue;
      }
      // Only erase conditional branches into fault blocks (Bounds / Contract, including explicit
      // divisor zero-guards). Divisor instructions themselves stay intact to preserve exact
      // division semantics.
      if (fact.instruction != SsaFactAtTerminator ||
          (fact.kind != SsaObligationKind::Bounds && fact.kind != SsaObligationKind::Contract)) {
        continue;
      }
      if (fact.block >= function.blocks.size()) {
        continue;
      }
      SsaTerminator &terminator = function.blocks[fact.block].terminator;
      if (terminator.kind != SsaTerminatorKind::CondBr ||
          terminator.onTrue.block >= function.blocks.size() ||
          terminator.onFalse.block >= function.blocks.size()) {
        continue;
      }
      const ssa_range::FaultBlock onTrue =
          ssa_range::classifyFaultBlock(module, function.blocks[terminator.onTrue.block]);
      const ssa_range::FaultBlock onFalse =
          ssa_range::classifyFaultBlock(module, function.blocks[terminator.onFalse.block]);
      if (onTrue.isFault == onFalse.isFault) {
        continue;
      }

      if (terminator.value != SsaNoValue) {
        seeds.push_back(terminator.value);
      }
      SsaBranchTarget safe =
          onTrue.isFault ? std::move(terminator.onFalse) : std::move(terminator.onTrue);
      terminator.kind = SsaTerminatorKind::Br;
      terminator.value = SsaNoValue;
      terminator.onTrue = std::move(safe);
      terminator.onFalse = {};
      functionChanged = true;
    }

    if (!functionChanged) {
      continue;
    }
    changed = true;
    if (changedFunctions != nullptr) {
      changedFunctions->push_back(fnFacts.function);
    }

    {
      ir_opt::SsaEditor editor(function);
      editor.markChanged();
      ir_opt::ssaRemoveUnread(editor, &seeds);
      if (!editor.apply(error)) {
        return false;
      }
    }
    if (ir_opt::ssaRemoveUnreachableBlocks(function)) {
      ir_opt::SsaEditor editor(function);
      editor.markChanged();
      if (!editor.apply(error)) {
        return false;
      }
    }
  }

  if (changed && !verifySsaModule(module, error)) {
    return false;
  }
  return true;
}

namespace ir_opt {

bool runEraseProvedChecksSsaModule(SsaModule &module,
                                   const IrPassContext &,
                                   bool &changed,
                                   std::vector<size_t> &changedFunctions,
                                   std::string &error) {
  return eraseProvedSsaChecks(module, SsaRangeOptions{}, changed, error, &changedFunctions);
}

} // namespace ir_opt
} // namespace primec
