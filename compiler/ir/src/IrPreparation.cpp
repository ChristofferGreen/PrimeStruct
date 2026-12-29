#include "primec/ir/IrPreparation.h"

#include "primec/ast/AstMemory.h"
#include "primec/support/InternalError.h"
#include "primec/ir/IrBackendCapabilities.h"
#include "primec/ir/IrIndirectCallExpansion.h"
#include "primec/ir/IrInliner.h"
#include "primec/hir/HirLowerer.h"
#include "primec/ir/IrLowerer.h"
#include "primec/ir/IrSemanticProductValidation.h"
#include "primec/ir/IrValidation.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaInlineLink.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include "primec/support/BenchmarkSink.h"

namespace primec {
namespace {

uint64_t countPsirInstructions(const IrModule &module) {
  uint64_t total = 0;
  for (const IrFunction &function : module.functions) {
    total += function.instructions.size();
  }
  return total;
}

void emitPostIrPreparationAstHeapEstimate(const Program &program) {
  if (std::getenv("PRIMEC_BENCHMARK_COMPILE_AST_HEAP_ESTIMATE") == nullptr) {
    return;
  }

  const ProgramHeapEstimateStats stats = estimateProgramHeap(program);
  std::ostringstream line;
  line << "[benchmark-ast-heap-estimate] "
            << "{\"stage\":\"post-ir-preparation-release\""
            << ",\"definitions\":" << stats.definitions
            << ",\"executions\":" << stats.executions
            << ",\"exprs\":" << stats.exprs
            << ",\"transforms\":" << stats.transforms
            << ",\"strings\":" << stats.strings
            << ",\"dynamic_bytes\":" << stats.dynamicBytes
            << "}";
  primec::support::emitBenchmarkLine(line.str());
}

bool validateRuntimeReflectionBackendSupport(const SemanticProgram &semanticProgram,
                                             const Options &options,
                                             std::string &error) {
  std::string_view reflectionPath;
  if (!semanticProgramResolvePublishedLowererRuntimeReflectionPath(
          semanticProgram, reflectionPath, error)) {
    error = primec::markInternalCompilerError(error);
    return false;
  }
  if (reflectionPath.empty()) {
    return true;
  }

  const IrBackendCapabilitySupport support =
      queryIrBackendCapabilitySupport(options, IrBackendCapability::RuntimeReflection);
  if (support.supported) {
    return true;
  }

  const std::string targetName =
      support.targetName.empty() ? "selected" : std::string(support.targetName);
  error = "runtime reflection support unavailable for " + targetName + " target: " +
          std::string(reflectionPath);
  return false;
}

} // namespace

const std::vector<IrPreparationPhaseManifestEntry> &irPreparationPhaseManifest() {
  static const std::vector<IrPreparationPhaseManifestEntry> Manifest = {
      {"semantic-product-preflight",
       IrPreparationPhaseOwnership::CompilePipelineAstAndSemanticProduct,
       IrPreparationPhaseOwnership::CompilePipelineAstAndSemanticProduct,
       IrPreparationPhaseAction::ValidatesOnly,
       false,
       "program AST, semantic product pointer, options, backend capability profile, and "
       "validation target",
       "a missing semantic product or unsupported runtime-reflection capability invalidates "
       "IR preparation before lowering; no IR module is owned",
       "prepareIrModule callers and lowerer preflight"},
      {"lower-semantic-product-to-ir",
       IrPreparationPhaseOwnership::CompilePipelineAstAndSemanticProduct,
       IrPreparationPhaseOwnership::IrPreparationLoweredIr,
       IrPreparationPhaseAction::CreatesOutput,
       false,
       "semantic canonical AST bodies, semantic-product facts, entry effects, and validation "
       "target",
       "missing or stale semantic-product facts invalidate lowering and report a Lowering "
       "failure",
       "IR validation, optional inlining, and backend emitters"},
      {"validate-lowered-ir",
       IrPreparationPhaseOwnership::IrPreparationLoweredIr,
       IrPreparationPhaseOwnership::IrPreparationValidatedIr,
       IrPreparationPhaseAction::ValidatesOnly,
       false,
       "lowered IR module and selected IR validation target",
       "validation failure invalidates backend consumers and the optional inline phase",
       "backend emitters and inline-ir-calls when enabled"},
      {"inline-ir-calls",
       IrPreparationPhaseOwnership::IrPreparationValidatedIr,
       IrPreparationPhaseOwnership::IrPreparationInlinedIr,
       IrPreparationPhaseAction::MutatesOutput,
       true,
       "validated IR module and Options::inlineIrCalls",
       "inlining mutates the IR module and invalidates the prior validation result",
       "validate-inlined-ir"},
      {"validate-inlined-ir",
       IrPreparationPhaseOwnership::IrPreparationInlinedIr,
       IrPreparationPhaseOwnership::IrPreparationValidatedIr,
       IrPreparationPhaseAction::ValidatesOnly,
       true,
       "inlined IR module and selected IR validation target",
       "failure keeps inlined IR from reaching backend consumers",
       "backend emitters after inline-ir-calls"},
      {"optimize-ir",
       IrPreparationPhaseOwnership::IrPreparationValidatedIr,
       IrPreparationPhaseOwnership::IrPreparationOptimizedIr,
       IrPreparationPhaseAction::MutatesOutput,
       true,
       "validated IR module, Options::optimization (level and pass lists), and the "
       "validation target",
       "optimization mutates the IR module and invalidates the prior validation result; "
       "unknown pass names fail this phase",
       "validate-optimized-ir"},
      {"validate-optimized-ir",
       IrPreparationPhaseOwnership::IrPreparationOptimizedIr,
       IrPreparationPhaseOwnership::IrPreparationValidatedIr,
       IrPreparationPhaseAction::ValidatesOnly,
       true,
       "optimized IR module and selected IR validation target",
       "failure keeps optimized IR from reaching backend consumers",
       "backend emitters after optimize-ir"},
      {"release-lowered-ast-bodies",
       IrPreparationPhaseOwnership::CompilerAstStorage,
       IrPreparationPhaseOwnership::IrPreparationValidatedIr,
       IrPreparationPhaseAction::ReleasesInputStorage,
       false,
       "validated IR module and lowered AST body storage",
       "releases lowered AST bodies after IR preparation; downstream consumers must use IR, "
       "semantic product facts, and source maps",
       "heap benchmarking, CLI/backend output, and VM/native/IR emit paths"},
  };
  return Manifest;
}

bool prepareIrModule(Program &program,
                     const SemanticProgram *semanticProgram,
                     const Options &options,
                     IrValidationTarget validationTarget,
                     IrModule &ir,
                     IrPreparationFailure &failure,
                     const ExpandedSource *expandedSource,
                     IrOptimizationReport *optimizationReport,
                     IrLibraryLinkFn linkLibraries,
                     const HirModule *hirModule,
                     std::optional<SsaModule> *ssa) {
  failure = {};
  if (ssa != nullptr) {
    ssa->reset();
  }
  std::string error;
  DiagnosticSink diagnosticSink(&failure.diagnosticInfo);
  diagnosticSink.reset();

  if (semanticProgram == nullptr) {
    failure.stage = IrPreparationFailureStage::Lowering;
    failure.message = "semantic product is required for IR preparation";
    diagnosticSink.setSummary(failure.message);
    return false;
  }
  if (!validateRuntimeReflectionBackendSupport(*semanticProgram, options, error)) {
    failure.stage = IrPreparationFailureStage::Lowering;
    failure.message = std::move(error);
    diagnosticSink.setSummary(failure.message);
    return false;
  }

  // The lowerer reads every published fact from the HIR. A caller that has none (a build without a semantic-product
  // config, a unit test) gets one built from the product here.
  HirModule ownedHirModule;
  if (hirModule == nullptr) {
    if (!lowerAstToHir(program, *semanticProgram, ownedHirModule, error)) {
      failure.stage = IrPreparationFailureStage::Lowering;
      failure.message = std::move(error);
      diagnosticSink.setSummary(failure.message);
      return false;
    }
    hirModule = &ownedHirModule;
  }
  if (!validateSemanticProductForLowering(
          program, *semanticProgram, *hirModule, options.entryPath, error)) {
    failure.stage = IrPreparationFailureStage::Lowering;
    failure.message = std::move(error);
    diagnosticSink.setSummary(failure.message);
    return false;
  }

  IrLowerer lowerer;
  if (!lowerer.lower(*hirModule,
                     options.entryPath,
                     options.defaultEffects,
                     options.entryDefaultEffects,
                     ir,
                     error,
                     &failure.diagnosticInfo,
                     validationTarget,
                     expandedSource,
                     optimizationReport != nullptr ? &optimizationReport->loweringNotes : nullptr,
                     nullptr,
                     options.wantsUserSourceColumns(),
                     false,
                     options.cLayoutStructs)) {
    failure.stage = IrPreparationFailureStage::Lowering;
    failure.message = std::move(error);
    return false;
  }

  // `--library`: the program and the code of its libraries become one module before anything validates or optimizes it.
  if (!options.libraryPaths.empty() &&
      (linkLibraries == nullptr || !linkLibraries(ir, options, expandedSource, error))) {
    if (linkLibraries == nullptr) {
      error = "no library link step was supplied for --library";
    }
    failure.stage = IrPreparationFailureStage::Lowering;
    failure.message = std::move(error);
    diagnosticSink.setSummary(failure.message);
    return false;
  }

  // x86_64 native does not run the function address opcodes yet and takes the linked module through their expansion;
  // the other targets that lack them (GLSL) refuse the module in validation.
  if (validationTarget == IrValidationTarget::Native && !irTargetRunsIndirectCalls(validationTarget)) {
    expandIndirectCalls(ir);
  }

  if (!validateIrModule(ir, validationTarget, error)) {
    failure.stage = IrPreparationFailureStage::Validation;
    failure.message = std::move(error);
    diagnosticSink.setSummary(failure.message);
    return false;
  }

  SsaModule preparedSsa;
  bool hasPreparedSsa = false;
  if (options.inlineIrCalls) {
    if (ssa != nullptr) {
      std::string convertError;
      if (convertPsirToSsa(ir, preparedSsa, convertError, nullptr, {true})) {
        hasPreparedSsa = true;
        if (!inlineSsaModuleCalls(preparedSsa, error)) {
          failure.stage = IrPreparationFailureStage::Inlining;
          failure.message = std::move(error);
          diagnosticSink.setSummary(failure.message);
          return false;
        }
        if (!verifySsaModule(preparedSsa, error)) {
          failure.stage = IrPreparationFailureStage::Validation;
          failure.message = std::move(error);
          diagnosticSink.setSummary(failure.message);
          return false;
        }
      }
    }
    if (!hasPreparedSsa) {
      if (!inlineIrModuleCalls(ir, error)) {
        failure.stage = IrPreparationFailureStage::Inlining;
        failure.message = std::move(error);
        diagnosticSink.setSummary(failure.message);
        return false;
      }
      if (!validateIrModule(ir, validationTarget, error)) {
        failure.stage = IrPreparationFailureStage::Validation;
        failure.message = std::move(error);
        diagnosticSink.setSummary(failure.message);
        return false;
      }
    }
  }

  // Run the phase when passes are selected, or when the caller asked for a
  // report (so it describes this run even if no pass applies). Only a module a
  // pass could have changed needs re-validating.
  const bool runOptimization = optimizationReport != nullptr ||
                               !irOptimizationIsNoOp(options.optimization, validationTarget);
  if (runOptimization) {
    IrOptimizationReport localReport;
    IrOptimizationReport &report =
        optimizationReport != nullptr ? *optimizationReport : localReport;
    bool ranDirectSsa = false;
    if (ssa != nullptr && !irOptimizationIsNoOp(options.optimization, validationTarget)) {
      ssa->reset();
      SsaModule ssaModule;
      std::string convertError;
      const bool ready = hasPreparedSsa
                             ? (ssaModule = std::move(preparedSsa), hasPreparedSsa = false, true)
                             : convertPsirToSsa(ir, ssaModule, convertError, nullptr, {true});
      if (ready) {
        ranDirectSsa = true;
        const uint64_t psirBefore = options.optimization.report ? countPsirInstructions(ir) : 0;
        if (!optimizeSsaModule(ssaModule, options.optimization, validationTarget, report, error)) {
          failure.stage = IrPreparationFailureStage::Optimization;
          failure.message = std::move(error);
          diagnosticSink.setSummary(failure.message);
          return false;
        }
        if (options.optimization.report) {
          if (!convertSsaToPsir(ssaModule, ir, error)) {
            failure.stage = IrPreparationFailureStage::Optimization;
            failure.message = std::move(error);
            diagnosticSink.setSummary(failure.message);
            return false;
          }
          report.instructionsBefore = psirBefore;
          report.instructionsAfter = countPsirInstructions(ir);
          if (!report.selectedPasses.empty() && !validateIrModule(ir, validationTarget, error)) {
            failure.stage = IrPreparationFailureStage::Validation;
            failure.message = std::move(error);
            diagnosticSink.setSummary(failure.message);
            return false;
          }
        }
        *ssa = std::move(ssaModule);
      }
    }
    if (!ranDirectSsa) {
      if (hasPreparedSsa) {
        if (!convertSsaToPsir(preparedSsa, ir, error) ||
            !validateIrModule(ir, validationTarget, error)) {
          failure.stage = IrPreparationFailureStage::Validation;
          failure.message = std::move(error);
          diagnosticSink.setSummary(failure.message);
          return false;
        }
        hasPreparedSsa = false;
      }
      if (!optimizeIrModule(ir, options.optimization, validationTarget, report, error, ssa)) {
        failure.stage = IrPreparationFailureStage::Optimization;
        failure.message = std::move(error);
        diagnosticSink.setSummary(failure.message);
        return false;
      }
      if (!report.selectedPasses.empty() && !validateIrModule(ir, validationTarget, error)) {
        failure.stage = IrPreparationFailureStage::Validation;
        failure.message = std::move(error);
        diagnosticSink.setSummary(failure.message);
        return false;
      }
    }
  } else if (hasPreparedSsa) {
    if (!convertSsaToPsir(preparedSsa, ir, error) ||
        !validateIrModule(ir, validationTarget, error)) {
      failure.stage = IrPreparationFailureStage::Validation;
      failure.message = std::move(error);
      diagnosticSink.setSummary(failure.message);
      return false;
    }
    if (ssa != nullptr) {
      *ssa = std::move(preparedSsa);
    }
  }

  releaseLoweredAstBodies(program);
  emitPostIrPreparationAstHeapEstimate(program);

  return true;
}

} // namespace primec
