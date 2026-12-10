#include "primec/pipeline/FormatCommand.h"

#include "primec/frontend/SourceOverrides.h"
#include "primec/pipeline/CanonicalProgramText.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/SourceFormatter.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <variant>

namespace primec {
namespace {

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

int fail(std::ostream &err, const Options &options, const std::string &message) {
  CliFailure failure;
  failure.code = DiagnosticCode::EmitError;
  failure.plainPrefix = "Format error: ";
  failure.message = message;
  return emitCliFailure(err, options, failure);
}

} // namespace

int runFormatCommand(const Options &options, std::ostream &out, std::ostream &err) {
  Options compileOptions = options;
  // A module compile, as the raise lint does: no entry point is needed and the generic definitions are kept.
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
  const std::string baseCanonical =
      canonicalProgramText(std::get<CompilePipelineSuccessResult>(base).output);

  const std::string path =
      std::filesystem::absolute(options.inputPath).lexically_normal().generic_string();
  std::string original;
  if (!readTextFile(path, original)) {
    return fail(err, options, "cannot read " + path);
  }
  const SourceFormatResult formatted = formatSourceText(original);
  if (!formatted.error.empty()) {
    return fail(err,
                options,
                path + ":" + std::to_string(formatted.line) + ":" +
                    std::to_string(formatted.column) + ": " + formatted.error);
  }
  if (formatted.text != original) {
    const ScopedSourceOverrides scope({{sourceOverrideKey(path), formatted.text}});
    CompilePipelineErrorStage variantStage = CompilePipelineErrorStage::None;
    std::string variantError;
    CompilePipelineResult variant =
        runCompilePipelineResult(compileOptions, variantStage, variantError);
    const auto *success = std::get_if<CompilePipelineSuccessResult>(&variant);
    if (success == nullptr || canonicalProgramText(success->output) != baseCanonical) {
      return fail(
          err, options, "formatting " + path + " would change the program; it is left as it is");
    }
  }
  if (options.formatWrite) {
    if (formatted.text != original) {
      std::ofstream file(path, std::ios::binary | std::ios::trunc);
      file << formatted.text;
      if (!file) {
        return fail(err, options, "cannot write " + path);
      }
    }
    return 0;
  }
  out << formatted.text;
  return 0;
}

} // namespace primec
