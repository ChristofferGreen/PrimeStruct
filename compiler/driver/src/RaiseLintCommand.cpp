#include "primec/pipeline/RaiseLintCommand.h"

#include "primec/pipeline/CanonicalProgramText.h"
#include "primec/frontend/ExpandedSource.h"
#include "primec/frontend/SourceOverrides.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/ProgramOutline.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/Sha256.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <variant>

namespace primec {
namespace {

bool underStdlibRoot(const std::string &file, const std::vector<std::string> &importPaths) {
  for (const std::string &importPath : importPaths) {
    const std::filesystem::path root = std::filesystem::absolute(importPath).lexically_normal();
    if (root.filename() == "stdlib" || root.parent_path().filename() == "stdlib") {
      const std::string prefix = root.generic_string();
      if (file.compare(0, prefix.size(), prefix) == 0) {
        return true;
      }
    }
  }
  return false;
}

bool readTextFile(const std::string &path, std::string &out) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return false;
  }
  std::ostringstream buffer;
  buffer << file.rdbuf();
  out = buffer.str();
  return true;
}

// `--emit=outline`: the outline of the program with the counts of the lint's findings and low-level constructs.
int writeLintedOutline(const Options &options,
                       const CompilePipelineOutput &output,
                       const std::vector<RaiseLintFile> &files,
                       const RaiseLintResult &result,
                       std::ostream &out,
                       std::ostream &err) {
  ProgramOutlineLint lint;
  lint.findings = result.findings;
  lint.files = files;
  ProgramOutlineOptions outlineOptions;
  outlineOptions.entryPath = options.entryPath;
  outlineOptions.omitEntry = !output.programHasEntry;
  outlineOptions.baseDirectory =
      std::filesystem::absolute(options.inputPath).lexically_normal().parent_path().string();
  outlineOptions.includeStdlib = options.outlineIncludeStdlib;
  outlineOptions.lint = &lint;
  std::string json;
  std::string error;
  OutlineCoverage coverage;
  if (!options.coveragePath.empty()) {
    if (!loadOutlineCoverage(options.coveragePath, coverage, error)) {
      CliFailure failure;
      failure.code = DiagnosticCode::EmitError;
      failure.plainPrefix = "Lint error: ";
      failure.message = error;
      return emitCliFailure(err, options, failure);
    }
    outlineOptions.coverage = &coverage;
  }
  if (!buildProgramOutline(output.program,
                           output.semanticProgram,
                           output.expandedSource,
                           outlineOptions,
                           json,
                           error,
                           &output.parsedDefinitions)) {
    CliFailure failure;
    failure.code = DiagnosticCode::EmitError;
    failure.plainPrefix = "Lint error: ";
    failure.message = error;
    return emitCliFailure(err, options, failure);
  }
  out << json;
  return 0;
}

bool isTypeDefinition(const Definition &definition) {
  for (const Transform &transform : definition.transforms) {
    if (transform.name == "struct" || transform.name == "pod" || transform.name == "handle" ||
        transform.name == "gpu_lane" || transform.name == "enum" || transform.name == "sum") {
      return true;
    }
  }
  return false;
}

bool isCollectionMethodNamespace(const std::string &parent) {
  return parent.rfind(collection_helpers::kCanonicalCollectionsRoot, 0) == 0;
}

// Names of definitions that live under a type or collection namespace (plus builtin collection helpers).
// A free call `name(x, ...)` whose `name` is not in this set cannot rewrite to a method call `x.name(...)`.
} // namespace

std::unordered_set<std::string>
collectRaiseLintCandidateMethodNames(const CompilePipelineOutput &output) {
  std::unordered_set<std::string> typePaths;
  auto recordTypes = [&](const std::vector<Definition> &definitions) {
    for (const Definition &definition : definitions) {
      if (isTypeDefinition(definition) && !definition.fullPath.empty()) {
        typePaths.insert(definition.fullPath);
      }
    }
  };
  recordTypes(output.program.definitions);
  recordTypes(output.parsedDefinitions);

  std::unordered_set<std::string> names = {
      "count",
      "capacity",
      "at",
      "at_unsafe",
      "push",
      "pop",
      "reserve",
      "clear",
      "insert",
      "remove",
      "contains",
      "tryAt",
      "ref",
      collection_helpers::kRefRef,
      "get",
      collection_helpers::kGetRef,
      std::string(collection_helpers::kCanonicalSoaToAos)
          .substr(std::string_view(collection_helpers::kCanonicalSoaPrefix).size()),
      "to_soa",
      collection_helpers::kToAosRef,
      "to_soa_ref",
      "field_view",
      "field_view_ref",
  };
  auto recordMethods = [&](const std::vector<Definition> &definitions) {
    for (const Definition &definition : definitions) {
      const size_t slash = definition.fullPath.rfind('/');
      if (slash == std::string::npos || slash == 0) {
        continue;
      }
      const std::string parent = definition.fullPath.substr(0, slash);
      if (typePaths.count(parent) != 0 || isCollectionMethodNamespace(parent)) {
        names.insert(definition.fullPath.substr(slash + 1));
      }
    }
  };
  recordMethods(output.program.definitions);
  recordMethods(output.parsedDefinitions);
  return names;
}

std::vector<RaiseLintFile>
userSourceFilesWithOverrides(const CompilePipelineOutput &output,
                             const Options &options,
                             const std::map<std::string, std::string> &sourceOverrides) {
  std::vector<RaiseLintFile> files;
  std::set<std::string> seen;
  for (const SourceUnit &unit : output.expandedSource.units) {
    if (unit.kind != SourceUnitKind::Primary && unit.kind != SourceUnitKind::Import) {
      continue;
    }
    const std::string path =
        std::filesystem::absolute(unit.displayPath).lexically_normal().generic_string();
    if (unit.kind == SourceUnitKind::Import && underStdlibRoot(path, options.importPaths)) {
      continue;
    }
    if (!seen.insert(path).second) {
      continue;
    }
    RaiseLintFile file;
    file.path = path;
    const auto overridden = sourceOverrides.find(sourceOverrideKey(path));
    if (overridden != sourceOverrides.end()) {
      file.text = overridden->second;
      files.push_back(std::move(file));
    } else if (readTextFile(path, file.text)) {
      files.push_back(std::move(file));
    }
  }
  return files;
}

// The user's own files of a compiled program: the primary file and the files it imports, not the stdlib's.
std::vector<RaiseLintFile> userSourceFiles(const CompilePipelineOutput &output,
                                           const Options &options) {
  static const std::map<std::string, std::string> NoOverrides;
  return userSourceFilesWithOverrides(output, options, NoOverrides);
}

DiagnosticRecord raiseFindingDiagnostic(const RaiseFinding &finding) {
  DiagnosticRecord record;
  record.code = finding.code;
  record.severity = "warning";
  record.message = finding.message;
  record.primarySpan.file = finding.file;
  record.primarySpan.line = finding.line;
  record.primarySpan.column = finding.column;
  record.primarySpan.endLine = finding.endLine;
  record.primarySpan.endColumn = finding.endColumn;
  record.notes = {"rule: " + finding.rule,
                  "replace `" + finding.original + "` with `" + finding.replacement + "`"};
  DiagnosticFix fix;
  fix.span = record.primarySpan;
  fix.replacement = finding.replacement;
  record.fixes.push_back(std::move(fix));
  return record;
}

namespace {

RaiseLintResult runRaiseLintCore(const Options &compileOptions,
                                 const CompilePipelineOutput &baseOutput,
                                 const std::vector<Definition> &basePostMonomorphDefs,
                                 const std::vector<RaiseLintFile> &files,
                                 const std::shared_ptr<CompilePipelineSourceCache> &sourceCache,
                                 const std::map<std::string, std::string> &baseOverrides) {
  std::unordered_map<std::string, const Definition *> basePostMonomorphByPath;
  basePostMonomorphByPath.reserve(basePostMonomorphDefs.size());
  for (const Definition &def : basePostMonomorphDefs) {
    basePostMonomorphByPath.emplace(def.fullPath, &def);
  }

  const std::vector<Definition> &baseParsedDefs = baseOutput.parsedDefinitions;
  const std::unordered_map<std::string, std::string> baseUniqueShortTypes =
      buildCanonicalUniqueShortTypeMap(baseOutput.program.definitions);
  std::vector<std::string> baseParsedRaw;
  baseParsedRaw.reserve(baseParsedDefs.size());
  for (const Definition &def : baseParsedDefs) {
    baseParsedRaw.push_back(printNormalizedParsedDefinition(def, 0));
  }

  auto digestOf = [](const CompilePipelineOutput &output, RaiseComparison comparison) {
    return sha256Hex(comparison == RaiseComparison::Inferred ? inferredCanonicalProgramText(output)
                     : comparison == RaiseComparison::Calls  ? callCanonicalProgramText(output)
                                                             : canonicalProgramText(output));
  };

  auto subsetTextOf = [&](const CompilePipelineOutput &output,
                          const std::unordered_set<std::string> &defPaths,
                          RaiseComparison comparison) {
    return comparison == RaiseComparison::Inferred
               ? inferredCanonicalSubsetText(output, defPaths, &baseUniqueShortTypes)
           : comparison == RaiseComparison::Calls ? callCanonicalSubsetText(output, defPaths)
                                                  : canonicalSubsetText(output, defPaths);
  };

  std::map<RaiseComparison, std::string> baseDigestCache;
  auto cachedBaseDigest = [&](RaiseComparison comparison) -> const std::string & {
    auto found = baseDigestCache.find(comparison);
    if (found == baseDigestCache.end()) {
      found = baseDigestCache.emplace(comparison, digestOf(baseOutput, comparison)).first;
    }
    return found->second;
  };
  std::mutex baseDigestMutex;

  const CompilePipelineBenchmarkConfig inferredOnlyBindingFactsConfig = [] {
    CompilePipelineBenchmarkConfig cfg;
    cfg.semanticFactFamiliesSpecified = true;
    cfg.semanticFactFamilies = {"binding_facts"};
    return cfg;
  }();

  const RaiseCanonicalizer canonicalize = [&](const std::map<std::string, std::string> &overrides,
                                              RaiseComparison comparison,
                                              std::string &digest) {
    if (overrides.empty()) {
      std::lock_guard<std::mutex> lock(baseDigestMutex);
      digest = cachedBaseDigest(comparison);
      return true;
    }
    std::map<std::string, std::string> mergedOverrides = baseOverrides;
    for (const auto &[key, text] : overrides) {
      mergedOverrides[key] = text;
    }
    const ScopedSourceOverrides scope(std::move(mergedOverrides));
    CompilePipelineRunConfig probeConfig;
    probeConfig.sourceCache = sourceCache;
    probeConfig.skipOutlineEmit = true;
    probeConfig.skipSemanticProductForNonConsumingPath = (comparison != RaiseComparison::Inferred);
    if (comparison == RaiseComparison::Inferred) {
      probeConfig.benchmark = &inferredOnlyBindingFactsConfig;
    }
    probeConfig.basePostMonomorphDefs = &basePostMonomorphByPath;

    std::unordered_set<std::string> incrementalDefs;
    bool unchangedSkipSemantics = false;
    const int mode = comparison == RaiseComparison::Inferred ? 1
                     : comparison == RaiseComparison::Calls  ? 2
                                                             : 0;
    probeConfig.preSemanticHook = [&](const Program &parsed,
                                      bool &rejectBeforeSemantics,
                                      std::unordered_set<std::string> &onlyValidateOut) {
      if (parsed.definitions.size() != baseParsedDefs.size()) {
        return;
      }
      std::unordered_set<std::string> dirty;
      bool canIncremental = true;
      for (size_t i = 0; i < parsed.definitions.size(); ++i) {
        if (parsed.definitions[i].fullPath != baseParsedDefs[i].fullPath) {
          return;
        }
        if (parsedDefinitionsStructurallyEqual(parsed.definitions[i], baseParsedDefs[i])) {
          continue;
        }
        if (!isIncrementallyLintableDefinition(parsed.definitions[i]) ||
            !isIncrementallyLintableDefinition(baseParsedDefs[i])) {
          canIncremental = false;
        }
        if (mode == 0) {
          const std::string raw = printNormalizedParsedDefinition(parsed.definitions[i], 0);
          if (raw != baseParsedRaw[i]) {
            rejectBeforeSemantics = true;
            return;
          }
          // Only `hasImplicitSuffix` (or another non-printed parsed field) changed: validate
          // incrementally rather than running a full compile.
          dirty.insert(parsed.definitions[i].fullPath);
          continue;
        }
        if (printNormalizedParsedDefinition(parsed.definitions[i], mode) !=
            printNormalizedParsedDefinition(baseParsedDefs[i], mode)) {
          rejectBeforeSemantics = true;
          return;
        }
        dirty.insert(parsed.definitions[i].fullPath);
      }
      if (dirty.empty() && parsed.executions.empty() && baseOutput.program.executions.empty()) {
        unchangedSkipSemantics = true;
        rejectBeforeSemantics = true;
        return;
      }
      if (canIncremental && !dirty.empty()) {
        incrementalDefs = dirty;
        onlyValidateOut = std::move(dirty);
      }
    };

    CompilePipelineErrorStage variantStage = CompilePipelineErrorStage::None;
    std::string variantError;
    CompilePipelineResult variant =
        runCompilePipelineResult(compileOptions, probeConfig, variantStage, variantError);
    if (unchangedSkipSemantics) {
      std::lock_guard<std::mutex> lock(baseDigestMutex);
      digest = cachedBaseDigest(comparison);
      return true;
    }
    if (const auto *success = std::get_if<CompilePipelineSuccessResult>(&variant)) {
      if (!incrementalDefs.empty()) {
        if (subsetTextOf(success->output, incrementalDefs, comparison) ==
            subsetTextOf(baseOutput, incrementalDefs, comparison)) {
          std::lock_guard<std::mutex> lock(baseDigestMutex);
          digest = cachedBaseDigest(comparison);
        } else {
          digest.clear();
        }
      } else {
        digest = digestOf(success->output, comparison);
      }
      return true;
    }
    return false;
  };
  const std::unordered_set<std::string> candidateMethodNames =
      collectRaiseLintCandidateMethodNames(baseOutput);
  const unsigned maxWorkers = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
  return runRaiseLint(files, canonicalize, &candidateMethodNames, maxWorkers);
}

} // namespace

RaiseLintResult runRaiseLintForOptions(const Options &options,
                                       const std::map<std::string, std::string> &sourceOverrides) {
  Options compileOptions = options;
  compileOptions.emitKind = "outline";
  compileOptions.dumpStage.clear();
  compileOptions.dumpDefinition.clear();
  compileOptions.skipSemanticProductForNonConsumingPath = false;

  const ScopedSourceOverrides baseScope(sourceOverrides);
  std::vector<Definition> basePostMonomorphDefs;
  auto sourceCache = makeCompilePipelineSourceCache();
  CompilePipelineBenchmarkConfig baseBenchConfig;
  baseBenchConfig.semanticFactFamiliesSpecified = true;
  baseBenchConfig.semanticFactFamilies = {"binding_facts"};
  CompilePipelineRunConfig baseConfig;
  baseConfig.sourceCache = sourceCache;
  baseConfig.skipOutlineEmit = true;
  baseConfig.skipSemanticProductForNonConsumingPath = false;
  if (options.emitKind != "outline") {
    baseConfig.benchmark = &baseBenchConfig;
  }
  baseConfig.capturePostMonomorphDefs = &basePostMonomorphDefs;

  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  std::string error;
  CompilePipelineResult base = runCompilePipelineResult(compileOptions, baseConfig, stage, error);
  if (const auto *failure = std::get_if<CompilePipelineFailureResult>(&base)) {
    RaiseLintResult failed;
    failed.error = failure->failure.message.empty() ? error : failure->failure.message;
    return failed;
  }
  const CompilePipelineOutput &baseOutput = std::get<CompilePipelineSuccessResult>(base).output;
  const std::vector<RaiseLintFile> files =
      userSourceFilesWithOverrides(baseOutput, options, sourceOverrides);
  return runRaiseLintCore(
      compileOptions, baseOutput, basePostMonomorphDefs, files, sourceCache, sourceOverrides);
}

int runRaiseLintCommand(const Options &options, std::ostream &out, std::ostream &err) {
  Options compileOptions = options;
  // A module compile: no entry point is needed, and the generic definitions as written are kept for the comparison.
  compileOptions.emitKind = "outline";
  compileOptions.dumpStage.clear();
  compileOptions.dumpDefinition.clear();
  compileOptions.skipSemanticProductForNonConsumingPath = false;

  std::vector<Definition> basePostMonomorphDefs;
  auto sourceCache = makeCompilePipelineSourceCache();
  CompilePipelineBenchmarkConfig baseBenchConfig;
  baseBenchConfig.semanticFactFamiliesSpecified = true;
  baseBenchConfig.semanticFactFamilies = {"binding_facts"};
  CompilePipelineRunConfig baseConfig;
  baseConfig.sourceCache = sourceCache;
  baseConfig.skipOutlineEmit = true;
  baseConfig.skipSemanticProductForNonConsumingPath = false;
  if (options.emitKind != "outline") {
    baseConfig.benchmark = &baseBenchConfig;
  }
  baseConfig.capturePostMonomorphDefs = &basePostMonomorphDefs;

  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  std::string error;
  CompilePipelineResult base = runCompilePipelineResult(compileOptions, baseConfig, stage, error);
  if (const auto *failure = std::get_if<CompilePipelineFailureResult>(&base)) {
    return emitCliFailure(err, options, describeCompilePipelineFailure(*failure));
  }
  const CompilePipelineOutput &baseOutput = std::get<CompilePipelineSuccessResult>(base).output;
  const std::vector<RaiseLintFile> files = userSourceFiles(baseOutput, options);
  const std::map<std::string, std::string> noOverrides;
  const RaiseLintResult result = runRaiseLintCore(
      compileOptions, baseOutput, basePostMonomorphDefs, files, sourceCache, noOverrides);
  if (!result.error.empty()) {
    CliFailure failure;
    failure.code = DiagnosticCode::EmitError;
    failure.plainPrefix = "Lint error: ";
    failure.message = result.error;
    return emitCliFailure(err, options, failure);
  }
  if (options.emitKind == "outline") {
    return writeLintedOutline(options, baseOutput, files, result, out, err);
  }
  std::vector<DiagnosticRecord> diagnostics;
  diagnostics.reserve(result.findings.size());
  for (const RaiseFinding &finding : result.findings) {
    diagnostics.push_back(raiseFindingDiagnostic(finding));
  }
  if (options.emitDiagnostics) {
    err << encodeDiagnosticsJson(diagnostics) << "\n";
  } else {
    err << formatDiagnosticsText(diagnostics);
  }
  return 0;
}

} // namespace primec
