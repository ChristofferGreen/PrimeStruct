# PrimeStruct TODO Log

## Purpose

This file is the live open-work queue for PrimeStruct.

- Keep only open work here: `[ ]` queued or `[~]` in progress.
- Move completed work to `docs/roadmap/todo_finished.md` (below its marker), then run
  `python3 scripts/dev/archive_todo_finished.py`: it files the block verbatim under
  `docs/roadmap/todo_archive/` and regenerates the index (`grep TODO-NNNN
  docs/roadmap/todo_finished.md` finds the archive file).
- Do not keep completed-task summaries, historical rollout notes, or closed
  coverage snapshots in this file.
- When this file has no task blocks, the tracked TODO queue is empty.

## Operating Rules

1. Use one task block per item with a stable `TODO-XXXX` ID.
2. Every active leaf must be implementable by someone arriving with no session
   context, including an AI agent.
3. Every active leaf must include `owner`, `created_at`, `scope`,
   `acceptance`, and `stop_rule`.
4. Prefer small, testable leaves over broad epics; split work before starting
   when acceptance cannot be verified in one bounded change.
5. Every active leaf must target at least one value outcome:
   - user-visible behavior change
   - measurable perf/memory improvement
   - deletion of a real compatibility subsystem
6. Avoid standalone micro-cleanups unless bundled into a value outcome.
7. If a leaf misses its value target after two attempts, archive it as
   low-value and replace it with a different hotspot.
8. Keep `Ready Now`, `Immediate Next 10`, `Priority Lanes`, `Execution Queue`,
   and task blocks synchronized when adding, splitting, completing, or deleting
   a task.
9. Keep `Ready Now` capped at eight active leaf tasks.
10. Keep active work leaf-shaped: queue sections must not contain umbrella,
    tracker, phase, research-shaped, or "continue with another slice" items.
11. For parallel work, each `Ready Now` item must name a `parallel_track` and a
    primary surface. Do not put two same-track successors in `Ready Now` unless
    their task blocks prove they touch different source/test surfaces.
12. Treat disabled tests as debt: each retained `doctest::skip(true)` cluster
    must map to an active TODO leaf with a re-enable-or-delete outcome, or be
    removed once proven stale.
13. Treat failing release-test cases as the top priority queue item: before
    starting new implementation work, update `docs/failing_tests.md`, fix the
    oldest reproducible failure first, and keep `docs/roadmap/todo.md` aligned with the
    active test-fix work.
14. Every release test run must record any failing cases in
    `docs/failing_tests.md` before broader work continues.
15. When completing a task, mark it `[x]`, add `finished_at` plus a short
    evidence note, move the full block below the marker in `docs/roadmap/todo_finished.md`,
    run `scripts/dev/archive_todo_finished.py` (moves it into
    `docs/roadmap/todo_archive/<YYYY-MM>.md` and regenerates the index), and remove
    it from this file.
16. This file is read fresh by an LLM agent each session, not browsed by a
    human - optimize for grep-ability over prose. Keep each task block to
    its current state (scope/acceptance/stop_rule), not a narrative history.
    Dated investigation/progress notes go in `docs/roadmap/todo_log.md` instead,
    under that task's own `## TODO-XXXX` heading - when a task closes, fold
    whatever's still relevant into its `docs/roadmap/todo_finished.md` resolution
    note and delete its `docs/roadmap/todo_log.md` section.
17. Every active leaf must set `status` to exactly one of `ready` (its own
    repro/acceptance gap is confirmed and nothing external blocks starting),
    `blocked` (a specific, currently-`[ ]` `TODO-XXXX` must close first -
    name it in `blocked_on`; if that TODO is actually closed, the leaf is
    not blocked - fix the status instead of leaving it stale), or `deferred`
    (deprioritized, needs further scoping, or of confirmed-low value, with
    no single external blocker). Only `ready` leaves belong in `Ready Now`.
18. Claim a leaf before working on it, because several workers share this
    queue. Fetch origin/master, pick a `ready` leaf with no `claimed_by`
    line, change its `- [ ]` to `- [~]`, add
    `claimed_by: <worker-name> (<branch or worktree>), <YYYY-MM-DD>` under
    `status`, and commit and push that change alone ("Claim TODO-NNNN")
    before writing code. If the push is rejected, fetch and rebase; if the
    leaf now names another worker, drop your claim and pick another leaf.
    Never start a leaf claimed by another worker. To abandon a leaf, remove
    the line, set `- [ ]` again and push. Finishing moves the block out as
    in rule 15.

HSK 1 tutor (hsk1-tutor lane): the VM check programs (`course_check`, `load_check`, `engine_check`, `web_check`,
`web_tutor_check`, `assessment_check`) were removed on 2026-12-04 by the owner's decision. An acceptance line that names
one of them is met by `python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py` for data, `primec --emit=optcpp main.prime` for the code,
and a check of the behaviour in the browser against the deployed app.

## Task Template

```md
- [ ] TODO-<id>: Short title
  - owner: ai|human
  - status: ready|blocked|deferred
  - blocked_on: TODO-XXXX (required when status: blocked; omit otherwise)
  - claimed_by: worker-name (branch or worktree), YYYY-MM-DD (only while `[~]`; see rule 18)
  - created_at: YYYY-MM-DD
  - phase: Group/Phase name (optional)
  - parallel_track: short-track-name (required when listed in Ready Now)
  - depends_on: TODO-XXXX, TODO-YYYY (optional)
  - scope: ...
  - implementation_notes: optional, but required when source/test entry points are not obvious
  - acceptance:
    - ...
    - ...
  - stop_rule: ...
  - notes: optional
```

Dated investigation history for this task goes in `docs/roadmap/todo_log.md` under
a matching `## TODO-<id>` heading, not inline here.

## Open Tasks

### Queue Summary

Generated from each task block's own `status`/`parallel_track` fields -
re-derive after editing any block rather than hand-editing this table out
of sync with them.

| ID | Title | Status | Track |
| --- | --- | --- | --- |
| TODO-7581 | A person runs the hand checks the IDE and inspector leaves left pending | ready | ide-hand-checks |
| TODO-6359 | The HTTPS benchmark numbers are repeated on an idle machine | ready | https-bench |
| TODO-6367 | One real Let's Encrypt staging certificate is obtained and renewed on a public machine | ready | https-acme |
| TODO-6393 | The first ctest abort of TODO-6380 (49 results, then `Errors while running CTest`) is still unexplained | deferred | test-stability |
| TODO-5752 | x86_64 native and the Linux JIT take the address ABI of real calls | deferred | native-real-calls |
| TODO-6438 | Audio playback and a microphone so listening and speech evidence can leave pending | deferred | hsk1-tutor |
| TODO-6446 | Listening items play Mandarin through the browser's speech synthesis | deferred | hsk1-tutor |
| TODO-6563 | A native speaker reads word groups 1 to 5 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6716 | A native speaker reads word groups 6 to 29 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6888 | A native speaker reads the contrast pairs, usage notes and templates of 2026-12-07 | deferred | hsk1-tutor |
| TODO-6612 | The sentence tags were derived by rules and have not been read by a person | deferred | hsk1-tutor |
| TODO-7211 | The formatter keeps comments and offers the raise lint's fixes with the layout | deferred | dev-ide-12 |
| TODO-5821 | The first toolbar of a launch does not hold up the first frame | deferred | startup-toolbar |
| TODO-5603 | The real-launch baseline, measured by a person | ready | startup |
| TODO-6256 | A named key of a menu shortcut reaches AppKit as its name, not as a key | deferred | native-ui-shortcuts |
| TODO-5533 | Windows and Linux native UI backends | deferred | native-ui-platforms |
| TODO-6059 | Native x86_64 float to integer conversion saturates | deferred | numeric-conversions |
| TODO-6051 | Native x86_64 (ELF) division by zero is the VM's runtime fault | deferred | runtime-faults |
| TODO-6142 | The recursion depth of Linux x86_64 native and `exe` is measured | deferred | runtime-faults |
| TODO-6153 | Twelve gate tests hit the 295 s hard cap together and pass alone in under 11 s | deferred | flaky-tests |
| TODO-6305 | An operator program imports and parses twice, and a site the prediction cannot type validates twice | deferred | semantic-memory |
| TODO-6356 | A restart of an operator program appends the helper closure instead of redoing the round | deferred | semantic-memory |
| TODO-6067 | x86_64 native emits FMA3 `vfmadd231sd` and `vfmadd231ss` | deferred | stdlib-math-fma |
| TODO-5545 | Record the macOS AppKit manual smoke checklist | deferred | native-ui-macos-manual |
| TODO-6019 | PrimeScroll built by `make.prime` starts as fast as the script's, measured by a person | ready | build-dogfood |
| TODO-5932 | Libraries carry back-end code | deferred | lib-backend |
| TODO-6276 | `optexe` libraries carry a C++ unit | deferred | lib-backend |
| TODO-6277 | Native libraries are object files joined by a linker | deferred | lib-backend |
| TODO-6306 | Ending and reusing a native string arena costs two system calls | deferred | native-arena-stale-text |
| TODO-6318 | x86_64 native and the JIT emit `CallIndirect` | ready | lib-shapes-backends |
| TODO-6315 | The expansion of indirect calls is deleted | blocked | lib-shapes-backends |
| TODO-6859 | Switch `IrLowerer` to consume `HirModule` and delete duplicated AST type/method/template re-inference helpers | ready | gemini-audit |
| TODO-7357 | `IrLowerer::lower` takes only the `HirModule`: drop `Program` and `SemanticProgram` inference inputs | blocked | gemini-audit |
| TODO-7886 | Read binding and local-auto facts from the HIR in `compiler/ir/lowerer/` (TODO-7357b) | ready | gemini-audit |
| TODO-7916 | HIR binding type lookup plus inference/ and bindings/ readers (TODO-7886 split) | ready | gemini-audit |
| TODO-7917 | Binding readers in statements/, inline/, emit/, results/ (TODO-7886 split) | blocked | gemini-audit |
| TODO-7918 | Binding readers in access/, operators/, structs/ (TODO-7886 split) | blocked | gemini-audit |
| TODO-7887 | Read query, try and on-error facts from the HIR in `compiler/ir/lowerer/` (TODO-7357c) | ready | gemini-audit |
| TODO-7888 | Read collection specialization and array extent from the HIR in `compiler/ir/lowerer/` (TODO-7357d) | ready | gemini-audit |
| TODO-7889 | Read return facts and callable summaries from the HIR in `compiler/ir/lowerer/` (TODO-7357e) | ready | gemini-audit |
| TODO-7890 | Read struct and type metadata from the HIR in `compiler/ir/lowerer/` (TODO-7357f) | ready | gemini-audit |
| TODO-7891 | `IrLowerer::lower` loses `SemanticProgram` and the AST inference inputs; move or delete the semantic-product coverage validators (TODO-7357g) | blocked | gemini-audit |
| TODO-6861 | Port IR optimizer passes onto typed SSA IR and delete on-demand `IrCfg` stack-depth reconstruction | ready | gemini-audit |
| TODO-7381 | The optimizer takes SSA from the lowerer, so no `buildIrCfg` runs in the optimizer pipeline | blocked | ssa-optimizer |
| TODO-6862 | Lower typed SSA IR directly to VM, `optcpp`, Wasm, and native regalloc (retiring `IrVirtualRegister` and wrap opcodes) | ready | gemini-audit |
| TODO-7388 | Wasm emits from an `SsaModule` | ready | ssa-backends |
| TODO-7391 | x86_64 register allocation plans from an `SsaModule` | blocked | ssa-backends |
| TODO-7392 | `IrVirtualRegisterLowering` is deleted | blocked | ssa-backends |
| TODO-7393 | The `SextI32` and `ZextU8` wrap opcodes are replaced by typed SSA operations | blocked | ssa-backends |
| TODO-7406 | The serialized module and `--dump-stage=ir-optimized` come from the `SsaModule` | ready | ssa-backends |
| TODO-7408 | Wasm derives its structured control flow from the `SsaFunction` CFG | blocked | ssa-backends |
| TODO-7460 | Wasm emits every structurable function from the SSA structure, not only the ones the jump patterns refuse | blocked | ssa-backends |
| TODO-7409 | Wasm translates the scalar, memory and call instructions of an `SsaFunction` | blocked | ssa-backends |
| TODO-7410 | Wasm helper opcodes (print, file, heap, text, host) come from SSA and the PSIR walk is deleted | blocked | ssa-backends |
| TODO-7492 | x86_64 native shares one table of pure-opcode encodings and is checked against the numeric matrix | blocked | gemini-audit |
| TODO-7495 | A shared C-ABI runtime (`libprimestruct_rt`) backs the native heap, text and sync routines | ready | gemini-audit |
| TODO-7543 | The arm64 text routines (block sizes, limit, statistics) run in the runtime blob | blocked | gemini-audit |
| TODO-7545 | The hand-assembled arm64 allocator and its encodings are deleted | blocked | gemini-audit |
| TODO-7546 | x86_64 native calls an embedded runtime blob for heap, text and sync | blocked | gemini-audit |
| TODO-6866 | Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths | ready | gemini-audit |
| TODO-6867 | Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI | ready | gemini-audit |
| TODO-6871 | Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/` | ready | repo-architecture |
| TODO-7334 | Move `docs/failing_tests.md` into `docs/roadmap/` once `scripts/compile.sh` may change its path constant | deferred | repo-architecture |
| TODO-7758 | Make the VM answer `none` for a stale or foreign non-zero address in `checked<T>` (deferred) | blocked | ffi-core |
| TODO-7622 | Add `IrForeignImport`/`CallForeign`, `IrLinker` merge, and compact direct C lowering on `optcpp`/`optexe` | ready | ffi-core |
| TODO-7632 | Lower `CallForeign` (`abi="c"`) on Native (`arm64` C ABI, with explicit `x86_64` diagnostic) | blocked | ffi-native |
| TODO-7623 | Add C string (`c_str*`) and slice (`Slice<T> c_ptr_len`) boundary marshaling contracts | blocked | ffi-contracts |
| TODO-7633 | Add `[opaque handle destroy(fn)]` non-copyable RAII handle synthesis | blocked | ffi-contracts |
| TODO-7624 | Support non-capturing `[c_fn]` C function-pointer callbacks | blocked | ffi-contracts |
| TODO-7625 | Emit reachability-pruned C-ABI bridge `.dylib` for `primevm`, foreign threading transforms, and `primec_embed` guard | blocked | ffi-vm |
| TODO-7626 | Add `.psa` `foreign` section, `target=<triple>` check, and transitive native link propagation | blocked | ffi-modules |
| TODO-7627 | Add `std/build` `[Foreign]` settings and `b.foreignLibrary` (`lib:<name>`) with `.deps` caching and early cutoff | blocked | ffi-modules |
| TODO-7628 | Build standalone `libclang`-based `primec-bindgen` (`primec bind`) with `zlib`/`sqlite3` golden tests | blocked | ffi-bindgen |
| TODO-7629 | Implement `abi="cpp"` core (`layout(cpp_opaque)`, RAII lifecycle, `ps_cpp_try` -> `Result`, `std::` views) on `optcpp`/`optexe` | blocked | ffi-cpp |
| TODO-7634 | Add reachability-pruned `abi="cpp"` bridge for VM/Native and C++ header extraction in `primec-bindgen` | blocked | ffi-cpp |
| TODO-7630 | Add opt-in LLVM-IR static effect inference and verification in `primec-bindgen` for source-built C/C++ libs | blocked | ffi-cpp |
| TODO-7635 | Add inline aligned stack storage (`[struct layout(cpp)]`) for fixed-layout C++ value types on VM and Native | blocked | ffi-cpp |
| TODO-7719 | Add bounded `forall(k in a..b)` and `exists(k in a..b)` executable quantifier expressions | ready | verify-proptest |
| TODO-7720 | Add parameterized `[test require(...)]` with `check(...)` and a deterministic shrinking VM property runner | blocked | verify-proptest |
| TODO-7721 | Add Tier 1 zero-dependency interval and linear-inequality analysis over `SsaModule` | blocked | verify-ssa |
| TODO-7722 | Add proved runtime check erasure (bounds, divisor, contract checks) on `SsaModule` | deferred | verify-ssa |
| TODO-7723 | Parse and validate `[prove]`, `[invariant]`, `[decreases]`, `assert`, `[ghost]`, and `assume` transforms | deferred | verify-smt |
| TODO-7724 | Add Tier 2 SSA-to-SMT-LIB2 VC generation and `primec --prove` driver with deterministic `rlimit` | deferred | verify-smt |
| TODO-7725 | Add automatic vacuity checks, `--prove-strict`, and content-addressed `.ps/proof-cache/` | deferred | verify-smt |
| TODO-7726 | Add SMT-to-VM counterexample replay and 4-class structured JSON proof diagnostics | deferred | verify-agent-ux |
| TODO-7727 | Publish `proof_status`, `vacuity_status`, and transitive `trust_debt` in outline and PrimeScroll Trust Lens | deferred | verify-agent-ux |
| TODO-7728 | Extend `[prove]` to framed `Reference<T> mut` (`old`, `modifies`) and `[test prove]` theorem promotion | deferred | verify-advanced |
| TODO-7729 | Add `[struct invariant(...)]`, erased refinement aliases (`[type where(...)]`), and `[lemma]` helpers | deferred | verify-advanced |
| TODO-7741 | Reject a second live borrow of a place that a `mut` reference is borrowing | deferred | verify-prereq |

### Ready Now

Unclaimed `ready` leaves an AI worker can start; leaves with a `claimed_by` are not listed (rule 18). TODO-7406 is `ready` but waits on a user decision (what the dump shows) and TODO-6318 needs an x86_64 machine, so neither is listed here.

- TODO-7516 (gemini-audit): A binding of type `Task<T>` has the struct path of `T` in the semantic product and none in the HIR
- TODO-7517 (gemini-audit): A binding whose type is already a specialized or plain struct path has an empty struct path in the AST and a path in the HIR
- TODO-7719 (verify-proptest): Add bounded `forall(k in a..b)` and `exists(k in a..b)` executable quantifier expressions

### Immediate Next 10

1. TODO-7516
2. TODO-7517
3. TODO-7719

### Priority Lanes

Open work only; finished history is in `docs/roadmap/todo_finished.md` and `docs/roadmap/todo_archive/`. "Claimed" means a worker holds the leaf (`[~]`, `claimed_by`).

- Typed HIR boundary (gemini-audit, `docs/architecture/` Gemini audit plan): claimed TODO-6859 (IrLowerer consumes HirModule; the root of the lane); ready  (findings: the fact path's empty answer for types that are already struct paths stops the call-target chain); TODO-7357 last (after TODO-6859's other children)
- SSA optimizer and backends (ssa-optimizer, ssa-backends): claimed TODO-6861 (typed SSA optimizer), TODO-6862 (lower SSA to every backend), TODO-7388 (Wasm from SsaModule); ready TODO-7406; blocked: TODO-7381 (after TODO-6861), TODO-7408 then TODO-7409 then TODO-7410 (Wasm chain), TODO-7460 (Wasm structurable functions), TODO-7391 then TODO-7392 (x86_64 regalloc), TODO-7393 (after TODO-7357)
- Native runtime and numeric parity (gemini-audit): claimed TODO-7495 (shared C-ABI runtime), TODO-6866 (numeric semantics), TODO-6867 (ARM64 allocator ABI); blocked: TODO-7543 then TODO-7545 then TODO-7546 (runtime blob), TODO-7492 (x86_64 opcode table)
- Libraries and indirect calls (lib-shapes-backends, lib-backend): ready TODO-6318; blocked TODO-6315 (after TODO-6318); deferred TODO-5932, TODO-6276, TODO-6277 (library back-end code, no scheduled owner)
- Editor and UI (ready, AI):  (`ps_ui_open_panel` in snapshot runs) (snapshot picture memory) (AppKit display click names the wrong window); deferred TODO-6256 (named shortcut keys), TODO-5533 (Windows and Linux UI backends, platform scope to decide), TODO-7211 (formatter comments, IDE slice 12); a person: TODO-7581 (fourteen pending IDE/inspector hand checks in a real window)
- Startup (wait on a person): TODO-5603 (real-launch baseline, a person measures), TODO-6019 (`make.prime` build starts as fast as the script's, a person measures); deferred TODO-5821 (first toolbar, a person)
- macOS manual check (needs macOS and a person): TODO-5545 (AppKit smoke checklist)
- HTTPS: ready TODO-6359 (benchmark on an idle machine), TODO-6367 (real Let's Encrypt staging certificate, a person on a public machine)
- HSK 1 tutor (hsk1-tutor): deferred, each waits on a person or a device: TODO-6563, TODO-6716, TODO-6888 (native speaker reviews), TODO-6612 (sentence tags read by a person), TODO-6438 (audio playback and a microphone), TODO-6446 (speech synthesis listening items)
- x86_64 machine needed (deferred): TODO-6059 (float to integer saturation), TODO-6051 (ELF division by zero), TODO-6142 (recursion depth), TODO-6067 (FMA3), TODO-5752 (real-call address ABI)
- Test stability (deferred): TODO-6393 (ctest abort, waits for a second occurrence), TODO-6153 (twelve gate tests hit the hard cap together)
- Semantic memory (deferred): TODO-6305 (double import and parse of an operator program), TODO-6356 (restart appends the helper closure)
- Native arenas (deferred): TODO-6306 (two system calls per string arena end and reuse)
- Repository architecture: TODO-6871 (promote showcase apps to `apps/`, do not start); deferred TODO-7334 (move `docs/failing_tests.md`, waits for `scripts/compile.sh` to change its path constant)
- C/C++ FFI (`docs/architecture/FfiPlan.md`): ready Phase 1 TODO-7622; blocked Phase 1 TODO-7632; Phase 2 TODO-7623, TODO-7633, TODO-7624, TODO-7625; Phase 3 TODO-7626 -> TODO-7627 -> TODO-7628; Phase 4 TODO-7629 -> TODO-7634 -> TODO-7630, TODO-7635
- Formal verification (`docs/architecture/FormalVerificationPlan.md`, revised 2026-12-15): ready TODO-7719 (bounded `forall`/`exists`); blocked Phase 1 TODO-7720 (parameterized `[test]` property runner) and Phase 2 TODO-7721 (Tier 1 SSA interval analysis, facts only); deferred TODO-7741 (`mut` reference exclusivity), Phase 3 TODO-7723..7725, Phase 4 TODO-7726, TODO-7727, Phase 5 TODO-7728, TODO-7729, Phase 6 TODO-7722 (opt-in check erasure, last)

### Execution Queue

1. Unclaimed ready leaves in the order of Immediate Next 10; a leaf with a `claimed_by` belongs to its worker.
2. Typed HIR lane: the binding leaves (TODO-7506..7509, 7515..7518) and the method-call readers (TODO-7521..7525, landed); TODO-7357 last, then TODO-7393.
3. SSA lane: TODO-6861 then TODO-7381; Wasm chain TODO-7388, TODO-7408, TODO-7409, TODO-7410, TODO-7460; x86_64 chain TODO-7391, TODO-7392.
4. Native runtime lane: TODO-7495 then TODO-7543, TODO-7545, TODO-7546; TODO-7492 on its own.
5. C/C++ FFI lane (`docs/architecture/FfiPlan.md`): Phase 1 TODO-7631, TODO-7620..7622, TODO-7632; Phase 2 TODO-7623, TODO-7633, TODO-7624, TODO-7625; Phase 3 TODO-7626..7628; Phase 4 TODO-7629, TODO-7634, TODO-7630, TODO-7635.
6. Formal verification lane (`docs/architecture/FormalVerificationPlan.md`): Phase 1 TODO-7719 -> TODO-7720; Phase 2 TODO-7721; the rest is deferred (prerequisite TODO-7741; Phase 3 TODO-7723 -> TODO-7724 -> TODO-7725; Phase 4 TODO-7726, TODO-7727; Phase 5 TODO-7728 -> TODO-7729; Phase 6 TODO-7722).
7. Waiting on a person: TODO-5603, TODO-6019, TODO-6367, TODO-5545, TODO-5821, the native-speaker reviews (TODO-6563, TODO-6716, TODO-6888, TODO-6612).
8. Waiting on an x86_64 machine: TODO-6059, TODO-6051, TODO-6142, TODO-6067, TODO-5752.
9. Waiting on a decision or a trigger: TODO-5533, TODO-6393, TODO-6153, TODO-7334, TODO-6871 (do not start), TODO-6438, TODO-6446, TODO-6256, TODO-7211, the library leaves (TODO-5932, TODO-6276, TODO-6277), TODO-6305, TODO-6356, TODO-6306, TODO-6315 (after TODO-6318), TODO-6359 (idle machine).

### Task Blocks

- [ ] TODO-6359: The HTTPS benchmark numbers are repeated on an idle machine
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/architecture/WebAppsPlan.md, HTTPS)
  - parallel_track: https-bench
  - scope: The HTTPS scenario of benchmarks/http (list page over TLS against plain HTTP) was measured on 2026-12-02 with a load average of 30 to 65 from other agents' builds, so the plain `serve` row (114 requests/s against 189 for one worker) is not trustworthy. Repeat `python3 benchmarks/http/run_http_benchmarks.py --build-dir build-release` alone on an idle machine (load average under 1 before each scenario) and replace the table in docs/architecture/WebAppsPlan.md (HTTPS); if the handshake dominates, say what share of a request it is.
  - acceptance:
    - the table in docs/architecture/WebAppsPlan.md has load averages under 1 and no plain-HTTP row that is slower than the same server with more work
  - repro: run the benchmark script on a busy machine; the plain `serve` list page row comes out slower than `1 worker`.
  - stop_rule: re-measure and record; no server changes.

- [ ] TODO-6367: One real Let's Encrypt staging certificate is obtained and renewed on a public machine
  - owner: person
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/architecture/WebAppsPlan.md, HTTPS)
  - parallel_track: https-acme
  - depends_on: TODO-6347 (landed)
  - scope: The ACME manager of TODO-6347 is tested against Pebble only. On a machine with a public DNS name and ports 80 and 443 reachable, run the ACME example of docs/spec/stdlib-reference.md (ACME) against the staging directory (the default), check that a certificate is issued and served (`openssl s_client -connect name:443 -servername name`), that a restart reuses the stored certificate, and that a renewal swaps it in (shorten the wait by moving the clock of `acme_renew_if_due` in a scratch program, or wait). Record the date, the directory, what was seen and any difference from Pebble in docs/roadmap/todo_log.md.
  - acceptance:
    - a note in docs/roadmap/todo_log.md under TODO-6347 with the result
  - stop_rule: one staging certificate; no production certificate, no load test.

- [ ] TODO-7581: A person runs the hand checks the IDE and inspector leaves left pending
  - owner: person
  - status: ready
  - created_at: 2026-12-13
  - phase: IDE slices 5 to 12 and the dev-box view (docs/architecture/AiWorkflowPlan.md, section 9)
  - parallel_track: ide-hand-checks
  - scope: Fourteen finished leaves landed with a `log:` line "hand check pending (a person, real window)" that names what to click and what should show: TODO-6340, TODO-7121, TODO-7123, TODO-7125, TODO-7128, TODO-7130, TODO-7136, TODO-7138, TODO-7139, TODO-7141, TODO-7152, TODO-7180, TODO-7181, TODO-7198 (their blocks are in `docs/roadmap/todo_archive/2026-12.md`). Their automated tests pass; the checks need a real window, which the agents may not open.
  - acceptance:
    - each of the fourteen checks is run in a real window and its result written on this leaf; each one that fails gets its own leaf with a repro
  - stop_rule: running and recording the fourteen checks; fixes are their own leaves.

- [ ] TODO-6393: The first ctest abort of TODO-6380 (49 results, then `Errors while running CTest`) is still unexplained
  - owner: ai
  - status: deferred
  - created_at: 2026-12-03
  - phase: Test infrastructure
  - parallel_track: test-stability
  - depends_on: a second occurrence
  - scope: TODO-6380 could not reproduce the one observed run (gate on master 82906f7a3, 2026-12-02): no ctest, watchdog or soa-test path in the repo stops a run after 49 results with `Errors while running CTest` (a signal makes ctest exit 130/143 with that text absent; the watchdog runs its command in its own session). Three defects that turn any stopped run into a misleading report were found and fixed there. When it happens again, the watchdog now names a signal that ended a watched command (`test_watchdog: the command was ended by SIGKILL (9) ...`), and the gate leaves no stale `LastTestsFailed.log`; read both in the saved `LastTest.log`/gate output, name the cause and fix it.
  - repro: unknown; keep the gate output and `build-release/Testing/Temporary/*` of the failing run.
  - acceptance:
    - the cause is named with evidence, and fixed with a test or shown to be outside the repo
  - stop_rule: the one abort; no other test changes.

- [ ] TODO-6019: PrimeScroll built by `make.prime` starts as fast as the script's, measured by a person
  - owner: ai
  - status: ready
  - created_at: 2026-11-17
  - phase: Build system (acceptance of TODO-5920 that needs a window; see docs/roadmap/todo_log.md)
  - parallel_track: build-dogfood
  - scope: A person builds both executables (`./scripts/packaging/build_native_app.sh examples/apps/text_editor/main.prime /path/script_primescroll` and `primec build examples/apps/text_editor`, which writes `examples/apps/text_editor/out/primescroll`) from one commit and runs `scripts/dev/measure_startup.sh` on each, which shows a window; the agent that wrote make.prime may not open windows. The generated C++ of the two is byte-identical and the dynamic library lists equal (docs/roadmap/todo_log.md), so the expected result is "within noise".
  - acceptance:
    - the medians of both executables are recorded in docs/roadmap/todo_log.md and are within noise
    - the executable from `primec build` launches and opens a document
  - stop_rule: measuring and recording; no code change unless the medians differ, then file the cause.

- [ ] TODO-5752: x86_64 native and the Linux JIT take the address ABI of real calls
  - owner: ai
  - status: deferred
  - created_at: 2026-11-09
  - phase: Optimizing backends (split from TODO-5740)
  - parallel_track: native-real-calls
  - scope: Since TODO-5740 the arm64 native backend takes the address ABI of real calls (docs/spec/vm-design.md, Real calls): its locals live at machine addresses in frames that stay in place while callees run, so the lowering sets `realCallAllowStructs` for `IrValidationTarget::Native` on an arm64 macOS host only (compiler/ir/lowerer/pipeline/IrLowererLowerSetupStage.cpp). The x86_64 native backend also addresses locals by machine address (rbp-relative), but its register allocator and local promotion were never run with cross-frame addresses, and the Linux JIT translates VM-numbered addresses against the current frame and refuses a function that takes a local address and calls. Enable the address ABI for x86_64 native (checking that address-taken locals stay in memory across calls) and number the JIT's local addresses across frames as the VM does. Deferred: needs a Linux x86_64 machine to run.
  - acceptance:
    - x86_64 native and the JIT run the real-call program-matrix cases (struct, `mut` and Reference parameters, struct results, runtime errors) with real calls; the JIT no longer refuses such modules
    - full release gate green on Linux x86_64
  - stop_rule: local addressing and real calls on x86_64 native and the JIT.

- [ ] TODO-6438: Audio playback and a microphone so listening and speech evidence can leave pending
  - owner: ai
  - status: deferred
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (examples/apps/hsk1_tutor/docs/Hsk1TutorPlan.md)
  - parallel_track: hsk1-tutor
  - scope: audio was deferred (2026-12-03), so listening and speech modalities stay pending and a skill that needs them never reaches its target, which keeps the final assessment locked for real learners (only the labelled preview opens it). Add Mandarin audio (a configured source or recordings) and local microphone capture, so those modalities can earn levels and the assessment's audio questions can be answered.
  - acceptance:
    - a listening item plays audio and its answer counts as listening evidence
    - the assessment can unlock once the other rules hold
  - stop_rule: listening first; speech and a reviewer path are a separate leaf.
  - notes: 2026-12-03, listening playback through the browser's speech synthesis is split out as TODO-6446; this leaf keeps bundled audio and the microphone.

- [ ] TODO-6446: Listening items play Mandarin through the browser's speech synthesis
  - owner: ai
  - status: deferred
  - decision: 2026-12-03, the owner skips audio for now; keep this as the cheapest first audio slice for when it is picked up.
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (examples/apps/hsk1_tutor/docs/Hsk1TutorPlan.md; idea from an alternate single-file implementation the owner shared, 2026-12-03)
  - parallel_track: hsk1-tutor
  - scope: the brief (section 7) accepts browser Mandarin TTS "when it speaks the intended prompt accurately". The alternate app plays each listening prompt with `speechSynthesis` and a `zh-CN` voice at rate 0.86, requires one play before the answer is accepted, counts replays, and says "No Mandarin voice available: skip without penalty" when the browser has none. Do the same in web_script.prime for items with `modality: listening`: a Play and a Slower button, the transcript hidden until submission, and the item left pending (as today) when no Mandarin voice exists. Give each listening item an `audio` text (the sentence to speak) in course/*.json instead of the "Play ..." prompt text, and keep a list of high-risk readings (homographs, tone contrasts, 一/不 sandhi) checked by ear. This is the first slice of TODO-6438; the microphone stays there.
  - acceptance:
    - with a Mandarin voice, a listening item plays, accepts an answer after one play and counts as listening evidence
    - without one, the item says so and stays pending (the TODO-6437 audio-off check still passes)
    - course_check fails a listening item that has no `audio` text
  - stop_rule: playback of listening items; speech capture is TODO-6438.
  - repro: on the live site every listening item shows "This question needs listening" with no way to play it.

- [ ] TODO-6563: A native speaker reads word groups 1 to 5 and fills reviewed_by
  - owner: human
  - status: deferred
  - deferred_reason: needs a native speaker of Mandarin
  - created_at: 2026-12-04
  - phase: HSK 1 tutor word groups (examples/apps/hsk1_tutor/docs/Hsk1WordGroupsPlan.md section 5)
  - parallel_track: hsk1-tutor
  - scope: course/groups.json groups me-and-you, greetings, people, very-also-all and numbers carry examples, a story and questions written without a native speaker. Spots to check first: 认识你们，高兴！ (a bare 高兴 without 很, which comes in group 4), 对不起，请问！, 我见他。, 我们再见他吧。, 你高兴一点儿。, 我好一点儿。 and 小朋友不是学生。 Set reviewedBy and reviewedOn on each group once read; correct whatever sounds wrong.
  - acceptance:
    - reviewedBy and reviewedOn are set for the five groups, or each correction is made
    - the coverage page's review list no longer names them
  - stop_rule: the five groups; later groups get their own review leaf.
  - repro: open /coverage: the five groups are listed as waiting for a native-speaker review.
  - notes: TODO-6948 (2026-12-07, sbs-c) rewrote the stories and story questions of groups 1 to 15 as 15 to 20 line graded dialogues and narratives with speakers; the full text is in examples/apps/hsk1_tutor/docs/review/stories-2026-12.md and waits for the same reader.

- [ ] TODO-6888: A native speaker reads the contrast pairs, usage notes and templates of 2026-12-07
  - owner: human
  - status: deferred
  - deferred_reason: needs a native speaker; the same reader as TODO-6563 and TODO-6716
  - created_at: 2026-12-07
  - phase: HSK 1 tutor content gaps
  - parallel_track: hsk1-tutor
  - scope: 140 contrast pairs (course/groups.json, groups 6 to 29), 4 comparisons and 10 usage notes (course/usage.json: ta-tamen, wo-women, youxie-yixie, bian; 大家 它 这个 这些 那些 外边 口 些 遍 真) and 10 templates (course/templates.json, T-speak-language to T-class-today) were written without a native reader. TODO-6716 covers the group sentences, stories and questions, not the contrast pairs or the templates. Points to judge first: 这个歌很好 (首 is not a course word), 他们一半是学生, 现在很早, 我女儿两岁 and the 这个书 note. TODO-6946 (2026-12-07, sbs-a) adds 41 items and lessons 26 to 31 in course/items_sentence.json, items_reading.json and lessons.json and 309 grammar tags on group lines; its new sentences are listed in that commit's report and wait for the same reader. TODO-6947 (2026-12-07, sbs-a) adds 19 items and lessons 32 and 33 and 2066 rule-derived grammar tags (the same caveat as TODO-6612); its new sentences are listed in that commit's report. sbs-a TODO-6965 commit: /characters component index and part drill, per-learner recognition character tracking. sbs-a d718c93d0 (2026-12-08): 你们都是真好朋友！ in group very-also-all is now 你们都是好朋友！. sbs-a TODO-6966 commit (2026-12-08): assessment scenarios SC3 and SC4 (course/items_reading.json) and 10 medium-band lines in groups greetings and people; full text with glosses in examples/apps/hsk1_tutor/docs/review/content-2026-12.md. sbs-a TODO-6952 commit (2026-12-08): 33 templates (course/templates.json, T-pronoun-at-home to T-tomorrow-do), 14 difficulty-4 check items, the C2-c1, C2-r1 and L2-w2 fixes and imageFillers for 11 actions with no picture; every template fill and item is in the same review file. sbs-a TODO-6953 commit (2026-12-08): 23 register notes in course/usage.json (岁 to 没事) and 20 confusable groups in course/confusables.json (午 牛 to 有 友), listed in the same review file. sbs-c TODO-6964 commit (2026-12-08): 12 everyday reading pieces (chats, a card, signs, a menu, timetables, a weather report) in course/artifacts.json; every piece with its English gloss, questions and answers is in examples/apps/hsk1_tutor/docs/review/artifacts-2026-12.md. sbs-b TODO-6950 commit (2026-12-08): 7 text conversations in course/roleplays.json (RP-classmate to RP-dinner), every turn, accepted answer and gloss in examples/apps/hsk1_tutor/docs/review/roleplay-2026-12.md. sbs-b TODO-6951 commit (2026-12-08): 8 more conversations (RP-trip to RP-baozi) in the same file and review sheet.
  - acceptance:
    - every pair, note and template is read, wrong lines are corrected or removed, and the reader is named in examples/apps/hsk1_tutor/docs/Hsk1ContentGaps.md
  - stop_rule: the content of 2026-12-07 only.
  - repro: `git log --oneline -- examples/apps/hsk1_tutor/course/groups.json examples/apps/hsk1_tutor/course/usage.json examples/apps/hsk1_tutor/course/templates.json` shows the three commits of 2026-12-07; no field records a reader.

- [ ] TODO-6716: A native speaker reads word groups 6 to 29 and fills reviewed_by
  - owner: human
  - status: deferred
  - deferred_reason: needs a native speaker of Mandarin; the groups' content is written (TODO-6561, TODO-6706 to TODO-6709)
  - created_at: 2026-12-04
  - phase: HSK 1 tutor content gaps (examples/apps/hsk1_tutor/docs/Hsk1WordGroupsPlan.md section 5; follow-up of TODO-6563)
  - parallel_track: hsk1-tutor
  - scope: TODO-6563 says later groups get their own review leaf. When groups 6 to 29 are written, a native speaker reads their sentences, stories and questions, the usage notes of TODO-6713 and TODO-6714 and the sentence tags (TODO-6612), corrects what sounds wrong and sets reviewedBy and reviewedOn on each group.
  - acceptance:
    - reviewedBy and reviewedOn are set for groups 6 to 29, or each correction is made
  - stop_rule: groups 6 to 29; do not start before their content is complete.
  - repro: `python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py --gaps`: "groups read by a native speaker" is 0 of 29.
  - notes: TODO-6948 (2026-12-07, sbs-c) rewrote the stories and story questions of groups 1 to 15 as 15 to 20 line graded dialogues and narratives with speakers; the full text is in examples/apps/hsk1_tutor/docs/review/stories-2026-12.md and waits for the same reader.
  - notes: TODO-6949 (2026-12-08, sbs-c) replaced the stories of groups 16 to 29 with graded dialogues and narratives of 16 to 20 lines and 4 or 5 questions; their full text and the points to judge first are in examples/apps/hsk1_tutor/docs/review/stories-2026-12.md.

- [ ] TODO-6612: The sentence tags were derived by rules and have not been read by a person
  - owner: human
  - status: deferred
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (found implementing TODO-6584)
  - parallel_track: hsk1-tutor
  - scope: The `patterns` tags of the 274 course sentences and the `meaning` of the item sentences were written by a rule list (token to grammar point) and from the item prompts, then checked only for consistency (a known grammar point with a skill, a band that fits the words). Borderline cases: 在 before a verb is tagged G-progressive and 在 before a place G-zai (我在学校学习 is G-zai only, as no point covers a place before the verb), 有 after a location word also G-existence, and 一遍, 一下 and 有点儿 carry no pattern. A native speaker or the owner reads the tags with the groups' review (reviewedBy) and corrects them. The same review covers `course/taiwan.json` (the Taiwan words and readings of the word page, TODO-6678).
  - acceptance:
    - a reviewer signs the tags off or lists corrections
  - stop_rule: the review of the tags.
  - repro: `grep patterns examples/apps/hsk1_tutor/course/items_sentence.json | head`.

- [ ] TODO-5821: The first toolbar of a launch does not hold up the first frame
  - owner: human
  - status: deferred
  - created_at: 2026-11-09
  - phase: Native PrimeScroll startup (docs/architecture/NativeUiPlan.md section 1)
  - parallel_track: startup-toolbar
  - scope: A `.prime` or markdown file opened at launch spends 45 to 70 ms in `ps_ui_window_set_toolbar` before the first frame: the first `NSToolbar` of a process costs that much whatever it holds (measured 2026-11-09 in a scratch AppKit program: an empty toolbar, items without images, every `toolbarStyle`, and a titlebar accessory view of buttons instead were no cheaper). Choose between attaching the toolbar right after the first frame (the window then grows its title bar a frame later: a visible shift), drawing the controls inside the content view, or keeping it before the frame.
  - acceptance:
    - opening a `.prime` file at launch spends at most 15 ms of ps_ui calls on its toolbar before the first frame, or the plan records why it stays (the person's choice); full release gate green
  - stop_rule: the launch document's toolbar only.
  - notes: deferred for the user's choice: the cheap options change what the first frame shows.

- [ ] TODO-5603: The real-launch baseline, measured by a person
  - owner: human
  - status: ready
  - created_at: 2026-10-26
  - phase: Native PrimeScroll startup (docs/architecture/NativeUiPlan.md section 1)
  - parallel_track: startup
  - scope: The audit, the guard (CTest `PrimeStruct_native_ui_startup_guard`: images beyond a plain AppKit program) and `scripts/dev/measure_startup.sh` are done (docs/roadmap/todo_log.md under TODO-5603); `measure_app_startup.sh` is gone. Steps (1) and (2) were measured on 2026-11-19 by an agent the user allowed to show windows, on fresh `ditto` copies of the master bundle (signed and warmed as the install recipe does; the installed app was not touched) and are in docs/architecture/NativeUiPlan.md section 1 ("The real-launch baseline of TODO-5603"): (1) `--open --runs 10` first text 305 ms without a file and 330 ms with a small `.txt`; (2) the first launch after an install and warm-up started `main` 4 to 23 ms later than the second, inside the expected 50 ms. Left, for a person at the Mac with a quiet machine (the load stayed at 6 to 20 from other jobs for four hours, so the agent could not get under 4): (3) a sampled real launch for TODO-5756, `scripts/dev/measure_startup.sh --open --sample --runs 3 ~/Applications/PrimeScroll.app` with load under 4 (expected `app_init` at most 150 ms; at load 9.4 on a copy it was 164 ms with `ps_ui_init` at 101 ms, so no verdict), and in the unified log (`log show --last 2m --predicate 'process == "PrimeScroll" OR process == "SafariPlatformSupport.Helper"'`) no AutoFill helper, Writing Tools or window restoration before the first drawn text (the agent's `log show --last 20m` for those processes printed no entries at all, so it checked nothing). Steps (1) and (2) on the installed copy after a reinstall, if the person wants the installed bundle itself measured.
  - acceptance:
    - the numbers of (1) to (3), with the load average, are in docs/architecture/NativeUiPlan.md section 1 and docs/roadmap/todo_log.md; anything over its expectation gets a TODO
  - stop_rule: measurement only.
  - notes: step (3) needs a quiet machine and a person (or an agent allowed to show windows) at the Mac; the guard counts images, not milliseconds.

- [ ] TODO-6256: A named key of a menu shortcut reaches AppKit as its name, not as a key
  - owner: ai
  - status: deferred
  - created_at: 2026-11-24
  - phase: Native UI and host calls (found while landing TODO-6239 and TODO-6237)
  - parallel_track: native-ui-shortcuts
  - scope: An item added with `"cmd+return"`, `"cmd+left"` or `"f5"` is valid for `primec::ui::parseShortcut`, but `parseShortcut` in `runtime/ui/src/appkit/NativeUiAppKit.mm` gives `NSMenuItem` the key `"return"` / `"left"` / `"f5"` as its `keyEquivalent`, a string of several characters, where AppKit takes one character (`"\r"`, `NSLeftArrowFunctionKey`, `NSF5FunctionKey`). The behavior is unchanged from before the parser was shared, and it was found by reading the code: it is not verified on a Mac, because no window may be opened here. Map each named key of NativeUiShortcut.h to its character in the AppKit backend.
  - acceptance:
    - (the table landed 2026-11-25: `namedKeyEquivalent` in runtime/ui/src/appkit/NativeUiAppKit.mm maps each named key to its AppKit character, and the AppKit backend compiles; what is left is the hand check) a hand check on a Mac (a person) that a menu item with `"cmd+left"` and one with `"f5"` fires its command from the keys; the mapping is a table in the AppKit file with a comment naming each AppKit constant
    - the AppKit backend compiles and the headless contract and shortcut suites pass
  - stop_rule: the key equivalent of named keys in the AppKit backend; no change to the parser or to the headless backend.
  - repro: `primec/ui/NativeUiShortcut.h` accepts the key; read `parseShortcut` in `runtime/ui/src/appkit/NativeUiAppKit.mm` (a hand check on a Mac, not run here).
  - notes: deferred: small, not on the critical path of an open goal.

- [ ] TODO-5533: Windows and Linux native UI backends
  - owner: ai
  - status: deferred
  - created_at: 2026-10-08
  - phase: Native UI (docs/architecture/NativeUiPlan.md)
  - parallel_track: native-ui-platforms
  - decision (owner, 2026-12-01): Linux uses GTK 4; Windows uses whatever is the best native toolkit there (Win32 common controls unless something better shows up). Paused until development moves to a Linux machine; nothing here can build or run either backend.
  - depends_on: TODO-6238, TODO-6239
  - scope: Implement the version-0 ABI (130 functions, `runtime/ui/include/primec/ui/NativeUi.h`) with Win32 common controls and with GTK 4, following the coverage matrix in docs/architecture/NativeUiPlan.md section 9. What is known on 2026-11-24: the AppKit backend is 5,369 lines (`runtime/ui/src/appkit/NativeUiAppKit.mm`) and the headless one 3,100 (`runtime/ui/src/headless/`); a native program reaches a backend by name (the direct native build on macOS loads `libps_ui_appkit.dylib` through `LC_LOAD_DYLIB`, `scripts/packaging/build_native_app.sh`); `optexe` programs reach shims by `--link-arg` (the `/std/os` precedent: `os_posix.cpp`); primec has almost no Windows host support (`_WIN32` appears in four files, none in the build of the compiler's backends); nothing on this Mac can compile or run GTK or Win32 code (no GTK headers, no windows may open), so a backend cannot be verified here. The two slices that can be prepared and verified on macOS are TODO-6238 (a backend-neutral contract test) and TODO-6239 (portable shortcut parsing). The rest is platform scope, and it is the owner's.
  - options_to_decide:
    - A. Linux first, GTK 4, shipped as an `optexe` program plus a C++ shim file linked with `--link-arg` (`stdlib/std/ui/native/ui_gtk4.cpp`, one `.cpp` file per ABI group), verified by the contract test of TODO-6238 under `xvfb-run` (or `GDK_BACKEND=broadway`) in `.github/workflows/release-gate.yml` on ubuntu. Windows later, after the compiler itself runs on Windows. Cost: a Linux CI image with `libgtk-4-dev`; the first backend is about the size of the headless one plus widgets (estimate 4,000 lines), done in slices per ABI group (window and text view, menus, controls, dialogs, toolbar, tabs, markdown preview). Recommended.
    - B. Both platforms in parallel, Windows through the VM runner (`primestruct_app_runtime` with bytecode, built by MSVC or clang-cl) and Win32 plus RichEdit. Cost: needs a Windows CI machine and the compiler's runtime library building on MSVC (not verified; `CMakeLists.txt` has MSVC branches at lines 138 and 1154 only); the VM runner is the only route until the native emitters have a PE target.
    - C. Linux through Qt instead of GTK 4 (one toolkit also covers Windows). Cost: a large dependency with an LGPL or commercial licence and a moc step; the plan (section 9) chose native widgets per platform so the app looks native.
  - acceptance:
    - the choice recorded here, then one leaf per platform and per ABI group, each verified by the contract test running on the new backend
    - full release gate green
  - stop_rule: split into one leaf per platform before implementation.
  - notes: deferred until the owner chooses; a backend leaf needs a machine that can build and run it.

- [ ] TODO-6059: Native x86_64 float to integer conversion saturates
  - owner: ai
  - status: deferred
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10 (split from TODO-5516)
  - parallel_track: numeric-conversions
  - depends_on: TODO-6056
  - scope: `CVTTSS2SI`/`CVTTSD2SI` return the integer indefinite value (0x8000000000000000) for NaN and out of range values, so x86_64 native differs from the rule (template, register-allocated and JIT emitters, and the u64 path that splits at 2^63). After the conversion, compare for the indefinite value and fix it up (NaN to 0, positive to the maximum, negative to the minimum), and narrow to the i32 range for the I32 forms.
  - acceptance:
    - the TODO-6056 matrix case passes on `native-O0` and `native-O2` on a Linux x86_64 machine
    - full release gate green on Linux x86_64
  - stop_rule: x86_64 float to integer only.
  - notes: deferred: needs a Linux x86_64 machine to run; an untested encoding is not landed (as TODO-6051).

- [ ] TODO-6051: Native x86_64 (ELF) division by zero is the VM's runtime fault
  - owner: ai
  - status: deferred
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10 (split from TODO-5517)
  - parallel_track: runtime-faults
  - scope: `X64Emitter::emitDiv`/`emitDivU` and the register-allocated `DivI32`/`DivI64`/`DivU64` emit `idiv`/`div` with no zero check, so a zero divisor raises SIGFPE (the Linux x86_64 JIT already reports the VM fault). Also `INT64_MIN / -1` raises SIGFPE from `idiv` instead of wrapping as the VM does. Same fix as arm64 native (zero check, then the fault message and exit 3) (the fault message and exit 3 through the existing x64 exit stubs).
  - acceptance:
    - the `runtime_faults` matrix suite passes on `native-O0` and `native-O2` on a Linux x86_64 machine
    - full release gate green on Linux x86_64
  - stop_rule: x86_64 division only.
  - notes: deferred: needs a Linux x86_64 machine to run; the worker of the arm64 fix only had arm64 macOS, and an untested encoding is not landed.

- [ ] TODO-6142: The recursion depth of Linux x86_64 native and `exe` is measured
  - owner: ai
  - status: deferred
  - created_at: 2026-11-20
  - phase: Correctness audit 2026-10 (split from TODO-5517, TODO-6052)
  - parallel_track: runtime-faults
  - scope: vm-design.md (Errors, "Recursion limits") states the macOS arm64 depths of `--emit=native` (SIGSEGV past 8000 to 20000 levels) and `--emit=exe` (20000 to 50000) and says the Linux x86_64 ones are not measured. Measure the same recursive `i32` function (`plus(depth(n - 1i32), 1i32)`) on Linux x86_64 with the default `ulimit -s` and write the two depths into the paragraph.
  - acceptance:
    - the paragraph states the measured Linux x86_64 depths of `native` and `exe`, and the exit status past the limit
    - full release gate green
  - stop_rule: measurement and documentation; no stack-depth check is added.
  - repro: a function `[return<i32>] depth([i32] n)` returning `plus(depth(n - 1i32), 1i32)` for `n > 0`, built with `primec --emit=native` and `--emit=exe`, run at depths 8000, 20000, 50000.
  - notes: deferred: needs a Linux x86_64 machine (the 2026-11-20 worker had arm64 macOS only; as TODO-6051).

- [ ] TODO-6153: Twelve gate tests hit the 295 s hard cap together and pass alone in under 11 s
  - owner: ai
  - status: deferred
  - created_at: 2026-11-21
  - phase: Tests (found by the release gate of TODO-6140)
  - parallel_track: flaky-tests
  - scope: One `./scripts/compile.sh --release` run (a second heavy gate was probably running on the machine; the run took 2037 s against 572 s for an earlier run of nearly the same tree) failed twelve tests, all among the first 150 to finish, with `test_watchdog: killed at the hard cap of 295 s`: `compile_run_vm_core_result_exit_codes_1_4` and `_5_8`, `compile_run_vm_outputs_ir_and_output_modes_argv_arrays_77_86_part2_49_49`, `program_matrix_tasks_10_10`, `_15_15`, `_30_30`, `_31_31`, `_32_32`, `program_matrix_text_views_1_1`, `program_matrix_element_assign_2_2`, `_4_4` and `program_matrix_element_receivers_3_3`. Rerun alone they pass in 6 to 11 s each.
  - measured (2026-11-21, ai-flaky, release build of this tree, `nice -n 10 ctest --parallel 22`, 11 cores, other agents' gates running): (1) the twelve tests share no lock, port, cache, temp directory or stdin: each writes under its own `testScratchPath` name, the compile-run and matrix helpers shell out to `./primec`/`primevm` (and `node` for Wasm cases) with no shared file, and nothing in src/, tests/ or scripts/ takes a `flock`/`lockf`/`O_EXCL` lock outside the VM, the build runner and the UI script runner. (2) All twelve started together on the machine at load 99 to 111 with swap 5.9 of 7 GB used and about 5000 free pages: they finished in 18 to 23 s each (23 s for the group), so a stalled 295 s needs a further factor of 13 that load alone did not produce in this run of the group (the full gate of this change is the second measurement). (3) The "primec: X is running" beat is only written while the process tree's CPU time advances, so the killed tests were consuming CPU, not blocked; the kill message could not say where. Not reproduced, so no cause is claimed: the evidence fits a machine-wide stall during the first minutes of that run (memory pressure and swap with a second gate and two `primec` experiments), not a property of the twelve tests.
  - note: 2026-11-23: a full gate an agent started without `caffeinate` had 40 timeouts at about 457 s, all at once; every later gate run under `caffeinate -i` was clean. This points at the machine sleeping or stalling, not at load or at the tests.
  - note: 2026-11-26: recurrence under `caffeinate -i`, in an agent's gate of the vector-operator change (only gate on the machine, no other agent heavy work): 24 `Timeout` results, 2097 s wall against 569 s for the green rerun of the same tree. 22 of them ran about 1020 s and ended within seconds of each other at ctest positions 1119 to 1140 of 3083 (`semantics_calls_flow_collections_291_300`, `compile_run_smoke_core_paths_wasm_and_debug_58_58`, `compile_run_vm_outputs_ir_and_output_modes_exe_backend_56_66_part2_25_25`, `..._argv_arrays_67_76_part2_35_35`, `_36_36`, `..._argv_arrays_77_86_part2_46_46`, `_47_47`, `compile_run_vm_collections_alias_and_basics_31_40`, `compile_run_native_backend_pointers_pointers_11_12`, `compile_run_text_filters_library_consume_5_6`, `..._library_corpus_5_5`, `_7_7`, `compile_run_native_backend_math_numeric_apple_math_numeric_31_40`, `program_matrix_element_receivers_16_16`, `program_matrix_lifecycle_23_23`, `_24_24`, `program_matrix_optimizer_13_13`, `program_matrix_results_11_11`, `program_matrix_user_shadows_1_1`, `vm_threads_corpus_tasks_10_r1`, `_25_r6`, `_31_r1`); `map_surface_strict_audit_self_test` (111 s) and `benchmark_report_self_test` (184 s) also timed out. All 24 passed in 6 s in a rerun. The agent saw its shell clock barely advance across long waits in that window, which again fits a machine-wide suspend (`caffeinate -i` prevents only idle sleep) rather than the tests. `LastTest.log`, with the watchdog's process and memory lines, was deleted with the build tree, so the cause is not proven; the compile.sh output (agent scratch `m/gate.log`) has no kill lines. Agents now keep `LastTest.log` of a failed gate.
  - note: 2026-11-27: recurrence in the gate of TODO-6319 (release build, `caffeinate -i`, 11 cores, load average 130 to 176 from other agents): 3 `Timeout` results, `PrimeStruct_primestruct_program_matrix_vector_owners_47_47` (434.6 s; its doctest run reported 52 passed), `PrimeStruct_test_registration` (337 s) and `PrimeStruct_test_inventory` (337 s; both are single-process Python scripts that take 8 s alone), no `test_watchdog` kill line (the kill is ctest's own timeout). Alone the three pass in 17 s together. Logs kept: LastTest.log and LastTestsFailed.log of that gate. The two script tests have no watchdog, so no beat or load line says why.
  - done: `scripts/dev/test_watchdog.py` now prints, with every kill, the last eight beats with times, the beat count, the load average, swap use, the free-memory level and every process of the killed group (state, elapsed, CPU time); tests/scripts/test_test_watchdog.py covers it and docs/guides/TestWatchdog.md describes it. A recurrence names the cause in its own log (swap near full and processes in `U`: memory pressure; `S` with no CPU: a stalled child; `R` with CPU near elapsed: a runaway).
  - cause found (2026-11-30, worker-flaky-watchdog): machine sleep, not load and not the tests. (1) `pmset -g log` shows the laptop going to sleep with `Clamshell Sleep` (lid closed, `Using Batt`) every morning and evening, for example 2026-11-26 08:31, 2026-11-26 17:10, 2026-11-27 08:30 to 09:00 and 2026-11-27 16:16 to 17:47, with `Maintenance Sleep` and `DarkWake` cycles in between. `caffeinate -i` (PreventUserIdleSystemSleep) does not stop a clamshell sleep on battery; even on AC only `-s` would. (2) CTest's `TIMEOUT` counts that time: `PrimeStruct_test_inventory` has `TIMEOUT 60` and "ran" 337 s next to `PrimeStruct_test_registration` (`TIMEOUT 300`, 337 s), and 22 entries with `TIMEOUT 300` all ended together at about 1020 s, as a timer that fires for every running entry at wake would. (3) The watchdog's clock is Python's `time.monotonic`, which on macOS is `mach_absolute_time` and does not advance while the machine sleeps (`time.get_clock_info`), so the watchdog never reaches its cap across a sleep, CTest ends the entry first and there is no `test_watchdog` kill line, exactly as in the 2026-11-27 recurrence. (4) The 2026-11-21 recurrence is the other kind: `test_watchdog` itself killed at 295 s at load 99 to 111 with swap use near full. A CPU-bound process at load 33 on 11 cores measures 23 percent of a core, `nice -n 10` and `nice 0` alike (macOS gives `nice` no visible share here), so load 130 to 176 gives about 6 percent: a test that takes 8 s alone takes 130 s or more, and swap makes it worse. (5) TODO-6326 added 212 slow matrix entries on 2026-11-28, after every recurrence above; they spawn the host C++ compiler and add load and process churn, so they raise the starvation risk but explain none of the recorded events.
  - done (watchdog, 2026-11-30): `scripts/dev/test_watchdog.py` compares the wall clock with its monotonic clock at every poll. It writes `the machine slept for about N s` at once, ends every kill message with `clocks since start` (wall, awake, asleep, longest stretch the watchdog was not scheduled), writes the same clocks when CTest ends it with SIGTERM, and the snapshot gains the group's CPU share of one core. `tests/scripts/test_test_watchdog.py` covers each; docs/guides/TestWatchdog.md, "Machine sleep and stalls", describes how to check a `Timeout` against `pmset -g log`.
  - not fixed, needs the owner: nothing in the repository can stop CTest counting sleep: `scripts/compile.sh` is frozen, CTest has no awake-time `TIMEOUT`, and a wrapped entry's `TIMEOUT` is also its hard cap. The only repository-side fix is a CTest `TIMEOUT` for wrapped entries well above the wrapper's cap (the wrapper's own cap and silence limit, measured awake, would stay the authority). That raises a timeout, which the owner bans, so it is left as a decision. The operational fix is not to run a gate with the lid closed on battery: keep the lid open, or be on AC and use `caffeinate -is`. A gate that crosses a sleep is void, not red.
  - note: 2026-12-01: recurrences in the gates of TODO-6274 and TODO-6305 (release build, `caffeinate -i`, 11 cores, load average 180 to 540 from other agents, so a quiet gate was not possible for most of the day). Gate 1 had 6 `Timeout` results at about 302 s (`collection_parity_soa_part_1_of_2` and `_2_of_2`, `embed_exports_11_20` and `_21_29`, `vm_serve_workers`, `u8_scalar_string_owned_21_25`) plus the three native UI editor entries; a gate at load 500 had 87 `Timeout` results, all program-matrix and compile-run shards, and was stopped. The last gate (load 100 to 240, 2006 s) had one hard-cap kill: `PrimeStruct_primestruct_program_matrix_closures_routers_slow_7_9` ("test_watchdog: killed at the hard cap of 295 s; last beat: "primec: semantics" at 288.9 s after start", "clocks since start: 295.4 s wall, 295.4 s awake (monotonic); asleep 0 s", load average 177.7 117.3 135.4, "group CPU time 1.1 s over 296.0 s elapsed: 0% of one core", the group held `./primec --emit=exe` as a child after 288 s of `clang++ is running` beats); it passes alone in 79 s. So this one is awake time and load: an `exe` compile of the host C++ compiler starved by other agents' builds.
  - note: 2026-12-02: recurrence in the gate of TODO-6343 (release build, `caffeinate -i`, 11 cores, load average 308 at the kill, other agents' gates running): 1 `Timeout`, `PrimeStruct_vm_serve_workers` (297.19 s); `test_watchdog: killed at the hard cap of 295 s; last beat: "primec: semantics" at 291.8 s after start`, 40 beats, group CPU 20.0 s over 297 s (7% of one core), swap 5609 of 7168 MB used. Alone it passed in 32.6 s. The other 3349 entries, the new `PrimeStruct_tls_vm` and `PrimeStruct_tls_optexe` among them, passed in the same gate.
  - note: 2026-12-02: recurrence in the gate of TODO-6345 (release build, `caffeinate -i`, other agents' gates running): 1 `Timeout`, `PrimeStruct_new_collection_zero_cpp_gate_self_test` (85.12 s; a plain Python script with no watchdog wrapper, so there is no `test_watchdog` line to quote; it passes alone in 0.55 s), the only failure of that gate; the rerun of the single test passed.
  - note: 2026-12-04: recurrence in the gate of TODO-6436 (release build, `caffeinate -i`, load average about 100 to 110 from other sessions, no sleep in `pmset -g log`): 78 `Timeout` results out of 3408, all `program_matrix` shards (vector_owners 27, tasks 7, others); a rerun of the 78 passed. The kill messages were not kept.
  - acceptance:
    - the next gate that hits a hard cap or a silence kill records the new message in `docs/failing_tests.md`, and the cause it names is fixed here (a shared cost paid once, or the test made cheaper); no timeout is raised and no test is retried
    - or twenty consecutive release gates pass with no kill, then this leaf is closed as not reproducible
  - stop_rule: the tests and shared costs the message names; no timeout is raised and no test is retried.
  - repro: run `./scripts/compile.sh --release` while a second one runs in another worktree, then read `build-release/Testing/Temporary/LastTestsFailed.log` and the kill message in `LastTest.log`.

- [ ] TODO-6067: x86_64 native emits FMA3 `vfmadd231sd` and `vfmadd231ss`
  - owner: ai
  - status: deferred
  - deferred_reason: needs an x86_64 machine to run the encoding.
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10
  - parallel_track: stdlib-math-fma
  - depends_on: none
  - scope: Replace the multiply-and-add expansion (`expandFusedMultiplyAdd`, primec/ir/IrFmaExpansion.h) with the fused FMA3 encodings (VEX), guarded by a CPUID check or a documented baseline. Not landed without a run on an x86_64 machine.
  - acceptance:
    - `fma` matrix case passes on `native-O0` and `native-O2` on x86_64 Linux
    - full release gate green on Linux
  - stop_rule: x86_64 emitter only.

- [ ] TODO-5545: Record the macOS AppKit manual smoke checklist
  - owner: human
  - status: deferred
  - deferred_reason: needs a person at a Mac keyboard; keystrokes, menu shortcuts and modal panels cannot be driven by the automated smoke test.
  - created_at: 2026-10-08
  - phase: Native UI (docs/architecture/NativeUiPlan.md)
  - parallel_track: native-ui-macos-manual
  - scope: Run `scripts/packaging/bundle_macos_app.sh examples/native_ui/hello_window.prime Hello`, open `build-release/apps/Hello.app` and check by hand: typing marks the window edited, Cmd+S and the Edit menu items work (undo, copy, paste, select all, find), the open and save panels and the alert answer correctly, Cmd+Q and the close button reach the program as events. Record the result in docs/architecture/NativeUiPlan.md section 12.
  - acceptance:
    - each item is recorded as passed or filed as a follow-up TODO
  - stop_rule: recording the manual run only.

- [ ] TODO-5932: Libraries carry back-end code
  - owner: ai
  - status: deferred
  - created_at: 2026-11-11
  - phase: Modules and libraries (docs/architecture/ModulesAndLibrariesPlan.md, section 13)
  - parallel_track: lib-backend
  - depends_on: TODO-5925
  - scope: IR-level libraries save the front end only; `--emit=optexe` and `--emit=native` still generate code for the whole merged module at every link. Separate back-end compilation needs libraries that carry per-library C++ translation units or machine code that a linker joins, which would also give C callers an `.a` file. The native backend writes executables directly and has no object writer. Needs scoping against both back ends before it starts; split it then.
  - acceptance:
    - TODO-6275 is done (2026-11-26) and its decision says B does not pay yet; so TODO-6276 (`optexe`) and TODO-6277 (native) stay deferred until a library larger than `/std/http` exists, then TODO-6276 is done, and TODO-6277 after it
    - a library built once is not regenerated when only its consumer changes, and the link of the final executable is a real link
  - stop_rule: tracker; the work is in TODO-6275, TODO-6276 and TODO-6277.
  - notes: split 2026-11-26 into a measurement, an `optexe` leaf and a native leaf, as the owner's 2026-11-22 decision orders (A done as TODO-6174; B only if a real library measures more than 1 s of back-end compile; C not before B).
  - measured: 2026-11-21 (release build, macOS arm64; numbers in docs/roadmap/todo_log.md under TODO-5932). `--emit=optexe` of an empty `main` takes 0.91 s, of which the front end is 0.02 s (69M instructions) and `clang++` parsing the runtime preamble's standard headers alone is 0.64 s (`-fsyntax-only`); a program of 24k generated lines (examples/apps/http_hello) takes 4.18 s, 1.29 s of it the front end (14.6G instructions) and about 2.9 s the C++ compile and link. So the back end is 98 percent of a small program (a fixed cost every translation unit pays) and about 70 percent of an http-sized one. The emitter writes one translation unit with the runtime in an unnamed namespace, passing the runtime as `Rt &rt` (compiler/backends/opt_cpp/src/IrToOptCppRuntime.h), so a library unit could share it; a string table, host import declarations and struct layouts are per unit, and the optimizer's inlining across the library boundary is lost. The native back end writes executables directly (compiler/backends/native/src/NativeEmitterMachO.cpp, NativeEmitterElf.cpp) and has no object writer.
  - options_to_decide: (A) cut the fixed cost first, without libraries: a precompiled header of the runtime preamble (measured: an empty `main` 0.70 s to 0.39 s), which every optexe and `exe` compile gains and which needs no library ABI. (B) optexe only: a library carries a C++ unit emitted from its own IR (roots with external linkage, names from their paths), the consumer unit declares them, a cache of the object files keyed by archive hash, compiler build id and flags; costs at least one translation unit of compile per library (0.4 s with the header above) and the loss of cross-library inlining, so it pays only for a library whose body is large. (C) native: an object writer for Mach-O and ELF plus a system linker step, also giving C callers an `.a`; large, and only after B proves out.
  - decision: 2026-11-22 (owner): option A first: TODO-6174 (precompiled header or trimmed includes), which every optexe and `exe` compile gains. B (a C++ unit per library) only if a real library measures more than 1 s of back-end compile of a typical program; C not before B. This block stays deferred until that measurement exists.
  - decision: 2026-11-26 (TODO-6275, numbers in docs/roadmap/todo_log.md under TODO-5932): B does not pay yet. Of the 1.63 s CPU C++ compile of examples/apps/http_hello (27k generated lines, with the precompiled header) the 41 `/std/http*` functions are 0.55 to 0.6 s (35 percent; their own unit with a copy of the runtime is 1.0 to 1.08 s, and the two units together 2.3 to 2.8 s against 1.63 s as one), under the owner's 1 s trigger. Deferred, not dropped: it is reopened when a library measures above 1 s of its own functions.

- [ ] TODO-6276: `optexe` libraries carry a C++ unit
  - owner: ai
  - status: deferred
  - created_at: 2026-11-26
  - phase: Modules and libraries (split from TODO-5932)
  - parallel_track: lib-backend
  - depends_on: TODO-5925
  - scope: Option B of TODO-5932, for `--emit=optexe` only: a library archive also carries a C++ translation unit emitted from its own IR (its roots with external linkage, names derived from their paths; the runtime shared through the precompiled header and `Rt &rt`, compiler/backends/opt_cpp/src/IrToOptCppRuntime.h), and the consumer's unit declares them. The object files of libraries are cached by archive hash, compiler build id and flags, so a library built once is not recompiled when only its consumer changes. A string table, host import declarations and struct layouts are per unit (the 2026-11-21 measurement in TODO-5932); cross-library inlining is lost, which is why it pays only for a large library.
  - acceptance:
    - a program linked against a library builds to the same output as the whole-module `--emit=optexe`; the second build after a change in the consumer alone does not run the C++ compiler for the library unit (a test counts the compiler runs)
    - a change in the library, in the compiler or in the flags recompiles it
    - full release gate green
  - stop_rule: `optexe` only; native is TODO-6277.
  - notes: split again into the emitter, the cache and the link step when it starts, each with `scope`, `acceptance` and `stop_rule`, if it is larger than one gate-sized commit.
  - deferred: 2026-11-26, TODO-6275 measured the library part of the largest stdlib module at 0.55 to 0.6 s, under the owner's 1 s trigger (decision on TODO-5932). Set `ready` when a library measures above 1 s of its own functions.

- [ ] TODO-6277: Native libraries are object files joined by a linker
  - owner: ai
  - status: deferred
  - created_at: 2026-11-26
  - phase: Modules and libraries (split from TODO-5932)
  - parallel_track: lib-backend
  - scope: Option C of TODO-5932: the native back end writes executables directly (compiler/backends/native/src/NativeEmitterMachO.cpp, NativeEmitterElf.cpp) and has no object writer. A library would carry machine code in an object file (Mach-O and ELF writers, relocations, symbols) and the executable come from a system linker step; this also gives C callers an `.a` file. Large, and only after TODO-6276 has proved the cache and the link step on `optexe`. Needs its own scoping (object writer first, then the linker step) before code.
  - acceptance:
    - to be written when TODO-6276 is done: split into an object writer leaf per format and the linker-step leaf
  - stop_rule: do not start before it is split into leaves.

- [ ] TODO-6356: A restart of an operator program appends the helper closure instead of redoing the round
  - owner: ai
  - status: deferred
  - deferred_reason: needs the owner's choice between the two options below; both change how text positions map back to source units.
  - created_at: 2026-12-01
  - phase: Compiler performance (split from TODO-6305)
  - parallel_track: semantic-memory
  - scope: a typed operator program is imported, text-filtered and parsed twice: the restart of `runCompilePipelineRound` takes the helpers the scan named and redoes the whole round. Measured (docs/roadmap/todo_log.md, TODO-6305): one round is about 8 ms of CPU for a Vec2 program of 8 lines (import 7 of it, mostly reading the manifests and checking the extracted symbols) and about 15 ms for 40 operator-heavy functions (import 8, text filter 4.5, parse 2), that is 15 percent and 11 percent of the compile in instructions retired. Reading the manifests and verifying the symbols a second time costs only 2 percent of the instructions (a cache of both was tried and dropped), so the cost is the whole round, not one file. Option A: keep the first round's parse, run the closure scan again with `previouslyExtracted` (already supported) for the missing helpers, text-filter and parse only those segments, and append their definitions and source units; this needs the parser to take a line offset (or the segments to join the filtered text at the end) so diagnostics in a helper still map, and a test that the filters are segment-local (the lazy and whole-file runs must agree). Option B is TODO-6305.
  - acceptance:
    - a typed operator program has `pipelineRestarts` 0 and `pipelineRounds` 1 in the lazy-import tests, the lazy and whole-file VM runs agree, and the instructions retired of the operator-heavy program of docs/roadmap/todo_log.md fall by the measured round cost
    - a diagnostic inside a helper still names its stdlib unit and line
    - full release gate green
  - stop_rule: how a restart takes the helpers; no change to the operators.
  - repro: `/usr/bin/time -l primec --dump-stage=ast-semantic --entry /main` of the 40-function program described in docs/roadmap/todo_log.md (TODO-6305), instructions retired.

- [ ] TODO-6305: An operator program imports and parses twice, and a site the prediction cannot type validates twice
  - owner: ai
  - status: deferred
  - deferred_reason: the full fix (the validator takes a helper midway) is not sound as one step, see implementation_notes; the part that paid (TODO-6355) landed and the restart has its own leaf (TODO-6356).
  - created_at: 2026-11-26
  - phase: Compiler performance (left open by the one-validation fix for operator programs)
  - parallel_track: semantic-memory
  - scope: under lazy import, compiler/driver/src/OperatorHelperPrediction.cpp predicts the `Vec`/`Mat`/`Quat` operator helpers from parameters, typed bindings, brace constructors, nested operators, the `return<T>` of the program's definitions, methods of math types and the math fields of its structs (TODO-6355), and `runCompilePipelineRound` restarts import and parse (not validation) to take them. A site it still cannot type (the result of a generic call, of a lambda or of a `pick`) falls back to the validator's `Program::operatorRewriteDemand` and a second validated round, and a typed operator program still imports and parses twice (TODO-6356). Two mechanisms name the same helpers. The full fix lets validation splice a demanded helper mid-run (after template monomorphization has run over the existing definitions), so one pass covers every site and the prediction can go.
  - implementation_notes: why the full fix is more than one commit and not sound as a splice. The site is validated without its helper (`recordOperatorSite` in compiler/sema/src/expr/SemanticsValidatorExprNumeric.cpp only records the path); the helper is needed by the lowerer. A helper spliced after the passes of `semanticValidationPassManifest()` that run before `ValidatorPasses` (type aliases, lambda closures, the soa rewrites, template monomorphization, function values, convert constructors) would skip them, and each of those passes takes the whole program, so none can run on the new definitions alone; the validator builds its definition tables before it validates, and the semantic product (node ids, indexes, facts) is built from the whole program after it. The stdlib text comes from the pipeline (import, manifests, text filters), which the semantics library does not link. The safe shapes are a provider callback that returns parsed definitions before the passes run (which is a restart again, only cheaper) or the append of TODO-6356.
  - acceptance:
    - every operator program, typed or not, runs import, parse and validation once (`pipelineRounds` 1 and `pipelineRestarts` 0 in the lazy-import tests), the prediction component is deleted, and the Vec2 `length()` program stays at most 6 definitions
    - full release gate green
  - stop_rule: how operator helpers reach the program; no change to the operators.
  - repro: the lazy-import test with a generic-call site (2 rounds) in tests/unit/compile_run/test_compile_run_lazy_stdlib_imports.cpp.

- [ ] TODO-6306: Ending and reusing a native string arena costs two system calls
  - owner: ai
  - status: deferred
  - created_at: 2026-11-26
  - phase: Native PrimeScroll (found with the stale arena text leaf)
  - parallel_track: native-arena-stale-text
  - blocked_on: a program whose arena churn shows in a profile (the cost is about 1.9 microseconds per arena that reuses a region)
  - scope: the native arena protects the regions of an ended arena (`mprotect` no access) and gives them their access back when the next arena takes one, so each arena that reuses a region makes two system calls: 3,000,000 arenas of one small text took 0.19 to 0.25 s before (about 0.07 microseconds each) and 5.9 to 6.1 s after (about 2.0), measured in a quiet moment on macOS arm64 (docs/roadmap/todo_log.md). A protect of one page costs the same as one of the whole 256 KiB region, so the cost is the call, not the pages.
  - implementation_notes: options for the owner: (a) accept it (an arena per frame costs microseconds); (b) keep the most recently ended region unprotected until the next arena end, which spends no call on a loop of one arena at a time and leaves the last stale text readable; (c) protect lazily, when more than N regions sit on the free list. Each option weakens the fault for the newest stale text.
  - acceptance:
    - the owner picks an option, or closes the leaf as (a)
  - stop_rule: the cost of the protect and unprotect calls of arenas; no change to which stale uses fault under option (a).
  - repro: native `--emit=native` of a program that opens and ends `StringArena` 3,000,000 times around one `stringFromI32` (see docs/roadmap/todo_log.md, TODO-6306).

- [ ] TODO-6318: x86_64 native and the JIT emit `CallIndirect`
  - owner: ai
  - status: ready
  - created_at: 2026-11-27
  - phase: Modules and libraries (back ends of TODO-6283, split from TODO-6312)
  - parallel_track: lib-shapes-backends
  - scope: the x86_64 native emitters (compiler/backends/native/src, ELF) and the Linux x86_64 JIT (compiler/backends/native/src/NativeJit.cpp) emit the opcodes as the arm64 emitter does after TODO-6312 (a table of function entries, `call` through a register with the argument stack of a `Call`). x86_64 native and the JIT keep the expansion until then, so the expansion list holds them. This needs an x86_64 Linux machine to build and run.
  - acceptance:
    - the closure programs of the program matrix run on x86_64 native and the JIT without the expansion, on a machine that can run them
    - full release gate green
  - stop_rule: x86_64 native and JIT code generation of the opcodes.
  - repro: `--emit=native` on x86_64 of a program with `Function` values: its IR holds a compare chain instead of `CallIndirect`.
  - note: checked 2026-12-09 (lang-b) on an arm64 macOS machine and left unstarted. Every x86_64 test (the ELF programs of the native backend, tests/unit/ir_pipeline/optimizer/test_ir_native_jit.cpp) is built only for Linux/x86_64 (tests/SuiteRegistrations.cmake), and no x86_64 emulator or Linux VM is installed, so the acceptance (closure programs run without the expansion) cannot be met or checked there; bytes written without running them would not show a wrong dispatch routine or a broken register-allocated value stack. Needs a worker on Linux/x86_64; the arm64 design is compiler/backends/native/src/NativeEmitterInternalsArm64Indirect.h.

- [ ] TODO-6315: The expansion of indirect calls is deleted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6318
  - created_at: 2026-11-26
  - phase: Modules and libraries (end of TODO-6283)
  - parallel_track: lib-shapes-backends
  - depends_on: TODO-6312, TODO-6313, TODO-6314, TODO-6318
  - scope: `expandIndirectCalls` (compiler/ir/src/IrIndirectCallExpansion.cpp) and its call in `prepareIrModule` go once every target runs the opcodes. Done 2026-11-27: arm64 native, Wasm and the C++ targets run them, the expansion is run for x86_64 native only, and GLSL refuses a module that has them with a message that names the opcode (test in tests/unit/runtime/test_ir_indirect_calls.cpp). What is left: TODO-6318 (x86_64 native and the JIT) must close first, then delete the pass, its header, its tests and the x86_64 call.
  - acceptance:
    - no source file mentions the expansion
    - full release gate green
  - stop_rule: deleting the compatibility expansion.
  - repro: `grep expandIndirectCalls src` finds the pass today.

- [ ] TODO-7211: The formatter keeps comments and offers the raise lint's fixes with the layout
  - owner: ai
  - status: deferred
  - created_at: 2026-12-09
  - phase: Development mode follow-up (left by TODO-7140)
  - parallel_track: dev-ide-12
  - scope: `primec --format` refuses a file that has a comment (the lexer drops comments, TODO-7140's decision). Once the owner decides how comments are kept (the lexer hands them to the formatter as trivia, or comments stay out of the language in favor of `summary(...)`), keep them in the layout: a comment stays on its line and moves with its statement. Separately, `--format` could apply the raise lint's findings (`--lint=raise`) with the layout in one pass, each already proven to keep the canonical form.
  - decision_needed: comments (docs/architecture/AiWorkflowPlan.md, section 10): refuse, or retain them.
  - acceptance:
    - a file with `//` and `/* */` comments formats with the comments in place, idempotently, and keeps its canonical hash
    - or the decision is to refuse, and this leaf is archived
  - stop_rule: comments and the combined pass; no new layout rules.

- [~] TODO-6859: Switch `IrLowerer` to consume `HirModule` and delete duplicated AST type/method/template re-inference helpers
  - owner: ai
  - status: ready
  - claimed_by: lang-b (worktree-agent-a9f440453b6d70c09), 2026-12-11 (taken over from gemini-audit at the user's request)
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Migrate `compiler/ir/lowerer/` to lower directly from `HirModule` instead of re-inferring types, overloads, method targets, and template strings from raw AST nodes. Delete the duplicated inference and resolution layers (`IrLowererSetupTypeReturnKindHelpers.cpp`, `IrLowererSetupTypeMethodCallResolution.cpp`, `IrLowererBindingTypeHelpers.cpp`, `IrLowererLowerInferenceFallbackSetup.cpp`, `IrLowererUninitializedStructInference.cpp`, `IrLowererUninitializedTypeHelpers.cpp`, etc.) and replace string-based `SemanticProgram` lookups with direct HIR reads.
  - acceptance:
    - `IrLowerer` takes `const HirModule &` with no fallback AST type/overload/template re-inference
    - duplicated inference/resolution `.cpp` files in `compiler/ir/lowerer/` are deleted
    - full release gate green
  - stop_rule: `IrLowerer` HIR migration and deletion of duplicated semantic-resolution helpers only.
  - children: TODO-7351 (done: the module and its index reach `IrLowerer`), TODO-7362 (the lowerer's value-kind policy as a function of the HIR type), TODO-7352..TODO-7356 (one helper family each), TODO-7357 (the signature). This block closes when TODO-7357 does.

  - progress (lang-a, 2026-12-14): dual counter over the full release suite after TODO-7518: the call-target and definition-map chain behind the HIR answer is reached by 169,168 probes, 169,110 of them Names of lowerer-made locals with no node id (`__primec_destroy_slot`, `__primec_move_src`, `__primec_move_dest`, `__temporary_receiver_N`; answered by the lowerer's locals), 16 `dereference` calls with no node id, and 42 hand-built unit-test expressions; no program expression with a node id reaches it. TODO-7642 reduces the chain accordingly.
  - still_open (lang-b, 2026-12-15): children TODO-7515..7518, 7642 and 7643 are finished, but the acceptance is not met: `IrLowererUninitializedBinding.{h,cpp}` (124 lines), `IrLowererUninitializedSetupBuilders.cpp` (462), `IrLowererUninitializedTypeHelpers.{h,cpp}` (858) and `inference/IrLowererUninitializedStructInference.cpp` (123) still exist, and the 169,110 probes of lowerer-made locals with no node id (see the progress line) still reach the call-target chain. Closing this leaf needs a leaf that gives those locals an HIR type (as TODO-7618 did for the binding adapters) and then deletes the files; not filed yet.

- [~] TODO-7886: Read binding and local-auto facts from the HIR in `compiler/ir/lowerer/` (TODO-7357b)
  - owner: ai
  - status: ready
  - claimed_by: lang-b (worktree-agent-ab94d719054c6e4f2), 2026-12-13
  - created_at: 2026-12-16
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7357
  - parallel_track: gemini-audit
  - scope: Replace these lowerer reads of the semantic product with reads of the `HirModule` through the index (`currentHirIndex()`): `findSemanticProductBindingFact`, `findSemanticProductLocalAutoFact` and `findSemanticProductLocalAutoFactBySemanticId` (about 95 reads, in `statements/`, `bindings/`, `inference/`, `structs/`). The HIR answers the type text and the auto-ness of a binding (`HirLocalDecl::typeId`, `hasExplicitType`, and a flag for a local-auto binding). Method: for each fact, add the missing field to `Hir.h`/`HirLowerer.cpp` in the first commit; check the HIR answer against the semantic-product answer over the whole suite with a temporary dual-computation counter (zero mismatches before the product read is deleted); then delete the product read and the plumbing that existed only for it.
  - acceptance:
    - `rg -n '<the names of this leaf>' compiler/ir/lowerer` prints nothing, except in `core/IrLowererSemanticProductCoverage*` (TODO-7891)
    - the dual-computation counter read zero mismatches over the whole release suite before the product read was deleted
    - the six `examples/apps` are byte-identical before and after
    - `./scripts/compile.sh --release` green
  - blocked_on: TODO-7916, TODO-7917, TODO-7918 (the remaining `core/` adapter reads and plumbing are deleted here after they land)
  - stop_rule: the facts named in scope; another fact family's reads stay for their leaf.

- [~] TODO-7916: HIR binding type lookup plus inference/ and bindings/ readers (TODO-7886 split)
  - owner: ai
  - status: ready
  - claimed_by: lang-b (worktree-agent-ab94d719054c6e4f2), 2026-12-13
  - created_at: 2026-12-17
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7886
  - parallel_track: gemini-audit
  - scope: Add one HIR helper that answers a binding's type text for a declaration (`findLocal`) and for a use site (LocalRef expr type), with a documented contract for when it answers; assert `methodReceiverTypeTextId` in the test "hir carries published call targets of placed and folded nodes". Reads in `inference/`, `bindings/`, `flow/` (about 17 reads) of `compiler/ir/lowerer/` of `findSemanticProductBindingFact`, `findSemanticProductLocalAutoFact`, `findSemanticProductLocalAutoFactBySemanticId` and `findInferenceSemanticBindingFactForExpr` move to HIR lookups. Probe (dual computation over the whole release suite, 3659 tests): the HIR answers a binding fact from `findLocal` for a declaration and from the type of the LocalRef `HirExpr` for a use site; the HIR type text is root-canonical (`/std/text/String` for `String`, `/Course` for `Course`, `Reference</Editor>`, `int` for `i32`) so about 1.4M declared/use-site answers differ in spelling from the product text and every consumer that parses type text must be checked per site; 11.5k product facts sit on lowerer-made call-kind nodes (pick/result payload names such as `some`, `ok`, `__fn_*`) that have no HIR local or expr; the HIR `typeId` differs from the product `bindingTypeId` in most cases, so the 12 `bindingTypeId` reads need a text-based or HIR-id-based replacement.
  - acceptance:
    - `rg -n 'findSemanticProduct(BindingFact|LocalAutoFact)' <those directories>` prints nothing
    - six `examples/apps` byte-identical (`30 same`)
    - `./scripts/compile.sh --release` green
  - stop_rule: only the directories named; other directories stay for their sibling leaf.

- [ ] TODO-7917: Binding readers in statements/, inline/, emit/, results/ (TODO-7886 split)
  - owner: ai
  - status: blocked
  - created_at: 2026-12-17
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7886
  - parallel_track: gemini-audit
  - blocked_on: TODO-7916
  - scope:  Reads in `statements/`, `inline/`, `emit/`, `results/` (about 29 reads) of `compiler/ir/lowerer/` of `findSemanticProductBindingFact`, `findSemanticProductLocalAutoFact`, `findSemanticProductLocalAutoFactBySemanticId` and `findInferenceSemanticBindingFactForExpr` move to HIR lookups. Probe (dual computation over the whole release suite, 3659 tests): the HIR answers a binding fact from `findLocal` for a declaration and from the type of the LocalRef `HirExpr` for a use site; the HIR type text is root-canonical (`/std/text/String` for `String`, `/Course` for `Course`, `Reference</Editor>`, `int` for `i32`) so about 1.4M declared/use-site answers differ in spelling from the product text and every consumer that parses type text must be checked per site; 11.5k product facts sit on lowerer-made call-kind nodes (pick/result payload names such as `some`, `ok`, `__fn_*`) that have no HIR local or expr; the HIR `typeId` differs from the product `bindingTypeId` in most cases, so the 12 `bindingTypeId` reads need a text-based or HIR-id-based replacement.
  - acceptance:
    - `rg -n 'findSemanticProduct(BindingFact|LocalAutoFact)' <those directories>` prints nothing
    - six `examples/apps` byte-identical (`30 same`)
    - `./scripts/compile.sh --release` green
  - stop_rule: only the directories named; other directories stay for their sibling leaf.

- [ ] TODO-7918: Binding readers in access/, operators/, structs/ (TODO-7886 split)
  - owner: ai
  - status: blocked
  - created_at: 2026-12-17
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7886
  - parallel_track: gemini-audit
  - blocked_on: TODO-7916
  - scope:  Reads in `access/`, `operators/`, `structs/` (about 31 reads) of `compiler/ir/lowerer/` of `findSemanticProductBindingFact`, `findSemanticProductLocalAutoFact`, `findSemanticProductLocalAutoFactBySemanticId` and `findInferenceSemanticBindingFactForExpr` move to HIR lookups. Probe (dual computation over the whole release suite, 3659 tests): the HIR answers a binding fact from `findLocal` for a declaration and from the type of the LocalRef `HirExpr` for a use site; the HIR type text is root-canonical (`/std/text/String` for `String`, `/Course` for `Course`, `Reference</Editor>`, `int` for `i32`) so about 1.4M declared/use-site answers differ in spelling from the product text and every consumer that parses type text must be checked per site; 11.5k product facts sit on lowerer-made call-kind nodes (pick/result payload names such as `some`, `ok`, `__fn_*`) that have no HIR local or expr; the HIR `typeId` differs from the product `bindingTypeId` in most cases, so the 12 `bindingTypeId` reads need a text-based or HIR-id-based replacement.
  - acceptance:
    - `rg -n 'findSemanticProduct(BindingFact|LocalAutoFact)' <those directories>` prints nothing
    - six `examples/apps` byte-identical (`30 same`)
    - `./scripts/compile.sh --release` green
  - stop_rule: only the directories named; other directories stay for their sibling leaf.

- [ ] TODO-7887: Read query, try and on-error facts from the HIR in `compiler/ir/lowerer/` (TODO-7357c)
  - owner: ai
  - status: ready
  - created_at: 2026-12-16
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7357
  - parallel_track: gemini-audit
  - scope: Replace these lowerer reads of the semantic product with reads of the `HirModule` through the index (`currentHirIndex()`): `findSemanticProductQueryFact*`, `findSemanticProductTryFact*` and `findSemanticProductOnErrorFact*` (about 85 reads, mostly `flow/`, `results/`, `statements/`). The HIR answers the query, try and on-error facts of an expression (`HirOnErrorInfo` exists on `HirFunction`; the expression-level facts need fields on `HirExpr`). Method: for each fact, add the missing field to `Hir.h`/`HirLowerer.cpp` in the first commit; check the HIR answer against the semantic-product answer over the whole suite with a temporary dual-computation counter (zero mismatches before the product read is deleted); then delete the product read and the plumbing that existed only for it.
  - acceptance:
    - `rg -n '<the names of this leaf>' compiler/ir/lowerer` prints nothing, except in `core/IrLowererSemanticProductCoverage*` (TODO-7891)
    - the dual-computation counter read zero mismatches over the whole release suite before the product read was deleted
    - the six `examples/apps` are byte-identical before and after
    - `./scripts/compile.sh --release` green
  - stop_rule: the facts named in scope; another fact family's reads stay for their leaf.

- [ ] TODO-7888: Read collection specialization and array extent from the HIR in `compiler/ir/lowerer/` (TODO-7357d)
  - owner: ai
  - status: ready
  - created_at: 2026-12-16
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7357
  - parallel_track: gemini-audit
  - scope: Replace these lowerer reads of the semantic product with reads of the `HirModule` through the index (`currentHirIndex()`): `findSemanticProductCollectionSpecialization` and `findSemanticProductArrayExtentFact` (about 32 reads, in `collections/`, `access/`, `inference/`). The HIR answers the collection specialization and the array extent of a binding or expression. Method: for each fact, add the missing field to `Hir.h`/`HirLowerer.cpp` in the first commit; check the HIR answer against the semantic-product answer over the whole suite with a temporary dual-computation counter (zero mismatches before the product read is deleted); then delete the product read and the plumbing that existed only for it.
  - acceptance:
    - `rg -n '<the names of this leaf>' compiler/ir/lowerer` prints nothing, except in `core/IrLowererSemanticProductCoverage*` (TODO-7891)
    - the dual-computation counter read zero mismatches over the whole release suite before the product read was deleted
    - the six `examples/apps` are byte-identical before and after
    - `./scripts/compile.sh --release` green
  - stop_rule: the facts named in scope; another fact family's reads stay for their leaf.

- [ ] TODO-7889: Read return facts and callable summaries from the HIR in `compiler/ir/lowerer/` (TODO-7357e)
  - owner: ai
  - status: ready
  - created_at: 2026-12-16
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7357
  - parallel_track: gemini-audit
  - scope: Replace these lowerer reads of the semantic product with reads of the `HirModule` through the index (`currentHirIndex()`): `findSemanticProductReturnFact*`, `semanticProgramLookupPublishedReturnFactByDefinitionPathId`, `findSemanticProductCallableSummary` and `semanticProgramCallableSummary*` (about 40 reads, mostly `inference/` and `pipeline/`). The HIR answers the return facts and the callable summary of a definition (`HirFunction`: `returnTypeId`, `hasResultType`, `returnsBuiltinMap`, ... and what else the lowerer reads). Method: for each fact, add the missing field to `Hir.h`/`HirLowerer.cpp` in the first commit; check the HIR answer against the semantic-product answer over the whole suite with a temporary dual-computation counter (zero mismatches before the product read is deleted); then delete the product read and the plumbing that existed only for it.
  - acceptance:
    - `rg -n '<the names of this leaf>' compiler/ir/lowerer` prints nothing, except in `core/IrLowererSemanticProductCoverage*` (TODO-7891)
    - the dual-computation counter read zero mismatches over the whole release suite before the product read was deleted
    - the six `examples/apps` are byte-identical before and after
    - `./scripts/compile.sh --release` green
  - stop_rule: the facts named in scope; another fact family's reads stay for their leaf.

- [ ] TODO-7890: Read struct and type metadata from the HIR in `compiler/ir/lowerer/` (TODO-7357f)
  - owner: ai
  - status: ready
  - created_at: 2026-12-16
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7357
  - parallel_track: gemini-audit
  - scope: Replace these lowerer reads of the semantic product with reads of the `HirModule` through the index (`currentHirIndex()`): `semanticProgramLookupTypeMetadata` and `semanticProgramStructTypeMetadataView` (about 10 reads). The HIR answers the struct and type metadata (`HirStruct`). Method: for each fact, add the missing field to `Hir.h`/`HirLowerer.cpp` in the first commit; check the HIR answer against the semantic-product answer over the whole suite with a temporary dual-computation counter (zero mismatches before the product read is deleted); then delete the product read and the plumbing that existed only for it.
  - acceptance:
    - `rg -n '<the names of this leaf>' compiler/ir/lowerer` prints nothing, except in `core/IrLowererSemanticProductCoverage*` (TODO-7891)
    - the dual-computation counter read zero mismatches over the whole release suite before the product read was deleted
    - the six `examples/apps` are byte-identical before and after
    - `./scripts/compile.sh --release` green
  - stop_rule: the facts named in scope; another fact family's reads stay for their leaf.

- [ ] TODO-7891: `IrLowerer::lower` loses `SemanticProgram` and the AST inference inputs; move or delete the semantic-product coverage validators (TODO-7357g)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7886, TODO-7887, TODO-7888, TODO-7889, TODO-7890
  - created_at: 2026-12-16
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7357
  - parallel_track: gemini-audit
  - scope: After the fact leaves, the only readers of the semantic product in `compiler/ir/lowerer/` are the four `validateSemanticProduct*Coverage` validators (`core/IrLowererSemanticProductCoverage.{h,cpp}` and `...Helpers.h`), run by `pipeline/IrLowererLowerEntrySetup.cpp`. Move them to sema (they check the product against the AST, which is a sema contract) or delete them with a test that keeps their diagnostics, drop the `const SemanticProgram *semanticProgram` parameter of `IrLowerer::lower` and the `semanticProgram` plumbing the earlier leaves left, and drop the AST inference inputs of `lower` that nothing reads.
  - acceptance:
    - `rg -l 'findSemanticProduct|semanticProgramResolve|SemanticProductIndex' compiler/ir/lowerer` prints nothing
    - `IrLowerer::lower` takes no `SemanticProgram *` and has no fallback AST type, overload or template re-inference
    - the six `examples/apps` are byte-identical before and after
    - `./scripts/compile.sh --release` green
  - stop_rule: the lowerer's inputs and the coverage validators only.

- [ ] TODO-7357: `IrLowerer::lower` takes only the `HirModule`: drop `Program` and `SemanticProgram` inference inputs
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7886, TODO-7887, TODO-7888, TODO-7889, TODO-7890, TODO-7891 (TODO-7354, TODO-7355 and TODO-7356 are done)
  - children: TODO-7885..TODO-7891 (one leaf per fact family, then the signature)
  - created_at: 2026-12-11
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: Last step of TODO-6859. After the family leaves, the remaining readers of `Program`/`SemanticProgram` facts in `compiler/ir/lowerer/` (`rg -l 'semanticProgram|SemanticProductIndex' compiler/ir/lowerer`, 153 files when this was filed) are moved to HIR reads in the same way, and the `IrLowerer::lower` signature loses the `SemanticProgram *` and the AST inference inputs.
  - acceptance:
    - `IrLowerer::lower` takes `const HirModule &` and has no fallback AST type, overload or template re-inference
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical before and after
    - `rg -l 'findSemanticProduct|semanticProgramResolve' compiler/ir/lowerer` prints nothing
    - `./scripts/compile.sh --release` green
  - stop_rule: the lowerer's inputs only; if the remaining readers are too many for one commit, file one leaf per directory of `compiler/ir/lowerer/` first.

- [~] TODO-6861: Port IR optimizer passes onto typed SSA IR and delete on-demand `IrCfg` stack-depth reconstruction
  - owner: ai
  - status: ready
  - claimed_by: lang-a (worktree-agent-aaefd0777691c4453), 2026-12-11 (taken over from gemini-audit at the user's request)
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Port the IR optimization pipeline (`const-fold`, `cfg-simplify`, `peephole`, `dead-store`, `copy-prop`, `local-sroa`, `loop-rotate`, `if-convert`, and `IrInliner`) to run natively on `SsaModule` instead of reconstructing basic blocks and operand-stack depths on flat PSIR bytecode via `IrCfg`. Retire the stack-bytecode versions of those passes once differential optimization checks pass.
  - acceptance:
    - `scripts/checks/differential_opt_check.py` and all optimizer unit tests pass on `SsaModule` passes
    - on-demand `IrCfg` stack-depth reconstruction is removed from the optimizer pipeline
    - benchmark suite shows equal or better code quality and compile time; full release gate green
  - stop_rule: optimizer pass migration to `SsaModule` only; backend lowering cutover is `TODO-6862`.
  - notes: split 2026-12-12 into TODO-7370 (a VM `FileReadByte` frame slot bug found on the way), TODO-7371 (SSA pass manager, compact emission, `peephole`), TODO-7372 (`const-fold`), TODO-7373 (`cfg-simplify`), TODO-7374 (`dead-store`, `copy-prop`), TODO-7375 (`local-sroa`), TODO-7376 (`loop-rotate`, `if-convert`), TODO-7377 (`IrInliner` assessment), TODO-7378 (seven stack versions deleted) and TODO-7379 (benchmark comparison, in `todo_log.md`); TODO-7380 (`cfg-simplify` has no PSIR version) landed; still open: TODO-7381 (the optimizer starts from lowered SSA, blocked on TODO-6862). This leaf finishes when TODO-7381 does.

- [ ] TODO-7381: The optimizer takes SSA from the lowerer, so no `buildIrCfg` runs in the optimizer pipeline
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6862
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: ssa-optimizer
  - depends_on: TODO-6861
  - scope: Today `convertPsirToSsa` calls `buildIrCfg` once per function and `verifyIrModuleForOptimization` calls it once more per verified pass. When the lowerer emits `SsaModule` (TODO-6862) the optimizer starts from SSA and verifies it with `verifySsaModule`; delete both uses.
  - acceptance:
    - `rg buildIrCfg compiler/ir/src/optimizer compiler/ir/src/IrOptimizer.cpp` prints nothing
  - stop_rule: the optimizer's two uses; the validator's own use is not part of this leaf.

- [~] TODO-6862: Lower typed SSA IR directly to VM, `optcpp`, Wasm, and native regalloc (retiring `IrVirtualRegister` and wrap opcodes)
  - owner: ai
  - status: ready
  - claimed_by: lang-a (worktree-agent-a5a3472c105d90de0), 2026-12-12 (taken over from gemini-audit at the user's request)
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Connect `SsaModule` directly to `IrToOptCppEmitter`, `WasmEmitter`, native ARM64/x86_64 register allocation, and a thin SSA-to-VM-bytecode emitter (keeping the VM's fast stack/register execution format as a backend target rather than the compiler's middle-end IR). Delete the separate `IrVirtualRegister` layer (`compiler/ir/src/IrVirtualRegister*.cpp`) and eliminate explicit `SextI32`/`ZextU8` wrap opcodes in favor of typed SSA operations.
  - acceptance:
    - all backends emit directly from `SsaModule` and pass the full backend parity and program matrix suites
    - `compiler/ir/src/IrVirtualRegister*.cpp` is deleted
    - full release gate green
  - stop_rule: backend cutover to `SsaModule` and deletion of `IrVirtualRegister` only.
  - notes: split 2026-12-12 into TODO-7386 (the unused `IrVirtualRegister` layers are deleted), TODO-7387 (VM), TODO-7388 (Wasm), TODO-7389 (`optcpp`), TODO-7390 (ARM64 regalloc), TODO-7391 (x86_64 regalloc), TODO-7392 (`IrVirtualRegisterLowering` deleted) and TODO-7393 (wrap opcodes). This leaf finishes when they do.

- [~] TODO-7388: Wasm emits from an `SsaModule`
  - owner: ai
  - status: ready
  - claimed_by: lang-a (worktree-agent-a5828e33e2987d117), 2026-12-12
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: ssa-backends
  - depends_on: TODO-7387
  - scope: `WasmEmitter` reads functions as SSA blocks and values (its typed stack becomes typed values) instead of walking the stack bytecode and rebuilding depths.
  - acceptance:
    - the Wasm emitter tests and the Wasm runtime checks pass; the six example apps run identically
    - no `buildIrCfg` in `compiler/backends/wasm`
  - stop_rule: Wasm only.
  - notes: split 2026-12-12 into TODO-7408 (control flow from the SSA CFG), TODO-7409 (scalar, memory and call instructions) and TODO-7410 (helper opcodes, PSIR walk deleted); the emitter is about 15,000 lines of PSIR-opcode translation, so one commit cannot move it. `buildIrCfg` is already absent from `compiler/backends/wasm`. This leaf finishes when they do.

- [ ] TODO-7408: Wasm derives its structured control flow from the `SsaFunction` CFG
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7460
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: ssa-backends
  - depends_on: TODO-7387
  - scope: First part of TODO-7388. Today `WasmEmitterControlFlow.cpp` recognises `block`/`loop`/`if` patterns in the PSIR jump list. Build the structured form (a dominator-tree based stackifier over the `SsaFunction` blocks and their block parameters) as a unit of its own with a test per shape (if, if-else, loops, break/continue, short-circuit joins), and use it as the source of the emitter's `block`/`loop`/`br` nesting.
  - acceptance:
    - the Wasm tests and the six example apps pass with the nesting taken from the SSA CFG; a function the unit cannot structure falls back to the PSIR patterns
    - no `buildIrCfg` in `compiler/backends/wasm`
  - stop_rule: control-flow nesting; the instructions inside the blocks are TODO-7409.
  - notes: split 2026-12-12 into TODO-7440 (the structure unit), TODO-7441 (`SsaToPsir` keeps the operand stack empty between blocks and reports block starts) and TODO-7442 (the emitter takes its nesting from the structure). The emitter works on PSIR instruction ranges with values on the operand stack across jumps, and a wasm `block` hides that stack, so the nesting cannot come from the SSA CFG until the blocks hand values over in locals (TODO-7441). This leaf finishes when they do.
  - notes_2026_12_12: TODO-7442 landed the structured emission as the path for the shapes the patterns refuse and behind PRIMEC_WASM_STRUCTURED; the nesting of every function comes from the structure only after TODO-7460.

- [ ] TODO-7460: Wasm emits every structurable function from the SSA structure, not only the ones the jump patterns refuse
  - owner: ai
  - status: blocked
  - blocked_on: a decision on eight Wasm tests that pin the exact bytes of the pattern emission
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: ssa-backends
  - depends_on: TODO-7442
  - scope: `WasmEmitter::emitModule` structures a function (WasmEmitterStructured.cpp) only after the jump patterns refuse it, or for all functions with `structureAllFunctions` (`PRIMEC_WASM_STRUCTURED`). Make the structure the first choice and keep `WasmEmitterControlFlow.cpp` only for what `structureWasmModule` rejects (an import, a function that takes a local's address, an `End` terminator, an irreducible CFG). Eight tests in `test_ir_pipeline_wasm.cpp` and `test_ir_pipeline_wasm_control_flow.cpp` pin the bytes of the pattern emission and fail then: `lowers canonical backward-branch loops`, `duplicates a float through a scratch local of its own type`, `gives an if that yields a value the type of its arms`, `widens the i32 arm of an if whose other arm is an i64`, `keeps nested value ifs typed`, `rejects an if whose arms yield an integer and a float`, `lowers a loop without a guard that a jump leaves` and `that only a return leaves`. Each is re-stated to check the same behavior on the structured bytes (a typed `if`, a `loop`/`br`, a scratch local of its own type), which needs the user's decision because assertions do not change otherwise. Measure the size of the modules of the corpus first: the structured form stores block parameters to locals and was larger on `json_scan` (810 against 757 bytes at -O2) and `vector_sum`.
  - acceptance:
    - the Wasm tests (re-stated ones named in the commit), the six example apps and `differential_opt_check.py --wasm` pass with every structurable function emitted from the structure; the modules of the benchmark corpus are not larger in sum
  - stop_rule: the choice between structure and patterns; the instruction translation is TODO-7409.
  - repro: `PRIMEC_WASM_STRUCTURED=1 build-release/primec benchmarks/json_scan.prime --emit=wasm -O2 --entry /main -o x.wasm` against the same without the variable.

- [ ] TODO-7409: Wasm translates the scalar, memory and call instructions of an `SsaFunction`
  - owner: ai
  - status: blocked
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: ssa-backends
  - blocked_on: TODO-7408
  - depends_on: TODO-7408
  - scope: Second part of TODO-7388. An SSA value becomes a wasm local (a block parameter is assigned on the edge), so the emitter's operand-depth bookkeeping and its stack type inference for these opcodes are replaced by the values' SSA types. About 450 opcode sites in `compiler/backends/wasm/src/`; split by opcode family (arithmetic and conversions, locals and memory, calls) when starting.
  - acceptance:
    - the Wasm tests and the six example apps pass with these instructions emitted from SSA values
  - stop_rule: the scalar, memory and call opcodes.

- [ ] TODO-7410: Wasm helper opcodes (print, file, heap, text, host) come from SSA and the PSIR walk is deleted
  - owner: ai
  - status: blocked
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: ssa-backends
  - blocked_on: TODO-7409
  - depends_on: TODO-7409
  - scope: Third part of TODO-7388. The opcodes that call the emitter's runtime helpers (`WasmEmitterIo`, `WasmEmitterHeap`, `WasmEmitterTextHeap`, `WasmEmitterByteHeap`, sync, tasks) read their operands from SSA values; `WasmIrBackend` takes the `SsaModule` (`emitsFromSsa`) and `WasmEmitter::emitModule(const IrModule &)` is deleted.
  - acceptance:
    - `rg 'IrFunction' compiler/backends/wasm` prints nothing; the Wasm tests, the runtime checks and the six example apps pass
  - stop_rule: Wasm only.

- [ ] TODO-7391: x86_64 register allocation plans from an `SsaModule`
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7390 and an x86_64 machine to run the result
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: ssa-backends
  - depends_on: TODO-7390
  - scope: The x86_64 counterpart of TODO-7390, sharing its SSA plan builder.
  - acceptance:
    - x86_64 native tests and the six example apps pass on x86_64 (cannot be run on arm64 macOS)
  - stop_rule: x86_64 only.

- [ ] TODO-7392: `IrVirtualRegisterLowering` is deleted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7390, TODO-7391
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: ssa-backends
  - depends_on: TODO-7391
  - scope: Delete `IrVirtualRegisterLowering.{h,cpp}` and its tests once both native emitters plan from SSA.
  - acceptance:
    - `compiler/ir/src/IrVirtualRegister*.cpp` does not exist
    - full release gate green
  - stop_rule: the lowering unit.

- [ ] TODO-7393: The `SextI32` and `ZextU8` wrap opcodes are replaced by typed SSA operations
  - owner: ai
  - status: blocked
  - blocked_on: the lowerer leaves (TODO-7357), which emit these opcodes
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: ssa-backends
  - depends_on: TODO-7357
  - scope: A wrap is a conversion between SSA types (`i64` to `i32`, `i64` to `u8`) that a backend lowers to its own instruction; delete the two opcodes from `IrOpcodeTable` and the emitters once the lowerer no longer writes them.
  - acceptance:
    - `rg 'SextI32|ZextU8' compiler runtime` prints nothing
    - backend parity and program matrix suites pass
  - stop_rule: the two opcodes.

- [ ] TODO-7406: The serialized module and `--dump-stage=ir-optimized` come from the `SsaModule`
  - owner: ai
  - status: ready
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: ssa-backends
  - depends_on: TODO-7387
  - scope: The `ir` emit kind (serialization) and the `ir-optimized` dump print the PSIR the optimizer wrote back, which keeps the lowerer's own code for the functions no pass changed. Making them print `convertSsaToPsir` of the whole `SsaModule` changes the text of those functions (a multi-use value gets a local slot instead of a Dup), and tests pin that text. Decide whether the dump should show the SSA form itself (`formatSsaModule`) or the converted stack form, and move both paths to the one `SsaModule` handed over by `prepareIrModule`; the pinned text moves with the decision (a test change the user has to allow).
  - acceptance:
    - the serialization and `ir-optimized` paths take the `SsaModule` when the optimizer produced one; the tests that pin their text are re-stated or kept by the decision
  - stop_rule: serialization and the `ir-optimized` dump only.

- [ ] TODO-7492: x86_64 native shares one table of pure-opcode encodings and is checked against the numeric matrix
  - owner: ai
  - status: blocked
  - blocked_on: a Linux x86_64 machine (the worker of 2026-12-12 had arm64 macOS only; an untested encoding is not landed, as TODO-6051 and TODO-6059)
  - created_at: 2026-12-12
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7491
  - scope: Part of TODO-6866. The x86_64 templates (`NativeEmitterInternalsX64Arithmetic.h`) and its register-allocated emitter (`NativeEmitterInternalsX64RegAlloc.h`) encode the pure opcodes separately, as arm64 did before TODO-7491. Do the same unit there, and run `program_matrix.arithmetic_edges` on x86_64 (its float to integer saturation is TODO-6059, its division fault TODO-6051).
  - acceptance:
    - both x86_64 paths take the encodings from one unit; the numeric matrix passes on x86_64 native
  - stop_rule: x86_64 pure opcodes only.

- [~] TODO-7495: A shared C-ABI runtime (`libprimestruct_rt`) backs the native heap, text and sync routines
  - owner: ai
  - status: ready
  - claimed_by: lang-a (worktree-agent-a044ae195c6ff6018), 2026-12-13
  - created_at: 2026-12-12
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7493
  - scope: Part of TODO-6867. The pooled allocator, text heap and the lock routines of arm64 native are machine code written by hand (`NativeEmitterInternalsArm64Heap.h`, `ThreadHeap.h`, `Sync.h`). Replacing them with calls into the C++ `VmHeapCore`/`VmHeapArenas` needs a library the executable can call, and `--emit=native` writes a Mach-O/ELF itself with dyld imports of system libraries only; there is no link step. The options are a dylib installed next to the executable (breaks the single-file output), a static archive linked into the emitted file by a new linker step, or the runtime embedded in the executable as precompiled machine code the emitter copies in. Which one is wanted decides the work.
  - acceptance:
    - decided by the user; then arm64 native calls the shared heap for allocation, free, realloc and text, and the hand-assembled allocator is deleted; heap, text and thread benchmarks within budget
  - stop_rule: the shared runtime and the arm64 cutover; x86_64 is a follow-up leaf after this.
  - decision: 2026-12-13, the user chose to embed precompiled runtime code: the emitter puts the shared runtime's compiled machine code into the executable it writes, so `--emit=native` stays one file with no link step and no dylib beside it.
  - notes: split 2026-12-13 into TODO-7540 (sources, generator, checked-in blob; checked in rather than built by CMake so the build needs no arm64 clang and the bytes are reproducible), TODO-7541 (embed and the non-threaded heap), TODO-7542 (threaded heap), TODO-7543 (text), TODO-7544 (sync), TODO-7545 (delete the hand-written runtime) and TODO-7546 (x86_64, blocked). TODO-7494 follows TODO-7544.

- [ ] TODO-7543: The arm64 text routines (block sizes, limit, statistics) run in the runtime blob
  - owner: ai
  - status: blocked
  - blocked_on: a user decision on the test that pins `emitTextAlloc` (`arm64TextAllocWords`)
  - created_at: 2026-12-13
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7542
  - scope: Part of TODO-7495. `emitTextAlloc`, the text copy and argument helpers (the string arenas are TODO-7571) (`NativeEmitterInternalsArm64Core.h` text parts, `NativeEmitterInternalsArm64Host.h`) become calls into the blob, with the VM's block-size classes shared from one table. The test that pins the words of `emitTextAlloc` (`arm64TextAllocWords`) is re-stated only with a user decision: if this leaf needs it, stop and report. Budget: the run time of each `benchmarks/*.prime` program built with `--emit=native` stays within 5% of the value before the commit (or inside the run-to-run noise measured the same way), the binary size grows by at most the embedded blob minus the hand-written code the commit deletes, and the native compile time of the bench programs stays within 3%; the numbers go in the commit message.
  - acceptance:
    - string, arena and text-statistics suites pass; text benchmarks inside the budget
  - stop_rule: text allocation, size classes, limit, statistics and arenas.
  - notes: stopped 2026-12-13 by lang-a, not started: the test `arm64 task trampoline preserves d8-d15 and text alloc guards unsigned wraparound` (tests/unit/ir_pipeline/optimizer/test_ir_native_codegen.cpp) pins the words `emitTextAlloc` emits (`adds x6, x6, x12` followed by `b.hs` of the memory limit check with the statistics on, and `cmn x12, #256` of the size guard). A call into the blob removes those words from `emitTextAlloc`, so the test would have to be re-stated (it would then check the C source or the blob's behavior); that needs a user decision. The arenas, which do not touch the test, are TODO-7571.

- [ ] TODO-7545: The hand-assembled arm64 allocator and its encodings are deleted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7543
  - created_at: 2026-12-13
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7543
  - scope: Part of TODO-7495. What the cutover leaves unused is removed: `NativeEmitterInternalsArm64Heap.h` bodies, `ThreadHeap.h`, the hand-written parts of `Sync.h`, the heap encodings (`arm64_heap`, the Darwin pthread signatures of `NativeEmitterInternalsArm64Encodings.h`) and the emitter members only they used.
  - acceptance:
    - no hand-written allocator, thread-state or lock machine code remains in `compiler/backends/native/src/`; full release gate green
  - stop_rule: deletion of the unused hand-written runtime only.
  - notes: narrowed 2026-12-13: the encodings and emitter members the heap, thread-state and lock cutovers left unused are deleted by TODO-7570. What remains hand-written is the text allocation (TODO-7543); the string arenas run from the blob (TODO-7571 finished, which also deleted the `arm64_arena` and `arm64_heap` encodings); this leaf deletes the encodings the text allocation leaves.

- [ ] TODO-7546: x86_64 native calls an embedded runtime blob for heap, text and sync
  - owner: ai
  - status: blocked
  - blocked_on: a Linux x86_64 machine (an untested encoding is not landed, as TODO-6051 and TODO-6059)
  - created_at: 2026-12-13
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7545
  - scope: Part of TODO-7495. The ELF emitter embeds an x86_64 build of the runtime (the same C sources, a second target in the generator) and calls into it, as arm64 does after TODO-7545.
  - acceptance:
    - the x86_64 heap, text and thread suites pass on an x86_64 machine
  - stop_rule: the x86_64 cutover only.

- [~] TODO-6866: Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths
  - owner: ai
  - status: ready
  - claimed_by: lang-a (worktree-agent-a95a55d7e5ca0f1d1), 2026-12-12
  - created_at: 2026-12-06
  - phase: Gemini independent audit — backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Pure numeric semantics (`IrPureSemantics.h`) are currently re-implemented independently in `VmFastKernel.cpp`, `IrToOptCppEmitter.cpp`, ARM64 stack + regalloc, x86_64 stack + regalloc, and `WasmEmitter.cpp`, causing recurring drift (wrapping arithmetic, `INT64_MIN / -1`, div-by-zero traps, float-to-int saturation/NaN). Route `VmFastKernel` directly through `IrPureSemantics.h` helpers, add a single exhaustive edge-case conformance test matrix covering every backend, and collapse/retire duplicated native stack-template arithmetic/conversion helpers where the regalloc emitter already covers the opcodes (coordinating with `TODO-6051` and `TODO-6059`).
  - acceptance:
    - `VmFastKernel` calls `IrPureSemantics.h` helpers instead of duplicating numeric logic
    - exhaustive numeric edge-case matrix (`INT64_MIN / -1`, `x / 0`, `NaN`/`Inf`/negative/overflow float-to-int, `i32`/`u8` wrap) runs across VM, `optcpp`, Wasm, and native backends
    - duplicated stack-template emission code in `compiler/backends/native/src/` is reduced cleanly; full release gate green
  - stop_rule: numeric semantics unification and native stack-template deduplication only.
  - notes: split 2026-12-12 into TODO-7490 (differential matrix), TODO-7491 (arm64 shared encodings) and TODO-7492 (x86_64, blocked on an x86_64 machine); TODO-7490 and TODO-7491 landed. The first acceptance line already holds: `VmFastKernel`, `VmExecutionKernel` and `VmKernelBoundary` call `evalPureOpcode`, as the folder and the C++ emitters do.

- [~] TODO-6867: Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI
  - owner: ai
  - status: ready
  - claimed_by: lang-a (worktree-agent-a95a55d7e5ca0f1d1), 2026-12-12
  - created_at: 2026-12-06
  - phase: Gemini independent audit — backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - scope: `compiler/backends/native/src/NativeEmitterInternalsArm64*` hand-assembles a separate raw-pointer pooled allocator in machine code with Darwin-hardcoded `pthread_mutex_t`/`pthread_cond_t` signatures (`0x32AAABA7`/`0x3CB0B1BB`, `NativeEmitterInternalsArm64Encodings.h:158-159`) and `MRS TPIDRRO_EL0` TLS, diverging from the shared `VmHeapArenas` / `VmHeapCore` memory model used by VM, JIT, and `optcpp`. Extract a small C-ABI runtime library (`libprimestruct_rt`) exposing allocation/free/realloc/text/sync primitives backed by the shared heap implementation and have native ARM64 (and x86_64) emit calls into it instead of hand-assembling OS-specific allocator/mutex internals.
  - acceptance:
    - ARM64 native executables link against the shared runtime ABI for heap/text/sync operations with no hardcoded Darwin pthread struct signatures in machine code
    - native threading, heap, and benchmark suites pass with no regression beyond budget
    - full release gate green
  - stop_rule: shared C-ABI runtime extraction and ARM64 native cutover only.
  - notes: split 2026-12-12 into TODO-7493 (pthread init calls), TODO-7494 (`pthread_self` lock token, held with TODO-7495) and TODO-7495 (the shared runtime library, blocked on a decision on how the executable reaches it). TODO-7493 landed.

- [ ] TODO-6871: Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/`
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 1 (domain decoupling)
  - parallel_track: repo-architecture
  - scope: `examples/` currently mixes small runnable language samples with full standalone applications (`examples/apps/{text_editor,hsk1_tutor,todo_web,hello_button,http_hello,web_app}`) and 63 negative compiler test cases (`examples/borrow_checker_negative/`). Move `examples/apps/*` to self-contained top-level `apps/*` via `git mv` (coordinating with `TODO-6869` so each app owns its own `docs/`, `scripts/`, and `assets/`), and move `examples/borrow_checker_negative/` under `tests/fixtures/borrow_checker_negative/` (or `tests/negative/`), updating all CMake/test/script/doc path references.
  - acceptance:
    - showcase apps live under top-level `apps/` with no stale `examples/apps/` references in build, tests, or scripts
    - `examples/borrow_checker_negative/` lives under `tests/` and all borrow-checker negative tests still execute and pass
    - `scripts/checks/check_spec_docs.py` and `./scripts/compile.sh --release` pass cleanly
  - stop_rule: directory relocation and path updates only; no app or compiler behavior changes.

- [ ] TODO-7334: Move `docs/failing_tests.md` into `docs/roadmap/` once `scripts/compile.sh` may change its path constant
  - owner: ai
  - status: deferred
  - created_at: 2026-12-11
  - phase: Repo architecture moonshot — Phase 1 (docs organization), follow-up of TODO-6872
  - parallel_track: repo-architecture
  - scope: `TODO-6872` moved every flat `docs/` file into `spec/`, `guides/`, `architecture/` or `roadmap/` except `docs/failing_tests.md`, because `scripts/compile.sh` (line 8, `FAILING_TESTS_DOC="$ROOT_DIR/docs/failing_tests.md"`, and the message at its end) writes that path and the compile.sh stability rule in `AGENTS.md` freezes the script. With the user's consent to touch compile.sh, change that one constant and message, `git mv docs/failing_tests.md docs/roadmap/failing_tests.md`, and update `scripts/checks/check_failing_tests_doc.py`, `tests/scripts/test_check_failing_tests_doc.py`, `cmake/ResetCTestLogs.cmake`, `AGENTS.md` and every doc that names the path.
  - acceptance:
    - top-level `docs/` contains only `PrimeStruct.md` and the four category directories
    - `scripts/compile.sh --release` still rewrites the managed failing-tests block at the new path, and `PrimeStruct_failing_tests_doc` passes
  - stop_rule: path move only; no change to the compile.sh options or to the failing-test bookkeeping format.
  - repro: `ls docs/*.md` lists `docs/failing_tests.md` next to `docs/PrimeStruct.md`.

- [ ] TODO-7758: Make the VM answer `none` for a stale or foreign non-zero address in `checked<T>` (deferred)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7625
  - created_at: 2026-12-15
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`), child of TODO-7718
  - parallel_track: ffi-core
  - depends_on: TODO-7625
  - scope: The VM can test an address with `VmHeapCore::slotAt` or `byteSpan` and answer `none` for a stale or foreign one (a new `IsLiveAddress` operation), but `optexe` and native hold real machine addresses and can only test for non-null, so the same program would give `some` there and `none` on the VM: the answer would depend on the backend. TODO-7718 therefore makes `some` mean non-null everywhere. Revisit this only when TODO-7625 (the C-ABI bridge for `primevm`) decides how a foreign address is held: if foreign addresses become opaque handles, the VM check and an `optexe`/native equivalent (or a documented VM-only difference) can follow.
  - acceptance:
    - a decision recorded in `docs/spec/pointers-and-references.md` after TODO-7625, with a test that gives the same answer on the VM, `optexe` and native, or names the difference
    - `./scripts/compile.sh --release` passes
  - stop_rule: the liveness answer of `checked<T>`; nothing else.

- [~] TODO-7622: Add `IrForeignImport`/`CallForeign`, `IrLinker` merge, and compact direct C lowering on `optcpp`/`optexe`
  - owner: ai
  - status: ready
  - claimed_by: lang-a (worktree-agent-ae649149676cd8950), 2026-12-16
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-core
  - depends_on: TODO-7621
  - scope: Add `IrForeignImport` and `CallForeign` (with `IrOperandTable` classification and PSIR schema bump), lower `[extern(abi="c")]` calls on `optcpp`/`optexe` as direct compact C calls (zero per-call wrapper bloat; `#include` declared headers or emit minimal `extern "C"` prototypes), and extend `IrLinker` to merge `foreign_imports` by `(abi, symbol, signature)` while rejecting conflicting signatures deterministically.
  - implementation_notes: update `compiler/ir/include/primec/ir/IrOperandTable.h` and `compiler/ir/src/IrLinker.cpp` alongside `IrHostImport` handling; keep generated C++ minimal in `compiler/backends/opt_cpp/`.
  - acceptance:
    - `optexe` compile-run tests call C functions (scalars, `RawPointer<T>`, `[struct layout(c)]`) against a linked C test library
    - `IrLinker` unit tests verify identical foreign import deduplication and conflicting-signature rejection; `check_ir_opcode_table.py` passes
    - `./scripts/compile.sh --release` passes
  - stop_rule: IR schema, `IrLinker` merge, and `optcpp`/`optexe` C lowering only; native and VM lowering are separate leaves (`TODO-7632`, `TODO-7625`).
  - children: TODO-7830 (the IR record and opcode, schema bump, every backend names it unsupported), TODO-7831 (`IrLinker` merge of foreign imports), TODO-7832 (lower extern calls to `CallForeign`), TODO-7833 (`optcpp`/`optexe` direct C calls, scalars, linked C library), TODO-7834 (`RawPointer<T>` and `layout(c)` pointers through foreign calls).

- [~] TODO-7876: Store `layout(c)` structs in the C layout on `optexe`, so `RawPointer<S>` means C memory everywhere
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7910, TODO-7911, TODO-7912, TODO-7913
  - children: TODO-7910 (width-aware memory opcodes), TODO-7911 (a `layout(c)` struct lives in C layout on `optcpp`/`optexe`: allocate, construct, read, write), TODO-7912 (nested structs, copies, by-value passing and arrays of them in C layout), TODO-7913 (foreign calls and `read`/`write` use the C bytes; marshalling and `copyFromC`/`copyToC` deleted)
  - created_at: 2026-12-16
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`), left over from TODO-7711
  - parallel_track: ffi-core
  - scope: VM and `optexe` store a struct as one 16-byte slot per field, so a `layout(c)` struct passed to C is copied into C storage around each call (TODO-7834) and C memory is read with `readC`. Make a `layout(c)` struct live in real C layout on `optexe` (fields at their C offsets and widths, loads and stores of the real widths), so `RawPointer<S>` always names C memory, `read<S>`, `write<S>` and foreign parameters need no copy, and `readC`/`writeC` become the same thing as `read`/`write`. Needs width-aware load and store opcodes for `i8`..`u32`, `f32` and `bool` fields, nested C structs and an `rawFrom` of a local that lives in C layout; the VM (no C compiler step) may keep slots with a copy at its boundary.
  - acceptance:
    - a `layout(c)` struct passed to C by pointer needs no marshalling code and the C function sees the same bytes the program wrote
    - `read<S>` of a pointer C returned gives the right fields
    - `./scripts/compile.sh --release` passes
  - stop_rule: the storage of `layout(c)` structs on the C++ emitters; the VM keeps its slots.


- [~] TODO-7911: A `layout(c)` struct lives in C layout on `optcpp` and `optexe`: allocation, construction, field read and write
  - owner: ai
  - status: blocked
  - claimed_by: lang-a (worktree-agent-ae649149676cd8950), 2026-12-15
  - blocked_on: TODO-7914, TODO-7915
  - children: TODO-7914 (an opcode for the machine address of a local's bytes), TODO-7915 (the lowering of flat `layout(c)` structs in C layout behind an option)
  - created_at: 2026-12-17
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`), children of TODO-7876
  - parallel_track: ffi-core
  - scope: Lower a local of a flat `layout(c)` struct (scalar fields only) for `optcpp`/`optexe` as `IrStructLayout::totalSizeBytes` bytes, aligned, with `Type{...}` stores by field `offsetBytes` and width, and `value.field` reads, `assign` and `location` by offset (TODO-7910 opcodes). Needs a lowering option the driver sets for those two emitters (the VM, native and Wasm keep slots, so one module is never lowered both ways), the frame size in bytes, and `rawFrom` of such a local producing the byte address. Field access of a `layout(c)` struct held through a `Reference` or a parameter follows.
  - acceptance:
    - a `layout(c)` struct built, read and written in a program gives the same answers as on the VM, and `sizeof`-equal C code reads its bytes
    - `./scripts/compile.sh --release` passes
  - stop_rule: flat `layout(c)` structs on the two emitters; nested, copies and by-value passing are TODO-7912.


- [~] TODO-7912: Nested `layout(c)` structs, copies, by-value passing and arrays of them in C layout
  - owner: ai
  - status: blocked
  - claimed_by: lang-a (worktree-agent-ae649149676cd8950), 2026-12-15
  - blocked_on: TODO-7919, TODO-7920, TODO-7921, TODO-7922, TODO-7923
  - children: TODO-7919 (every whole-value use of a C-layout local is diagnosed, proved by a test), TODO-7920 (nested `layout(c)` fields inline), TODO-7921 (copy and move of a whole struct), TODO-7922 (passing and returning between functions), TODO-7923 (`array<S>`, `Pointer<S>` and `Reference<S>` of them)
  - created_at: 2026-12-17
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`), children of TODO-7876
  - parallel_track: ffi-core
  - scope: Extend TODO-7911 to a `layout(c)` struct field that is another `layout(c)` struct (inline bytes), to copy and move of a whole struct (a byte copy of `totalSizeBytes`), to passing and returning one between PrimeStruct functions (the address of the bytes, copied by the callee as a slot struct is), and to `array<S>` and `Pointer<S>` of them (element stride `totalSizeBytes`).
  - acceptance:
    - nested, copied, passed and array-held `layout(c)` structs round-trip on `optexe`
    - `./scripts/compile.sh --release` passes
  - stop_rule: the storage forms named in scope.


- [~] TODO-7919: Every whole-value use of a C-layout `layout(c)` local is diagnosed, proved by a test; `--c-layout-structs` gets its own option branch
  - owner: ai
  - status: ready
  - claimed_by: lang-a (worktree-agent-ae649149676cd8950), 2026-12-15
  - created_at: 2026-12-17
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`), children of TODO-7912
  - parallel_track: ffi-core
  - scope: With `--c-layout-structs` (TODO-7915) a flat `layout(c)` local holds a machine address, not a slot address, so any code that reads a struct local's slot directly miscompiles. Audit every path that reads `LocalInfo::index` of a struct local (inline and real call arguments and receivers, `return`, `take`/`move`, struct field initializers, vector and array element stores, `if`/`match` values, lambda captures, `print`, sum payloads, task spawn) and make each name a diagnostic that cites the follow-up leaf, or give the check one chokepoint so none can be missed. Add one test per path (a table-driven doctest over small programs) proving the diagnostic and never a VM-style runtime fault. Also extract the option parsing for `--ir-inline` and `--c-layout-structs` in `OptionsParser.cpp` into a small named component so each flag has its own branch (the merged branch was a size-cap workaround).
  - acceptance:
    - a table of programs, one per whole-value use, each fails to compile with the C-layout diagnostic
    - `--c-layout-structs` has its own branch; `OptionsParser.cpp` is at most 1200 lines
    - `./scripts/compile.sh --release` passes
  - stop_rule: the guard and its tests; no new storage forms here.

- [ ] TODO-7920: A `layout(c)` field that is another `layout(c)` struct is inline bytes in C layout
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7919
  - created_at: 2026-12-17
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`), children of TODO-7912
  - parallel_track: ffi-core
  - scope: Under `--c-layout-structs`, lower a `layout(c)` struct whose fields include other flat `layout(c)` structs (to any depth) as one byte block: `Type{[inner] Inner{...}}` stores the inner fields at their summed offsets, `outer.inner.field` reads and writes by the summed offset and width, `location(outer.inner)` is the inner block's address. Extend `CLayoutStructInfo` with nested field tables.
  - acceptance:
    - a nested `layout(c)` struct built, read and written gives the same answers as on the VM, and C reads its bytes
    - `./scripts/compile.sh --release` passes
  - stop_rule: nested fields; copies and by-value passing are TODO-7921 and TODO-7922.

- [ ] TODO-7921: Copy and move of a whole C-layout `layout(c)` struct is a byte copy
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7919
  - created_at: 2026-12-17
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`), children of TODO-7912
  - parallel_track: ffi-core
  - scope: Under `--c-layout-structs`, `[S] b{a}`, `assign(b, a)`, and `move`/`take` of a C-layout local copy `totalSizeBytes` (a `memcpy`-like loop of `LoadWidth`/`StoreWidth` of u64 cells, or a new copy opcode if cheaper) instead of being diagnosed; the destination is a fresh C-layout local.
  - acceptance:
    - a copied and an assigned struct are independent of the source and equal to it
    - `./scripts/compile.sh --release` passes
  - stop_rule: copy and move between locals; passing is TODO-7922.

- [ ] TODO-7922: A C-layout `layout(c)` struct is passed to and returned from PrimeStruct functions
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7921
  - created_at: 2026-12-17
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`), children of TODO-7912
  - parallel_track: ffi-core
  - scope: Under `--c-layout-structs`, an inline or real call whose parameter is a `layout(c)` struct passes the address of the bytes and the callee copies it into its own C-layout local (as a slot struct is copied today); a function returning one writes it through the caller's result block of `totalSizeBytes`.
  - acceptance:
    - a struct passed to and returned from functions round-trips and the source is unchanged
    - `./scripts/compile.sh --release` passes
  - stop_rule: by-value passing and returning; arrays and references are TODO-7923.

- [ ] TODO-7923: `array<S>`, `Pointer<S>` and `Reference<S>` of a C-layout `layout(c)` struct
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7922
  - created_at: 2026-12-17
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`), children of TODO-7912
  - parallel_track: ffi-core
  - scope: Under `--c-layout-structs`, an `array<S>` of `layout(c)` structs stores elements at stride `totalSizeBytes`, `at(values, i).field` reads and writes by `base + i * stride + offset`, and `Pointer<S>`/`Reference<S>` of a C-layout local hold its machine address so `dereference` and field access use the byte forms.
  - acceptance:
    - array, pointer and reference forms of a `layout(c)` struct read and write the same values as on the VM
    - `./scripts/compile.sh --release` passes
  - stop_rule: the storage forms named in scope.
- [ ] TODO-7913: Foreign calls and `read`/`write` use the C bytes of a `layout(c)` struct; the marshalling code and `copyFromC`/`copyToC` are deleted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7912
  - created_at: 2026-12-17
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`), children of TODO-7876
  - parallel_track: ffi-core
  - scope: A pointer parameter of `layout(c)` struct type passes its address with no copy-in and copy-out, a by-value parameter copies the bytes into the C argument and a by-value result is stored into a `layout(c)` local; `read<S>` and `write<S>` of a `RawPointer<S>` that C returned work, so `RawPointer<S>` names C memory and `readC`/`writeC` become aliases of them (or are deleted, with a migration note). Delete `marshalPointer`'s struct path, `emitCopyThroughC`, the `__ps_` generic extern rule, the `=` and `>` pointee conventions of TODO-7871 and the typed-`RawPointer` construction rule of TODO-7875 where they no longer apply; update `docs/spec/transforms.md` and `stdlib-reference.md`.
  - acceptance:
    - a C function that fills a `layout(c)` struct through a pointer, one that takes and one that returns it by value, and `read<S>` of a pointer C returned all work on `optexe` with no marshalling code in the emitted C++
    - `./scripts/compile.sh --release` passes
  - stop_rule: the deletion of the marshalling path once its cases pass on the C layout.
- [ ] TODO-7632: Lower `CallForeign` (`abi="c"`) on Native (`arm64` C ABI, with explicit `x86_64` diagnostic)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7622
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 1 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-native
  - depends_on: TODO-7622
  - scope: Lower `CallForeign` (`abi="c"`) in the `arm64` native backend using AAPCS64 calling conventions for scalars (`i8`..`u64`, `f32`/`f64`, `bool`), `RawPointer<T>`, and `[struct layout(c)]` values against linked `.dylib`/system libraries. Emit an explicit deterministic diagnostic on `x86_64` native until x86_64 machine verification is available.
  - acceptance:
    - native `arm64` compile-run tests run the same C `[extern]` scalar, pointer, and `[struct layout(c)]` fixtures as `optexe`
    - `./scripts/compile.sh --release` passes
  - stop_rule: `arm64` native `CallForeign` C-ABI lowering and `x86_64` diagnostic only.

- [ ] TODO-7623: Add C string (`c_str*`) and slice (`Slice<T> c_ptr_len`) boundary marshaling contracts
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7622
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 2 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-contracts
  - depends_on: TODO-7622
  - scope: Implement boundary marshaling transforms on `[extern]` parameters/returns: `[c_str]` (NUL-checked borrow, zero-copy when already NUL-terminated), `[c_str_opt]` (`Maybe<StringView>`), `[c_str_owned(free=...)]`, and `[Slice<T> c_ptr_len]` (with optional `order="len_ptr"` and `len_type=...`, enforcing PrimeStruct borrow exclusivity for mutable buffers).
  - acceptance:
    - compile-run tests exercise `c_str` embedded-NUL rejection, `c_str_opt` null/non-null round-trips, `c_str_owned` foreign deleter calls, and `Slice<u8>` pointer+length marshaling
    - `./scripts/compile.sh --release` passes
  - stop_rule: string and slice boundary marshaling contracts only; opaque RAII handles are `TODO-7633`.

- [ ] TODO-7633: Add `[opaque handle destroy(fn)]` non-copyable RAII handle synthesis
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7622
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 2 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-contracts
  - depends_on: TODO-7622
  - scope: Support `[opaque handle destroy(fn)]` definitions that are non-copyable by default, hold a non-null foreign pointer payload, reject implicit copies, and automatically synthesize `Destroy()` invoking `fn` (expanded across scopes, moves, and early returns using existing struct lifecycle rules).
  - acceptance:
    - compile-run tests verify `fn` is called exactly once on scope exit, early return, and after `move(...)` (not called on moved-from handle), and that copying is rejected at compile time
    - `./scripts/compile.sh --release` passes
  - stop_rule: `[opaque handle destroy(fn)]` RAII synthesis and move/copy enforcement only.

- [ ] TODO-7624: Support non-capturing `[c_fn]` C function-pointer callbacks
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7622
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 2 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-contracts
  - depends_on: TODO-7622
  - scope: Support `[c_fn]` C function-pointer types on `[extern]` parameters and passing non-capturing PrimeStruct functions with matching C-ABI signatures (e.g., `qsort`-style comparators), rejecting capturing lambdas with a deterministic diagnostic.
  - acceptance:
    - compile-run tests invoke a C library function taking a `[c_fn]` callback on `optexe` (and `arm64` native once `TODO-7632` lands)
    - negative test verifies capturing lambdas are rejected for `[c_fn]`
    - `./scripts/compile.sh --release` passes
  - stop_rule: non-capturing `[c_fn]` callback types and lowering only.

- [ ] TODO-7625: Emit reachability-pruned C-ABI bridge `.dylib` for `primevm`, foreign threading transforms, and `primec_embed` guard
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7622
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 2 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-vm
  - depends_on: TODO-7622
  - scope: Generate a compact, reachability-pruned C-ABI bridge `.cpp` -> `.dylib` for `primevm` execution of `CallForeign` (no new third-party dependencies such as `libffi`), cached by symbol + header hash. Add `[thread_safe]` and `[main_thread_only]` transforms on `[extern]` declarations (defaulting to `serialized` on `--vm-threads`, matching `HostThreading`). Enforce that `primec_embed` (`ScriptEngine::addLibrary`) rejects foreign-backed `.psa` archives by default unless the embedder explicitly opts in, preserving the zero-`dlopen` sandbox contract.
  - acceptance:
    - VM compile-run tests execute the same C `[extern]` fixtures as `optexe` via the generated bridge `.dylib`
    - threading tests verify `main_thread_only` faults off the main thread and `serialized` vs `thread_safe` dispatch behavior
    - `PrimeStruct_embed_script_engine` verifies foreign `.psa` rejection by default and explicit host opt-in
    - `./scripts/compile.sh --release` passes
  - stop_rule: VM C-ABI bridge execution, foreign threading transforms, and `primec_embed` sandbox guard only.

- [ ] TODO-7626: Add `.psa` `foreign` section, `target=<triple>` check, and transitive native link propagation
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7622
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 3 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-modules
  - depends_on: TODO-7622
  - scope: Extend `.psa` archives (`LibraryArchive`, `LibraryBuild`, `LibraryLink`) with an optional `foreign` section (link libs, headers/std flags, bridge metadata) and `target=<triple>` manifest field (`any` for pure PrimeStruct libraries, target triple for foreign-backed libraries). Allow `[extern(...)]` declarations alongside `[imported(lib)]` in `.psa` `interface` sections, and propagate transitive foreign link requirements automatically through `LibraryLink` and `BuildRunner`.
  - implementation_notes: touch `compiler/driver/src/LibraryArchive.cpp`, `LibraryBuild.cpp`, `LibraryLink.cpp`, and `BuildRunner.cpp`.
  - acceptance:
    - differential test links an executable against a hybrid `.psa` library (`app -> db.psa -> sqlite_raw.psa`) without passing manual `--link-arg` flags on `app`
    - cross-target foreign `.psa` link fails with a deterministic rebuild diagnostic; pure `.psa` archives remain `target=any`
    - `./scripts/compile.sh --release` passes
  - stop_rule: `.psa` foreign metadata, target-triple validation, and transitive link propagation only.

- [ ] TODO-7627: Add `std/build` `[Foreign]` settings and `b.foreignLibrary` (`lib:<name>`) with `.deps` caching and early cutoff
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7626
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 3 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-modules
  - depends_on: TODO-7626
  - scope: Add `[Foreign]` value settings (`b.foreignC(header)`, `b.foreignCpp(header)`, `linkLib`, `includeDir`, `source`, `std`, `prefixStrip`, `handle`, `pure`, `only`, `effects`, `inferEffects`, `verifyEffects`) and `b.foreignLibrary(name, settings)` (`id: "lib:<name>"`, `output: "<name>.psa"`, `kind: "foreign_library"`) to `stdlib/std/build/build.prime`, `BuildGraphJson`, `mergeBuildGraphJson`, and `BuildRunner`. Record transitive `#include` headers in `cacheFile + ".deps"` and reuse `BuildLibraryCutoff` (`--emit-uses`) for symbol-level early cutoff.
  - acceptance:
    - `make.prime` golden export and subproject merge tests cover `foreign_library` nodes and `b.link`/`b.linkLibrary` edges with exact `--dry-run` output under `--profile build`
    - editing an unused C declaration in a watched header rebuilds the foreign `.psa` without recompiling the downstream executable (early cutoff verified)
    - `./scripts/compile.sh --release` passes
  - stop_rule: `std/build` API, JSON export/merge, `.deps` header caching, and runner orchestration only.

- [ ] TODO-7628: Build standalone `libclang`-based `primec-bindgen` (`primec bind`) with `zlib`/`sqlite3` golden tests
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7623, TODO-7633, TODO-7627
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 3 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-bindgen
  - depends_on: TODO-7623, TODO-7633, TODO-7627
  - scope: Implement an optional standalone `primec-bindgen` binary (built when `libclang` is found by CMake, never linked into `primec` or `primec_embed_runtime_lib`) plus `primec bind` CLI forwarding. Extract C structs, enums, constant macros, opaque handles, and function signatures into deterministic canonical PrimeStruct interface text / `.psa` archives honoring `[Foreign]` policies (`prefixStrip`, `handle`, `only`, `pure`). Validate end-to-end against `zlib` (`crc32` + `Slice<u8>`) and `sqlite3` (opaque RAII handles, `c_str`, `layout(c)` structs).
  - acceptance:
    - `primec` and `primec_embed_runtime_lib` have zero `libclang`/LLVM link dependencies
    - deterministic golden tests verify identical output across runs; `zlib` and `sqlite3` end-to-end tests build and pass via `make.prime`
    - `./scripts/compile.sh --release` passes
  - stop_rule: C header extraction via `primec-bindgen` and `zlib`/`sqlite3` golden tests only; C++ interop and LLVM-IR effect inference follow in Phase 4.

- [ ] TODO-7629: Implement `abi="cpp"` core (`layout(cpp_opaque)`, RAII lifecycle, `ps_cpp_try` -> `Result`, `std::` views) on `optcpp`/`optexe`
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7623, TODO-7633
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 4 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-cpp
  - depends_on: TODO-7623, TODO-7633
  - scope: Add `abi="cpp"` support in `primec` and `optcpp`/`optexe`: `[struct layout(cpp_opaque)]` classes with `cpp_type`, `cpp_ctor`/`cpp_dtor`/`cpp_move`/`cpp_copy` mapped to PrimeStruct lifecycle hooks, `const`/non-`const` methods mapped to non-`mut`/`[mut]`, explicit template instantiations, `Result<T, CppError>` exception marshaling via one shared compact `ps_cpp_try` helper (no per-call `try/catch` bloat), and zero-copy `std::string_view`/`std::span`/`std::optional` bridging. Verify against a deterministic in-repo C++20 fixture.
  - acceptance:
    - in-repo C++20 fixture (classes, RAII, `const`/`mut`, overloads, templates, `std::span`/`std::string_view`, throwing and `noexcept` methods) compiles and passes on `optexe`
    - generated C++ output uses direct calls and the single shared `ps_cpp_try` helper with no unused symbol wrappers
    - `./scripts/compile.sh --release` passes
  - stop_rule: `primec` `abi="cpp"` frontend and compact `optcpp`/`optexe` lowering only; VM/Native C++ bridge and `primec-bindgen` C++ extraction are `TODO-7634`.

- [ ] TODO-7634: Add reachability-pruned `abi="cpp"` bridge for VM/Native and C++ header extraction in `primec-bindgen`
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7625, TODO-7628, TODO-7629
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 4 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-cpp
  - depends_on: TODO-7625, TODO-7628, TODO-7629
  - scope: Extend `primec-bindgen` to extract C++ namespaces, classes (`layout(cpp_opaque)`), constructors/destructors/move/copy, `const`/non-`const` methods, overloads, and explicit template instantiations into `.psa` interfaces, and synthesize compact reachability-pruned `extern "C"` C++ bridge `.dylib` thunks (using one shared exception helper) so the in-repo C++20 fixture and header-only C++ libraries run identically on VM and Native.
  - acceptance:
    - the in-repo C++20 fixture passes identically on `optexe`, `arm64` native, and VM via `make.prime` `b.foreignCpp(...)`
    - bridge `.cpp` emits thunks only for reachable symbols (verified by a golden/symbol-count test)
    - `./scripts/compile.sh --release` passes
  - stop_rule: `abi="cpp"` VM/Native bridge generation and `primec-bindgen` C++ extraction only.

- [ ] TODO-7630: Add opt-in LLVM-IR static effect inference and verification in `primec-bindgen` for source-built C/C++ libs
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7634
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 4 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-cpp
  - depends_on: TODO-7634
  - scope: Implement opt-in `inferEffects(true)` and `verifyEffects(true)` in `primec-bindgen` for source-built C/C++ libraries by analyzing Clang-emitted LLVM IR call graphs for leaf effects (`heap_alloc`, `file_read`, `file_write`, `io_out`, `io_err`, `net_io`, `global_write`, `effects(none)`/`[pure]`, with sound `ffi` fallback for unresolved indirect calls, unknown vtables, inline `asm`, and opaque `.dylib` calls).
  - acceptance:
    - source-built C/C++ test fixtures automatically infer `[pure]` for pure math/CRC functions, `effects(heap_alloc)` for allocating functions, and `effects(ffi)` for indirect-call functions
    - `verifyEffects(true)` fails the build when a policy falsely claims `pure` on a function that transitively allocates or mutates a global
    - `./scripts/compile.sh --release` passes
  - stop_rule: LLVM-IR static effect inference and verification in `primec-bindgen` only.

- [ ] TODO-7635: Add inline aligned stack storage (`[struct layout(cpp)]`) for fixed-layout C++ value types on VM and Native
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7634
  - created_at: 2026-12-14
  - phase: C/C++ FFI — Phase 4 (`docs/architecture/FfiPlan.md`)
  - parallel_track: ffi-cpp
  - depends_on: TODO-7634
  - scope: Add `[struct layout(cpp)]` for fixed-layout/trivially-relocatable C++ value types (queried for `sizeof`/`alignof` during binding/bridge generation with compile-time `static_assert` verification) so VM and Native allocate them as inline aligned stack storage instead of heap-boxed opaque handles, while keeping `optcpp`/`optexe` direct stack locals unchanged.
  - acceptance:
    - inline `layout(cpp)` value-type tests pass identically on `optexe`, `arm64` native, and VM with zero bridge heap allocations
    - `static_assert` catches `sizeof`/`alignof` drift at compile time
    - `./scripts/compile.sh --release` passes
  - stop_rule: inline aligned stack storage for `layout(cpp)` value types on VM and Native only.

- [ ] TODO-7719: Add bounded `forall(k in a..b)` and `exists(k in a..b)` executable quantifier expressions
  - owner: ai
  - status: ready
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 1 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-proptest
  - scope: Add surface syntax, canonical AST/semantic representation, and lowering for bounded quantifiers `forall(k in a..b) { pred }` and `exists(k in a..b) { pred }` (plus boolean implication `->` in predicates) usable in ordinary expressions, `require(...)`, and `ensure(...)`. Validate that `a` and `b` are integer expressions, `pred` is `bool` and pure when inside contracts, and lower to deterministic short-circuiting loops across VM, `optcpp`, native, and Wasm while preserving structured quantifier metadata in the semantic product for downstream SMT translation.
  - acceptance:
    - parser, semantics, and negative diagnostic tests cover `forall`/`exists`, empty ranges (`a >= b` yields `true` for `forall` and `false` for `exists`), and non-bool/impure contract bodies
    - compile-run tests verify `forall`/`exists` in bodies, `require(...)`, and `ensure(...)` produce identical results across VM, `optexe`, and native
    - `./scripts/compile.sh --release` passes
  - stop_rule: bounded `forall`/`exists` expressions and contract support only; parameterized `[test]` property execution is `TODO-7720`.

- [ ] TODO-7720: Add parameterized `[test require(...)]` with `check(...)` and a deterministic shrinking VM property runner
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7719
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 1 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-proptest
  - depends_on: TODO-7719
  - scope: Extend `[test]` to accept typed parameters (fixed-width integers, `bool`, enums, structs, `vector<T>`, `array<T>`), optional `require(...)` preconditions, and `check(pred)` assertions. Add a deterministic, seeded property-test generator (biased toward edge cases such as `0`, `-1`, `INT_MIN`, `INT_MAX`, empty/singleton vectors, and guided by simple `require(...)` range constraints) plus automatic counterexample shrinking in `primec --test` on the VM, and emit minimal failing inputs in both human output and `--emit-diagnostics`.
  - acceptance:
    - `primec --test` runs parameterized `[test require(...)]` cases deterministically from a fixed seed (with `--test-seed` override) and shrinks a deliberately buggy function (e.g. `index_of_max` or `binary_search`) to a minimal counterexample
    - existing parameterless `[test]` suites remain unchanged and passing
    - `./scripts/compile.sh --release` passes
  - stop_rule: parameterized `[test]` property generation, shrinking, and VM runner diagnostics only; outline Trust Ladder integration is `TODO-7727`.

- [ ] TODO-7721: Add Tier 1 zero-dependency interval and linear-inequality analysis over `SsaModule`
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6861
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 2 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-ssa
  - depends_on: TODO-6861
  - scope: Implement a fast, zero-dependency C++ abstract-interpretation pass over `SsaModule` tracking integer intervals, non-negativity, non-zero divisors, and simple linear relations (`0 <= i < count(v)`, `count(dst) == count(src)`) derived from `require(...)` assumptions, branch conditions, and loop headers. Publish per-instruction discharge facts so simple `require(...)`, `ensure(...)`, bounds, and divisor obligations are proved statically without spawning an external SMT solver.
  - implementation_notes: place the pass under `compiler/ir/src/ssa/` alongside `SsaDominators` and `SsaVerifier`.
  - acceptance:
    - unit tests on `SsaModule` confirm static discharge of loop-index bounds checks (`0 <= i < count(v)`), `count(dst) == count(src)` copy loops, and non-zero divisor checks
    - negative tests confirm unproved bounds/divisors remain marked unproved
    - `./scripts/compile.sh --release` passes
  - stop_rule: Tier 1 `SsaModule` interval/linear analysis and discharge metadata only; check erasure is `TODO-7722`.

- [ ] TODO-7722: Add proved runtime check erasure (bounds, divisor, contract checks) on `SsaModule`
  - owner: ai
  - status: deferred
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 6 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-ssa
  - depends_on: TODO-7721, TODO-7725
  - deferred_reason: moved to the last phase of `docs/architecture/FormalVerificationPlan.md` (review 2026-12-15): a bug in the analysis would turn a trap into silent memory corruption, so erasure waits until the proof pipeline is trusted.
  - scope: Consume Tier 1 (and later Tier 2) proof discharge facts in an `SsaModule` optimization pass that erases statically proved bounds checks, division-by-zero traps, and redundant `require`/`ensure` runtime checks while preserving exact trapping behavior on all unproved checks. Erasure is opt-in behind an explicit flag and off by default.
  - acceptance:
    - golden SSA IR dump tests verify proved bounds and `require` checks disappear while unproved checks remain intact
    - differential VM vs native/`optexe` compile-run tests confirm identical results and fault behavior across checked and erased paths
    - every existing compile-run case produces identical output and traps with erasure on and off
    - without the flag, emitted code is byte-identical to before
    - `./scripts/compile.sh --release` passes
  - stop_rule: `SsaModule` check erasure pass and differential tests only.

- [ ] TODO-7723: Parse and validate `[prove]`, `[invariant]`, `[decreases]`, `assert`, `[ghost]`, and `assume` transforms
  - owner: ai
  - status: deferred
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 3 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-smt
  - depends_on: TODO-7719
  - deferred_reason: later phase of `docs/architecture/FormalVerificationPlan.md` (review 2026-12-15); taken up only after Phase 1 and its prerequisites, and split into one-commit leaves first.
  - scope: Add parser and semantic validation for `[prove]`, `[prove(bounded(N))]`, `[namespace pure prove]`, loop-header `[invariant(...)]` and `[decreases(...)]` on `for`/`while`, body `assert(pred)`, `[ghost]` locals/parameters, and `assume("reason", pred)` (requiring a non-empty reason string). Enforce `[pure]` on `[prove]` definitions in v1, validate that `ghost` bindings never flow into non-ghost runtime expressions, publish proof annotations in the semantic product, and erase `[ghost]`/`assert`/`invariant`/`decreases` before VM/native/C++/Wasm codegen.
  - acceptance:
    - parser, semantic, and negative diagnostic tests cover all new transforms, ghost-to-runtime leakage rejection, missing `assume` reason string rejection, and non-pure `[prove]` rejection
    - compile-run tests confirm functions carrying `[ghost]`, `[invariant]`, `[decreases]`, and `assert` execute identically with zero runtime overhead when compiled normally
    - `./scripts/compile.sh --release` passes
  - stop_rule: frontend parsing, semantic validation, semantic-product publication, and runtime erasure of proof constructs only; SMT VC generation is `TODO-7724`.

- [ ] TODO-7724: Add Tier 2 SSA-to-SMT-LIB2 VC generation and `primec --prove` driver with deterministic `rlimit`
  - owner: ai
  - status: deferred
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 3 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-smt
  - depends_on: TODO-7721, TODO-7723
  - implementation_notes: before writing VC generation, decide whether VCs are built from the HIR/semantic product (where quantifiers, struct meaning and contracts live) or from `SsaModule`, and record the choice in section 5 of the plan.
  - deferred_reason: later phase of `docs/architecture/FormalVerificationPlan.md` (review 2026-12-15); taken up only after Phase 1 and its prerequisites, and split into one-commit leaves first. Integer overflow is defined wrapping (`docs/spec/type-system.md`), so no overflow VC.
  - scope: Implement Weakest-Precondition / SSA-to-SMT-LIB2 Verification Condition (VC) generation from `SsaModule` for `[pure prove]` and `[prove(bounded(N))]` functions over fixed-width integers, `bool`, enums, structs, sums, and `array`/`vector` (encoding `require`, `ensure`, `invariant`, `decreases`, `assert`, bounded `forall`/`exists`, plus implicit bounds and division-by-zero VCs). Add `primec --prove` driving an optional external Z3/cvc5 solver via SMT-LIB2 with deterministic step budgets (`rlimit`, never wall-clock timeouts) and golden SMT-LIB2 emission tests that run even when no solver binary is installed.
  - acceptance:
    - deterministic SMT-LIB2 golden tests verify exact VC output for `index_of_max` and `binary_search` without requiring an external solver
    - tests that need a solver skip with an explicit message when none is installed
    - when Z3 is available, `primec --prove` discharges `index_of_max` and `binary_search` and rejects broken variants (off-by-one, `(lo + hi) / 2` overflow, missing termination decrease)
    - `./scripts/compile.sh --release` passes
  - stop_rule: Tier 2 SMT-LIB2 VC generation and `primec --prove` solver execution for pure functions only; vacuity/cache is `TODO-7725` and VM counterexample replay is `TODO-7726`.

- [ ] TODO-7725: Add automatic vacuity checks, `--prove-strict`, and content-addressed `.ps/proof-cache/`
  - owner: ai
  - status: deferred
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 3 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-smt
  - depends_on: TODO-7724
  - deferred_reason: later phase of `docs/architecture/FormalVerificationPlan.md` (review 2026-12-15); taken up only after Phase 1 and its prerequisites, and split into one-commit leaves first.
  - scope: Add automatic vacuity checks (`sat(require)` rejecting contradictory preconditions and `sat(require && !ensure)` warning on tautological postconditions) to `primec --prove`, add `--prove-strict` rejecting any `assume(...)` or `bounded(N)` in CI/release mode, and add a content-addressed proof cache in `.ps/proof-cache/` keyed by `(canonical_vc_hash, solver_version, rlimit)` so unchanged definitions and callers of helpers with unchanged `ensure(...)` skip redundant solver runs.
  - acceptance:
    - tests verify `require(false)` fails vacuity check, `ensure(true)` emits a vacuity warning, and `--prove-strict` rejects `assume("...", ...)` and `[prove(bounded(N))]`
    - incremental cache test confirms editing an internal helper body without changing its `ensure(...)` produces a cache hit on callers
    - `./scripts/compile.sh --release` passes
  - stop_rule: vacuity checks, `--prove-strict`, and `.ps/proof-cache/` only.

- [ ] TODO-7726: Add SMT-to-VM counterexample replay and 4-class structured JSON proof diagnostics
  - owner: ai
  - status: deferred
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 4 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-agent-ux
  - depends_on: TODO-7724
  - deferred_reason: later phase of `docs/architecture/FormalVerificationPlan.md` (review 2026-12-15); taken up only after Phase 1 and its prerequisites, and split into one-commit leaves first.
  - scope: Parse SMT counterexample models on failed VCs, execute concrete inputs on the deterministic VM to distinguish real bugs from weak loop invariants, and emit 4 structured JSON diagnostic classes under `primec --prove --emit-diagnostics`: `counterexample_confirmed` (with concrete input + VM execution trace), `invariant_too_weak` (symbolic inductive state + unconstrained locals), `callee_contract_insufficient` (naming the callee needing a stronger `ensure`), and `solver_timeout` (naming the VC and quantifier/nonlinear hotspots).
  - acceptance:
    - tests verify `(lo + hi) / 2` overflow produces `counterexample_confirmed` with `vm_verified: true` and concrete inputs, while a missing `invariant(0 <= best)` in `index_of_max` produces `invariant_too_weak` listing `best`
    - callee-contract test verifies a caller failure caused by an under-specified callee emits `callee_contract_insufficient` naming the callee
    - `./scripts/compile.sh --release` passes
  - stop_rule: SMT model parsing, VM replay, and 4-class JSON proof diagnostics only.

- [ ] TODO-7727: Publish `proof_status`, `vacuity_status`, and transitive `trust_debt` in outline and PrimeScroll Trust Lens
  - owner: ai
  - status: deferred
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 4 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-agent-ux
  - depends_on: TODO-7720, TODO-7725
  - deferred_reason: later phase of `docs/architecture/FormalVerificationPlan.md` (review 2026-12-15); taken up only after Phase 1 and its prerequisites, and split into one-commit leaves first.
  - scope: Extend `primec --emit=outline` to publish `proof_status` (`none`, `property_tested`, `bounded(N)`, `proved`, `failed`), `vacuity_status`, and transitive `trust_debt` (counting `assume`, `bounded`, and unproved callees), aggregate them across `[namespace]` nodes, and update `/std/outline` and PrimeScroll's Box View Trust Lens so boxes only display green `Proved` when transitive `trust_debt` is zero.
  - acceptance:
    - outline JSON snapshot tests verify `proof_status`, `vacuity_status`, and transitive `trust_debt` propagation from leaf to caller and namespace
    - `/std/outline` display-description snapshot tests verify `Property-tested`, `Proved`, and `Trust Debt` badges
    - `./scripts/compile.sh --release` passes
  - stop_rule: outline schema extension and `/std/outline` Trust Lens display updates only.

- [ ] TODO-7728: Extend `[prove]` to framed `Reference<T> mut` (`old`, `modifies`) and `[test prove]` theorem promotion
  - owner: ai
  - status: deferred
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 5 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-advanced
  - depends_on: TODO-7724, TODO-7741
  - deferred_reason: later phase of `docs/architecture/FormalVerificationPlan.md` (review 2026-12-15); taken up only after Phase 1 and its prerequisites, and split into one-commit leaves first. Needs TODO-7741: framing is unsound until `mut` reference exclusivity is enforced.
  - scope: Extend `[prove]` beyond `[pure]` to functions mutating exclusive `Reference<T> mut` parameters by translating exclusive borrows into pure input-to-output state transitions in VC generation, with `old(expr)` entry-state references, `modifies(place)` frame conditions (automatically framing immutable parameters and non-modified ranges as unchanged), and `[test prove]` promotion that verifies parameterized `[test require(...)]` `check(...)` assertions statically.
  - acceptance:
    - SMT-LIB2 golden and solver tests verify `reverse_in_place` and `fill_range` with `old(...)` and `modifies(...)`
    - `[test prove]` verifies `reverse_is_involution` statically from `reverse_in_place`'s `ensure(...)` contract
    - `./scripts/compile.sh --release` passes
  - stop_rule: exclusive-borrow framed mutation (`old`, `modifies`) and `[test prove]` theorem promotion only.

- [ ] TODO-7729: Add `[struct invariant(...)]`, erased refinement aliases (`[type where(...)]`), and `[lemma]` helpers
  - owner: ai
  - status: deferred
  - created_at: 2026-12-15
  - phase: Formal Verification — Phase 5 (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-advanced
  - depends_on: TODO-7728
  - deferred_reason: later phase of `docs/architecture/FormalVerificationPlan.md` (review 2026-12-15); taken up only after Phase 1 and its prerequisites, and split into one-commit leaves first.
  - scope: Add `[struct invariant(...)]` (automatically proved at construction sites and mutating method exits, and assumed on entry whenever a value of the struct is received), erased refinement type aliases (`[type where(pred)] Alias { Base }` desugaring to boundary `require`/`ensure` obligations with zero runtime layout overhead), and `[lemma pure prove]` `void` inductive proof helpers erased before codegen.
  - acceptance:
    - `RingHeader` struct invariant example verifies division-by-zero safety of `% this.capacity` without repeating `require(this.capacity > 0)`
    - `[type where(value > 0)] Positive { i32 }` and `[lemma pure prove]` pass both negative (violation rejected) and positive (verified and erased at runtime) tests
    - `./scripts/compile.sh --release` passes
  - stop_rule: `[struct invariant(...)]`, `[type where(...)]`, and `[lemma pure prove]` only.

- [ ] TODO-7741: Reject a second live borrow of a place that a `mut` reference is borrowing
  - owner: ai
  - status: deferred
  - deferred_reason: needs scoping against the borrow and slice design in `docs/spec/strings-and-views.md` and the alias/exclusivity rules named in `docs/spec/pointers-and-references.md`; prerequisite of TODO-7728 only.
  - created_at: 2026-12-15
  - phase: Formal Verification — prerequisite (`docs/architecture/FormalVerificationPlan.md`)
  - parallel_track: verify-prereq
  - scope: Specify and enforce exclusivity for `Reference<T> mut`: while a `mut` reference to a place is live, the place is not read or borrowed through another name, and two `mut` references to overlapping places are not passed to one call. Reject violations in semantics with a diagnostic naming both borrows.
  - acceptance:
    - the rule is written into `docs/spec/pointers-and-references.md` as normative
    - negative tests cover a second `mut` borrow, a read through the original name while the borrow is live, and two overlapping `mut` arguments to one call; positive tests cover disjoint fields and sequential borrows
    - `./scripts/compile.sh --release` passes
  - stop_rule: exclusivity of `mut` references only; `Pointer<T>` and `unsafe` code stay outside the rule.
