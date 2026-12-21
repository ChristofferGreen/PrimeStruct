#include "primec/pipeline/ProveCommand.h"

#include "ProveSolver.h"
#include "primec/frontend/ExpandedSource.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/ProveVc.h"
#include "primec/support/Diagnostics.h"
#include "primec/support/SourceLocationMapper.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <variant>

namespace primec {
namespace {

// The `[prove]` definitions of the program's own files (not the stdlib's).
std::vector<std::string> ownProveTargets(const CompilePipelineOutput &output) {
  const SourceLocationMapper mapper(output.expandedSource);
  std::vector<std::string> targets;
  const std::vector<std::string> proving = proveTargetPaths(output.parsedDefinitions);
  for (const Definition &definition : output.parsedDefinitions) {
    if (definition.sourceLine <= 0 || !std::binary_search(proving.begin(), proving.end(), definition.fullPath)) {
      continue;
    }
    const std::optional<SourceUnitLocation> location =
        mapper.mapExpandedSourceLocation(definition.sourceLine, definition.sourceColumn);
    if (location.has_value() &&
        (location->unitKind == SourceUnitKind::Primary || location->unitKind == SourceUnitKind::Import)) {
      targets.push_back(definition.fullPath);
    }
  }
  std::sort(targets.begin(), targets.end());
  targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
  return targets;
}

DiagnosticSpan spanOf(const SourceLocationMapper &mapper, int line, int column) {
  DiagnosticSpan span;
  if (line > 0) {
    if (const std::optional<SourceUnitLocation> location = mapper.mapExpandedSourceLocation(line, column)) {
      span.file = location->file;
      span.line = location->line;
      span.column = location->column;
      span.endLine = location->line;
      span.endColumn = location->column;
    }
  }
  return span;
}

std::string whereText(const DiagnosticSpan &span) {
  if (span.line <= 0) {
    return std::string();
  }
  return " (" + span.file + ":" + std::to_string(span.line) + ":" + std::to_string(span.column) + ")";
}

struct Tally {
  size_t proved = 0;
  size_t failed = 0;
  size_t unknown = 0;
  size_t unsupported = 0;
};

} // namespace

int runProveCommand(const Options &options, std::ostream &out, std::ostream &err) {
  Options moduleOptions = options;
  // A module compile: no entry point is needed, the validation runs in full.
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
  const CompilePipelineOutput &output = std::get<CompilePipelineSuccessResult>(base).output;
  const std::vector<std::string> targets = ownProveTargets(output);
  if (targets.empty()) {
    out << "no [prove] functions\n";
    return 0;
  }
  ProveSettings settings;
  settings.rlimit = options.proveRlimit;
  const std::vector<ProveScript> scripts = generateProveScripts(output.parsedDefinitions, targets, settings);
  const SourceLocationMapper mapper(output.expandedSource);

  if (options.emitSmt) {
    for (size_t i = 0; i < scripts.size(); ++i) {
      if (i > 0) {
        out << "\n";
      }
      out << scripts[i].text;
      for (const ProveObligation &obligation : scripts[i].obligations) {
        if (obligation.unsupported) {
          out << "; not expressible: " << obligation.description << "\n";
        }
      }
    }
    return 0;
  }

  const char *pathVariable = std::getenv("PATH");
  const std::optional<prove::SolverInfo> solver =
      prove::findSolver(options.proveSolver, pathVariable == nullptr ? std::string() : std::string(pathVariable));
  if (!solver.has_value()) {
    err << "primec --prove: no SMT solver found "
        << (options.proveSolver.empty() ? "on PATH (looked for z3 and cvc5)" : "for " + options.proveSolver)
        << "; install one, or use --emit-smt to print the verification conditions\n";
    return 2;
  }

  Tally tally;
  std::vector<DiagnosticRecord> records;
  for (const ProveScript &script : scripts) {
    std::vector<std::string> answers;
    bool solverRan = false;
    const bool needsSolver = std::any_of(script.obligations.begin(), script.obligations.end(),
                                         [](const ProveObligation &o) { return !o.unsupported; });
    if (needsSolver) {
      std::string solverOutput;
      std::string solverError;
      if (!prove::runSolver(*solver, script.text, solverOutput, solverError)) {
        err << "primec --prove: " << solverError << "\n";
        return 2;
      }
      std::string problem;
      answers = prove::parseSolverAnswers(solverOutput, problem);
      const size_t expected = static_cast<size_t>(std::count_if(
          script.obligations.begin(), script.obligations.end(), [](const ProveObligation &o) { return !o.unsupported; }));
      if (!problem.empty()) {
        err << "primec --prove: " << solver->name << " rejected the script of " << script.path << ": " << problem << "\n";
        return 2;
      }
      if (answers.size() != expected) {
        err << "primec --prove: " << solver->name << " gave " << answers.size() << " answers for " << expected
            << " obligations of " << script.path << "\n";
        return 2;
      }
      solverRan = true;
    }
    (void)solverRan;
    size_t next = 0;
    for (const ProveObligation &obligation : script.obligations) {
      std::string status;
      if (obligation.unsupported) {
        status = "unsupported";
        ++tally.unsupported;
      } else {
        const std::string &answer = answers[next++];
        status = answer == "unsat" ? "proved" : answer == "sat" ? "failed" : "unknown";
        (status == "proved" ? tally.proved : status == "failed" ? tally.failed : tally.unknown) += 1;
      }
      const DiagnosticSpan span = spanOf(mapper, obligation.line, obligation.column);
      out << status << " " << script.path << ": " << obligation.kind << ": " << obligation.description
          << whereText(span) << "\n";
      if (status != "proved" && options.emitDiagnostics) {
        std::vector<std::string> notes = {"function: " + script.path, "obligation: " + obligation.kind};
        records.push_back(makeDiagnosticRecord(
            DiagnosticCode::RuntimeError,
            (status == "unsupported" ? "cannot prove " : "not proved: ") + obligation.description,
            options.inputPath,
            notes,
            span.line > 0 ? &span : nullptr));
      }
    }
    for (const std::string &reason : script.assumptions) {
      out << "assumed " << script.path << ": " << reason << "\n";
    }
    if (script.bounded) {
      out << "bounded " << script.path << ": loops are unrolled " << script.bound
          << " times; longer executions are not considered\n";
    }
  }
  if (options.emitDiagnostics && !records.empty()) {
    err << encodeDiagnosticsJson(records) << "\n";
  }
  out << (tally.proved + tally.failed + tally.unknown + tally.unsupported) << " obligations: " << tally.proved
      << " proved, " << tally.failed << " failed, " << tally.unknown << " unknown, " << tally.unsupported
      << " unsupported\n";
  return tally.failed + tally.unknown + tally.unsupported == 0 ? 0 : 1;
}

} // namespace primec
