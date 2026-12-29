# AGENTS.md for PrimeStruct

## Scope
Defines naming and coding rules plus helper workflows for contributors working in this repo.
PrimeStruct is an experimental language/compiler + VM effort; update this file as the
build and layout solidify.

## Repository focus
- PrimeStruct language spec, compiler pipeline, and PrimeScript VM.
- Canonical IR and multi-backend lowering (C++/native, GPU, VM).
- Deterministic semantics and tooling (IR dumps, diagnostics, conformance tests).

## Prerequisites
- Bash-compatible shell environment.
- CMake 3.20+.
- A C++23-capable compiler (`clang++` or `g++`).
- Python 3 for helper scripts and validation utilities.
- `rg` (`ripgrep`) for repository helper scripts such as `scripts/dev/lines_of_code.sh`.
- For coverage: `clang++`, `llvm-profdata`, and `llvm-cov` available in `PATH` (or discoverable via `xcrun` on macOS).

## Naming rules (C++/tooling code)
- **Types (classes/structs/enums/aliases):** PascalCase (`PrimeStructParser`, `IrNode`).
- **Functions (free/member):** lowerCamelCase (`parseModule`, `emitIr`).
- **Variables/parameters/fields:** lowerCamelCase (`nodeId`, `tokenStream`).
- **File-local helpers:** lower_snake_case is acceptable when marked `static` in a `.cpp`.
- **Constants:** PascalCase (`DefaultIncludePath`, `MaxRecursionDepth`). Avoid `k`-prefix.

## Language/design docs
- Docs layout: `docs/PrimeStruct.md` (index) and `docs/spec/` (the specification); `docs/guides/` (contributor guides and
  references such as `CodeExamples.md`, `PrimeStruct_SyntaxSpec.md`, `Embedding.md`, `TestWatchdog.md`);
  `docs/architecture/` (design plans, prototypes and design notes); `docs/roadmap/` (`todo.md`, `todo_finished.md`,
  `todo_log.md`, `todo_archive/`, `failing_tests.md`, inventories and generated tables).
- Primary design doc: `docs/PrimeStruct.md` (the index of the split specification in `docs/spec/*.md`; each part is
  classified normative / design direction / implementation note / roadmap, and `scripts/checks/check_spec_docs.py` keeps the
  index and links consistent).
- PrimeStruct code-quality and example-style authority:
  `docs/guides/CodeExamples.md`. If this AGENTS summary and that guide disagree
  about well-written user-facing PrimeStruct code, follow
  `docs/guides/CodeExamples.md` and update AGENTS in the same change.
- When semantics change, update docs first (or alongside code) and keep examples aligned.
- When changing user-facing PrimeStruct examples or style guidance, keep
  `docs/guides/CodeExamples.md` aligned with the supported surface syntax.
- For user-facing examples, prefer the readable surface form documented in
  `docs/guides/CodeExamples.md`: operator syntax, method-style calls, concise
  inferred locals, and user-facing names whenever the current language surface
  supports them. Use bottom-level canonical spelling for dumps, debugging,
  spec work, or bridge/substrate code where the canonical form is the point.
- For user-facing PrimeStruct examples, prefer snake_case for free-standing
  user-defined functions, lowerCamelCase for struct member functions, PascalCase
  for struct/enum/type names, and descriptive behavior-oriented names.
- For stdlib style work, follow the exact file-level boundary in
  `docs/guides/CodeExamples.md`. In summary, treat `stdlib/std/acme/*`,
  `stdlib/std/math/*`, `stdlib/std/maybe/*`, `stdlib/std/file/*`,
  `stdlib/std/file_path/*`, `stdlib/std/dir/*`, `stdlib/std/glob/*`,
  `stdlib/std/cursor/*`, `stdlib/std/image/*`, `stdlib/std/json/*`,
  `stdlib/std/ui/native/*`, `stdlib/std/ui/events/*`,
  `stdlib/std/ui/canvas/*`, `stdlib/std/scene/*`, `stdlib/std/os/*`,
  `stdlib/std/net/*`, `stdlib/std/http/*`, `stdlib/std/html/*`,
  `stdlib/std/web/*`, `stdlib/std/outline/*`,
  `stdlib/std/outline_metadata/*`, `stdlib/std/inspector/*`,
  `stdlib/std/path/*`, `stdlib/std/panic/*`, `stdlib/std/result/*`,
  `stdlib/std/ffi/*`, `stdlib/std/build/*`, `stdlib/std/build_runner/*`,
  `stdlib/std/build_step/*`, `stdlib/std/sync/*`, `stdlib/std/simd/*`, `stdlib/std/test/*`,
  `stdlib/std/text/*`,
  `stdlib/std/collections/vector.prime`,
  `stdlib/std/collections/map.prime`,
  `stdlib/std/collections/errors.prime`,
  `stdlib/std/collections/soa.prime`,
  `stdlib/std/tuple/tuple.prime`, and
  `stdlib/std/gfx/gfx.prime` as style-aligned surface code; treat
  `stdlib/std/bench_non_math/*` and
  `stdlib/std/gfx/experimental.prime` as internal, bridge, substrate, migration,
  or benchmark code unless an active TODO explicitly retargets them.
- When adding or editing examples in docs, keep them minimal but runnable and
  re-check them with the current compiler before treating them as style
  guidance.
- When ownership classification changes for a public type/surface, update the canonical `core` / `hybrid` / `stdlib-owned` matrix in `docs/spec/type-system.md` and keep the summary note in `docs/roadmap/todo.md` aligned in the same change.
- If new public syntax/IR features are added, document them with a minimal runnable
  example and expected IR snippet.
- When specs change, add a matching TODO entry only if implementation, validation, or follow-up work remains open; do not add a TODO for spec changes that are already fully completed in the same change. Use an explicit docs-only/no TODO note when that exception needs to be called out.
- Do not split a TODO item up front because it looks large: start it as one
  leaf and implement it whole. Split it only after an attempt failed (the work
  could not be brought through the release gate, or the attempt ran out of room
  before it was done), and then split along what the attempt learned: smaller
  `TODO-XXXX` task blocks in `docs/roadmap/todo.md` with explicit `scope`,
  `acceptance`, and `stop_rule`, plus a `docs/roadmap/todo_log.md` note saying
  what failed. A part that needs something the rest does not (a person, another
  machine, an owner decision) may still be filed apart from the start.

## Writing PrimeStruct programs (read before writing any `.prime` file)
Coding agents have repeatedly misread the language by copying the canonical spelling from older code. Before writing
or judging PrimeStruct code, read the README sections "Reading The Surface" and "Easy To Get Wrong" and
`docs/guides/CodeExamples.md`. In short:
- Plain literals (`0`, `-1`, `"text"`), never `0i32`-style suffixes, and `[T]` instead of `[return<T>]`; the compiler
  adds both. Many existing files (older `apps`, the stdlib) still use the canonical spelling: do not copy it.
- Return types may be omitted when the body shows them.
- Effects are deliberate, not noise: no `[effects]` means the default set (`io_out`); a function that allocates must
  say `effects(heap_alloc)` so no call hides an allocation; `effects(none)` is a checked purity claim. Do not propose
  widening the defaults or inferring effects.
- Use labeled arguments or labeled construction for calls with several same-typed parameters, and `[enum]` for
  categories instead of strings.
- Check the spec, `docs/guides/CodeExamples.md` and the stdlib before calling a feature missing. When one really is missing
  or broken, file a `TODO-XXXX` leaf with a repro (see "Bug-fix workflow"), and list it in the report.

## Struct helper notes
- Planned construction rule: all value construction uses braces (`Type{...}` and context-typed `{...}`), never
  call syntax. `Type(...)` is an ordinary execution/call shape only. Struct constructor braces map arguments to fields
  (positional/labeled); they do not forward to `Create()`. Implementation is tracked in `docs/roadmap/todo.md`.
- Lifecycle helpers (`Create`/`Destroy`) must be `void` and accept no parameters.
- `Copy`/`Move` lifecycle helpers must be `void` and accept exactly one
  `Reference<Self>` parameter; `Copy(other)` / `Move(other)` shorthand
  desugars to that parameter form inside a struct.
- Non-lifecycle helpers only get an implicit `this` when nested inside the struct body; helpers defined as `/Type/Name`
  outside the struct should use an explicit `self` parameter if they want method-call sugar.

## Build/test workflow
- **TL;DR (read this before running any test command):** to validate a
  change, run exactly one command at a time: `./scripts/compile.sh --release`.
  Do not run raw `PrimeStruct_*_tests` binaries directly in `build-debug/` as
  your default validation - they are slow (serial, unsharded, debug-optimized,
  and compile-run suites shell out to `primec` per case) and easy to mistake
  for a hang. Do not launch more than one heavy build/test command
  (`compile.sh`, `cmake --build`, `ctest`, any `PrimeStruct_*_tests` binary) in
  parallel, even across separate background tool calls - see the non-negotiable
  RAM rule below. The rest of this section gives the narrower exceptions (deep
  debugging, focused reruns); when unsure, default back to the one command
  above.
- Prefer compiling the project and running tests in release mode via `./scripts/compile.sh --release`; use debug builds only when deeper debugging is needed.
- Default validation gate: run `./scripts/compile.sh --release` first and keep routine test verification in `build-release/`. Do not switch to `build-debug/` just to rerun ordinary failures faster; only do that when you specifically need debugger-oriented investigation or debug-only instrumentation.
- **Primary entry:** `./scripts/compile.sh --release` (Release build in `build-release`, runs all tests).
- **Debug entry:** `./scripts/compile.sh` (Debug build in `build-debug`, runs tests).
- **`compile.sh` options:** `--release` selects `build-release`; `--skip-tests` keeps configure/build but skips `ctest`.
- **`compile.sh` priority:** `scripts/compile.sh` runs `cmake --build` and `ctest` under `nice -n 10` on every system (TODO-5757), so an app someone launches while a gate runs keeps its speed; `taskpolicy -c utility` on macOS confined the gate to the efficiency cores and tests timed out. Wrap ad hoc heavy commands the same way (`nice ctest ...`) when someone works at the machine.
- **`compile.sh` stability rule:** keep `scripts/compile.sh` limited to its current contract (default debug build+test plus the documented `--release` and `--skip-tests` options, built and tested at the lower priority above) and do not expand or refactor it unless the user explicitly asks for that change.
- **Hard RAM safety rule (non-negotiable):** never launch more than one heavy build/test command at the same time. Treat `./scripts/compile.sh`, `cmake --build`, `ctest`, and any `PrimeStruct_*_tests` binary as heavy commands and run them strictly sequentially.
- **No parallel heavy-tool orchestration:** do not use parallel tool execution for heavy build/test commands; if additional inspection commands are needed, wait until the active heavy command completes first.
- **No approval-prompt workflow actions:** do not run commands or use tools that
  require sandbox escalation, user approval, or an approval UI as part of normal
  repo work. Treat a likely approval prompt as a hard blocker and choose a
  repo-local alternative instead. Do not intentionally run a command that is
  expected to fail under the sandbox and then retry it with elevated permissions;
  if a normal workflow command unexpectedly fails because of sandboxing or OS
  permissions, stop that action and report the blocker instead of asking for
  escalation. This includes process-inspection or process-control commands such
  as `ps`, `pgrep`, `pkill`, `killall`, `lsof`, or similar tools used to check
  or control whether builds/tests are active; GUI-opening commands; destructive
  cleanup outside the current checkout; and ad hoc reads/writes outside the
  repository such as creating temporary repro files under `/tmp`,
  `/private/tmp`, or another absolute path. If coordination would require
  elevated privileges, rely on known command sessions, repo-local state, existing
  test scratch helpers, or ask the user to check externally instead of requesting
  escalation.
- **Scripts layout:** `scripts/compile.sh` stays at the `scripts/` root. Other scripts live in `scripts/dev/` (benchmarks,
  coverage, line counts, test wrappers, TODO tools), `scripts/checks/` (every `check_*` plus the libraries and data files the
  checks read), `scripts/packaging/` (app bundling), `scripts/demos/` (spinning-cube demos) and `scripts/codegen/`
  (generators); `scripts/refactor/` holds the split tools. Root entrypoints still run the commands people type
  (`check_format.py`, `check_spec_docs.py`, `check_todo_references.py`, `check_failing_tests_doc.py`,
  `archive_todo_finished.py`, `finish_todo.py`, `generate_test_inventory.py`, `generate_test_shard_counts.py`,
  `benchmark.sh`, `code_coverage.sh`, `collect_backtrace.sh`, `lines_of_code.sh`, `rerun_backend_shard.sh`,
  `run_wasm_runtime_checks.sh`, `test_count.sh`, `top_lines_of_code.sh`); they only forward to the moved script, so scripts,
  CMake and tests name the category path.
- **Format check:** `python3 scripts/checks/check_format.py` runs `clang-format` (config in `.clang-format`) on the lines changed since `origin/master` only; it never reports untouched code, so do not reformat whole files.
- **Benchmark helper:** `./scripts/dev/benchmark.sh --build-dir build-release` runs the benchmark suite against an existing build. Add `--report-json build-release/benchmarks/benchmark_report.json --baseline-json benchmarks/benchmark_baseline.json` for regression checks.
- **Optional Wasm runtime checks:** `./scripts/dev/run_wasm_runtime_checks.sh` executes Wasm outputs with `wasmtime` when available and emits an explicit skip message otherwise.
- **Coverage helper:** `./scripts/dev/code_coverage.sh` runs a clean debug coverage build, prints total function/line coverage, and writes reports to `build-debug/coverage/coverage.txt` plus `build-debug/coverage/html/`.
- **Lines-of-code helper:** `./scripts/dev/lines_of_code.sh` reports line totals for `compiler/`, `runtime/` and `tests/`.
- **Test-count helper:** `./scripts/dev/test_count.sh` reports total defined `TEST_CASE` macros under `tests/` and, when test binaries exist, sums doctest `--count` output across `build-release/PrimeStruct_*_tests`.
- **Top-lines helper:** `./scripts/dev/top_lines_of_code.sh` reports the top files by line count across `compiler/`, `runtime/`, and `tests/` (default: top 10).
- **CTest must run multithreaded:** `ctest`'s own default is `--parallel 1`
  (serial), and `--parallel 0` does **not** mean "auto-detect cores" - it
  measured as serial too. Always pass an explicit `--parallel <N>` (`N` = 2x
  detected core count for `ctest`; `scripts/compile.sh` already does this via
  its `detect_ctest_jobs()` helper - prefer it over ad hoc invocations).
  Measured 2026-08-12 on a 4-core box, full suite: `--parallel 4` (=
  physical cores) took 1093.4s; `--parallel 8` (2x oversubscribed) took
  997.7s, ~8.7% faster - individual test processes got much lighter after
  the lazy-stdlib-import default flip, so more of the suite's wall time is
  now process-spawn/IO overhead that oversubscription hides. This is
  `ctest`-specific (lightweight, many-short-lived-processes workload);
  `cmake --build` still uses plain physical-core count
  (`detect_jobs()`/`CMAKE_BUILD_PARALLEL_LEVEL`) since compiling is
  CPU/memory-bound differently and oversubscribing it risks memory pressure.
  CMake presets cannot compute a machine's core count themselves (verified:
  `jobs` is a typed integer field, not a string, so `$env{...}` macro
  expansion is rejected outright) - `CMakePresets.json` does **not** bake in
  a fixed parallel count for this reason; a previous fixed `--parallel 8`
  there was actively wrong on machines with a different core count and has
  been removed. For ad hoc/IDE use of `ctest --preset release` (or
  `debug`/`relwithdebinfo`), export the real, dynamically-detected value
  first: `export CTEST_PARALLEL_LEVEL=$(($(nproc) * 2))` (or
  `CMAKE_BUILD_PARALLEL_LEVEL=$(nproc)` for `cmake --build --preset`) -
  CTest/CMake natively honor these env vars as the parallel level when no
  explicit `--parallel`/`jobs` is given. Never invoke a bare `ctest` (or
  `ctest --output-on-failure`) with no parallel flag, no `CTEST_PARALLEL_LEVEL`,
  and no preset - that silently falls back to serial execution.
- **CTest:** prefer running from `build-release/` via
  `ctest --output-on-failure --parallel <N>`, via the `release` CTest preset
  (`ctest --preset release`), or from the repo root via
  `ctest --test-dir build-release --parallel <N>`; do not assume
  `build-release/ctest` exists. Use `build-debug/` when investigating failures
  in more detail.
- **Direct test binary runs:** prefer executing the matching release-mode doctest binary from `build-release/` so compile-run suites can resolve `./primec` correctly. Use `PrimeStruct_backend_ir_tests` for IR-lowering contract coverage, `PrimeStruct_backend_runtime_tests` for backend-registry/runtime adapter coverage, `PrimeStruct_compile_run_tests` for compile-run suites, or the corresponding narrower release binary for parser, semantics, text-filter, or misc slices. Switch to the matching `build-debug/` binary only when deeper debugging is needed.
- **Focused backend rerun helper:** `scripts/dev/rerun_backend_shard.sh vm-math`
  prints the release-mode `build-release/` cwd, matching
  `PrimeStruct_compile_run_tests` direct command, and CTest regex for the VM
  math compile-run backend shard; add `--run` to execute the focused CTest
  rerun after the release build exists.
- **Failure triage rule:** if the full release gate fails, diagnose with the smallest relevant release-mode rerun (single `ctest` case or one release test binary slice), fix the issue, then return to the full `./scripts/compile.sh --release` gate instead of camping on long serial debug sweeps.

## Generated artifacts
- Debug builds go in `build-debug/`; release builds go in `build-release/`.
- `compile_commands.json` is exported in each build directory on every configure.
- Coverage artifacts live in `build-debug/coverage/` (`coverage.txt`, `html/`, and `PrimeStruct.profdata`).
- Tests write their outputs under the build-local scratch root (`primec::testing::testScratchPath`,
  `.primec_test_scratch/`), never into the checkout. `scripts/checks/check_repo_hygiene.py` (ctest
  `PrimeStruct_repo_hygiene`) fails on tracked scratch artifacts (`primec_tests/`, `*.psir`, `.DS_Store`).

## Semantics pipeline note
- `Semantics::validate` pass order and ownership metadata are declared by
  `semanticValidationPassManifest()` in `compiler/sema/include/primec/semantics/SemanticValidationPlan.h`.
  The manifest is the executable dispatch authority, so update it and add typed
  pass-id runner coverage whenever semantic validation order, AST mutation
  ownership, compatibility-rewrite status, or semantic-product publication
  boundaries change.
  When changing diagnostics, keep in mind template inference runs before the main validator.
- Rewrites that depend on implicit template inference (e.g., sugar that introduces templated calls)
  must run before template monomorphization.

## Tests
- Prefer deterministic, snapshot-style tests for parser/IR/transform stages.
- Include golden files for IR and diagnostic output; failures should be easy to diff.
- When adding a language feature, include at least:
  - one positive parse + IR test
  - one negative/diagnostic test
- **Doctest size guardrail:** split a doctest case by default once it grows beyond 10 `SUBCASE` blocks or equivalent subtests; prefer multiple focused `TEST_CASE`s or suite shards over one oversized umbrella case.
- **Test registration guard:** every doctest case must run under a CTest entry.
  `scripts/checks/check_test_registration.py` (ctest `PrimeStruct_test_registration`)
  compares each doctest binary's `--list-test-cases` with the union of the
  registered shards (`cmake/PrimeStructManaged*.cmake`), checks that shard
  ranges tile the real case count (no gaps, no empty shards), and that every
  `tests/unit/` file with a `TEST_CASE` is part of a built target. A new test
  file needs a `TEST_SUITE_BEGIN("...")` whose suite is registered. Shard
  sizes are not edited by hand: CMake cuts each group into shards of
  `CASES_PER_SHARD` cases from the counts in `tests/test_shard_counts.json`.
  After adding or removing test cases build the doctest binaries and run
  `python3 scripts/codegen/generate_test_shard_counts.py --build-dir build-release`
  (it rewrites that manifest deterministically; `PrimeStruct_test_registration`
  fails while it is stale) and `scripts/codegen/generate_test_inventory.py` (ctest
  `PrimeStruct_test_inventory` fails when `tests/TEST_INVENTORY.md` is stale).
  A new group needs one `addPrimeStructManagedDoctestSuite(...)` call with no
  counts (`SHARD_PREFIX`, optional `SOURCE_FILE`, `CASES_PER_SHARD`, `TIMEOUT`),
  then the same generator run; a `RANGE_LAST` boundary is only a tuning split
  between shard sizes, the group's last range leaves it out.
- **Dump comparisons:** dump output can contain wall-clock values (`*_ms=`,
  `*_over=`). A test that compares two `--dump-stage` outputs must wrap both
  sides in `primec::testing::stripDumpTimings` (`tests/support/DumpNormalization.h`);
  ctest `PrimeStruct_dump_comparison_audit` fails on a raw comparison.
- **No flaky tests:** a test that fails nondeterministically is fixed or
  deleted in the same change that finds it. A test that fails in the gate
  and passes when rerun alone is a bug in the test (a race, a fixed sleep,
  a poll limit, buffered output it waits for) or in the code, never an
  accepted outcome; "passed alone" and "timed out under load" are not
  reasons to land a change. A test that needs more time under a loaded gate
  is split into focused cases or CTest entries, or made cheaper; raising its
  timeout is not the fix. Delete a test only when it cannot be made
  deterministic without losing its point, and say why in the commit.
- **Liveness, not wall-clock:** a long-running test reports progress (a beat
  from its work loop, never from a timer thread) and `scripts/dev/test_watchdog.py`
  kills it only when nothing arrived for the silence limit; the CTest `TIMEOUT`
  stays as the hard cap. See `docs/guides/TestWatchdog.md`.
- **Doctest runtime guardrail:** if a doctest case with multiple subcases takes more than 5 seconds in routine release validation, split it into smaller focused cases; if a single-focus doctest still takes more than 5 seconds, optimize it or add a brief justification in the test source or nearby registration.

## TODO slicing workflow
- Follow `docs/roadmap/todo.md` as the canonical open-work log; keep only `[ ]`/`[~]` tasks
  in that file and move completed tasks below the marker in `docs/roadmap/todo_finished.md`,
  then run `python3 scripts/dev/archive_todo_finished.py` (files the block verbatim under
  `docs/roadmap/todo_archive/` and regenerates the index; ctest `PrimeStruct_todo_finished_index`
  fails otherwise).
- Use stable `TODO-XXXX` IDs and keep `Ready Now`, `Immediate Next 10`,
  `Priority Lanes`, and `Execution Queue` synchronized with task blocks.
- Every active leaf must include explicit `scope`, `acceptance`, and `stop_rule`,
  and must target a value outcome (behavior change, perf/memory gain, or
  compatibility subsystem deletion).
- Take the highest-priority TODO whole, even when it looks too large for one
  commit; split it into explicit sub-items in `docs/roadmap/todo.md` only after an
  attempt at it failed (see "Language/design docs" above).
- Keep the live execution queue short: no more than 8 leaf tasks in the `Ready Now` section at once. Additional dependency-blocked follow-up leaves may remain lower in `docs/roadmap/todo.md`, but only `Ready Now` counts toward the active queue cap.

## Code guidelines
- **Language:** C++23 for compiler/VM tooling unless otherwise documented.
- **Errors:** prefer explicit error types/`Expected`-style flows over exceptions.
- **Chrono:** use `std::chrono` types for durations/timeouts.
- **Logging:** use a centralized logger (to be defined) instead of `printf/std::cout` in
  production paths.
- **Parser disambiguation:** in statement position, `name{...}` is parsed as a binding; nested
  definitions must use `name()` to avoid ambiguity.
- **AST ordering:** nested definitions are appended to `Program.definitions` before their parent
  definition; build a prepass when parent metadata is needed (struct/helper relationships, etc).
- **Semantic rewrites:** `Semantics::validate` mutates the AST in-place (enum expansion, loop
  desugaring, omitted struct initializers), so backend passes should assume canonicalized forms.
- **Implementation layout:** semantics is ~200 `.cpp` translation units under `compiler/sema/src/`
  that implement one class, `SemanticsValidator` (declared in `validator/SemanticsValidator.h`);
  the IR lowerer is likewise compileable units under `compiler/ir/lowerer/<domain>/`
  (for example `effects/IrLowererLowerEffects.{h,cpp}`). Touching `SemanticsValidator.h` rebuilds
  every unit that includes it (~125); `PRIMESTRUCT_SEMANTICS_PCH` (default ON) precompiles it
  for those units. Prefer adding new reusable logic as explicit `.h/.cpp` units with clear
  interfaces instead of adding new member-declaration or include-only fragments.
  `compiler/ir/lowerer/` has no source files at its root either: each lives in the directory for what it does (`core/`,
  `pipeline/`, `effects/`, `inference/`, `inline/`, `calls/`, `emit/`, `operators/`, `access/`, `collections/`,
  `statements/`, `bindings/`, `flow/`, `results/`, `structs/`, `strings/`). `compiler/ir/lowerer` is a private include root of
  `primec_ir_lib` (and of the test targets that reach lowerer headers through `tests/support/`), and every private include is
  spelled `#include "<dir>/IrLowererX.h"`; a new file goes in the directory of its domain, never at the root.
  `compiler/sema/src/` has no files at its root: each file lives in the domain directory for what it does
  (`helpers/`, `validator/`, `pipeline/`, `definitions/`, `bindings/`, `statements/`, `expr/` (`calls/`,
  `collections/`), `inference/` (`collections/`, `method_targets/`), `typecheck/`, `graph/`, `monomorph/`
  (`rewrites/`, `collections/`), `rewrites/`, `soa/`, `reflection/`, `ownership/`, `effects/`, `product/`;
  the table is in the finished `TODO-6878` block). `src/` is a private include root of `primec_sema_lib`, so a
  private header is included as `#include "expr/Header.h"` from any file; a test target that reaches one through
  `tests/support/` adds `compiler/sema/src` to its private include directories.
- **File-size cap and how to meet it:** `scripts/checks/check_source_file_sizes.py` caps `.cpp`/`.h`
  files under `compiler/` and `runtime/` at 1,200 lines. A file over the cap gets a *component* extracted:
  a named class, or a set of free functions with explicit inputs, in its own `.h/.cpp` unit that can be
  read and tested alone. Never split a long function into numbered phases (`FooPhase1..N`,
  `*PhasesA/B/C.cpp`, `*Continued.h`): phases pass a shared state struct of `std::function` members
  (former lambdas) and re-bind it line by line, so phase N depends on what phases 1 to N-1 filled in and
  none can be read or tested alone. Express a long validator or rewriter as an ordered list of small
  named rules (one function per rule, named for what it checks or rewrites, each taking only the inputs
  it uses) run by one short function, and put rules that belong together in one file named for the
  component. TODO-5966/5981/5982 apply this to binding validation; TODO-5967 and TODO-5968 reuse it.
- **Source tree layout (TODO-6876):** production code lives in two top-level trees, each component a directory
  with its own `CMakeLists.txt`, `include/primec/<area>/` (public headers) and `src/` (implementation and private
  headers): `compiler/support`, `compiler/syntax` (`src/{text_filter,parser,ast,frontend}`), `compiler/sema`,
  `compiler/ir` (`src`, `hir/`, `lowerer/`), `compiler/driver` (the pipeline and CLI commands),
  `compiler/backends/{registry,opt_cpp,glsl,native,wasm}`, `compiler/bin` (`primec`) and `runtime/{vm,embed,ui}`
  (`runtime/vm` also holds `primevm`). There is no top-level `src/` or `include/`. Sources still include public headers as
  `"primec/<area>/Header.h"`, so a header's spelling does not name its component. Each component's
  `CMakeLists.txt` starts with `primestructUseComponentIncludeDirs()`, which makes its targets see the include directories
  of that component and of its `depends` in `architecture.toml` (plus the targets of an `[[exceptions]]` entry that starts
  there); `scripts/checks/check_include_layers.py` checks that call, that a target compiles only its own component's sources and
  that no target names another component's include directory.
- **CMake subsystem layout:** place new build sources in the narrowest library that fits:
  `primec_support_lib` (shared utilities), `primec_syntax_lib` (import/lexer/parser/text
  filtering), `primec_sema_lib` (semantics), `primec_frontend_lib` (umbrella over both),
  `primec_ir_lib` (IR preparation/lowering/validation tooling),
  `primec_opt_cpp_lib`, `primec_glsl_lib`, `primec_native_lib` and `primec_wasm_lib` (one per backend emitter, with the
  backend-only external tooling; `primec_backend_emitters_lib` is their umbrella),
  `primec_runtime_lib` (VM runtime/debugger), and `primec_backend_registry_lib` (backend registry
  glue such as `IrBackends.cpp`). Keep `primec_backend_emitters_lib`, `primec_frontend_lib`, `primec_codegen_lib`, `primec_backend_lib`, and
  `primec_lib` as compatibility umbrellas instead of adding new source files to them directly.
  Internal executables/tests should prefer direct subsystem links over those umbrella targets once
  their dependencies are explicit. When a target only needs IR preparation plus backend dispatch,
  prefer linking `primec_ir_lib` + `primec_backend_registry_lib` directly; when a target only
  needs IR preparation plus VM execution, prefer linking `primec_ir_lib` + `primec_runtime_lib`
  over the broader backend umbrellas. When a registry/adapter target only uses implementation
  libraries behind its `.cpp` boundary, prefer a narrower dedicated implementation target over a
  broad compatibility umbrella; use `PRIVATE` only when consumers do not need that implementation
  target propagated onto their final link surface.
- **Doctest target layout:** when a test source only exercises compile-pipeline/frontend/IR APIs,
  prefer a dedicated doctest binary linked to `primec_ir_lib` or `primec_frontend_lib` instead of
  routing it through one of the broader backend binaries (`PrimeStruct_backend_ir_tests`,
  `PrimeStruct_backend_runtime_tests`, `PrimeStruct_compile_run_tests`) or the `primec_lib`
  compatibility umbrella.
- **Include-layer guardrails:** `ctest` runs `scripts/checks/check_include_layers.py`. `architecture.toml` declares every `compiler/*`,
  `compiler/backends/*` and `runtime/*` component and the components it may depend on; the script checks every cross-component `#include` (public headers only) and every CMake
  `target_link_libraries` edge against it. An edge the tree has against the layering is a named `[[exceptions]]` entry
  (with a reason and the TODO that removes it), never a new permission; an unused exception fails as stale.
  A CMake target compiles only the sources of the component whose CMakeLists.txt defines it (`scripts/checks/architecture_sources.py`); a
  target that still compiles another component's sources is a named `[[source_exceptions]]` entry with the TODO that removes it.
  Each component's `include/` holds only public headers: private lowerer headers live beside their `.cpp` files in `compiler/ir/lowerer/` (the one public entry point
  there is `compiler/ir/include/primec/ir_lowerer/IrLowererLegacyCollectionBranchCounters.h`; `IrLowerer.h` is
  `compiler/ir/include/primec/ir/IrLowerer.h`), and `include/primec/testing/` no longer exists. Public headers must not include
  private component sources (`<component>/src`, `lowerer/`, `hir/`) or `tests/` files, production sources must not include `tests/`, `compiler/ir/lowerer` must not include
  `compiler/sema/src` headers, and no library may expose the repository root, a component's `src/` or `tests/` as a `PUBLIC` or
  `INTERFACE` include directory (only the components' `include/` directories, listed in
  `cmake/PrimeStructComponents.cmake`, are public; test targets add the repository root `PRIVATE`). Tests
  reach private component sources only through `tests/support/`: an entry of `scripts/checks/include_layer_allowlist.txt` is
  the exception, and the file is empty today.
- **Testing helper APIs:** `tests/support/` is the one test seam. Pure test helpers (`TestScratch.h`,
  `DumpNormalization.h`, `IrLowerer*Contracts.h`, ...) live there and tests include them as
  `tests/support/<Name>.h`. A test hook that production code implements (declared in a header such as
  `compiler/sema/src/graph/SemanticsGraphHelpers.h`) is declared beside its implementation, and `tests/support/<Name>.h`
  forwards to it (`tests/support/semantics/`, `tests/support/ir_lowerer/` forward the private headers tests use
  directly); production code may not include `tests/support/`. When a test needs stable access to parser/text-filter helper
  logic, add a declaration beside the implementation plus a forwarding header there instead of allowlisting a
  `tests -> component source` include. When adding lowerer validation tests, prefer narrow
  `tests/support/IrLowerer*Contracts.h` headers over the full `tests/support/IrLowererTestHelpers.h` umbrella
  whenever the shard only needs one contract family.
- **Visibility transforms:** `public`/`private` are valid on definitions (controls import
  visibility) and bindings (field visibility). Executions still reject them.
- **VM/native strings:** a `string` value is a `u64` index into the immutable module string table, read through
  `resolveVmString` (`runtime/vm/include/primec/runtime/VmStringLookup.h`); run-time text is the stdlib `String` (byte regions and
  the string heap of `VmTextHeap.h`), which runs on the VM, the optimized C++ emitters (`optcpp`, `optexe`), ARM64 native (via the
  embedded `PrimeRt` runtime), and Wasm (`WasmEmitterTextHeap`). Host functions take and return it as `Text`.
  `LoadStringByteDynamic` loads a byte of a module-table string by a computed index and is VM-only; x86_64 native runtime blob
  cutover is tracked separately, and GLSL has no `String`.
- **IR stability:** avoid silent changes to serialized IR; include versioning or migration
  notes when the format changes.
- **Determinism:** no unordered iteration that affects outputs; sort keys before emitting
  diagnostics/IR when order might vary.

## Bug-fix workflow
- Before fixing a bug, find a concrete way to reproduce it.
- Reproduce and validate bugs in release mode first (`./scripts/compile.sh --release`, `build-release/ctest`, or the matching `build-release` test binary). Use debug-mode reruns only when the release path does not provide enough information to finish the fix.
- If the current `./scripts/compile.sh --release` or focused release `ctest` run has failing targets, prioritize reducing those failures before starting new TODO implementation slices.
- Do not claim a bug is fixed unless you can no longer reproduce it after the change.
- File a `TODO-XXXX` leaf in `docs/roadmap/todo.md` (with `scope`, `acceptance`, `stop_rule` and a repro) for every bug you find, whether or not you fix it in the same change, before you report. Check id collisions against `origin/master` right before filing. A bug that is only mentioned in a report or a commit message is lost; list each one in the report with its TODO id.

## Git commit guidelines
- Work directly on `master` and push there (`git push origin HEAD:master`
  or equivalent). Do not create a separate branch (pushed or local) or
  open a feature-branch PR for routine work. Only reach for a branch when
  there's a concrete reason to isolate the work - e.g. the user explicitly
  asks for a branch or a PR, or the multi-agent worktree pattern below
  needs one locally - and even then, prefer merging/cherry-picking back
  into `master` over leaving work stranded on a long-lived branch.
- Push immediately after every commit - do not batch up multiple local
  commits before pushing.
- Use a clear, imperative subject line in present tense.
- The `commit-msg` hook reads `.githooks/commit-msg`, strips comment lines and trailing whitespace, and then validates the message.
- Avoid literal `\n` sequences in commit messages; use real newlines (multiple `-m` or an editor).
- The subject line must be non-empty, stay within 50 characters, start with a capital letter, and must not end with a period.
- The second line must be blank.
- A body is required: include at least one non-empty body line after the blank separator.
- Wrap every raw body line at 72 characters or less before running
  `git commit`; do not rely on editor soft-wrap, terminal display wrapping,
  or the hook to fix long lines.
- Treat each `git commit -m` body argument as one physical message line. If a
  body sentence would exceed 72 characters, split it into additional short
  `-m` body arguments before committing.
- Prefer this safe shape when committing from automation:
  ```
  git commit \
    -m "Add IR dump stage for transforms" \
    -m "Add a transform stage hook for IR dumps." \
    -m "Document how it helps compare lowering output."
  ```
- Prefer one logical change per commit.

Example:
```
Add IR dump stage for transforms

Add a transform stage hook for IR dumps.
Document how it helps compare lowering output.
```

## Multi-agent workspaces
- Use git worktrees per agent under `workspaces/agent-<name>/PrimeStruct` where `<name>`
  is a short feature description.
- Each workspace should use its own release build dir by default (e.g., `build-release-<agent>`). Use a debug build dir only when deeper debugging is specifically needed for that workspace.
- Merge protocol: run the release validation path for that workspace first, commit, write a short summary in
  `workspaces/agent-<name>/MERGE.md`, then cherry-pick into root.

## Test Fixing Workflow

This repository follows a tight, repeatable workflow for reproducing, triaging,
and fixing failing tests discovered in the release validation gate. Follow
these steps when a release run fails:

1. Reproduce the failure
   - Run the canonical release gate: `./scripts/compile.sh --release` from the
     repo root. This builds release artifacts into `build-release/` and runs
     the full doctest/ctest suite.
   - Collect the authoritative failing list and per-test output from
     `build-release/Testing/Temporary/LastTestsFailed.log` and
     `build-release/Testing/Temporary/LastTest.log`.
   - Treat `LastTestsFailed.log` as the authoritative list. Rerun a failing
     case alone to get its output quickly, but a case that then passes is
     still a failure: it fails nondeterministically, and the "No flaky
     tests" rule (Tests section) applies - find the cause (load, ordering,
     timing, shared state) and fix or delete the test in the same change.

2. Record failures
   - Immediately add every failing case under "Open Failures" in
     `docs/roadmap/failing_tests.md` (``- `<exact ctest name>`: location, command, note``).
     Keep only current failures there; history lives in `docs/roadmap/todo_archive/`.
     Remove an entry only after the fix is verified in a release-mode run
     (ctest `PrimeStruct_failing_tests_doc` fails on a listed test that passes).

3. Create a focused triage plan (use the agent TODO tool)
   - Use the repository agent's task tracker (or `/memories/session/` plan) to
     record a compact plan: reproduce a single failing case, gather a native
     backtrace, implement a minimal fix, and re-run the failing binary.
   - Always keep the plan small and verifiable (one failing case per plan
     leaf when possible).

4. Gather diagnostics
   - For crashes (SIGSEGV), produce a native backtrace with `gdb` or
     AddressSanitizer (ASAN). A helper is provided: `scripts/dev/collect_backtrace.sh`
     — run it with the same args you saw in the failing `LastTest.log`.
   - Save backtrace artifacts alongside the failing test entry (e.g.,
     `build-release/backtrace-<test>.txt`). Link them from
     `docs/roadmap/failing_tests.md` if helpful.

5. Triage and implement a focused fix
   - Use the backtrace + doctest output to identify the smallest, correct
     change. Prefer guarding a dangling reference or null pointer over large
     refactors unless the root cause requires it.
   - Add or update unit tests when the fix closes a behavior gap.
   - Keep changes minimal and localized; update `docs/roadmap/failing_tests.md` and
     `docs/roadmap/todo.md` with intent and follow-up work as needed.

6. Verify locally and in release mode
   - First, run the affected doctest binary directly (e.g.,
     `build-release/PrimeStruct_backend_ir_tests --test-suite=<suite> --first=<n> --last=<m>`)
     to get quick feedback.
   - Then run `./scripts/compile.sh --release` to validate the full release
     gate. Avoid running heavy builds/tests in parallel with other heavy
     tasks — follow the repo rule: no more than one heavy build/test at a
     time.

7. Commit and document
   - Commit using the repository git commit conventions (imperative 50-char
     subject, blank line, wrapped body at 72 chars). Include a short note in
     `docs/roadmap/failing_tests.md` and any relevant `workspaces/agent-*/MERGE.md`.

8. Optional CI / follow-up
   - If the fix requires follow-up performance or memory checks, run the
     benchmark or coverage helpers (`./scripts/dev/benchmark.sh`,
     `./scripts/dev/code_coverage.sh`). Attach results to the change when
     relevant.

Notes and best practices
 - Prefer a precise native backtrace (gdb/ASAN) over speculative source-only
   edits. Backtraces avoid wasting time on incorrect fixes.
 - Use the `manage_todo_list` agent tool to keep triage steps visible and
   checkpointed for reviewers.
 - Keep `docs/roadmap/failing_tests.md` minimal and authoritative; it is the single
   source of truth for release-mode failures.
