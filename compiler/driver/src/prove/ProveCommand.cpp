#include "primec/pipeline/ProveCommand.h"

#include "ProveCache.h"
#include "ProveDiagnose.h"
#include "ProveSolver.h"
#include "primec/backend/IrBackends.h"
#include "primec/frontend/ExpandedSource.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/ProveVc.h"
#include "primec/support/Diagnostics.h"
#include "primec/support/SourceLocationMapper.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <thread>
#include <variant>

namespace primec {
namespace {

// The `[prove]` definitions of the program's own files (not the stdlib's).
std::vector<std::string> ownProveTargets(const CompilePipelineOutput &output) {
  const SourceLocationMapper mapper(output.expandedSource);
  std::vector<std::string> targets;
  const std::vector<std::string> proving = proveTargetPaths(output.parsedDefinitions);
  for (const Definition &definition : output.parsedDefinitions) {
    if (definition.sourceLine <= 0 ||
        !std::binary_search(proving.begin(), proving.end(), definition.fullPath)) {
      continue;
    }
    const std::optional<SourceUnitLocation> location =
        mapper.mapExpandedSourceLocation(definition.sourceLine, definition.sourceColumn);
    if (location.has_value() && (location->unitKind == SourceUnitKind::Primary ||
                                 location->unitKind == SourceUnitKind::Import)) {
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
    if (const std::optional<SourceUnitLocation> location =
            mapper.mapExpandedSourceLocation(line, column)) {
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
  return " (" + span.file + ":" + std::to_string(span.line) + ":" + std::to_string(span.column) +
         ")";
}

// The most failed obligations of a run that get a diagnosis (the rest keep the plain record).
constexpr size_t MaxDiagnosed = 16;

struct Tally {
  size_t proved = 0;
  size_t failed = 0;
  size_t unknown = 0;
  size_t unsupported = 0;
  // Vacuity: a `require` no input satisfies (a failure) and an `ensure` that cannot fail (a warning).
  size_t contradictory = 0;
  size_t tautological = 0;
};

// `--prove-strict`: the proof may not rest on an `assume` or stop at a bound. True when something was rejected.
bool rejectUnderStrict(const std::vector<ProveScript> &scripts, std::ostream &out) {
  size_t rejected = 0;
  for (const ProveScript &script : scripts) {
    for (const std::string &reason : script.assumptions) {
      out << "rejected " << script.path << ": assume(\"" << reason
          << "\") is not allowed with --prove-strict\n";
      ++rejected;
    }
    if (script.bounded) {
      out << "rejected " << script.path << ": [prove(bounded(" << script.bound
          << "))] is not allowed with --prove-strict\n";
      ++rejected;
    }
  }
  if (rejected > 0) {
    out << rejected << " rejected by --prove-strict\n";
  }
  return rejected > 0;
}

// `<dir of the file>/.ps/proof-cache`.
std::filesystem::path proofCacheDirectory(const std::string &inputPath) {
  std::error_code ec;
  const std::filesystem::path absolute = std::filesystem::absolute(inputPath, ec);
  return (ec ? std::filesystem::path(inputPath) : absolute).parent_path() / ".ps" / "proof-cache";
}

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
  const std::vector<ProveScript> scripts =
      generateProveScripts(output.parsedDefinitions, targets, settings);
  const SourceLocationMapper mapper(output.expandedSource);

  if (options.proveStrict && rejectUnderStrict(scripts, out)) {
    return 1;
  }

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
  const std::optional<prove::SolverInfo> solver = prove::findSolver(
      options.proveSolver, pathVariable == nullptr ? std::string() : std::string(pathVariable));
  if (!solver.has_value()) {
    err << "primec --prove: no SMT solver found "
        << (options.proveSolver.empty() ? "on PATH (looked for z3 and cvc5)"
                                        : "for " + options.proveSolver)
        << "; install one, or use --emit-smt to print the verification conditions\n";
    return 2;
  }

  const prove::ProofCache cache(proofCacheDirectory(options.inputPath));
  const bool useCache = !options.proveNoCache;
  struct ScriptSolveResult {
    std::vector<std::string> answers;
    std::string toolError;
  };
  std::vector<ScriptSolveResult> results(scripts.size());
  std::string version;
  if (useCache) {
    const bool anyNeedsSolver =
        std::any_of(scripts.begin(), scripts.end(), [](const ProveScript &script) {
          return std::any_of(script.obligations.begin(),
                             script.obligations.end(),
                             [](const ProveObligation &o) { return !o.unsupported; });
        });
    if (anyNeedsSolver) {
      version = prove::solverVersion(*solver);
    }
  }
  auto solveScript = [&](const ProveScript &script) -> ScriptSolveResult {
    ScriptSolveResult result;
    const size_t expected =
        static_cast<size_t>(std::count_if(script.obligations.begin(),
                                          script.obligations.end(),
                                          [](const ProveObligation &o) { return !o.unsupported; }));
    if (expected == 0) {
      return result;
    }
    std::string key;
    // A solver that does not say its version cannot be told apart from another, so nothing is cached for it.
    if (useCache && !version.empty()) {
      key = prove::proofCacheKey(script.text, version, options.proveRlimit);
    }
    if (!key.empty() && cache.lookup(key, expected, result.answers)) {
      return result;
    }
    std::string solverOutput;
    std::string solverError;
    if (!prove::runSolver(*solver, script.text, solverOutput, solverError)) {
      result.toolError = "primec --prove: " + solverError + "\n";
      return result;
    }
    std::string problem;
    result.answers = prove::parseSolverAnswers(solverOutput, problem);
    if (!problem.empty()) {
      result.toolError = "primec --prove: " + solver->name + " rejected the script of " +
                         script.path + ": " + problem + "\n";
      return result;
    }
    if (result.answers.size() != expected) {
      result.toolError = "primec --prove: " + solver->name + " gave " +
                         std::to_string(result.answers.size()) + " answers for " +
                         std::to_string(expected) + " obligations of " + script.path + "\n";
      return result;
    }
    if (!key.empty()) {
      cache.store(key, result.answers);
    }
    return result;
  };
  const size_t hardwareJobs = std::max<size_t>(1, std::thread::hardware_concurrency());
  const size_t effectiveJobs =
      options.proveJobs == 0 ? hardwareJobs : static_cast<size_t>(options.proveJobs);
  if (effectiveJobs == 1 || scripts.size() <= 1) {
    for (size_t i = 0; i < scripts.size(); ++i) {
      results[i] = solveScript(scripts[i]);
      if (!results[i].toolError.empty()) {
        break;
      }
    }
  } else {
    const size_t workerCount = std::min(effectiveJobs, scripts.size());
    std::atomic<size_t> nextIndex{0};
    std::atomic<bool> failed{false};
    std::vector<std::thread> workers;
    workers.reserve(workerCount);
    for (size_t w = 0; w < workerCount; ++w) {
      workers.emplace_back([&]() {
        for (;;) {
          if (failed.load(std::memory_order_relaxed)) {
            return;
          }
          const size_t i = nextIndex.fetch_add(1, std::memory_order_relaxed);
          if (i >= scripts.size()) {
            return;
          }
          results[i] = solveScript(scripts[i]);
          if (!results[i].toolError.empty()) {
            failed.store(true, std::memory_order_relaxed);
            return;
          }
        }
      });
    }
    for (std::thread &worker : workers) {
      worker.join();
    }
  }
  Tally tally;
  std::vector<DiagnosticRecord> records;
  // `--emit-diagnostics` replays what the solver answers on the VM: a few failed obligations only, each costs a solver run
  // and a compile.
  const IrBackend *vmBackend = options.emitDiagnostics ? findIrBackend("vm") : nullptr;
  size_t diagnosed = 0;
  for (size_t scriptIndex = 0; scriptIndex < scripts.size(); ++scriptIndex) {
    const ProveScript &script = scripts[scriptIndex];
    if (!results[scriptIndex].toolError.empty()) {
      err << results[scriptIndex].toolError;
      return 2;
    }
    const std::vector<std::string> &answers = results[scriptIndex].answers;
    size_t next = 0;
    // The `ensure` checks of a contradictory precondition are all `unsat` too: that is not a second finding.
    bool contradictory = false;
    for (const ProveObligation &obligation : script.obligations) {
      std::string status;
      if (obligation.unsupported) {
        status = "unsupported";
        ++tally.unsupported;
      } else if (obligation.expectSat) {
        const std::string &answer = answers[next++];
        const bool isRequire = obligation.kind == "vacuity-require";
        const DiagnosticSpan span = spanOf(mapper, obligation.line, obligation.column);
        if (answer == "sat" || (contradictory && !isRequire)) {
          continue;
        }
        contradictory = contradictory || (isRequire && answer == "unsat");
        const std::string what =
            answer == "unsat"
                ? (isRequire ? "no input satisfies the " + obligation.description +
                                   ": contradictory precondition"
                             : obligation.description + " cannot fail: tautological postcondition")
                : "could not decide whether " + obligation.description + " can " +
                      (isRequire ? "hold" : "fail");
        const bool error = answer == "unsat" && isRequire;
        out << (error ? "vacuous " : "warning ") << script.path << ": " << obligation.kind << ": "
            << what << whereText(span) << "\n";
        if (answer == "unsat") {
          ++(isRequire ? tally.contradictory : tally.tautological);
        }
        if (options.emitDiagnostics) {
          DiagnosticRecord record =
              makeDiagnosticRecord(DiagnosticCode::RuntimeError,
                                   what,
                                   options.inputPath,
                                   {"function: " + script.path, "obligation: " + obligation.kind},
                                   span.line > 0 ? &span : nullptr);
          record.severity = error ? "error" : "warning";
          records.push_back(record);
        }
        continue;
      } else {
        const std::string &answer = answers[next++];
        status = answer == "unsat" ? "proved" : answer == "sat" ? "failed" : "unknown";
        (status == "proved"   ? tally.proved
         : status == "failed" ? tally.failed
                              : tally.unknown) += 1;
      }
      const DiagnosticSpan span = spanOf(mapper, obligation.line, obligation.column);
      out << status << " " << script.path << ": " << obligation.kind << ": "
          << obligation.description << whereText(span) << "\n";
      if (status != "proved" && options.emitDiagnostics) {
        std::vector<std::string> notes = {"function: " + script.path,
                                          "obligation: " + obligation.kind};
        if (status != "unsupported" && diagnosed < MaxDiagnosed) {
          ++diagnosed;
          prove::DiagnoseRequest request;
          request.options = &options;
          request.vmBackend = vmBackend;
          request.program = &output.program;
          request.script = &script;
          request.obligation = &obligation;
          request.solver = &*solver;
          request.answer = status == "failed" ? "sat" : "unknown";
          prove::Diagnosis diagnosis;
          if (prove::diagnoseObligation(request, diagnosis)) {
            // The message stays what it was; the class and what was found are in the notes and in `proof`.
            notes.push_back("diagnosis: " + diagnosis.message);
            notes.insert(notes.end(), diagnosis.notes.begin(), diagnosis.notes.end());
            DiagnosticRecord record = makeDiagnosticRecord(DiagnosticCode::RuntimeError,
                                                           "not proved: " + obligation.description,
                                                           options.inputPath,
                                                           notes,
                                                           span.line > 0 ? &span : nullptr);
            record.proof = diagnosis.proofJson;
            records.push_back(record);
            continue;
          }
        }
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
  out << (tally.proved + tally.failed + tally.unknown + tally.unsupported)
      << " obligations: " << tally.proved << " proved, " << tally.failed << " failed, "
      << tally.unknown << " unknown, " << tally.unsupported << " unsupported\n";
  if (tally.contradictory + tally.tautological > 0) {
    out << "vacuity: " << tally.contradictory << " contradictory preconditions, "
        << tally.tautological << " tautological postconditions\n";
  }
  return tally.failed + tally.unknown + tally.unsupported + tally.contradictory == 0 ? 0 : 1;
}

} // namespace primec
