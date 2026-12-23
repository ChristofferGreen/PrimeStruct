#include "primec/pipeline/FormatCommand.h"

#include "primec/frontend/SourceOverrides.h"
#include "primec/pipeline/CanonicalProgramText.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/RaiseLint.h"
#include "primec/pipeline/RaiseLintCommand.h"
#include "primec/pipeline/SourceFormatter.h"
#include "primec/support/Sha256.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>
#include <tuple>
#include <unordered_set>
#include <variant>
#include <vector>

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

// Convert a 1-based (line, column) position into a byte offset inside `text`.
bool lineColumnToOffset(const std::string &text, int line, int column, size_t &outOffset) {
  if (line < 1 || column < 1) {
    return false;
  }
  int currentLine = 1;
  size_t pos = 0;
  while (pos < text.size() && currentLine < line) {
    if (text[pos] == '\n') {
      ++currentLine;
    }
    ++pos;
  }
  if (currentLine != line) {
    return false;
  }
  const size_t target = pos + static_cast<size_t>(column - 1);
  if (target > text.size()) {
    return false;
  }
  outOffset = target;
  return true;
}

struct TextEdit {
  size_t begin = 0;
  size_t end = 0;
  std::string replacement;
};

// Apply verified non-overlapping raise-lint findings for `path` onto `text`.
std::string applyNonOverlappingFindings(const std::string &text,
                                        const std::vector<RaiseFinding> &findings,
                                        bool &changed) {
  std::vector<TextEdit> edits;
  edits.reserve(findings.size());
  for (const RaiseFinding &finding : findings) {
    size_t begin = 0;
    size_t end = 0;
    if (!lineColumnToOffset(text, finding.line, finding.column, begin) ||
        !lineColumnToOffset(text, finding.endLine, finding.endColumn, end) || end < begin) {
      continue;
    }
    edits.push_back(TextEdit{begin, end, finding.replacement});
  }
  std::sort(edits.begin(), edits.end(), [](const TextEdit &a, const TextEdit &b) {
    return std::tie(a.begin, a.end) < std::tie(b.begin, b.end);
  });
  std::vector<TextEdit> nonOverlapping;
  size_t lastEnd = 0;
  for (TextEdit &edit : edits) {
    if (edit.begin < lastEnd) {
      continue;
    }
    lastEnd = edit.end;
    nonOverlapping.push_back(std::move(edit));
  }
  if (nonOverlapping.empty()) {
    changed = false;
    return text;
  }
  std::string updated = text;
  for (size_t i = nonOverlapping.size(); i > 0; --i) {
    const TextEdit &edit = nonOverlapping[i - 1];
    updated.replace(edit.begin, edit.end - edit.begin, edit.replacement);
  }
  changed = (updated != text);
  return updated;
}

} // namespace

int runFormatCommand(const Options &options, std::ostream &out, std::ostream &err) {
  Options compileOptions = options;
  // A module compile, as the raise lint does: no entry point is needed and the generic definitions are kept.
  compileOptions.emitKind = "outline";
  compileOptions.dumpStage.clear();
  compileOptions.dumpDefinition.clear();
  compileOptions.skipSemanticProductForNonConsumingPath = false;

  auto sourceCache = makeCompilePipelineSourceCache();
  CompilePipelineRunConfig baseConfig;
  baseConfig.sourceCache = sourceCache;
  baseConfig.skipOutlineEmit = options.lintRaise;
  baseConfig.skipSemanticProductForNonConsumingPath = false;

  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  std::string error;
  CompilePipelineResult base = runCompilePipelineResult(compileOptions, baseConfig, stage, error);
  if (const auto *failure = std::get_if<CompilePipelineFailureResult>(&base)) {
    return emitCliFailure(err, options, describeCompilePipelineFailure(*failure));
  }
  const CompilePipelineOutput &baseOutput = std::get<CompilePipelineSuccessResult>(base).output;
  std::string preFormatCanonical = canonicalProgramText(baseOutput);

  const std::string path =
      std::filesystem::absolute(options.inputPath).lexically_normal().generic_string();
  std::string original;
  if (!readTextFile(path, original)) {
    return fail(err, options, "cannot read " + path);
  }
  std::string textToFormat = original;

  if (options.lintRaise) {
    auto digestOf = [](const CompilePipelineOutput &output, RaiseComparison comparison) {
      return sha256Hex(comparison == RaiseComparison::Inferred
                           ? inferredCanonicalProgramText(output)
                       : comparison == RaiseComparison::Calls ? callCanonicalProgramText(output)
                                                              : canonicalProgramText(output));
    };
    const RaiseCanonicalizer canonicalize = [&](const std::map<std::string, std::string> &overrides,
                                                RaiseComparison comparison,
                                                std::string &digest) {
      if (overrides.empty()) {
        digest = digestOf(baseOutput, comparison);
        return true;
      }
      const ScopedSourceOverrides scope(overrides);
      CompilePipelineRunConfig probeConfig;
      probeConfig.sourceCache = sourceCache;
      probeConfig.skipOutlineEmit = true;
      probeConfig.skipSemanticProductForNonConsumingPath =
          (comparison != RaiseComparison::Inferred);
      CompilePipelineErrorStage variantStage = CompilePipelineErrorStage::None;
      std::string variantError;
      CompilePipelineResult variant =
          runCompilePipelineResult(compileOptions, probeConfig, variantStage, variantError);
      if (const auto *success = std::get_if<CompilePipelineSuccessResult>(&variant)) {
        digest = digestOf(success->output, comparison);
        return true;
      }
      return false;
    };
    const std::unordered_set<std::string> candidateMethodNames =
        collectRaiseLintCandidateMethodNames(baseOutput);
    const unsigned maxWorkers = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
    const RaiseLintResult raiseResult = runRaiseLint(
        {RaiseLintFile{path, textToFormat}}, canonicalize, &candidateMethodNames, maxWorkers);
    if (!raiseResult.error.empty()) {
      return fail(err, options, raiseResult.error);
    }
    bool raiseChanged = false;
    const std::string raised =
        applyNonOverlappingFindings(textToFormat, raiseResult.findings, raiseChanged);
    if (raiseChanged) {
      const ScopedSourceOverrides scope({{sourceOverrideKey(path), raised}});
      CompilePipelineRunConfig raisedConfig;
      raisedConfig.sourceCache = sourceCache;
      raisedConfig.skipOutlineEmit = true;
      raisedConfig.skipSemanticProductForNonConsumingPath = false;
      CompilePipelineErrorStage raisedStage = CompilePipelineErrorStage::None;
      std::string raisedError;
      CompilePipelineResult raisedCompile =
          runCompilePipelineResult(compileOptions, raisedConfig, raisedStage, raisedError);
      const auto *raisedSuccess = std::get_if<CompilePipelineSuccessResult>(&raisedCompile);
      if (raisedSuccess == nullptr) {
        return fail(err,
                    options,
                    "applying raise lint fixes to " + path +
                        " produced a program that does not compile; it is left as it is");
      }
      textToFormat = raised;
      preFormatCanonical = canonicalProgramText(raisedSuccess->output);
    }
  }

  const SourceFormatResult formatted = formatSourceText(textToFormat);
  if (!formatted.error.empty()) {
    return fail(err,
                options,
                path + ":" + std::to_string(formatted.line) + ":" +
                    std::to_string(formatted.column) + ": " + formatted.error);
  }
  if (formatted.text != textToFormat) {
    const ScopedSourceOverrides scope({{sourceOverrideKey(path), formatted.text}});
    CompilePipelineRunConfig variantConfig;
    variantConfig.sourceCache = sourceCache;
    variantConfig.skipOutlineEmit = true;
    variantConfig.skipSemanticProductForNonConsumingPath = false;
    CompilePipelineErrorStage variantStage = CompilePipelineErrorStage::None;
    std::string variantError;
    CompilePipelineResult variant =
        runCompilePipelineResult(compileOptions, variantConfig, variantStage, variantError);
    const auto *success = std::get_if<CompilePipelineSuccessResult>(&variant);
    if (success == nullptr || canonicalProgramText(success->output) != preFormatCanonical) {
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
