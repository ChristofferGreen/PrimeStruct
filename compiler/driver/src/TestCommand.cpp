#include "primec/pipeline/TestCommand.h"

#include "primec/semantics/StructLikeDefinition.h"
#include "primec/semantics/TestTransform.h"
#include "primec/frontend/ExpandedSource.h"
#include "primec/hir/HirLowerer.h"
#include "primec/ir/IrLowerer.h"
#include "primec/ir/IrPreparation.h"
#include "primec/pipeline/BuildRunner.h"
#include "primec/pipeline/LibraryLink.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/support/Diagnostics.h"
#include "primec/support/SourceLocationMapper.h"
#include "TestCoverage.h"
#include "TestModule.h"
#include "PropertyTest.h"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <string>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <thread>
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
  if (!lowerer.lower(*hirModule,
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

bool discoverTestFiles(const std::vector<std::string> &inputs,
                       std::vector<std::string> &files,
                       std::string &error) {
  files.clear();
  std::set<std::string> seen;
  std::error_code ec;

  auto addUnique = [&](const std::filesystem::path &path) {
    const std::filesystem::path abs = std::filesystem::absolute(path, ec);
    const std::string normalized = (ec ? path : abs).lexically_normal().string();
    ec.clear();
    if (seen.insert(normalized).second) {
      files.push_back(normalized);
    }
  };

  for (const std::string &input : inputs) {
    const std::filesystem::path path(input);
    if (!std::filesystem::exists(path, ec) || ec) {
      error = "test path does not exist: " + input;
      return false;
    }
    if (std::filesystem::is_regular_file(path, ec) && !ec) {
      addUnique(path);
      continue;
    }
    if (std::filesystem::is_directory(path, ec) && !ec) {
      std::vector<std::filesystem::path> found;
      for (const std::filesystem::directory_entry &entry :
           std::filesystem::recursive_directory_iterator(path, ec)) {
        if (ec) {
          error = "failed to scan directory " + input + ": " + ec.message();
          return false;
        }
        if (!entry.is_regular_file(ec) || ec) {
          ec.clear();
          continue;
        }
        const std::string name = entry.path().filename().string();
        if (name.size() >= 11 && name.compare(name.size() - 11, 11, "_test.prime") == 0) {
          found.push_back(entry.path());
        }
      }
      if (found.empty()) {
        error = "no *_test.prime files found in directory: " + input;
        return false;
      }
      std::sort(found.begin(), found.end());
      for (const std::filesystem::path &testFile : found) {
        addUnique(testFile);
      }
      continue;
    }
    error = "unsupported test path: " + input;
    return false;
  }

  std::sort(files.begin(), files.end());
  if (files.empty()) {
    error = "no test files found";
    return false;
  }
  return true;
}

int runParallelTestCommand(const std::string &selfPath,
                           const Options &options,
                           const std::vector<std::string> &files,
                           std::ostream &out,
                           std::ostream &err) {
  if (files.empty()) {
    err << "primec --test: no test files to run\n";
    return 2;
  }
  if (selfPath.empty()) {
    err << "primec --test: cannot locate primec executable for parallel workers\n";
    return 2;
  }

  struct FileResult {
    int exitCode = 0;
    std::string capturedOut;
    std::string capturedErr;
  };
  std::vector<FileResult> results(files.size());

  const unsigned hardware = std::thread::hardware_concurrency();
  const size_t defaultJobs = hardware > 0 ? static_cast<size_t>(hardware) : 1;
  const size_t requestedJobs =
      options.testJobs > 0 ? static_cast<size_t>(options.testJobs) : defaultJobs;
  const size_t workerCount = std::max<size_t>(1, std::min(requestedJobs, files.size()));

  std::atomic<size_t> nextIndex{0};
  auto worker = [&]() {
    while (true) {
      const size_t idx = nextIndex.fetch_add(1);
      if (idx >= files.size()) {
        break;
      }
      std::vector<std::string> cmd;
      cmd.push_back(selfPath);
      cmd.push_back("--test");
      if (options.optimization.levelSpecified) {
        cmd.push_back("-O" + std::to_string(options.optimization.level));
      }
      if (options.testSeed != 1) {
        cmd.push_back("--test-seed");
        cmd.push_back(std::to_string(options.testSeed));
      }
      if (options.testTrials != 100) {
        cmd.push_back("--test-trials");
        cmd.push_back(std::to_string(options.testTrials));
      }
      if (options.emitDiagnostics) {
        cmd.push_back("--emit-diagnostics");
      }
      for (const std::string &importPath : options.importPaths) {
        cmd.push_back("--import-path");
        cmd.push_back(importPath);
      }
      for (const std::string &runtime : options.runtimes) {
        cmd.push_back("--runtime=" + runtime);
      }
      for (const std::string &arg : options.linkArgs) {
        cmd.push_back("--link-arg=" + arg);
      }
      cmd.push_back(files[idx]);
      FileResult &result = results[idx];
      result.exitCode = runProgramCaptured(cmd, "", result.capturedOut, result.capturedErr);
    }
  };

  std::vector<std::thread> threads;
  threads.reserve(workerCount);
  for (size_t i = 0; i < workerCount; ++i) {
    threads.emplace_back(worker);
  }
  for (std::thread &thread : threads) {
    thread.join();
  }

  size_t failed = 0;
  for (size_t i = 0; i < files.size(); ++i) {
    const FileResult &result = results[i];
    const bool passed = result.exitCode == 0;
    if (passed) {
      out << "pass " << files[i] << "\n";
    } else {
      ++failed;
      out << "fail " << files[i] << "\n";
      if (!result.capturedOut.empty()) {
        out << result.capturedOut;
        if (result.capturedOut.back() != '\n') {
          out << "\n";
        }
      }
      if (!result.capturedErr.empty()) {
        err << result.capturedErr;
        if (result.capturedErr.back() != '\n') {
          err << "\n";
        }
      }
    }
  }
  if (failed == 0) {
    out << files.size() << "/" << files.size() << " test files passed\n";
    return 0;
  }
  out << (files.size() - failed) << " passed, " << failed << " failed (" << files.size()
      << " test files)\n";
  return 1;
}

} // namespace primec
