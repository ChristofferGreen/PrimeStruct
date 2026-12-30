#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "primec/support/TextFilterOptions.h"

namespace primec {
enum class DebugJsonSnapshotMode { None, Stop, All };

// IR optimization controls (docs/architecture/OptimizingBackendsPlan.md). Parsed from
// -O0..-O3 and --opt-* flags; optimizeIrModule (primec/ir/IrOptimizer.h) reads
// them. With no -O flag, parseOptions picks -O2 for primevm and for the VM,
// native and optexe/optcpp outputs, and -O0 for everything else (dumps, debug
// sessions, serialized IR, wasm, GLSL, C++).
struct OptimizationOptions {
  // 0..3; the value of the last -O<n> flag on the command line, or the default
  // parseOptions picked for this output.
  uint8_t level = 0;
  // True when a -O<n> flag was given, to tell an explicit -O0 from the default.
  bool levelSpecified = false;
  // Pass names in command-line order. Names are checked against the pass
  // manifest by the optimizer, not by the parser.
  std::vector<std::string> enabledPasses;
  std::vector<std::string> disabledPasses;
  bool verifyEachPass = false;
  bool report = false;
  // `--erase-proved-checks`: opt-in erasure of runtime bounds, contract, and zero-guard checks
  // that Tier 1 (SsaRangeAnalysis) proves infeasible. Off by default; without it the pass never runs.
  bool eraseProvedChecks = false;
};

// --profile: the named set of defaults a run starts from. Program is today's behavior; Build is the sandbox of a
// build script (docs/spec/integration-and-tooling.md, Run profiles).
enum class RunProfile { Program, Build };

struct Options {
  std::string emitKind;
  std::string wasmProfile = "wasi";
  bool listTransforms = false;
  bool listOptimizationPasses = false;
  bool emitDiagnostics = false;
  // `--lint=raise`: report the constructs a plainer spelling lowers identically (docs/spec/integration-and-tooling.md,
  // Raise lint) instead of emitting code.
  bool lintRaise = false;
  // `--lint=format`: report each file whose text differs from its canonical layout as one warning that carries the
  // formatted text as its fix (docs/spec/integration-and-tooling.md, Formatter).
  bool lintFormat = false;
  // `--format` prints the file in its canonical layout, `--format --write` rewrites it (docs/guides/CodeExamples.md, Formatter).
  bool formatSource = false;
  bool formatWrite = false;
  // Sets the flag that `arg` names among `--test`, `--emit-coverage`, `--prove`, `--emit-smt`, `--prove-strict`,
  // `--prove-no-cache`, `--format` and `--write`; false for any other.
  bool setActionFlag(const std::string &arg) {
    bool *const flag = arg == "--test"             ? &runTests
                       : arg == "--emit-coverage"  ? &emitCoverage
                       : arg == "--prove"          ? &runProve
                       : arg == "--emit-smt"       ? &emitSmt
                       : arg == "--prove-strict"   ? &proveStrict
                       : arg == "--prove-no-cache" ? &proveNoCache
                       : arg == "--format"         ? &formatSource
                       : arg == "--write"          ? &formatWrite
                                                   : nullptr;
    if (flag != nullptr) {
      *flag = true;
    }
    return flag != nullptr;
  }
  // `--test`: run the `[test]` definitions of the program on the VM instead of its entry point.
  bool runTests = false;
  // Additional positional inputs (files or directories) accepted when `--test` is set.
  std::vector<std::string> extraInputPaths;
  // `-j <n>` / `--jobs <n>` (with `--test`): parallel worker count; 0 picks hardware concurrency.
  int testJobs = 0;
  // `--test-seed <n>` and `--test-trials <n>` (with `--test`): the seed of the generator of the parameterized tests (the
  // same seed gives the same inputs) and the number of inputs each is run on.
  uint64_t testSeed = 1;
  int testTrials = 100;
  // `--prove`: prove the `[prove]` functions of the program with an SMT solver (docs/spec/integration-and-tooling.md, Proofs).
  bool runProve = false;
  // `--emit-smt` (with `--prove`): print the SMT-LIB2 scripts instead of running a solver.
  bool emitSmt = false;
  // `--prove-strict` (with `--prove`): reject any `assume(...)` and any `[prove(bounded(N))]`, the mode of CI and release.
  bool proveStrict = false;
  // `--prove-no-cache` (with `--prove`): neither read nor write `<dir of the file>/.ps/proof-cache/`.
  bool proveNoCache = false;
  // `--prove-rlimit <n>` (with `--prove`): the step budget of each solver check (a deterministic count, not a time).
  uint64_t proveRlimit = 10000000;
  // `--prove-solver <name-or-path>` (with `--prove`): the solver to run; empty looks for `z3`, then `cvc5`, on `PATH`.
  std::string proveSolver;
  // `--prove-jobs <n>` (with `--prove`): max parallel SMT solver processes; 0 picks hardware concurrency at runtime.
  uint32_t proveJobs = 0;
  // `--emit-coverage` (with `--test`): write the per-definition instruction hit counts of the test run.
  bool emitCoverage = false;
  // `--coverage <file>` (with `--emit=outline`): merge the coverage document `--test --emit-coverage` wrote into the outline.
  std::string coveragePath;
  bool debugJson = false;
  bool debugDap = false;
  // --debug-json-state: a `state` member on each stop event, the typed state snapshot of VmStateSnapshot.h.
  bool debugJsonState = false;
  std::string debugTracePath;
  std::string debugReplayPath;
  std::optional<uint64_t> debugReplaySequence;
  DebugJsonSnapshotMode debugJsonSnapshotMode = DebugJsonSnapshotMode::None;
  // Whether the instruction source map is read by a debugger, or is written into a serialized module a debugger
  // reads later (`--emit=ir`): it then carries the columns of the text the user wrote. An ordinary compile keeps
  // the parser's columns and never builds the offset map that moves them.
  bool wantsUserSourceColumns() const {
    return debugJson || debugDap || !debugTracePath.empty() || emitKind == "ir";
  }
  bool collectDiagnostics = false;
  std::string inputPath;
  // When set, the pipeline compiles this text instead of reading `inputPath`;
  // `inputPath` then only names the primary unit (diagnostics, relative imports).
  std::optional<std::string> inMemorySource;
  std::string outputPath;
  std::string outDir = ".";
  std::string entryPath = "/main";
  bool inlineIrCalls = false;
  // `--c-layout-structs` (with `--emit=optcpp` or `--emit=optexe`): a flat `layout(c)` struct local is kept in C layout
  // (its fields at their C offsets and widths) instead of one slot per field. It is the default of those two targets, so the flag only restates it.
  bool cLayoutStructs = false;
  // `--emit=lib --with-sources`: the archive also holds the module's `.prime` files.
  bool libraryWithSources = false;
  // `--library <name>.psa` (repeatable): the library archives the program is compiled against and linked with
  // (docs/spec/integration-and-tooling.md, Compiling against a library).
  std::vector<std::string> libraryPaths;
  OptimizationOptions optimization;
  std::string dumpStage;
  // `--dump-definition <path>` limits `--dump-stage ast-semantic` and `ir-lowered` to one definition; `--dump-instance <n>`
  // picks one instance of a template (-1: not given).
  std::string dumpDefinition;
  int dumpInstance = -1;
  std::vector<std::string> textFilters = {
      "collections", "operators", "implicit-utf8", "implicit-i32"};
  std::vector<TextTransformRule> textTransformRules;
  std::vector<TextTransformRule> semanticTransformRules;
  bool allowEnvelopeTextTransforms = true;
  std::vector<std::string> semanticTransforms = {"single_type_to_return"};
  bool requireCanonicalSyntax = false;
  // --profile: a flag given explicitly always overrides the profile's value, whichever comes first.
  RunProfile profile = RunProfile::Program;
  std::vector<std::string> defaultEffects = {"io_out"};
  std::vector<std::string> entryDefaultEffects = {"io_out"};
  // --allow-effects: the effects user code may declare (stdlib paths are not checked); unset is no ceiling.
  std::optional<std::vector<std::string>> allowEffects;
  // --allow-import: the stdlib import prefixes user source may name; unset is no restriction, empty allows none.
  std::optional<std::vector<std::string>> allowImport;
  // --emit-deps: write the sorted source files the compile read, one path per line, to this file.
  std::string emitDepsPath;
  // --emit-uses: write the library symbols the compile resolved, sorted, one per line, to this file.
  std::string emitUsesPath;
  // --outline-stdlib: `--emit=outline` lists every stdlib definition, not only the ones the program reaches.
  bool outlineIncludeStdlib = false;
  std::vector<std::string> programArgs;
  std::vector<std::string> importPaths;
  // --link-arg: extra arguments for the host C++ compiler when it links an exe or optexe output,
  // such as a host library the program's `[host]` functions come from.
  std::vector<std::string> linkArgs;
  // --runtime: built-in runtime component names (e.g. ui:appkit, gfx:metal) resolved from
  // runtime-manifest.json next to primec. Repeatable and comma-separated.
  std::vector<std::string> runtimes;
  // primevm --link <module.psir> (repeatable): serialized IR modules merged into the program before it runs
  // (primec/ir/IrLinker.h); the program is a source file or a serialized module (a `.psir` input).
  std::vector<std::string> linkModulePaths;
  // --vm-schedule-seed (or PRIMESTRUCT_VM_SCHEDULE_SEED): the VM's task schedule; none is the eager default
  // (docs/spec/vm-design.md, Tasks).
  std::optional<uint64_t> vmScheduleSeed;
  // --vm-threads: the VM runs each task on an OS thread of its own (docs/spec/vm-design.md, Tasks on threads); the
  // schedule seed does not apply then. Off by default.
  bool vmThreads = false;
  // --vm-record-sync <path> (needs --vm-threads) writes the order of the run's synchronization events;
  // --vm-replay-sync <path> runs the program on the deterministic scheduler following such a record, and ignores a
  // schedule seed (docs/spec/vm-design.md, Synchronization record and replay). The two are exclusive.
  std::string vmRecordSyncPath;
  std::string vmReplaySyncPath;
  // --vm-repeat <n> (primevm only, needs --vm-threads) compiles the program once and runs the module n times, each
  // run on a fresh VM; the runs' output follows one another and the exit code is the runs' common one (the
  // concurrent corpus, tests/vm_threads_corpus.txt, pays the front end once per program with it). 0 = one run.
  uint32_t vmRepeat = 0;
  bool skipSemanticProductForNonConsumingPath = false;
  std::optional<bool> benchmarkForceSemanticProduct;
  bool benchmarkSemanticNoFactEmission = false;
  bool benchmarkSemanticFactFamiliesSpecified = false;
  std::vector<std::string> benchmarkSemanticFactFamilies;
  bool benchmarkSemanticTwoChunkDefinitionValidation = false;
  std::optional<uint32_t> benchmarkSemanticDefinitionValidationWorkerCount;
  bool benchmarkSemanticPhaseCounters = false;
  bool benchmarkSemanticAllocationCounters = false;
  bool benchmarkSemanticRssCheckpoints = false;
  bool benchmarkSemanticDisableMethodTargetMemoization = false;
  bool benchmarkSemanticGraphLocalAutoLegacyKeyShadow = false;
  bool benchmarkSemanticGraphLocalAutoLegacySideChannelShadow = false;
  bool benchmarkSemanticDisableGraphLocalAutoDependencyScratchPmr = false;
  std::optional<uint32_t> benchmarkSemanticRepeatCompileCount;
  // TODO-4699 (docs/roadmap/todo.md): reachability instrumentation for the legacy
  // hardcoded-3-slot vector-or-soa struct-layout branches and legacy
  // collection-vector method-call-resolution branches TODO-4700/TODO-4701
  // are evaluating for deletion.
  bool benchmarkIrLowererLegacyCollectionBranchCounters = false;
  // TODO-5226/TODO-5228 (docs/architecture/LibrarySymbolManifestLazyImports.md):
  // iterative lazy stdlib import expansion. When set, a wildcard/module-root
  // import of a module with a sibling `.psmeta` symbol manifest is spliced
  // in symbol-by-symbol on demand instead of as a whole file. Default-on as
  // of TODO-5226 (differential harness confirmed zero unintended divergence
  // across the full test corpus in TODO-5229); --whole-file-stdlib-imports
  // sets this back to false as an escape hatch, kept available for at least
  // one full session/release before considering removal.
  bool experimentalLazyStdlibImports = true;
};
} // namespace primec
