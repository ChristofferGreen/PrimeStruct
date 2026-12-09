#include "primec/pipeline/FormatLintCommand.h"

#include "primec/frontend/SourceOverrides.h"
#include "primec/pipeline/CanonicalProgramText.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/RaiseLintCommand.h"
#include "primec/pipeline/SourceFormatter.h"

#include <algorithm>
#include <variant>

namespace primec {
namespace {

// The position one past the last byte of `text` (1-based).
void endPosition(const std::string &text, int &line, int &column) {
  line = 1;
  column = 1;
  for (const char c : text) {
    if (c == '\n') {
      ++line;
      column = 1;
    } else {
      ++column;
    }
  }
}

} // namespace

DiagnosticRecord formatFindingDiagnostic(const std::string &file,
                                         const std::string &text,
                                         const std::string &formatted) {
  DiagnosticRecord record;
  record.code = "PSL0005";
  record.severity = "warning";
  record.message =
      "the file is not in the canonical layout: run `primec --format --write` or apply the fix";
  record.primarySpan.file = file;
  record.primarySpan.line = 1;
  record.primarySpan.column = 1;
  endPosition(text, record.primarySpan.endLine, record.primarySpan.endColumn);
  record.notes = {"rule: format"};
  DiagnosticFix fix;
  fix.span = record.primarySpan;
  fix.replacement = formatted;
  record.fixes.push_back(std::move(fix));
  return record;
}

int runFormatLintCommand(const Options &options, std::ostream &out, std::ostream &err) {
  (void)out;
  Options compileOptions = options;
  // A module compile, as `--format` does: no entry point is needed and the generic definitions are kept.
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
  const std::string baseCanonical = canonicalProgramText(baseOutput);

  std::vector<RaiseLintFile> files = userSourceFiles(baseOutput, options);
  std::sort(files.begin(), files.end(), [](const RaiseLintFile &a, const RaiseLintFile &b) {
    return a.path < b.path;
  });
  std::vector<DiagnosticRecord> diagnostics;
  for (const RaiseLintFile &file : files) {
    if (isRaiseLintExempt(file.path)) {
      continue;
    }
    const SourceFormatResult formatted = formatSourceText(file.text);
    if (!formatted.error.empty() || formatted.text == file.text) {
      continue;
    }
    const ScopedSourceOverrides scope({{sourceOverrideKey(file.path), formatted.text}});
    CompilePipelineErrorStage variantStage = CompilePipelineErrorStage::None;
    std::string variantError;
    CompilePipelineResult variant =
        runCompilePipelineResult(compileOptions, variantStage, variantError);
    const auto *success = std::get_if<CompilePipelineSuccessResult>(&variant);
    if (success == nullptr || canonicalProgramText(success->output) != baseCanonical) {
      continue;
    }
    diagnostics.push_back(formatFindingDiagnostic(file.path, file.text, formatted.text));
  }
  if (options.emitDiagnostics) {
    err << encodeDiagnosticsJson(diagnostics) << "\n";
  } else {
    err << formatDiagnosticsText(diagnostics);
  }
  return 0;
}

} // namespace primec
