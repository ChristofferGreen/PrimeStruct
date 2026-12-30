#include "primec/ir/IrOptimizer.h"

#include "primec/ir/optimizer/IrSsaSession.h"
#include "optimizer/ssa/SsaPasses.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include <algorithm>
#include <chrono>
#include <sstream>

namespace primec {
namespace {

// Rounds of the whole selected sequence. Each round only runs while the
// previous one changed something, so well-behaved input stops after two.
constexpr uint32_t MaxRounds = 4;

uint64_t countInstructions(const IrModule &module) {
  uint64_t total = 0;
  for (const IrFunction &function : module.functions) {
    total += function.instructions.size();
  }
  return total;
}

uint64_t countInstructions(const SsaModule &module) {
  uint64_t total = 0;
  for (const SsaFunction &function : module.functions) {
    for (const SsaBlock &block : function.blocks) {
      total += block.instructions.size();
    }
  }
  return total;
}

std::string targetName(IrValidationTarget target) {
  switch (target) {
  case IrValidationTarget::Any:
    return "any";
  case IrValidationTarget::Serialized:
    return "serialized";
  case IrValidationTarget::Vm:
    return "vm";
  case IrValidationTarget::Native:
    return "native";
  case IrValidationTarget::Glsl:
    return "glsl";
  case IrValidationTarget::Wasm:
    return "wasm";
  case IrValidationTarget::WasmBrowser:
    return "wasm-browser";
  case IrValidationTarget::Cpp:
    return "cpp";
  case IrValidationTarget::OptCpp:
    return "optcpp";
  }
  return "?";
}

bool passSupportsTarget(const IrOptimizationPass &pass, IrValidationTarget target) {
  return (pass.info.targets & irValidationTargetBit(target)) != 0;
}

} // namespace

const std::vector<IrOptimizationPass> &irOptimizationPasses() {
  // Manifest order is execution order. Cheap structural cleanups come first so
  // later passes see straight-line code; copy-prop runs before dead-store so
  // the copies it leaves unread are dropped, and dead-store's leftover pops are
  // swept by the next round's peephole.
  static const std::vector<IrOptimizationPass> Passes = {
      {{"cfg-simplify",
        "fold constant branches, thread jumps, drop jumps to the next instruction and unreachable "
        "code",
        1,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runCfgSimplifySsa,
       true,
       nullptr,
       true},
      {{"const-fold",
        "evaluate pure arithmetic, comparisons and conversions of constants",
        1,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runConstFoldSsa,
       false,
       nullptr,
       true},
      {{"peephole",
        "remove dead push/pop pairs, x+0, x*1, x/1 and double negation",
        1,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runPeepholeSsa,
       true,
       nullptr,
       true},
      {{"inline",
        "inline small direct non-recursive callees into callers within a size budget",
        2,
        IrTargetsNoGpu},
       nullptr,
       nullptr,
       false,
       &ir_opt::runInlineSsaModule},
      {{"local-sroa",
        "read and write locals directly instead of through local addresses that never leave the "
        "function, so the function's slots stop being pinned",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runLocalSroaSsa,
       false,
       nullptr,
       true},
      {{"mem2reg",
        "promote unpinned, type-consistent local slots to SSA values and block parameters",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runMem2RegSsa,
       false,
       nullptr,
       true},
      {{"sccp",
        "sparse conditional constant propagation across branches, block parameters and locals",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runSccpSsa,
       false,
       nullptr,
       true},
      {{"cvp",
        "correlated value propagation and single-hop jump threading along dominated branches",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runCvpSsa,
       false,
       nullptr,
       true},
      {{"gvn",
        "dominator-tree global value numbering and CSE over pure ops and un-clobbered locals",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runGvnSsa,
       false,
       nullptr,
       true},
      {{"mem-forward",
        "forward intra-block indirect stores and loads to matching subsequent indirect loads",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runMemForwardSsa,
       false,
       nullptr,
       true},
      {{"copy-prop",
        "read the original local instead of a copy of it, so the copy can die",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runCopyPropSsa,
       false,
       nullptr,
       true},
      {{"dead-store", "turn stores to locals that are never read into pops", 1, IrTargetsNoGpu},
       nullptr,
       &ir_opt::runDeadStoreSsa,
       false,
       nullptr,
       true},
      {{"dce-funcs",
        "remove functions unreachable from the entry point and remap function indices",
        2,
        IrTargetsNoGpu},
       nullptr,
       nullptr,
       false,
       &ir_opt::runDeadFunctionsSsaModule},
      {{"tail-self-loop",
        "turn direct self-recursive tail calls into entry-header loop back-edges",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runTailSelfLoopSsa,
       false,
       nullptr,
       // Reads module.functions to locate its own function index.
       false},
      {{"tail-merge",
        "deduplicate identical terminal and cold fault blocks per function",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runTailMergeSsa,
       false,
       nullptr,
       true},
      {{"licm",
        "hoist pure non-trapping and loop-invariant local loads out of natural loops",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runLicmSsa,
       false,
       nullptr,
       true},
      {{"iv-elim",
        "eliminate redundant lockstep countdown induction variables and fold dense "
        "constant-equality increment chains into range-guarded bitmask tests",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runIvElimSsa,
       false,
       nullptr,
       true},
      {{"sext-elim",
        "eliminate SextI32 instructions proved redundant by Tier 1 SSA range analysis",
        2,
        IrTargetsNoGpu},
       nullptr,
       &ir_opt::runSextElimSsa,
       false,
       nullptr,
       true},
      {{"erase-proved-checks",
        "erase bounds, contract, and zero-guard checks proved infeasible by Tier 1 SSA range "
        "analysis (opt-in via --erase-proved-checks)",
        0,
        IrTargetsNoGpu},
       nullptr,
       nullptr,
       false,
       &ir_opt::runEraseProvedChecksSsaModule},
      {{"if-convert",
        "turn a local stepped by a constant under a comparison into straight-line code that adds "
        "the comparison times the step (native only, where branches cost more than the multiply)",
        2,
        irValidationTargetBit(IrValidationTarget::Native)},
       nullptr,
       &ir_opt::runIfConvertSsa,
       false,
       nullptr,
       true},
      {{"simd-vectorize",
        "pack 4-lane straight-line SLP ops and clean unit-stride inner loops into 128-bit SIMD IR "
        "opcodes (-O3 native only)",
        3,
        irValidationTargetBit(IrValidationTarget::Native)},
       nullptr,
       &ir_opt::runSimdVectorizeSsa,
       false,
       nullptr,
       true},
      {{"loop-rotate",
        "move the test of a counting loop to its back edge, removing one jump per iteration (VM "
        "only: the native emitter's jump padding makes it slower there)",
        2,
        irValidationTargetBit(IrValidationTarget::Vm)},
       nullptr,
       &ir_opt::runLoopRotateSsa,
       false,
       nullptr,
       true},
  };
  return Passes;
}

std::string formatIrOptimizationPassList() {
  std::ostringstream out;
  out << "name\tdefault_level\ttargets\tdescription\n";
  for (const IrOptimizationPass &pass : irOptimizationPasses()) {
    out << pass.info.name << '\t';
    if (pass.info.defaultFromLevel == 0) {
      out << "-";
    } else {
      out << "-O" << static_cast<int>(pass.info.defaultFromLevel);
    }
    out << '\t';
    bool first = true;
    for (const IrValidationTarget target : {IrValidationTarget::Any,
                                            IrValidationTarget::Serialized,
                                            IrValidationTarget::Vm,
                                            IrValidationTarget::Native,
                                            IrValidationTarget::Wasm,
                                            IrValidationTarget::WasmBrowser,
                                            IrValidationTarget::Glsl}) {
      if (passSupportsTarget(pass, target)) {
        out << (first ? "" : ",") << targetName(target);
        first = false;
      }
    }
    out << '\t' << pass.info.description << '\n';
  }
  return out.str();
}

bool selectIrOptimizationPasses(const std::vector<IrOptimizationPass> &registry,
                                const OptimizationOptions &options,
                                IrValidationTarget target,
                                std::vector<size_t> &selected,
                                std::string &error) {
  selected.clear();
  const auto findPass = [&](const std::string &name) -> int {
    for (size_t i = 0; i < registry.size(); ++i) {
      if (registry[i].info.name == name) {
        return static_cast<int>(i);
      }
    }
    return -1;
  };

  std::vector<bool> enabled(registry.size(), false);
  for (size_t i = 0; i < registry.size(); ++i) {
    const uint8_t from = registry[i].info.defaultFromLevel;
    enabled[i] = from != 0 && options.level >= from && passSupportsTarget(registry[i], target);
  }
  if (options.eraseProvedChecks) {
    const int index = findPass("erase-proved-checks");
    if (index >= 0 && passSupportsTarget(registry[static_cast<size_t>(index)], target)) {
      enabled[static_cast<size_t>(index)] = true;
    }
  }
  for (const std::string &name : options.enabledPasses) {
    const int index = findPass(name);
    if (index < 0) {
      error = "unknown optimization pass: " + name + " (see --opt-list)";
      return false;
    }
    if (!passSupportsTarget(registry[static_cast<size_t>(index)], target)) {
      error =
          "optimization pass " + name + " does not support the " + targetName(target) + " target";
      return false;
    }
    enabled[static_cast<size_t>(index)] = true;
  }
  for (const std::string &name : options.disabledPasses) {
    const int index = findPass(name);
    if (index < 0) {
      error = "unknown optimization pass: " + name + " (see --opt-list)";
      return false;
    }
    enabled[static_cast<size_t>(index)] = false;
  }
  for (size_t i = 0; i < registry.size(); ++i) {
    if (enabled[i]) {
      selected.push_back(i);
    }
  }
  return true;
}

bool verifyIrModuleForOptimization(const IrModule &module,
                                   IrValidationTarget target,
                                   std::string &error) {
  if (!validateIrModule(module, target, error)) {
    return false;
  }
  SsaModule ssa;
  if (!convertPsirToSsa(module, ssa, error, nullptr, {true})) {
    return false;
  }
  return verifySsaModule(ssa, error);
}

bool irOptimizationIsNoOp(const OptimizationOptions &options, IrValidationTarget target) {
  std::vector<size_t> selected;
  std::string error;
  if (!selectIrOptimizationPasses(irOptimizationPasses(), options, target, selected, error)) {
    return false; // let optimizeIrModule report the error
  }
  return selected.empty();
}

std::string IrOptimizationReport::format(bool includeTimings) const {
  std::ostringstream out;
  out << "optimization_report_v1\n";
  out << "level=" << static_cast<int>(level) << "\n";
  out << "selected_passes=";
  for (size_t i = 0; i < selectedPasses.size(); ++i) {
    out << (i == 0 ? "" : ",") << selectedPasses[i];
  }
  out << "\n";
  out << "instructions_before=" << instructionsBefore << "\n";
  out << "instructions_after=" << instructionsAfter << "\n";
  for (const IrOptimizationPassReport &run : runs) {
    out << "round " << run.round << " " << run.name << ": " << run.instructionsBefore << " -> "
        << run.instructionsAfter << (run.changed ? " changed" : " unchanged");
    if (includeTimings) {
      out << " time_us=" << run.microseconds;
    }
    out << "\n";
  }
  for (const std::string &note : loweringNotes) {
    out << "lowering: " << note << "\n";
  }
  return out.str();
}

bool optimizeIrModuleWithPasses(IrModule &module,
                                const std::vector<IrOptimizationPass> &registry,
                                const OptimizationOptions &options,
                                IrValidationTarget target,
                                IrOptimizationReport &report,
                                std::string &error,
                                std::optional<SsaModule> *ssa) {
  if (ssa != nullptr) {
    ssa->reset();
  }
  // The lowering's notes come before the passes run; keep them.
  std::vector<std::string> loweringNotes = std::move(report.loweringNotes);
  report = {};
  report.loweringNotes = std::move(loweringNotes);
  report.level = options.level;
  report.instructionsBefore = countInstructions(module);
  report.instructionsAfter = report.instructionsBefore;

  std::vector<size_t> selected;
  if (!selectIrOptimizationPasses(registry, options, target, selected, error)) {
    return false;
  }
  for (const size_t index : selected) {
    report.selectedPasses.emplace_back(registry[index].info.name);
  }

  const IrPassContext context{target};
  IrSsaSession ssaSession;
  for (uint32_t round = 1; round <= MaxRounds && !selected.empty(); ++round) {
    bool roundChanged = false;
    for (const size_t index : selected) {
      const IrOptimizationPass &pass = registry[index];
      IrOptimizationPassReport run;
      run.name = std::string(pass.info.name);
      run.round = round;
      run.instructionsBefore = countInstructions(module);
      const auto started = std::chrono::steady_clock::now();
      bool changed = false;
      std::string passError;
      bool ok = false;
      bool ranOnSsa = false;
      if (pass.runSsa != nullptr || pass.runSsaModule != nullptr) {
        const IrSsaSession::Outcome outcome =
            ssaSession.run(module, pass, context, options.verifyEachPass, changed, passError);
        ranOnSsa = outcome != IrSsaSession::Outcome::Unsupported;
        ok = outcome == IrSsaSession::Outcome::Ran;
      }
      if (!ranOnSsa) {
        // Only IR that is not valid PSIR does not convert; the optimizer leaves such a module to the validator.
        ok = pass.run == nullptr || pass.run(module, context, changed, passError);
        if (changed) {
          ssaSession.invalidate();
        }
      }
      run.microseconds =
          static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                    std::chrono::steady_clock::now() - started)
                                    .count());
      run.instructionsAfter = countInstructions(module);
      run.changed = changed;
      report.runs.push_back(run);
      report.instructionsAfter = run.instructionsAfter;
      if (!ok) {
        error = "optimization pass " + run.name + " failed: " + passError;
        return false;
      }
      if (changed) {
        roundChanged = true;
        if (options.verifyEachPass) {
          std::string verifyError;
          if (!verifyIrModuleForOptimization(module, target, verifyError)) {
            error = "optimization pass " + run.name + " produced invalid IR: " + verifyError;
            return false;
          }
        }
      }
    }
    if (!roundChanged) {
      break;
    }
  }
  if (ssa != nullptr) {
    ssaSession.release(*ssa);
  }
  return true;
}

bool optimizeIrModule(IrModule &module,
                      const OptimizationOptions &options,
                      IrValidationTarget target,
                      IrOptimizationReport &report,
                      std::string &error,
                      std::optional<SsaModule> *ssa) {
  return optimizeIrModuleWithPasses(
      module, irOptimizationPasses(), options, target, report, error, ssa);
}

bool optimizeSsaModuleWithPasses(SsaModule &module,
                                 const std::vector<IrOptimizationPass> &registry,
                                 const OptimizationOptions &options,
                                 IrValidationTarget target,
                                 IrOptimizationReport &report,
                                 std::string &error) {
  std::vector<std::string> loweringNotes = std::move(report.loweringNotes);
  report = {};
  report.loweringNotes = std::move(loweringNotes);
  report.level = options.level;
  report.instructionsBefore = countInstructions(module);
  report.instructionsAfter = report.instructionsBefore;

  std::vector<size_t> selected;
  if (!selectIrOptimizationPasses(registry, options, target, selected, error)) {
    return false;
  }
  for (const size_t index : selected) {
    report.selectedPasses.emplace_back(registry[index].info.name);
  }

  const IrPassContext context{target};
  IrSsaSession ssaSession(module);
  for (uint32_t round = 1; round <= MaxRounds && !selected.empty(); ++round) {
    bool roundChanged = false;
    for (const size_t index : selected) {
      const IrOptimizationPass &pass = registry[index];
      IrOptimizationPassReport run;
      run.name = std::string(pass.info.name);
      run.round = round;
      run.instructionsBefore = countInstructions(module);
      const auto started = std::chrono::steady_clock::now();
      bool changed = false;
      std::string passError;
      const IrSsaSession::Outcome outcome =
          ssaSession.run(pass, context, options.verifyEachPass, changed, passError);
      const bool ok = outcome != IrSsaSession::Outcome::Failed;
      run.microseconds =
          static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                    std::chrono::steady_clock::now() - started)
                                    .count());
      run.instructionsAfter = countInstructions(module);
      run.changed = changed;
      report.runs.push_back(run);
      report.instructionsAfter = run.instructionsAfter;
      if (!ok) {
        error = "optimization pass " + run.name + " failed: " + passError;
        return false;
      }
      if (changed) {
        roundChanged = true;
      }
    }
    if (!roundChanged) {
      break;
    }
  }
  return true;
}

bool optimizeSsaModule(SsaModule &module,
                       const OptimizationOptions &options,
                       IrValidationTarget target,
                       IrOptimizationReport &report,
                       std::string &error) {
  return optimizeSsaModuleWithPasses(
      module, irOptimizationPasses(), options, target, report, error);
}

} // namespace primec
