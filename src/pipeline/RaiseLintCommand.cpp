#include "primec/pipeline/RaiseLintCommand.h"

#include "primec/pipeline/CanonicalProgramText.h"
#include "primec/frontend/ExpandedSource.h"
#include "primec/frontend/SourceOverrides.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/ProgramOutline.h"
#include "primec/support/Sha256.h"

#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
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

} // namespace

// The user's own files of a compiled program: the primary file and the files it imports, not the stdlib's.
std::vector<RaiseLintFile> userSourceFiles(const CompilePipelineOutput &output,
                                           const Options &options) {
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
    RaiseLintFile file;
    file.path = path;
    if (seen.insert(path).second && readTextFile(path, file.text)) {
      files.push_back(std::move(file));
    }
  }
  return files;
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

int runRaiseLintCommand(const Options &options, std::ostream &out, std::ostream &err) {
  Options compileOptions = options;
  // A module compile: no entry point is needed, and the generic definitions as written are kept for the comparison.
  compileOptions.emitKind = "outline";
  compileOptions.dumpStage.clear();
  compileOptions.dumpDefinition.clear();
  compileOptions.skipSemanticProductForNonConsumingPath = false;

  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  std::string error;
  CompilePipelineResult base = runCompilePipelineResult(compileOptions, stage, error);
  if (const auto *failure = std::get_if<CompilePipelineFailureResult>(&base)) {
    return emitCliFailure(err, options, describeCompilePipelineFailure(*failure));
  }
  const CompilePipelineOutput &baseOutput = std::get<CompilePipelineSuccessResult>(base).output;
  const std::vector<RaiseLintFile> files = userSourceFiles(baseOutput, options);

  const RaiseCanonicalizer canonicalize = [&](const std::map<std::string, std::string> &overrides,
                                              RaiseComparison comparison,
                                              std::string &digest) {
    const ScopedSourceOverrides scope(overrides);
    CompilePipelineErrorStage variantStage = CompilePipelineErrorStage::None;
    std::string variantError;
    CompilePipelineResult variant =
        runCompilePipelineResult(compileOptions, variantStage, variantError);
    if (const auto *success = std::get_if<CompilePipelineSuccessResult>(&variant)) {
      digest = sha256Hex(
          comparison == RaiseComparison::Inferred ? inferredCanonicalProgramText(success->output)
          : comparison == RaiseComparison::Calls  ? callCanonicalProgramText(success->output)
                                                  : canonicalProgramText(success->output));
      return true;
    }
    return false;
  };
  const RaiseLintResult result = runRaiseLint(files, canonicalize);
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
