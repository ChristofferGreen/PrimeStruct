#pragma once

#include "primec/ast/Ast.h"
#include "primec/hir/Hir.h"
#include "primec/support/Diagnostics.h"
#include "primec/frontend/ExpandedSource.h"
#include "primec/support/Options.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/semantics/Semantics.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <variant>
#include <vector>

namespace primec {

enum class CompilePipelineErrorStage {
  None,
  Import,
  Transform,
  Parse,
  UnsupportedDumpStage,
  DumpDefinition,
  Semantic,
};

using CompilePipelineDiagnosticInfo = DiagnosticSinkReport;

enum class CompilePipelineSemanticProductDecision {
  RequireForConsumingPath,
  SkipForAstSemanticDump,
  SkipForNonConsumingPath,
  ForcedOnForBenchmark,
  ForcedOffForBenchmark,
};

struct CompilePipelineFailure {
  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  std::string message;
  CompilePipelineDiagnosticInfo diagnosticInfo;
};

struct CompilePipelineBenchmarkConfig {
  std::optional<bool> forceSemanticProduct;
  bool semanticNoFactEmission = false;
  bool semanticFactFamiliesSpecified = false;
  std::vector<std::string> semanticFactFamilies;
  bool semanticTwoChunkDefinitionValidation = false;
  std::optional<uint32_t> semanticDefinitionValidationWorkerCount;
  bool semanticPhaseCounters = false;
  bool semanticAllocationCounters = false;
  bool semanticRssCheckpoints = false;
  bool semanticDisableMethodTargetMemoization = false;
  bool semanticGraphLocalAutoLegacyKeyShadow = false;
  bool semanticGraphLocalAutoLegacySideChannelShadow = false;
  bool semanticDisableGraphLocalAutoDependencyScratchPmr = false;
};

struct CompilePipelineSourceCache;

std::shared_ptr<CompilePipelineSourceCache> makeCompilePipelineSourceCache();

struct CompilePipelineRunConfig {
  bool skipSemanticProductForNonConsumingPath = false;
  bool skipOutlineEmit = false;
  const CompilePipelineBenchmarkConfig *benchmark = nullptr;
  std::shared_ptr<CompilePipelineSourceCache> sourceCache;
  // Optional hook run after parsing and before semantic validation.
  // If `rejectBeforeSemantics` is set to true, the round returns false without running semantics.
  // If `onlyValidateOut` is non-empty, semantic validation only validates those definition paths.
  std::function<void(const Program &parsed,
                     bool &rejectBeforeSemantics,
                     std::unordered_set<std::string> &onlyValidateOut)>
      preSemanticHook;
  // Optional raise-lint snapshot hooks forwarded to CompileContext.
  void *capturePostMonomorphDefs = nullptr;
  const void *basePostMonomorphDefs = nullptr;
};

struct CompilePipelineOutput {
  Program program;
  // `--emit=interface|symbols|lib` only: the definitions as parsed, before semantic validation replaces each generic by
  // its instances. The interface prints the generics from here.
  std::vector<Definition> parsedDefinitions;
  SemanticProgram semanticProgram;
  bool hasSemanticProgram = false;
  HirModule hirModule;
  bool hasHirModule = false;
  CompilePipelineSemanticProductDecision semanticProductDecision =
      CompilePipelineSemanticProductDecision::RequireForConsumingPath;
  bool semanticProductRequested = false;
  bool semanticProductBuilt = false;
  SemanticPhaseCounters semanticPhaseCounters;
  bool hasSemanticPhaseCounters = false;
  ExpandedSource expandedSource;
  // Whether the program as parsed has a definition at `Options::entryPath` (a module, which the outline and interface
  // emits give a stub entry, has none).
  bool programHasEntry = false;
  std::string filteredSource;
  std::string dumpOutput;
  bool hasDumpOutput = false;
  CompilePipelineFailure failure;
  bool hasFailure = false;
  // How many times the program went through import, parse and validation (see runCompilePipeline), and how many
  // times it was imported and parsed again before a validation to take operator helpers.
  uint32_t pipelineRounds = 0;
  uint32_t pipelineRestarts = 0;
};

struct CompilePipelineSuccessResult {
  CompilePipelineOutput output;
};

struct CompilePipelineFailureResult {
  Program program;
  SemanticProgram semanticProgram;
  bool hasSemanticProgram = false;
  HirModule hirModule;
  bool hasHirModule = false;
  CompilePipelineSemanticProductDecision semanticProductDecision =
      CompilePipelineSemanticProductDecision::RequireForConsumingPath;
  bool semanticProductRequested = false;
  bool semanticProductBuilt = false;
  SemanticPhaseCounters semanticPhaseCounters;
  bool hasSemanticPhaseCounters = false;
  ExpandedSource expandedSource;
  // Whether the program as parsed has a definition at `Options::entryPath` (a module, which the outline and interface
  // emits give a stub entry, has none).
  bool programHasEntry = false;
  std::string filteredSource;
  std::string dumpOutput;
  bool hasDumpOutput = false;
  CompilePipelineFailure failure;
};

using CompilePipelineResult =
    std::variant<CompilePipelineSuccessResult, CompilePipelineFailureResult>;

// The `stdlib` directories addDefaultStdlibInclude considers, in precedence order: each directory of the source and
// its parents, the working directory and its parents, the running executable's directory and its parents, then
// `<executable dir>/../share/primestruct/stdlib` (the install location). The first that exists is used.
std::vector<std::string> stdlibSearchCandidates(const std::string &inputPath);

void addDefaultStdlibInclude(const std::string &inputPath, std::vector<std::string> &importPaths);

bool runCompilePipeline(const Options &options,
                        CompilePipelineOutput &output,
                        CompilePipelineErrorStage &errorStage,
                        std::string &error,
                        CompilePipelineDiagnosticInfo *diagnosticInfo = nullptr);

bool runCompilePipeline(const Options &options,
                        const CompilePipelineRunConfig &runConfig,
                        CompilePipelineOutput &output,
                        CompilePipelineErrorStage &errorStage,
                        std::string &error,
                        CompilePipelineDiagnosticInfo *diagnosticInfo = nullptr);

CompilePipelineResult
runCompilePipelineResult(const Options &options,
                         CompilePipelineErrorStage &errorStage,
                         std::string &error,
                         CompilePipelineDiagnosticInfo *diagnosticInfo = nullptr);

CompilePipelineResult
runCompilePipelineResult(const Options &options,
                         const CompilePipelineRunConfig &runConfig,
                         CompilePipelineErrorStage &errorStage,
                         std::string &error,
                         CompilePipelineDiagnosticInfo *diagnosticInfo = nullptr);

} // namespace primec
