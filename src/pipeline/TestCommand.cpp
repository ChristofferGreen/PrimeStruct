#include "primec/pipeline/TestCommand.h"

#include "../semantics/TestTransform.h"
#include "primec/frontend/ExpandedSource.h"
#include "primec/ir/IrPreparation.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/support/SourceLocationMapper.h"

#include <algorithm>
#include <string>
#include <cstdio>
#include <variant>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace primec {
namespace {

// The paths of the `[test]` definitions in the program's own files, sorted.
std::vector<std::string> ownTestPaths(const CompilePipelineOutput &output) {
  const SourceLocationMapper mapper(output.expandedSource);
  std::vector<std::string> paths;
  for (const Definition &definition : output.program.definitions) {
    if (!semantics::isDeclaredTest(definition) || definition.sourceLine <= 0) {
      continue;
    }
    const std::optional<SourceUnitLocation> location =
        mapper.mapExpandedSourceLocation(definition.sourceLine, definition.sourceColumn);
    if (location.has_value() && (location->unitKind == SourceUnitKind::Primary ||
                                 location->unitKind == SourceUnitKind::Import)) {
      paths.push_back(definition.fullPath);
    }
  }
  std::sort(paths.begin(), paths.end());
  paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
  return paths;
}

// What a test wrote to standard error while it ran: a fault of the VM (a failed `require`, an index out of range)
// prints its text there and ends the run with status 3.
class StderrCapture {
public:
  StderrCapture() {
#if defined(__unix__) || defined(__APPLE__)
    file_ = std::tmpfile();
    if (file_ != nullptr) {
      std::fflush(stderr);
      saved_ = ::dup(2);
      if (saved_ < 0 || ::dup2(::fileno(file_), 2) < 0) {
        finish();
      }
    }
#endif
  }
  ~StderrCapture() {
    finish();
  }
  // Restores standard error and returns the captured text without its trailing newline.
  std::string finish() {
    std::string text;
#if defined(__unix__) || defined(__APPLE__)
    if (file_ != nullptr) {
      std::fflush(stderr);
      if (saved_ >= 0) {
        ::dup2(saved_, 2);
        ::close(saved_);
        saved_ = -1;
      }
      std::rewind(file_);
      char buffer[512];
      size_t count = 0;
      while ((count = std::fread(buffer, 1, sizeof(buffer), file_)) > 0) {
        text.append(buffer, count);
      }
      std::fclose(file_);
      file_ = nullptr;
    }
#endif
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
      text.pop_back();
    }
    return text;
  }

private:
  std::FILE *file_ = nullptr;
  int saved_ = -1;
};

struct TestOutcome {
  bool passed = false;
  std::string reason;
};

// Compiles the program with `path` as the entry point and runs it on the VM.
TestOutcome
runOneTest(const Options &options, const IrBackend &vmBackend, const std::string &path) {
  Options testOptions = options;
  testOptions.runTests = false;
  testOptions.emitKind = "vm";
  testOptions.entryPath = path;
  testOptions.dumpStage.clear();
  testOptions.dumpDefinition.clear();
  testOptions.skipSemanticProductForNonConsumingPath = false;
  TestOutcome outcome;

  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  std::string error;
  CompilePipelineResult compiled = runCompilePipelineResult(testOptions, stage, error);
  if (const auto *failure = std::get_if<CompilePipelineFailureResult>(&compiled)) {
    outcome.reason = describeCompilePipelineFailure(*failure).message;
    return outcome;
  }
  CompilePipelineOutput &output = std::get<CompilePipelineSuccessResult>(compiled).output;
  IrModule ir;
  IrPreparationFailure preparationFailure;
  if (!prepareIrModule(output.program,
                       output.hasSemanticProgram ? &output.semanticProgram : nullptr,
                       testOptions,
                       vmBackend.validationTarget(testOptions),
                       ir,
                       preparationFailure,
                       &output.expandedSource)) {
    outcome.reason = describeIrPreparationFailure(preparationFailure, vmBackend).message;
    return outcome;
  }
  IrBackendEmitOptions emitOptions;
  emitOptions.inputPath = testOptions.inputPath;
  emitOptions.vmScheduleSeed = testOptions.vmScheduleSeed;
  emitOptions.vmThreads = testOptions.vmThreads;
  IrBackendEmitResult result;
  std::string runError;
  StderrCapture capture;
  const bool emitted = vmBackend.emit(ir, emitOptions, result, runError);
  const std::string faultText = capture.finish();
  if (!emitted) {
    outcome.reason = runError.empty() ? "the test stopped" : runError;
    return outcome;
  }
  if (result.exitCode != 0) {
    outcome.reason = faultText.empty() ? "returned " + std::to_string(result.exitCode) : faultText;
    return outcome;
  }
  outcome.passed = true;
  return outcome;
}

} // namespace

int runTestCommand(const Options &options,
                   const IrBackend &vmBackend,
                   std::ostream &out,
                   std::ostream &err) {
  Options moduleOptions = options;
  // A module compile: no entry point is needed to list the tests.
  moduleOptions.emitKind = "outline";
  moduleOptions.runTests = false;
  moduleOptions.dumpStage.clear();
  moduleOptions.dumpDefinition.clear();
  moduleOptions.skipSemanticProductForNonConsumingPath = false;
  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  std::string error;
  CompilePipelineResult base = runCompilePipelineResult(moduleOptions, stage, error);
  if (const auto *failure = std::get_if<CompilePipelineFailureResult>(&base)) {
    return emitCliFailure(err, options, describeCompilePipelineFailure(*failure));
  }
  const std::vector<std::string> paths =
      ownTestPaths(std::get<CompilePipelineSuccessResult>(base).output);
  if (paths.empty()) {
    out << "no tests\n";
    return 0;
  }
  size_t failed = 0;
  for (const std::string &path : paths) {
    const TestOutcome outcome = runOneTest(options, vmBackend, path);
    if (outcome.passed) {
      out << "pass " << path << "\n";
    } else {
      ++failed;
      out << "fail " << path << ": " << outcome.reason << "\n";
    }
    out.flush();
  }
  out << (paths.size() - failed) << " passed, " << failed << " failed\n";
  return failed == 0 ? 0 : 1;
}

} // namespace primec
