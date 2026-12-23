#include "primec/support/CliUsage.h"

#include "primec/support/Diagnostics.h"
#include "primec/support/EmitKind.h"

#include <iomanip>
#include <iostream>
#include <string_view>

namespace primec {

namespace {

constexpr int FlagColumn = 40;

void flagLine(std::ostream &err, std::string_view flag, std::string_view desc) {
  if (desc.empty()) {
    err << "  " << flag << "\n";
  } else if (static_cast<int>(flag.size()) >= FlagColumn - 2) {
    err << "  " << flag << "\n" << std::string(FlagColumn + 2, ' ') << desc << "\n";
  } else {
    err << "  " << std::left << std::setw(FlagColumn) << std::string(flag) << desc << "\n";
  }
}

void flagOnly(std::ostream &err, std::string_view flag) {
  err << "  " << flag << "\n";
}

void blankLine(std::ostream &err) {
  err << "\n";
}

void printTransformsSection(std::ostream &err) {
  err << "Transforms:\n";
  flagLine(err, "--text-transforms <list>", "Enable specific text transforms");
  flagLine(err, "--text-transform-rules <rules>", "Text transform rule overrides");
  flagLine(err, "--semantic-transforms <list>", "Enable specific semantic transforms");
  flagLine(err, "--semantic-transform-rules <rules>", "Semantic transform rule overrides");
  flagLine(err, "--transform-list <list>", "Enable transforms by name (text + semantic)");
  flagLine(err, "--no-text-transforms", "Disable all text transforms");
  flagLine(err, "--no-semantic-transforms", "Disable all semantic transforms");
  flagLine(err, "--no-transforms", "Disable all transforms");
  flagLine(err, "--list-transforms", "List available transforms and exit");
  blankLine(err);
}

void printDiagnosticsSection(std::ostream &err) {
  err << "Diagnostics:\n";
  flagLine(err, "--emit-diagnostics", "Emit machine-readable JSON diagnostics on stderr");
  flagLine(
      err, "--collect-diagnostics", "Collect diagnostics instead of stopping at the first error");
  flagLine(err,
           "--lint=raise",
           "Warn, with a replacement, about constructs a plainer spelling lowers identically; with "
           "--emit=outline "
           "write the outline with the raisable and low-level counts");
  flagLine(
      err,
      "--lint=format",
      "Warn about each file that is not in its canonical layout, with the formatted text as the "
      "fix");
  flagLine(err,
           "--format",
           "Print the file in its canonical layout keeping comments (with --write, rewrite it; "
           "with --lint=raise, apply raise-lint fixes first)");
  flagLine(err,
           "--test",
           "Run every [test] definition of the program on the VM and report pass or fail");
  flagLine(err,
           "--test-seed <n>",
           "With --test, the seed of the inputs of parameterized tests (default 1)");
  flagLine(err,
           "--test-trials <n>",
           "With --test, the inputs each parameterized test runs on (default 100)");
  flagLine(err,
           "--prove",
           "Prove the [prove] functions with an SMT solver (z3, then cvc5, on PATH) and report "
           "each obligation");
  flagLine(err,
           "--emit-smt",
           "With --prove, print the SMT-LIB2 verification conditions instead of running a solver");
  flagLine(err,
           "--prove-strict",
           "With --prove, reject any assume(...) and any [prove(bounded(N))] (the mode of CI and "
           "release)");
  flagLine(err,
           "--prove-no-cache",
           "With --prove, do not read or write .ps/proof-cache/ next to the file");
  flagLine(err,
           "--prove-rlimit <n>",
           "With --prove, the step budget of each solver check (default 5000000; a count of steps, "
           "not a time)");
  flagLine(err,
           "--prove-solver <name-or-path>",
           "With --prove, the solver to run instead of the first of z3 and cvc5 found on PATH");
  flagLine(err,
           "--prove-jobs <n>",
           "With --prove, max parallel SMT solver processes (default 0: hardware concurrency)");
  flagLine(err,
           "--coverage <file>",
           "With --emit=outline, merge the coverage document of --test --emit-coverage into the "
           "outline");
  flagLine(
      err,
      "--emit-coverage",
      "With --test, write the instruction hit counts per definition as JSON (to -o, else stdout)");
  blankLine(err);
}

void printOptimizationSection(std::ostream &err) {
  err << "Optimization:\n";
  flagLine(err,
           "-O0|-O1|-O2|-O3",
           "Optimization level (default: -O2 for runs and executables, -O0 otherwise)");
  flagLine(err, "--opt-pass <name>", "Enable one optimization pass");
  flagLine(err, "--no-opt-pass <name>", "Disable one optimization pass");
  flagLine(err, "--opt-list", "List optimization passes and exit");
  flagLine(
      err,
      "--c-layout-structs",
      "With --emit=optcpp or optexe: flat layout(c) struct locals are kept in C layout (fields "
      "at their C offsets and widths); this is the default for those targets");
  flagLine(err, "--opt-report", "Print a per-pass report on stderr");
  flagLine(err, "--opt-verify-each", "Re-validate the IR after every pass");
  flagLine(err,
           "--erase-proved-checks",
           "Erase runtime checks proved infeasible by Tier 1 SSA range analysis (opt-in)");
  blankLine(err);
}

void printEffectsAndIrSection(std::ostream &err) {
  err << "Effects / IR:\n";
  flagLine(err, "--default-effects <list>", "Default effect set for definitions without one");
  flagLine(err, "--profile <program|build>", "Defaults of a normal program or of a build script");
  flagLine(err, "--allow-effects <list>", "Reject effects of user code outside the list");
  flagLine(err, "--allow-import <list>", "Reject stdlib imports of user code outside the prefixes");
  flagLine(err, "--emit-deps <file>", "Write the source files the compile read, one per line");
  flagLine(
      err, "--emit-uses <file>", "Write the library symbols the compile resolved, one per line");
  flagLine(
      err, "--outline-stdlib", "With --emit=outline, list every stdlib definition of the program");
  flagLine(err, "--ir-inline", "Inline eligible calls during IR lowering");
  flagLine(err, "--vm-schedule-seed <n>", "Run VM tasks under the schedule seed n picks");
  flagLine(err, "--vm-threads", "Run each VM task on an OS thread of its own");
  flagLine(
      err, "--vm-repeat <n>", "primevm, with --vm-threads: compile once, run the module n times");
  flagLine(err, "--vm-record-sync <path>", "With --vm-threads, write the order of the sync events");
  flagLine(
      err, "--vm-replay-sync <path>", "Run on the deterministic scheduler in a recorded order");
  flagLine(err,
           "--link <module.psir>",
           "primevm: merge a serialized IR module into the program (repeatable)");
  flagLine(err, "--dump-stage <stage>", "Dump a compiler stage and exit; one of:");
  flagLine(err, "", "pre_ast, ast, ast-semantic, semantic-product, hir, type-graph, ir,");
  flagLine(err, "", "ir-lowered, ir-optimized, inline-report");
  flagLine(err, "", "(lowering-facing dumps include semantic-product between");
  flagLine(err, "", "ast-semantic and ir)");
  flagLine(err,
           "--dump-definition <path>",
           "With ast-semantic or ir-lowered: only the definition at <path>");
  flagLine(err, "--dump-instance <n>", "With --dump-definition: instance n (from 0) of a template");
  blankLine(err);
}

void printPassThroughNote(std::ostream &err) {
  err << "Everything after `--` is passed through as program args at runtime.\n";
}

void printPrimecUsage(std::ostream &err) {
  err << "Usage: primec [options] <input.prime> [-- <program args...>]\n";
  err << "       primec build [--dry-run] [dir] [options]   (prints the graph of "
         "dir/make.prime)\n\n";

  err << "Output:\n";
  flagLine(err,
           std::string("--emit=") + std::string(primecEmitKindsUsage()),
           "Output kind (default: native)");
  flagLine(err,
           "--emit=interface|symbols",
           "Print a module's interface text, or its symbol table as JSON, to standard output; the "
           "module needs no entry point");
  flagLine(err,
           "--emit=outline",
           "Print the outline of a program (definitions, signatures, summaries, effects, call "
           "graph) as JSON to standard output");
  flagLine(err,
           "--emit=lib",
           "Write a library archive (-o <name>.psa) of every public definition of a module; "
           "--with-sources adds the "
           "module's .prime files");
  flagLine(err, "-o <output>", "Output file path");
  flagLine(err, "--out-dir <dir>", "Output directory");
  flagLine(err, "--entry /path", "Entry point definition path");
  flagLine(
      err,
      "--link-arg <arg>",
      "Extra argument for the C++ compiler when linking exe/optexe (host libraries); with "
      "--emit=native on macOS, a .dylib the program loads and takes its host functions from; with "
      "--emit=vm and primevm, the libraries and sources of the C functions the program calls");
  flagLine(err, "--wasm-profile wasi|browser", "Wasm host profile (with --emit=wasm)");
  blankLine(err);

  err << "Imports:\n";
  flagLine(err, "--import-path <dir>, -I <dir>", "Add an import search directory");
  flagLine(err,
           "--library <name>.psa",
           "Compile against a library archive (repeatable): import</root> reads its interface and "
           "the program is linked with its code");
  blankLine(err);

  printTransformsSection(err);
  printDiagnosticsSection(err);
  printOptimizationSection(err);
  printEffectsAndIrSection(err);

  err << "Benchmarking (semantic phase):\n";
  flagOnly(err, "--benchmark-semantic-phase-counters");
  flagOnly(err, "--benchmark-semantic-allocation-counters");
  flagOnly(err, "--benchmark-semantic-rss-checkpoints");
  flagOnly(err, "--benchmark-semantic-disable-method-target-memoization");
  flagOnly(err, "--benchmark-semantic-graph-local-auto-legacy-key-shadow");
  flagOnly(err, "--benchmark-semantic-graph-local-auto-legacy-side-channel-shadow");
  flagOnly(err, "--benchmark-semantic-disable-graph-local-auto-dependency-scratch-pmr");
  flagOnly(err, "--benchmark-semantic-definition-validation-workers <n>");
  flagOnly(err, "--benchmark-semantic-repeat-count <n>");
  blankLine(err);

  err << "Benchmarking (IR lowerer):\n";
  flagOnly(err, "--benchmark-ir-lowerer-legacy-collection-branch-counters");
  blankLine(err);

  printPassThroughNote(err);
}

void printPrimevmUsage(std::ostream &err) {
  err << "Usage: primevm [options] <input.prime> [-- <program args...>]\n\n";

  err << "Entry / imports:\n";
  flagLine(err, "--entry /path", "Entry point definition path");
  flagLine(err, "--import-path <dir>, -I <dir>", "Add an import search directory");
  blankLine(err);

  printTransformsSection(err);
  printDiagnosticsSection(err);

  err << "Debugging:\n";
  flagLine(err, "--debug-json", "Emit debugger-facing JSON events on stdout");
  flagLine(
      err, "--debug-json-snapshots [none|stop|all]", "Control snapshot verbosity for --debug-json");
  flagLine(
      err, "--debug-json-state", "Add the typed state snapshot to each stop event of --debug-json");
  flagLine(err, "--debug-trace <path>", "Write an execution trace to <path>");
  flagLine(err, "--debug-dap", "Speak the Debug Adapter Protocol on stdio");
  flagLine(err, "--debug-replay <trace>", "Replay a previously recorded --debug-trace file");
  flagLine(err, "--debug-replay-sequence <n>", "Stop replay at trace sequence number <n>");
  blankLine(err);

  printOptimizationSection(err);
  printEffectsAndIrSection(err);
  printPassThroughNote(err);
}

} // namespace

std::string transformAvailability(const TransformInfo &info) {
  std::string availability;
  if (info.availableInPrimec) {
    availability = "primec";
  }
  if (info.availableInPrimevm) {
    if (!availability.empty()) {
      availability += ",";
    }
    availability += "primevm";
  }
  if (availability.empty()) {
    return "none";
  }
  return availability;
}

void printTransformList(std::ostream &out) {
  out << "name\tphase\taliases\tavailability\n";
  for (const auto &transform : listTransforms()) {
    out << transform.name << '\t' << transformPhaseName(transform.phase) << '\t'
        << transform.aliases << '\t' << transformAvailability(transform) << '\n';
  }
}

int reportArgumentError(std::ostream &err,
                        const Options &options,
                        std::string argError,
                        OptionsParserMode mode) {
  if (options.emitDiagnostics) {
    if (argError.empty()) {
      argError = "invalid arguments";
    }
    const DiagnosticRecord diagnostic =
        makeDiagnosticRecord(DiagnosticCode::ArgumentError, argError, options.inputPath);
    err << encodeDiagnosticsJson({diagnostic}) << "\n";
    return 2;
  }
  if (!argError.empty()) {
    err << "Argument error: " << argError << "\n";
  }
  if (mode == OptionsParserMode::Primevm) {
    printPrimevmUsage(err);
  } else {
    printPrimecUsage(err);
  }
  return 2;
}

} // namespace primec
