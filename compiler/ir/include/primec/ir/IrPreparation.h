#pragma once

#include "primec/ast/Ast.h"
#include "primec/support/Diagnostics.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrOptimizer.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/ir/IrValidation.h"
#include "primec/support/Options.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace primec {

struct ExpandedSource;
struct HirModule;

enum class IrPreparationPhaseOwnership {
  CompilePipelineAstAndSemanticProduct,
  IrPreparationLoweredIr,
  IrPreparationValidatedIr,
  IrPreparationInlinedIr,
  IrPreparationOptimizedIr,
  CompilerAstStorage,
};

enum class IrPreparationPhaseAction {
  ValidatesOnly,
  CreatesOutput,
  MutatesOutput,
  ReleasesInputStorage,
};

struct IrPreparationPhaseManifestEntry {
  std::string_view name;
  IrPreparationPhaseOwnership inputOwnership =
      IrPreparationPhaseOwnership::CompilePipelineAstAndSemanticProduct;
  IrPreparationPhaseOwnership outputOwnership =
      IrPreparationPhaseOwnership::IrPreparationLoweredIr;
  IrPreparationPhaseAction action = IrPreparationPhaseAction::ValidatesOnly;
  bool optional = false;
  std::string_view requiredInputs;
  std::string_view invalidationNotes;
  std::string_view consumerNotes;
};

enum class IrPreparationFailureStage {
  None,
  Lowering,
  Validation,
  Inlining,
  Optimization,
};

struct IrPreparationFailure {
  IrPreparationFailureStage stage = IrPreparationFailureStage::None;
  std::string message;
  DiagnosticSinkReport diagnosticInfo;
};

const std::vector<IrPreparationPhaseManifestEntry> &irPreparationPhaseManifest();

// The `--library` link step (the driver's linkProgramLibraries): merges the code of the libraries of
// `options.libraryPaths` into the lowered module. A caller that can be given libraries passes it; preparation
// fails when `options.libraryPaths` is not empty and none was supplied.
using IrLibraryLinkFn = bool (*)(IrModule &module,
                                 const Options &options,
                                 const ExpandedSource *source,
                                 std::string &error);

// Prepares `ir` (lowered, linked, validated, inlined, optimized). When `ssa` is given and the module converts to SSA,
// the optimizer runs directly on `*ssa` via `optimizeSsaModule` with no per-pass PSIR writebacks; `ir` stays at the
// validated pre-optimization PSIR unless `options.optimization.report` is set, so callers that need optimized PSIR
// convert `*ssa` lazily via `convertSsaToPsir`. When no pass runs or conversion fails, `*ssa` stays empty and `ir`
// holds the final PSIR.
bool prepareIrModule(Program &program,
                     const SemanticProgram *semanticProgram,
                     const Options &options,
                     IrValidationTarget validationTarget,
                     IrModule &ir,
                     IrPreparationFailure &failure,
                     const ExpandedSource *expandedSource = nullptr,
                     IrOptimizationReport *optimizationReport = nullptr,
                     IrLibraryLinkFn linkLibraries = nullptr,
                     const HirModule *hirModule = nullptr,
                     std::optional<SsaModule> *ssa = nullptr);

} // namespace primec
