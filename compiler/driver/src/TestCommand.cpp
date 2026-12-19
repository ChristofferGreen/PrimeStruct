#include "primec/pipeline/TestCommand.h"

#include "primec/semantics/StructLikeDefinition.h"
#include "primec/semantics/TestTransform.h"
#include "primec/frontend/ExpandedSource.h"
#include "primec/hir/HirLowerer.h"
#include "primec/ir/IrLowerer.h"
#include "primec/ir/IrPreparation.h"
#include "primec/pipeline/LibraryLink.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/support/Diagnostics.h"
#include "primec/support/SourceLocationMapper.h"
#include "TestCoverage.h"
#include "TestModule.h"
#include "PropertyTest.h"

#include <algorithm>
#include <string>
#include <cstdio>
#include <fstream>
#include <map>
#include <variant>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace primec {
namespace {

constexpr const char *LambdaPathMarker = "__lambda";

struct OwnDefinitions {
  // The `[test]` definitions and the other functions of the program's own files, each sorted by path.
  std::vector<std::string> tests;
  std::vector<CoverageDefinition> functions;
  // Where each `[test]` is written, by path, for diagnostics that point at the test.
  std::map<std::string, DiagnosticSpan> testSpans;
};

OwnDefinitions ownDefinitionPaths(const CompilePipelineOutput &output) {
  const SourceLocationMapper mapper(output.expandedSource);
  OwnDefinitions own;
  for (const Definition &definition : output.program.definitions) {
    if (definition.sourceLine <= 0 ||
        definition.fullPath.find(LambdaPathMarker) != std::string::npos) {
      continue;
    }
    const std::optional<SourceUnitLocation> location =
        mapper.mapExpandedSourceLocation(definition.sourceLine, definition.sourceColumn);
    if (!location.has_value() || (location->unitKind != SourceUnitKind::Primary &&
                                  location->unitKind != SourceUnitKind::Import)) {
      continue;
    }
    if (semantics::isDeclaredTest(definition)) {
      own.tests.push_back(definition.fullPath);
      DiagnosticSpan span;
      span.file = location->file;
      span.line = location->line;
      span.column = location->column;
      span.endLine = location->line;
      span.endColumn = location->column;
      own.testSpans[definition.fullPath] = std::move(span);
    } else if (!semantics::isStructLikeDefinition(definition) && definition.templateArgs.empty() &&
               std::none_of(
                   definition.transforms.begin(),
                   definition.transforms.end(),
                   [](const Transform &transform) { return transform.name == "namespace"; })) {
      CoverageDefinition span;
      span.path = definition.fullPath;
      span.file = location->file;
      span.line = location->line;
      span.column = location->column;
      const std::optional<SourceUnitLocation> end =
          mapper.mapExpandedSourceLocation(definition.sourceEndLine, definition.sourceEndColumn);
      if (end.has_value() && end->file == location->file) {
        span.endLine = end->line;
        span.endColumn = end->column;
      } else {
        span.endLine = location->line;
        span.endColumn = location->column;
      }
      own.functions.push_back(std::move(span));
    }
  }
  std::sort(own.tests.begin(), own.tests.end());
  own.tests.erase(std::unique(own.tests.begin(), own.tests.end()), own.tests.end());
  return own;
}

struct TestOutcome {
  bool passed = false;
  std::string reason;
};

// Compiles the program with `path` as the entry point and runs it with `execute`; `coverage` receives the hits when it
// is set.
TestOutcome runOneTest(const Options &options,
                       const IrBackend &vmBackend,
                       const TestExecutor &execute,
                       const std::string &path,
                       TestCoverage *coverage) {
  TestOutcome outcome;
  IrModule ir;
  if (!compileTestModule(
          options, vmBackend, path, coverage != nullptr, std::nullopt, ir, outcome.reason)) {
    return outcome;
  }
  StderrCapture capture;
  const VmTestRunResult run = execute(ir, coverage != nullptr);
  const std::string faultText = capture.finish();
  if (coverage != nullptr) {
    coverage->addRun(path, ir, run);
  }
  if (!run.completed) {
    outcome.reason = run.error.empty() ? "the test stopped" : run.error;
    return outcome;
  }
  if (run.exitCode != 0) {
    outcome.reason = faultText.empty() ? "returned " + std::to_string(run.exitCode) : faultText;
    return outcome;
  }
  outcome.passed = true;
  return outcome;
}

// A definition no test reaches is not in any test's module. Lowers the program once more, with each such function as a
// root of a library (lowered whatever calls it, not run), and takes the sizes from that module. A function a real call
// cannot take (a generic one) stays unsized.
void sizeUnreachedDefinitions(const Options &options,
                              const std::string &entryPath,
                              TestCoverage &coverage) {
  const std::vector<std::string> roots = coverage.unsizedPaths();
  if (roots.empty()) {
    return;
  }
  Options censusOptions = options;
  censusOptions.runTests = false;
  censusOptions.emitKind = "vm";
  censusOptions.entryPath = entryPath;
  censusOptions.dumpStage.clear();
  censusOptions.dumpDefinition.clear();
  censusOptions.skipSemanticProductForNonConsumingPath = false;
  censusOptions.optimization.level = 0;
  censusOptions.optimization.levelSpecified = true;
  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  std::string error;
  CompilePipelineResult compiled = runCompilePipelineResult(censusOptions, stage, error);
  const auto *success = std::get_if<CompilePipelineSuccessResult>(&compiled);
  if (success == nullptr || !success->output.hasSemanticProgram) {
    return;
  }
  const CompilePipelineOutput &output = success->output;
  IrModule module;
  HirModule ownedHirModule;
  const HirModule *hirModule = output.hasHirModule ? &output.hirModule : nullptr;
  if (hirModule == nullptr) {
    if (!lowerAstToHir(output.program, output.semanticProgram, ownedHirModule, error)) {
      return;
    }
    hirModule = &ownedHirModule;
  }
  const IrLowerer lowerer;
  if (!lowerer.lower(output.program,
                     *hirModule,
                     censusOptions.entryPath,
                     censusOptions.defaultEffects,
                     censusOptions.entryDefaultEffects,
                     module,
                     error,
                     nullptr,
                     IrValidationTarget::Vm,
                     &output.expandedSource,
                     nullptr,
                     &roots,
                     false,
                     true)) {
    return;
  }
  coverage.addUnrunInstructions(module);
}

const Definition *findTestDefinition(const Program &program, const std::string &path) {
  for (const Definition &definition : program.definitions) {
    if (definition.fullPath == path) {
      return &definition;
    }
  }
  return nullptr;
}

// Runs a parameterized test and writes its line. With `--emit-diagnostics` a counterexample is also one diagnostic
// record on the error stream. False when the property failed.
bool runProperty(const Options &options,
                 const IrBackend &vmBackend,
                 const TestExecutor &execute,
                 const Program &program,
                 const Definition &definition,
                 const DiagnosticSpan *span,
                 std::ostream &report,
                 std::ostream &err) {
  const PropertyReport result = runPropertyTest(options, vmBackend, execute, program, definition);
  if (result.passed) {
    report << "pass " << definition.fullPath << " (" << result.trials << " trials, seed "
           << result.seed << ")\n";
    return true;
  }
  report << "fail " << definition.fullPath << ": ";
  if (result.counterexample.empty() && result.failingTrial == 0) {
    report << result.reason << "\n";
  } else {
    report << "counterexample " << result.counterexample << " (seed " << result.seed << ", trial "
           << result.failingTrial << ", " << result.shrinkSteps << " shrinks): " << result.reason
           << "\n";
  }
  if (options.emitDiagnostics) {
    const std::string message =
        result.counterexample.empty()
            ? "property test " + definition.fullPath + " failed: " + result.reason
            : "property test " + definition.fullPath + " failed for " + result.counterexample;
    std::vector<std::string> notes;
    notes.push_back("seed: " + std::to_string(result.seed));
    if (!result.counterexample.empty()) {
      notes.push_back("counterexample: " + result.counterexample);
      notes.push_back("failing trial: " + std::to_string(result.failingTrial));
      notes.push_back("shrinks: " + std::to_string(result.shrinkSteps));
    }
    notes.push_back("reason: " + result.reason);
    err << encodeDiagnosticsJson({makeDiagnosticRecord(
               DiagnosticCode::RuntimeError, message, options.inputPath, notes, span)})
        << "\n";
  }
  return false;
}

} // namespace

int runTestCommand(const Options &options,
                   const IrBackend &vmBackend,
                   const TestExecutor &execute,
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
  const OwnDefinitions own =
      ownDefinitionPaths(std::get<CompilePipelineSuccessResult>(base).output);
  const std::vector<std::string> &paths = own.tests;
  // With coverage and no output path the document is the output and the report goes to the error stream.
  std::ostream &report = options.emitCoverage && options.outputPath.empty() ? err : out;
  if (paths.empty() && !options.emitCoverage) {
    report << "no tests\n";
    return 0;
  }
  TestCoverage coverage(own.functions);
  size_t failed = 0;
  const Program &program = std::get<CompilePipelineSuccessResult>(base).output.program;
  for (const std::string &path : paths) {
    const Definition *definition = findTestDefinition(program, path);
    if (definition != nullptr && !definition->parameters.empty()) {
      // A parameterized test is a property: it runs on many generated inputs.
      const auto spanIt = own.testSpans.find(path);
      const DiagnosticSpan *span = spanIt == own.testSpans.end() ? nullptr : &spanIt->second;
      if (!runProperty(options, vmBackend, execute, program, *definition, span, report, err)) {
        ++failed;
      }
      report.flush();
      continue;
    }
    const TestOutcome outcome =
        runOneTest(options, vmBackend, execute, path, options.emitCoverage ? &coverage : nullptr);
    if (outcome.passed) {
      report << "pass " << path << "\n";
    } else {
      ++failed;
      report << "fail " << path << ": " << outcome.reason << "\n";
    }
    report.flush();
  }
  if (paths.empty()) {
    report << "no tests\n";
  } else {
    report << (paths.size() - failed) << " passed, " << failed << " failed\n";
  }
  if (options.emitCoverage) {
    sizeUnreachedDefinitions(options, paths.empty() ? options.entryPath : paths.front(), coverage);
    const std::string document = coverage.toJson(paths);
    if (options.outputPath.empty()) {
      out << document;
    } else {
      std::ofstream file(options.outputPath, std::ios::binary);
      file << document;
      if (!file) {
        err << "primec --test: cannot write " << options.outputPath << "\n";
        return 2;
      }
    }
  }
  return failed == 0 ? 0 : 1;
}

} // namespace primec
