#include "primec/pipeline/CompilePipeline.h"
#include "primec/support/CompileContext.h"
#include "primec/support/ProgressBeat.h"
#include "primec/support/StdlibModuleDemand.h"

#include "primec/frontend/ExpandedSourceBuilder.h"

#include "primec/ast/AstMemory.h"
#include "primec/ast/AstPrinter.h"
#include "primec/frontend/ImportResolver.h"
#include "primec/backend/IrBackendProfiles.h"
#include "primec/ir/IrPrinter.h"
#include "primec/pipeline/DefinitionDump.h"
#include "primec/pipeline/ModuleInterface.h"
#include "primec/pipeline/ProgramOutline.h"
#include "primec/support/EmitKind.h"
#include "primec/frontend/ImportAllowlist.h"
#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/semantics/EffectCeiling.h"
#include "primec/semantics/Semantics.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/semantics/SemanticsBenchmark.h"
#include "primec/support/SourceLocationMapper.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/frontend/StdlibSymbolManifest.h"
#include "primec/support/TextFilterPipeline.h"
#include "primec/support/TransformRules.h"
#include "primec/semantics/TypeResolutionGraph.h"
#include "EmbedFileConstants.h"
#include "OperatorHelperPrediction.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include "primec/pipeline/BuildRunner.h"
#include "primec/support/BenchmarkSink.h"
#include "CompilePipelineInternal.h"
#include "primec/pipeline/EmitDeps.h"
#include "ImportedDeclarations.h"
#include "LibraryUses.h"

namespace primec {
using namespace compile_pipeline_detail;

namespace {

// `stdlib` directories under `base` and each of its parents, nearest first.
void appendStdlibAncestors(const std::filesystem::path &base,
                           std::vector<std::string> &candidates) {
  std::error_code ec;
  std::filesystem::path dir = base;
  if (!std::filesystem::is_directory(dir, ec)) {
    dir = dir.parent_path();
  }
  for (std::filesystem::path current = dir; !current.empty(); current = current.parent_path()) {
    candidates.push_back((current / "stdlib").string());
    if (current == current.root_path()) {
      break;
    }
  }
}

} // namespace

std::vector<std::string> stdlibSearchCandidates(const std::string &inputPath) {
  std::vector<std::string> candidates;
  std::error_code ec;
  // A host that runs the compiler as a child (a bundled app with its own copy of the stdlib) names the folder.
  if (const char *fromHost = std::getenv("PRIMESTRUCT_STDLIB");
      fromHost != nullptr && *fromHost != '\0') {
    candidates.push_back(fromHost);
  }
  if (!inputPath.empty()) {
    std::filesystem::path resolved = std::filesystem::absolute(inputPath, ec);
    if (ec) {
      resolved = std::filesystem::path(inputPath);
    }
    appendStdlibAncestors(resolved, candidates);
  }
  const std::filesystem::path cwd = std::filesystem::current_path(ec);
  if (!ec) {
    appendStdlibAncestors(cwd, candidates);
  }
  // Last resort: the checkout or install the running executable belongs to.
  const std::string self = selfExecutablePath("");
  if (!self.empty()) {
    const std::filesystem::path exeDir = std::filesystem::path(self).parent_path();
    appendStdlibAncestors(exeDir, candidates);
    candidates.push_back((exeDir.parent_path() / "share" / "primestruct" / "stdlib").string());
  }
  return candidates;
}

void addDefaultStdlibInclude(const std::string &inputPath, std::vector<std::string> &importPaths) {
  std::error_code ec;
  for (const std::string &candidateText : stdlibSearchCandidates(inputPath)) {
    const std::filesystem::path candidate(candidateText);
    if (!std::filesystem::exists(candidate, ec) || !std::filesystem::is_directory(candidate, ec)) {
      continue;
    }
    const std::filesystem::path absoluteCandidate = std::filesystem::absolute(candidate, ec);
    const std::string absoluteText = absoluteCandidate.string();
    for (const auto &path : importPaths) {
      const std::filesystem::path existing = std::filesystem::absolute(path, ec);
      if (!ec && std::filesystem::equivalent(existing, absoluteCandidate, ec)) {
        return;
      }
      if (path == absoluteText) {
        return;
      }
    }
    importPaths.push_back(absoluteText);
    return;
  }
}

std::shared_ptr<CompilePipelineSourceCache> makeCompilePipelineSourceCache() {
  return std::make_shared<CompilePipelineSourceCache>();
}

bool runCompilePipeline(const Options &options,
                        CompilePipelineOutput &output,
                        CompilePipelineErrorStage &errorStage,
                        std::string &error,
                        CompilePipelineDiagnosticInfo *diagnosticInfo) {
  CompilePipelineBenchmarkConfig benchmarkConfig;
  const CompilePipelineRunConfig runConfig =
      makeCompilePipelineRunConfigFromOptions(options, benchmarkConfig);
  return runCompilePipeline(options, runConfig, output, errorStage, error, diagnosticInfo);
}

namespace {

CompilePipelineFailureResult
makeCompilePipelineFailureResult(CompilePipelineOutput &&output,
                                 CompilePipelineErrorStage errorStage,
                                 const std::string &error,
                                 const CompilePipelineDiagnosticInfo *diagnosticInfo) {
  CompilePipelineFailureResult result;
  result.program = std::move(output.program);
  result.semanticProgram = std::move(output.semanticProgram);
  result.hasSemanticProgram = output.hasSemanticProgram;
  result.semanticProductDecision = output.semanticProductDecision;
  result.semanticProductRequested = output.semanticProductRequested;
  result.semanticProductBuilt = output.semanticProductBuilt;
  result.semanticPhaseCounters = output.semanticPhaseCounters;
  result.hasSemanticPhaseCounters = output.hasSemanticPhaseCounters;
  result.expandedSource = std::move(output.expandedSource);
  result.filteredSource = std::move(output.filteredSource);
  result.dumpOutput = std::move(output.dumpOutput);
  result.hasDumpOutput = output.hasDumpOutput;
  result.failure = std::move(output.failure);
  if (!output.hasFailure) {
    result.failure.stage = errorStage;
    result.failure.message = error;
    if (diagnosticInfo != nullptr) {
      result.failure.diagnosticInfo = *diagnosticInfo;
    }
  }
  if (result.failure.message.empty()) {
    result.failure.message = error;
  }
  return result;
}

} // namespace

CompilePipelineResult runCompilePipelineResult(const Options &options,
                                               CompilePipelineErrorStage &errorStage,
                                               std::string &error,
                                               CompilePipelineDiagnosticInfo *diagnosticInfo) {
  CompilePipelineBenchmarkConfig benchmarkConfig;
  const CompilePipelineRunConfig runConfig =
      makeCompilePipelineRunConfigFromOptions(options, benchmarkConfig);
  return runCompilePipelineResult(options, runConfig, errorStage, error, diagnosticInfo);
}

CompilePipelineResult runCompilePipelineResult(const Options &options,
                                               const CompilePipelineRunConfig &runConfig,
                                               CompilePipelineErrorStage &errorStage,
                                               std::string &error,
                                               CompilePipelineDiagnosticInfo *diagnosticInfo) {
  CompilePipelineOutput output;
  if (runCompilePipeline(options, runConfig, output, errorStage, error, diagnosticInfo)) {
    if (!options.emitDepsPath.empty() &&
        !writeEmitDepsFile(options.emitDepsPath, output.expandedSource, error)) {
      errorStage = CompilePipelineErrorStage::Import;
      output.failure.stage = errorStage;
      output.failure.message = error;
      output.hasFailure = true;
      return makeCompilePipelineFailureResult(std::move(output), errorStage, error, diagnosticInfo);
    }
    if (!options.emitUsesPath.empty() &&
        !emitLibraryUses(options, output.program, output.expandedSource, error)) {
      errorStage = CompilePipelineErrorStage::Import;
      output.failure.stage = errorStage;
      output.failure.message = error;
      output.hasFailure = true;
      return makeCompilePipelineFailureResult(std::move(output), errorStage, error, diagnosticInfo);
    }
    return CompilePipelineSuccessResult{std::move(output)};
  }
  return makeCompilePipelineFailureResult(std::move(output), errorStage, error, diagnosticInfo);
}

// Adds the helpers of `wanted` the program does not define, and that are not forced yet, to `forcedLazyPaths`.
static bool takeMissingOperatorHelpers(const Program &program,
                                       const std::vector<std::string> &wanted,
                                       std::vector<std::string> &forcedLazyPaths) {
  std::unordered_set<std::string> defined;
  for (const Definition &definition : program.definitions) {
    defined.insert(definition.fullPath);
  }
  bool takesMore = false;
  for (const std::string &path : wanted) {
    if (defined.count(path) == 0 &&
        std::find(forcedLazyPaths.begin(), forcedLazyPaths.end(), path) == forcedLazyPaths.end()) {
      forcedLazyPaths.push_back(path);
      takesMore = true;
    }
  }
  return takesMore;
}

// One compilation of the program. `forcedLazyPaths` are lazily imported stdlib definitions it takes whatever
// the text says (see runCompilePipeline). When the parsed program has operator sites on a math type whose helpers
// are not defined, the round adds them to `forcedLazyPaths`, sets `restart` and returns before validation.
static bool runCompilePipelineRound(const Options &options,
                                    const CompilePipelineRunConfig &runConfig,
                                    std::vector<std::string> &forcedLazyPaths,
                                    std::vector<std::string> &demandedModules,
                                    bool &restart,
                                    CompilePipelineOutput &output,
                                    CompilePipelineErrorStage &errorStage,
                                    std::string &error,
                                    CompilePipelineDiagnosticInfo *diagnosticInfo) {
  // One compilation, one context.
  CompileContext compileContext;
  const CompileContext::Scope compileContextScope(compileContext);
  const StdlibModuleDemandScope moduleDemandScope(demandedModules);
  errorStage = CompilePipelineErrorStage::None;
  output = {};
  error.clear();
  emitProgressBeat("primec: compile start");
  CompilePipelineDiagnosticInfo capturedDiagnosticInfo;
  DiagnosticSink diagnosticSink(&capturedDiagnosticInfo);
  diagnosticSink.reset();
  if (diagnosticInfo != nullptr) {
    *diagnosticInfo = {};
  }
  const bool benchmarkAstHeapEstimate =
      std::getenv("PRIMEC_BENCHMARK_COMPILE_AST_HEAP_ESTIMATE") != nullptr;

  auto failPipeline = [&](CompilePipelineErrorStage stage,
                          const std::string &message,
                          const CompilePipelineDiagnosticInfo &info) -> bool {
    errorStage = stage;
    output.failure.stage = stage;
    output.failure.message = message;
    output.failure.diagnosticInfo = info;
    output.hasFailure = true;
    if (diagnosticInfo != nullptr) {
      *diagnosticInfo = info;
    }
    return false;
  };

  if (const std::string &registryError = stdlibSurfaceRegistryStartupError();
      !registryError.empty()) {
    return failPipeline(CompilePipelineErrorStage::Semantic, registryError, capturedDiagnosticInfo);
  }

  CompilePipelineImportStageState importStage;
  if (!runCompilePipelineImportStage(options,
                                     importStage,
                                     error,
                                     diagnosticSink,
                                     forcedLazyPaths,
                                     runConfig.sourceCache.get())) {
    return failPipeline(CompilePipelineErrorStage::Import, error, capturedDiagnosticInfo);
  }
  output.expandedSource = importStage.expandedSource;

  if (options.allowImport.has_value()) {
    const auto violations = findImportAllowlistViolations(
        importStage.expandedSource, *options.allowImport, options.importPaths);
    if (!violations.empty()) {
      error = violations.front().message;
      SemanticDiagnosticInfo importInfo;
      importInfo.message = error;
      for (const auto &violation : violations) {
        SemanticDiagnosticRecord record;
        record.message = violation.message;
        record.primarySpan.line = violation.line;
        record.primarySpan.column = violation.column;
        record.primarySpan.endLine = violation.line;
        record.primarySpan.endColumn = violation.column;
        record.hasPrimarySpan = violation.line > 0;
        importInfo.records.push_back(std::move(record));
        if (!options.collectDiagnostics) {
          break;
        }
      }
      importInfo.primarySpan = importInfo.records.front().primarySpan;
      importInfo.hasPrimarySpan = importInfo.records.front().hasPrimarySpan;
      mapAndSortDiagnosticReportSpansToSourceUnits(importStage.expandedSource, importInfo);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, importInfo);
    }
  }

  CompilePipelinePreParseStageState preParseStage;
  if (!runCompilePipelineTransformStage(
          options, importStage, preParseStage, error, diagnosticSink)) {
    return failPipeline(CompilePipelineErrorStage::Transform, error, capturedDiagnosticInfo);
  }

  const DumpStage dumpStage = parseDumpStage(options.dumpStage);

  if (dumpStage == DumpStage::PreAst) {
    output.filteredSource = formatTokenTree(preParseStage.tokenTree, importStage.source);
    output.dumpOutput = output.filteredSource;
    output.hasDumpOutput = true;
    return true;
  }
  // The tree only feeds the `pre_ast` dump above; the parser reads the flat tokens.
  releaseTokenTree(preParseStage.tokenTree);

  emitProgressBeat("primec: parse");
  CompilePipelineParsedProgramStageState parsedStage;
  if (!runCompilePipelineParseStage(
          options, importStage.expandedSource, preParseStage, parsedStage, error, diagnosticSink)) {
    return failPipeline(CompilePipelineErrorStage::Parse, error, capturedDiagnosticInfo);
  }
  output.program = std::move(parsedStage.program);
  if (!embedFileConstants(
          output.program, importStage.expandedSource, output.expandedSource.embeddedFiles, error)) {
    diagnosticSink.setSummary(error);
    return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
  }
  if (!checkImportedDeclarationSites(output.program, importStage.expandedSource, error) ||
      !checkProgramDefinesNoOwnedPath(
          output.program, importStage.expandedSource, importStage.libraryRoots, error)) {
    diagnosticSink.setSummary(error);
    return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
  }

  // --emit=interface and --emit=symbols print a module, which has no entry point.
  const bool interfaceEmit =
      dumpStage == DumpStage::None && isPrimecInterfaceEmitKind(options.emitKind);
  const bool programHasEntry = std::any_of(
      output.program.definitions.begin(),
      output.program.definitions.end(),
      [&](const Definition &definition) { return definition.fullPath == options.entryPath; });
  output.programHasEntry = programHasEntry;
  if (interfaceEmit && !addInterfaceEntryStub(output.program, options.entryPath, error)) {
    diagnosticSink.setSummary(error);
    return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
  }
  // `--prove` reads the program as parsed: the contracts, quantifiers and loop invariants that validation erases.
  if (interfaceEmit || options.runProve) {
    output.parsedDefinitions = output.program.definitions;
  }

  if (benchmarkAstHeapEstimate) {
    emitProgramHeapEstimate(output.program, "post-parse-pre-semantics");
  }

  // ir-lowered, ir-optimized and inline-report dump the lowered IrModule, which needs the full
  // pipeline; the CLI prints it after IR preparation.
  if (dumpStage != DumpStage::None && dumpStage != DumpStage::AstSemantic &&
      dumpStage != DumpStage::SemanticProduct && dumpStage != DumpStage::Hir &&
      dumpStage != DumpStage::TypeGraph && dumpStage != DumpStage::IrLowered &&
      dumpStage != DumpStage::IrOptimized && dumpStage != DumpStage::InlineReport) {
    if (dumpStage == DumpStage::Ast) {
      AstPrinter printer;
      output.dumpOutput = printer.print(output.program);
      output.hasDumpOutput = true;
      return true;
    }
    if (dumpStage == DumpStage::Ir) {
      IrPrinter printer;
      output.dumpOutput = printer.print(output.program);
      output.hasDumpOutput = true;
      return true;
    }
    error = options.dumpStage;
    diagnosticSink.setSummary(error);
    return failPipeline(
        CompilePipelineErrorStage::UnsupportedDumpStage, error, capturedDiagnosticInfo);
  }

  if (!options.semanticTransformRules.empty()) {
    applySemanticTransformRules(output.program, options.semanticTransformRules);
  }

  if (dumpStage == DumpStage::TypeGraph) {
    semantics::TypeResolutionGraph graph;
    if (!semantics::buildTypeResolutionGraphForProgram(
            output.program, options.entryPath, options.semanticTransforms, error, graph)) {
      diagnosticSink.setSummary(error);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
    }
    output.dumpOutput = semantics::formatTypeResolutionGraph(graph);
    output.hasDumpOutput = true;
    return true;
  }

  // The helpers of the operator sites the parse shows are taken before validation, so a program with an operator on
  // a math type is validated once; a site the scan cannot type is found by the validator (see runCompilePipeline).
  if (lazyStdlibImportsEnabled(options) &&
      takeMissingOperatorHelpers(
          output.program, predictOperatorRewriteDemand(output.program), forcedLazyPaths)) {
    restart = true;
    return true;
  }

  std::unordered_set<std::string> onlyValidateDefs;
  compileContext.capturePostMonomorphDefs = runConfig.capturePostMonomorphDefs;
  compileContext.basePostMonomorphDefs = runConfig.basePostMonomorphDefs;
  if (runConfig.preSemanticHook) {
    bool rejectBeforeSemantics = false;
    runConfig.preSemanticHook(output.program, rejectBeforeSemantics, onlyValidateDefs);
    if (rejectBeforeSemantics) {
      return failPipeline(
          CompilePipelineErrorStage::Semantic, "rejected before semantics", capturedDiagnosticInfo);
    }
    if (!onlyValidateDefs.empty()) {
      compileContext.onlyValidateDefinitions = &onlyValidateDefs;
    }
  }

  if (options.allowEffects.has_value()) {
    const auto violations = findEffectCeilingViolations(
        output.program,
        options.entryPath,
        *options.allowEffects,
        options.defaultEffects,
        options.entryDefaultEffects,
        [&](int line, int column) {
          const auto location = mapExpandedSourceLocation(importStage.expandedSource, line, column);
          return location.has_value() && location->unitKind == SourceUnitKind::Stdlib;
        });
    if (!violations.empty()) {
      error = violations.front().message;
      SemanticDiagnosticInfo ceilingInfo;
      ceilingInfo.message = error;
      for (const auto &violation : violations) {
        SemanticDiagnosticRecord record;
        record.message = violation.message;
        record.primarySpan.line = violation.line;
        record.primarySpan.column = violation.column;
        record.primarySpan.endLine = violation.line;
        record.primarySpan.endColumn = violation.column;
        record.hasPrimarySpan = violation.line > 0;
        ceilingInfo.records.push_back(std::move(record));
        if (!options.collectDiagnostics) {
          break;
        }
      }
      ceilingInfo.primarySpan = ceilingInfo.records.front().primarySpan;
      ceilingInfo.hasPrimarySpan = ceilingInfo.records.front().hasPrimarySpan;
      mapAndSortDiagnosticReportSpansToSourceUnits(importStage.expandedSource, ceilingInfo);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, ceilingInfo);
    }
  }

  Semantics semantics;
  SemanticDiagnosticInfo semanticDiagnosticInfo;
  SemanticProgram semanticProgram;
  const CompilePipelineSemanticProductDecision semanticProductDecision =
      decideSemanticProductDecision(dumpStage, runConfig);
  const bool needsSemanticProduct = semanticProductDecisionRequestsBuild(semanticProductDecision);
  const CompilePipelineBenchmarkConfig *benchmarkConfig = runConfig.benchmark;
  SemanticProductBuildConfig semanticProductBuildConfig;
  const SemanticProductBuildConfig *semanticProductBuildConfigPtr = nullptr;
  if (benchmarkConfig != nullptr &&
      (benchmarkConfig->semanticNoFactEmission || benchmarkConfig->semanticFactFamiliesSpecified)) {
    semanticProductBuildConfig.disableAllCollectors = benchmarkConfig->semanticNoFactEmission;
    semanticProductBuildConfig.collectorAllowlistSpecified =
        benchmarkConfig->semanticFactFamiliesSpecified;
    semanticProductBuildConfig.collectorAllowlist = benchmarkConfig->semanticFactFamilies;
    for (const auto &collectorFamily : semanticProductBuildConfig.collectorAllowlist) {
      if (!isKnownSemanticCollectorFamily(collectorFamily)) {
        error = "unknown benchmark semantic collector family: " + collectorFamily;
        diagnosticSink.setSummary(error);
        return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
      }
    }
    semanticProductBuildConfigPtr = &semanticProductBuildConfig;
  }
  const uint32_t benchmarkSemanticDefinitionValidationWorkerCount =
      semanticDefinitionValidationWorkerCount(benchmarkConfig);
  SemanticPhaseCounters benchmarkSemanticPhaseCounters;
  const bool benchmarkSemanticCountersRequested =
      semanticBenchmarkCountersRequested(benchmarkConfig);
  SemanticPhaseCounters *benchmarkSemanticPhaseCountersPtr =
      benchmarkSemanticCountersRequested ? &benchmarkSemanticPhaseCounters : nullptr;
  const bool benchmarkSemanticConfigRequested = semanticBenchmarkValidationConfigRequested(
      benchmarkConfig, benchmarkSemanticDefinitionValidationWorkerCount);
  output.semanticProductDecision = semanticProductDecision;
  output.semanticProductRequested = needsSemanticProduct;
  bool semanticValidationOk = false;
  emitProgressBeat("primec: semantics");
  if (benchmarkSemanticConfigRequested || benchmarkSemanticCountersRequested) {
    SemanticValidationBenchmarkConfig benchmarkConfig;
    benchmarkConfig.definitionValidationWorkerCount =
        benchmarkSemanticDefinitionValidationWorkerCount;
    benchmarkConfig.disableMethodTargetMemoization =
        runConfig.benchmark->semanticDisableMethodTargetMemoization;
    benchmarkConfig.graphLocalAutoLegacyKeyShadow =
        runConfig.benchmark->semanticGraphLocalAutoLegacyKeyShadow;
    benchmarkConfig.graphLocalAutoLegacySideChannelShadow =
        runConfig.benchmark->semanticGraphLocalAutoLegacySideChannelShadow;
    benchmarkConfig.disableGraphLocalAutoDependencyScratchPmr =
        runConfig.benchmark->semanticDisableGraphLocalAutoDependencyScratchPmr;

    SemanticValidationBenchmarkObserver benchmarkObserver;
    benchmarkObserver.phaseCounters = benchmarkSemanticPhaseCountersPtr;
    benchmarkObserver.allocationCountersEnabled = runConfig.benchmark->semanticAllocationCounters;
    benchmarkObserver.rssCheckpointsEnabled = runConfig.benchmark->semanticRssCheckpoints;

    semanticValidationOk =
        validateSemanticsForBenchmark(output.program,
                                      options.entryPath,
                                      error,
                                      options.defaultEffects,
                                      options.entryDefaultEffects,
                                      options.semanticTransforms,
                                      &semanticDiagnosticInfo,
                                      options.collectDiagnostics,
                                      needsSemanticProduct ? &semanticProgram : nullptr,
                                      semanticProductBuildConfigPtr,
                                      benchmarkConfig,
                                      benchmarkObserver,
                                      &importStage.lazyStdlibModuleKeys);
  } else {
    semanticValidationOk = semantics.validate(output.program,
                                              options.entryPath,
                                              error,
                                              options.defaultEffects,
                                              options.entryDefaultEffects,
                                              options.semanticTransforms,
                                              &semanticDiagnosticInfo,
                                              options.collectDiagnostics,
                                              needsSemanticProduct ? &semanticProgram : nullptr,
                                              semanticProductBuildConfigPtr,
                                              &importStage.lazyStdlibModuleKeys);
  }
  if (!semanticValidationOk) {
    // A target/graphics-backend mismatch (e.g. glsl target without runtime
    // substrate) takes priority over any semantic failure below, including
    // the TODO-5228 lazy-import rewrite: it depends only on program.imports
    // (populated straight from parsing) and would fail regardless of
    // whether anything in the imported module resolves. Without this,
    // lazy stdlib import expansion could leave a wildcard-imported,
    // never-used graphics module with zero spliced definitions, semantic
    // validation would fail with "unknown import path" first, and the
    // target mismatch's more specific, actionable diagnostic would never
    // surface - masked by a confusing downstream error the target-support
    // check exists specifically to preempt.
    if (!validateGraphicsBackendSupport(output.program, options, error, &capturedDiagnosticInfo)) {
      return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
    }
    // TODO-5228: the closure-scan heuristic that decides which manifested
    // symbols to splice in is purely syntactic (a whole-word name scan),
    // so it can miss a symbol the program actually needed. When that
    // happens, nothing from the lazily-imported module ends up in the
    // compiled buffer, and the pre-existing "unknown import path: X"
    // check (which fires whenever a wildcard-imported root has zero
    // definitions) is what actually surfaces - not the more specific
    // "unknown call target"/"unknown identifier" a whole-file splice would
    // have produced. Rewrite it into the clearer, TODO-5228-specific
    // message the plan calls for, rather than letting a confusing
    // downstream error stand.
    for (const std::string &lazyKey : importStage.lazyStdlibModuleKeys) {
      // Exact match only: "unknown import path: " + lazyKey by itself means
      // the wildcard-imported lazy module produced zero definitions (the
      // closure scan's syntactic heuristic missed everything the program
      // needed). A *prefix* match would also catch an unrelated, genuinely
      // nonexistent sub-path like "/std/gfx/experimental/nope" (which
      // textually starts with the lazy module's own key but is a real,
      // distinct "no such import" error the rewrite must not mask). The
      // diagnostic echoes back the import path exactly as written, so a
      // wildcard import surfaces as "unknown import path: <key>/*" (with
      // the literal "/*") rather than bare "<key>" - match both forms, but
      // nothing else, so a lazy module imported as a bare wildcard still
      // gets rewritten to the clearer message.
      const std::string unknownImportMessage = "unknown import path: " + lazyKey;
      const std::string unknownImportWildcardMessage = unknownImportMessage + "/*";
      if (error == unknownImportMessage || error == unknownImportWildcardMessage) {
        error = "unknown symbol in imported library " + lazyKey +
                " (lazy stdlib import expansion could not find any "
                "manifested symbol matching a name referenced by this "
                "program; pass --whole-file-stdlib-imports to see the "
                "underlying diagnostic, or verify the spelling)";
        semanticDiagnosticInfo.message = error;
        break;
      }
    }
    if (semanticDiagnosticInfo.message.empty()) {
      semanticDiagnosticInfo.message = error;
    }
    mapAndSortDiagnosticReportSpansToSourceUnits(importStage.expandedSource,
                                                 semanticDiagnosticInfo);
    // The message may name positions in its text (where a binding was moved): map them like the spans.
    error = mapMessageSourcePositions(
        importStage.expandedSource, error, semanticDiagnosticInfo.primarySpan.file);
    return failPipeline(CompilePipelineErrorStage::Semantic, error, semanticDiagnosticInfo);
  }
  if (benchmarkSemanticPhaseCountersPtr != nullptr) {
    output.semanticPhaseCounters = benchmarkSemanticPhaseCounters;
    output.hasSemanticPhaseCounters = true;
  }

  if (benchmarkAstHeapEstimate) {
    emitProgramHeapEstimate(output.program, "post-semantics");
  }

  if (needsSemanticProduct) {
    output.semanticProgram = std::move(semanticProgram);
    output.hasSemanticProgram = true;
    output.semanticProductBuilt = true;
  }

  if (!validateGraphicsBackendSupport(output.program, options, error, &capturedDiagnosticInfo)) {
    return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
  }

  if (dumpStage == DumpStage::SemanticProduct) {
    if (!output.hasSemanticProgram) {
      error = "semantic-product dump requested without semantic product";
      diagnosticSink.setSummary(error);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
    }
    output.dumpOutput = formatSemanticProgram(output.semanticProgram);
    output.hasDumpOutput = true;
    return true;
  }

  if (dumpStage == DumpStage::AstSemantic) {
    if (!options.dumpDefinition.empty()) {
      DefinitionSelection selection;
      if (!selectDumpDefinitions(
              output.program, options.dumpDefinition, options.dumpInstance, selection, error)) {
        diagnosticSink.setSummary(error);
        return failPipeline(
            CompilePipelineErrorStage::DumpDefinition, error, capturedDiagnosticInfo);
      }
      output.dumpOutput = printSelectedDefinitions(output.program, selection);
      output.hasDumpOutput = true;
      return true;
    }
    AstPrinter printer;
    output.dumpOutput = printer.print(output.program);
    output.hasDumpOutput = true;
    return true;
  }

  if (dumpStage == DumpStage::Hir) {
    if (!output.hasSemanticProgram) {
      error = "hir dump requested without semantic product";
      diagnosticSink.setSummary(error);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
    }
    if (!lowerAstToHir(output.program, output.semanticProgram, output.hirModule, error) ||
        !verifyHirModule(output.hirModule, error)) {
      diagnosticSink.setSummary(error);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
    }
    output.hasHirModule = true;
    output.dumpOutput = formatHirModule(output.hirModule);
    output.hasDumpOutput = true;
    return true;
  }

  // `--emit=lib` goes on to the library build of the driver (compiler/driver/src/LibraryBuild.cpp).
  if (interfaceEmit && options.emitKind == "outline") {
    if (runConfig.skipOutlineEmit) {
      return true;
    }
    if (!output.hasSemanticProgram) {
      error = "outline emit requested without semantic product";
      diagnosticSink.setSummary(error);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
    }
    ProgramOutlineOptions outlineOptions;
    outlineOptions.entryPath = options.entryPath;
    outlineOptions.omitEntry = !programHasEntry;
    outlineOptions.baseDirectory =
        std::filesystem::absolute(options.inputPath).lexically_normal().parent_path().string();
    outlineOptions.includeStdlib = options.outlineIncludeStdlib;
    OutlineCoverage outlineCoverage;
    if (!options.coveragePath.empty()) {
      if (!loadOutlineCoverage(options.coveragePath, outlineCoverage, error)) {
        diagnosticSink.setSummary(error);
        return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
      }
      outlineOptions.coverage = &outlineCoverage;
    }
    if (!buildProgramOutline(output.program,
                             output.semanticProgram,
                             importStage.expandedSource,
                             outlineOptions,
                             output.dumpOutput,
                             error,
                             &output.parsedDefinitions)) {
      diagnosticSink.setSummary(error);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
    }
    output.hasDumpOutput = true;
    return true;
  }
  if (interfaceEmit && options.emitKind != "lib") {
    if (!output.hasSemanticProgram) {
      error = "interface emit requested without semantic product";
      diagnosticSink.setSummary(error);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
    }
    ModuleInterface moduleInterface;
    if (!buildModuleInterface(output.program,
                              output.semanticProgram,
                              importStage.expandedSource,
                              options.entryPath,
                              libraryNameOfRootFile(options.inputPath),
                              moduleInterface,
                              error,
                              &output.parsedDefinitions)) {
      diagnosticSink.setSummary(error);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
    }
    output.dumpOutput = options.emitKind == "symbols" ? formatModuleSymbolTable(moduleInterface)
                                                      : std::move(moduleInterface.text);
    output.hasDumpOutput = true;
    return true;
  }

  if (output.hasSemanticProgram && semanticProductBuildConfigPtr == nullptr &&
      !output.hasHirModule) {
    if (!lowerAstToHir(output.program, output.semanticProgram, output.hirModule, error) ||
        !verifyHirModule(output.hirModule, error)) {
      diagnosticSink.setSummary(error);
      return failPipeline(CompilePipelineErrorStage::Semantic, error, capturedDiagnosticInfo);
    }
    output.hasHirModule = true;
  }

  return true;
}

// The lazy stdlib import names the definitions a program needs from its text, which cannot see an operator on a
// vector, matrix or quaternion: the lowerer rewrites it to a `/std/math` helper no text spells. The helpers come in
// two steps. After the parse, the operator sites the scan of OperatorHelperPrediction.h can type name their helpers,
// and the program is imported and parsed again with them taken, before any validation. After validation, the
// validator's exact demand (Program::operatorRewriteDemand) names the helpers of a site the scan could not type,
// and the program is compiled once more with those taken. A library that defines a helper counts as defining it.
bool runCompilePipeline(const Options &options,
                        const CompilePipelineRunConfig &runConfig,
                        CompilePipelineOutput &output,
                        CompilePipelineErrorStage &errorStage,
                        std::string &error,
                        CompilePipelineDiagnosticInfo *diagnosticInfo) {
  std::vector<std::string> forcedLazyPaths;
  // Stdlib modules a rewrite found the program needs (see StdlibModuleDemand.h), imported from the next round on.
  std::vector<std::string> importedModules;
  uint32_t rounds = 0;
  uint32_t restarts = 0;
  while (true) {
    bool restart = false;
    std::vector<std::string> demandedModules;
    if (!runCompilePipelineRound(options,
                                 runConfig,
                                 forcedLazyPaths,
                                 demandedModules,
                                 restart,
                                 output,
                                 errorStage,
                                 error,
                                 diagnosticInfo)) {
      // A failure that came with a demand for a module not imported yet is retried with it imported.
      bool takesModule = false;
      for (const std::string &module : demandedModules) {
        if (std::find(importedModules.begin(), importedModules.end(), module) ==
            importedModules.end()) {
          importedModules.push_back(module);
          forcedLazyPaths.push_back(module);
          takesModule = true;
        }
      }
      if (takesModule) {
        ++restarts;
        continue;
      }
      return false;
    }
    if (restart) {
      ++restarts;
      continue;
    }
    output.pipelineRounds = ++rounds;
    output.pipelineRestarts = restarts;
    if (!lazyStdlibImportsEnabled(options) || output.program.operatorRewriteDemand.empty() ||
        !takeMissingOperatorHelpers(
            output.program, output.program.operatorRewriteDemand, forcedLazyPaths)) {
      return true;
    }
  }
}

} // namespace primec
