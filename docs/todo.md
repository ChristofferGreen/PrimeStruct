# PrimeStruct TODO Log

## Purpose

This file is the live open-work queue for PrimeStruct.

- Keep only open work here: `[ ]` queued or `[~]` in progress.
- Move completed work to `docs/todo_finished.md` (below its marker), then run
  `python3 scripts/archive_todo_finished.py`: it files the block verbatim under
  `docs/todo_archive/` and regenerates the index (`grep TODO-NNNN
  docs/todo_finished.md` finds the archive file).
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
    oldest reproducible failure first, and keep `docs/todo.md` aligned with the
    active test-fix work.
14. Every release test run must record any failing cases in
    `docs/failing_tests.md` before broader work continues.
15. When completing a task, mark it `[x]`, add `finished_at` plus a short
    evidence note, move the full block below the marker in `docs/todo_finished.md`,
    run `scripts/archive_todo_finished.py` (moves it into
    `docs/todo_archive/<YYYY-MM>.md` and regenerates the index), and remove
    it from this file.
16. This file is read fresh by an LLM agent each session, not browsed by a
    human - optimize for grep-ability over prose. Keep each task block to
    its current state (scope/acceptance/stop_rule), not a narrative history.
    Dated investigation/progress notes go in `docs/todo_log.md` instead,
    under that task's own `## TODO-XXXX` heading - when a task closes, fold
    whatever's still relevant into its `docs/todo_finished.md` resolution
    note and delete its `docs/todo_log.md` section.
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

Dated investigation history for this task goes in `docs/todo_log.md` under
a matching `## TODO-<id>` heading, not inline here.

## Open Tasks

### Queue Summary

Generated from each task block's own `status`/`parallel_track` fields -
re-derive after editing any block rather than hand-editing this table out
of sync with them.

| ID | Title | Status | Track |
| --- | --- | --- | --- |
| TODO-6389 | Each document window draws its own copy of the box view | ready | dev-box-view |
| TODO-6396 | A display click or resize on the AppKit backend names the window of the last display made | ready | dev-box-view |
| TODO-6390 | A snapshot run's picture costs 23 to 35 MB of the process's peak footprint | ready | editor-memory |
| TODO-6377 | The snapshot says which function and instruction allocated each heap block | ready | dev-vm-ownership |
| TODO-6340 | The VM inspector v1 is part of development mode | ready | dev-vm-inspector |
| TODO-6365 | `ps_ui_open_panel` shows a real panel in a snapshot run that gives no answer | ready | ui-panel-snapshot |
| TODO-6359 | The HTTPS benchmark numbers are repeated on an idle machine | ready | https-bench |
| TODO-6367 | One real Let's Encrypt staging certificate is obtained and renewed on a public machine | ready | https-acme |
| TODO-6393 | The first ctest abort of TODO-6380 (49 results, then `Errors while running CTest`) is still unexplained | deferred | test-stability |
| TODO-5752 | x86_64 native and the Linux JIT take the address ABI of real calls | deferred | native-real-calls |
| TODO-6438 | Audio playback and a microphone so listening and speech evidence can leave pending | deferred | hsk1-tutor |
| TODO-6446 | Listening items play Mandarin through the browser's speech synthesis | deferred | hsk1-tutor |
| TODO-6563 | A native speaker reads word groups 1 to 5 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6716 | A native speaker reads word groups 6 to 29 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6888 | A native speaker reads the contrast pairs, usage notes and templates of 2026-12-07 | deferred | hsk1-tutor |
| TODO-7018 | The StepByStep build and route CTest entries add about 700 s to a loaded gate | blocked | hsk1-tutor |
| TODO-6612 | The sentence tags were derived by rules and have not been read by a person | deferred | hsk1-tutor |
| TODO-6427 | A program with a large constant table emits megabytes of C++ and compiles for minutes | ready | emit-size |
| TODO-7151 | The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines | ready | emit-size |
| TODO-7160 | `readTextInto`, `writeText` and `makeDirectories` do not run in a program compiled with the native backend or optexe | ready | emit-size |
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
| TODO-6082 | `borrowed binding: v (root: v, sink: v)` names the sink | deferred | diagnostics-borrow-sink |
| TODO-6085 | The semantics validator uses the shared demangle helper | blocked | diagnostics-demangle-semantics |
| TODO-6067 | x86_64 native emits FMA3 `vfmadd231sd` and `vfmadd231ss` | deferred | stdlib-math-fma |
| TODO-5545 | Record the macOS AppKit manual smoke checklist | deferred | native-ui-macos-manual |
| TODO-6019 | PrimeScroll built by `make.prime` starts as fast as the script's, measured by a person | ready | build-dogfood |
| TODO-5932 | Libraries carry back-end code | deferred | lib-backend |
| TODO-6276 | `optexe` libraries carry a C++ unit | deferred | lib-backend |
| TODO-6277 | Native libraries are object files joined by a linker | deferred | lib-backend |
| TODO-6306 | Ending and reusing a native string arena costs two system calls | deferred | native-arena-stale-text |
| TODO-6318 | x86_64 native and the JIT emit `CallIndirect` | ready | lib-shapes-backends |
| TODO-6315 | The expansion of indirect calls is deleted | blocked | lib-shapes-backends |
| TODO-5987 | The lowerer's include-only fragments become components | ready | lowerer-fragments |
| TODO-5973 | SoA rewrite passes share one context and one walker | ready | reuse-soa-rewrites |
| TODO-5976 | The semantic product publishes parsed types, and the lowerer stops re-parsing type text | deferred | reuse-type-model |
| TODO-5977 | Semantics diagnostics go through one builder | deferred | reuse-diagnostic-builder |
| TODO-6859 | Switch `IrLowerer` to consume `HirModule` and delete duplicated AST type/method/template re-inference helpers | ready | gemini-audit |
| TODO-6860 | Define typed SSA/CFG IR (`SsaModule`, blocks/phis, explicit value types) and verifier | ready | gemini-audit |
| TODO-6861 | Port IR optimizer passes onto typed SSA IR and delete on-demand `IrCfg` stack-depth reconstruction | blocked | gemini-audit |
| TODO-6862 | Lower typed SSA IR directly to VM, `optcpp`, Wasm, and native regalloc (retiring `IrVirtualRegister` and wrap opcodes) | blocked | gemini-audit |
| TODO-6866 | Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths | ready | gemini-audit |
| TODO-6867 | Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI | ready | gemini-audit |
| TODO-6871 | Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/` | ready | repo-architecture |
| TODO-6872 | Reorganize flat `docs/` into Diátaxis categories (`spec/`, `guides/`, `architecture/`, `roadmap/`) | ready | repo-architecture |
| TODO-6873 | Categorize `scripts/` into `dev/`, `checks/`, `packaging/`, `demos/`, and `codegen/` with root compatibility entrypoints | ready | repo-architecture |
| TODO-6874 | Replace hand-maintained `PrimeStructManaged*Suites.cmake` shard ranges with automated test-shard generation | ready | repo-architecture |
| TODO-6875 | Firewall public vs. private headers by moving 78 internal `include/primec/ir_lowerer/` headers into `src/ir_lowerer/` and `include/primec/testing/` into `tests/support/` | ready | repo-architecture |
| TODO-6876 | Unify top-level `compiler/` and `runtime/` component topology (`compiler/{support,syntax,sema,ir,backends,driver,bin}` and `runtime/{vm,embed,ui}`) | blocked | repo-architecture |
| TODO-6877 | Upgrade `check_include_layers.py` into a manifest-driven full-DAG architectural firewall (`architecture.toml`) | blocked | repo-architecture |
| TODO-6878 | Decompose the 394-file `sema` megadir into cohesive domain subdirectories | blocked | repo-architecture |
| TODO-6879 | Decompose the 222-file `ir_lowerer` megadir into cohesive domain subdirectories | blocked | repo-architecture |
| TODO-7064 | `File<Mode>(path)` in a template instance in the `/File` namespace is not lowered | ready | file-surface |
| TODO-7065 | Opening a `File` with `/std/result` imported fails on the VM | ready | file-surface |
| TODO-7127 | Outlines are compared into change classes | blocked | dev-ide-7 |
| TODO-7128 | The change lens compares against a base outline | blocked | dev-ide-7 |
| TODO-7129 | `--dump-stage` can be limited to one definition path | blocked | dev-ide-8 |
| TODO-7130 | The editor shows the lowered form of the leaf under the cursor | blocked | dev-ide-8 |
| TODO-7131 | The raise lint reports literal suffixes and canonical operator calls with a safe fix | blocked | dev-ide-9 |
| TODO-7132 | The raise lint covers indexing, control flow, call spelling, binding types and template arguments | blocked | dev-ide-9 |
| TODO-7133 | The outline counts raisable constructs and the level lens colors boxes by them | blocked | dev-ide-9 |
| TODO-7134 | `[test]` marks a definition as a test and `primec --test` runs the tests on the VM | blocked | dev-ide-10 |
| TODO-7135 | A test run counts instruction hits per definition | blocked | dev-ide-10 |
| TODO-7136 | The outline merges coverage and the coverage lens shows the tests that reach a box | blocked | dev-ide-10 |
| TODO-7137 | `ensure(...)` is the postcondition form next to `require(...)` and is checked at run time | blocked | dev-ide-11 |
| TODO-7138 | The trust lens colors boxes up to Contracted | blocked | dev-ide-11 |
| TODO-7139 | The review queue lists impure, unreviewed boxes with trust None or Tested | blocked | dev-ide-11 |
| TODO-7140 | A formatter writes one canonical surface spelling | blocked | dev-ide-12 |
| TODO-7141 | The formatter reports through diagnostics and the editor can format a document | blocked | dev-ide-12 |

### Ready Now

- TODO-5603 (startup): the real-launch baseline, measured by a person
- TODO-6871 (repo-architecture): Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/`
- TODO-7151 (emit-size): The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines

### Immediate Next 10

1. TODO-5603
2. TODO-6871
3. TODO-7151

### Priority Lanes

- HTTPS (docs/WebAppsPlan.md, HTTPS; decided 2026-12-01: OpenSSL 3, ACME from the first version): TODO-6343 (TLS server sockets) and TODO-6346 (JSON parser) landed; TODO-6344 (HTTPS in `serve`) landed; TODO-6345 (TLS client and HTTPS client) landed; TODO-6359 (idle-machine HTTPS benchmark) is ready outside Ready Now; TODO-6347 (ACME manager) landed; TODO-6348 (example, `todo_web` with a domain) landed; TODO-6391 (two modules' `Writer` clash) is split: the user-side diagnostic is pinned, TODO-6938 (a stdlib module's `Writer` means its own import) and TODO-6939 (drop the full-path workaround) landed; TODO-6368 (bad-nonce test) landed; TODO-6367 (a person checks one real staging certificate) is ready outside Ready Now
- Development mode of the editor, first (docs/AiWorkflowPlan.md, docs/VmInspectorPlan.md; decided 2026-12-01: a mode of the text editor shown only for an opened PrimeStruct project, drawn with native UI components, Metal only for complicated graphics): TODO-6333 (outline) landed; TODO-6336 (display description) landed; TODO-6334 (folder ABI) landed; TODO-6341 (Open Folder with a file tree) landed; TODO-6338 (VM snapshot) landed; TODO-6371 (the lowerer names locals) landed; TODO-6373 (named parameters of an inlined call, hidden address slot of a struct local) landed; TODO-6339 (heap owners and types) landed; TODO-6372 (compiled-program snapshot goldens) landed; TODO-6335 (a project folder turns on the mode) landed; TODO-6377 (allocation table), TODO-6382 (outline rebuild process) landed, TODO-6337 (box view v1) and TODO-6388 (the box view follows the width of its area) landed, TODO-6340 (inspector v1)
- Editor memory (markdown preview; asked 2026-12-02): TODO-6385 (memory report with the web process) landed; TODO-6386 (preview updates in place) landed; TODO-6387 (fixed cost of a markdown window) landed with the cost recorded as AppKit's own; TODO-6390 (the snapshot picture's own memory) is ready outside Ready Now
- Startup, first (docs/NativeUiPlan.md section 1, "Where a launch goes"): TODO-5603, TODO-5821
- Native PrimeScroll, direct native backend (docs/NativeUiPlan.md): deferred TODO-6306 (the cost of protecting arena regions)
- Native UI (docs/NativeUiPlan.md): bytecode size (TODO-6233 benchmark, TODO-6240 VM target and TODO-6232 source units landed; TODO-5536 closed 2026-11-30); ready outside Ready Now  (the inline report) (the backend contract test) (shortcut parsing); deferred TODO-5533 (Windows and Linux backends, platform scope to decide)
- Effects (docs/spec/language-core.md, Effects): option B (an unannotated callee declares the default set) landed with `effects(none)`, the annotated stdlib and the call-site rule; TODO-6231 (inference, analysis only) landed
- Build system (docs/BuildSystemPlan.md; after the startup lane): TODO-6019
- Modules and libraries (docs/ModulesAndLibrariesPlan.md; after the startup lane): TODO-5933 (`ScriptEngine::addLibrary`) and TODO-6216 (the source-hash compiler build id) landed; TODO-6218 (a link merges only the functions the program reaches) landed; TODO-6217 (`Script::libraries()` and the records in the bytecode) landed; deferred TODO-6219 (the check of the records at load, the options wait for the owner); TODO-6032 (`string` and `Pointer<T>` results) landed; deferred TODO-5932 (back-end code in libraries:  measured the library part of `/std/http` at 0.55 to 0.6 s, under the owner's 1 s trigger, so B does not pay yet; TODO-6276 `optexe` unit and TODO-6277 native stay deferred), TODO-6173 (a borrowed sum parameter, refused as a library root with its rule named) landed, TODO-6213 (the named refusal of sum, `Result` and error struct results) landed, TODO-6222 (a public `[sum]` in the interface and a sum result, option A) landed, TODO-6214 (`vector<T>` results), TODO-6215 (collections-root rule for library roots) and TODO-6223 (packed `Result` and error struct results) landed
- Backend parity:  (Wasm control-flow pattern of two file programs) (Wasm `PrintArgv` fault text); deferred TODO-6182 (Wasm file open errors) (Wasm string heap, byte operations, literals, arguments and `LoadStringLength` landed), TODO-6180 and TODO-6331 (Wasm formatting and parsing of floats) landed, TODO-6059, TODO-6051, TODO-6142 (Linux recursion depths) (Wasm concurrency)
- Frontend and diagnostics (split from TODO-5520): deferred TODO-6082, TODO-6085 (a different receiver text in worker query facts), TODO-6207 (the bare `push` on a stdlib `Vector` has no position)
- Fused `fma` (IR opcodes `FmaF32` and `FmaF64`, done on the VM, the C++ emitters, arm64 native and GLSL): deferred TODO-6067 (x86_64 native FMA3, needs an x86_64 machine) (Wasm exact emulation)
- macOS support: TODO-5545 (needs macOS)
- Optimizing backends (docs/OptimizingBackendsPlan.md): flags ; IR dump ; benchmarks ; test matrix; VM speed ; passes ; real calls TODO-5752
- Multithreading (docs/MultithreadingPrototype.md, Threads For Real; docs/WebAppsPlan.md, Concurrency; after the startup lane): TODO-5872; sessions:  (`Request.cookie`) (`setCookie`) (`randomHex`); TODO-5806 (sessions, option A) is done in TODO-6374 (store with expiry), TODO-6375 (handler API) and TODO-6376 (`todo_web` visit counter and docs); TODO-6400 (a cap on the store) is done
- Code reuse (docs/CodeReusePlan.md; two at a time under rule 18): TODO-5973; deferred TODO-5976, TODO-5977
- Lifecycle slots (outside Ready Now): the slots of `map` and `soa` values (`Mutex<map<K, V>>`) landed; found with them and ready: TODO-6349 (a `soa<T>` local leaks its column), TODO-6350 (`count` of a `Reference<soa<T>>`), TODO-6351 (a `Reference<soa<T>>` parameter's identity), TODO-6352 (`.at` on a borrowed map), TODO-6353 (`contains` in a condition), TODO-6354 (`.at` on a taken map)
- Gemini independent audit (`parallel_track: gemini-audit`, claimed by `gemini-audit`): memory safety/UB (TODO-6836..TODO-6839 landed), semantics/effects/borrow soundness (TODO-6840..TODO-6845 landed), IR/optimizer/native correctness (TODO-6846..TODO-6850 landed), frontend/lexer/import/text-filter bugs and TokenTree pipeline (TODO-6851..TODO-6854 landed), C++ backend consolidation and explicit arena cleanup (TODO-6855, TODO-6856 landed), AppKit unit split (`TODO-6865` landed), CMake modularization and scratch cleanup (`TODO-6868` landed), HSK1 doc/script isolation (`TODO-6869` landed), compact `Expr` + `SymbolId`/`TypeId` (`TODO-6857` landed), typed HIR boundary (`TODO-6858` landed, `TODO-6859` ready next), and remaining architectural consolidation (TODO-6860..6862 typed SSA/CFG IR, TODO-6863..TODO-6864 landed, TODO-6866..6867 unified backend semantics and shared native runtime ABI). Overlapping pre-existing items remain on their original tracks (TODO-6411 landed): TODO-6051, TODO-6059, TODO-5976, TODO-5987.
- Repository architecture moonshot (`parallel_track: repo-architecture`): Phase 0 hygiene (`TODO-6870` landed), Phase 1 domain decoupling and docs/scripts organization (`TODO-6871` in Ready Now; `TODO-6872`, `TODO-6873` ready outside Ready Now), Phase 2 automated test-shard registration (`TODO-6874` ready outside Ready Now), Phase 3 public/private header firewall and unified `compiler/` + `runtime/` topology (`TODO-6875` ready outside Ready Now, `TODO-6876` blocked on `TODO-6875`, `TODO-6877` full-DAG `architecture.toml` firewall blocked on `TODO-6876`), and Phase 4 megadir decomposition (`TODO-6878` `sema` and `TODO-6879` `ir_lowerer`, both blocked on `TODO-6876`).
- IDE slices 5 to 12 of docs/AiWorkflowPlan.md, section 9 (filed 2026-12-09; each leaf is `blocked` on its predecessor, in slice order): slice 5 TODO-7120 (canonical hashes, in Ready Now), TODO-7121 (lens selector and structure lens), TODO-7122 (project metadata), TODO-7123 (Reviewed mark, stale summaries); slice 6 TODO-7124 (purity in the outline), TODO-7125 (purity lens), TODO-7126 (`[pure]`); slice 7 TODO-7127 (change classes), TODO-7128 (change lens); slice 8 TODO-7129 (`--dump-definition`), TODO-7130 (lowered pane); slice 9 TODO-7131 and TODO-7132 (raise lint), TODO-7133 (level lens, fix all); slice 10 TODO-7134 (`[test]`), TODO-7135 (coverage counts), TODO-7136 (coverage lens); slice 11 TODO-7137 (`ensure`), TODO-7138 (trust lens), TODO-7139 (review queue); slice 12 TODO-7140 (formatter), TODO-7141 (format diagnostics, editor action). Slice 13 has no leaves. Decisions needed: TODO-7123 (who computes `stale`), TODO-7126 (namespace transforms), TODO-7128 (the base besides the last commit), TODO-7137 (a contract change is breaking), TODO-7140 (comments)
- HSK 1 tutor — text/non-audio quality first (`parallel_track: hsk1-tutor`, before AI audio and video): content & curriculum depth (`TODO-6950`, `TODO-6951` multi-turn roleplay for 15 tasks; `TODO-6952` imageFillers/templates/difficulty-4/item leaks; `TODO-6953` pragmatics & confusables; `TODO-6964` real-world reading artifacts; `TODO-6965` 246 recognition characters & component drills; `TODO-6966` assessment SC3/SC4, early-group bands & Level 5 rubric check), interactive text UX (`TODO-6954` stroke tracing; `TODO-6955` interactive pinyin chart; `TODO-6956` first-visit onboarding; `TODO-6957` tutor rhythm/Close/shortcuts/IME; `TODO-6958` story reader popover & multi-question feedback; `TODO-6959` `/words` & `/progress` redesign; `TODO-6967` passwordless cross-device sync code). Deferred until text is nailed / native review: `TODO-6438`, `TODO-6446`, `TODO-6563`, `TODO-6716`, `TODO-6888`, `TODO-6612`.

### Execution Queue

Run `ready` leaves in the order listed under Immediate Next 10: the leaves that fix leaks and lifecycle (TODO-5853) first. Ready outside Ready Now (the cap is eight): TODO-6019 (a person measures startup), TODO-6198 (a `Slice` built over any pointer), TODO-6234 (the inline report), TODO-6238 (the native UI contract test), TODO-6239 (shortcut parsing); the Wasm leaf found by the Wasm matrix config that is still ready: TODO-6141 (the heap; TODO-6124 tracks it) and TODO-6320 (the first of the three Wasm concurrency leaves of TODO-6128; TODO-6321 atomics and TODO-6322 locks and channels follow it). Decided 2026-11-20 by the owner; each block carries its `decision:` line. Lanes are independent except where a leaf names `blocked_on`; `Ready Now` is capped at eight.

Multithreading (docs/MultithreadingPrototype.md, Threads For Real), after the startup lane (TODO-5772 is done); not above them in Ready Now or Immediate Next 10. In this order (TODO-5792 and TODO-5835, VM tasks and their lowering, are done, and so are TODO-5793, byte-region checks without a map search, TODO-5794, `optexe` per-thread heap arenas, TODO-5795, `optexe` threads for `[spawn]`, `Atomic<i32>` and `Atomic<i64>` in `/std/sync`, TODO-5797, `Mutex<T>` with `locked(body)`, TODO-5846, `optexe` faults when every task waits, TODO-5798, bounded `Channel<T>`, TODO-5656, the atomic `SharedString` owner count, TODO-5802, `serveWorkers`, and TODO-5803, the apps on workers, measured, and the `SharedString` count inside the text block, are done): arm64 native is done: TODO-5799 (pthreads; TODO-5942, TODO-5943), TODO-5800 (per-thread heaps) and TODO-5801 (atomics, `Mutex`, `Channel`; TODO-5950, TODO-5951). TODO-5799 is done, and TODO-5893 (an unused `/std/tuple/*` import is reported as an unknown import path) is done too, and TODO-5894 (tuple destructuring and the destructured multi-wait inside a nested block are expanded; TODO-5849, each destructured multi-wait binding has its own result type, is done) is done too, and TODO-5847 (spawned calls with builtin `map<K, V>` or owned sum parameters or results run as tasks, done with TODO-5994, `wait(t).count()` of a stdlib `Vector` result waits twice, is done; TODO-5992, builtin `vector<T>` parameters and results, TODO-5993, the stdlib `Vector` and `Map` structs, TODO-5845, the same for `String`, struct and closure values, and TODO-5895, `copy` and `move` scalars and structs, are done) (TODO-5807, destructured multi-wait, TODO-5790, sendable spawn arguments, and TODO-5791, every `Function` sendable by construction, and TODO-5848, `return(wait(t))` of a `String` task result, are done). TODO-5804 (read-only handlers with `app.view` under `RwLock`, with the compile error for a view that writes its state) is done; TODO-5806 (sessions) is done; TODO-5805 (keep-alive) is done; TODO-5854 (a `Mutex` or `Atomic` handle keeps a copy of its first value; the unstored `ctor_only` field, on the construction-only field rule of TODO-5853) is done. Found with `Mutex` (TODO-5852, `wait(a, b)` of two `Task<void>`, is done) in the closures lane: TODO-5934 (a `Reference`-returning call read as a value yields its referent, found with TODO-5850), TODO-5850 (a `Reference`-returning call as a closure argument) and TODO-5851 (a `[ref]` closure written in a generic call) are done. Found with `Channel` and ready, in the Result and control flow lane: TODO-5855 (a method call on a `pick` payload of struct type), TODO-5856 (`pick` on a call result frees an owning payload), TODO-5857 (a `vector<T>` payload reads its count in a `pick` arm), TODO-5858 (`some<Vector<i32>>` of a fresh vector frees it), TODO-5859 (a `pick` expression yields a vector), TODO-5860 (moving a payload binding does not poison a later binding of the same name), TODO-5866 (a closure captures a `pick` payload binding), TODO-5877 (a field an arm of a `pick` expression yields is copied), TODO-5879 (a `pick` expression's result owns a value of its own), TODO-5880 (a payload moved out of a sum local leaves the local moved-from, and a payload of a borrowed sum cannot be moved or returned), TODO-5873 (a sum temporary passed as an argument is destroyed after the call), TODO-5874 (assigning to a `mut` sum local destroys the payload it held), TODO-5883 (assigning to a `mut` builtin vector local destroys what it held and copies a place), TODO-5876 (`return(pick(...))` of a vector and assignment from a `pick` expression), TODO-5875 (`count()` on a local declared `Vector<T>` lowers), TODO-5878 (a `[move name]` lambda capture compiles), TODO-5884 (assignment to a `mut` vector parameter and to an inferred vector-of-struct local keeps one owner), TODO-5882 (a vector of sums destroys the payloads of its elements), TODO-5885 (a vector temporary that is only read is destroyed), TODO-5889 (`a = move(b)` of a vector local takes the vector over), TODO-5890 (the arms of an assigned `pick` may open on the next line), TODO-5881 (a call takes a call to the same definition as its argument on the VM), TODO-5888 (an element of a vector temporary read as a struct or a `String`) and TODO-5887 (`remove_at` and `remove_swap` compile on a vector of sums) are done, and found with them: TODO-5886 (`push` on a local declared `Vector<T>` resolves) is done, and TODO-5978 (a `Vector<String>` leaks what `pop` and `clear` remove and faults after `remove_at`; its element reads by `at` and `[]`) is done, and found with it: TODO-5991 (a field read of a struct a call returns leaves the temporary's copy undestroyed) is done; TODO-5891 (a returned vector field or vector element of a local is a copy) and TODO-5892 (a block expression whose value is an owning local hands it over once) are done. Found with `serveWorkers` (TODO-5865, a `Function` local given positionally to a brace constructor, TODO-5864, a lambda in a generic definition naming its type parameters, and TODO-5935, a lambda parameter naming a struct of its namespace, are done): TODO-5862 (`serveWorkers` on the VM over a scripted net, done), and ready: TODO-5866 (a closure captures a `pick` payload binding). Found measuring the apps on workers (TODO-5803, done): TODO-5867 (a string heap that alternates between block sizes keeps its chunks) and TODO-5869 (1 worker as fast as `serve`; the 32 KB form reached 2.41x with 4 workers, not 2.5x) are done; TODO-5940 (a load generator that costs less per connection than the servers it measures, done: compiled, 1.4 us of user CPU per request, and the kernel's loopback setup is the ceiling; TODO-5871 found every server held to about 14,600 new connections a second by the generator and the kernel's loopback setup, which caps the form with 4 workers at 2.41x); TODO-5871 (that measurement), TODO-5872 (a byte of another thread's block is checked on a slow path, so the worker parses from a copy) and TODO-5870 (a VM program that uses tasks runs its string code on the fast kernel) are done; and in the Result and control flow lane TODO-5868 (a definition's `on_error` handler flows into nested blocks and a block-level `on_error` overrides it, so `serve(app)?` compiles in an `if` block of `main`) and TODO-5936 (a diagnostic in `main` of a program that imports `/std/http/server` reported a stdlib position, found with it) are done.

VM threads (docs/MultithreadingPrototype.md, VM Threads), after the startup lane: the VM gets a threads mode next to its deterministic scheduler. TODO-5896 (`--vm-threads`, a thread and a heap arena per task) and TODO-5897 (Atomic, Mutex and Channel on real primitives, with the deadlock fault) and TODO-5898 (reentrant and main-thread-only host functions) and TODO-5899 (`RunOptions::threads`, fault and cancel through the embed API) and TODO-5900 (the concurrent corpus repeated under `--vm-threads` and under ThreadSanitizer) and TODO-5901 (`--vm-record-sync` and `--vm-replay-sync`, the synchronization order of a threaded run replayed on the deterministic scheduler) landed; TODO-5904 (threads by default) is closed: the default stays the deterministic scheduler; TODO-6075 (a host call yields on it) is closed: it does not, a poller with workers needs `--vm-threads` with `Reentrant` host functions (docs/spec/vm-design.md, Tasks); TODO-5902 (each task on the fast kernel) landed. TODO-5903 (debug sessions run programs with tasks, the first prerequisite of docs/VmInspectorPlan.md) landed.

Build system (docs/BuildSystemPlan.md), after the startup lane: TODO-5906 (directory listing and file metadata, `/std/dir`) and TODO-5915 (incremental builds) landed. TODO-5907 (glob, `/std/glob`) and TODO-6009 (a changed glob listing re-runs a step) and TODO-5918 (staged builds, `Graph.run` and the `build_run` effect) landed; TODO-5916 (subprojects, `b.subproject`) and TODO-5917 (options, `b.option`) landed; TODO-5920 (PrimeScroll builds with `make.prime`) landed; TODO-5919 (function steps, `b.step`) landed; ready: TODO-6019 (person measures startup); and the modules and libraries lane, which splits static libraries (docs/ModulesAndLibrariesPlan.md): TODO-5922 (`primevm --link` merges two IR modules) landed; TODO-6031 (lowering marks string literal pushes, so a library's strings always relocate) landed; TODO-5923 (`--emit=interface`) landed; TODO-5924 (`--emit=lib`) landed; TODO-5925 (`--library` and the link in the pipeline) landed; TODO-5926 (generics and lifecycle helpers cross the library boundary) landed; TODO-5927 (namespace ownership) landed; TODO-5928 (`--emit-uses`) landed; TODO-5929 (symbol-level rebuilds) landed; TODO-5930 (the graph builds libraries and links them) landed; archived as low-value TODO-5931 (the stdlib as a library: measured slower, see docs/todo_finished.md), TODO-6097 (roots below `/std`, so several stdlib libraries link and an owned module is not spliced from the stdlib source; measured 17.8 percent on three modules, numbers in docs/todo_log.md) landed, TODO-6093 (the compiler build id is the linker UUID, with the full hash as the fallback; 5M instructions of a linked library over an empty `main`, numbers in docs/todo_log.md) landed, TODO-6123 (the build command and the script cache key read the compiler build id instead of hashing `primec`: 145.5M to 60.7M instructions of an up-to-date `primec build`, numbers in docs/todo_log.md) landed (the stdlib as a library was measured again after TODO-6092 and stays archived); deferred TODO-5932 (libraries that carry back-end code), TODO-5933 (the embed API loads a library), TODO-6032 (public functions of any shape in a library).

Code reuse (docs/CodeReusePlan.md, section 17 for how to work it): these leaves are `ready` outside `Ready Now` because they are worked by their own pair of agents under rule 18. Start with TODO-5959 (delete the AST C++ and GLSL emitters) and TODO-5960 (one implementation of the execution and definition intra-body diagnostics), which touch different files. Then, as each lands: TODO-5961 (one type-text parser, after TODO-5959), TODO-5962 (one builtin-name classifier, after TODO-5961), TODO-5964 (semantics key-value predicates, after TODO-5960), TODO-5966 (binding validation as rules, not phases) then TODO-5967 and TODO-5968 (the same for template rewrites and call validation). Independent and ready at any time: TODO-5963 (lowerer collection spellings), TODO-5965 (reflection AST builders), TODO-5969 (table-driven float math lowering), TODO-5970 and TODO-5971 (semantic-product fact plumbing), TODO-5972 (lowerer helpers copied per unit), TODO-5973 (SoA rewrite walker), TODO-5974 (shared string, hash, JSON and C-literal helpers), TODO-5975 (opcode categories in the opcode table). Each block's `notes` names the leaves it must not run alongside. Deferred: TODO-5976 (parsed types in the semantic product) and TODO-5977 (one diagnostics builder).

### Task Blocks

- [~] TODO-7127: Outlines are compared into change classes
  - claimed_by: lang-a (worktree-agent-a2e8d122b10645e49), 2026-12-09
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7126
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 7)
  - parallel_track: dev-ide-7
  - scope: Section 5.5: add to `stdlib/std/outline/` a comparison `changes(base, current)` over two outlines that classifies each definition, loudest to quietest: `contract_changed` (contracts are part of the signature; the class is only produced once TODO-7137 exists, and a fixture says so until then), `effects_changed` (declared or inferred effects), `signature_changed` (`hash.signature`), `body_changed` (`hash.body`), `reinstantiated` (a template instance whose template or argument types changed elsewhere), plus `added`, `removed` and `unchanged`. A respelling is `unchanged` by the hashes of TODO-7120. A namespace takes the loudest class of its children with the child named. Specify the result in docs/spec/stdlib-reference.md. This leaf does not run git and does not touch the editor.
  - acceptance:
    - VM tests over fixture outline pairs: a respelling gives `unchanged`; flipping an inferred type gives the class the hashes say; an effect added to a callee gives `effects_changed` for the callee and nothing louder than `reinstantiated` or `unchanged` for callers that did not change; added and removed definitions are listed
    - a namespace reports its loudest child
    - full release gate green
  - stop_rule: the comparison function and its spec; no base source, no lens.

- [~] TODO-7128: The change lens compares against a base outline
  - claimed_by: lang-a (worktree-agent-a2e8d122b10645e49), 2026-12-09
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7127
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 7)
  - parallel_track: dev-ide-7
  - scope: Add the change lens to `describe` (the lens selector of TODO-7121, one color per change class of TODO-7127, tooltip naming the definition) and make the editor obtain a base outline. The base is the last commit by default (section 5.5): the editor writes the committed tree of the project into the project's own `.ps/` scratch area (never outside the project) with `git` run through the process call of TODO-6382, then runs `primec --emit=outline` on it, or reads an outline cached there by commit hash; all of it through the background process, never at launch. A project that is not a git repository has no base and the lens says so. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - decision_needed: what the base is besides the last commit. Section 1 says "since the last AI turn or commit" but section 5.5 defines only the commit default; a snapshot per AI turn needs the owner to say what marks a turn. This leaf builds the commit base only.
  - acceptance:
    - headless editor tests with scripted process answers: the lens needs one base run per commit; a failing base run shows `no base` and keeps the other lenses; a project outside git shows `no base`
    - display snapshots of the change lens with one respelled and one edited definition
    - the lens on a real git project in a real window is checked by a person
    - full release gate green
  - stop_rule: the change lens against the last commit; no history picker.

- [ ] TODO-7129: `--dump-stage` can be limited to one definition path
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7128
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 8)
  - parallel_track: dev-ide-8
  - scope: Section 7: add `--dump-definition <path>` (check the name against the conventions in `src/pipeline/CliUsage.cpp`) that restricts `--dump-stage ast-semantic` and `ir-lowered` to the definition at that path (for IR, the function it lowers to); other stages refuse the flag with a named diagnostic until they are filtered. For a template, `--dump-instance <n>` selects one of the instances the outline lists (`instances`); without it the first instance is dumped and named. An unknown path is a diagnostic and exit code 2. Document it in docs/spec/integration-and-tooling.md and the usage text. Dump comparisons in tests wrap both sides in `primec::testing::stripDumpTimings`. The leaf uses no code of TODO-7128; it is blocked on it only to keep slice order and may be moved up by the owner.
  - acceptance:
    - tests: a one-definition dump of a three-definition fixture holds that definition and no other; a template instance is selectable; an unknown path is exit code 2 with the path named; other stages refuse the flag
    - help text lists the flag
    - full release gate green
  - stop_rule: the filter for `ast-semantic` and `ir-lowered`; no editor pane.

- [ ] TODO-7130: The editor shows the lowered form of the leaf under the cursor
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7129
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 8)
  - parallel_track: dev-ide-8
  - scope: Zoom on a leaf (section 4) gains the lowered form: a side pane or toggle in the development area shows `primec --dump-stage ir-lowered --dump-definition <path>` of the definition under the cursor or the selected leaf, produced through the process call of TODO-6382 off the event loop, replaced when the cursor moves to another definition and kept when a run fails. For a template a chooser lists the instances (`instances` in the outline). Inline inferred types are not in this leaf: they need per-expression spans (docs/spec/integration-and-tooling.md, source-map phase). UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - headless editor tests with scripted process answers: the pane asks for the definition at the cursor; a move to another definition replaces it; a failing run keeps the last text; a template shows an instance chooser
    - a launch without a project makes no process call
    - the pane in a real window is checked by a person
    - full release gate green
  - stop_rule: the lowered pane; no inferred-types view.

- [ ] TODO-7131: The raise lint reports literal suffixes and canonical operator calls with a safe fix
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7130
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Section 8: a construct is unnecessarily low-level when its surface spelling lowers to the identical canonical form. Add a lint pass (its own `.h/.cpp` unit, one small named rule per construct, run by one short function; see the file-size rule in AGENTS.md) that rewrites each candidate in the AST, canonicalizes both and compares through the hashes of TODO-7120, so every finding has an automatic fix by construction. First rules: `0i32`-style literal suffixes where the plain literal infers the same type, and canonical operator calls (`plus(a, b)` and the rest of the operator table in docs/CodeExamples.md) where the operator form lowers identically. Findings are warnings with a code, position and replacement text, delivered through `--emit-diagnostics`; `--lint=raise` switches them on (never on by default). Exemptions: explicit types on public signatures and fields (section 6.4) and files classed as bridge or substrate code in docs/CodeExamples.md, read from a checked list.
  - acceptance:
    - tests: each rule has a positive finding with the replacement and a negative case where the rewrite would change the lowering (a suffix that picks a different type is not reported); a bridge or substrate file is exempt; findings are sorted and deterministic
    - `--emit-diagnostics` JSON shows the code, position and replacement
    - stdlib and examples are not rewritten by this leaf
    - full release gate green
  - stop_rule: two rules and the delivery; no further rules, no fix-all, no lens.

- [ ] TODO-7132: The raise lint covers indexing, control flow, call spelling, binding types and template arguments
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7131
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Add the remaining rules of section 8 to the pass of TODO-7131, one named rule each: `at(values, i)` for `values[i]`, the canonical `if(...)` call and loop spellings for their sugar, method versus free call, a binding type that inference gives anyway, and template arguments that are inferred anyway. Each rule keeps the lower-both-and-compare guarantee and its negative case. A rule that cannot meet it without per-expression spans is left out and gets its own TODO leaf with a repro.
  - acceptance:
    - a positive and a negative test per rule; the exemptions of TODO-7131 hold
    - every replacement lowers to the canonical form of the original; a run over the `examples/` corpus checks it and records counts in docs/todo_log.md
    - full release gate green
  - stop_rule: the rules; no fix-all and no lens.

- [ ] TODO-7133: The outline counts raisable constructs and the level lens colors boxes by them
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7132
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Section 5.4: add `raisable` (count of raise-lint findings) and `low_level` (explicit canonical calls, `Pointer`, `unsafe` and hand-written template arguments that the lint does not call raisable but that deserve careful reading) to each outline definition, a namespace summing its children (section 3). The level lens on the selector of TODO-7121 colors by them with a tooltip naming the definition responsible. A `Fix all` action in the header report of an entered box applies the lint's replacements to that box's files through the editor's own edit path (undo works; a file with unsaved edits is refused), then the outline rebuilds. The lint runs only when the lens is chosen or `--lint=raise` is given, so a normal outline costs nothing more. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline and display snapshots with the counts; headless test: Fix all rewrites a fixture file as one undo step, refuses a tab with unsaved edits, and the next outline reports zero
    - the lens and Fix all in a real window are checked by a person
    - full release gate green
  - stop_rule: the counts, the lens and the fix-all action; no formatter.

- [ ] TODO-7134: `[test]` marks a definition as a test and `primec --test` runs the tests on the VM
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7133
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Sections 5.2 and 6.3: a `[test]` transform on a parameterless definition marks it as a test (checked transform, docs/spec/transforms.md; published in the semantic product and as `test: true` in the outline). `primec --test <program.prime>` compiles the program, runs every test of the program's own definitions (not the stdlib's) in sorted path order on the VM's deterministic scheduler, reports `pass` or `fail` with the fault text or the failed `require`, and exits non-zero on a failure. A test lowers to nothing in a normal compile or run. Assertion is the existing `require(...)` and faults; no new assertion library. Register the pass in `semanticValidationPassManifest()` with runner coverage if one is added.
  - acceptance:
    - tests: a passing test, a failing `require`, a fault, a test with parameters is a diagnostic, a program without tests says so and exits 0, tests are absent from a normal compile's IR, the stdlib's own `[test]` definitions are not run
    - output order and text are deterministic
    - full release gate green
  - stop_rule: the transform and `--test`; no coverage, no outline numbers.

- [ ] TODO-7135: A test run counts instruction hits per definition
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7134
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Section 5.2: measure instruction hit counts from the VM's per-instruction debug hooks (`VmDebugSession`) while `primec --test` runs, mapped to definitions through the source map, with no instrumentation pass and no cost for a run that does not ask. `primec --test --emit-coverage <file>` writes one deterministic JSON document with a `coverageVersion`: per definition the instructions reached and total, and the tests that reach it (a list, because a test can execute code without asserting anything about it). Specify it in docs/spec/integration-and-tooling.md. Measure the plain step's cost with the hook uninstalled and record it in docs/todo_log.md (it must not slow down; compare the per-step numbers of TODO-6338).
  - acceptance:
    - tests: a fixture with two tests that reach different definitions lists them; an unreached definition reports 0; the JSON is byte-identical across runs; a run without `--emit-coverage` installs no hook
    - the numbers of the plain step before and after are in docs/todo_log.md
    - full release gate green
  - stop_rule: the coverage document; no outline merge, no lens.

- [ ] TODO-7136: The outline merges coverage and the coverage lens shows the tests that reach a box
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7135
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Section 3 lists tests that reach a definition and instruction coverage as an optional input: `primec --emit=outline --coverage <file>` adds `coverage` (`{"reached": n, "total": n, "tests": [paths]}`) per definition, a namespace summing (section 3). Add the coverage lens to `describe` on the lens selector of TODO-7121 (color by share reached, tooltip naming the definition and its tests). The editor runs `primec --test --emit-coverage` through the process call of TODO-6382 on a `Run tests` action only, never at launch or on open. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline goldens with and without `--coverage`; display snapshot of the lens; headless editor test with scripted process answers: Run tests starts one run, a failing run keeps the old coverage and shows the failure
    - the lens in a real window is checked by a person
    - full release gate green
  - stop_rule: the coverage merge and the lens; no trust ladder.

- [ ] TODO-7137: `ensure(...)` is the postcondition form next to `require(...)` and is checked at run time
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7134
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Sections 5.3 and 6.3. `require<...>` and `require(...)` are the recorded precondition forms (docs/spec/type-resolution-graph.md); add `ensure(condition)` as a postcondition of the enclosing definition that may name the result (settle the spelling of the result binding against docs/spec/language-core.md and docs/CodeExamples.md before coding, and document it). A failed `ensure` is a runtime fault naming the definition and the condition text, on the VM and the optimized C++ emitters; a backend without support refuses it with a named diagnostic (docs/spec/backend-parity). Contracts are part of a definition's public signature, so they enter the signature hash of TODO-7120 and a contract change is `contract_changed` for TODO-7127. The outline gains `contracts` (`[{"kind": "require"|"ensure", "text": "..."}]`) and the box face shows them.
  - decision_needed: docs/AiWorkflowPlan.md section 10, "Whether a contract change is a breaking change for callers". This leaf puts contracts in the signature hash as the least surprising default; if the owner decides otherwise only the hash input changes.
  - acceptance:
    - parser, semantics and VM tests: a passing `ensure`, a failing one with the fault text, `ensure` naming the result, `ensure` outside a definition is a diagnostic
    - outline golden with `contracts`; a contract change changes `hash.signature`
    - the backend-parity note lists the refusals
    - full release gate green
  - stop_rule: `ensure`, the fault and the outline key; no trust lens, no static proof.

- [ ] TODO-7138: The trust lens colors boxes up to Contracted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7137
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Section 5.3: the outline gains `trust` per definition, the machine level: `none` (it compiles), `tested` (the coverage of TODO-7136 lists at least one test) or `contracted` (has `require` or `ensure`, checked at run time), with `reviewed` as a separate flag (the stored mark of TODO-7122 matches the current hash), because Reviewed is tracked next to the machine evidence, not instead of it: a box can be both tested and unreviewed. A namespace takes the lowest level (section 3). The trust lens on the selector of TODO-7121 colors by the machine level with a Reviewed mark and a tooltip naming the definition that lowers the namespace. `property_tested` and `proved` are not produced here. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline goldens for each level and for tested-but-unreviewed; display snapshots; headless editor test
    - the lens in a real window is checked by a person
    - full release gate green
  - stop_rule: the ladder up to Contracted and its lens; no property testing, no proof.

- [ ] TODO-7139: The review queue lists impure, unreviewed boxes with trust None or Tested
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7138
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Section 5.6: a combined filter, not a color: boxes that are not `pure` (TODO-7124), not reviewed (TODO-7122) and have machine trust `none` or `tested` (TODO-7138). `/std/outline` computes the list from the outline (sorted by path, each entry with the reasons it is listed) and the editor shows it as a list in the development area whose click enters the box. Marking a definition reviewed (TODO-7123) removes it on the next outline. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - VM test over fixture outlines for the filter; headless editor test: the list shows the entries, a click enters the box, Mark reviewed removes the entry
    - the list in a real window is checked by a person
    - full release gate green
  - stop_rule: the queue; no instructing the AI from a box (slice 13).

- [ ] TODO-7140: A formatter writes one canonical surface spelling
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7139
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 12)
  - parallel_track: dev-ide-12
  - scope: Section 8: one canonical surface spelling (transform placement, method or free call, spacing, the readable surface form of docs/CodeExamples.md) so diffs and reading are uniform whoever wrote the code. Settle the rules in docs/CodeExamples.md first (the style authority), then add `primec --format <file>` (prints) and `--format --write`, built on the parser and a source printer. The lexer drops comments today (section 2): see decision_needed. Formatting is idempotent and preserves the canonical hash of TODO-7120 (a test asserts both). Files classed as bridge or substrate code are formatted only when named. It reuses the rules of the raise lint (TODO-7131, TODO-7132) where the spellings overlap.
  - decision_needed: comments. The lexer drops them and section 6.2 chose `[summary]` over comments, so the owner decides whether the formatter refuses a file that has comments or the lexer retains them for the formatter. Until then the first version refuses such files with a named diagnostic.
  - acceptance:
    - tests: idempotence over the surface-code files of examples/ that docs/CodeExamples.md names, hash preservation, `--format` of invalid source is a diagnostic, a file with comments is handled as the decision below says
    - docs/CodeExamples.md lists the spelling rules
    - full release gate green
  - stop_rule: the printer, the flags and the rules; no editor integration, no format on save.

- [ ] TODO-7141: The formatter reports through diagnostics and the editor can format a document
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7140
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 12)
  - parallel_track: dev-ide-12
  - scope: Make unformatted code a finding: `--lint=format` reports a file that differs from its formatted form through `--emit-diagnostics` (one diagnostic with the replacement text, off by default) so an AI fixes it before a person reviews. In the editor add a `Format document` action in development mode that runs `primec --format` through the process call of TODO-6382 and replaces the text as one undo step; a failing format keeps the text and shows the diagnostic. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - tests: the lint reports a deliberately misformatted fixture once with the replacement; headless editor test: Format document is one undo step, a failed run changes nothing
    - the action in a real window is checked by a person
    - full release gate green
  - stop_rule: diagnostic delivery and one editor action; no format on save.

- [ ] TODO-6359: The HTTPS benchmark numbers are repeated on an idle machine
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/WebAppsPlan.md, HTTPS)
  - parallel_track: https-bench
  - scope: The HTTPS scenario of benchmarks/http (list page over TLS against plain HTTP) was measured on 2026-12-02 with a load average of 30 to 65 from other agents' builds, so the plain `serve` row (114 requests/s against 189 for one worker) is not trustworthy. Repeat `python3 benchmarks/http/run_http_benchmarks.py --build-dir build-release` alone on an idle machine (load average under 1 before each scenario) and replace the table in docs/WebAppsPlan.md (HTTPS); if the handshake dominates, say what share of a request it is.
  - acceptance:
    - the table in docs/WebAppsPlan.md has load averages under 1 and no plain-HTTP row that is slower than the same server with more work
  - repro: run the benchmark script on a busy machine; the plain `serve` list page row comes out slower than `1 worker`.
  - stop_rule: re-measure and record; no server changes.

- [ ] TODO-6367: One real Let's Encrypt staging certificate is obtained and renewed on a public machine
  - owner: person
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/WebAppsPlan.md, HTTPS)
  - parallel_track: https-acme
  - depends_on: TODO-6347 (landed)
  - scope: The ACME manager of TODO-6347 is tested against Pebble only. On a machine with a public DNS name and ports 80 and 443 reachable, run the ACME example of docs/spec/stdlib-reference.md (ACME) against the staging directory (the default), check that a certificate is issued and served (`openssl s_client -connect name:443 -servername name`), that a restart reuses the stored certificate, and that a renewal swaps it in (shorten the wait by moving the clock of `acme_renew_if_due` in a scratch program, or wait). Record the date, the directory, what was seen and any difference from Pebble in docs/todo_log.md.
  - acceptance:
    - a note in docs/todo_log.md under TODO-6347 with the result
  - stop_rule: one staging certificate; no production certificate, no load test.

- [ ] TODO-6365: `ps_ui_open_panel` shows a real panel in a snapshot run that gives no answer
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Native UI test hygiene (docs/NativeUiPlan.md section 9)
  - parallel_track: ui-panel-snapshot
  - scope: `ps_ui_save_panel` and `ps_ui_open_folder_panel` cancel at once in a snapshot run (`PRIMESTRUCT_UI_SNAPSHOT`) unless an environment variable answers them, but `ps_ui_open_panel` in `src/ui/appkit/NativeUiAppKit.mm` runs a real `NSOpenPanel` when `PRIMESTRUCT_UI_OPEN_PANEL` is unset, so a driver whose program reaches File > Open without the variable opens a modal panel and waits for a person. Make it cancel in a snapshot run, as the other two do.
  - repro: run an editor bundle with `PRIMESTRUCT_UI_SNAPSHOT=x.png` and `PRIMESTRUCT_UI_COMMANDS=<File > Open command>` and no `PRIMESTRUCT_UI_OPEN_PANEL`: a panel appears.
  - acceptance:
    - the open panel returns "" (cancelled) in a snapshot run without an answer, with a driver step that checks it without a window
    - full release gate green
  - stop_rule: the one guard and its test.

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

- [ ] TODO-6390: A snapshot run's picture costs 23 to 35 MB of the process's peak footprint
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Editor memory (markdown preview)
  - parallel_track: editor-memory
  - depends_on: none (TODO-6385 landed)
  - scope: Measured by TODO-6385 (native editor, `sample.loaded.app` against `sample.after_picture.app`): the picture adds 23 MB for the empty editor and 31 to 35 MB with a preview, so every `/usr/bin/time -l` peak of a snapshot run (and every number earlier in this lane, 44 MB for the empty editor against 22.6 MB in use) is mostly the picture: the 1760 by 1024 bitmap (6.9 MB CGIMAGE), a second 6.9 MB buffer for the PNG encoding and untagged encoder memory. `captureSnapshot` (src/ui/appkit/NativeUiAppKit.mm) could render into a smaller transient (a tile at a time into the PNG destination, or one bitmap handed to the encoder without a copy) so the peak of a snapshot run is close to the app's real footprint. Test-only memory, no effect on a person's editor; it makes the peak numbers of the lane, and of every AppKit test run, honest.
  - repro: `PRIMESTRUCT_UI_SNAPSHOT=<png> PRIMESTRUCT_UI_MEMORY_REPORT=<txt>` on a natively bundled editor: `sample.after_picture.app` minus `sample.loaded.app`.
  - acceptance:
    - the difference between those two samples is under 10 MB for the empty editor, recorded in docs/todo_log.md with the before numbers
    - the snapshot picture is byte-identical to before for the existing screenshot tests
    - full release gate green
  - stop_rule: the memory the picture's capture and encoding use; no change to what is drawn.
- [ ] TODO-6389: Each document window draws its own copy of the box view
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Development mode (docs/AiWorkflowPlan.md section 4)
  - parallel_track: dev-box-view
  - scope: Found with TODO-6337: `syncBoxView` draws the description in the development area of every document window, so n windows build n identical node trees and each redraw repeats it n times. Draw once per outline version and let a window that opens later reuse the picture (or share one display between windows).
  - acceptance:
    - headless test: with two windows one new outline makes one description and one set of node calls per window at most, and a window opened later shows the current picture
    - full release gate green
  - stop_rule: the repeated drawing; no change to the picture.
  - repro: open a project, open a second window (File > New Window); each new outline draws twice in the call log.

- [ ] TODO-6396: A display click or resize on the AppKit backend names the window of the last display made
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Development mode (docs/AiWorkflowPlan.md section 4)
  - parallel_track: dev-box-view
  - scope: Found with TODO-6388: `ps_ui_display_create` in `NativeUiAppKit.mm` sets the one global click sink with a lambda that captures the window of that call, so with two windows that have a display every `display_click` carries the window of the display made last (`ps_ui_event_window()`); the headless backend reports the display's own window. Give the sink the display's window (the resize sink already does) instead of a captured one.
  - acceptance:
    - `tree_probe` fixture: with two windows that each have a display, a click on a box of the first reports the first window in `ps_ui_event_window()`
    - full release gate green
  - stop_rule: the window of the click event; no new ABI call.
  - repro: open two document windows of a project in the editor (or the probe with two windows), click a box in the first window's box view; the event's window is the second window.

- [ ] TODO-6340: The VM inspector v1 is part of development mode
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Development mode, VM inspector (docs/VmInspectorPlan.md section 12, slice 3)
  - parallel_track: dev-vm-inspector
  - depends_on: TODO-6338, TODO-6339
  - scope: Decided 2026-12-01: the inspector is part of the editor's development mode, shown only for an open PrimeStruct project, drawn with native UI components. Run the project's program under `primevm --debug-dap` in its own process; show the tree in "State" (namespace > struct > object, values first, struct tables, "No owner"), the selected item on the right, run controls with the reason for the stop, line breakpoints from the editor gutter and single steps. Read-only. Functions in the tree, memory mode, watches and the timeline are later slices of the plan.
  - acceptance:
    - headless tests against a scripted debug session: the tree of a stopped program shows its objects with field values, a breakpoint set in the gutter stops the program there, a step updates the values
    - a crash of the inspected program does not stop the editor
    - a person checks it on a real project; no test opens a window
    - full release gate green
  - stop_rule: inspector v1 as listed; no editing of state.

- [ ] TODO-6019: PrimeScroll built by `make.prime` starts as fast as the script's, measured by a person
  - owner: ai
  - status: ready
  - created_at: 2026-11-17
  - phase: Build system (acceptance of TODO-5920 that needs a window; see docs/todo_log.md)
  - parallel_track: build-dogfood
  - scope: A person builds both executables (`./scripts/build_native_app.sh examples/apps/text_editor/main.prime /path/script_primescroll` and `primec build examples/apps/text_editor`, which writes `examples/apps/text_editor/out/primescroll`) from one commit and runs `scripts/measure_startup.sh` on each, which shows a window; the agent that wrote make.prime may not open windows. The generated C++ of the two is byte-identical and the dynamic library lists equal (docs/todo_log.md), so the expected result is "within noise".
  - acceptance:
    - the medians of both executables are recorded in docs/todo_log.md and are within noise
    - the executable from `primec build` launches and opens a document
  - stop_rule: measuring and recording; no code change unless the medians differ, then file the cause.

- [ ] TODO-5752: x86_64 native and the Linux JIT take the address ABI of real calls
  - owner: ai
  - status: deferred
  - created_at: 2026-11-09
  - phase: Optimizing backends (split from TODO-5740)
  - parallel_track: native-real-calls
  - scope: Since TODO-5740 the arm64 native backend takes the address ABI of real calls (docs/spec/vm-design.md, Real calls): its locals live at machine addresses in frames that stay in place while callees run, so the lowering sets `realCallAllowStructs` for `IrValidationTarget::Native` on an arm64 macOS host only (src/ir_lowerer/IrLowererLowerSetupStage.cpp). The x86_64 native backend also addresses locals by machine address (rbp-relative), but its register allocator and local promotion were never run with cross-frame addresses, and the Linux JIT translates VM-numbered addresses against the current frame and refuses a function that takes a local address and calls. Enable the address ABI for x86_64 native (checking that address-taken locals stay in memory across calls) and number the JIT's local addresses across frames as the VM does. Deferred: needs a Linux x86_64 machine to run.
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

- [ ] TODO-7018: The StepByStep build and route CTest entries add about 700 s to a loaded gate
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7097
  - created_at: 2026-12-08
  - phase: HSK 1 tutor reliability (follow-up of TODO-6995, TODO-6998 and TODO-6999)
  - parallel_track: hsk1-tutor
  - scope: in the release gate that landed them, `PrimeStruct_hsk1_native_build` took 442 s (about 78 s alone) and `PrimeStruct_hsk1_routes` 253 s; the other two entries took 31 s and 12 s. Both slow entries emit optcpp and run `clang++ -O0` on a large generated file, and the route entry builds the whole app a second time. Make them cheaper rather than raising a timeout: share one stamped build between the entries where the programs allow it, build only what each check needs, and measure again in a full gate.
  - acceptance:
    - a full `./scripts/compile.sh --release` reports the wall time of the four `PrimeStruct_hsk1_*` entries, and the two slow ones together take under 200 s in that loaded gate
    - the entries still fail on a broken course copy and on a route that returns the wrong status
  - stop_rule: the cost of these CTest entries only; no new checks.
  - repro: run `./scripts/compile.sh --release` and read the times of `PrimeStruct_hsk1_native_build` and `PrimeStruct_hsk1_routes` in `build-release/Testing/Temporary/LastTest.log`.
  - notes: 2026-12-08 (sbs-c, 9118f6921 and 15a121fb9): the cost is the compiler, not the test layout. Measured alone: `primec --emit=optcpp` of main.prime 104 s (semantic validation about 74 s, IR passes about 1 s, `-O0`/`-O1`/`-O2` the same) and `clang++ -O0` of its 120 MB of C++ 76 s; engine_check_native 48 s plus 12 s; course_check_native 11 s plus 7 s. Nothing was built twice. Landed: course_check_native.prime is gone (engine_check_native runs the same `load_valid_course` and exits 101 with every problem, so the course entry runs it on the broken copies); `hsk1_watched.build_program` stamps primec by content and skips clang++ while the emitted C++ and shims are unchanged (alone, warm: build 62 s instead of 87 s, routes 127 s instead of 203 s); the beat counts the CPU time of clang's `-cc1` child (TODO-7026). clang++ flags gave nothing (front end about half; no unwind tables slower). Full gates with cold builds at load 40 to 120: native_build 252 s and 386 s, routes 590 s (killed, TODO-7026) and 975 s. The 200 s target needs TODO-7025 (semantic validation time) and TODO-6427 (C++ size); left open for them. 2026-12-09 (lang-b): measured again after semantic validation got faster and TODO-7095 shrank the C++. Alone, cold, on this machine: main.prime `--emit=optcpp` 67 s (user 56 s, 70.7 MB of C++; `--emit=vm --dump-stage ir_lowered` of the same program takes 28 s, so about 40 s is the optcpp emitter) and `clang++ -O0` 25 s; engine_check_native 19 s plus 8 s. A full `./scripts/compile.sh --release` with both stamps removed (cold, as after any primec change; 3549 of 3549 passed in 999 s, load 18 at the start and up to 129): `PrimeStruct_hsk1_native_build` 144 s (it starts early, under the heaviest load), `PrimeStruct_hsk1_routes` 93 s, `PrimeStruct_hsk1_native_course` 27 s, `PrimeStruct_hsk1_native_engine` 12 s. The two slow entries took 237 s together, down from about 700 s but still over 200 s, and the rest is the optcpp emitter and clang's work on its output, so the leaf waits for TODO-7097 (one C++ statement per stack operation; lang-a). The test layout has nothing left to share: the two entries build different programs, each once, and a warm stamp already skips both.

- [ ] TODO-5821: The first toolbar of a launch does not hold up the first frame
  - owner: human
  - status: deferred
  - created_at: 2026-11-09
  - phase: Native PrimeScroll startup (docs/NativeUiPlan.md section 1)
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
  - phase: Native PrimeScroll startup (docs/NativeUiPlan.md section 1)
  - parallel_track: startup
  - scope: The audit, the guard (CTest `PrimeStruct_native_ui_startup_guard`: images beyond a plain AppKit program) and `scripts/measure_startup.sh` are done (docs/todo_log.md under TODO-5603); `scripts/measure_app_startup.sh` is gone. Steps (1) and (2) were measured on 2026-11-19 by an agent the user allowed to show windows, on fresh `ditto` copies of the master bundle (signed and warmed as the install recipe does; the installed app was not touched) and are in docs/NativeUiPlan.md section 1 ("The real-launch baseline of TODO-5603"): (1) `--open --runs 10` first text 305 ms without a file and 330 ms with a small `.txt`; (2) the first launch after an install and warm-up started `main` 4 to 23 ms later than the second, inside the expected 50 ms. Left, for a person at the Mac with a quiet machine (the load stayed at 6 to 20 from other jobs for four hours, so the agent could not get under 4): (3) a sampled real launch for TODO-5756, `scripts/measure_startup.sh --open --sample --runs 3 ~/Applications/PrimeScroll.app` with load under 4 (expected `app_init` at most 150 ms; at load 9.4 on a copy it was 164 ms with `ps_ui_init` at 101 ms, so no verdict), and in the unified log (`log show --last 2m --predicate 'process == "PrimeScroll" OR process == "SafariPlatformSupport.Helper"'`) no AutoFill helper, Writing Tools or window restoration before the first drawn text (the agent's `log show --last 20m` for those processes printed no entries at all, so it checked nothing). Steps (1) and (2) on the installed copy after a reinstall, if the person wants the installed bundle itself measured.
  - acceptance:
    - the numbers of (1) to (3), with the load average, are in docs/NativeUiPlan.md section 1 and docs/todo_log.md; anything over its expectation gets a TODO
  - stop_rule: measurement only.
  - notes: step (3) needs a quiet machine and a person (or an agent allowed to show windows) at the Mac; the guard counts images, not milliseconds.

- [ ] TODO-6256: A named key of a menu shortcut reaches AppKit as its name, not as a key
  - owner: ai
  - status: deferred
  - created_at: 2026-11-24
  - phase: Native UI and host calls (found while landing TODO-6239 and TODO-6237)
  - parallel_track: native-ui-shortcuts
  - scope: An item added with `"cmd+return"`, `"cmd+left"` or `"f5"` is valid for `primec::ui::parseShortcut`, but `parseShortcut` in `src/ui/appkit/NativeUiAppKit.mm` gives `NSMenuItem` the key `"return"` / `"left"` / `"f5"` as its `keyEquivalent`, a string of several characters, where AppKit takes one character (`"\r"`, `NSLeftArrowFunctionKey`, `NSF5FunctionKey`). The behavior is unchanged from before the parser was shared, and it was found by reading the code: it is not verified on a Mac, because no window may be opened here. Map each named key of NativeUiShortcut.h to its character in the AppKit backend.
  - acceptance:
    - (the table landed 2026-11-25: `namedKeyEquivalent` in src/ui/appkit/NativeUiAppKit.mm maps each named key to its AppKit character, and the AppKit backend compiles; what is left is the hand check) a hand check on a Mac (a person) that a menu item with `"cmd+left"` and one with `"f5"` fires its command from the keys; the mapping is a table in the AppKit file with a comment naming each AppKit constant
    - the AppKit backend compiles and the headless contract and shortcut suites pass
  - stop_rule: the key equivalent of named keys in the AppKit backend; no change to the parser or to the headless backend.
  - repro: `primec/ui/NativeUiShortcut.h` accepts the key; read `parseShortcut` in `src/ui/appkit/NativeUiAppKit.mm` (a hand check on a Mac, not run here).
  - notes: deferred: small, not on the critical path of an open goal.

- [ ] TODO-5533: Windows and Linux native UI backends
  - owner: ai
  - status: deferred
  - created_at: 2026-10-08
  - phase: Native UI (docs/NativeUiPlan.md)
  - parallel_track: native-ui-platforms
  - decision (owner, 2026-12-01): Linux uses GTK 4; Windows uses whatever is the best native toolkit there (Win32 common controls unless something better shows up). Paused until development moves to a Linux machine; nothing here can build or run either backend.
  - depends_on: TODO-6238, TODO-6239
  - scope: Implement the version-0 ABI (130 functions, `include/primec/ui/NativeUi.h`) with Win32 common controls and with GTK 4, following the coverage matrix in docs/NativeUiPlan.md section 9. What is known on 2026-11-24: the AppKit backend is 5,369 lines (`src/ui/appkit/NativeUiAppKit.mm`) and the headless one 3,100 (`src/ui/headless/`); a native program reaches a backend by name (the direct native build on macOS loads `libps_ui_appkit.dylib` through `LC_LOAD_DYLIB`, `scripts/build_native_app.sh`); `optexe` programs reach shims by `--link-arg` (the `/std/os` precedent: `os_posix.cpp`); primec has almost no Windows host support (`_WIN32` appears in four files, none in the build of the compiler's backends); nothing on this Mac can compile or run GTK or Win32 code (no GTK headers, no windows may open), so a backend cannot be verified here. The two slices that can be prepared and verified on macOS are TODO-6238 (a backend-neutral contract test) and TODO-6239 (portable shortcut parsing). The rest is platform scope, and it is the owner's.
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
  - done: `scripts/test_watchdog.py` now prints, with every kill, the last eight beats with times, the beat count, the load average, swap use, the free-memory level and every process of the killed group (state, elapsed, CPU time); tests/scripts/test_test_watchdog.py covers it and docs/TestWatchdog.md describes it. A recurrence names the cause in its own log (swap near full and processes in `U`: memory pressure; `S` with no CPU: a stalled child; `R` with CPU near elapsed: a runaway).
  - cause found (2026-11-30, worker-flaky-watchdog): machine sleep, not load and not the tests. (1) `pmset -g log` shows the laptop going to sleep with `Clamshell Sleep` (lid closed, `Using Batt`) every morning and evening, for example 2026-11-26 08:31, 2026-11-26 17:10, 2026-11-27 08:30 to 09:00 and 2026-11-27 16:16 to 17:47, with `Maintenance Sleep` and `DarkWake` cycles in between. `caffeinate -i` (PreventUserIdleSystemSleep) does not stop a clamshell sleep on battery; even on AC only `-s` would. (2) CTest's `TIMEOUT` counts that time: `PrimeStruct_test_inventory` has `TIMEOUT 60` and "ran" 337 s next to `PrimeStruct_test_registration` (`TIMEOUT 300`, 337 s), and 22 entries with `TIMEOUT 300` all ended together at about 1020 s, as a timer that fires for every running entry at wake would. (3) The watchdog's clock is Python's `time.monotonic`, which on macOS is `mach_absolute_time` and does not advance while the machine sleeps (`time.get_clock_info`), so the watchdog never reaches its cap across a sleep, CTest ends the entry first and there is no `test_watchdog` kill line, exactly as in the 2026-11-27 recurrence. (4) The 2026-11-21 recurrence is the other kind: `test_watchdog` itself killed at 295 s at load 99 to 111 with swap use near full. A CPU-bound process at load 33 on 11 cores measures 23 percent of a core, `nice -n 10` and `nice 0` alike (macOS gives `nice` no visible share here), so load 130 to 176 gives about 6 percent: a test that takes 8 s alone takes 130 s or more, and swap makes it worse. (5) TODO-6326 added 212 slow matrix entries on 2026-11-28, after every recurrence above; they spawn the host C++ compiler and add load and process churn, so they raise the starvation risk but explain none of the recorded events.
  - done (watchdog, 2026-11-30): `scripts/test_watchdog.py` compares the wall clock with its monotonic clock at every poll. It writes `the machine slept for about N s` at once, ends every kill message with `clocks since start` (wall, awake, asleep, longest stretch the watchdog was not scheduled), writes the same clocks when CTest ends it with SIGTERM, and the snapshot gains the group's CPU share of one core. `tests/scripts/test_test_watchdog.py` covers each; docs/TestWatchdog.md, "Machine sleep and stalls", describes how to check a `Timeout` against `pmset -g log`.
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

- [ ] TODO-6082: `borrowed binding: v (root: v, sink: v)` names the sink
  - owner: ai
  - status: deferred
  - depends_on: TODO-5977
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10 (split from TODO-5520)
  - parallel_track: diagnostics-borrow-sink
  - scope: The message names the root of the borrow as the sink. The semantic validator code that builds it belongs to TODO-5977 (one diagnostics builder): do it after that leaf or inside it.
  - acceptance:
    - a diagnostics test where the root and the sink differ names each correctly
  - stop_rule: message of that diagnostic only.

- [ ] TODO-6085: The semantics validator uses the shared demangle helper
  - owner: ai
  - status: blocked
  - blocked_on: TODO-5977
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10 (split from TODO-5520)
  - parallel_track: diagnostics-demangle-semantics
  - scope: `SemanticsValidator::diagnosticTypeText` and `diagnosticDefinitionText` rebuild the template spelling on their own; make them call the helper of TODO-6079.
  - acceptance:
    - both members delegate to `primec/support/DiagnosticNames.h`; semantics diagnostics tests unchanged
    - full release gate green
  - stop_rule: semantics diagnostics builder only.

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
  - phase: Native UI (docs/NativeUiPlan.md)
  - parallel_track: native-ui-macos-manual
  - scope: Run `scripts/bundle_macos_app.sh examples/native_ui/hello_window.prime Hello`, open `build-release/apps/Hello.app` and check by hand: typing marks the window edited, Cmd+S and the Edit menu items work (undo, copy, paste, select all, find), the open and save panels and the alert answer correctly, Cmd+Q and the close button reach the program as events. Record the result in docs/NativeUiPlan.md section 12.
  - acceptance:
    - each item is recorded as passed or filed as a follow-up TODO
  - stop_rule: recording the manual run only.

- [ ] TODO-5932: Libraries carry back-end code
  - owner: ai
  - status: deferred
  - created_at: 2026-11-11
  - phase: Modules and libraries (docs/ModulesAndLibrariesPlan.md, section 13)
  - parallel_track: lib-backend
  - depends_on: TODO-5925
  - scope: IR-level libraries save the front end only; `--emit=optexe` and `--emit=native` still generate code for the whole merged module at every link. Separate back-end compilation needs libraries that carry per-library C++ translation units or machine code that a linker joins, which would also give C callers an `.a` file. The native backend writes executables directly and has no object writer. Needs scoping against both back ends before it starts; split it then.
  - acceptance:
    - TODO-6275 is done (2026-11-26) and its decision says B does not pay yet; so TODO-6276 (`optexe`) and TODO-6277 (native) stay deferred until a library larger than `/std/http` exists, then TODO-6276 is done, and TODO-6277 after it
    - a library built once is not regenerated when only its consumer changes, and the link of the final executable is a real link
  - stop_rule: tracker; the work is in TODO-6275, TODO-6276 and TODO-6277.
  - notes: split 2026-11-26 into a measurement, an `optexe` leaf and a native leaf, as the owner's 2026-11-22 decision orders (A done as TODO-6174; B only if a real library measures more than 1 s of back-end compile; C not before B).
  - measured: 2026-11-21 (release build, macOS arm64; numbers in docs/todo_log.md under TODO-5932). `--emit=optexe` of an empty `main` takes 0.91 s, of which the front end is 0.02 s (69M instructions) and `clang++` parsing the runtime preamble's standard headers alone is 0.64 s (`-fsyntax-only`); a program of 24k generated lines (examples/apps/http_hello) takes 4.18 s, 1.29 s of it the front end (14.6G instructions) and about 2.9 s the C++ compile and link. So the back end is 98 percent of a small program (a fixed cost every translation unit pays) and about 70 percent of an http-sized one. The emitter writes one translation unit with the runtime in an unnamed namespace, passing the runtime as `Rt &rt` (src/backend/IrToOptCppRuntime.h), so a library unit could share it; a string table, host import declarations and struct layouts are per unit, and the optimizer's inlining across the library boundary is lost. The native back end writes executables directly (src/native_emitter/NativeEmitterMachO.cpp, NativeEmitterElf.cpp) and has no object writer.
  - options_to_decide: (A) cut the fixed cost first, without libraries: a precompiled header of the runtime preamble (measured: an empty `main` 0.70 s to 0.39 s), which every optexe and `exe` compile gains and which needs no library ABI. (B) optexe only: a library carries a C++ unit emitted from its own IR (roots with external linkage, names from their paths), the consumer unit declares them, a cache of the object files keyed by archive hash, compiler build id and flags; costs at least one translation unit of compile per library (0.4 s with the header above) and the loss of cross-library inlining, so it pays only for a library whose body is large. (C) native: an object writer for Mach-O and ELF plus a system linker step, also giving C callers an `.a`; large, and only after B proves out.
  - decision: 2026-11-22 (owner): option A first: TODO-6174 (precompiled header or trimmed includes), which every optexe and `exe` compile gains. B (a C++ unit per library) only if a real library measures more than 1 s of back-end compile of a typical program; C not before B. This block stays deferred until that measurement exists.
  - decision: 2026-11-26 (TODO-6275, numbers in docs/todo_log.md under TODO-5932): B does not pay yet. Of the 1.63 s CPU C++ compile of examples/apps/http_hello (27k generated lines, with the precompiled header) the 41 `/std/http*` functions are 0.55 to 0.6 s (35 percent; their own unit with a copy of the runtime is 1.0 to 1.08 s, and the two units together 2.3 to 2.8 s against 1.63 s as one), under the owner's 1 s trigger. Deferred, not dropped: it is reopened when a library measures above 1 s of its own functions.

- [ ] TODO-6276: `optexe` libraries carry a C++ unit
  - owner: ai
  - status: deferred
  - created_at: 2026-11-26
  - phase: Modules and libraries (split from TODO-5932)
  - parallel_track: lib-backend
  - depends_on: TODO-5925
  - scope: Option B of TODO-5932, for `--emit=optexe` only: a library archive also carries a C++ translation unit emitted from its own IR (its roots with external linkage, names derived from their paths; the runtime shared through the precompiled header and `Rt &rt`, src/backend/IrToOptCppRuntime.h), and the consumer's unit declares them. The object files of libraries are cached by archive hash, compiler build id and flags, so a library built once is not recompiled when only its consumer changes. A string table, host import declarations and struct layouts are per unit (the 2026-11-21 measurement in TODO-5932); cross-library inlining is lost, which is why it pays only for a large library.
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
  - scope: Option C of TODO-5932: the native back end writes executables directly (src/native_emitter/NativeEmitterMachO.cpp, NativeEmitterElf.cpp) and has no object writer. A library would carry machine code in an object file (Mach-O and ELF writers, relocations, symbols) and the executable come from a system linker step; this also gives C callers an `.a` file. Large, and only after TODO-6276 has proved the cache and the link step on `optexe`. Needs its own scoping (object writer first, then the linker step) before code.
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
  - scope: a typed operator program is imported, text-filtered and parsed twice: the restart of `runCompilePipelineRound` takes the helpers the scan named and redoes the whole round. Measured (docs/todo_log.md, TODO-6305): one round is about 8 ms of CPU for a Vec2 program of 8 lines (import 7 of it, mostly reading the manifests and checking the extracted symbols) and about 15 ms for 40 operator-heavy functions (import 8, text filter 4.5, parse 2), that is 15 percent and 11 percent of the compile in instructions retired. Reading the manifests and verifying the symbols a second time costs only 2 percent of the instructions (a cache of both was tried and dropped), so the cost is the whole round, not one file. Option A: keep the first round's parse, run the closure scan again with `previouslyExtracted` (already supported) for the missing helpers, text-filter and parse only those segments, and append their definitions and source units; this needs the parser to take a line offset (or the segments to join the filtered text at the end) so diagnostics in a helper still map, and a test that the filters are segment-local (the lazy and whole-file runs must agree). Option B is TODO-6305.
  - acceptance:
    - a typed operator program has `pipelineRestarts` 0 and `pipelineRounds` 1 in the lazy-import tests, the lazy and whole-file VM runs agree, and the instructions retired of the operator-heavy program of docs/todo_log.md fall by the measured round cost
    - a diagnostic inside a helper still names its stdlib unit and line
    - full release gate green
  - stop_rule: how a restart takes the helpers; no change to the operators.
  - repro: `/usr/bin/time -l primec --dump-stage=ast-semantic --entry /main` of the 40-function program described in docs/todo_log.md (TODO-6305), instructions retired.

- [ ] TODO-6305: An operator program imports and parses twice, and a site the prediction cannot type validates twice
  - owner: ai
  - status: deferred
  - deferred_reason: the full fix (the validator takes a helper midway) is not sound as one step, see implementation_notes; the part that paid (TODO-6355) landed and the restart has its own leaf (TODO-6356).
  - created_at: 2026-11-26
  - phase: Compiler performance (left open by the one-validation fix for operator programs)
  - parallel_track: semantic-memory
  - scope: under lazy import, src/pipeline/OperatorHelperPrediction.cpp predicts the `Vec`/`Mat`/`Quat` operator helpers from parameters, typed bindings, brace constructors, nested operators, the `return<T>` of the program's definitions, methods of math types and the math fields of its structs (TODO-6355), and `runCompilePipelineRound` restarts import and parse (not validation) to take them. A site it still cannot type (the result of a generic call, of a lambda or of a `pick`) falls back to the validator's `Program::operatorRewriteDemand` and a second validated round, and a typed operator program still imports and parses twice (TODO-6356). Two mechanisms name the same helpers. The full fix lets validation splice a demanded helper mid-run (after template monomorphization has run over the existing definitions), so one pass covers every site and the prediction can go.
  - implementation_notes: why the full fix is more than one commit and not sound as a splice. The site is validated without its helper (`recordOperatorSite` in src/semantics/SemanticsValidatorExprNumeric.cpp only records the path); the helper is needed by the lowerer. A helper spliced after the passes of `semanticValidationPassManifest()` that run before `ValidatorPasses` (type aliases, lambda closures, the soa rewrites, template monomorphization, function values, convert constructors) would skip them, and each of those passes takes the whole program, so none can run on the new definitions alone; the validator builds its definition tables before it validates, and the semantic product (node ids, indexes, facts) is built from the whole program after it. The stdlib text comes from the pipeline (import, manifests, text filters), which the semantics library does not link. The safe shapes are a provider callback that returns parsed definitions before the passes run (which is a restart again, only cheaper) or the append of TODO-6356.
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
  - scope: the native arena protects the regions of an ended arena (`mprotect` no access) and gives them their access back when the next arena takes one, so each arena that reuses a region makes two system calls: 3,000,000 arenas of one small text took 0.19 to 0.25 s before (about 0.07 microseconds each) and 5.9 to 6.1 s after (about 2.0), measured in a quiet moment on macOS arm64 (docs/todo_log.md). A protect of one page costs the same as one of the whole 256 KiB region, so the cost is the call, not the pages.
  - implementation_notes: options for the owner: (a) accept it (an arena per frame costs microseconds); (b) keep the most recently ended region unprotected until the next arena end, which spends no call on a loop of one arena at a time and leaves the last stale text readable; (c) protect lazily, when more than N regions sit on the free list. Each option weakens the fault for the newest stale text.
  - acceptance:
    - the owner picks an option, or closes the leaf as (a)
  - stop_rule: the cost of the protect and unprotect calls of arenas; no change to which stale uses fault under option (a).
  - repro: native `--emit=native` of a program that opens and ends `StringArena` 3,000,000 times around one `stringFromI32` (see docs/todo_log.md, TODO-6306).

- [ ] TODO-6318: x86_64 native and the JIT emit `CallIndirect`
  - owner: ai
  - status: ready
  - created_at: 2026-11-27
  - phase: Modules and libraries (back ends of TODO-6283, split from TODO-6312)
  - parallel_track: lib-shapes-backends
  - scope: the x86_64 native emitters (src/native_emitter, ELF) and the Linux x86_64 JIT (src/native_emitter/NativeJit.cpp) emit the opcodes as the arm64 emitter does after TODO-6312 (a table of function entries, `call` through a register with the argument stack of a `Call`). x86_64 native and the JIT keep the expansion until then, so the expansion list holds them. This needs an x86_64 Linux machine to build and run.
  - acceptance:
    - the closure programs of the program matrix run on x86_64 native and the JIT without the expansion, on a machine that can run them
    - full release gate green
  - stop_rule: x86_64 native and JIT code generation of the opcodes.
  - repro: `--emit=native` on x86_64 of a program with `Function` values: its IR holds a compare chain instead of `CallIndirect`.
  - note: checked 2026-12-09 (lang-b) on an arm64 macOS machine and left unstarted. Every x86_64 test (the ELF programs of the native backend, tests/unit/ir_pipeline/optimizer/test_ir_native_jit.cpp) is built only for Linux/x86_64 (tests/SuiteRegistrations.cmake), and no x86_64 emulator or Linux VM is installed, so the acceptance (closure programs run without the expansion) cannot be met or checked there; bytes written without running them would not show a wrong dispatch routine or a broken register-allocated value stack. Needs a worker on Linux/x86_64; the arm64 design is src/native_emitter/NativeEmitterInternalsArm64Indirect.h.

- [ ] TODO-6315: The expansion of indirect calls is deleted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6318
  - created_at: 2026-11-26
  - phase: Modules and libraries (end of TODO-6283)
  - parallel_track: lib-shapes-backends
  - depends_on: TODO-6312, TODO-6313, TODO-6314, TODO-6318
  - scope: `expandIndirectCalls` (src/ir/IrIndirectCallExpansion.cpp) and its call in `prepareIrModule` go once every target runs the opcodes. Done 2026-11-27: arm64 native, Wasm and the C++ targets run them, the expansion is run for x86_64 native only, and GLSL refuses a module that has them with a message that names the opcode (test in tests/unit/runtime/test_ir_indirect_calls.cpp). What is left: TODO-6318 (x86_64 native and the JIT) must close first, then delete the pass, its header, its tests and the x86_64 call.
  - acceptance:
    - no source file mentions the expansion
    - full release gate green
  - stop_rule: deleting the compatibility expansion.
  - repro: `grep expandIndirectCalls src` finds the pass today.

- [~] TODO-5973: SoA rewrite passes share one context and one walker
  - owner: ai
  - status: in_progress
  - claimed_by: reuse-a (worktree-agent-a7863bef322c6bc3f), 2026-11-13
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 11)
  - parallel_track: reuse-soa-rewrites
  - scope: src/semantics/SemanticsValidateExperimentalSoaFieldViewRewrites{,CarrierRewrites,HelperRewrites}.cpp and SemanticsValidateBuiltinSoaRewrites{,AccessCountRewrites,MutatorRewrites}.cpp each have a recursive expression walker and a statement walker threaded with the same 8-9 arguments (`bindings`, `allBindings`, `soaCollectionReturnDefinitions`, `specializedSoaVectorElementTypes`, `structFieldNames`, `structPaths`, `visibleSoaFieldHelpers`, the namespace) and repeat the receiver-resolution preamble (`tryReceiverBinding`). The FieldView and HelperRewrites walkers differ in about 120 of 200 lines after renaming. SemanticsValidateBuiltinSoaRewritesAccessCountRewrites.cpp is the most duplicated file in src (67% exact, 75% identifier-normalized). Add a `SoaRewriteContext`, one expression/statement visitor with a per-pass callback, one shared receiver resolver, and a table (name, arity, replacement path) for the access/count rewrites. Before starting, check whether the experimental SoA field-view surface is scheduled for removal; if it is, delete instead of refactoring and say so in the commit.
  - acceptance:
    - one walker and one context serve all six files; the access/count rewrites are table rows
    - SoA semantics, compile-run and program-matrix tests keep their results; AST dumps after semantics of the SoA examples are unchanged
    - full release gate green
  - stop_rule: the six SoA rewrite files and their shared unit only.
  - notes: Safe alongside the lowerer and backend leaves.

- [ ] TODO-5976: The semantic product publishes parsed types, and the lowerer stops re-parsing type text
  - owner: ai
  - status: deferred
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 3)
  - parallel_track: reuse-type-model
  - depends_on: TODO-5961
  - scope: The semantic product carries about 45 `*TypeText*` strings (include/primec/frontend/SemanticProduct.h) and the lowerer re-splits them (163 `splitTemplateTypeName` calls; IrLowererLowerInference* about 5,400 lines and IrLowererSetupType* about 5,700 lines). docs/spec/semantics-lowering-boundary.md says lowering should consume the product without re-derivation; the remaining fallbacks are marked at src/ir_lowerer/IrLowererLowerInferenceBaseKindHelpers.cpp:446 and IrLowererLowerStatementsCallsStage.cpp:314. include/primec/support/CanonicalReceiverType.h is the only structured type today. Publish a parsed, interned type reference (base, arguments, element family, resolved receiver) next to the text fields and move lowerer call sites onto it. Deferred: needs scoping into leaves (which fields first, how the reference is interned, memory cost) after TODO-5961 lands.
  - acceptance:
    - to be written when scoped: the lowerer's `splitTemplateTypeName` call count falls to a stated target, and lowering time on the benchmark suite does not rise
  - stop_rule: do not start before it is split into leaves.
  - notes: deferred: needs scoping.

- [ ] TODO-5977: Semantics diagnostics go through one builder
  - owner: ai
  - status: deferred
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 15)
  - parallel_track: reuse-diagnostic-builder
  - scope: `failExprDiagnostic` is a member (src/semantics/SemanticsValidatorPrivateCore.h:399, used from 63 files), but 81 local `auto fail*Diagnostic = [&]` lambdas also exist (`failExprRootDiagnostic` x9, `failStatementDiagnostic` x4, two each of `failPassesEffects*`, `failNamedArgument*`, `failInferDefinition*`, `failContainerHelper*`), each choosing its own span, label and related-span logic. First list them with what each does differently (a table in docs/todo_log.md under this id); then decide whether a builder is worth it. Deferred: not checked whether the lambdas differ in behavior.
  - acceptance:
    - to be written after the survey: the lambdas that only set a message and a span use one builder, and diagnostic text of the semantics tests is unchanged
  - stop_rule: survey first; do not refactor before the table exists.
  - notes: deferred: needs the survey. Do not run alongside TODO-5960.

- [~] TODO-5987: The lowerer's include-only fragments become components
  - owner: ai
  - claimed_by: lang-b (worktree-agent-a0c33b914e0694284), 2026-12-09
  - status: ready
  - created_at: 2026-11-13
  - phase: Code reuse (docs/CodeReusePlan.md, section 6; proposed by TODO-5968)
  - parallel_track: lowerer-fragments
  - scope: Five src/ir_lowerer headers are not headers: they are bodies of one function, `#include`d in the middle of it to stay under the 1,200-line cap (src/ir_lowerer/IrLowererLowerReturnEmitStage.cpp:467, :473 and :482 include the first three; IrLowererLowerEmitExprContinued.h:497 includes the tail dispatch). Proposed split, one leaf each (they share one function, so they cannot run in parallel): (1) `IrLowererLowerStatementsBindingsContinued.h`, 1,195 lines: the binding-statement lowering from the callee struct surface (`declaredStructSurface`/`calleeStructSurface`) through brace constructors to the initializer kinds; extract (a) struct-surface resolution of a binding's initializer callee and (b) one lowering function per initializer kind (brace constructor, call, literal, reference) taking an explicit binding context. (2) `IrLowererLowerStatementsExprContinued.h`, 885 lines: expression-statement lowering; extract the key-value helper paths (`statementsExprHelpers.resolveSameFamilyKeyValueHelperMemberName`, `keyValueHelperMetadata`, the count helper) as a key-value statement component and the gfx `Buffer.allocate` handling as its own function. (3) `IrLowererLowerEmitExprContinued.h` (497 lines) with `IrLowererLowerEmitExprTailDispatch.h` (1,000 lines) and `...TailDispatchHelpers.{h,cpp}` (71 lines): the tail of `emitExpr`; turn the tail dispatch into an ordered list of rules named by call family (pick/match, native calls, collection helpers, constructors), each taking a plain-data emit context, as TODO-5966, TODO-5967 and TODO-5968 did for semantics. Each leaf is done when its fragment is gone, `check_include_layers.py` and the lowerer tests pass, and IR dumps of examples/ are identical.
  - acceptance:
    - the three leaves above exist as task blocks with their own scope, acceptance and stop_rule
  - stop_rule: this leaf only files the split; no lowerer code changes.
  - notes: Stay out of src/ir_lowerer while TODO-5972 and TODO-5963 are open.
  - progress: 2026-12-09 (lang-b), first step of leaf (1): the vector-constructor classification (`isCollectionVectorConstructorCallee` and `...Path`) and `matchesGeneratedSpecializedCollectionType` are now one component, src/ir_lowerer/IrLowererStructInitializerCallee.cpp, replacing five copies; the fragment IrLowererLowerStatementsBindingsContinued.h lost two local lambdas (1,197 to 1,160 lines), and IrLowererStructReturnPathHelpers.cpp, IrLowererLowerEmitExprTryHelpers.cpp, IrLowererLowerStatementsExprHelpers.cpp and IrLowererLowerEmitExpr.h use the component. IR dumps of the other example apps are identical to before. Left: all five fragments still exist; they share a long chain of locals captured by reference (`info`, `initCallee`, `initStruct`, `localsIn`, `nextLocal`, `setupStage`), so the next step is a plain-data binding context struct (the lambdas `registerOwnedStructLocal` and `adoptStructInitializerCallee` first) and then one function per initializer kind.
  - progress: 2026-12-09 (lang-b), second step of leaf (1): `adoptStructInitializerCallee` is now the pure function `structTypeNameAfterInitializer` and `registerOwnedStructLocal` the function `registerOwnedStructLocal(setupStage, defMap, resolveStructSlotLayout, allocTempLocal, info)`, both in src/ir_lowerer/IrLowererStructInitializerCallee.{h,cpp}; the fragments are 1,187 (IrLowererLowerStatementsBindings.h, which ends inside the old lambda: that lambda was split across the two files) and 1,147 lines; IR dumps of the other example apps are identical. Left: the fragments still exist and still share `info`, `initCallee`, `initStruct`, `localsIn`, `nextLocal` and `setupStage` by reference; next is a `BindingInitContext` of those values and one function per initializer kind (brace constructor, call, literal, reference), starting with the map-like branch that follows `registerOwnedStructLocal`.

- [ ] TODO-6427: A program with a large constant table emits megabytes of C++ and compiles for minutes
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (examples/apps/hsk1_tutor/docs/Hsk1TutorPlan.md)
  - parallel_track: emit-size
  - scope: the HSK 1 tutor's course (about 140 items, 120 words, 18 lessons built by `push(Item{...})` calls) makes `primec --emit=optcpp` write a 13 MB `app.cpp`, and `primec --emit=optexe` (emit plus the C++ compile) takes about six minutes on the development machine, which also makes the deploy build (g++ 14 -O2 -static) slow. Find why a struct literal in a vector push costs so many lines (inlining of the constructor helpers, one temporary per field) and emit data-shaped initialisation compactly, or give programs a constant-table form; TODO-6412 moved the content to JSON, and the output did not shrink: it grew from 13.4 MB (571,503 lines, `--emit=optexe` about 3 minutes) to 16.2 MB (692,702 lines, about 4 minutes), because the course structs now hold `String` values and each copy of an `Item` (16 strings) inlines a field-wise copy; TODO-6435 (no way to borrow a vector element) is the cause the app can name.
  - acceptance:
    - the emitted C++ for the tutor course shrinks by at least a factor of five, or a documented table form emits one initializer per row
    - `primec --emit=optexe examples/apps/hsk1_tutor/main.prime` is measured before and after and the numbers are in the result
    - focused tests only (the owner's machine is slow)
  - stop_rule: emission size for struct literals in pushes; no new optimisation passes elsewhere.
  - repro: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o app.cpp; wc -c app.cpp` prints about 13,400,000 and `c++ -std=c++23 -O2 -pthread app.cpp stdlib/std/net/native/net_shim.cpp stdlib/std/os/os_posix.cpp` runs for minutes.
  - notes: measured 2026-12-08 with element references (`location(values[i])`): turning the tutor's 72 read-only `[T] x{place[i]}` locals into `[Reference<T>] x{location(place[i])}` (in a scratch copy; the app is unchanged) makes `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` write 114,619,760 bytes and 4,918,112 lines instead of 120,147,723 bytes and 5,169,419 lines (-4.6% bytes, -4.9% lines; emit 112 s instead of 119 s on a loaded machine). The element copies are not where most of the output comes from.
  - measurement (2026-12-03, StepByStep at fa00e143e, `--emit=optcpp`): 27.3 MB, 1,168,632 lines, 601 functions. Most of it is a few inlined bodies: `/parse_course` is 40 source lines (examples/apps/hsk1_tutor/course_load.prime) and emits one 111,793-line C++ function with a 25,912-slot `frame`; `/hsk_app` 79,694 lines (16,339 slots); `/main` 59,411; `serveWorkersUntil` 28,351; each `hsk_app` route lambda 14,000-25,000. Line shapes across the file: `sN = frame[N]` 320,796; `frame[N] = sN` 200,529; constant loads 177,813; address adds 127,342; `*ps_resolve(...) =` 65,004 and `= *ps_resolve(...)` 56,163 (a resolved load or store per field), 43,420 labels. The size comes from inlining field-wise struct copies and destroys (16-field `Item`, `String` fields) at every use instead of calling one copy/destroy helper per type, plus one C++ statement per stack-machine IR op with no copy propagation. Directions to weigh: an inlining budget (do not inline a callee past N IR ops or into a body past M), out-of-line copy/destroy helpers per struct type, and peephole folding of `s = frame[a]; frame[b] = s` pairs in the optcpp emitter. Reproduce: `examples/apps/hsk1_tutor/deploy/prepare.sh`, then measure `deploy/src/app.cpp`.
  - notes: measured 2026-12-08 (lang-a, release primec on origin/master of that evening, 11-core machine): `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 120,150,837 bytes and 5,169,480 lines in 165 s (user 119 s), 1,817 functions; the largest are 250,770, 200,310 and 150,693 lines, the first with a 52,746-slot `frame`. Line shapes: `sN = frame[N]` 1,451,885; `frame[N] = sN` 926,325; constant loads 761,063; adds 551,355; `sN = sN` 281,915; resolved stores 281,472 and loads 228,569; labels 188,878. A field copy of a struct is 8 emitted lines (about 350 bytes): address of the target field, address of the source field, a resolved load and a resolved store. Folding the stack temporaries into expressions in the optcpp emitter would cut lines about 8x but bytes only about 3x, so the factor of five needs out-of-line copy/destroy helpers per struct type in the lowerer (or an inlining budget); lang-a released the leaf for that larger change.
  - notes: 2026-12-09 (lang-a): split. TODO-7095 (done) makes the copy and destroy helpers of a struct real calls on the address ABI: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` went from 120,150,837 bytes and 5,169,480 lines to 70,502,423 bytes and 2,964,781 lines (user 59 s); the inline report puts `String.Destroy` at 95,404 added instructions instead of 1,114,304 and `String.Copy` at 63,609 instead of 899,613. Left: TODO-7096 (a `Reference<T>` result, 445,745 instructions from `Sessions.openAt`) and TODO-7097 (one C++ statement per stack operation in the optcpp emitter). TODO-7096 (done) took it to 57.2 MB and 2.36 million lines; TODO-7097 (done, 2026-12-09) folds the stack temporaries into expressions: 25.4 MB and 764,592 lines. `--emit=optexe` of the tutor (with the net and os shims linked) takes 140.7 s before and 134.7 s after TODO-7097, so the C++ compiler's time is no longer the size of the file; the next measurement says where it goes.
  - notes: 2026-12-09 (lang-a): measured after TODO-7096 and TODO-7097: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 25,386,646 bytes and 764,592 lines (120,150,837 and 5,169,480 at the start of the split, so 4.7 times smaller in bytes, just short of the factor five); `primec --emit=optexe` with `--link-arg stdlib/std/net/native/net_shim.cpp --link-arg stdlib/std/os/os_posix.cpp` takes 134.7 s (140.7 s before TODO-7097), 3.2 GB peak. Line shapes now: `frame[N] = frame[N];` 109,990; labels 90,017; `*PS_R(..) = *PS_R(..)` field copies 89,342; constant stores 78,864; `frame[N] = PS_L(N)` 53,604. The largest function is 34,069 lines. Left: TODO-7107.
  - notes: 2026-12-09 (lang-a): measured after TODO-7107 (labels only for jump targets). `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 25,295,401 bytes and 728,554 lines, 4.75 times smaller in bytes than the 120,150,837 at the start of the split (the factor five and the 24 MB target are not met, 1.3 MB short); `--emit=optexe` takes 137.4 s (138.4 s before TODO-7107). The C++ compile is the optimizing back end on the 34,000-line functions: `clang++ -ftime-report -O2` puts 100 s in machine code generation (instruction selection 33 s, 22 s of it system time) and 51 s in the optimizer, while the same file at `-O0` takes 18 s. Left: TODO-7151.

- [ ] TODO-7151: The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines
  - owner: ai
  - status: ready
  - created_at: 2026-12-09
  - phase: emit size (split from TODO-6427)
  - parallel_track: emit-size
  - scope: `primec --emit=optexe examples/apps/hsk1_tutor/main.prime` (net and os shims linked) takes 137 s, 100 s of it in machine code generation and 51 s in the optimizer of `clang++ -O2`; the same C++ at `-O0` takes 18 s. The tutor's largest emitted functions are about 34,000 lines. Measure with `-ftime-trace` which functions carry the time and what shape makes them slow (one `frame` array whose every slot is addressable, labels and gotos of a huge function, many `PS_R` calls), then change the emitter so the compile gets cheaper: for example `frame` locals that nothing addresses become plain `uint64_t` variables, or a function above a size limit is written with `__attribute__((optnone))` or `[[clang::minsize]]`-style hints only where behaviour is unchanged. Do not lower the default host optimization level for all programs.
  - repro: `time clang++ -std=c++23 -O2 -ffp-contract=off -pthread -ftime-report app.cpp stdlib/std/net/native/net_shim.cpp stdlib/std/os/os_posix.cpp -o app` over `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o app.cpp`.
  - acceptance:
    - the `-ftime-trace` result names the functions and passes that carry the time
    - `primec --emit=optexe` of the tutor is measured before and after, and the optexe tests and benchmarks (`./scripts/benchmark.sh`) show no slower run time
    - TODO-6427 is closed or its remaining gap named
  - stop_rule: the optcpp emitter's function shape; no IR or lowerer changes.

- [ ] TODO-7160: `readTextInto`, `writeText` and `makeDirectories` do not run in a program compiled with the native backend or optexe
  - owner: ai
  - status: ready
  - created_at: 2026-12-09
  - phase: Compiled backends (found by TODO-7123)
  - parallel_track: emit-size
  - scope: `/std/text/view` `readTextInto` and `writeText` and `/std/os` `makeDirectories` work on the VM (`primevm`, `primec --emit=vm`) but not in a compiled program: `primec --emit=native` refuses `readTextInto` (`string heap function is not available on the native backend yet`) and an optexe build links `_ps_os_make_directories`, which the headless/UI link does not provide (`Undefined symbols ... _ps_os_make_directories`). A program such as the editor, which is also built as a compiled program (tests/NativeUiTests.cmake), therefore cannot call `/std/outline_metadata` `load_metadata` and `save_metadata`; TODO-7123 reads and writes `.ps/metadata.json` with `ps_ui_read_text` and `ps_ui_write_text` instead. Make the file functions of those two modules available to the native backend and to an optexe link (the shim `stdlib/std/os/os_posix.cpp` already holds the `ps_os_*` functions), or document which backends have them in docs/spec/stdlib-reference.md.
  - repro: a program that calls `load_metadata(folder.view())` (import /std/outline_metadata/*) and is built with `primec --emit=native` or `scripts/build_native_app.sh --backend headless`; the editor of TODO-7123 with `load_metadata` in `refreshReview` fails in `native_ui_compiled_editor_native` and `native_ui_compiled_editor_headless` with the two messages above.
  - acceptance:
    - the repro compiles and runs on the VM, the native backend and optexe with the same output
    - the stdlib reference says which backends the file functions have
  - stop_rule: the file functions named above; no other string-heap function.

- [~] TODO-6859: Switch `IrLowerer` to consume `HirModule` and delete duplicated AST type/method/template re-inference helpers
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Migrate `src/ir_lowerer/` to lower directly from `HirModule` instead of re-inferring types, overloads, method targets, and template strings from raw AST nodes. Delete the duplicated inference and resolution layers (`IrLowererSetupTypeReturnKindHelpers.cpp`, `IrLowererSetupTypeMethodCallResolution.cpp`, `IrLowererBindingTypeHelpers.cpp`, `IrLowererLowerInferenceFallbackSetup.cpp`, `IrLowererUninitializedStructInference.cpp`, `IrLowererUninitializedTypeHelpers.cpp`, etc.) and replace string-based `SemanticProgram` lookups with direct HIR reads.
  - acceptance:
    - `IrLowerer` takes `const HirModule &` with no fallback AST type/overload/template re-inference
    - duplicated inference/resolution `.cpp` files in `src/ir_lowerer/` are deleted
    - full release gate green
  - stop_rule: `IrLowerer` HIR migration and deletion of duplicated semantic-resolution helpers only.

- [~] TODO-6860: Define typed SSA/CFG IR (`SsaModule`, blocks/phis, explicit value types) and verifier
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Introduce a typed SSA/CFG intermediate representation (`SsaModule`, `SsaFunction`, `SsaBlock` with block parameters / phi nodes, `SsaValue` with explicit `i32`/`i64`/`u64`/`u8`/`f32`/`f64`/`bool`/`ptr` types, explicit terminators `br`/`cond_br`/`ret`/`trap`), a dominance/type verifier, text printer/serializer, and a translator between PSIR and `SsaModule` so the new IR can be validated incrementally against existing programs.
  - acceptance:
    - `SsaModule` verifier enforces dominance, block-parameter arity/type matching, and well-typed operands on every instruction
    - existing compile-run/IR test corpus round-trips cleanly through `SsaModule` verification
    - full release gate green
  - stop_rule: `SsaModule` types, verifier, printer, and PSIR bridge only; optimizer and backend cutover are `TODO-6861` and `TODO-6862`.

- [~] TODO-6861: Port IR optimizer passes onto typed SSA IR and delete on-demand `IrCfg` stack-depth reconstruction
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6860
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Port the IR optimization pipeline (`const-fold`, `cfg-simplify`, `peephole`, `dead-store`, `copy-prop`, `local-sroa`, `loop-rotate`, `if-convert`, and `IrInliner`) to run natively on `SsaModule` instead of reconstructing basic blocks and operand-stack depths on flat PSIR bytecode via `IrCfg`. Retire the stack-bytecode versions of those passes once differential optimization checks pass.
  - acceptance:
    - `scripts/differential_opt_check.py` and all optimizer unit tests pass on `SsaModule` passes
    - on-demand `IrCfg` stack-depth reconstruction is removed from the optimizer pipeline
    - benchmark suite shows equal or better code quality and compile time; full release gate green
  - stop_rule: optimizer pass migration to `SsaModule` only; backend lowering cutover is `TODO-6862`.

- [~] TODO-6862: Lower typed SSA IR directly to VM, `optcpp`, Wasm, and native regalloc (retiring `IrVirtualRegister` and wrap opcodes)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6861
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Connect `SsaModule` directly to `IrToOptCppEmitter`, `WasmEmitter`, native ARM64/x86_64 register allocation, and a thin SSA-to-VM-bytecode emitter (keeping the VM's fast stack/register execution format as a backend target rather than the compiler's middle-end IR). Delete the separate `IrVirtualRegister` layer (`src/ir/IrVirtualRegister*.cpp`) and eliminate explicit `SextI32`/`ZextU8` wrap opcodes in favor of typed SSA operations.
  - acceptance:
    - all backends emit directly from `SsaModule` and pass the full backend parity and program matrix suites
    - `src/ir/IrVirtualRegister*.cpp` is deleted
    - full release gate green
  - stop_rule: backend cutover to `SsaModule` and deletion of `IrVirtualRegister` only.

- [~] TODO-6866: Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Pure numeric semantics (`IrPureSemantics.h`) are currently re-implemented independently in `VmFastKernel.cpp`, `IrToOptCppEmitter.cpp`, ARM64 stack + regalloc, x86_64 stack + regalloc, and `WasmEmitter.cpp`, causing recurring drift (wrapping arithmetic, `INT64_MIN / -1`, div-by-zero traps, float-to-int saturation/NaN). Route `VmFastKernel` directly through `IrPureSemantics.h` helpers, add a single exhaustive edge-case conformance test matrix covering every backend, and collapse/retire duplicated native stack-template arithmetic/conversion helpers where the regalloc emitter already covers the opcodes (coordinating with `TODO-6051` and `TODO-6059`).
  - acceptance:
    - `VmFastKernel` calls `IrPureSemantics.h` helpers instead of duplicating numeric logic
    - exhaustive numeric edge-case matrix (`INT64_MIN / -1`, `x / 0`, `NaN`/`Inf`/negative/overflow float-to-int, `i32`/`u8` wrap) runs across VM, `optcpp`, Wasm, and native backends
    - duplicated stack-template emission code in `src/native_emitter/` is reduced cleanly; full release gate green
  - stop_rule: numeric semantics unification and native stack-template deduplication only.

- [~] TODO-6867: Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - scope: `src/native_emitter/NativeEmitterInternalsArm64*` hand-assembles a separate raw-pointer pooled allocator in machine code with Darwin-hardcoded `pthread_mutex_t`/`pthread_cond_t` signatures (`0x32AAABA7`/`0x3CB0B1BB`, `NativeEmitterInternalsArm64Encodings.h:158-159`) and `MRS TPIDRRO_EL0` TLS, diverging from the shared `VmHeapArenas` / `VmHeapCore` memory model used by VM, JIT, and `optcpp`. Extract a small C-ABI runtime library (`libprimestruct_rt`) exposing allocation/free/realloc/text/sync primitives backed by the shared heap implementation and have native ARM64 (and x86_64) emit calls into it instead of hand-assembling OS-specific allocator/mutex internals.
  - acceptance:
    - ARM64 native executables link against the shared runtime ABI for heap/text/sync operations with no hardcoded Darwin pthread struct signatures in machine code
    - native threading, heap, and benchmark suites pass with no regression beyond budget
    - full release gate green
  - stop_rule: shared C-ABI runtime extraction and ARM64 native cutover only.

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
    - `scripts/check_spec_docs.py` and `./scripts/compile.sh --release` pass cleanly
  - stop_rule: directory relocation and path updates only; no app or compiler behavior changes.

- [ ] TODO-6872: Reorganize flat `docs/` into Diátaxis categories (`spec/`, `guides/`, `architecture/`, `roadmap/`)
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 1 (docs organization)
  - parallel_track: repo-architecture
  - scope: `docs/` currently contains 61 flat markdown/TSV files mixing normative specs, contributor guides, design plans, historical inventories, and task tracking. Organize `docs/` into `docs/spec/` (existing normative spec), `docs/guides/` (`CodeExamples.md`, `Embedding.md`, `Coding_Guidelines.md`, `TestWatchdog.md`, etc.), `docs/architecture/` (ADRs and active design plans), and `docs/roadmap/` (`todo.md`, `todo_finished.md`, `todo_archive/`, `todo_log.md`, `failing_tests.md`, inventories/TSVs), keeping `docs/PrimeStruct.md` as the top-level doc index. Update `scripts/check_spec_docs.py`, `scripts/check_todo_references.py`, `scripts/archive_todo_finished.py`, `scripts/check_failing_tests_doc.py`, `AGENTS.md`, and cross-doc links. Coordinates with `TODO-6869` for `Hsk1*` docs.
  - acceptance:
    - top-level `docs/` contains only the index (`PrimeStruct.md`) and the four category directories (`spec/`, `guides/`, `architecture/`, `roadmap/`)
    - `scripts/check_spec_docs.py`, `scripts/check_todo_references.py`, `scripts/check_failing_tests_doc.py`, and `scripts/archive_todo_finished.py` pass with updated paths
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: documentation reorganization and link/tooling path updates only; no semantic spec edits.

- [ ] TODO-6873: Categorize `scripts/` into `dev/`, `checks/`, `packaging/`, `demos/`, and `codegen/` with root compatibility entrypoints
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 1 (scripts organization)
  - parallel_track: repo-architecture
  - scope: `scripts/` currently has 94 flat files mixing human dev entrypoints, 30+ CI architecture checks, app bundlers, demo runners, and code generators. Group scripts into `scripts/dev/` (`benchmark.sh`, `code_coverage.sh`, `lines_of_code.sh`, `test_count.sh`, etc.), `scripts/checks/` (all `check_*.py` and their allowlists/waivers), `scripts/packaging/` (`bundle_macos_app.sh`, `build_ios_embed.sh`, `make_app_icon.py`, etc.), `scripts/demos/` (`run_*_spinning_cube*.sh`, `run_canonical_*.sh`), and `scripts/codegen/` (`generate_*.py`). Keep `./scripts/compile.sh` at its existing path and contract per `AGENTS.md`, and update all CMake, CTest, `tests/scripts/`, CI, and doc references. Coordinates with `TODO-6868` and `TODO-6869`.
  - acceptance:
    - `scripts/` is organized into `dev/`, `checks/`, `packaging/`, `demos/`, `codegen/`, and `refactor/` with `./scripts/compile.sh` preserved unchanged in contract
    - all script self-tests under `tests/scripts/` and all CTest script checks pass
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: script categorization and caller path updates only; no changes to check thresholds or build behavior.

- [ ] TODO-6874: Replace hand-maintained `PrimeStructManaged*Suites.cmake` shard ranges with automated test-shard generation
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 2 (build & test ergonomics)
  - parallel_track: repo-architecture
  - scope: Nine `cmake/PrimeStructManaged*Suites.cmake` files manually track `TOTAL_CASES` and `RANGE_LAST` shard bounds, causing registration churn every time a test case is added or removed. Replace manual shard range math with a deterministic shard generator (or CMake-time/script-synced manifest driven by doctest `--list-test-cases`) so adding or removing a `TEST_CASE` no longer requires hand-editing shard tables, while preserving parallel CTest balance and `check_test_registration.py` guarantees.
  - acceptance:
    - manual `TOTAL_CASES`/`RANGE_LAST` edits are no longer required across `cmake/PrimeStructManaged*Suites.cmake`
    - `scripts/check_test_registration.py` and `PrimeStruct_test_inventory` pass with zero dropped or duplicated cases
    - `./scripts/compile.sh --release` passes with no wall-time regression
  - stop_rule: test-shard registration automation only; no changes to test assertions.

- [ ] TODO-6875: Firewall public vs. private headers by moving 78 internal `include/primec/ir_lowerer/` headers into `src/ir_lowerer/` and `include/primec/testing/` into `tests/support/`
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (header firewall)
  - parallel_track: repo-architecture
  - scope: `include/primec/ir_lowerer/` currently exposes 78 private lowering headers in the public include root, and `include/primec/testing/` exposes 17 test-only headers alongside production APIs. Move internal lowering headers beside their `.cpp` files under `src/ir_lowerer/` (keeping only genuine cross-component entrypoints like `IrLowerer.h` public), move `include/primec/testing/` into `tests/support/`, and enforce `PRIVATE` include directories in CMake so downstream libraries cannot include private headers.
  - acceptance:
    - `include/primec/ir_lowerer/` contains only public lowerer entrypoints (or `IrLowerer.h` lives under `include/primec/ir/`) and `include/primec/testing/` is relocated to `tests/support/`
    - `scripts/check_include_layers.py` passes with a smaller or empty allowlist
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: header relocation and CMake `PUBLIC`/`PRIVATE` include-dir tightening only; no functional compiler changes.

- [ ] TODO-6876: Unify top-level `compiler/` and `runtime/` component topology (`compiler/{support,syntax,sema,ir,backends,driver,bin}` and `runtime/{vm,embed,ui}`)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6875
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (component monorepo)
  - parallel_track: repo-architecture
  - scope: Consolidate scattered sibling directories into self-contained component directories, each owning its own `CMakeLists.txt`, `include/` (public API), and `src/` (implementation + private headers): group `text_filter`, `parser`, `ast`, and `frontend` under `compiler/syntax/`; group `backend`, `native_emitter`, and `wasm_emitter` under `compiler/backends/{registry,cpp,opt_cpp,glsl,native,wasm}/`; group `support`, `semantics`, `ir` + `ir_lowerer`, `pipeline`, and `bin/main.cpp` under `compiler/`; and group `runtime` (+ `primevm_main.cpp`), `embed`, and `ui` (+ `native_ui_headless_runner`) under `runtime/{vm,embed,ui}/`. Shrink root `CMakeLists.txt` to top-level options and `add_subdirectory()` orchestration. Preserve history with `git mv`.
  - acceptance:
    - all compiler and runtime targets build from their self-contained `compiler/*` and `runtime/*` subdirectories
    - root `CMakeLists.txt` is <= 200 lines
    - all existing library/executable target names and install exports remain intact; `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory and CMake component reorganization via `git mv` only; no semantic or codegen changes.

- [ ] TODO-6877: Upgrade `check_include_layers.py` into a manifest-driven full-DAG architectural firewall (`architecture.toml`)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (architecture-as-code)
  - parallel_track: repo-architecture
  - scope: `scripts/check_include_layers.py` currently checks only a narrow subset of boundaries (`include -> src`, `src -> tests`, `ir_lowerer -> semantics`, `tests -> src`). Define the complete component dependency DAG (`support -> syntax -> sema -> ir -> backends -> driver`, `ir -> runtime/vm`, etc.) in a single declarative `architecture.toml` manifest and upgrade `check_include_layers.py` to validate both `#include` edges and CMake `target_link_libraries` edges against it, with unit tests under `tests/scripts/`.
  - acceptance:
    - `architecture.toml` declares every `compiler/*` and `runtime/*` component and its allowed upstream dependencies
    - `check_include_layers.py` validates both `#include` and CMake link edges against `architecture.toml` and fails on any undeclared reverse or cross-layer dependency
    - script self-tests and `./scripts/compile.sh --release` pass cleanly
  - stop_rule: manifest and layer-checker enforcement only; no new compiler features.

- [ ] TODO-6878: Decompose the 394-file `sema` megadir into cohesive domain subdirectories
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 4 (megadir decomposition)
  - parallel_track: repo-architecture
  - scope: `src/semantics/` (relocated to `compiler/sema/src/` by `TODO-6876`) holds 394 flat files with zero subdirectories, relying on long filename prefixes for grouping. Subdivide it via `git mv` into cohesive domain directories (`core/`, `expr/`, `inference/`, `statements/`, `monomorph/`, `reflection/`, `effects/`, `product/`), updating `compiler/sema/CMakeLists.txt`, internal includes, and `check_source_file_sizes.py` / `check_include_layers.py` paths.
  - acceptance:
    - zero flat `.cpp` sprawl remains at the root of `compiler/sema/src/`; every file belongs to a named domain subdirectory
    - `git log --follow` preserves history via `git mv`
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory subdivision via `git mv` and build/include path updates only; no validator logic changes.

- [ ] TODO-6879: Decompose the 222-file `ir_lowerer` megadir into cohesive domain subdirectories
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 4 (megadir decomposition)
  - parallel_track: repo-architecture
  - scope: `src/ir_lowerer/` (relocated to `compiler/ir/lowerer/` by `TODO-6876`) holds 222 flat files with zero subdirectories. Subdivide it via `git mv` into cohesive domain directories (`core/`, `expr/`, `calls/`, `types/`, `flow/`), updating `compiler/ir/CMakeLists.txt`, internal includes, and guardrail paths.
  - acceptance:
    - zero flat `.cpp` sprawl remains at the root of `compiler/ir/lowerer/`; every file belongs to a named domain subdirectory
    - `git log --follow` preserves history via `git mv`
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory subdivision via `git mv` and build/include path updates only; no lowering logic changes.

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

Dated investigation history for this task goes in `docs/todo_log.md` under
a matching `## TODO-<id>` heading, not inline here.

## Open Tasks

### Queue Summary

Generated from each task block's own `status`/`parallel_track` fields -
re-derive after editing any block rather than hand-editing this table out
of sync with them.

| ID | Title | Status | Track |
| --- | --- | --- | --- |
| TODO-6389 | Each document window draws its own copy of the box view | ready | dev-box-view |
| TODO-6396 | A display click or resize on the AppKit backend names the window of the last display made | ready | dev-box-view |
| TODO-6390 | A snapshot run's picture costs 23 to 35 MB of the process's peak footprint | ready | editor-memory |
| TODO-6377 | The snapshot says which function and instruction allocated each heap block | ready | dev-vm-ownership |
| TODO-6340 | The VM inspector v1 is part of development mode | ready | dev-vm-inspector |
| TODO-6365 | `ps_ui_open_panel` shows a real panel in a snapshot run that gives no answer | ready | ui-panel-snapshot |
| TODO-6359 | The HTTPS benchmark numbers are repeated on an idle machine | ready | https-bench |
| TODO-6367 | One real Let's Encrypt staging certificate is obtained and renewed on a public machine | ready | https-acme |
| TODO-6393 | The first ctest abort of TODO-6380 (49 results, then `Errors while running CTest`) is still unexplained | deferred | test-stability |
| TODO-5752 | x86_64 native and the Linux JIT take the address ABI of real calls | deferred | native-real-calls |
| TODO-6438 | Audio playback and a microphone so listening and speech evidence can leave pending | deferred | hsk1-tutor |
| TODO-6446 | Listening items play Mandarin through the browser's speech synthesis | deferred | hsk1-tutor |
| TODO-6563 | A native speaker reads word groups 1 to 5 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6716 | A native speaker reads word groups 6 to 29 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6888 | A native speaker reads the contrast pairs, usage notes and templates of 2026-12-07 | deferred | hsk1-tutor |
| TODO-7018 | The StepByStep build and route CTest entries add about 700 s to a loaded gate | blocked | hsk1-tutor |
| TODO-6612 | The sentence tags were derived by rules and have not been read by a person | deferred | hsk1-tutor |
| TODO-6427 | A program with a large constant table emits megabytes of C++ and compiles for minutes | ready | emit-size |
| TODO-7151 | The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines | ready | emit-size |
| TODO-7160 | `readTextInto`, `writeText` and `makeDirectories` do not run in a program compiled with the native backend or optexe | ready | emit-size |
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
| TODO-6082 | `borrowed binding: v (root: v, sink: v)` names the sink | deferred | diagnostics-borrow-sink |
| TODO-6085 | The semantics validator uses the shared demangle helper | blocked | diagnostics-demangle-semantics |
| TODO-6067 | x86_64 native emits FMA3 `vfmadd231sd` and `vfmadd231ss` | deferred | stdlib-math-fma |
| TODO-5545 | Record the macOS AppKit manual smoke checklist | deferred | native-ui-macos-manual |
| TODO-6019 | PrimeScroll built by `make.prime` starts as fast as the script's, measured by a person | ready | build-dogfood |
| TODO-5932 | Libraries carry back-end code | deferred | lib-backend |
| TODO-6276 | `optexe` libraries carry a C++ unit | deferred | lib-backend |
| TODO-6277 | Native libraries are object files joined by a linker | deferred | lib-backend |
| TODO-6306 | Ending and reusing a native string arena costs two system calls | deferred | native-arena-stale-text |
| TODO-6318 | x86_64 native and the JIT emit `CallIndirect` | ready | lib-shapes-backends |
| TODO-6315 | The expansion of indirect calls is deleted | blocked | lib-shapes-backends |
| TODO-5987 | The lowerer's include-only fragments become components | ready | lowerer-fragments |
| TODO-5973 | SoA rewrite passes share one context and one walker | ready | reuse-soa-rewrites |
| TODO-5976 | The semantic product publishes parsed types, and the lowerer stops re-parsing type text | deferred | reuse-type-model |
| TODO-5977 | Semantics diagnostics go through one builder | deferred | reuse-diagnostic-builder |
| TODO-6859 | Switch `IrLowerer` to consume `HirModule` and delete duplicated AST type/method/template re-inference helpers | ready | gemini-audit |
| TODO-6860 | Define typed SSA/CFG IR (`SsaModule`, blocks/phis, explicit value types) and verifier | ready | gemini-audit |
| TODO-6861 | Port IR optimizer passes onto typed SSA IR and delete on-demand `IrCfg` stack-depth reconstruction | blocked | gemini-audit |
| TODO-6862 | Lower typed SSA IR directly to VM, `optcpp`, Wasm, and native regalloc (retiring `IrVirtualRegister` and wrap opcodes) | blocked | gemini-audit |
| TODO-6866 | Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths | ready | gemini-audit |
| TODO-6867 | Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI | ready | gemini-audit |
| TODO-6871 | Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/` | ready | repo-architecture |
| TODO-6872 | Reorganize flat `docs/` into Diátaxis categories (`spec/`, `guides/`, `architecture/`, `roadmap/`) | ready | repo-architecture |
| TODO-6873 | Categorize `scripts/` into `dev/`, `checks/`, `packaging/`, `demos/`, and `codegen/` with root compatibility entrypoints | ready | repo-architecture |
| TODO-6874 | Replace hand-maintained `PrimeStructManaged*Suites.cmake` shard ranges with automated test-shard generation | ready | repo-architecture |
| TODO-6875 | Firewall public vs. private headers by moving 78 internal `include/primec/ir_lowerer/` headers into `src/ir_lowerer/` and `include/primec/testing/` into `tests/support/` | ready | repo-architecture |
| TODO-6876 | Unify top-level `compiler/` and `runtime/` component topology (`compiler/{support,syntax,sema,ir,backends,driver,bin}` and `runtime/{vm,embed,ui}`) | blocked | repo-architecture |
| TODO-6877 | Upgrade `check_include_layers.py` into a manifest-driven full-DAG architectural firewall (`architecture.toml`) | blocked | repo-architecture |
| TODO-6878 | Decompose the 394-file `sema` megadir into cohesive domain subdirectories | blocked | repo-architecture |
| TODO-6879 | Decompose the 222-file `ir_lowerer` megadir into cohesive domain subdirectories | blocked | repo-architecture |
| TODO-7064 | `File<Mode>(path)` in a template instance in the `/File` namespace is not lowered | ready | file-surface |
| TODO-7065 | Opening a `File` with `/std/result` imported fails on the VM | ready | file-surface |
| TODO-7127 | Outlines are compared into change classes | blocked | dev-ide-7 |
| TODO-7128 | The change lens compares against a base outline | blocked | dev-ide-7 |
| TODO-7129 | `--dump-stage` can be limited to one definition path | blocked | dev-ide-8 |
| TODO-7130 | The editor shows the lowered form of the leaf under the cursor | blocked | dev-ide-8 |
| TODO-7131 | The raise lint reports literal suffixes and canonical operator calls with a safe fix | blocked | dev-ide-9 |
| TODO-7132 | The raise lint covers indexing, control flow, call spelling, binding types and template arguments | blocked | dev-ide-9 |
| TODO-7133 | The outline counts raisable constructs and the level lens colors boxes by them | blocked | dev-ide-9 |
| TODO-7134 | `[test]` marks a definition as a test and `primec --test` runs the tests on the VM | blocked | dev-ide-10 |
| TODO-7135 | A test run counts instruction hits per definition | blocked | dev-ide-10 |
| TODO-7136 | The outline merges coverage and the coverage lens shows the tests that reach a box | blocked | dev-ide-10 |
| TODO-7137 | `ensure(...)` is the postcondition form next to `require(...)` and is checked at run time | blocked | dev-ide-11 |
| TODO-7138 | The trust lens colors boxes up to Contracted | blocked | dev-ide-11 |
| TODO-7139 | The review queue lists impure, unreviewed boxes with trust None or Tested | blocked | dev-ide-11 |
| TODO-7140 | A formatter writes one canonical surface spelling | blocked | dev-ide-12 |
| TODO-7141 | The formatter reports through diagnostics and the editor can format a document | blocked | dev-ide-12 |

### Ready Now

- TODO-5603 (startup): the real-launch baseline, measured by a person
- TODO-6871 (repo-architecture): Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/`
- TODO-7151 (emit-size): The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines

### Immediate Next 10

1. TODO-5603
2. TODO-6871
3. TODO-7151

### Priority Lanes

- HTTPS (docs/WebAppsPlan.md, HTTPS; decided 2026-12-01: OpenSSL 3, ACME from the first version): TODO-6343 (TLS server sockets) and TODO-6346 (JSON parser) landed; TODO-6344 (HTTPS in `serve`) landed; TODO-6345 (TLS client and HTTPS client) landed; TODO-6359 (idle-machine HTTPS benchmark) is ready outside Ready Now; TODO-6347 (ACME manager) landed; TODO-6348 (example, `todo_web` with a domain) landed; TODO-6391 (two modules' `Writer` clash) is split: the user-side diagnostic is pinned, TODO-6938 (a stdlib module's `Writer` means its own import) and TODO-6939 (drop the full-path workaround) landed; TODO-6368 (bad-nonce test) landed; TODO-6367 (a person checks one real staging certificate) is ready outside Ready Now
- Development mode of the editor, first (docs/AiWorkflowPlan.md, docs/VmInspectorPlan.md; decided 2026-12-01: a mode of the text editor shown only for an opened PrimeStruct project, drawn with native UI components, Metal only for complicated graphics): TODO-6333 (outline) landed; TODO-6336 (display description) landed; TODO-6334 (folder ABI) landed; TODO-6341 (Open Folder with a file tree) landed; TODO-6338 (VM snapshot) landed; TODO-6371 (the lowerer names locals) landed; TODO-6373 (named parameters of an inlined call, hidden address slot of a struct local) landed; TODO-6339 (heap owners and types) landed; TODO-6372 (compiled-program snapshot goldens) landed; TODO-6335 (a project folder turns on the mode) landed; TODO-6377 (allocation table), TODO-6382 (outline rebuild process) landed, TODO-6337 (box view v1) and TODO-6388 (the box view follows the width of its area) landed, TODO-6340 (inspector v1)
- Editor memory (markdown preview; asked 2026-12-02): TODO-6385 (memory report with the web process) landed; TODO-6386 (preview updates in place) landed; TODO-6387 (fixed cost of a markdown window) landed with the cost recorded as AppKit's own; TODO-6390 (the snapshot picture's own memory) is ready outside Ready Now
- Startup, first (docs/NativeUiPlan.md section 1, "Where a launch goes"): TODO-5603, TODO-5821
- Native PrimeScroll, direct native backend (docs/NativeUiPlan.md): deferred TODO-6306 (the cost of protecting arena regions)
- Native UI (docs/NativeUiPlan.md): bytecode size (TODO-6233 benchmark, TODO-6240 VM target and TODO-6232 source units landed; TODO-5536 closed 2026-11-30); ready outside Ready Now  (the inline report) (the backend contract test) (shortcut parsing); deferred TODO-5533 (Windows and Linux backends, platform scope to decide)
- Effects (docs/spec/language-core.md, Effects): option B (an unannotated callee declares the default set) landed with `effects(none)`, the annotated stdlib and the call-site rule; TODO-6231 (inference, analysis only) landed
- Build system (docs/BuildSystemPlan.md; after the startup lane): TODO-6019
- Modules and libraries (docs/ModulesAndLibrariesPlan.md; after the startup lane): TODO-5933 (`ScriptEngine::addLibrary`) and TODO-6216 (the source-hash compiler build id) landed; TODO-6218 (a link merges only the functions the program reaches) landed; TODO-6217 (`Script::libraries()` and the records in the bytecode) landed; deferred TODO-6219 (the check of the records at load, the options wait for the owner); TODO-6032 (`string` and `Pointer<T>` results) landed; deferred TODO-5932 (back-end code in libraries:  measured the library part of `/std/http` at 0.55 to 0.6 s, under the owner's 1 s trigger, so B does not pay yet; TODO-6276 `optexe` unit and TODO-6277 native stay deferred), TODO-6173 (a borrowed sum parameter, refused as a library root with its rule named) landed, TODO-6213 (the named refusal of sum, `Result` and error struct results) landed, TODO-6222 (a public `[sum]` in the interface and a sum result, option A) landed, TODO-6214 (`vector<T>` results), TODO-6215 (collections-root rule for library roots) and TODO-6223 (packed `Result` and error struct results) landed
- Backend parity:  (Wasm control-flow pattern of two file programs) (Wasm `PrintArgv` fault text); deferred TODO-6182 (Wasm file open errors) (Wasm string heap, byte operations, literals, arguments and `LoadStringLength` landed), TODO-6180 and TODO-6331 (Wasm formatting and parsing of floats) landed, TODO-6059, TODO-6051, TODO-6142 (Linux recursion depths) (Wasm concurrency)
- Frontend and diagnostics (split from TODO-5520): deferred TODO-6082, TODO-6085 (a different receiver text in worker query facts), TODO-6207 (the bare `push` on a stdlib `Vector` has no position)
- Fused `fma` (IR opcodes `FmaF32` and `FmaF64`, done on the VM, the C++ emitters, arm64 native and GLSL): deferred TODO-6067 (x86_64 native FMA3, needs an x86_64 machine) (Wasm exact emulation)
- macOS support: TODO-5545 (needs macOS)
- Optimizing backends (docs/OptimizingBackendsPlan.md): flags ; IR dump ; benchmarks ; test matrix; VM speed ; passes ; real calls TODO-5752
- Multithreading (docs/MultithreadingPrototype.md, Threads For Real; docs/WebAppsPlan.md, Concurrency; after the startup lane): TODO-5872; sessions:  (`Request.cookie`) (`setCookie`) (`randomHex`); TODO-5806 (sessions, option A) is done in TODO-6374 (store with expiry), TODO-6375 (handler API) and TODO-6376 (`todo_web` visit counter and docs); TODO-6400 (a cap on the store) is done
- Code reuse (docs/CodeReusePlan.md; two at a time under rule 18): TODO-5973; deferred TODO-5976, TODO-5977
- Lifecycle slots (outside Ready Now): the slots of `map` and `soa` values (`Mutex<map<K, V>>`) landed; found with them and ready: TODO-6349 (a `soa<T>` local leaks its column), TODO-6350 (`count` of a `Reference<soa<T>>`), TODO-6351 (a `Reference<soa<T>>` parameter's identity), TODO-6352 (`.at` on a borrowed map), TODO-6353 (`contains` in a condition), TODO-6354 (`.at` on a taken map)
- Gemini independent audit (`parallel_track: gemini-audit`, claimed by `gemini-audit`): memory safety/UB (TODO-6836..TODO-6839 landed), semantics/effects/borrow soundness (TODO-6840..TODO-6845 landed), IR/optimizer/native correctness (TODO-6846..TODO-6850 landed), frontend/lexer/import/text-filter bugs and TokenTree pipeline (TODO-6851..TODO-6854 landed), C++ backend consolidation and explicit arena cleanup (TODO-6855, TODO-6856 landed), AppKit unit split (`TODO-6865` landed), CMake modularization and scratch cleanup (`TODO-6868` landed), HSK1 doc/script isolation (`TODO-6869` landed), compact `Expr` + `SymbolId`/`TypeId` (`TODO-6857` landed), typed HIR boundary (`TODO-6858` landed, `TODO-6859` ready next), and remaining architectural consolidation (TODO-6860..6862 typed SSA/CFG IR, TODO-6863..TODO-6864 landed, TODO-6866..6867 unified backend semantics and shared native runtime ABI). Overlapping pre-existing items remain on their original tracks (TODO-6411 landed): TODO-6051, TODO-6059, TODO-5976, TODO-5987.
- Repository architecture moonshot (`parallel_track: repo-architecture`): Phase 0 hygiene (`TODO-6870` landed), Phase 1 domain decoupling and docs/scripts organization (`TODO-6871` in Ready Now; `TODO-6872`, `TODO-6873` ready outside Ready Now), Phase 2 automated test-shard registration (`TODO-6874` ready outside Ready Now), Phase 3 public/private header firewall and unified `compiler/` + `runtime/` topology (`TODO-6875` ready outside Ready Now, `TODO-6876` blocked on `TODO-6875`, `TODO-6877` full-DAG `architecture.toml` firewall blocked on `TODO-6876`), and Phase 4 megadir decomposition (`TODO-6878` `sema` and `TODO-6879` `ir_lowerer`, both blocked on `TODO-6876`).
- IDE slices 5 to 12 of docs/AiWorkflowPlan.md, section 9 (filed 2026-12-09; each leaf is `blocked` on its predecessor, in slice order): slice 5 TODO-7120 (canonical hashes, in Ready Now), TODO-7121 (lens selector and structure lens), TODO-7122 (project metadata), TODO-7123 (Reviewed mark, stale summaries); slice 6 TODO-7124 (purity in the outline), TODO-7125 (purity lens), TODO-7126 (`[pure]`); slice 7 TODO-7127 (change classes), TODO-7128 (change lens); slice 8 TODO-7129 (`--dump-definition`), TODO-7130 (lowered pane); slice 9 TODO-7131 and TODO-7132 (raise lint), TODO-7133 (level lens, fix all); slice 10 TODO-7134 (`[test]`), TODO-7135 (coverage counts), TODO-7136 (coverage lens); slice 11 TODO-7137 (`ensure`), TODO-7138 (trust lens), TODO-7139 (review queue); slice 12 TODO-7140 (formatter), TODO-7141 (format diagnostics, editor action). Slice 13 has no leaves. Decisions needed: TODO-7123 (who computes `stale`), TODO-7126 (namespace transforms), TODO-7128 (the base besides the last commit), TODO-7137 (a contract change is breaking), TODO-7140 (comments)
- HSK 1 tutor — text/non-audio quality first (`parallel_track: hsk1-tutor`, before AI audio and video): content & curriculum depth (`TODO-6950`, `TODO-6951` multi-turn roleplay for 15 tasks; `TODO-6952` imageFillers/templates/difficulty-4/item leaks; `TODO-6953` pragmatics & confusables; `TODO-6964` real-world reading artifacts; `TODO-6965` 246 recognition characters & component drills; `TODO-6966` assessment SC3/SC4, early-group bands & Level 5 rubric check), interactive text UX (`TODO-6954` stroke tracing; `TODO-6955` interactive pinyin chart; `TODO-6956` first-visit onboarding; `TODO-6957` tutor rhythm/Close/shortcuts/IME; `TODO-6958` story reader popover & multi-question feedback; `TODO-6959` `/words` & `/progress` redesign; `TODO-6967` passwordless cross-device sync code). Deferred until text is nailed / native review: `TODO-6438`, `TODO-6446`, `TODO-6563`, `TODO-6716`, `TODO-6888`, `TODO-6612`.

### Execution Queue

Run `ready` leaves in the order listed under Immediate Next 10: the leaves that fix leaks and lifecycle (TODO-5853) first. Ready outside Ready Now (the cap is eight): TODO-6019 (a person measures startup), TODO-6198 (a `Slice` built over any pointer), TODO-6234 (the inline report), TODO-6238 (the native UI contract test), TODO-6239 (shortcut parsing); the Wasm leaf found by the Wasm matrix config that is still ready: TODO-6141 (the heap; TODO-6124 tracks it) and TODO-6320 (the first of the three Wasm concurrency leaves of TODO-6128; TODO-6321 atomics and TODO-6322 locks and channels follow it). Decided 2026-11-20 by the owner; each block carries its `decision:` line. Lanes are independent except where a leaf names `blocked_on`; `Ready Now` is capped at eight.

Multithreading (docs/MultithreadingPrototype.md, Threads For Real), after the startup lane (TODO-5772 is done); not above them in Ready Now or Immediate Next 10. In this order (TODO-5792 and TODO-5835, VM tasks and their lowering, are done, and so are TODO-5793, byte-region checks without a map search, TODO-5794, `optexe` per-thread heap arenas, TODO-5795, `optexe` threads for `[spawn]`, `Atomic<i32>` and `Atomic<i64>` in `/std/sync`, TODO-5797, `Mutex<T>` with `locked(body)`, TODO-5846, `optexe` faults when every task waits, TODO-5798, bounded `Channel<T>`, TODO-5656, the atomic `SharedString` owner count, TODO-5802, `serveWorkers`, and TODO-5803, the apps on workers, measured, and the `SharedString` count inside the text block, are done): arm64 native is done: TODO-5799 (pthreads; TODO-5942, TODO-5943), TODO-5800 (per-thread heaps) and TODO-5801 (atomics, `Mutex`, `Channel`; TODO-5950, TODO-5951). TODO-5799 is done, and TODO-5893 (an unused `/std/tuple/*` import is reported as an unknown import path) is done too, and TODO-5894 (tuple destructuring and the destructured multi-wait inside a nested block are expanded; TODO-5849, each destructured multi-wait binding has its own result type, is done) is done too, and TODO-5847 (spawned calls with builtin `map<K, V>` or owned sum parameters or results run as tasks, done with TODO-5994, `wait(t).count()` of a stdlib `Vector` result waits twice, is done; TODO-5992, builtin `vector<T>` parameters and results, TODO-5993, the stdlib `Vector` and `Map` structs, TODO-5845, the same for `String`, struct and closure values, and TODO-5895, `copy` and `move` scalars and structs, are done) (TODO-5807, destructured multi-wait, TODO-5790, sendable spawn arguments, and TODO-5791, every `Function` sendable by construction, and TODO-5848, `return(wait(t))` of a `String` task result, are done). TODO-5804 (read-only handlers with `app.view` under `RwLock`, with the compile error for a view that writes its state) is done; TODO-5806 (sessions) is done; TODO-5805 (keep-alive) is done; TODO-5854 (a `Mutex` or `Atomic` handle keeps a copy of its first value; the unstored `ctor_only` field, on the construction-only field rule of TODO-5853) is done. Found with `Mutex` (TODO-5852, `wait(a, b)` of two `Task<void>`, is done) in the closures lane: TODO-5934 (a `Reference`-returning call read as a value yields its referent, found with TODO-5850), TODO-5850 (a `Reference`-returning call as a closure argument) and TODO-5851 (a `[ref]` closure written in a generic call) are done. Found with `Channel` and ready, in the Result and control flow lane: TODO-5855 (a method call on a `pick` payload of struct type), TODO-5856 (`pick` on a call result frees an owning payload), TODO-5857 (a `vector<T>` payload reads its count in a `pick` arm), TODO-5858 (`some<Vector<i32>>` of a fresh vector frees it), TODO-5859 (a `pick` expression yields a vector), TODO-5860 (moving a payload binding does not poison a later binding of the same name), TODO-5866 (a closure captures a `pick` payload binding), TODO-5877 (a field an arm of a `pick` expression yields is copied), TODO-5879 (a `pick` expression's result owns a value of its own), TODO-5880 (a payload moved out of a sum local leaves the local moved-from, and a payload of a borrowed sum cannot be moved or returned), TODO-5873 (a sum temporary passed as an argument is destroyed after the call), TODO-5874 (assigning to a `mut` sum local destroys the payload it held), TODO-5883 (assigning to a `mut` builtin vector local destroys what it held and copies a place), TODO-5876 (`return(pick(...))` of a vector and assignment from a `pick` expression), TODO-5875 (`count()` on a local declared `Vector<T>` lowers), TODO-5878 (a `[move name]` lambda capture compiles), TODO-5884 (assignment to a `mut` vector parameter and to an inferred vector-of-struct local keeps one owner), TODO-5882 (a vector of sums destroys the payloads of its elements), TODO-5885 (a vector temporary that is only read is destroyed), TODO-5889 (`a = move(b)` of a vector local takes the vector over), TODO-5890 (the arms of an assigned `pick` may open on the next line), TODO-5881 (a call takes a call to the same definition as its argument on the VM), TODO-5888 (an element of a vector temporary read as a struct or a `String`) and TODO-5887 (`remove_at` and `remove_swap` compile on a vector of sums) are done, and found with them: TODO-5886 (`push` on a local declared `Vector<T>` resolves) is done, and TODO-5978 (a `Vector<String>` leaks what `pop` and `clear` remove and faults after `remove_at`; its element reads by `at` and `[]`) is done, and found with it: TODO-5991 (a field read of a struct a call returns leaves the temporary's copy undestroyed) is done; TODO-5891 (a returned vector field or vector element of a local is a copy) and TODO-5892 (a block expression whose value is an owning local hands it over once) are done. Found with `serveWorkers` (TODO-5865, a `Function` local given positionally to a brace constructor, TODO-5864, a lambda in a generic definition naming its type parameters, and TODO-5935, a lambda parameter naming a struct of its namespace, are done): TODO-5862 (`serveWorkers` on the VM over a scripted net, done), and ready: TODO-5866 (a closure captures a `pick` payload binding). Found measuring the apps on workers (TODO-5803, done): TODO-5867 (a string heap that alternates between block sizes keeps its chunks) and TODO-5869 (1 worker as fast as `serve`; the 32 KB form reached 2.41x with 4 workers, not 2.5x) are done; TODO-5940 (a load generator that costs less per connection than the servers it measures, done: compiled, 1.4 us of user CPU per request, and the kernel's loopback setup is the ceiling; TODO-5871 found every server held to about 14,600 new connections a second by the generator and the kernel's loopback setup, which caps the form with 4 workers at 2.41x); TODO-5871 (that measurement), TODO-5872 (a byte of another thread's block is checked on a slow path, so the worker parses from a copy) and TODO-5870 (a VM program that uses tasks runs its string code on the fast kernel) are done; and in the Result and control flow lane TODO-5868 (a definition's `on_error` handler flows into nested blocks and a block-level `on_error` overrides it, so `serve(app)?` compiles in an `if` block of `main`) and TODO-5936 (a diagnostic in `main` of a program that imports `/std/http/server` reported a stdlib position, found with it) are done.

VM threads (docs/MultithreadingPrototype.md, VM Threads), after the startup lane: the VM gets a threads mode next to its deterministic scheduler. TODO-5896 (`--vm-threads`, a thread and a heap arena per task) and TODO-5897 (Atomic, Mutex and Channel on real primitives, with the deadlock fault) and TODO-5898 (reentrant and main-thread-only host functions) and TODO-5899 (`RunOptions::threads`, fault and cancel through the embed API) and TODO-5900 (the concurrent corpus repeated under `--vm-threads` and under ThreadSanitizer) and TODO-5901 (`--vm-record-sync` and `--vm-replay-sync`, the synchronization order of a threaded run replayed on the deterministic scheduler) landed; TODO-5904 (threads by default) is closed: the default stays the deterministic scheduler; TODO-6075 (a host call yields on it) is closed: it does not, a poller with workers needs `--vm-threads` with `Reentrant` host functions (docs/spec/vm-design.md, Tasks); TODO-5902 (each task on the fast kernel) landed. TODO-5903 (debug sessions run programs with tasks, the first prerequisite of docs/VmInspectorPlan.md) landed.

Build system (docs/BuildSystemPlan.md), after the startup lane: TODO-5906 (directory listing and file metadata, `/std/dir`) and TODO-5915 (incremental builds) landed. TODO-5907 (glob, `/std/glob`) and TODO-6009 (a changed glob listing re-runs a step) and TODO-5918 (staged builds, `Graph.run` and the `build_run` effect) landed; TODO-5916 (subprojects, `b.subproject`) and TODO-5917 (options, `b.option`) landed; TODO-5920 (PrimeScroll builds with `make.prime`) landed; TODO-5919 (function steps, `b.step`) landed; ready: TODO-6019 (person measures startup); and the modules and libraries lane, which splits static libraries (docs/ModulesAndLibrariesPlan.md): TODO-5922 (`primevm --link` merges two IR modules) landed; TODO-6031 (lowering marks string literal pushes, so a library's strings always relocate) landed; TODO-5923 (`--emit=interface`) landed; TODO-5924 (`--emit=lib`) landed; TODO-5925 (`--library` and the link in the pipeline) landed; TODO-5926 (generics and lifecycle helpers cross the library boundary) landed; TODO-5927 (namespace ownership) landed; TODO-5928 (`--emit-uses`) landed; TODO-5929 (symbol-level rebuilds) landed; TODO-5930 (the graph builds libraries and links them) landed; archived as low-value TODO-5931 (the stdlib as a library: measured slower, see docs/todo_finished.md), TODO-6097 (roots below `/std`, so several stdlib libraries link and an owned module is not spliced from the stdlib source; measured 17.8 percent on three modules, numbers in docs/todo_log.md) landed, TODO-6093 (the compiler build id is the linker UUID, with the full hash as the fallback; 5M instructions of a linked library over an empty `main`, numbers in docs/todo_log.md) landed, TODO-6123 (the build command and the script cache key read the compiler build id instead of hashing `primec`: 145.5M to 60.7M instructions of an up-to-date `primec build`, numbers in docs/todo_log.md) landed (the stdlib as a library was measured again after TODO-6092 and stays archived); deferred TODO-5932 (libraries that carry back-end code), TODO-5933 (the embed API loads a library), TODO-6032 (public functions of any shape in a library).

Code reuse (docs/CodeReusePlan.md, section 17 for how to work it): these leaves are `ready` outside `Ready Now` because they are worked by their own pair of agents under rule 18. Start with TODO-5959 (delete the AST C++ and GLSL emitters) and TODO-5960 (one implementation of the execution and definition intra-body diagnostics), which touch different files. Then, as each lands: TODO-5961 (one type-text parser, after TODO-5959), TODO-5962 (one builtin-name classifier, after TODO-5961), TODO-5964 (semantics key-value predicates, after TODO-5960), TODO-5966 (binding validation as rules, not phases) then TODO-5967 and TODO-5968 (the same for template rewrites and call validation). Independent and ready at any time: TODO-5963 (lowerer collection spellings), TODO-5965 (reflection AST builders), TODO-5969 (table-driven float math lowering), TODO-5970 and TODO-5971 (semantic-product fact plumbing), TODO-5972 (lowerer helpers copied per unit), TODO-5973 (SoA rewrite walker), TODO-5974 (shared string, hash, JSON and C-literal helpers), TODO-5975 (opcode categories in the opcode table). Each block's `notes` names the leaves it must not run alongside. Deferred: TODO-5976 (parsed types in the semantic product) and TODO-5977 (one diagnostics builder).

### Task Blocks

- [~] TODO-7127: Outlines are compared into change classes
  - claimed_by: lang-a (worktree-agent-a2e8d122b10645e49), 2026-12-09
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7126
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 7)
  - parallel_track: dev-ide-7
  - scope: Section 5.5: add to `stdlib/std/outline/` a comparison `changes(base, current)` over two outlines that classifies each definition, loudest to quietest: `contract_changed` (contracts are part of the signature; the class is only produced once TODO-7137 exists, and a fixture says so until then), `effects_changed` (declared or inferred effects), `signature_changed` (`hash.signature`), `body_changed` (`hash.body`), `reinstantiated` (a template instance whose template or argument types changed elsewhere), plus `added`, `removed` and `unchanged`. A respelling is `unchanged` by the hashes of TODO-7120. A namespace takes the loudest class of its children with the child named. Specify the result in docs/spec/stdlib-reference.md. This leaf does not run git and does not touch the editor.
  - acceptance:
    - VM tests over fixture outline pairs: a respelling gives `unchanged`; flipping an inferred type gives the class the hashes say; an effect added to a callee gives `effects_changed` for the callee and nothing louder than `reinstantiated` or `unchanged` for callers that did not change; added and removed definitions are listed
    - a namespace reports its loudest child
    - full release gate green
  - stop_rule: the comparison function and its spec; no base source, no lens.

- [~] TODO-7128: The change lens compares against a base outline
  - claimed_by: lang-a (worktree-agent-a2e8d122b10645e49), 2026-12-09
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7127
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 7)
  - parallel_track: dev-ide-7
  - scope: Add the change lens to `describe` (the lens selector of TODO-7121, one color per change class of TODO-7127, tooltip naming the definition) and make the editor obtain a base outline. The base is the last commit by default (section 5.5): the editor writes the committed tree of the project into the project's own `.ps/` scratch area (never outside the project) with `git` run through the process call of TODO-6382, then runs `primec --emit=outline` on it, or reads an outline cached there by commit hash; all of it through the background process, never at launch. A project that is not a git repository has no base and the lens says so. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - decision_needed: what the base is besides the last commit. Section 1 says "since the last AI turn or commit" but section 5.5 defines only the commit default; a snapshot per AI turn needs the owner to say what marks a turn. This leaf builds the commit base only.
  - acceptance:
    - headless editor tests with scripted process answers: the lens needs one base run per commit; a failing base run shows `no base` and keeps the other lenses; a project outside git shows `no base`
    - display snapshots of the change lens with one respelled and one edited definition
    - the lens on a real git project in a real window is checked by a person
    - full release gate green
  - stop_rule: the change lens against the last commit; no history picker.

- [ ] TODO-7129: `--dump-stage` can be limited to one definition path
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7128
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 8)
  - parallel_track: dev-ide-8
  - scope: Section 7: add `--dump-definition <path>` (check the name against the conventions in `src/pipeline/CliUsage.cpp`) that restricts `--dump-stage ast-semantic` and `ir-lowered` to the definition at that path (for IR, the function it lowers to); other stages refuse the flag with a named diagnostic until they are filtered. For a template, `--dump-instance <n>` selects one of the instances the outline lists (`instances`); without it the first instance is dumped and named. An unknown path is a diagnostic and exit code 2. Document it in docs/spec/integration-and-tooling.md and the usage text. Dump comparisons in tests wrap both sides in `primec::testing::stripDumpTimings`. The leaf uses no code of TODO-7128; it is blocked on it only to keep slice order and may be moved up by the owner.
  - acceptance:
    - tests: a one-definition dump of a three-definition fixture holds that definition and no other; a template instance is selectable; an unknown path is exit code 2 with the path named; other stages refuse the flag
    - help text lists the flag
    - full release gate green
  - stop_rule: the filter for `ast-semantic` and `ir-lowered`; no editor pane.

- [ ] TODO-7130: The editor shows the lowered form of the leaf under the cursor
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7129
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 8)
  - parallel_track: dev-ide-8
  - scope: Zoom on a leaf (section 4) gains the lowered form: a side pane or toggle in the development area shows `primec --dump-stage ir-lowered --dump-definition <path>` of the definition under the cursor or the selected leaf, produced through the process call of TODO-6382 off the event loop, replaced when the cursor moves to another definition and kept when a run fails. For a template a chooser lists the instances (`instances` in the outline). Inline inferred types are not in this leaf: they need per-expression spans (docs/spec/integration-and-tooling.md, source-map phase). UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - headless editor tests with scripted process answers: the pane asks for the definition at the cursor; a move to another definition replaces it; a failing run keeps the last text; a template shows an instance chooser
    - a launch without a project makes no process call
    - the pane in a real window is checked by a person
    - full release gate green
  - stop_rule: the lowered pane; no inferred-types view.

- [ ] TODO-7131: The raise lint reports literal suffixes and canonical operator calls with a safe fix
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7130
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Section 8: a construct is unnecessarily low-level when its surface spelling lowers to the identical canonical form. Add a lint pass (its own `.h/.cpp` unit, one small named rule per construct, run by one short function; see the file-size rule in AGENTS.md) that rewrites each candidate in the AST, canonicalizes both and compares through the hashes of TODO-7120, so every finding has an automatic fix by construction. First rules: `0i32`-style literal suffixes where the plain literal infers the same type, and canonical operator calls (`plus(a, b)` and the rest of the operator table in docs/CodeExamples.md) where the operator form lowers identically. Findings are warnings with a code, position and replacement text, delivered through `--emit-diagnostics`; `--lint=raise` switches them on (never on by default). Exemptions: explicit types on public signatures and fields (section 6.4) and files classed as bridge or substrate code in docs/CodeExamples.md, read from a checked list.
  - acceptance:
    - tests: each rule has a positive finding with the replacement and a negative case where the rewrite would change the lowering (a suffix that picks a different type is not reported); a bridge or substrate file is exempt; findings are sorted and deterministic
    - `--emit-diagnostics` JSON shows the code, position and replacement
    - stdlib and examples are not rewritten by this leaf
    - full release gate green
  - stop_rule: two rules and the delivery; no further rules, no fix-all, no lens.

- [ ] TODO-7132: The raise lint covers indexing, control flow, call spelling, binding types and template arguments
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7131
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Add the remaining rules of section 8 to the pass of TODO-7131, one named rule each: `at(values, i)` for `values[i]`, the canonical `if(...)` call and loop spellings for their sugar, method versus free call, a binding type that inference gives anyway, and template arguments that are inferred anyway. Each rule keeps the lower-both-and-compare guarantee and its negative case. A rule that cannot meet it without per-expression spans is left out and gets its own TODO leaf with a repro.
  - acceptance:
    - a positive and a negative test per rule; the exemptions of TODO-7131 hold
    - every replacement lowers to the canonical form of the original; a run over the `examples/` corpus checks it and records counts in docs/todo_log.md
    - full release gate green
  - stop_rule: the rules; no fix-all and no lens.

- [ ] TODO-7133: The outline counts raisable constructs and the level lens colors boxes by them
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7132
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Section 5.4: add `raisable` (count of raise-lint findings) and `low_level` (explicit canonical calls, `Pointer`, `unsafe` and hand-written template arguments that the lint does not call raisable but that deserve careful reading) to each outline definition, a namespace summing its children (section 3). The level lens on the selector of TODO-7121 colors by them with a tooltip naming the definition responsible. A `Fix all` action in the header report of an entered box applies the lint's replacements to that box's files through the editor's own edit path (undo works; a file with unsaved edits is refused), then the outline rebuilds. The lint runs only when the lens is chosen or `--lint=raise` is given, so a normal outline costs nothing more. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline and display snapshots with the counts; headless test: Fix all rewrites a fixture file as one undo step, refuses a tab with unsaved edits, and the next outline reports zero
    - the lens and Fix all in a real window are checked by a person
    - full release gate green
  - stop_rule: the counts, the lens and the fix-all action; no formatter.

- [ ] TODO-7134: `[test]` marks a definition as a test and `primec --test` runs the tests on the VM
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7133
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Sections 5.2 and 6.3: a `[test]` transform on a parameterless definition marks it as a test (checked transform, docs/spec/transforms.md; published in the semantic product and as `test: true` in the outline). `primec --test <program.prime>` compiles the program, runs every test of the program's own definitions (not the stdlib's) in sorted path order on the VM's deterministic scheduler, reports `pass` or `fail` with the fault text or the failed `require`, and exits non-zero on a failure. A test lowers to nothing in a normal compile or run. Assertion is the existing `require(...)` and faults; no new assertion library. Register the pass in `semanticValidationPassManifest()` with runner coverage if one is added.
  - acceptance:
    - tests: a passing test, a failing `require`, a fault, a test with parameters is a diagnostic, a program without tests says so and exits 0, tests are absent from a normal compile's IR, the stdlib's own `[test]` definitions are not run
    - output order and text are deterministic
    - full release gate green
  - stop_rule: the transform and `--test`; no coverage, no outline numbers.

- [ ] TODO-7135: A test run counts instruction hits per definition
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7134
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Section 5.2: measure instruction hit counts from the VM's per-instruction debug hooks (`VmDebugSession`) while `primec --test` runs, mapped to definitions through the source map, with no instrumentation pass and no cost for a run that does not ask. `primec --test --emit-coverage <file>` writes one deterministic JSON document with a `coverageVersion`: per definition the instructions reached and total, and the tests that reach it (a list, because a test can execute code without asserting anything about it). Specify it in docs/spec/integration-and-tooling.md. Measure the plain step's cost with the hook uninstalled and record it in docs/todo_log.md (it must not slow down; compare the per-step numbers of TODO-6338).
  - acceptance:
    - tests: a fixture with two tests that reach different definitions lists them; an unreached definition reports 0; the JSON is byte-identical across runs; a run without `--emit-coverage` installs no hook
    - the numbers of the plain step before and after are in docs/todo_log.md
    - full release gate green
  - stop_rule: the coverage document; no outline merge, no lens.

- [ ] TODO-7136: The outline merges coverage and the coverage lens shows the tests that reach a box
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7135
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Section 3 lists tests that reach a definition and instruction coverage as an optional input: `primec --emit=outline --coverage <file>` adds `coverage` (`{"reached": n, "total": n, "tests": [paths]}`) per definition, a namespace summing (section 3). Add the coverage lens to `describe` on the lens selector of TODO-7121 (color by share reached, tooltip naming the definition and its tests). The editor runs `primec --test --emit-coverage` through the process call of TODO-6382 on a `Run tests` action only, never at launch or on open. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline goldens with and without `--coverage`; display snapshot of the lens; headless editor test with scripted process answers: Run tests starts one run, a failing run keeps the old coverage and shows the failure
    - the lens in a real window is checked by a person
    - full release gate green
  - stop_rule: the coverage merge and the lens; no trust ladder.

- [ ] TODO-7137: `ensure(...)` is the postcondition form next to `require(...)` and is checked at run time
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7134
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Sections 5.3 and 6.3. `require<...>` and `require(...)` are the recorded precondition forms (docs/spec/type-resolution-graph.md); add `ensure(condition)` as a postcondition of the enclosing definition that may name the result (settle the spelling of the result binding against docs/spec/language-core.md and docs/CodeExamples.md before coding, and document it). A failed `ensure` is a runtime fault naming the definition and the condition text, on the VM and the optimized C++ emitters; a backend without support refuses it with a named diagnostic (docs/spec/backend-parity). Contracts are part of a definition's public signature, so they enter the signature hash of TODO-7120 and a contract change is `contract_changed` for TODO-7127. The outline gains `contracts` (`[{"kind": "require"|"ensure", "text": "..."}]`) and the box face shows them.
  - decision_needed: docs/AiWorkflowPlan.md section 10, "Whether a contract change is a breaking change for callers". This leaf puts contracts in the signature hash as the least surprising default; if the owner decides otherwise only the hash input changes.
  - acceptance:
    - parser, semantics and VM tests: a passing `ensure`, a failing one with the fault text, `ensure` naming the result, `ensure` outside a definition is a diagnostic
    - outline golden with `contracts`; a contract change changes `hash.signature`
    - the backend-parity note lists the refusals
    - full release gate green
  - stop_rule: `ensure`, the fault and the outline key; no trust lens, no static proof.

- [ ] TODO-7138: The trust lens colors boxes up to Contracted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7137
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Section 5.3: the outline gains `trust` per definition, the machine level: `none` (it compiles), `tested` (the coverage of TODO-7136 lists at least one test) or `contracted` (has `require` or `ensure`, checked at run time), with `reviewed` as a separate flag (the stored mark of TODO-7122 matches the current hash), because Reviewed is tracked next to the machine evidence, not instead of it: a box can be both tested and unreviewed. A namespace takes the lowest level (section 3). The trust lens on the selector of TODO-7121 colors by the machine level with a Reviewed mark and a tooltip naming the definition that lowers the namespace. `property_tested` and `proved` are not produced here. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline goldens for each level and for tested-but-unreviewed; display snapshots; headless editor test
    - the lens in a real window is checked by a person
    - full release gate green
  - stop_rule: the ladder up to Contracted and its lens; no property testing, no proof.

- [ ] TODO-7139: The review queue lists impure, unreviewed boxes with trust None or Tested
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7138
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Section 5.6: a combined filter, not a color: boxes that are not `pure` (TODO-7124), not reviewed (TODO-7122) and have machine trust `none` or `tested` (TODO-7138). `/std/outline` computes the list from the outline (sorted by path, each entry with the reasons it is listed) and the editor shows it as a list in the development area whose click enters the box. Marking a definition reviewed (TODO-7123) removes it on the next outline. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - VM test over fixture outlines for the filter; headless editor test: the list shows the entries, a click enters the box, Mark reviewed removes the entry
    - the list in a real window is checked by a person
    - full release gate green
  - stop_rule: the queue; no instructing the AI from a box (slice 13).

- [ ] TODO-7140: A formatter writes one canonical surface spelling
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7139
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 12)
  - parallel_track: dev-ide-12
  - scope: Section 8: one canonical surface spelling (transform placement, method or free call, spacing, the readable surface form of docs/CodeExamples.md) so diffs and reading are uniform whoever wrote the code. Settle the rules in docs/CodeExamples.md first (the style authority), then add `primec --format <file>` (prints) and `--format --write`, built on the parser and a source printer. The lexer drops comments today (section 2): see decision_needed. Formatting is idempotent and preserves the canonical hash of TODO-7120 (a test asserts both). Files classed as bridge or substrate code are formatted only when named. It reuses the rules of the raise lint (TODO-7131, TODO-7132) where the spellings overlap.
  - decision_needed: comments. The lexer drops them and section 6.2 chose `[summary]` over comments, so the owner decides whether the formatter refuses a file that has comments or the lexer retains them for the formatter. Until then the first version refuses such files with a named diagnostic.
  - acceptance:
    - tests: idempotence over the surface-code files of examples/ that docs/CodeExamples.md names, hash preservation, `--format` of invalid source is a diagnostic, a file with comments is handled as the decision below says
    - docs/CodeExamples.md lists the spelling rules
    - full release gate green
  - stop_rule: the printer, the flags and the rules; no editor integration, no format on save.

- [ ] TODO-7141: The formatter reports through diagnostics and the editor can format a document
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7140
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 12)
  - parallel_track: dev-ide-12
  - scope: Make unformatted code a finding: `--lint=format` reports a file that differs from its formatted form through `--emit-diagnostics` (one diagnostic with the replacement text, off by default) so an AI fixes it before a person reviews. In the editor add a `Format document` action in development mode that runs `primec --format` through the process call of TODO-6382 and replaces the text as one undo step; a failing format keeps the text and shows the diagnostic. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - tests: the lint reports a deliberately misformatted fixture once with the replacement; headless editor test: Format document is one undo step, a failed run changes nothing
    - the action in a real window is checked by a person
    - full release gate green
  - stop_rule: diagnostic delivery and one editor action; no format on save.

- [ ] TODO-6359: The HTTPS benchmark numbers are repeated on an idle machine
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/WebAppsPlan.md, HTTPS)
  - parallel_track: https-bench
  - scope: The HTTPS scenario of benchmarks/http (list page over TLS against plain HTTP) was measured on 2026-12-02 with a load average of 30 to 65 from other agents' builds, so the plain `serve` row (114 requests/s against 189 for one worker) is not trustworthy. Repeat `python3 benchmarks/http/run_http_benchmarks.py --build-dir build-release` alone on an idle machine (load average under 1 before each scenario) and replace the table in docs/WebAppsPlan.md (HTTPS); if the handshake dominates, say what share of a request it is.
  - acceptance:
    - the table in docs/WebAppsPlan.md has load averages under 1 and no plain-HTTP row that is slower than the same server with more work
  - repro: run the benchmark script on a busy machine; the plain `serve` list page row comes out slower than `1 worker`.
  - stop_rule: re-measure and record; no server changes.

- [ ] TODO-6367: One real Let's Encrypt staging certificate is obtained and renewed on a public machine
  - owner: person
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/WebAppsPlan.md, HTTPS)
  - parallel_track: https-acme
  - depends_on: TODO-6347 (landed)
  - scope: The ACME manager of TODO-6347 is tested against Pebble only. On a machine with a public DNS name and ports 80 and 443 reachable, run the ACME example of docs/spec/stdlib-reference.md (ACME) against the staging directory (the default), check that a certificate is issued and served (`openssl s_client -connect name:443 -servername name`), that a restart reuses the stored certificate, and that a renewal swaps it in (shorten the wait by moving the clock of `acme_renew_if_due` in a scratch program, or wait). Record the date, the directory, what was seen and any difference from Pebble in docs/todo_log.md.
  - acceptance:
    - a note in docs/todo_log.md under TODO-6347 with the result
  - stop_rule: one staging certificate; no production certificate, no load test.

- [ ] TODO-6365: `ps_ui_open_panel` shows a real panel in a snapshot run that gives no answer
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Native UI test hygiene (docs/NativeUiPlan.md section 9)
  - parallel_track: ui-panel-snapshot
  - scope: `ps_ui_save_panel` and `ps_ui_open_folder_panel` cancel at once in a snapshot run (`PRIMESTRUCT_UI_SNAPSHOT`) unless an environment variable answers them, but `ps_ui_open_panel` in `src/ui/appkit/NativeUiAppKit.mm` runs a real `NSOpenPanel` when `PRIMESTRUCT_UI_OPEN_PANEL` is unset, so a driver whose program reaches File > Open without the variable opens a modal panel and waits for a person. Make it cancel in a snapshot run, as the other two do.
  - repro: run an editor bundle with `PRIMESTRUCT_UI_SNAPSHOT=x.png` and `PRIMESTRUCT_UI_COMMANDS=<File > Open command>` and no `PRIMESTRUCT_UI_OPEN_PANEL`: a panel appears.
  - acceptance:
    - the open panel returns "" (cancelled) in a snapshot run without an answer, with a driver step that checks it without a window
    - full release gate green
  - stop_rule: the one guard and its test.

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

- [ ] TODO-6390: A snapshot run's picture costs 23 to 35 MB of the process's peak footprint
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Editor memory (markdown preview)
  - parallel_track: editor-memory
  - depends_on: none (TODO-6385 landed)
  - scope: Measured by TODO-6385 (native editor, `sample.loaded.app` against `sample.after_picture.app`): the picture adds 23 MB for the empty editor and 31 to 35 MB with a preview, so every `/usr/bin/time -l` peak of a snapshot run (and every number earlier in this lane, 44 MB for the empty editor against 22.6 MB in use) is mostly the picture: the 1760 by 1024 bitmap (6.9 MB CGIMAGE), a second 6.9 MB buffer for the PNG encoding and untagged encoder memory. `captureSnapshot` (src/ui/appkit/NativeUiAppKit.mm) could render into a smaller transient (a tile at a time into the PNG destination, or one bitmap handed to the encoder without a copy) so the peak of a snapshot run is close to the app's real footprint. Test-only memory, no effect on a person's editor; it makes the peak numbers of the lane, and of every AppKit test run, honest.
  - repro: `PRIMESTRUCT_UI_SNAPSHOT=<png> PRIMESTRUCT_UI_MEMORY_REPORT=<txt>` on a natively bundled editor: `sample.after_picture.app` minus `sample.loaded.app`.
  - acceptance:
    - the difference between those two samples is under 10 MB for the empty editor, recorded in docs/todo_log.md with the before numbers
    - the snapshot picture is byte-identical to before for the existing screenshot tests
    - full release gate green
  - stop_rule: the memory the picture's capture and encoding use; no change to what is drawn.
- [ ] TODO-6389: Each document window draws its own copy of the box view
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Development mode (docs/AiWorkflowPlan.md section 4)
  - parallel_track: dev-box-view
  - scope: Found with TODO-6337: `syncBoxView` draws the description in the development area of every document window, so n windows build n identical node trees and each redraw repeats it n times. Draw once per outline version and let a window that opens later reuse the picture (or share one display between windows).
  - acceptance:
    - headless test: with two windows one new outline makes one description and one set of node calls per window at most, and a window opened later shows the current picture
    - full release gate green
  - stop_rule: the repeated drawing; no change to the picture.
  - repro: open a project, open a second window (File > New Window); each new outline draws twice in the call log.

- [ ] TODO-6396: A display click or resize on the AppKit backend names the window of the last display made
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Development mode (docs/AiWorkflowPlan.md section 4)
  - parallel_track: dev-box-view
  - scope: Found with TODO-6388: `ps_ui_display_create` in `NativeUiAppKit.mm` sets the one global click sink with a lambda that captures the window of that call, so with two windows that have a display every `display_click` carries the window of the display made last (`ps_ui_event_window()`); the headless backend reports the display's own window. Give the sink the display's window (the resize sink already does) instead of a captured one.
  - acceptance:
    - `tree_probe` fixture: with two windows that each have a display, a click on a box of the first reports the first window in `ps_ui_event_window()`
    - full release gate green
  - stop_rule: the window of the click event; no new ABI call.
  - repro: open two document windows of a project in the editor (or the probe with two windows), click a box in the first window's box view; the event's window is the second window.

- [ ] TODO-6340: The VM inspector v1 is part of development mode
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Development mode, VM inspector (docs/VmInspectorPlan.md section 12, slice 3)
  - parallel_track: dev-vm-inspector
  - depends_on: TODO-6338, TODO-6339
  - scope: Decided 2026-12-01: the inspector is part of the editor's development mode, shown only for an open PrimeStruct project, drawn with native UI components. Run the project's program under `primevm --debug-dap` in its own process; show the tree in "State" (namespace > struct > object, values first, struct tables, "No owner"), the selected item on the right, run controls with the reason for the stop, line breakpoints from the editor gutter and single steps. Read-only. Functions in the tree, memory mode, watches and the timeline are later slices of the plan.
  - acceptance:
    - headless tests against a scripted debug session: the tree of a stopped program shows its objects with field values, a breakpoint set in the gutter stops the program there, a step updates the values
    - a crash of the inspected program does not stop the editor
    - a person checks it on a real project; no test opens a window
    - full release gate green
  - stop_rule: inspector v1 as listed; no editing of state.

- [ ] TODO-6019: PrimeScroll built by `make.prime` starts as fast as the script's, measured by a person
  - owner: ai
  - status: ready
  - created_at: 2026-11-17
  - phase: Build system (acceptance of TODO-5920 that needs a window; see docs/todo_log.md)
  - parallel_track: build-dogfood
  - scope: A person builds both executables (`./scripts/build_native_app.sh examples/apps/text_editor/main.prime /path/script_primescroll` and `primec build examples/apps/text_editor`, which writes `examples/apps/text_editor/out/primescroll`) from one commit and runs `scripts/measure_startup.sh` on each, which shows a window; the agent that wrote make.prime may not open windows. The generated C++ of the two is byte-identical and the dynamic library lists equal (docs/todo_log.md), so the expected result is "within noise".
  - acceptance:
    - the medians of both executables are recorded in docs/todo_log.md and are within noise
    - the executable from `primec build` launches and opens a document
  - stop_rule: measuring and recording; no code change unless the medians differ, then file the cause.

- [ ] TODO-5752: x86_64 native and the Linux JIT take the address ABI of real calls
  - owner: ai
  - status: deferred
  - created_at: 2026-11-09
  - phase: Optimizing backends (split from TODO-5740)
  - parallel_track: native-real-calls
  - scope: Since TODO-5740 the arm64 native backend takes the address ABI of real calls (docs/spec/vm-design.md, Real calls): its locals live at machine addresses in frames that stay in place while callees run, so the lowering sets `realCallAllowStructs` for `IrValidationTarget::Native` on an arm64 macOS host only (src/ir_lowerer/IrLowererLowerSetupStage.cpp). The x86_64 native backend also addresses locals by machine address (rbp-relative), but its register allocator and local promotion were never run with cross-frame addresses, and the Linux JIT translates VM-numbered addresses against the current frame and refuses a function that takes a local address and calls. Enable the address ABI for x86_64 native (checking that address-taken locals stay in memory across calls) and number the JIT's local addresses across frames as the VM does. Deferred: needs a Linux x86_64 machine to run.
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

- [ ] TODO-7018: The StepByStep build and route CTest entries add about 700 s to a loaded gate
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7097
  - created_at: 2026-12-08
  - phase: HSK 1 tutor reliability (follow-up of TODO-6995, TODO-6998 and TODO-6999)
  - parallel_track: hsk1-tutor
  - scope: in the release gate that landed them, `PrimeStruct_hsk1_native_build` took 442 s (about 78 s alone) and `PrimeStruct_hsk1_routes` 253 s; the other two entries took 31 s and 12 s. Both slow entries emit optcpp and run `clang++ -O0` on a large generated file, and the route entry builds the whole app a second time. Make them cheaper rather than raising a timeout: share one stamped build between the entries where the programs allow it, build only what each check needs, and measure again in a full gate.
  - acceptance:
    - a full `./scripts/compile.sh --release` reports the wall time of the four `PrimeStruct_hsk1_*` entries, and the two slow ones together take under 200 s in that loaded gate
    - the entries still fail on a broken course copy and on a route that returns the wrong status
  - stop_rule: the cost of these CTest entries only; no new checks.
  - repro: run `./scripts/compile.sh --release` and read the times of `PrimeStruct_hsk1_native_build` and `PrimeStruct_hsk1_routes` in `build-release/Testing/Temporary/LastTest.log`.
  - notes: 2026-12-08 (sbs-c, 9118f6921 and 15a121fb9): the cost is the compiler, not the test layout. Measured alone: `primec --emit=optcpp` of main.prime 104 s (semantic validation about 74 s, IR passes about 1 s, `-O0`/`-O1`/`-O2` the same) and `clang++ -O0` of its 120 MB of C++ 76 s; engine_check_native 48 s plus 12 s; course_check_native 11 s plus 7 s. Nothing was built twice. Landed: course_check_native.prime is gone (engine_check_native runs the same `load_valid_course` and exits 101 with every problem, so the course entry runs it on the broken copies); `hsk1_watched.build_program` stamps primec by content and skips clang++ while the emitted C++ and shims are unchanged (alone, warm: build 62 s instead of 87 s, routes 127 s instead of 203 s); the beat counts the CPU time of clang's `-cc1` child (TODO-7026). clang++ flags gave nothing (front end about half; no unwind tables slower). Full gates with cold builds at load 40 to 120: native_build 252 s and 386 s, routes 590 s (killed, TODO-7026) and 975 s. The 200 s target needs TODO-7025 (semantic validation time) and TODO-6427 (C++ size); left open for them. 2026-12-09 (lang-b): measured again after semantic validation got faster and TODO-7095 shrank the C++. Alone, cold, on this machine: main.prime `--emit=optcpp` 67 s (user 56 s, 70.7 MB of C++; `--emit=vm --dump-stage ir_lowered` of the same program takes 28 s, so about 40 s is the optcpp emitter) and `clang++ -O0` 25 s; engine_check_native 19 s plus 8 s. A full `./scripts/compile.sh --release` with both stamps removed (cold, as after any primec change; 3549 of 3549 passed in 999 s, load 18 at the start and up to 129): `PrimeStruct_hsk1_native_build` 144 s (it starts early, under the heaviest load), `PrimeStruct_hsk1_routes` 93 s, `PrimeStruct_hsk1_native_course` 27 s, `PrimeStruct_hsk1_native_engine` 12 s. The two slow entries took 237 s together, down from about 700 s but still over 200 s, and the rest is the optcpp emitter and clang's work on its output, so the leaf waits for TODO-7097 (one C++ statement per stack operation; lang-a). The test layout has nothing left to share: the two entries build different programs, each once, and a warm stamp already skips both.

- [ ] TODO-5821: The first toolbar of a launch does not hold up the first frame
  - owner: human
  - status: deferred
  - created_at: 2026-11-09
  - phase: Native PrimeScroll startup (docs/NativeUiPlan.md section 1)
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
  - phase: Native PrimeScroll startup (docs/NativeUiPlan.md section 1)
  - parallel_track: startup
  - scope: The audit, the guard (CTest `PrimeStruct_native_ui_startup_guard`: images beyond a plain AppKit program) and `scripts/measure_startup.sh` are done (docs/todo_log.md under TODO-5603); `scripts/measure_app_startup.sh` is gone. Steps (1) and (2) were measured on 2026-11-19 by an agent the user allowed to show windows, on fresh `ditto` copies of the master bundle (signed and warmed as the install recipe does; the installed app was not touched) and are in docs/NativeUiPlan.md section 1 ("The real-launch baseline of TODO-5603"): (1) `--open --runs 10` first text 305 ms without a file and 330 ms with a small `.txt`; (2) the first launch after an install and warm-up started `main` 4 to 23 ms later than the second, inside the expected 50 ms. Left, for a person at the Mac with a quiet machine (the load stayed at 6 to 20 from other jobs for four hours, so the agent could not get under 4): (3) a sampled real launch for TODO-5756, `scripts/measure_startup.sh --open --sample --runs 3 ~/Applications/PrimeScroll.app` with load under 4 (expected `app_init` at most 150 ms; at load 9.4 on a copy it was 164 ms with `ps_ui_init` at 101 ms, so no verdict), and in the unified log (`log show --last 2m --predicate 'process == "PrimeScroll" OR process == "SafariPlatformSupport.Helper"'`) no AutoFill helper, Writing Tools or window restoration before the first drawn text (the agent's `log show --last 20m` for those processes printed no entries at all, so it checked nothing). Steps (1) and (2) on the installed copy after a reinstall, if the person wants the installed bundle itself measured.
  - acceptance:
    - the numbers of (1) to (3), with the load average, are in docs/NativeUiPlan.md section 1 and docs/todo_log.md; anything over its expectation gets a TODO
  - stop_rule: measurement only.
  - notes: step (3) needs a quiet machine and a person (or an agent allowed to show windows) at the Mac; the guard counts images, not milliseconds.

- [ ] TODO-6256: A named key of a menu shortcut reaches AppKit as its name, not as a key
  - owner: ai
  - status: deferred
  - created_at: 2026-11-24
  - phase: Native UI and host calls (found while landing TODO-6239 and TODO-6237)
  - parallel_track: native-ui-shortcuts
  - scope: An item added with `"cmd+return"`, `"cmd+left"` or `"f5"` is valid for `primec::ui::parseShortcut`, but `parseShortcut` in `src/ui/appkit/NativeUiAppKit.mm` gives `NSMenuItem` the key `"return"` / `"left"` / `"f5"` as its `keyEquivalent`, a string of several characters, where AppKit takes one character (`"\r"`, `NSLeftArrowFunctionKey`, `NSF5FunctionKey`). The behavior is unchanged from before the parser was shared, and it was found by reading the code: it is not verified on a Mac, because no window may be opened here. Map each named key of NativeUiShortcut.h to its character in the AppKit backend.
  - acceptance:
    - (the table landed 2026-11-25: `namedKeyEquivalent` in src/ui/appkit/NativeUiAppKit.mm maps each named key to its AppKit character, and the AppKit backend compiles; what is left is the hand check) a hand check on a Mac (a person) that a menu item with `"cmd+left"` and one with `"f5"` fires its command from the keys; the mapping is a table in the AppKit file with a comment naming each AppKit constant
    - the AppKit backend compiles and the headless contract and shortcut suites pass
  - stop_rule: the key equivalent of named keys in the AppKit backend; no change to the parser or to the headless backend.
  - repro: `primec/ui/NativeUiShortcut.h` accepts the key; read `parseShortcut` in `src/ui/appkit/NativeUiAppKit.mm` (a hand check on a Mac, not run here).
  - notes: deferred: small, not on the critical path of an open goal.

- [ ] TODO-5533: Windows and Linux native UI backends
  - owner: ai
  - status: deferred
  - created_at: 2026-10-08
  - phase: Native UI (docs/NativeUiPlan.md)
  - parallel_track: native-ui-platforms
  - decision (owner, 2026-12-01): Linux uses GTK 4; Windows uses whatever is the best native toolkit there (Win32 common controls unless something better shows up). Paused until development moves to a Linux machine; nothing here can build or run either backend.
  - depends_on: TODO-6238, TODO-6239
  - scope: Implement the version-0 ABI (130 functions, `include/primec/ui/NativeUi.h`) with Win32 common controls and with GTK 4, following the coverage matrix in docs/NativeUiPlan.md section 9. What is known on 2026-11-24: the AppKit backend is 5,369 lines (`src/ui/appkit/NativeUiAppKit.mm`) and the headless one 3,100 (`src/ui/headless/`); a native program reaches a backend by name (the direct native build on macOS loads `libps_ui_appkit.dylib` through `LC_LOAD_DYLIB`, `scripts/build_native_app.sh`); `optexe` programs reach shims by `--link-arg` (the `/std/os` precedent: `os_posix.cpp`); primec has almost no Windows host support (`_WIN32` appears in four files, none in the build of the compiler's backends); nothing on this Mac can compile or run GTK or Win32 code (no GTK headers, no windows may open), so a backend cannot be verified here. The two slices that can be prepared and verified on macOS are TODO-6238 (a backend-neutral contract test) and TODO-6239 (portable shortcut parsing). The rest is platform scope, and it is the owner's.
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
  - done: `scripts/test_watchdog.py` now prints, with every kill, the last eight beats with times, the beat count, the load average, swap use, the free-memory level and every process of the killed group (state, elapsed, CPU time); tests/scripts/test_test_watchdog.py covers it and docs/TestWatchdog.md describes it. A recurrence names the cause in its own log (swap near full and processes in `U`: memory pressure; `S` with no CPU: a stalled child; `R` with CPU near elapsed: a runaway).
  - cause found (2026-11-30, worker-flaky-watchdog): machine sleep, not load and not the tests. (1) `pmset -g log` shows the laptop going to sleep with `Clamshell Sleep` (lid closed, `Using Batt`) every morning and evening, for example 2026-11-26 08:31, 2026-11-26 17:10, 2026-11-27 08:30 to 09:00 and 2026-11-27 16:16 to 17:47, with `Maintenance Sleep` and `DarkWake` cycles in between. `caffeinate -i` (PreventUserIdleSystemSleep) does not stop a clamshell sleep on battery; even on AC only `-s` would. (2) CTest's `TIMEOUT` counts that time: `PrimeStruct_test_inventory` has `TIMEOUT 60` and "ran" 337 s next to `PrimeStruct_test_registration` (`TIMEOUT 300`, 337 s), and 22 entries with `TIMEOUT 300` all ended together at about 1020 s, as a timer that fires for every running entry at wake would. (3) The watchdog's clock is Python's `time.monotonic`, which on macOS is `mach_absolute_time` and does not advance while the machine sleeps (`time.get_clock_info`), so the watchdog never reaches its cap across a sleep, CTest ends the entry first and there is no `test_watchdog` kill line, exactly as in the 2026-11-27 recurrence. (4) The 2026-11-21 recurrence is the other kind: `test_watchdog` itself killed at 295 s at load 99 to 111 with swap use near full. A CPU-bound process at load 33 on 11 cores measures 23 percent of a core, `nice -n 10` and `nice 0` alike (macOS gives `nice` no visible share here), so load 130 to 176 gives about 6 percent: a test that takes 8 s alone takes 130 s or more, and swap makes it worse. (5) TODO-6326 added 212 slow matrix entries on 2026-11-28, after every recurrence above; they spawn the host C++ compiler and add load and process churn, so they raise the starvation risk but explain none of the recorded events.
  - done (watchdog, 2026-11-30): `scripts/test_watchdog.py` compares the wall clock with its monotonic clock at every poll. It writes `the machine slept for about N s` at once, ends every kill message with `clocks since start` (wall, awake, asleep, longest stretch the watchdog was not scheduled), writes the same clocks when CTest ends it with SIGTERM, and the snapshot gains the group's CPU share of one core. `tests/scripts/test_test_watchdog.py` covers each; docs/TestWatchdog.md, "Machine sleep and stalls", describes how to check a `Timeout` against `pmset -g log`.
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

- [ ] TODO-6082: `borrowed binding: v (root: v, sink: v)` names the sink
  - owner: ai
  - status: deferred
  - depends_on: TODO-5977
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10 (split from TODO-5520)
  - parallel_track: diagnostics-borrow-sink
  - scope: The message names the root of the borrow as the sink. The semantic validator code that builds it belongs to TODO-5977 (one diagnostics builder): do it after that leaf or inside it.
  - acceptance:
    - a diagnostics test where the root and the sink differ names each correctly
  - stop_rule: message of that diagnostic only.

- [ ] TODO-6085: The semantics validator uses the shared demangle helper
  - owner: ai
  - status: blocked
  - blocked_on: TODO-5977
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10 (split from TODO-5520)
  - parallel_track: diagnostics-demangle-semantics
  - scope: `SemanticsValidator::diagnosticTypeText` and `diagnosticDefinitionText` rebuild the template spelling on their own; make them call the helper of TODO-6079.
  - acceptance:
    - both members delegate to `primec/support/DiagnosticNames.h`; semantics diagnostics tests unchanged
    - full release gate green
  - stop_rule: semantics diagnostics builder only.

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
  - phase: Native UI (docs/NativeUiPlan.md)
  - parallel_track: native-ui-macos-manual
  - scope: Run `scripts/bundle_macos_app.sh examples/native_ui/hello_window.prime Hello`, open `build-release/apps/Hello.app` and check by hand: typing marks the window edited, Cmd+S and the Edit menu items work (undo, copy, paste, select all, find), the open and save panels and the alert answer correctly, Cmd+Q and the close button reach the program as events. Record the result in docs/NativeUiPlan.md section 12.
  - acceptance:
    - each item is recorded as passed or filed as a follow-up TODO
  - stop_rule: recording the manual run only.

- [ ] TODO-5932: Libraries carry back-end code
  - owner: ai
  - status: deferred
  - created_at: 2026-11-11
  - phase: Modules and libraries (docs/ModulesAndLibrariesPlan.md, section 13)
  - parallel_track: lib-backend
  - depends_on: TODO-5925
  - scope: IR-level libraries save the front end only; `--emit=optexe` and `--emit=native` still generate code for the whole merged module at every link. Separate back-end compilation needs libraries that carry per-library C++ translation units or machine code that a linker joins, which would also give C callers an `.a` file. The native backend writes executables directly and has no object writer. Needs scoping against both back ends before it starts; split it then.
  - acceptance:
    - TODO-6275 is done (2026-11-26) and its decision says B does not pay yet; so TODO-6276 (`optexe`) and TODO-6277 (native) stay deferred until a library larger than `/std/http` exists, then TODO-6276 is done, and TODO-6277 after it
    - a library built once is not regenerated when only its consumer changes, and the link of the final executable is a real link
  - stop_rule: tracker; the work is in TODO-6275, TODO-6276 and TODO-6277.
  - notes: split 2026-11-26 into a measurement, an `optexe` leaf and a native leaf, as the owner's 2026-11-22 decision orders (A done as TODO-6174; B only if a real library measures more than 1 s of back-end compile; C not before B).
  - measured: 2026-11-21 (release build, macOS arm64; numbers in docs/todo_log.md under TODO-5932). `--emit=optexe` of an empty `main` takes 0.91 s, of which the front end is 0.02 s (69M instructions) and `clang++` parsing the runtime preamble's standard headers alone is 0.64 s (`-fsyntax-only`); a program of 24k generated lines (examples/apps/http_hello) takes 4.18 s, 1.29 s of it the front end (14.6G instructions) and about 2.9 s the C++ compile and link. So the back end is 98 percent of a small program (a fixed cost every translation unit pays) and about 70 percent of an http-sized one. The emitter writes one translation unit with the runtime in an unnamed namespace, passing the runtime as `Rt &rt` (src/backend/IrToOptCppRuntime.h), so a library unit could share it; a string table, host import declarations and struct layouts are per unit, and the optimizer's inlining across the library boundary is lost. The native back end writes executables directly (src/native_emitter/NativeEmitterMachO.cpp, NativeEmitterElf.cpp) and has no object writer.
  - options_to_decide: (A) cut the fixed cost first, without libraries: a precompiled header of the runtime preamble (measured: an empty `main` 0.70 s to 0.39 s), which every optexe and `exe` compile gains and which needs no library ABI. (B) optexe only: a library carries a C++ unit emitted from its own IR (roots with external linkage, names from their paths), the consumer unit declares them, a cache of the object files keyed by archive hash, compiler build id and flags; costs at least one translation unit of compile per library (0.4 s with the header above) and the loss of cross-library inlining, so it pays only for a library whose body is large. (C) native: an object writer for Mach-O and ELF plus a system linker step, also giving C callers an `.a`; large, and only after B proves out.
  - decision: 2026-11-22 (owner): option A first: TODO-6174 (precompiled header or trimmed includes), which every optexe and `exe` compile gains. B (a C++ unit per library) only if a real library measures more than 1 s of back-end compile of a typical program; C not before B. This block stays deferred until that measurement exists.
  - decision: 2026-11-26 (TODO-6275, numbers in docs/todo_log.md under TODO-5932): B does not pay yet. Of the 1.63 s CPU C++ compile of examples/apps/http_hello (27k generated lines, with the precompiled header) the 41 `/std/http*` functions are 0.55 to 0.6 s (35 percent; their own unit with a copy of the runtime is 1.0 to 1.08 s, and the two units together 2.3 to 2.8 s against 1.63 s as one), under the owner's 1 s trigger. Deferred, not dropped: it is reopened when a library measures above 1 s of its own functions.

- [ ] TODO-6276: `optexe` libraries carry a C++ unit
  - owner: ai
  - status: deferred
  - created_at: 2026-11-26
  - phase: Modules and libraries (split from TODO-5932)
  - parallel_track: lib-backend
  - depends_on: TODO-5925
  - scope: Option B of TODO-5932, for `--emit=optexe` only: a library archive also carries a C++ translation unit emitted from its own IR (its roots with external linkage, names derived from their paths; the runtime shared through the precompiled header and `Rt &rt`, src/backend/IrToOptCppRuntime.h), and the consumer's unit declares them. The object files of libraries are cached by archive hash, compiler build id and flags, so a library built once is not recompiled when only its consumer changes. A string table, host import declarations and struct layouts are per unit (the 2026-11-21 measurement in TODO-5932); cross-library inlining is lost, which is why it pays only for a large library.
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
  - scope: Option C of TODO-5932: the native back end writes executables directly (src/native_emitter/NativeEmitterMachO.cpp, NativeEmitterElf.cpp) and has no object writer. A library would carry machine code in an object file (Mach-O and ELF writers, relocations, symbols) and the executable come from a system linker step; this also gives C callers an `.a` file. Large, and only after TODO-6276 has proved the cache and the link step on `optexe`. Needs its own scoping (object writer first, then the linker step) before code.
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
  - scope: a typed operator program is imported, text-filtered and parsed twice: the restart of `runCompilePipelineRound` takes the helpers the scan named and redoes the whole round. Measured (docs/todo_log.md, TODO-6305): one round is about 8 ms of CPU for a Vec2 program of 8 lines (import 7 of it, mostly reading the manifests and checking the extracted symbols) and about 15 ms for 40 operator-heavy functions (import 8, text filter 4.5, parse 2), that is 15 percent and 11 percent of the compile in instructions retired. Reading the manifests and verifying the symbols a second time costs only 2 percent of the instructions (a cache of both was tried and dropped), so the cost is the whole round, not one file. Option A: keep the first round's parse, run the closure scan again with `previouslyExtracted` (already supported) for the missing helpers, text-filter and parse only those segments, and append their definitions and source units; this needs the parser to take a line offset (or the segments to join the filtered text at the end) so diagnostics in a helper still map, and a test that the filters are segment-local (the lazy and whole-file runs must agree). Option B is TODO-6305.
  - acceptance:
    - a typed operator program has `pipelineRestarts` 0 and `pipelineRounds` 1 in the lazy-import tests, the lazy and whole-file VM runs agree, and the instructions retired of the operator-heavy program of docs/todo_log.md fall by the measured round cost
    - a diagnostic inside a helper still names its stdlib unit and line
    - full release gate green
  - stop_rule: how a restart takes the helpers; no change to the operators.
  - repro: `/usr/bin/time -l primec --dump-stage=ast-semantic --entry /main` of the 40-function program described in docs/todo_log.md (TODO-6305), instructions retired.

- [ ] TODO-6305: An operator program imports and parses twice, and a site the prediction cannot type validates twice
  - owner: ai
  - status: deferred
  - deferred_reason: the full fix (the validator takes a helper midway) is not sound as one step, see implementation_notes; the part that paid (TODO-6355) landed and the restart has its own leaf (TODO-6356).
  - created_at: 2026-11-26
  - phase: Compiler performance (left open by the one-validation fix for operator programs)
  - parallel_track: semantic-memory
  - scope: under lazy import, src/pipeline/OperatorHelperPrediction.cpp predicts the `Vec`/`Mat`/`Quat` operator helpers from parameters, typed bindings, brace constructors, nested operators, the `return<T>` of the program's definitions, methods of math types and the math fields of its structs (TODO-6355), and `runCompilePipelineRound` restarts import and parse (not validation) to take them. A site it still cannot type (the result of a generic call, of a lambda or of a `pick`) falls back to the validator's `Program::operatorRewriteDemand` and a second validated round, and a typed operator program still imports and parses twice (TODO-6356). Two mechanisms name the same helpers. The full fix lets validation splice a demanded helper mid-run (after template monomorphization has run over the existing definitions), so one pass covers every site and the prediction can go.
  - implementation_notes: why the full fix is more than one commit and not sound as a splice. The site is validated without its helper (`recordOperatorSite` in src/semantics/SemanticsValidatorExprNumeric.cpp only records the path); the helper is needed by the lowerer. A helper spliced after the passes of `semanticValidationPassManifest()` that run before `ValidatorPasses` (type aliases, lambda closures, the soa rewrites, template monomorphization, function values, convert constructors) would skip them, and each of those passes takes the whole program, so none can run on the new definitions alone; the validator builds its definition tables before it validates, and the semantic product (node ids, indexes, facts) is built from the whole program after it. The stdlib text comes from the pipeline (import, manifests, text filters), which the semantics library does not link. The safe shapes are a provider callback that returns parsed definitions before the passes run (which is a restart again, only cheaper) or the append of TODO-6356.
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
  - scope: the native arena protects the regions of an ended arena (`mprotect` no access) and gives them their access back when the next arena takes one, so each arena that reuses a region makes two system calls: 3,000,000 arenas of one small text took 0.19 to 0.25 s before (about 0.07 microseconds each) and 5.9 to 6.1 s after (about 2.0), measured in a quiet moment on macOS arm64 (docs/todo_log.md). A protect of one page costs the same as one of the whole 256 KiB region, so the cost is the call, not the pages.
  - implementation_notes: options for the owner: (a) accept it (an arena per frame costs microseconds); (b) keep the most recently ended region unprotected until the next arena end, which spends no call on a loop of one arena at a time and leaves the last stale text readable; (c) protect lazily, when more than N regions sit on the free list. Each option weakens the fault for the newest stale text.
  - acceptance:
    - the owner picks an option, or closes the leaf as (a)
  - stop_rule: the cost of the protect and unprotect calls of arenas; no change to which stale uses fault under option (a).
  - repro: native `--emit=native` of a program that opens and ends `StringArena` 3,000,000 times around one `stringFromI32` (see docs/todo_log.md, TODO-6306).

- [ ] TODO-6318: x86_64 native and the JIT emit `CallIndirect`
  - owner: ai
  - status: ready
  - created_at: 2026-11-27
  - phase: Modules and libraries (back ends of TODO-6283, split from TODO-6312)
  - parallel_track: lib-shapes-backends
  - scope: the x86_64 native emitters (src/native_emitter, ELF) and the Linux x86_64 JIT (src/native_emitter/NativeJit.cpp) emit the opcodes as the arm64 emitter does after TODO-6312 (a table of function entries, `call` through a register with the argument stack of a `Call`). x86_64 native and the JIT keep the expansion until then, so the expansion list holds them. This needs an x86_64 Linux machine to build and run.
  - acceptance:
    - the closure programs of the program matrix run on x86_64 native and the JIT without the expansion, on a machine that can run them
    - full release gate green
  - stop_rule: x86_64 native and JIT code generation of the opcodes.
  - repro: `--emit=native` on x86_64 of a program with `Function` values: its IR holds a compare chain instead of `CallIndirect`.
  - note: checked 2026-12-09 (lang-b) on an arm64 macOS machine and left unstarted. Every x86_64 test (the ELF programs of the native backend, tests/unit/ir_pipeline/optimizer/test_ir_native_jit.cpp) is built only for Linux/x86_64 (tests/SuiteRegistrations.cmake), and no x86_64 emulator or Linux VM is installed, so the acceptance (closure programs run without the expansion) cannot be met or checked there; bytes written without running them would not show a wrong dispatch routine or a broken register-allocated value stack. Needs a worker on Linux/x86_64; the arm64 design is src/native_emitter/NativeEmitterInternalsArm64Indirect.h.

- [ ] TODO-6315: The expansion of indirect calls is deleted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6318
  - created_at: 2026-11-26
  - phase: Modules and libraries (end of TODO-6283)
  - parallel_track: lib-shapes-backends
  - depends_on: TODO-6312, TODO-6313, TODO-6314, TODO-6318
  - scope: `expandIndirectCalls` (src/ir/IrIndirectCallExpansion.cpp) and its call in `prepareIrModule` go once every target runs the opcodes. Done 2026-11-27: arm64 native, Wasm and the C++ targets run them, the expansion is run for x86_64 native only, and GLSL refuses a module that has them with a message that names the opcode (test in tests/unit/runtime/test_ir_indirect_calls.cpp). What is left: TODO-6318 (x86_64 native and the JIT) must close first, then delete the pass, its header, its tests and the x86_64 call.
  - acceptance:
    - no source file mentions the expansion
    - full release gate green
  - stop_rule: deleting the compatibility expansion.
  - repro: `grep expandIndirectCalls src` finds the pass today.

- [~] TODO-5973: SoA rewrite passes share one context and one walker
  - owner: ai
  - status: in_progress
  - claimed_by: reuse-a (worktree-agent-a7863bef322c6bc3f), 2026-11-13
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 11)
  - parallel_track: reuse-soa-rewrites
  - scope: src/semantics/SemanticsValidateExperimentalSoaFieldViewRewrites{,CarrierRewrites,HelperRewrites}.cpp and SemanticsValidateBuiltinSoaRewrites{,AccessCountRewrites,MutatorRewrites}.cpp each have a recursive expression walker and a statement walker threaded with the same 8-9 arguments (`bindings`, `allBindings`, `soaCollectionReturnDefinitions`, `specializedSoaVectorElementTypes`, `structFieldNames`, `structPaths`, `visibleSoaFieldHelpers`, the namespace) and repeat the receiver-resolution preamble (`tryReceiverBinding`). The FieldView and HelperRewrites walkers differ in about 120 of 200 lines after renaming. SemanticsValidateBuiltinSoaRewritesAccessCountRewrites.cpp is the most duplicated file in src (67% exact, 75% identifier-normalized). Add a `SoaRewriteContext`, one expression/statement visitor with a per-pass callback, one shared receiver resolver, and a table (name, arity, replacement path) for the access/count rewrites. Before starting, check whether the experimental SoA field-view surface is scheduled for removal; if it is, delete instead of refactoring and say so in the commit.
  - acceptance:
    - one walker and one context serve all six files; the access/count rewrites are table rows
    - SoA semantics, compile-run and program-matrix tests keep their results; AST dumps after semantics of the SoA examples are unchanged
    - full release gate green
  - stop_rule: the six SoA rewrite files and their shared unit only.
  - notes: Safe alongside the lowerer and backend leaves.

- [ ] TODO-5976: The semantic product publishes parsed types, and the lowerer stops re-parsing type text
  - owner: ai
  - status: deferred
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 3)
  - parallel_track: reuse-type-model
  - depends_on: TODO-5961
  - scope: The semantic product carries about 45 `*TypeText*` strings (include/primec/frontend/SemanticProduct.h) and the lowerer re-splits them (163 `splitTemplateTypeName` calls; IrLowererLowerInference* about 5,400 lines and IrLowererSetupType* about 5,700 lines). docs/spec/semantics-lowering-boundary.md says lowering should consume the product without re-derivation; the remaining fallbacks are marked at src/ir_lowerer/IrLowererLowerInferenceBaseKindHelpers.cpp:446 and IrLowererLowerStatementsCallsStage.cpp:314. include/primec/support/CanonicalReceiverType.h is the only structured type today. Publish a parsed, interned type reference (base, arguments, element family, resolved receiver) next to the text fields and move lowerer call sites onto it. Deferred: needs scoping into leaves (which fields first, how the reference is interned, memory cost) after TODO-5961 lands.
  - acceptance:
    - to be written when scoped: the lowerer's `splitTemplateTypeName` call count falls to a stated target, and lowering time on the benchmark suite does not rise
  - stop_rule: do not start before it is split into leaves.
  - notes: deferred: needs scoping.

- [ ] TODO-5977: Semantics diagnostics go through one builder
  - owner: ai
  - status: deferred
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 15)
  - parallel_track: reuse-diagnostic-builder
  - scope: `failExprDiagnostic` is a member (src/semantics/SemanticsValidatorPrivateCore.h:399, used from 63 files), but 81 local `auto fail*Diagnostic = [&]` lambdas also exist (`failExprRootDiagnostic` x9, `failStatementDiagnostic` x4, two each of `failPassesEffects*`, `failNamedArgument*`, `failInferDefinition*`, `failContainerHelper*`), each choosing its own span, label and related-span logic. First list them with what each does differently (a table in docs/todo_log.md under this id); then decide whether a builder is worth it. Deferred: not checked whether the lambdas differ in behavior.
  - acceptance:
    - to be written after the survey: the lambdas that only set a message and a span use one builder, and diagnostic text of the semantics tests is unchanged
  - stop_rule: survey first; do not refactor before the table exists.
  - notes: deferred: needs the survey. Do not run alongside TODO-5960.

- [~] TODO-5987: The lowerer's include-only fragments become components
  - owner: ai
  - claimed_by: lang-b (worktree-agent-a0c33b914e0694284), 2026-12-09
  - status: ready
  - created_at: 2026-11-13
  - phase: Code reuse (docs/CodeReusePlan.md, section 6; proposed by TODO-5968)
  - parallel_track: lowerer-fragments
  - scope: Five src/ir_lowerer headers are not headers: they are bodies of one function, `#include`d in the middle of it to stay under the 1,200-line cap (src/ir_lowerer/IrLowererLowerReturnEmitStage.cpp:467, :473 and :482 include the first three; IrLowererLowerEmitExprContinued.h:497 includes the tail dispatch). Proposed split, one leaf each (they share one function, so they cannot run in parallel): (1) `IrLowererLowerStatementsBindingsContinued.h`, 1,195 lines: the binding-statement lowering from the callee struct surface (`declaredStructSurface`/`calleeStructSurface`) through brace constructors to the initializer kinds; extract (a) struct-surface resolution of a binding's initializer callee and (b) one lowering function per initializer kind (brace constructor, call, literal, reference) taking an explicit binding context. (2) `IrLowererLowerStatementsExprContinued.h`, 885 lines: expression-statement lowering; extract the key-value helper paths (`statementsExprHelpers.resolveSameFamilyKeyValueHelperMemberName`, `keyValueHelperMetadata`, the count helper) as a key-value statement component and the gfx `Buffer.allocate` handling as its own function. (3) `IrLowererLowerEmitExprContinued.h` (497 lines) with `IrLowererLowerEmitExprTailDispatch.h` (1,000 lines) and `...TailDispatchHelpers.{h,cpp}` (71 lines): the tail of `emitExpr`; turn the tail dispatch into an ordered list of rules named by call family (pick/match, native calls, collection helpers, constructors), each taking a plain-data emit context, as TODO-5966, TODO-5967 and TODO-5968 did for semantics. Each leaf is done when its fragment is gone, `check_include_layers.py` and the lowerer tests pass, and IR dumps of examples/ are identical.
  - acceptance:
    - the three leaves above exist as task blocks with their own scope, acceptance and stop_rule
  - stop_rule: this leaf only files the split; no lowerer code changes.
  - notes: Stay out of src/ir_lowerer while TODO-5972 and TODO-5963 are open.
  - progress: 2026-12-09 (lang-b), first step of leaf (1): the vector-constructor classification (`isCollectionVectorConstructorCallee` and `...Path`) and `matchesGeneratedSpecializedCollectionType` are now one component, src/ir_lowerer/IrLowererStructInitializerCallee.cpp, replacing five copies; the fragment IrLowererLowerStatementsBindingsContinued.h lost two local lambdas (1,197 to 1,160 lines), and IrLowererStructReturnPathHelpers.cpp, IrLowererLowerEmitExprTryHelpers.cpp, IrLowererLowerStatementsExprHelpers.cpp and IrLowererLowerEmitExpr.h use the component. IR dumps of the other example apps are identical to before. Left: all five fragments still exist; they share a long chain of locals captured by reference (`info`, `initCallee`, `initStruct`, `localsIn`, `nextLocal`, `setupStage`), so the next step is a plain-data binding context struct (the lambdas `registerOwnedStructLocal` and `adoptStructInitializerCallee` first) and then one function per initializer kind.

- [ ] TODO-6427: A program with a large constant table emits megabytes of C++ and compiles for minutes
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (examples/apps/hsk1_tutor/docs/Hsk1TutorPlan.md)
  - parallel_track: emit-size
  - scope: the HSK 1 tutor's course (about 140 items, 120 words, 18 lessons built by `push(Item{...})` calls) makes `primec --emit=optcpp` write a 13 MB `app.cpp`, and `primec --emit=optexe` (emit plus the C++ compile) takes about six minutes on the development machine, which also makes the deploy build (g++ 14 -O2 -static) slow. Find why a struct literal in a vector push costs so many lines (inlining of the constructor helpers, one temporary per field) and emit data-shaped initialisation compactly, or give programs a constant-table form; TODO-6412 moved the content to JSON, and the output did not shrink: it grew from 13.4 MB (571,503 lines, `--emit=optexe` about 3 minutes) to 16.2 MB (692,702 lines, about 4 minutes), because the course structs now hold `String` values and each copy of an `Item` (16 strings) inlines a field-wise copy; TODO-6435 (no way to borrow a vector element) is the cause the app can name.
  - acceptance:
    - the emitted C++ for the tutor course shrinks by at least a factor of five, or a documented table form emits one initializer per row
    - `primec --emit=optexe examples/apps/hsk1_tutor/main.prime` is measured before and after and the numbers are in the result
    - focused tests only (the owner's machine is slow)
  - stop_rule: emission size for struct literals in pushes; no new optimisation passes elsewhere.
  - repro: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o app.cpp; wc -c app.cpp` prints about 13,400,000 and `c++ -std=c++23 -O2 -pthread app.cpp stdlib/std/net/native/net_shim.cpp stdlib/std/os/os_posix.cpp` runs for minutes.
  - notes: measured 2026-12-08 with element references (`location(values[i])`): turning the tutor's 72 read-only `[T] x{place[i]}` locals into `[Reference<T>] x{location(place[i])}` (in a scratch copy; the app is unchanged) makes `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` write 114,619,760 bytes and 4,918,112 lines instead of 120,147,723 bytes and 5,169,419 lines (-4.6% bytes, -4.9% lines; emit 112 s instead of 119 s on a loaded machine). The element copies are not where most of the output comes from.
  - measurement (2026-12-03, StepByStep at fa00e143e, `--emit=optcpp`): 27.3 MB, 1,168,632 lines, 601 functions. Most of it is a few inlined bodies: `/parse_course` is 40 source lines (examples/apps/hsk1_tutor/course_load.prime) and emits one 111,793-line C++ function with a 25,912-slot `frame`; `/hsk_app` 79,694 lines (16,339 slots); `/main` 59,411; `serveWorkersUntil` 28,351; each `hsk_app` route lambda 14,000-25,000. Line shapes across the file: `sN = frame[N]` 320,796; `frame[N] = sN` 200,529; constant loads 177,813; address adds 127,342; `*ps_resolve(...) =` 65,004 and `= *ps_resolve(...)` 56,163 (a resolved load or store per field), 43,420 labels. The size comes from inlining field-wise struct copies and destroys (16-field `Item`, `String` fields) at every use instead of calling one copy/destroy helper per type, plus one C++ statement per stack-machine IR op with no copy propagation. Directions to weigh: an inlining budget (do not inline a callee past N IR ops or into a body past M), out-of-line copy/destroy helpers per struct type, and peephole folding of `s = frame[a]; frame[b] = s` pairs in the optcpp emitter. Reproduce: `examples/apps/hsk1_tutor/deploy/prepare.sh`, then measure `deploy/src/app.cpp`.
  - notes: measured 2026-12-08 (lang-a, release primec on origin/master of that evening, 11-core machine): `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 120,150,837 bytes and 5,169,480 lines in 165 s (user 119 s), 1,817 functions; the largest are 250,770, 200,310 and 150,693 lines, the first with a 52,746-slot `frame`. Line shapes: `sN = frame[N]` 1,451,885; `frame[N] = sN` 926,325; constant loads 761,063; adds 551,355; `sN = sN` 281,915; resolved stores 281,472 and loads 228,569; labels 188,878. A field copy of a struct is 8 emitted lines (about 350 bytes): address of the target field, address of the source field, a resolved load and a resolved store. Folding the stack temporaries into expressions in the optcpp emitter would cut lines about 8x but bytes only about 3x, so the factor of five needs out-of-line copy/destroy helpers per struct type in the lowerer (or an inlining budget); lang-a released the leaf for that larger change.
  - notes: 2026-12-09 (lang-a): split. TODO-7095 (done) makes the copy and destroy helpers of a struct real calls on the address ABI: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` went from 120,150,837 bytes and 5,169,480 lines to 70,502,423 bytes and 2,964,781 lines (user 59 s); the inline report puts `String.Destroy` at 95,404 added instructions instead of 1,114,304 and `String.Copy` at 63,609 instead of 899,613. Left: TODO-7096 (a `Reference<T>` result, 445,745 instructions from `Sessions.openAt`) and TODO-7097 (one C++ statement per stack operation in the optcpp emitter). TODO-7096 (done) took it to 57.2 MB and 2.36 million lines; TODO-7097 (done, 2026-12-09) folds the stack temporaries into expressions: 25.4 MB and 764,592 lines. `--emit=optexe` of the tutor (with the net and os shims linked) takes 140.7 s before and 134.7 s after TODO-7097, so the C++ compiler's time is no longer the size of the file; the next measurement says where it goes.
  - notes: 2026-12-09 (lang-a): measured after TODO-7096 and TODO-7097: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 25,386,646 bytes and 764,592 lines (120,150,837 and 5,169,480 at the start of the split, so 4.7 times smaller in bytes, just short of the factor five); `primec --emit=optexe` with `--link-arg stdlib/std/net/native/net_shim.cpp --link-arg stdlib/std/os/os_posix.cpp` takes 134.7 s (140.7 s before TODO-7097), 3.2 GB peak. Line shapes now: `frame[N] = frame[N];` 109,990; labels 90,017; `*PS_R(..) = *PS_R(..)` field copies 89,342; constant stores 78,864; `frame[N] = PS_L(N)` 53,604. The largest function is 34,069 lines. Left: TODO-7107.
  - notes: 2026-12-09 (lang-a): measured after TODO-7107 (labels only for jump targets). `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 25,295,401 bytes and 728,554 lines, 4.75 times smaller in bytes than the 120,150,837 at the start of the split (the factor five and the 24 MB target are not met, 1.3 MB short); `--emit=optexe` takes 137.4 s (138.4 s before TODO-7107). The C++ compile is the optimizing back end on the 34,000-line functions: `clang++ -ftime-report -O2` puts 100 s in machine code generation (instruction selection 33 s, 22 s of it system time) and 51 s in the optimizer, while the same file at `-O0` takes 18 s. Left: TODO-7151.

- [ ] TODO-7151: The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines
  - owner: ai
  - status: ready
  - created_at: 2026-12-09
  - phase: emit size (split from TODO-6427)
  - parallel_track: emit-size
  - scope: `primec --emit=optexe examples/apps/hsk1_tutor/main.prime` (net and os shims linked) takes 137 s, 100 s of it in machine code generation and 51 s in the optimizer of `clang++ -O2`; the same C++ at `-O0` takes 18 s. The tutor's largest emitted functions are about 34,000 lines. Measure with `-ftime-trace` which functions carry the time and what shape makes them slow (one `frame` array whose every slot is addressable, labels and gotos of a huge function, many `PS_R` calls), then change the emitter so the compile gets cheaper: for example `frame` locals that nothing addresses become plain `uint64_t` variables, or a function above a size limit is written with `__attribute__((optnone))` or `[[clang::minsize]]`-style hints only where behaviour is unchanged. Do not lower the default host optimization level for all programs.
  - repro: `time clang++ -std=c++23 -O2 -ffp-contract=off -pthread -ftime-report app.cpp stdlib/std/net/native/net_shim.cpp stdlib/std/os/os_posix.cpp -o app` over `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o app.cpp`.
  - acceptance:
    - the `-ftime-trace` result names the functions and passes that carry the time
    - `primec --emit=optexe` of the tutor is measured before and after, and the optexe tests and benchmarks (`./scripts/benchmark.sh`) show no slower run time
    - TODO-6427 is closed or its remaining gap named
  - stop_rule: the optcpp emitter's function shape; no IR or lowerer changes.

- [ ] TODO-7160: `readTextInto`, `writeText` and `makeDirectories` do not run in a program compiled with the native backend or optexe
  - owner: ai
  - status: ready
  - created_at: 2026-12-09
  - phase: Compiled backends (found by TODO-7123)
  - parallel_track: emit-size
  - scope: `/std/text/view` `readTextInto` and `writeText` and `/std/os` `makeDirectories` work on the VM (`primevm`, `primec --emit=vm`) but not in a compiled program: `primec --emit=native` refuses `readTextInto` (`string heap function is not available on the native backend yet`) and an optexe build links `_ps_os_make_directories`, which the headless/UI link does not provide (`Undefined symbols ... _ps_os_make_directories`). A program such as the editor, which is also built as a compiled program (tests/NativeUiTests.cmake), therefore cannot call `/std/outline_metadata` `load_metadata` and `save_metadata`; TODO-7123 reads and writes `.ps/metadata.json` with `ps_ui_read_text` and `ps_ui_write_text` instead. Make the file functions of those two modules available to the native backend and to an optexe link (the shim `stdlib/std/os/os_posix.cpp` already holds the `ps_os_*` functions), or document which backends have them in docs/spec/stdlib-reference.md.
  - repro: a program that calls `load_metadata(folder.view())` (import /std/outline_metadata/*) and is built with `primec --emit=native` or `scripts/build_native_app.sh --backend headless`; the editor of TODO-7123 with `load_metadata` in `refreshReview` fails in `native_ui_compiled_editor_native` and `native_ui_compiled_editor_headless` with the two messages above.
  - acceptance:
    - the repro compiles and runs on the VM, the native backend and optexe with the same output
    - the stdlib reference says which backends the file functions have
  - stop_rule: the file functions named above; no other string-heap function.

- [~] TODO-6859: Switch `IrLowerer` to consume `HirModule` and delete duplicated AST type/method/template re-inference helpers
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Migrate `src/ir_lowerer/` to lower directly from `HirModule` instead of re-inferring types, overloads, method targets, and template strings from raw AST nodes. Delete the duplicated inference and resolution layers (`IrLowererSetupTypeReturnKindHelpers.cpp`, `IrLowererSetupTypeMethodCallResolution.cpp`, `IrLowererBindingTypeHelpers.cpp`, `IrLowererLowerInferenceFallbackSetup.cpp`, `IrLowererUninitializedStructInference.cpp`, `IrLowererUninitializedTypeHelpers.cpp`, etc.) and replace string-based `SemanticProgram` lookups with direct HIR reads.
  - acceptance:
    - `IrLowerer` takes `const HirModule &` with no fallback AST type/overload/template re-inference
    - duplicated inference/resolution `.cpp` files in `src/ir_lowerer/` are deleted
    - full release gate green
  - stop_rule: `IrLowerer` HIR migration and deletion of duplicated semantic-resolution helpers only.

- [~] TODO-6860: Define typed SSA/CFG IR (`SsaModule`, blocks/phis, explicit value types) and verifier
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Introduce a typed SSA/CFG intermediate representation (`SsaModule`, `SsaFunction`, `SsaBlock` with block parameters / phi nodes, `SsaValue` with explicit `i32`/`i64`/`u64`/`u8`/`f32`/`f64`/`bool`/`ptr` types, explicit terminators `br`/`cond_br`/`ret`/`trap`), a dominance/type verifier, text printer/serializer, and a translator between PSIR and `SsaModule` so the new IR can be validated incrementally against existing programs.
  - acceptance:
    - `SsaModule` verifier enforces dominance, block-parameter arity/type matching, and well-typed operands on every instruction
    - existing compile-run/IR test corpus round-trips cleanly through `SsaModule` verification
    - full release gate green
  - stop_rule: `SsaModule` types, verifier, printer, and PSIR bridge only; optimizer and backend cutover are `TODO-6861` and `TODO-6862`.

- [~] TODO-6861: Port IR optimizer passes onto typed SSA IR and delete on-demand `IrCfg` stack-depth reconstruction
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6860
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Port the IR optimization pipeline (`const-fold`, `cfg-simplify`, `peephole`, `dead-store`, `copy-prop`, `local-sroa`, `loop-rotate`, `if-convert`, and `IrInliner`) to run natively on `SsaModule` instead of reconstructing basic blocks and operand-stack depths on flat PSIR bytecode via `IrCfg`. Retire the stack-bytecode versions of those passes once differential optimization checks pass.
  - acceptance:
    - `scripts/differential_opt_check.py` and all optimizer unit tests pass on `SsaModule` passes
    - on-demand `IrCfg` stack-depth reconstruction is removed from the optimizer pipeline
    - benchmark suite shows equal or better code quality and compile time; full release gate green
  - stop_rule: optimizer pass migration to `SsaModule` only; backend lowering cutover is `TODO-6862`.

- [~] TODO-6862: Lower typed SSA IR directly to VM, `optcpp`, Wasm, and native regalloc (retiring `IrVirtualRegister` and wrap opcodes)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6861
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Connect `SsaModule` directly to `IrToOptCppEmitter`, `WasmEmitter`, native ARM64/x86_64 register allocation, and a thin SSA-to-VM-bytecode emitter (keeping the VM's fast stack/register execution format as a backend target rather than the compiler's middle-end IR). Delete the separate `IrVirtualRegister` layer (`src/ir/IrVirtualRegister*.cpp`) and eliminate explicit `SextI32`/`ZextU8` wrap opcodes in favor of typed SSA operations.
  - acceptance:
    - all backends emit directly from `SsaModule` and pass the full backend parity and program matrix suites
    - `src/ir/IrVirtualRegister*.cpp` is deleted
    - full release gate green
  - stop_rule: backend cutover to `SsaModule` and deletion of `IrVirtualRegister` only.

- [~] TODO-6866: Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Pure numeric semantics (`IrPureSemantics.h`) are currently re-implemented independently in `VmFastKernel.cpp`, `IrToOptCppEmitter.cpp`, ARM64 stack + regalloc, x86_64 stack + regalloc, and `WasmEmitter.cpp`, causing recurring drift (wrapping arithmetic, `INT64_MIN / -1`, div-by-zero traps, float-to-int saturation/NaN). Route `VmFastKernel` directly through `IrPureSemantics.h` helpers, add a single exhaustive edge-case conformance test matrix covering every backend, and collapse/retire duplicated native stack-template arithmetic/conversion helpers where the regalloc emitter already covers the opcodes (coordinating with `TODO-6051` and `TODO-6059`).
  - acceptance:
    - `VmFastKernel` calls `IrPureSemantics.h` helpers instead of duplicating numeric logic
    - exhaustive numeric edge-case matrix (`INT64_MIN / -1`, `x / 0`, `NaN`/`Inf`/negative/overflow float-to-int, `i32`/`u8` wrap) runs across VM, `optcpp`, Wasm, and native backends
    - duplicated stack-template emission code in `src/native_emitter/` is reduced cleanly; full release gate green
  - stop_rule: numeric semantics unification and native stack-template deduplication only.

- [~] TODO-6867: Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - scope: `src/native_emitter/NativeEmitterInternalsArm64*` hand-assembles a separate raw-pointer pooled allocator in machine code with Darwin-hardcoded `pthread_mutex_t`/`pthread_cond_t` signatures (`0x32AAABA7`/`0x3CB0B1BB`, `NativeEmitterInternalsArm64Encodings.h:158-159`) and `MRS TPIDRRO_EL0` TLS, diverging from the shared `VmHeapArenas` / `VmHeapCore` memory model used by VM, JIT, and `optcpp`. Extract a small C-ABI runtime library (`libprimestruct_rt`) exposing allocation/free/realloc/text/sync primitives backed by the shared heap implementation and have native ARM64 (and x86_64) emit calls into it instead of hand-assembling OS-specific allocator/mutex internals.
  - acceptance:
    - ARM64 native executables link against the shared runtime ABI for heap/text/sync operations with no hardcoded Darwin pthread struct signatures in machine code
    - native threading, heap, and benchmark suites pass with no regression beyond budget
    - full release gate green
  - stop_rule: shared C-ABI runtime extraction and ARM64 native cutover only.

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
    - `scripts/check_spec_docs.py` and `./scripts/compile.sh --release` pass cleanly
  - stop_rule: directory relocation and path updates only; no app or compiler behavior changes.

- [ ] TODO-6872: Reorganize flat `docs/` into Diátaxis categories (`spec/`, `guides/`, `architecture/`, `roadmap/`)
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 1 (docs organization)
  - parallel_track: repo-architecture
  - scope: `docs/` currently contains 61 flat markdown/TSV files mixing normative specs, contributor guides, design plans, historical inventories, and task tracking. Organize `docs/` into `docs/spec/` (existing normative spec), `docs/guides/` (`CodeExamples.md`, `Embedding.md`, `Coding_Guidelines.md`, `TestWatchdog.md`, etc.), `docs/architecture/` (ADRs and active design plans), and `docs/roadmap/` (`todo.md`, `todo_finished.md`, `todo_archive/`, `todo_log.md`, `failing_tests.md`, inventories/TSVs), keeping `docs/PrimeStruct.md` as the top-level doc index. Update `scripts/check_spec_docs.py`, `scripts/check_todo_references.py`, `scripts/archive_todo_finished.py`, `scripts/check_failing_tests_doc.py`, `AGENTS.md`, and cross-doc links. Coordinates with `TODO-6869` for `Hsk1*` docs.
  - acceptance:
    - top-level `docs/` contains only the index (`PrimeStruct.md`) and the four category directories (`spec/`, `guides/`, `architecture/`, `roadmap/`)
    - `scripts/check_spec_docs.py`, `scripts/check_todo_references.py`, `scripts/check_failing_tests_doc.py`, and `scripts/archive_todo_finished.py` pass with updated paths
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: documentation reorganization and link/tooling path updates only; no semantic spec edits.

- [ ] TODO-6873: Categorize `scripts/` into `dev/`, `checks/`, `packaging/`, `demos/`, and `codegen/` with root compatibility entrypoints
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 1 (scripts organization)
  - parallel_track: repo-architecture
  - scope: `scripts/` currently has 94 flat files mixing human dev entrypoints, 30+ CI architecture checks, app bundlers, demo runners, and code generators. Group scripts into `scripts/dev/` (`benchmark.sh`, `code_coverage.sh`, `lines_of_code.sh`, `test_count.sh`, etc.), `scripts/checks/` (all `check_*.py` and their allowlists/waivers), `scripts/packaging/` (`bundle_macos_app.sh`, `build_ios_embed.sh`, `make_app_icon.py`, etc.), `scripts/demos/` (`run_*_spinning_cube*.sh`, `run_canonical_*.sh`), and `scripts/codegen/` (`generate_*.py`). Keep `./scripts/compile.sh` at its existing path and contract per `AGENTS.md`, and update all CMake, CTest, `tests/scripts/`, CI, and doc references. Coordinates with `TODO-6868` and `TODO-6869`.
  - acceptance:
    - `scripts/` is organized into `dev/`, `checks/`, `packaging/`, `demos/`, `codegen/`, and `refactor/` with `./scripts/compile.sh` preserved unchanged in contract
    - all script self-tests under `tests/scripts/` and all CTest script checks pass
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: script categorization and caller path updates only; no changes to check thresholds or build behavior.

- [ ] TODO-6874: Replace hand-maintained `PrimeStructManaged*Suites.cmake` shard ranges with automated test-shard generation
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 2 (build & test ergonomics)
  - parallel_track: repo-architecture
  - scope: Nine `cmake/PrimeStructManaged*Suites.cmake` files manually track `TOTAL_CASES` and `RANGE_LAST` shard bounds, causing registration churn every time a test case is added or removed. Replace manual shard range math with a deterministic shard generator (or CMake-time/script-synced manifest driven by doctest `--list-test-cases`) so adding or removing a `TEST_CASE` no longer requires hand-editing shard tables, while preserving parallel CTest balance and `check_test_registration.py` guarantees.
  - acceptance:
    - manual `TOTAL_CASES`/`RANGE_LAST` edits are no longer required across `cmake/PrimeStructManaged*Suites.cmake`
    - `scripts/check_test_registration.py` and `PrimeStruct_test_inventory` pass with zero dropped or duplicated cases
    - `./scripts/compile.sh --release` passes with no wall-time regression
  - stop_rule: test-shard registration automation only; no changes to test assertions.

- [ ] TODO-6875: Firewall public vs. private headers by moving 78 internal `include/primec/ir_lowerer/` headers into `src/ir_lowerer/` and `include/primec/testing/` into `tests/support/`
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (header firewall)
  - parallel_track: repo-architecture
  - scope: `include/primec/ir_lowerer/` currently exposes 78 private lowering headers in the public include root, and `include/primec/testing/` exposes 17 test-only headers alongside production APIs. Move internal lowering headers beside their `.cpp` files under `src/ir_lowerer/` (keeping only genuine cross-component entrypoints like `IrLowerer.h` public), move `include/primec/testing/` into `tests/support/`, and enforce `PRIVATE` include directories in CMake so downstream libraries cannot include private headers.
  - acceptance:
    - `include/primec/ir_lowerer/` contains only public lowerer entrypoints (or `IrLowerer.h` lives under `include/primec/ir/`) and `include/primec/testing/` is relocated to `tests/support/`
    - `scripts/check_include_layers.py` passes with a smaller or empty allowlist
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: header relocation and CMake `PUBLIC`/`PRIVATE` include-dir tightening only; no functional compiler changes.

- [ ] TODO-6876: Unify top-level `compiler/` and `runtime/` component topology (`compiler/{support,syntax,sema,ir,backends,driver,bin}` and `runtime/{vm,embed,ui}`)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6875
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (component monorepo)
  - parallel_track: repo-architecture
  - scope: Consolidate scattered sibling directories into self-contained component directories, each owning its own `CMakeLists.txt`, `include/` (public API), and `src/` (implementation + private headers): group `text_filter`, `parser`, `ast`, and `frontend` under `compiler/syntax/`; group `backend`, `native_emitter`, and `wasm_emitter` under `compiler/backends/{registry,cpp,opt_cpp,glsl,native,wasm}/`; group `support`, `semantics`, `ir` + `ir_lowerer`, `pipeline`, and `bin/main.cpp` under `compiler/`; and group `runtime` (+ `primevm_main.cpp`), `embed`, and `ui` (+ `native_ui_headless_runner`) under `runtime/{vm,embed,ui}/`. Shrink root `CMakeLists.txt` to top-level options and `add_subdirectory()` orchestration. Preserve history with `git mv`.
  - acceptance:
    - all compiler and runtime targets build from their self-contained `compiler/*` and `runtime/*` subdirectories
    - root `CMakeLists.txt` is <= 200 lines
    - all existing library/executable target names and install exports remain intact; `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory and CMake component reorganization via `git mv` only; no semantic or codegen changes.

- [ ] TODO-6877: Upgrade `check_include_layers.py` into a manifest-driven full-DAG architectural firewall (`architecture.toml`)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (architecture-as-code)
  - parallel_track: repo-architecture
  - scope: `scripts/check_include_layers.py` currently checks only a narrow subset of boundaries (`include -> src`, `src -> tests`, `ir_lowerer -> semantics`, `tests -> src`). Define the complete component dependency DAG (`support -> syntax -> sema -> ir -> backends -> driver`, `ir -> runtime/vm`, etc.) in a single declarative `architecture.toml` manifest and upgrade `check_include_layers.py` to validate both `#include` edges and CMake `target_link_libraries` edges against it, with unit tests under `tests/scripts/`.
  - acceptance:
    - `architecture.toml` declares every `compiler/*` and `runtime/*` component and its allowed upstream dependencies
    - `check_include_layers.py` validates both `#include` and CMake link edges against `architecture.toml` and fails on any undeclared reverse or cross-layer dependency
    - script self-tests and `./scripts/compile.sh --release` pass cleanly
  - stop_rule: manifest and layer-checker enforcement only; no new compiler features.

- [ ] TODO-6878: Decompose the 394-file `sema` megadir into cohesive domain subdirectories
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 4 (megadir decomposition)
  - parallel_track: repo-architecture
  - scope: `src/semantics/` (relocated to `compiler/sema/src/` by `TODO-6876`) holds 394 flat files with zero subdirectories, relying on long filename prefixes for grouping. Subdivide it via `git mv` into cohesive domain directories (`core/`, `expr/`, `inference/`, `statements/`, `monomorph/`, `reflection/`, `effects/`, `product/`), updating `compiler/sema/CMakeLists.txt`, internal includes, and `check_source_file_sizes.py` / `check_include_layers.py` paths.
  - acceptance:
    - zero flat `.cpp` sprawl remains at the root of `compiler/sema/src/`; every file belongs to a named domain subdirectory
    - `git log --follow` preserves history via `git mv`
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory subdivision via `git mv` and build/include path updates only; no validator logic changes.

- [ ] TODO-6879: Decompose the 222-file `ir_lowerer` megadir into cohesive domain subdirectories
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 4 (megadir decomposition)
  - parallel_track: repo-architecture
  - scope: `src/ir_lowerer/` (relocated to `compiler/ir/lowerer/` by `TODO-6876`) holds 222 flat files with zero subdirectories. Subdivide it via `git mv` into cohesive domain directories (`core/`, `expr/`, `calls/`, `types/`, `flow/`), updating `compiler/ir/CMakeLists.txt`, internal includes, and guardrail paths.
  - acceptance:
    - zero flat `.cpp` sprawl remains at the root of `compiler/ir/lowerer/`; every file belongs to a named domain subdirectory
    - `git log --follow` preserves history via `git mv`
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory subdivision via `git mv` and build/include path updates only; no lowering logic changes.

# PrimeStruct TODO Log

## Purpose

This file is the live open-work queue for PrimeStruct.

- Keep only open work here: `[ ]` queued or `[~]` in progress.
- Move completed work to `docs/todo_finished.md` (below its marker), then run
  `python3 scripts/archive_todo_finished.py`: it files the block verbatim under
  `docs/todo_archive/` and regenerates the index (`grep TODO-NNNN
  docs/todo_finished.md` finds the archive file).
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
    oldest reproducible failure first, and keep `docs/todo.md` aligned with the
    active test-fix work.
14. Every release test run must record any failing cases in
    `docs/failing_tests.md` before broader work continues.
15. When completing a task, mark it `[x]`, add `finished_at` plus a short
    evidence note, move the full block below the marker in `docs/todo_finished.md`,
    run `scripts/archive_todo_finished.py` (moves it into
    `docs/todo_archive/<YYYY-MM>.md` and regenerates the index), and remove
    it from this file.
16. This file is read fresh by an LLM agent each session, not browsed by a
    human - optimize for grep-ability over prose. Keep each task block to
    its current state (scope/acceptance/stop_rule), not a narrative history.
    Dated investigation/progress notes go in `docs/todo_log.md` instead,
    under that task's own `## TODO-XXXX` heading - when a task closes, fold
    whatever's still relevant into its `docs/todo_finished.md` resolution
    note and delete its `docs/todo_log.md` section.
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

Dated investigation history for this task goes in `docs/todo_log.md` under
a matching `## TODO-<id>` heading, not inline here.

## Open Tasks

### Queue Summary

Generated from each task block's own `status`/`parallel_track` fields -
re-derive after editing any block rather than hand-editing this table out
of sync with them.

| ID | Title | Status | Track |
| --- | --- | --- | --- |
| TODO-6389 | Each document window draws its own copy of the box view | ready | dev-box-view |
| TODO-6396 | A display click or resize on the AppKit backend names the window of the last display made | ready | dev-box-view |
| TODO-6390 | A snapshot run's picture costs 23 to 35 MB of the process's peak footprint | ready | editor-memory |
| TODO-6377 | The snapshot says which function and instruction allocated each heap block | ready | dev-vm-ownership |
| TODO-6340 | The VM inspector v1 is part of development mode | ready | dev-vm-inspector |
| TODO-6365 | `ps_ui_open_panel` shows a real panel in a snapshot run that gives no answer | ready | ui-panel-snapshot |
| TODO-6359 | The HTTPS benchmark numbers are repeated on an idle machine | ready | https-bench |
| TODO-6367 | One real Let's Encrypt staging certificate is obtained and renewed on a public machine | ready | https-acme |
| TODO-6393 | The first ctest abort of TODO-6380 (49 results, then `Errors while running CTest`) is still unexplained | deferred | test-stability |
| TODO-5752 | x86_64 native and the Linux JIT take the address ABI of real calls | deferred | native-real-calls |
| TODO-6438 | Audio playback and a microphone so listening and speech evidence can leave pending | deferred | hsk1-tutor |
| TODO-6446 | Listening items play Mandarin through the browser's speech synthesis | deferred | hsk1-tutor |
| TODO-6563 | A native speaker reads word groups 1 to 5 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6716 | A native speaker reads word groups 6 to 29 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6888 | A native speaker reads the contrast pairs, usage notes and templates of 2026-12-07 | deferred | hsk1-tutor |
| TODO-7018 | The StepByStep build and route CTest entries add about 700 s to a loaded gate | blocked | hsk1-tutor |
| TODO-6612 | The sentence tags were derived by rules and have not been read by a person | deferred | hsk1-tutor |
| TODO-6427 | A program with a large constant table emits megabytes of C++ and compiles for minutes | ready | emit-size |
| TODO-7151 | The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines | ready | emit-size |
| TODO-7160 | `readTextInto`, `writeText` and `makeDirectories` do not run in a program compiled with the native backend or optexe | ready | emit-size |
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
| TODO-6082 | `borrowed binding: v (root: v, sink: v)` names the sink | deferred | diagnostics-borrow-sink |
| TODO-6085 | The semantics validator uses the shared demangle helper | blocked | diagnostics-demangle-semantics |
| TODO-6067 | x86_64 native emits FMA3 `vfmadd231sd` and `vfmadd231ss` | deferred | stdlib-math-fma |
| TODO-5545 | Record the macOS AppKit manual smoke checklist | deferred | native-ui-macos-manual |
| TODO-6019 | PrimeScroll built by `make.prime` starts as fast as the script's, measured by a person | ready | build-dogfood |
| TODO-5932 | Libraries carry back-end code | deferred | lib-backend |
| TODO-6276 | `optexe` libraries carry a C++ unit | deferred | lib-backend |
| TODO-6277 | Native libraries are object files joined by a linker | deferred | lib-backend |
| TODO-6306 | Ending and reusing a native string arena costs two system calls | deferred | native-arena-stale-text |
| TODO-6318 | x86_64 native and the JIT emit `CallIndirect` | ready | lib-shapes-backends |
| TODO-6315 | The expansion of indirect calls is deleted | blocked | lib-shapes-backends |
| TODO-5987 | The lowerer's include-only fragments become components | ready | lowerer-fragments |
| TODO-5973 | SoA rewrite passes share one context and one walker | ready | reuse-soa-rewrites |
| TODO-5976 | The semantic product publishes parsed types, and the lowerer stops re-parsing type text | deferred | reuse-type-model |
| TODO-5977 | Semantics diagnostics go through one builder | deferred | reuse-diagnostic-builder |
| TODO-6859 | Switch `IrLowerer` to consume `HirModule` and delete duplicated AST type/method/template re-inference helpers | ready | gemini-audit |
| TODO-6860 | Define typed SSA/CFG IR (`SsaModule`, blocks/phis, explicit value types) and verifier | ready | gemini-audit |
| TODO-6861 | Port IR optimizer passes onto typed SSA IR and delete on-demand `IrCfg` stack-depth reconstruction | blocked | gemini-audit |
| TODO-6862 | Lower typed SSA IR directly to VM, `optcpp`, Wasm, and native regalloc (retiring `IrVirtualRegister` and wrap opcodes) | blocked | gemini-audit |
| TODO-6866 | Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths | ready | gemini-audit |
| TODO-6867 | Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI | ready | gemini-audit |
| TODO-6871 | Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/` | ready | repo-architecture |
| TODO-6872 | Reorganize flat `docs/` into Diátaxis categories (`spec/`, `guides/`, `architecture/`, `roadmap/`) | ready | repo-architecture |
| TODO-6873 | Categorize `scripts/` into `dev/`, `checks/`, `packaging/`, `demos/`, and `codegen/` with root compatibility entrypoints | ready | repo-architecture |
| TODO-6874 | Replace hand-maintained `PrimeStructManaged*Suites.cmake` shard ranges with automated test-shard generation | ready | repo-architecture |
| TODO-6875 | Firewall public vs. private headers by moving 78 internal `include/primec/ir_lowerer/` headers into `src/ir_lowerer/` and `include/primec/testing/` into `tests/support/` | ready | repo-architecture |
| TODO-6876 | Unify top-level `compiler/` and `runtime/` component topology (`compiler/{support,syntax,sema,ir,backends,driver,bin}` and `runtime/{vm,embed,ui}`) | blocked | repo-architecture |
| TODO-6877 | Upgrade `check_include_layers.py` into a manifest-driven full-DAG architectural firewall (`architecture.toml`) | blocked | repo-architecture |
| TODO-6878 | Decompose the 394-file `sema` megadir into cohesive domain subdirectories | blocked | repo-architecture |
| TODO-6879 | Decompose the 222-file `ir_lowerer` megadir into cohesive domain subdirectories | blocked | repo-architecture |
| TODO-7064 | `File<Mode>(path)` in a template instance in the `/File` namespace is not lowered | ready | file-surface |
| TODO-7065 | Opening a `File` with `/std/result` imported fails on the VM | ready | file-surface |
| TODO-7127 | Outlines are compared into change classes | blocked | dev-ide-7 |
| TODO-7128 | The change lens compares against a base outline | blocked | dev-ide-7 |
| TODO-7129 | `--dump-stage` can be limited to one definition path | blocked | dev-ide-8 |
| TODO-7130 | The editor shows the lowered form of the leaf under the cursor | blocked | dev-ide-8 |
| TODO-7131 | The raise lint reports literal suffixes and canonical operator calls with a safe fix | blocked | dev-ide-9 |
| TODO-7132 | The raise lint covers indexing, control flow, call spelling, binding types and template arguments | blocked | dev-ide-9 |
| TODO-7133 | The outline counts raisable constructs and the level lens colors boxes by them | blocked | dev-ide-9 |
| TODO-7134 | `[test]` marks a definition as a test and `primec --test` runs the tests on the VM | blocked | dev-ide-10 |
| TODO-7135 | A test run counts instruction hits per definition | blocked | dev-ide-10 |
| TODO-7136 | The outline merges coverage and the coverage lens shows the tests that reach a box | blocked | dev-ide-10 |
| TODO-7137 | `ensure(...)` is the postcondition form next to `require(...)` and is checked at run time | blocked | dev-ide-11 |
| TODO-7138 | The trust lens colors boxes up to Contracted | blocked | dev-ide-11 |
| TODO-7139 | The review queue lists impure, unreviewed boxes with trust None or Tested | blocked | dev-ide-11 |
| TODO-7140 | A formatter writes one canonical surface spelling | blocked | dev-ide-12 |
| TODO-7141 | The formatter reports through diagnostics and the editor can format a document | blocked | dev-ide-12 |

### Ready Now

- TODO-5603 (startup): the real-launch baseline, measured by a person
- TODO-6871 (repo-architecture): Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/`
- TODO-7151 (emit-size): The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines

### Immediate Next 10

1. TODO-5603
2. TODO-6871
3. TODO-7151

### Priority Lanes

- HTTPS (docs/WebAppsPlan.md, HTTPS; decided 2026-12-01: OpenSSL 3, ACME from the first version): TODO-6343 (TLS server sockets) and TODO-6346 (JSON parser) landed; TODO-6344 (HTTPS in `serve`) landed; TODO-6345 (TLS client and HTTPS client) landed; TODO-6359 (idle-machine HTTPS benchmark) is ready outside Ready Now; TODO-6347 (ACME manager) landed; TODO-6348 (example, `todo_web` with a domain) landed; TODO-6391 (two modules' `Writer` clash) is split: the user-side diagnostic is pinned, TODO-6938 (a stdlib module's `Writer` means its own import) and TODO-6939 (drop the full-path workaround) landed; TODO-6368 (bad-nonce test) landed; TODO-6367 (a person checks one real staging certificate) is ready outside Ready Now
- Development mode of the editor, first (docs/AiWorkflowPlan.md, docs/VmInspectorPlan.md; decided 2026-12-01: a mode of the text editor shown only for an opened PrimeStruct project, drawn with native UI components, Metal only for complicated graphics): TODO-6333 (outline) landed; TODO-6336 (display description) landed; TODO-6334 (folder ABI) landed; TODO-6341 (Open Folder with a file tree) landed; TODO-6338 (VM snapshot) landed; TODO-6371 (the lowerer names locals) landed; TODO-6373 (named parameters of an inlined call, hidden address slot of a struct local) landed; TODO-6339 (heap owners and types) landed; TODO-6372 (compiled-program snapshot goldens) landed; TODO-6335 (a project folder turns on the mode) landed; TODO-6377 (allocation table), TODO-6382 (outline rebuild process) landed, TODO-6337 (box view v1) and TODO-6388 (the box view follows the width of its area) landed, TODO-6340 (inspector v1)
- Editor memory (markdown preview; asked 2026-12-02): TODO-6385 (memory report with the web process) landed; TODO-6386 (preview updates in place) landed; TODO-6387 (fixed cost of a markdown window) landed with the cost recorded as AppKit's own; TODO-6390 (the snapshot picture's own memory) is ready outside Ready Now
- Startup, first (docs/NativeUiPlan.md section 1, "Where a launch goes"): TODO-5603, TODO-5821
- Native PrimeScroll, direct native backend (docs/NativeUiPlan.md): deferred TODO-6306 (the cost of protecting arena regions)
- Native UI (docs/NativeUiPlan.md): bytecode size (TODO-6233 benchmark, TODO-6240 VM target and TODO-6232 source units landed; TODO-5536 closed 2026-11-30); ready outside Ready Now  (the inline report) (the backend contract test) (shortcut parsing); deferred TODO-5533 (Windows and Linux backends, platform scope to decide)
- Effects (docs/spec/language-core.md, Effects): option B (an unannotated callee declares the default set) landed with `effects(none)`, the annotated stdlib and the call-site rule; TODO-6231 (inference, analysis only) landed
- Build system (docs/BuildSystemPlan.md; after the startup lane): TODO-6019
- Modules and libraries (docs/ModulesAndLibrariesPlan.md; after the startup lane): TODO-5933 (`ScriptEngine::addLibrary`) and TODO-6216 (the source-hash compiler build id) landed; TODO-6218 (a link merges only the functions the program reaches) landed; TODO-6217 (`Script::libraries()` and the records in the bytecode) landed; deferred TODO-6219 (the check of the records at load, the options wait for the owner); TODO-6032 (`string` and `Pointer<T>` results) landed; deferred TODO-5932 (back-end code in libraries:  measured the library part of `/std/http` at 0.55 to 0.6 s, under the owner's 1 s trigger, so B does not pay yet; TODO-6276 `optexe` unit and TODO-6277 native stay deferred), TODO-6173 (a borrowed sum parameter, refused as a library root with its rule named) landed, TODO-6213 (the named refusal of sum, `Result` and error struct results) landed, TODO-6222 (a public `[sum]` in the interface and a sum result, option A) landed, TODO-6214 (`vector<T>` results), TODO-6215 (collections-root rule for library roots) and TODO-6223 (packed `Result` and error struct results) landed
- Backend parity:  (Wasm control-flow pattern of two file programs) (Wasm `PrintArgv` fault text); deferred TODO-6182 (Wasm file open errors) (Wasm string heap, byte operations, literals, arguments and `LoadStringLength` landed), TODO-6180 and TODO-6331 (Wasm formatting and parsing of floats) landed, TODO-6059, TODO-6051, TODO-6142 (Linux recursion depths) (Wasm concurrency)
- Frontend and diagnostics (split from TODO-5520): deferred TODO-6082, TODO-6085 (a different receiver text in worker query facts), TODO-6207 (the bare `push` on a stdlib `Vector` has no position)
- Fused `fma` (IR opcodes `FmaF32` and `FmaF64`, done on the VM, the C++ emitters, arm64 native and GLSL): deferred TODO-6067 (x86_64 native FMA3, needs an x86_64 machine) (Wasm exact emulation)
- macOS support: TODO-5545 (needs macOS)
- Optimizing backends (docs/OptimizingBackendsPlan.md): flags ; IR dump ; benchmarks ; test matrix; VM speed ; passes ; real calls TODO-5752
- Multithreading (docs/MultithreadingPrototype.md, Threads For Real; docs/WebAppsPlan.md, Concurrency; after the startup lane): TODO-5872; sessions:  (`Request.cookie`) (`setCookie`) (`randomHex`); TODO-5806 (sessions, option A) is done in TODO-6374 (store with expiry), TODO-6375 (handler API) and TODO-6376 (`todo_web` visit counter and docs); TODO-6400 (a cap on the store) is done
- Code reuse (docs/CodeReusePlan.md; two at a time under rule 18): TODO-5973; deferred TODO-5976, TODO-5977
- Lifecycle slots (outside Ready Now): the slots of `map` and `soa` values (`Mutex<map<K, V>>`) landed; found with them and ready: TODO-6349 (a `soa<T>` local leaks its column), TODO-6350 (`count` of a `Reference<soa<T>>`), TODO-6351 (a `Reference<soa<T>>` parameter's identity), TODO-6352 (`.at` on a borrowed map), TODO-6353 (`contains` in a condition), TODO-6354 (`.at` on a taken map)
- Gemini independent audit (`parallel_track: gemini-audit`, claimed by `gemini-audit`): memory safety/UB (TODO-6836..TODO-6839 landed), semantics/effects/borrow soundness (TODO-6840..TODO-6845 landed), IR/optimizer/native correctness (TODO-6846..TODO-6850 landed), frontend/lexer/import/text-filter bugs and TokenTree pipeline (TODO-6851..TODO-6854 landed), C++ backend consolidation and explicit arena cleanup (TODO-6855, TODO-6856 landed), AppKit unit split (`TODO-6865` landed), CMake modularization and scratch cleanup (`TODO-6868` landed), HSK1 doc/script isolation (`TODO-6869` landed), compact `Expr` + `SymbolId`/`TypeId` (`TODO-6857` landed), typed HIR boundary (`TODO-6858` landed, `TODO-6859` ready next), and remaining architectural consolidation (TODO-6860..6862 typed SSA/CFG IR, TODO-6863..TODO-6864 landed, TODO-6866..6867 unified backend semantics and shared native runtime ABI). Overlapping pre-existing items remain on their original tracks (TODO-6411 landed): TODO-6051, TODO-6059, TODO-5976, TODO-5987.
- Repository architecture moonshot (`parallel_track: repo-architecture`): Phase 0 hygiene (`TODO-6870` landed), Phase 1 domain decoupling and docs/scripts organization (`TODO-6871` in Ready Now; `TODO-6872`, `TODO-6873` ready outside Ready Now), Phase 2 automated test-shard registration (`TODO-6874` ready outside Ready Now), Phase 3 public/private header firewall and unified `compiler/` + `runtime/` topology (`TODO-6875` ready outside Ready Now, `TODO-6876` blocked on `TODO-6875`, `TODO-6877` full-DAG `architecture.toml` firewall blocked on `TODO-6876`), and Phase 4 megadir decomposition (`TODO-6878` `sema` and `TODO-6879` `ir_lowerer`, both blocked on `TODO-6876`).
- IDE slices 5 to 12 of docs/AiWorkflowPlan.md, section 9 (filed 2026-12-09; each leaf is `blocked` on its predecessor, in slice order): slice 5 TODO-7120 (canonical hashes, in Ready Now), TODO-7121 (lens selector and structure lens), TODO-7122 (project metadata), TODO-7123 (Reviewed mark, stale summaries); slice 6 TODO-7124 (purity in the outline), TODO-7125 (purity lens), TODO-7126 (`[pure]`); slice 7 TODO-7127 (change classes), TODO-7128 (change lens); slice 8 TODO-7129 (`--dump-definition`), TODO-7130 (lowered pane); slice 9 TODO-7131 and TODO-7132 (raise lint), TODO-7133 (level lens, fix all); slice 10 TODO-7134 (`[test]`), TODO-7135 (coverage counts), TODO-7136 (coverage lens); slice 11 TODO-7137 (`ensure`), TODO-7138 (trust lens), TODO-7139 (review queue); slice 12 TODO-7140 (formatter), TODO-7141 (format diagnostics, editor action). Slice 13 has no leaves. Decisions needed: TODO-7123 (who computes `stale`), TODO-7126 (namespace transforms), TODO-7128 (the base besides the last commit), TODO-7137 (a contract change is breaking), TODO-7140 (comments)
- HSK 1 tutor — text/non-audio quality first (`parallel_track: hsk1-tutor`, before AI audio and video): content & curriculum depth (`TODO-6950`, `TODO-6951` multi-turn roleplay for 15 tasks; `TODO-6952` imageFillers/templates/difficulty-4/item leaks; `TODO-6953` pragmatics & confusables; `TODO-6964` real-world reading artifacts; `TODO-6965` 246 recognition characters & component drills; `TODO-6966` assessment SC3/SC4, early-group bands & Level 5 rubric check), interactive text UX (`TODO-6954` stroke tracing; `TODO-6955` interactive pinyin chart; `TODO-6956` first-visit onboarding; `TODO-6957` tutor rhythm/Close/shortcuts/IME; `TODO-6958` story reader popover & multi-question feedback; `TODO-6959` `/words` & `/progress` redesign; `TODO-6967` passwordless cross-device sync code). Deferred until text is nailed / native review: `TODO-6438`, `TODO-6446`, `TODO-6563`, `TODO-6716`, `TODO-6888`, `TODO-6612`.

### Execution Queue

Run `ready` leaves in the order listed under Immediate Next 10: the leaves that fix leaks and lifecycle (TODO-5853) first. Ready outside Ready Now (the cap is eight): TODO-6019 (a person measures startup), TODO-6198 (a `Slice` built over any pointer), TODO-6234 (the inline report), TODO-6238 (the native UI contract test), TODO-6239 (shortcut parsing); the Wasm leaf found by the Wasm matrix config that is still ready: TODO-6141 (the heap; TODO-6124 tracks it) and TODO-6320 (the first of the three Wasm concurrency leaves of TODO-6128; TODO-6321 atomics and TODO-6322 locks and channels follow it). Decided 2026-11-20 by the owner; each block carries its `decision:` line. Lanes are independent except where a leaf names `blocked_on`; `Ready Now` is capped at eight.

Multithreading (docs/MultithreadingPrototype.md, Threads For Real), after the startup lane (TODO-5772 is done); not above them in Ready Now or Immediate Next 10. In this order (TODO-5792 and TODO-5835, VM tasks and their lowering, are done, and so are TODO-5793, byte-region checks without a map search, TODO-5794, `optexe` per-thread heap arenas, TODO-5795, `optexe` threads for `[spawn]`, `Atomic<i32>` and `Atomic<i64>` in `/std/sync`, TODO-5797, `Mutex<T>` with `locked(body)`, TODO-5846, `optexe` faults when every task waits, TODO-5798, bounded `Channel<T>`, TODO-5656, the atomic `SharedString` owner count, TODO-5802, `serveWorkers`, and TODO-5803, the apps on workers, measured, and the `SharedString` count inside the text block, are done): arm64 native is done: TODO-5799 (pthreads; TODO-5942, TODO-5943), TODO-5800 (per-thread heaps) and TODO-5801 (atomics, `Mutex`, `Channel`; TODO-5950, TODO-5951). TODO-5799 is done, and TODO-5893 (an unused `/std/tuple/*` import is reported as an unknown import path) is done too, and TODO-5894 (tuple destructuring and the destructured multi-wait inside a nested block are expanded; TODO-5849, each destructured multi-wait binding has its own result type, is done) is done too, and TODO-5847 (spawned calls with builtin `map<K, V>` or owned sum parameters or results run as tasks, done with TODO-5994, `wait(t).count()` of a stdlib `Vector` result waits twice, is done; TODO-5992, builtin `vector<T>` parameters and results, TODO-5993, the stdlib `Vector` and `Map` structs, TODO-5845, the same for `String`, struct and closure values, and TODO-5895, `copy` and `move` scalars and structs, are done) (TODO-5807, destructured multi-wait, TODO-5790, sendable spawn arguments, and TODO-5791, every `Function` sendable by construction, and TODO-5848, `return(wait(t))` of a `String` task result, are done). TODO-5804 (read-only handlers with `app.view` under `RwLock`, with the compile error for a view that writes its state) is done; TODO-5806 (sessions) is done; TODO-5805 (keep-alive) is done; TODO-5854 (a `Mutex` or `Atomic` handle keeps a copy of its first value; the unstored `ctor_only` field, on the construction-only field rule of TODO-5853) is done. Found with `Mutex` (TODO-5852, `wait(a, b)` of two `Task<void>`, is done) in the closures lane: TODO-5934 (a `Reference`-returning call read as a value yields its referent, found with TODO-5850), TODO-5850 (a `Reference`-returning call as a closure argument) and TODO-5851 (a `[ref]` closure written in a generic call) are done. Found with `Channel` and ready, in the Result and control flow lane: TODO-5855 (a method call on a `pick` payload of struct type), TODO-5856 (`pick` on a call result frees an owning payload), TODO-5857 (a `vector<T>` payload reads its count in a `pick` arm), TODO-5858 (`some<Vector<i32>>` of a fresh vector frees it), TODO-5859 (a `pick` expression yields a vector), TODO-5860 (moving a payload binding does not poison a later binding of the same name), TODO-5866 (a closure captures a `pick` payload binding), TODO-5877 (a field an arm of a `pick` expression yields is copied), TODO-5879 (a `pick` expression's result owns a value of its own), TODO-5880 (a payload moved out of a sum local leaves the local moved-from, and a payload of a borrowed sum cannot be moved or returned), TODO-5873 (a sum temporary passed as an argument is destroyed after the call), TODO-5874 (assigning to a `mut` sum local destroys the payload it held), TODO-5883 (assigning to a `mut` builtin vector local destroys what it held and copies a place), TODO-5876 (`return(pick(...))` of a vector and assignment from a `pick` expression), TODO-5875 (`count()` on a local declared `Vector<T>` lowers), TODO-5878 (a `[move name]` lambda capture compiles), TODO-5884 (assignment to a `mut` vector parameter and to an inferred vector-of-struct local keeps one owner), TODO-5882 (a vector of sums destroys the payloads of its elements), TODO-5885 (a vector temporary that is only read is destroyed), TODO-5889 (`a = move(b)` of a vector local takes the vector over), TODO-5890 (the arms of an assigned `pick` may open on the next line), TODO-5881 (a call takes a call to the same definition as its argument on the VM), TODO-5888 (an element of a vector temporary read as a struct or a `String`) and TODO-5887 (`remove_at` and `remove_swap` compile on a vector of sums) are done, and found with them: TODO-5886 (`push` on a local declared `Vector<T>` resolves) is done, and TODO-5978 (a `Vector<String>` leaks what `pop` and `clear` remove and faults after `remove_at`; its element reads by `at` and `[]`) is done, and found with it: TODO-5991 (a field read of a struct a call returns leaves the temporary's copy undestroyed) is done; TODO-5891 (a returned vector field or vector element of a local is a copy) and TODO-5892 (a block expression whose value is an owning local hands it over once) are done. Found with `serveWorkers` (TODO-5865, a `Function` local given positionally to a brace constructor, TODO-5864, a lambda in a generic definition naming its type parameters, and TODO-5935, a lambda parameter naming a struct of its namespace, are done): TODO-5862 (`serveWorkers` on the VM over a scripted net, done), and ready: TODO-5866 (a closure captures a `pick` payload binding). Found measuring the apps on workers (TODO-5803, done): TODO-5867 (a string heap that alternates between block sizes keeps its chunks) and TODO-5869 (1 worker as fast as `serve`; the 32 KB form reached 2.41x with 4 workers, not 2.5x) are done; TODO-5940 (a load generator that costs less per connection than the servers it measures, done: compiled, 1.4 us of user CPU per request, and the kernel's loopback setup is the ceiling; TODO-5871 found every server held to about 14,600 new connections a second by the generator and the kernel's loopback setup, which caps the form with 4 workers at 2.41x); TODO-5871 (that measurement), TODO-5872 (a byte of another thread's block is checked on a slow path, so the worker parses from a copy) and TODO-5870 (a VM program that uses tasks runs its string code on the fast kernel) are done; and in the Result and control flow lane TODO-5868 (a definition's `on_error` handler flows into nested blocks and a block-level `on_error` overrides it, so `serve(app)?` compiles in an `if` block of `main`) and TODO-5936 (a diagnostic in `main` of a program that imports `/std/http/server` reported a stdlib position, found with it) are done.

VM threads (docs/MultithreadingPrototype.md, VM Threads), after the startup lane: the VM gets a threads mode next to its deterministic scheduler. TODO-5896 (`--vm-threads`, a thread and a heap arena per task) and TODO-5897 (Atomic, Mutex and Channel on real primitives, with the deadlock fault) and TODO-5898 (reentrant and main-thread-only host functions) and TODO-5899 (`RunOptions::threads`, fault and cancel through the embed API) and TODO-5900 (the concurrent corpus repeated under `--vm-threads` and under ThreadSanitizer) and TODO-5901 (`--vm-record-sync` and `--vm-replay-sync`, the synchronization order of a threaded run replayed on the deterministic scheduler) landed; TODO-5904 (threads by default) is closed: the default stays the deterministic scheduler; TODO-6075 (a host call yields on it) is closed: it does not, a poller with workers needs `--vm-threads` with `Reentrant` host functions (docs/spec/vm-design.md, Tasks); TODO-5902 (each task on the fast kernel) landed. TODO-5903 (debug sessions run programs with tasks, the first prerequisite of docs/VmInspectorPlan.md) landed.

Build system (docs/BuildSystemPlan.md), after the startup lane: TODO-5906 (directory listing and file metadata, `/std/dir`) and TODO-5915 (incremental builds) landed. TODO-5907 (glob, `/std/glob`) and TODO-6009 (a changed glob listing re-runs a step) and TODO-5918 (staged builds, `Graph.run` and the `build_run` effect) landed; TODO-5916 (subprojects, `b.subproject`) and TODO-5917 (options, `b.option`) landed; TODO-5920 (PrimeScroll builds with `make.prime`) landed; TODO-5919 (function steps, `b.step`) landed; ready: TODO-6019 (person measures startup); and the modules and libraries lane, which splits static libraries (docs/ModulesAndLibrariesPlan.md): TODO-5922 (`primevm --link` merges two IR modules) landed; TODO-6031 (lowering marks string literal pushes, so a library's strings always relocate) landed; TODO-5923 (`--emit=interface`) landed; TODO-5924 (`--emit=lib`) landed; TODO-5925 (`--library` and the link in the pipeline) landed; TODO-5926 (generics and lifecycle helpers cross the library boundary) landed; TODO-5927 (namespace ownership) landed; TODO-5928 (`--emit-uses`) landed; TODO-5929 (symbol-level rebuilds) landed; TODO-5930 (the graph builds libraries and links them) landed; archived as low-value TODO-5931 (the stdlib as a library: measured slower, see docs/todo_finished.md), TODO-6097 (roots below `/std`, so several stdlib libraries link and an owned module is not spliced from the stdlib source; measured 17.8 percent on three modules, numbers in docs/todo_log.md) landed, TODO-6093 (the compiler build id is the linker UUID, with the full hash as the fallback; 5M instructions of a linked library over an empty `main`, numbers in docs/todo_log.md) landed, TODO-6123 (the build command and the script cache key read the compiler build id instead of hashing `primec`: 145.5M to 60.7M instructions of an up-to-date `primec build`, numbers in docs/todo_log.md) landed (the stdlib as a library was measured again after TODO-6092 and stays archived); deferred TODO-5932 (libraries that carry back-end code), TODO-5933 (the embed API loads a library), TODO-6032 (public functions of any shape in a library).

Code reuse (docs/CodeReusePlan.md, section 17 for how to work it): these leaves are `ready` outside `Ready Now` because they are worked by their own pair of agents under rule 18. Start with TODO-5959 (delete the AST C++ and GLSL emitters) and TODO-5960 (one implementation of the execution and definition intra-body diagnostics), which touch different files. Then, as each lands: TODO-5961 (one type-text parser, after TODO-5959), TODO-5962 (one builtin-name classifier, after TODO-5961), TODO-5964 (semantics key-value predicates, after TODO-5960), TODO-5966 (binding validation as rules, not phases) then TODO-5967 and TODO-5968 (the same for template rewrites and call validation). Independent and ready at any time: TODO-5963 (lowerer collection spellings), TODO-5965 (reflection AST builders), TODO-5969 (table-driven float math lowering), TODO-5970 and TODO-5971 (semantic-product fact plumbing), TODO-5972 (lowerer helpers copied per unit), TODO-5973 (SoA rewrite walker), TODO-5974 (shared string, hash, JSON and C-literal helpers), TODO-5975 (opcode categories in the opcode table). Each block's `notes` names the leaves it must not run alongside. Deferred: TODO-5976 (parsed types in the semantic product) and TODO-5977 (one diagnostics builder).

### Task Blocks

- [~] TODO-7127: Outlines are compared into change classes
  - claimed_by: lang-a (worktree-agent-a2e8d122b10645e49), 2026-12-09
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7126
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 7)
  - parallel_track: dev-ide-7
  - scope: Section 5.5: add to `stdlib/std/outline/` a comparison `changes(base, current)` over two outlines that classifies each definition, loudest to quietest: `contract_changed` (contracts are part of the signature; the class is only produced once TODO-7137 exists, and a fixture says so until then), `effects_changed` (declared or inferred effects), `signature_changed` (`hash.signature`), `body_changed` (`hash.body`), `reinstantiated` (a template instance whose template or argument types changed elsewhere), plus `added`, `removed` and `unchanged`. A respelling is `unchanged` by the hashes of TODO-7120. A namespace takes the loudest class of its children with the child named. Specify the result in docs/spec/stdlib-reference.md. This leaf does not run git and does not touch the editor.
  - acceptance:
    - VM tests over fixture outline pairs: a respelling gives `unchanged`; flipping an inferred type gives the class the hashes say; an effect added to a callee gives `effects_changed` for the callee and nothing louder than `reinstantiated` or `unchanged` for callers that did not change; added and removed definitions are listed
    - a namespace reports its loudest child
    - full release gate green
  - stop_rule: the comparison function and its spec; no base source, no lens.

- [~] TODO-7128: The change lens compares against a base outline
  - claimed_by: lang-a (worktree-agent-a2e8d122b10645e49), 2026-12-09
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7127
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 7)
  - parallel_track: dev-ide-7
  - scope: Add the change lens to `describe` (the lens selector of TODO-7121, one color per change class of TODO-7127, tooltip naming the definition) and make the editor obtain a base outline. The base is the last commit by default (section 5.5): the editor writes the committed tree of the project into the project's own `.ps/` scratch area (never outside the project) with `git` run through the process call of TODO-6382, then runs `primec --emit=outline` on it, or reads an outline cached there by commit hash; all of it through the background process, never at launch. A project that is not a git repository has no base and the lens says so. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - decision_needed: what the base is besides the last commit. Section 1 says "since the last AI turn or commit" but section 5.5 defines only the commit default; a snapshot per AI turn needs the owner to say what marks a turn. This leaf builds the commit base only.
  - acceptance:
    - headless editor tests with scripted process answers: the lens needs one base run per commit; a failing base run shows `no base` and keeps the other lenses; a project outside git shows `no base`
    - display snapshots of the change lens with one respelled and one edited definition
    - the lens on a real git project in a real window is checked by a person
    - full release gate green
  - stop_rule: the change lens against the last commit; no history picker.

- [ ] TODO-7129: `--dump-stage` can be limited to one definition path
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7128
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 8)
  - parallel_track: dev-ide-8
  - scope: Section 7: add `--dump-definition <path>` (check the name against the conventions in `src/pipeline/CliUsage.cpp`) that restricts `--dump-stage ast-semantic` and `ir-lowered` to the definition at that path (for IR, the function it lowers to); other stages refuse the flag with a named diagnostic until they are filtered. For a template, `--dump-instance <n>` selects one of the instances the outline lists (`instances`); without it the first instance is dumped and named. An unknown path is a diagnostic and exit code 2. Document it in docs/spec/integration-and-tooling.md and the usage text. Dump comparisons in tests wrap both sides in `primec::testing::stripDumpTimings`. The leaf uses no code of TODO-7128; it is blocked on it only to keep slice order and may be moved up by the owner.
  - acceptance:
    - tests: a one-definition dump of a three-definition fixture holds that definition and no other; a template instance is selectable; an unknown path is exit code 2 with the path named; other stages refuse the flag
    - help text lists the flag
    - full release gate green
  - stop_rule: the filter for `ast-semantic` and `ir-lowered`; no editor pane.

- [ ] TODO-7130: The editor shows the lowered form of the leaf under the cursor
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7129
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 8)
  - parallel_track: dev-ide-8
  - scope: Zoom on a leaf (section 4) gains the lowered form: a side pane or toggle in the development area shows `primec --dump-stage ir-lowered --dump-definition <path>` of the definition under the cursor or the selected leaf, produced through the process call of TODO-6382 off the event loop, replaced when the cursor moves to another definition and kept when a run fails. For a template a chooser lists the instances (`instances` in the outline). Inline inferred types are not in this leaf: they need per-expression spans (docs/spec/integration-and-tooling.md, source-map phase). UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - headless editor tests with scripted process answers: the pane asks for the definition at the cursor; a move to another definition replaces it; a failing run keeps the last text; a template shows an instance chooser
    - a launch without a project makes no process call
    - the pane in a real window is checked by a person
    - full release gate green
  - stop_rule: the lowered pane; no inferred-types view.

- [ ] TODO-7131: The raise lint reports literal suffixes and canonical operator calls with a safe fix
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7130
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Section 8: a construct is unnecessarily low-level when its surface spelling lowers to the identical canonical form. Add a lint pass (its own `.h/.cpp` unit, one small named rule per construct, run by one short function; see the file-size rule in AGENTS.md) that rewrites each candidate in the AST, canonicalizes both and compares through the hashes of TODO-7120, so every finding has an automatic fix by construction. First rules: `0i32`-style literal suffixes where the plain literal infers the same type, and canonical operator calls (`plus(a, b)` and the rest of the operator table in docs/CodeExamples.md) where the operator form lowers identically. Findings are warnings with a code, position and replacement text, delivered through `--emit-diagnostics`; `--lint=raise` switches them on (never on by default). Exemptions: explicit types on public signatures and fields (section 6.4) and files classed as bridge or substrate code in docs/CodeExamples.md, read from a checked list.
  - acceptance:
    - tests: each rule has a positive finding with the replacement and a negative case where the rewrite would change the lowering (a suffix that picks a different type is not reported); a bridge or substrate file is exempt; findings are sorted and deterministic
    - `--emit-diagnostics` JSON shows the code, position and replacement
    - stdlib and examples are not rewritten by this leaf
    - full release gate green
  - stop_rule: two rules and the delivery; no further rules, no fix-all, no lens.

- [ ] TODO-7132: The raise lint covers indexing, control flow, call spelling, binding types and template arguments
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7131
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Add the remaining rules of section 8 to the pass of TODO-7131, one named rule each: `at(values, i)` for `values[i]`, the canonical `if(...)` call and loop spellings for their sugar, method versus free call, a binding type that inference gives anyway, and template arguments that are inferred anyway. Each rule keeps the lower-both-and-compare guarantee and its negative case. A rule that cannot meet it without per-expression spans is left out and gets its own TODO leaf with a repro.
  - acceptance:
    - a positive and a negative test per rule; the exemptions of TODO-7131 hold
    - every replacement lowers to the canonical form of the original; a run over the `examples/` corpus checks it and records counts in docs/todo_log.md
    - full release gate green
  - stop_rule: the rules; no fix-all and no lens.

- [ ] TODO-7133: The outline counts raisable constructs and the level lens colors boxes by them
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7132
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Section 5.4: add `raisable` (count of raise-lint findings) and `low_level` (explicit canonical calls, `Pointer`, `unsafe` and hand-written template arguments that the lint does not call raisable but that deserve careful reading) to each outline definition, a namespace summing its children (section 3). The level lens on the selector of TODO-7121 colors by them with a tooltip naming the definition responsible. A `Fix all` action in the header report of an entered box applies the lint's replacements to that box's files through the editor's own edit path (undo works; a file with unsaved edits is refused), then the outline rebuilds. The lint runs only when the lens is chosen or `--lint=raise` is given, so a normal outline costs nothing more. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline and display snapshots with the counts; headless test: Fix all rewrites a fixture file as one undo step, refuses a tab with unsaved edits, and the next outline reports zero
    - the lens and Fix all in a real window are checked by a person
    - full release gate green
  - stop_rule: the counts, the lens and the fix-all action; no formatter.

- [ ] TODO-7134: `[test]` marks a definition as a test and `primec --test` runs the tests on the VM
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7133
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Sections 5.2 and 6.3: a `[test]` transform on a parameterless definition marks it as a test (checked transform, docs/spec/transforms.md; published in the semantic product and as `test: true` in the outline). `primec --test <program.prime>` compiles the program, runs every test of the program's own definitions (not the stdlib's) in sorted path order on the VM's deterministic scheduler, reports `pass` or `fail` with the fault text or the failed `require`, and exits non-zero on a failure. A test lowers to nothing in a normal compile or run. Assertion is the existing `require(...)` and faults; no new assertion library. Register the pass in `semanticValidationPassManifest()` with runner coverage if one is added.
  - acceptance:
    - tests: a passing test, a failing `require`, a fault, a test with parameters is a diagnostic, a program without tests says so and exits 0, tests are absent from a normal compile's IR, the stdlib's own `[test]` definitions are not run
    - output order and text are deterministic
    - full release gate green
  - stop_rule: the transform and `--test`; no coverage, no outline numbers.

- [ ] TODO-7135: A test run counts instruction hits per definition
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7134
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Section 5.2: measure instruction hit counts from the VM's per-instruction debug hooks (`VmDebugSession`) while `primec --test` runs, mapped to definitions through the source map, with no instrumentation pass and no cost for a run that does not ask. `primec --test --emit-coverage <file>` writes one deterministic JSON document with a `coverageVersion`: per definition the instructions reached and total, and the tests that reach it (a list, because a test can execute code without asserting anything about it). Specify it in docs/spec/integration-and-tooling.md. Measure the plain step's cost with the hook uninstalled and record it in docs/todo_log.md (it must not slow down; compare the per-step numbers of TODO-6338).
  - acceptance:
    - tests: a fixture with two tests that reach different definitions lists them; an unreached definition reports 0; the JSON is byte-identical across runs; a run without `--emit-coverage` installs no hook
    - the numbers of the plain step before and after are in docs/todo_log.md
    - full release gate green
  - stop_rule: the coverage document; no outline merge, no lens.

- [ ] TODO-7136: The outline merges coverage and the coverage lens shows the tests that reach a box
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7135
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Section 3 lists tests that reach a definition and instruction coverage as an optional input: `primec --emit=outline --coverage <file>` adds `coverage` (`{"reached": n, "total": n, "tests": [paths]}`) per definition, a namespace summing (section 3). Add the coverage lens to `describe` on the lens selector of TODO-7121 (color by share reached, tooltip naming the definition and its tests). The editor runs `primec --test --emit-coverage` through the process call of TODO-6382 on a `Run tests` action only, never at launch or on open. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline goldens with and without `--coverage`; display snapshot of the lens; headless editor test with scripted process answers: Run tests starts one run, a failing run keeps the old coverage and shows the failure
    - the lens in a real window is checked by a person
    - full release gate green
  - stop_rule: the coverage merge and the lens; no trust ladder.

- [ ] TODO-7137: `ensure(...)` is the postcondition form next to `require(...)` and is checked at run time
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7134
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Sections 5.3 and 6.3. `require<...>` and `require(...)` are the recorded precondition forms (docs/spec/type-resolution-graph.md); add `ensure(condition)` as a postcondition of the enclosing definition that may name the result (settle the spelling of the result binding against docs/spec/language-core.md and docs/CodeExamples.md before coding, and document it). A failed `ensure` is a runtime fault naming the definition and the condition text, on the VM and the optimized C++ emitters; a backend without support refuses it with a named diagnostic (docs/spec/backend-parity). Contracts are part of a definition's public signature, so they enter the signature hash of TODO-7120 and a contract change is `contract_changed` for TODO-7127. The outline gains `contracts` (`[{"kind": "require"|"ensure", "text": "..."}]`) and the box face shows them.
  - decision_needed: docs/AiWorkflowPlan.md section 10, "Whether a contract change is a breaking change for callers". This leaf puts contracts in the signature hash as the least surprising default; if the owner decides otherwise only the hash input changes.
  - acceptance:
    - parser, semantics and VM tests: a passing `ensure`, a failing one with the fault text, `ensure` naming the result, `ensure` outside a definition is a diagnostic
    - outline golden with `contracts`; a contract change changes `hash.signature`
    - the backend-parity note lists the refusals
    - full release gate green
  - stop_rule: `ensure`, the fault and the outline key; no trust lens, no static proof.

- [ ] TODO-7138: The trust lens colors boxes up to Contracted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7137
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Section 5.3: the outline gains `trust` per definition, the machine level: `none` (it compiles), `tested` (the coverage of TODO-7136 lists at least one test) or `contracted` (has `require` or `ensure`, checked at run time), with `reviewed` as a separate flag (the stored mark of TODO-7122 matches the current hash), because Reviewed is tracked next to the machine evidence, not instead of it: a box can be both tested and unreviewed. A namespace takes the lowest level (section 3). The trust lens on the selector of TODO-7121 colors by the machine level with a Reviewed mark and a tooltip naming the definition that lowers the namespace. `property_tested` and `proved` are not produced here. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline goldens for each level and for tested-but-unreviewed; display snapshots; headless editor test
    - the lens in a real window is checked by a person
    - full release gate green
  - stop_rule: the ladder up to Contracted and its lens; no property testing, no proof.

- [ ] TODO-7139: The review queue lists impure, unreviewed boxes with trust None or Tested
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7138
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Section 5.6: a combined filter, not a color: boxes that are not `pure` (TODO-7124), not reviewed (TODO-7122) and have machine trust `none` or `tested` (TODO-7138). `/std/outline` computes the list from the outline (sorted by path, each entry with the reasons it is listed) and the editor shows it as a list in the development area whose click enters the box. Marking a definition reviewed (TODO-7123) removes it on the next outline. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - VM test over fixture outlines for the filter; headless editor test: the list shows the entries, a click enters the box, Mark reviewed removes the entry
    - the list in a real window is checked by a person
    - full release gate green
  - stop_rule: the queue; no instructing the AI from a box (slice 13).

- [ ] TODO-7140: A formatter writes one canonical surface spelling
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7139
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 12)
  - parallel_track: dev-ide-12
  - scope: Section 8: one canonical surface spelling (transform placement, method or free call, spacing, the readable surface form of docs/CodeExamples.md) so diffs and reading are uniform whoever wrote the code. Settle the rules in docs/CodeExamples.md first (the style authority), then add `primec --format <file>` (prints) and `--format --write`, built on the parser and a source printer. The lexer drops comments today (section 2): see decision_needed. Formatting is idempotent and preserves the canonical hash of TODO-7120 (a test asserts both). Files classed as bridge or substrate code are formatted only when named. It reuses the rules of the raise lint (TODO-7131, TODO-7132) where the spellings overlap.
  - decision_needed: comments. The lexer drops them and section 6.2 chose `[summary]` over comments, so the owner decides whether the formatter refuses a file that has comments or the lexer retains them for the formatter. Until then the first version refuses such files with a named diagnostic.
  - acceptance:
    - tests: idempotence over the surface-code files of examples/ that docs/CodeExamples.md names, hash preservation, `--format` of invalid source is a diagnostic, a file with comments is handled as the decision below says
    - docs/CodeExamples.md lists the spelling rules
    - full release gate green
  - stop_rule: the printer, the flags and the rules; no editor integration, no format on save.

- [ ] TODO-7141: The formatter reports through diagnostics and the editor can format a document
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7140
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 12)
  - parallel_track: dev-ide-12
  - scope: Make unformatted code a finding: `--lint=format` reports a file that differs from its formatted form through `--emit-diagnostics` (one diagnostic with the replacement text, off by default) so an AI fixes it before a person reviews. In the editor add a `Format document` action in development mode that runs `primec --format` through the process call of TODO-6382 and replaces the text as one undo step; a failing format keeps the text and shows the diagnostic. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - tests: the lint reports a deliberately misformatted fixture once with the replacement; headless editor test: Format document is one undo step, a failed run changes nothing
    - the action in a real window is checked by a person
    - full release gate green
  - stop_rule: diagnostic delivery and one editor action; no format on save.

- [ ] TODO-6359: The HTTPS benchmark numbers are repeated on an idle machine
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/WebAppsPlan.md, HTTPS)
  - parallel_track: https-bench
  - scope: The HTTPS scenario of benchmarks/http (list page over TLS against plain HTTP) was measured on 2026-12-02 with a load average of 30 to 65 from other agents' builds, so the plain `serve` row (114 requests/s against 189 for one worker) is not trustworthy. Repeat `python3 benchmarks/http/run_http_benchmarks.py --build-dir build-release` alone on an idle machine (load average under 1 before each scenario) and replace the table in docs/WebAppsPlan.md (HTTPS); if the handshake dominates, say what share of a request it is.
  - acceptance:
    - the table in docs/WebAppsPlan.md has load averages under 1 and no plain-HTTP row that is slower than the same server with more work
  - repro: run the benchmark script on a busy machine; the plain `serve` list page row comes out slower than `1 worker`.
  - stop_rule: re-measure and record; no server changes.

- [ ] TODO-6367: One real Let's Encrypt staging certificate is obtained and renewed on a public machine
  - owner: person
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/WebAppsPlan.md, HTTPS)
  - parallel_track: https-acme
  - depends_on: TODO-6347 (landed)
  - scope: The ACME manager of TODO-6347 is tested against Pebble only. On a machine with a public DNS name and ports 80 and 443 reachable, run the ACME example of docs/spec/stdlib-reference.md (ACME) against the staging directory (the default), check that a certificate is issued and served (`openssl s_client -connect name:443 -servername name`), that a restart reuses the stored certificate, and that a renewal swaps it in (shorten the wait by moving the clock of `acme_renew_if_due` in a scratch program, or wait). Record the date, the directory, what was seen and any difference from Pebble in docs/todo_log.md.
  - acceptance:
    - a note in docs/todo_log.md under TODO-6347 with the result
  - stop_rule: one staging certificate; no production certificate, no load test.

- [ ] TODO-6365: `ps_ui_open_panel` shows a real panel in a snapshot run that gives no answer
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Native UI test hygiene (docs/NativeUiPlan.md section 9)
  - parallel_track: ui-panel-snapshot
  - scope: `ps_ui_save_panel` and `ps_ui_open_folder_panel` cancel at once in a snapshot run (`PRIMESTRUCT_UI_SNAPSHOT`) unless an environment variable answers them, but `ps_ui_open_panel` in `src/ui/appkit/NativeUiAppKit.mm` runs a real `NSOpenPanel` when `PRIMESTRUCT_UI_OPEN_PANEL` is unset, so a driver whose program reaches File > Open without the variable opens a modal panel and waits for a person. Make it cancel in a snapshot run, as the other two do.
  - repro: run an editor bundle with `PRIMESTRUCT_UI_SNAPSHOT=x.png` and `PRIMESTRUCT_UI_COMMANDS=<File > Open command>` and no `PRIMESTRUCT_UI_OPEN_PANEL`: a panel appears.
  - acceptance:
    - the open panel returns "" (cancelled) in a snapshot run without an answer, with a driver step that checks it without a window
    - full release gate green
  - stop_rule: the one guard and its test.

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

- [ ] TODO-6390: A snapshot run's picture costs 23 to 35 MB of the process's peak footprint
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Editor memory (markdown preview)
  - parallel_track: editor-memory
  - depends_on: none (TODO-6385 landed)
  - scope: Measured by TODO-6385 (native editor, `sample.loaded.app` against `sample.after_picture.app`): the picture adds 23 MB for the empty editor and 31 to 35 MB with a preview, so every `/usr/bin/time -l` peak of a snapshot run (and every number earlier in this lane, 44 MB for the empty editor against 22.6 MB in use) is mostly the picture: the 1760 by 1024 bitmap (6.9 MB CGIMAGE), a second 6.9 MB buffer for the PNG encoding and untagged encoder memory. `captureSnapshot` (src/ui/appkit/NativeUiAppKit.mm) could render into a smaller transient (a tile at a time into the PNG destination, or one bitmap handed to the encoder without a copy) so the peak of a snapshot run is close to the app's real footprint. Test-only memory, no effect on a person's editor; it makes the peak numbers of the lane, and of every AppKit test run, honest.
  - repro: `PRIMESTRUCT_UI_SNAPSHOT=<png> PRIMESTRUCT_UI_MEMORY_REPORT=<txt>` on a natively bundled editor: `sample.after_picture.app` minus `sample.loaded.app`.
  - acceptance:
    - the difference between those two samples is under 10 MB for the empty editor, recorded in docs/todo_log.md with the before numbers
    - the snapshot picture is byte-identical to before for the existing screenshot tests
    - full release gate green
  - stop_rule: the memory the picture's capture and encoding use; no change to what is drawn.
- [ ] TODO-6389: Each document window draws its own copy of the box view
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Development mode (docs/AiWorkflowPlan.md section 4)
  - parallel_track: dev-box-view
  - scope: Found with TODO-6337: `syncBoxView` draws the description in the development area of every document window, so n windows build n identical node trees and each redraw repeats it n times. Draw once per outline version and let a window that opens later reuse the picture (or share one display between windows).
  - acceptance:
    - headless test: with two windows one new outline makes one description and one set of node calls per window at most, and a window opened later shows the current picture
    - full release gate green
  - stop_rule: the repeated drawing; no change to the picture.
  - repro: open a project, open a second window (File > New Window); each new outline draws twice in the call log.

- [ ] TODO-6396: A display click or resize on the AppKit backend names the window of the last display made
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Development mode (docs/AiWorkflowPlan.md section 4)
  - parallel_track: dev-box-view
  - scope: Found with TODO-6388: `ps_ui_display_create` in `NativeUiAppKit.mm` sets the one global click sink with a lambda that captures the window of that call, so with two windows that have a display every `display_click` carries the window of the display made last (`ps_ui_event_window()`); the headless backend reports the display's own window. Give the sink the display's window (the resize sink already does) instead of a captured one.
  - acceptance:
    - `tree_probe` fixture: with two windows that each have a display, a click on a box of the first reports the first window in `ps_ui_event_window()`
    - full release gate green
  - stop_rule: the window of the click event; no new ABI call.
  - repro: open two document windows of a project in the editor (or the probe with two windows), click a box in the first window's box view; the event's window is the second window.

- [ ] TODO-6340: The VM inspector v1 is part of development mode
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Development mode, VM inspector (docs/VmInspectorPlan.md section 12, slice 3)
  - parallel_track: dev-vm-inspector
  - depends_on: TODO-6338, TODO-6339
  - scope: Decided 2026-12-01: the inspector is part of the editor's development mode, shown only for an open PrimeStruct project, drawn with native UI components. Run the project's program under `primevm --debug-dap` in its own process; show the tree in "State" (namespace > struct > object, values first, struct tables, "No owner"), the selected item on the right, run controls with the reason for the stop, line breakpoints from the editor gutter and single steps. Read-only. Functions in the tree, memory mode, watches and the timeline are later slices of the plan.
  - acceptance:
    - headless tests against a scripted debug session: the tree of a stopped program shows its objects with field values, a breakpoint set in the gutter stops the program there, a step updates the values
    - a crash of the inspected program does not stop the editor
    - a person checks it on a real project; no test opens a window
    - full release gate green
  - stop_rule: inspector v1 as listed; no editing of state.

- [ ] TODO-6019: PrimeScroll built by `make.prime` starts as fast as the script's, measured by a person
  - owner: ai
  - status: ready
  - created_at: 2026-11-17
  - phase: Build system (acceptance of TODO-5920 that needs a window; see docs/todo_log.md)
  - parallel_track: build-dogfood
  - scope: A person builds both executables (`./scripts/build_native_app.sh examples/apps/text_editor/main.prime /path/script_primescroll` and `primec build examples/apps/text_editor`, which writes `examples/apps/text_editor/out/primescroll`) from one commit and runs `scripts/measure_startup.sh` on each, which shows a window; the agent that wrote make.prime may not open windows. The generated C++ of the two is byte-identical and the dynamic library lists equal (docs/todo_log.md), so the expected result is "within noise".
  - acceptance:
    - the medians of both executables are recorded in docs/todo_log.md and are within noise
    - the executable from `primec build` launches and opens a document
  - stop_rule: measuring and recording; no code change unless the medians differ, then file the cause.

- [ ] TODO-5752: x86_64 native and the Linux JIT take the address ABI of real calls
  - owner: ai
  - status: deferred
  - created_at: 2026-11-09
  - phase: Optimizing backends (split from TODO-5740)
  - parallel_track: native-real-calls
  - scope: Since TODO-5740 the arm64 native backend takes the address ABI of real calls (docs/spec/vm-design.md, Real calls): its locals live at machine addresses in frames that stay in place while callees run, so the lowering sets `realCallAllowStructs` for `IrValidationTarget::Native` on an arm64 macOS host only (src/ir_lowerer/IrLowererLowerSetupStage.cpp). The x86_64 native backend also addresses locals by machine address (rbp-relative), but its register allocator and local promotion were never run with cross-frame addresses, and the Linux JIT translates VM-numbered addresses against the current frame and refuses a function that takes a local address and calls. Enable the address ABI for x86_64 native (checking that address-taken locals stay in memory across calls) and number the JIT's local addresses across frames as the VM does. Deferred: needs a Linux x86_64 machine to run.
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

- [ ] TODO-7018: The StepByStep build and route CTest entries add about 700 s to a loaded gate
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7097
  - created_at: 2026-12-08
  - phase: HSK 1 tutor reliability (follow-up of TODO-6995, TODO-6998 and TODO-6999)
  - parallel_track: hsk1-tutor
  - scope: in the release gate that landed them, `PrimeStruct_hsk1_native_build` took 442 s (about 78 s alone) and `PrimeStruct_hsk1_routes` 253 s; the other two entries took 31 s and 12 s. Both slow entries emit optcpp and run `clang++ -O0` on a large generated file, and the route entry builds the whole app a second time. Make them cheaper rather than raising a timeout: share one stamped build between the entries where the programs allow it, build only what each check needs, and measure again in a full gate.
  - acceptance:
    - a full `./scripts/compile.sh --release` reports the wall time of the four `PrimeStruct_hsk1_*` entries, and the two slow ones together take under 200 s in that loaded gate
    - the entries still fail on a broken course copy and on a route that returns the wrong status
  - stop_rule: the cost of these CTest entries only; no new checks.
  - repro: run `./scripts/compile.sh --release` and read the times of `PrimeStruct_hsk1_native_build` and `PrimeStruct_hsk1_routes` in `build-release/Testing/Temporary/LastTest.log`.
  - notes: 2026-12-08 (sbs-c, 9118f6921 and 15a121fb9): the cost is the compiler, not the test layout. Measured alone: `primec --emit=optcpp` of main.prime 104 s (semantic validation about 74 s, IR passes about 1 s, `-O0`/`-O1`/`-O2` the same) and `clang++ -O0` of its 120 MB of C++ 76 s; engine_check_native 48 s plus 12 s; course_check_native 11 s plus 7 s. Nothing was built twice. Landed: course_check_native.prime is gone (engine_check_native runs the same `load_valid_course` and exits 101 with every problem, so the course entry runs it on the broken copies); `hsk1_watched.build_program` stamps primec by content and skips clang++ while the emitted C++ and shims are unchanged (alone, warm: build 62 s instead of 87 s, routes 127 s instead of 203 s); the beat counts the CPU time of clang's `-cc1` child (TODO-7026). clang++ flags gave nothing (front end about half; no unwind tables slower). Full gates with cold builds at load 40 to 120: native_build 252 s and 386 s, routes 590 s (killed, TODO-7026) and 975 s. The 200 s target needs TODO-7025 (semantic validation time) and TODO-6427 (C++ size); left open for them. 2026-12-09 (lang-b): measured again after semantic validation got faster and TODO-7095 shrank the C++. Alone, cold, on this machine: main.prime `--emit=optcpp` 67 s (user 56 s, 70.7 MB of C++; `--emit=vm --dump-stage ir_lowered` of the same program takes 28 s, so about 40 s is the optcpp emitter) and `clang++ -O0` 25 s; engine_check_native 19 s plus 8 s. A full `./scripts/compile.sh --release` with both stamps removed (cold, as after any primec change; 3549 of 3549 passed in 999 s, load 18 at the start and up to 129): `PrimeStruct_hsk1_native_build` 144 s (it starts early, under the heaviest load), `PrimeStruct_hsk1_routes` 93 s, `PrimeStruct_hsk1_native_course` 27 s, `PrimeStruct_hsk1_native_engine` 12 s. The two slow entries took 237 s together, down from about 700 s but still over 200 s, and the rest is the optcpp emitter and clang's work on its output, so the leaf waits for TODO-7097 (one C++ statement per stack operation; lang-a). The test layout has nothing left to share: the two entries build different programs, each once, and a warm stamp already skips both.

- [ ] TODO-5821: The first toolbar of a launch does not hold up the first frame
  - owner: human
  - status: deferred
  - created_at: 2026-11-09
  - phase: Native PrimeScroll startup (docs/NativeUiPlan.md section 1)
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
  - phase: Native PrimeScroll startup (docs/NativeUiPlan.md section 1)
  - parallel_track: startup
  - scope: The audit, the guard (CTest `PrimeStruct_native_ui_startup_guard`: images beyond a plain AppKit program) and `scripts/measure_startup.sh` are done (docs/todo_log.md under TODO-5603); `scripts/measure_app_startup.sh` is gone. Steps (1) and (2) were measured on 2026-11-19 by an agent the user allowed to show windows, on fresh `ditto` copies of the master bundle (signed and warmed as the install recipe does; the installed app was not touched) and are in docs/NativeUiPlan.md section 1 ("The real-launch baseline of TODO-5603"): (1) `--open --runs 10` first text 305 ms without a file and 330 ms with a small `.txt`; (2) the first launch after an install and warm-up started `main` 4 to 23 ms later than the second, inside the expected 50 ms. Left, for a person at the Mac with a quiet machine (the load stayed at 6 to 20 from other jobs for four hours, so the agent could not get under 4): (3) a sampled real launch for TODO-5756, `scripts/measure_startup.sh --open --sample --runs 3 ~/Applications/PrimeScroll.app` with load under 4 (expected `app_init` at most 150 ms; at load 9.4 on a copy it was 164 ms with `ps_ui_init` at 101 ms, so no verdict), and in the unified log (`log show --last 2m --predicate 'process == "PrimeScroll" OR process == "SafariPlatformSupport.Helper"'`) no AutoFill helper, Writing Tools or window restoration before the first drawn text (the agent's `log show --last 20m` for those processes printed no entries at all, so it checked nothing). Steps (1) and (2) on the installed copy after a reinstall, if the person wants the installed bundle itself measured.
  - acceptance:
    - the numbers of (1) to (3), with the load average, are in docs/NativeUiPlan.md section 1 and docs/todo_log.md; anything over its expectation gets a TODO
  - stop_rule: measurement only.
  - notes: step (3) needs a quiet machine and a person (or an agent allowed to show windows) at the Mac; the guard counts images, not milliseconds.

- [ ] TODO-6256: A named key of a menu shortcut reaches AppKit as its name, not as a key
  - owner: ai
  - status: deferred
  - created_at: 2026-11-24
  - phase: Native UI and host calls (found while landing TODO-6239 and TODO-6237)
  - parallel_track: native-ui-shortcuts
  - scope: An item added with `"cmd+return"`, `"cmd+left"` or `"f5"` is valid for `primec::ui::parseShortcut`, but `parseShortcut` in `src/ui/appkit/NativeUiAppKit.mm` gives `NSMenuItem` the key `"return"` / `"left"` / `"f5"` as its `keyEquivalent`, a string of several characters, where AppKit takes one character (`"\r"`, `NSLeftArrowFunctionKey`, `NSF5FunctionKey`). The behavior is unchanged from before the parser was shared, and it was found by reading the code: it is not verified on a Mac, because no window may be opened here. Map each named key of NativeUiShortcut.h to its character in the AppKit backend.
  - acceptance:
    - (the table landed 2026-11-25: `namedKeyEquivalent` in src/ui/appkit/NativeUiAppKit.mm maps each named key to its AppKit character, and the AppKit backend compiles; what is left is the hand check) a hand check on a Mac (a person) that a menu item with `"cmd+left"` and one with `"f5"` fires its command from the keys; the mapping is a table in the AppKit file with a comment naming each AppKit constant
    - the AppKit backend compiles and the headless contract and shortcut suites pass
  - stop_rule: the key equivalent of named keys in the AppKit backend; no change to the parser or to the headless backend.
  - repro: `primec/ui/NativeUiShortcut.h` accepts the key; read `parseShortcut` in `src/ui/appkit/NativeUiAppKit.mm` (a hand check on a Mac, not run here).
  - notes: deferred: small, not on the critical path of an open goal.

- [ ] TODO-5533: Windows and Linux native UI backends
  - owner: ai
  - status: deferred
  - created_at: 2026-10-08
  - phase: Native UI (docs/NativeUiPlan.md)
  - parallel_track: native-ui-platforms
  - decision (owner, 2026-12-01): Linux uses GTK 4; Windows uses whatever is the best native toolkit there (Win32 common controls unless something better shows up). Paused until development moves to a Linux machine; nothing here can build or run either backend.
  - depends_on: TODO-6238, TODO-6239
  - scope: Implement the version-0 ABI (130 functions, `include/primec/ui/NativeUi.h`) with Win32 common controls and with GTK 4, following the coverage matrix in docs/NativeUiPlan.md section 9. What is known on 2026-11-24: the AppKit backend is 5,369 lines (`src/ui/appkit/NativeUiAppKit.mm`) and the headless one 3,100 (`src/ui/headless/`); a native program reaches a backend by name (the direct native build on macOS loads `libps_ui_appkit.dylib` through `LC_LOAD_DYLIB`, `scripts/build_native_app.sh`); `optexe` programs reach shims by `--link-arg` (the `/std/os` precedent: `os_posix.cpp`); primec has almost no Windows host support (`_WIN32` appears in four files, none in the build of the compiler's backends); nothing on this Mac can compile or run GTK or Win32 code (no GTK headers, no windows may open), so a backend cannot be verified here. The two slices that can be prepared and verified on macOS are TODO-6238 (a backend-neutral contract test) and TODO-6239 (portable shortcut parsing). The rest is platform scope, and it is the owner's.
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
  - done: `scripts/test_watchdog.py` now prints, with every kill, the last eight beats with times, the beat count, the load average, swap use, the free-memory level and every process of the killed group (state, elapsed, CPU time); tests/scripts/test_test_watchdog.py covers it and docs/TestWatchdog.md describes it. A recurrence names the cause in its own log (swap near full and processes in `U`: memory pressure; `S` with no CPU: a stalled child; `R` with CPU near elapsed: a runaway).
  - cause found (2026-11-30, worker-flaky-watchdog): machine sleep, not load and not the tests. (1) `pmset -g log` shows the laptop going to sleep with `Clamshell Sleep` (lid closed, `Using Batt`) every morning and evening, for example 2026-11-26 08:31, 2026-11-26 17:10, 2026-11-27 08:30 to 09:00 and 2026-11-27 16:16 to 17:47, with `Maintenance Sleep` and `DarkWake` cycles in between. `caffeinate -i` (PreventUserIdleSystemSleep) does not stop a clamshell sleep on battery; even on AC only `-s` would. (2) CTest's `TIMEOUT` counts that time: `PrimeStruct_test_inventory` has `TIMEOUT 60` and "ran" 337 s next to `PrimeStruct_test_registration` (`TIMEOUT 300`, 337 s), and 22 entries with `TIMEOUT 300` all ended together at about 1020 s, as a timer that fires for every running entry at wake would. (3) The watchdog's clock is Python's `time.monotonic`, which on macOS is `mach_absolute_time` and does not advance while the machine sleeps (`time.get_clock_info`), so the watchdog never reaches its cap across a sleep, CTest ends the entry first and there is no `test_watchdog` kill line, exactly as in the 2026-11-27 recurrence. (4) The 2026-11-21 recurrence is the other kind: `test_watchdog` itself killed at 295 s at load 99 to 111 with swap use near full. A CPU-bound process at load 33 on 11 cores measures 23 percent of a core, `nice -n 10` and `nice 0` alike (macOS gives `nice` no visible share here), so load 130 to 176 gives about 6 percent: a test that takes 8 s alone takes 130 s or more, and swap makes it worse. (5) TODO-6326 added 212 slow matrix entries on 2026-11-28, after every recurrence above; they spawn the host C++ compiler and add load and process churn, so they raise the starvation risk but explain none of the recorded events.
  - done (watchdog, 2026-11-30): `scripts/test_watchdog.py` compares the wall clock with its monotonic clock at every poll. It writes `the machine slept for about N s` at once, ends every kill message with `clocks since start` (wall, awake, asleep, longest stretch the watchdog was not scheduled), writes the same clocks when CTest ends it with SIGTERM, and the snapshot gains the group's CPU share of one core. `tests/scripts/test_test_watchdog.py` covers each; docs/TestWatchdog.md, "Machine sleep and stalls", describes how to check a `Timeout` against `pmset -g log`.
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

- [ ] TODO-6082: `borrowed binding: v (root: v, sink: v)` names the sink
  - owner: ai
  - status: deferred
  - depends_on: TODO-5977
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10 (split from TODO-5520)
  - parallel_track: diagnostics-borrow-sink
  - scope: The message names the root of the borrow as the sink. The semantic validator code that builds it belongs to TODO-5977 (one diagnostics builder): do it after that leaf or inside it.
  - acceptance:
    - a diagnostics test where the root and the sink differ names each correctly
  - stop_rule: message of that diagnostic only.

- [ ] TODO-6085: The semantics validator uses the shared demangle helper
  - owner: ai
  - status: blocked
  - blocked_on: TODO-5977
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10 (split from TODO-5520)
  - parallel_track: diagnostics-demangle-semantics
  - scope: `SemanticsValidator::diagnosticTypeText` and `diagnosticDefinitionText` rebuild the template spelling on their own; make them call the helper of TODO-6079.
  - acceptance:
    - both members delegate to `primec/support/DiagnosticNames.h`; semantics diagnostics tests unchanged
    - full release gate green
  - stop_rule: semantics diagnostics builder only.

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
  - phase: Native UI (docs/NativeUiPlan.md)
  - parallel_track: native-ui-macos-manual
  - scope: Run `scripts/bundle_macos_app.sh examples/native_ui/hello_window.prime Hello`, open `build-release/apps/Hello.app` and check by hand: typing marks the window edited, Cmd+S and the Edit menu items work (undo, copy, paste, select all, find), the open and save panels and the alert answer correctly, Cmd+Q and the close button reach the program as events. Record the result in docs/NativeUiPlan.md section 12.
  - acceptance:
    - each item is recorded as passed or filed as a follow-up TODO
  - stop_rule: recording the manual run only.

- [ ] TODO-5932: Libraries carry back-end code
  - owner: ai
  - status: deferred
  - created_at: 2026-11-11
  - phase: Modules and libraries (docs/ModulesAndLibrariesPlan.md, section 13)
  - parallel_track: lib-backend
  - depends_on: TODO-5925
  - scope: IR-level libraries save the front end only; `--emit=optexe` and `--emit=native` still generate code for the whole merged module at every link. Separate back-end compilation needs libraries that carry per-library C++ translation units or machine code that a linker joins, which would also give C callers an `.a` file. The native backend writes executables directly and has no object writer. Needs scoping against both back ends before it starts; split it then.
  - acceptance:
    - TODO-6275 is done (2026-11-26) and its decision says B does not pay yet; so TODO-6276 (`optexe`) and TODO-6277 (native) stay deferred until a library larger than `/std/http` exists, then TODO-6276 is done, and TODO-6277 after it
    - a library built once is not regenerated when only its consumer changes, and the link of the final executable is a real link
  - stop_rule: tracker; the work is in TODO-6275, TODO-6276 and TODO-6277.
  - notes: split 2026-11-26 into a measurement, an `optexe` leaf and a native leaf, as the owner's 2026-11-22 decision orders (A done as TODO-6174; B only if a real library measures more than 1 s of back-end compile; C not before B).
  - measured: 2026-11-21 (release build, macOS arm64; numbers in docs/todo_log.md under TODO-5932). `--emit=optexe` of an empty `main` takes 0.91 s, of which the front end is 0.02 s (69M instructions) and `clang++` parsing the runtime preamble's standard headers alone is 0.64 s (`-fsyntax-only`); a program of 24k generated lines (examples/apps/http_hello) takes 4.18 s, 1.29 s of it the front end (14.6G instructions) and about 2.9 s the C++ compile and link. So the back end is 98 percent of a small program (a fixed cost every translation unit pays) and about 70 percent of an http-sized one. The emitter writes one translation unit with the runtime in an unnamed namespace, passing the runtime as `Rt &rt` (src/backend/IrToOptCppRuntime.h), so a library unit could share it; a string table, host import declarations and struct layouts are per unit, and the optimizer's inlining across the library boundary is lost. The native back end writes executables directly (src/native_emitter/NativeEmitterMachO.cpp, NativeEmitterElf.cpp) and has no object writer.
  - options_to_decide: (A) cut the fixed cost first, without libraries: a precompiled header of the runtime preamble (measured: an empty `main` 0.70 s to 0.39 s), which every optexe and `exe` compile gains and which needs no library ABI. (B) optexe only: a library carries a C++ unit emitted from its own IR (roots with external linkage, names from their paths), the consumer unit declares them, a cache of the object files keyed by archive hash, compiler build id and flags; costs at least one translation unit of compile per library (0.4 s with the header above) and the loss of cross-library inlining, so it pays only for a library whose body is large. (C) native: an object writer for Mach-O and ELF plus a system linker step, also giving C callers an `.a`; large, and only after B proves out.
  - decision: 2026-11-22 (owner): option A first: TODO-6174 (precompiled header or trimmed includes), which every optexe and `exe` compile gains. B (a C++ unit per library) only if a real library measures more than 1 s of back-end compile of a typical program; C not before B. This block stays deferred until that measurement exists.
  - decision: 2026-11-26 (TODO-6275, numbers in docs/todo_log.md under TODO-5932): B does not pay yet. Of the 1.63 s CPU C++ compile of examples/apps/http_hello (27k generated lines, with the precompiled header) the 41 `/std/http*` functions are 0.55 to 0.6 s (35 percent; their own unit with a copy of the runtime is 1.0 to 1.08 s, and the two units together 2.3 to 2.8 s against 1.63 s as one), under the owner's 1 s trigger. Deferred, not dropped: it is reopened when a library measures above 1 s of its own functions.

- [ ] TODO-6276: `optexe` libraries carry a C++ unit
  - owner: ai
  - status: deferred
  - created_at: 2026-11-26
  - phase: Modules and libraries (split from TODO-5932)
  - parallel_track: lib-backend
  - depends_on: TODO-5925
  - scope: Option B of TODO-5932, for `--emit=optexe` only: a library archive also carries a C++ translation unit emitted from its own IR (its roots with external linkage, names derived from their paths; the runtime shared through the precompiled header and `Rt &rt`, src/backend/IrToOptCppRuntime.h), and the consumer's unit declares them. The object files of libraries are cached by archive hash, compiler build id and flags, so a library built once is not recompiled when only its consumer changes. A string table, host import declarations and struct layouts are per unit (the 2026-11-21 measurement in TODO-5932); cross-library inlining is lost, which is why it pays only for a large library.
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
  - scope: Option C of TODO-5932: the native back end writes executables directly (src/native_emitter/NativeEmitterMachO.cpp, NativeEmitterElf.cpp) and has no object writer. A library would carry machine code in an object file (Mach-O and ELF writers, relocations, symbols) and the executable come from a system linker step; this also gives C callers an `.a` file. Large, and only after TODO-6276 has proved the cache and the link step on `optexe`. Needs its own scoping (object writer first, then the linker step) before code.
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
  - scope: a typed operator program is imported, text-filtered and parsed twice: the restart of `runCompilePipelineRound` takes the helpers the scan named and redoes the whole round. Measured (docs/todo_log.md, TODO-6305): one round is about 8 ms of CPU for a Vec2 program of 8 lines (import 7 of it, mostly reading the manifests and checking the extracted symbols) and about 15 ms for 40 operator-heavy functions (import 8, text filter 4.5, parse 2), that is 15 percent and 11 percent of the compile in instructions retired. Reading the manifests and verifying the symbols a second time costs only 2 percent of the instructions (a cache of both was tried and dropped), so the cost is the whole round, not one file. Option A: keep the first round's parse, run the closure scan again with `previouslyExtracted` (already supported) for the missing helpers, text-filter and parse only those segments, and append their definitions and source units; this needs the parser to take a line offset (or the segments to join the filtered text at the end) so diagnostics in a helper still map, and a test that the filters are segment-local (the lazy and whole-file runs must agree). Option B is TODO-6305.
  - acceptance:
    - a typed operator program has `pipelineRestarts` 0 and `pipelineRounds` 1 in the lazy-import tests, the lazy and whole-file VM runs agree, and the instructions retired of the operator-heavy program of docs/todo_log.md fall by the measured round cost
    - a diagnostic inside a helper still names its stdlib unit and line
    - full release gate green
  - stop_rule: how a restart takes the helpers; no change to the operators.
  - repro: `/usr/bin/time -l primec --dump-stage=ast-semantic --entry /main` of the 40-function program described in docs/todo_log.md (TODO-6305), instructions retired.

- [ ] TODO-6305: An operator program imports and parses twice, and a site the prediction cannot type validates twice
  - owner: ai
  - status: deferred
  - deferred_reason: the full fix (the validator takes a helper midway) is not sound as one step, see implementation_notes; the part that paid (TODO-6355) landed and the restart has its own leaf (TODO-6356).
  - created_at: 2026-11-26
  - phase: Compiler performance (left open by the one-validation fix for operator programs)
  - parallel_track: semantic-memory
  - scope: under lazy import, src/pipeline/OperatorHelperPrediction.cpp predicts the `Vec`/`Mat`/`Quat` operator helpers from parameters, typed bindings, brace constructors, nested operators, the `return<T>` of the program's definitions, methods of math types and the math fields of its structs (TODO-6355), and `runCompilePipelineRound` restarts import and parse (not validation) to take them. A site it still cannot type (the result of a generic call, of a lambda or of a `pick`) falls back to the validator's `Program::operatorRewriteDemand` and a second validated round, and a typed operator program still imports and parses twice (TODO-6356). Two mechanisms name the same helpers. The full fix lets validation splice a demanded helper mid-run (after template monomorphization has run over the existing definitions), so one pass covers every site and the prediction can go.
  - implementation_notes: why the full fix is more than one commit and not sound as a splice. The site is validated without its helper (`recordOperatorSite` in src/semantics/SemanticsValidatorExprNumeric.cpp only records the path); the helper is needed by the lowerer. A helper spliced after the passes of `semanticValidationPassManifest()` that run before `ValidatorPasses` (type aliases, lambda closures, the soa rewrites, template monomorphization, function values, convert constructors) would skip them, and each of those passes takes the whole program, so none can run on the new definitions alone; the validator builds its definition tables before it validates, and the semantic product (node ids, indexes, facts) is built from the whole program after it. The stdlib text comes from the pipeline (import, manifests, text filters), which the semantics library does not link. The safe shapes are a provider callback that returns parsed definitions before the passes run (which is a restart again, only cheaper) or the append of TODO-6356.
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
  - scope: the native arena protects the regions of an ended arena (`mprotect` no access) and gives them their access back when the next arena takes one, so each arena that reuses a region makes two system calls: 3,000,000 arenas of one small text took 0.19 to 0.25 s before (about 0.07 microseconds each) and 5.9 to 6.1 s after (about 2.0), measured in a quiet moment on macOS arm64 (docs/todo_log.md). A protect of one page costs the same as one of the whole 256 KiB region, so the cost is the call, not the pages.
  - implementation_notes: options for the owner: (a) accept it (an arena per frame costs microseconds); (b) keep the most recently ended region unprotected until the next arena end, which spends no call on a loop of one arena at a time and leaves the last stale text readable; (c) protect lazily, when more than N regions sit on the free list. Each option weakens the fault for the newest stale text.
  - acceptance:
    - the owner picks an option, or closes the leaf as (a)
  - stop_rule: the cost of the protect and unprotect calls of arenas; no change to which stale uses fault under option (a).
  - repro: native `--emit=native` of a program that opens and ends `StringArena` 3,000,000 times around one `stringFromI32` (see docs/todo_log.md, TODO-6306).

- [ ] TODO-6318: x86_64 native and the JIT emit `CallIndirect`
  - owner: ai
  - status: ready
  - created_at: 2026-11-27
  - phase: Modules and libraries (back ends of TODO-6283, split from TODO-6312)
  - parallel_track: lib-shapes-backends
  - scope: the x86_64 native emitters (src/native_emitter, ELF) and the Linux x86_64 JIT (src/native_emitter/NativeJit.cpp) emit the opcodes as the arm64 emitter does after TODO-6312 (a table of function entries, `call` through a register with the argument stack of a `Call`). x86_64 native and the JIT keep the expansion until then, so the expansion list holds them. This needs an x86_64 Linux machine to build and run.
  - acceptance:
    - the closure programs of the program matrix run on x86_64 native and the JIT without the expansion, on a machine that can run them
    - full release gate green
  - stop_rule: x86_64 native and JIT code generation of the opcodes.
  - repro: `--emit=native` on x86_64 of a program with `Function` values: its IR holds a compare chain instead of `CallIndirect`.
  - note: checked 2026-12-09 (lang-b) on an arm64 macOS machine and left unstarted. Every x86_64 test (the ELF programs of the native backend, tests/unit/ir_pipeline/optimizer/test_ir_native_jit.cpp) is built only for Linux/x86_64 (tests/SuiteRegistrations.cmake), and no x86_64 emulator or Linux VM is installed, so the acceptance (closure programs run without the expansion) cannot be met or checked there; bytes written without running them would not show a wrong dispatch routine or a broken register-allocated value stack. Needs a worker on Linux/x86_64; the arm64 design is src/native_emitter/NativeEmitterInternalsArm64Indirect.h.

- [ ] TODO-6315: The expansion of indirect calls is deleted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6318
  - created_at: 2026-11-26
  - phase: Modules and libraries (end of TODO-6283)
  - parallel_track: lib-shapes-backends
  - depends_on: TODO-6312, TODO-6313, TODO-6314, TODO-6318
  - scope: `expandIndirectCalls` (src/ir/IrIndirectCallExpansion.cpp) and its call in `prepareIrModule` go once every target runs the opcodes. Done 2026-11-27: arm64 native, Wasm and the C++ targets run them, the expansion is run for x86_64 native only, and GLSL refuses a module that has them with a message that names the opcode (test in tests/unit/runtime/test_ir_indirect_calls.cpp). What is left: TODO-6318 (x86_64 native and the JIT) must close first, then delete the pass, its header, its tests and the x86_64 call.
  - acceptance:
    - no source file mentions the expansion
    - full release gate green
  - stop_rule: deleting the compatibility expansion.
  - repro: `grep expandIndirectCalls src` finds the pass today.

- [~] TODO-5973: SoA rewrite passes share one context and one walker
  - owner: ai
  - status: in_progress
  - claimed_by: reuse-a (worktree-agent-a7863bef322c6bc3f), 2026-11-13
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 11)
  - parallel_track: reuse-soa-rewrites
  - scope: src/semantics/SemanticsValidateExperimentalSoaFieldViewRewrites{,CarrierRewrites,HelperRewrites}.cpp and SemanticsValidateBuiltinSoaRewrites{,AccessCountRewrites,MutatorRewrites}.cpp each have a recursive expression walker and a statement walker threaded with the same 8-9 arguments (`bindings`, `allBindings`, `soaCollectionReturnDefinitions`, `specializedSoaVectorElementTypes`, `structFieldNames`, `structPaths`, `visibleSoaFieldHelpers`, the namespace) and repeat the receiver-resolution preamble (`tryReceiverBinding`). The FieldView and HelperRewrites walkers differ in about 120 of 200 lines after renaming. SemanticsValidateBuiltinSoaRewritesAccessCountRewrites.cpp is the most duplicated file in src (67% exact, 75% identifier-normalized). Add a `SoaRewriteContext`, one expression/statement visitor with a per-pass callback, one shared receiver resolver, and a table (name, arity, replacement path) for the access/count rewrites. Before starting, check whether the experimental SoA field-view surface is scheduled for removal; if it is, delete instead of refactoring and say so in the commit.
  - acceptance:
    - one walker and one context serve all six files; the access/count rewrites are table rows
    - SoA semantics, compile-run and program-matrix tests keep their results; AST dumps after semantics of the SoA examples are unchanged
    - full release gate green
  - stop_rule: the six SoA rewrite files and their shared unit only.
  - notes: Safe alongside the lowerer and backend leaves.

- [ ] TODO-5976: The semantic product publishes parsed types, and the lowerer stops re-parsing type text
  - owner: ai
  - status: deferred
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 3)
  - parallel_track: reuse-type-model
  - depends_on: TODO-5961
  - scope: The semantic product carries about 45 `*TypeText*` strings (include/primec/frontend/SemanticProduct.h) and the lowerer re-splits them (163 `splitTemplateTypeName` calls; IrLowererLowerInference* about 5,400 lines and IrLowererSetupType* about 5,700 lines). docs/spec/semantics-lowering-boundary.md says lowering should consume the product without re-derivation; the remaining fallbacks are marked at src/ir_lowerer/IrLowererLowerInferenceBaseKindHelpers.cpp:446 and IrLowererLowerStatementsCallsStage.cpp:314. include/primec/support/CanonicalReceiverType.h is the only structured type today. Publish a parsed, interned type reference (base, arguments, element family, resolved receiver) next to the text fields and move lowerer call sites onto it. Deferred: needs scoping into leaves (which fields first, how the reference is interned, memory cost) after TODO-5961 lands.
  - acceptance:
    - to be written when scoped: the lowerer's `splitTemplateTypeName` call count falls to a stated target, and lowering time on the benchmark suite does not rise
  - stop_rule: do not start before it is split into leaves.
  - notes: deferred: needs scoping.

- [ ] TODO-5977: Semantics diagnostics go through one builder
  - owner: ai
  - status: deferred
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 15)
  - parallel_track: reuse-diagnostic-builder
  - scope: `failExprDiagnostic` is a member (src/semantics/SemanticsValidatorPrivateCore.h:399, used from 63 files), but 81 local `auto fail*Diagnostic = [&]` lambdas also exist (`failExprRootDiagnostic` x9, `failStatementDiagnostic` x4, two each of `failPassesEffects*`, `failNamedArgument*`, `failInferDefinition*`, `failContainerHelper*`), each choosing its own span, label and related-span logic. First list them with what each does differently (a table in docs/todo_log.md under this id); then decide whether a builder is worth it. Deferred: not checked whether the lambdas differ in behavior.
  - acceptance:
    - to be written after the survey: the lambdas that only set a message and a span use one builder, and diagnostic text of the semantics tests is unchanged
  - stop_rule: survey first; do not refactor before the table exists.
  - notes: deferred: needs the survey. Do not run alongside TODO-5960.

- [~] TODO-5987: The lowerer's include-only fragments become components
  - owner: ai
  - claimed_by: lang-b (worktree-agent-a0c33b914e0694284), 2026-12-09
  - status: ready
  - created_at: 2026-11-13
  - phase: Code reuse (docs/CodeReusePlan.md, section 6; proposed by TODO-5968)
  - parallel_track: lowerer-fragments
  - scope: Five src/ir_lowerer headers are not headers: they are bodies of one function, `#include`d in the middle of it to stay under the 1,200-line cap (src/ir_lowerer/IrLowererLowerReturnEmitStage.cpp:467, :473 and :482 include the first three; IrLowererLowerEmitExprContinued.h:497 includes the tail dispatch). Proposed split, one leaf each (they share one function, so they cannot run in parallel): (1) `IrLowererLowerStatementsBindingsContinued.h`, 1,195 lines: the binding-statement lowering from the callee struct surface (`declaredStructSurface`/`calleeStructSurface`) through brace constructors to the initializer kinds; extract (a) struct-surface resolution of a binding's initializer callee and (b) one lowering function per initializer kind (brace constructor, call, literal, reference) taking an explicit binding context. (2) `IrLowererLowerStatementsExprContinued.h`, 885 lines: expression-statement lowering; extract the key-value helper paths (`statementsExprHelpers.resolveSameFamilyKeyValueHelperMemberName`, `keyValueHelperMetadata`, the count helper) as a key-value statement component and the gfx `Buffer.allocate` handling as its own function. (3) `IrLowererLowerEmitExprContinued.h` (497 lines) with `IrLowererLowerEmitExprTailDispatch.h` (1,000 lines) and `...TailDispatchHelpers.{h,cpp}` (71 lines): the tail of `emitExpr`; turn the tail dispatch into an ordered list of rules named by call family (pick/match, native calls, collection helpers, constructors), each taking a plain-data emit context, as TODO-5966, TODO-5967 and TODO-5968 did for semantics. Each leaf is done when its fragment is gone, `check_include_layers.py` and the lowerer tests pass, and IR dumps of examples/ are identical.
  - acceptance:
    - the three leaves above exist as task blocks with their own scope, acceptance and stop_rule
  - stop_rule: this leaf only files the split; no lowerer code changes.
  - notes: Stay out of src/ir_lowerer while TODO-5972 and TODO-5963 are open.
  - progress: 2026-12-09 (lang-b), first step of leaf (1): the vector-constructor classification (`isCollectionVectorConstructorCallee` and `...Path`) and `matchesGeneratedSpecializedCollectionType` are now one component, src/ir_lowerer/IrLowererStructInitializerCallee.cpp, replacing five copies; the fragment IrLowererLowerStatementsBindingsContinued.h lost two local lambdas (1,197 to 1,160 lines), and IrLowererStructReturnPathHelpers.cpp, IrLowererLowerEmitExprTryHelpers.cpp, IrLowererLowerStatementsExprHelpers.cpp and IrLowererLowerEmitExpr.h use the component. IR dumps of the other example apps are identical to before. Left: all five fragments still exist; they share a long chain of locals captured by reference (`info`, `initCallee`, `initStruct`, `localsIn`, `nextLocal`, `setupStage`), so the next step is a plain-data binding context struct (the lambdas `registerOwnedStructLocal` and `adoptStructInitializerCallee` first) and then one function per initializer kind.
  - progress: 2026-12-09 (lang-b), second step of leaf (1): `adoptStructInitializerCallee` is now the pure function `structTypeNameAfterInitializer` and `registerOwnedStructLocal` the function `registerOwnedStructLocal(setupStage, defMap, resolveStructSlotLayout, allocTempLocal, info)`, both in src/ir_lowerer/IrLowererStructInitializerCallee.{h,cpp}; the fragments are 1,187 (IrLowererLowerStatementsBindings.h, which ends inside the old lambda: that lambda was split across the two files) and 1,147 lines; IR dumps of the other example apps are identical. Left: the fragments still exist and still share `info`, `initCallee`, `initStruct`, `localsIn`, `nextLocal` and `setupStage` by reference; next is a `BindingInitContext` of those values and one function per initializer kind (brace constructor, call, literal, reference), starting with the map-like branch that follows `registerOwnedStructLocal`.

- [ ] TODO-6427: A program with a large constant table emits megabytes of C++ and compiles for minutes
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (examples/apps/hsk1_tutor/docs/Hsk1TutorPlan.md)
  - parallel_track: emit-size
  - scope: the HSK 1 tutor's course (about 140 items, 120 words, 18 lessons built by `push(Item{...})` calls) makes `primec --emit=optcpp` write a 13 MB `app.cpp`, and `primec --emit=optexe` (emit plus the C++ compile) takes about six minutes on the development machine, which also makes the deploy build (g++ 14 -O2 -static) slow. Find why a struct literal in a vector push costs so many lines (inlining of the constructor helpers, one temporary per field) and emit data-shaped initialisation compactly, or give programs a constant-table form; TODO-6412 moved the content to JSON, and the output did not shrink: it grew from 13.4 MB (571,503 lines, `--emit=optexe` about 3 minutes) to 16.2 MB (692,702 lines, about 4 minutes), because the course structs now hold `String` values and each copy of an `Item` (16 strings) inlines a field-wise copy; TODO-6435 (no way to borrow a vector element) is the cause the app can name.
  - acceptance:
    - the emitted C++ for the tutor course shrinks by at least a factor of five, or a documented table form emits one initializer per row
    - `primec --emit=optexe examples/apps/hsk1_tutor/main.prime` is measured before and after and the numbers are in the result
    - focused tests only (the owner's machine is slow)
  - stop_rule: emission size for struct literals in pushes; no new optimisation passes elsewhere.
  - repro: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o app.cpp; wc -c app.cpp` prints about 13,400,000 and `c++ -std=c++23 -O2 -pthread app.cpp stdlib/std/net/native/net_shim.cpp stdlib/std/os/os_posix.cpp` runs for minutes.
  - notes: measured 2026-12-08 with element references (`location(values[i])`): turning the tutor's 72 read-only `[T] x{place[i]}` locals into `[Reference<T>] x{location(place[i])}` (in a scratch copy; the app is unchanged) makes `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` write 114,619,760 bytes and 4,918,112 lines instead of 120,147,723 bytes and 5,169,419 lines (-4.6% bytes, -4.9% lines; emit 112 s instead of 119 s on a loaded machine). The element copies are not where most of the output comes from.
  - measurement (2026-12-03, StepByStep at fa00e143e, `--emit=optcpp`): 27.3 MB, 1,168,632 lines, 601 functions. Most of it is a few inlined bodies: `/parse_course` is 40 source lines (examples/apps/hsk1_tutor/course_load.prime) and emits one 111,793-line C++ function with a 25,912-slot `frame`; `/hsk_app` 79,694 lines (16,339 slots); `/main` 59,411; `serveWorkersUntil` 28,351; each `hsk_app` route lambda 14,000-25,000. Line shapes across the file: `sN = frame[N]` 320,796; `frame[N] = sN` 200,529; constant loads 177,813; address adds 127,342; `*ps_resolve(...) =` 65,004 and `= *ps_resolve(...)` 56,163 (a resolved load or store per field), 43,420 labels. The size comes from inlining field-wise struct copies and destroys (16-field `Item`, `String` fields) at every use instead of calling one copy/destroy helper per type, plus one C++ statement per stack-machine IR op with no copy propagation. Directions to weigh: an inlining budget (do not inline a callee past N IR ops or into a body past M), out-of-line copy/destroy helpers per struct type, and peephole folding of `s = frame[a]; frame[b] = s` pairs in the optcpp emitter. Reproduce: `examples/apps/hsk1_tutor/deploy/prepare.sh`, then measure `deploy/src/app.cpp`.
  - notes: measured 2026-12-08 (lang-a, release primec on origin/master of that evening, 11-core machine): `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 120,150,837 bytes and 5,169,480 lines in 165 s (user 119 s), 1,817 functions; the largest are 250,770, 200,310 and 150,693 lines, the first with a 52,746-slot `frame`. Line shapes: `sN = frame[N]` 1,451,885; `frame[N] = sN` 926,325; constant loads 761,063; adds 551,355; `sN = sN` 281,915; resolved stores 281,472 and loads 228,569; labels 188,878. A field copy of a struct is 8 emitted lines (about 350 bytes): address of the target field, address of the source field, a resolved load and a resolved store. Folding the stack temporaries into expressions in the optcpp emitter would cut lines about 8x but bytes only about 3x, so the factor of five needs out-of-line copy/destroy helpers per struct type in the lowerer (or an inlining budget); lang-a released the leaf for that larger change.
  - notes: 2026-12-09 (lang-a): split. TODO-7095 (done) makes the copy and destroy helpers of a struct real calls on the address ABI: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` went from 120,150,837 bytes and 5,169,480 lines to 70,502,423 bytes and 2,964,781 lines (user 59 s); the inline report puts `String.Destroy` at 95,404 added instructions instead of 1,114,304 and `String.Copy` at 63,609 instead of 899,613. Left: TODO-7096 (a `Reference<T>` result, 445,745 instructions from `Sessions.openAt`) and TODO-7097 (one C++ statement per stack operation in the optcpp emitter). TODO-7096 (done) took it to 57.2 MB and 2.36 million lines; TODO-7097 (done, 2026-12-09) folds the stack temporaries into expressions: 25.4 MB and 764,592 lines. `--emit=optexe` of the tutor (with the net and os shims linked) takes 140.7 s before and 134.7 s after TODO-7097, so the C++ compiler's time is no longer the size of the file; the next measurement says where it goes.
  - notes: 2026-12-09 (lang-a): measured after TODO-7096 and TODO-7097: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 25,386,646 bytes and 764,592 lines (120,150,837 and 5,169,480 at the start of the split, so 4.7 times smaller in bytes, just short of the factor five); `primec --emit=optexe` with `--link-arg stdlib/std/net/native/net_shim.cpp --link-arg stdlib/std/os/os_posix.cpp` takes 134.7 s (140.7 s before TODO-7097), 3.2 GB peak. Line shapes now: `frame[N] = frame[N];` 109,990; labels 90,017; `*PS_R(..) = *PS_R(..)` field copies 89,342; constant stores 78,864; `frame[N] = PS_L(N)` 53,604. The largest function is 34,069 lines. Left: TODO-7107.
  - notes: 2026-12-09 (lang-a): measured after TODO-7107 (labels only for jump targets). `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 25,295,401 bytes and 728,554 lines, 4.75 times smaller in bytes than the 120,150,837 at the start of the split (the factor five and the 24 MB target are not met, 1.3 MB short); `--emit=optexe` takes 137.4 s (138.4 s before TODO-7107). The C++ compile is the optimizing back end on the 34,000-line functions: `clang++ -ftime-report -O2` puts 100 s in machine code generation (instruction selection 33 s, 22 s of it system time) and 51 s in the optimizer, while the same file at `-O0` takes 18 s. Left: TODO-7151.

- [ ] TODO-7151: The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines
  - owner: ai
  - status: ready
  - created_at: 2026-12-09
  - phase: emit size (split from TODO-6427)
  - parallel_track: emit-size
  - scope: `primec --emit=optexe examples/apps/hsk1_tutor/main.prime` (net and os shims linked) takes 137 s, 100 s of it in machine code generation and 51 s in the optimizer of `clang++ -O2`; the same C++ at `-O0` takes 18 s. The tutor's largest emitted functions are about 34,000 lines. Measure with `-ftime-trace` which functions carry the time and what shape makes them slow (one `frame` array whose every slot is addressable, labels and gotos of a huge function, many `PS_R` calls), then change the emitter so the compile gets cheaper: for example `frame` locals that nothing addresses become plain `uint64_t` variables, or a function above a size limit is written with `__attribute__((optnone))` or `[[clang::minsize]]`-style hints only where behaviour is unchanged. Do not lower the default host optimization level for all programs.
  - repro: `time clang++ -std=c++23 -O2 -ffp-contract=off -pthread -ftime-report app.cpp stdlib/std/net/native/net_shim.cpp stdlib/std/os/os_posix.cpp -o app` over `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o app.cpp`.
  - acceptance:
    - the `-ftime-trace` result names the functions and passes that carry the time
    - `primec --emit=optexe` of the tutor is measured before and after, and the optexe tests and benchmarks (`./scripts/benchmark.sh`) show no slower run time
    - TODO-6427 is closed or its remaining gap named
  - stop_rule: the optcpp emitter's function shape; no IR or lowerer changes.

- [ ] TODO-7160: `readTextInto`, `writeText` and `makeDirectories` do not run in a program compiled with the native backend or optexe
  - owner: ai
  - status: ready
  - created_at: 2026-12-09
  - phase: Compiled backends (found by TODO-7123)
  - parallel_track: emit-size
  - scope: `/std/text/view` `readTextInto` and `writeText` and `/std/os` `makeDirectories` work on the VM (`primevm`, `primec --emit=vm`) but not in a compiled program: `primec --emit=native` refuses `readTextInto` (`string heap function is not available on the native backend yet`) and an optexe build links `_ps_os_make_directories`, which the headless/UI link does not provide (`Undefined symbols ... _ps_os_make_directories`). A program such as the editor, which is also built as a compiled program (tests/NativeUiTests.cmake), therefore cannot call `/std/outline_metadata` `load_metadata` and `save_metadata`; TODO-7123 reads and writes `.ps/metadata.json` with `ps_ui_read_text` and `ps_ui_write_text` instead. Make the file functions of those two modules available to the native backend and to an optexe link (the shim `stdlib/std/os/os_posix.cpp` already holds the `ps_os_*` functions), or document which backends have them in docs/spec/stdlib-reference.md.
  - repro: a program that calls `load_metadata(folder.view())` (import /std/outline_metadata/*) and is built with `primec --emit=native` or `scripts/build_native_app.sh --backend headless`; the editor of TODO-7123 with `load_metadata` in `refreshReview` fails in `native_ui_compiled_editor_native` and `native_ui_compiled_editor_headless` with the two messages above.
  - acceptance:
    - the repro compiles and runs on the VM, the native backend and optexe with the same output
    - the stdlib reference says which backends the file functions have
  - stop_rule: the file functions named above; no other string-heap function.

- [~] TODO-6859: Switch `IrLowerer` to consume `HirModule` and delete duplicated AST type/method/template re-inference helpers
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Migrate `src/ir_lowerer/` to lower directly from `HirModule` instead of re-inferring types, overloads, method targets, and template strings from raw AST nodes. Delete the duplicated inference and resolution layers (`IrLowererSetupTypeReturnKindHelpers.cpp`, `IrLowererSetupTypeMethodCallResolution.cpp`, `IrLowererBindingTypeHelpers.cpp`, `IrLowererLowerInferenceFallbackSetup.cpp`, `IrLowererUninitializedStructInference.cpp`, `IrLowererUninitializedTypeHelpers.cpp`, etc.) and replace string-based `SemanticProgram` lookups with direct HIR reads.
  - acceptance:
    - `IrLowerer` takes `const HirModule &` with no fallback AST type/overload/template re-inference
    - duplicated inference/resolution `.cpp` files in `src/ir_lowerer/` are deleted
    - full release gate green
  - stop_rule: `IrLowerer` HIR migration and deletion of duplicated semantic-resolution helpers only.

- [~] TODO-6860: Define typed SSA/CFG IR (`SsaModule`, blocks/phis, explicit value types) and verifier
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Introduce a typed SSA/CFG intermediate representation (`SsaModule`, `SsaFunction`, `SsaBlock` with block parameters / phi nodes, `SsaValue` with explicit `i32`/`i64`/`u64`/`u8`/`f32`/`f64`/`bool`/`ptr` types, explicit terminators `br`/`cond_br`/`ret`/`trap`), a dominance/type verifier, text printer/serializer, and a translator between PSIR and `SsaModule` so the new IR can be validated incrementally against existing programs.
  - acceptance:
    - `SsaModule` verifier enforces dominance, block-parameter arity/type matching, and well-typed operands on every instruction
    - existing compile-run/IR test corpus round-trips cleanly through `SsaModule` verification
    - full release gate green
  - stop_rule: `SsaModule` types, verifier, printer, and PSIR bridge only; optimizer and backend cutover are `TODO-6861` and `TODO-6862`.

- [~] TODO-6861: Port IR optimizer passes onto typed SSA IR and delete on-demand `IrCfg` stack-depth reconstruction
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6860
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Port the IR optimization pipeline (`const-fold`, `cfg-simplify`, `peephole`, `dead-store`, `copy-prop`, `local-sroa`, `loop-rotate`, `if-convert`, and `IrInliner`) to run natively on `SsaModule` instead of reconstructing basic blocks and operand-stack depths on flat PSIR bytecode via `IrCfg`. Retire the stack-bytecode versions of those passes once differential optimization checks pass.
  - acceptance:
    - `scripts/differential_opt_check.py` and all optimizer unit tests pass on `SsaModule` passes
    - on-demand `IrCfg` stack-depth reconstruction is removed from the optimizer pipeline
    - benchmark suite shows equal or better code quality and compile time; full release gate green
  - stop_rule: optimizer pass migration to `SsaModule` only; backend lowering cutover is `TODO-6862`.

- [~] TODO-6862: Lower typed SSA IR directly to VM, `optcpp`, Wasm, and native regalloc (retiring `IrVirtualRegister` and wrap opcodes)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6861
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Connect `SsaModule` directly to `IrToOptCppEmitter`, `WasmEmitter`, native ARM64/x86_64 register allocation, and a thin SSA-to-VM-bytecode emitter (keeping the VM's fast stack/register execution format as a backend target rather than the compiler's middle-end IR). Delete the separate `IrVirtualRegister` layer (`src/ir/IrVirtualRegister*.cpp`) and eliminate explicit `SextI32`/`ZextU8` wrap opcodes in favor of typed SSA operations.
  - acceptance:
    - all backends emit directly from `SsaModule` and pass the full backend parity and program matrix suites
    - `src/ir/IrVirtualRegister*.cpp` is deleted
    - full release gate green
  - stop_rule: backend cutover to `SsaModule` and deletion of `IrVirtualRegister` only.

- [~] TODO-6866: Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Pure numeric semantics (`IrPureSemantics.h`) are currently re-implemented independently in `VmFastKernel.cpp`, `IrToOptCppEmitter.cpp`, ARM64 stack + regalloc, x86_64 stack + regalloc, and `WasmEmitter.cpp`, causing recurring drift (wrapping arithmetic, `INT64_MIN / -1`, div-by-zero traps, float-to-int saturation/NaN). Route `VmFastKernel` directly through `IrPureSemantics.h` helpers, add a single exhaustive edge-case conformance test matrix covering every backend, and collapse/retire duplicated native stack-template arithmetic/conversion helpers where the regalloc emitter already covers the opcodes (coordinating with `TODO-6051` and `TODO-6059`).
  - acceptance:
    - `VmFastKernel` calls `IrPureSemantics.h` helpers instead of duplicating numeric logic
    - exhaustive numeric edge-case matrix (`INT64_MIN / -1`, `x / 0`, `NaN`/`Inf`/negative/overflow float-to-int, `i32`/`u8` wrap) runs across VM, `optcpp`, Wasm, and native backends
    - duplicated stack-template emission code in `src/native_emitter/` is reduced cleanly; full release gate green
  - stop_rule: numeric semantics unification and native stack-template deduplication only.

- [~] TODO-6867: Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - scope: `src/native_emitter/NativeEmitterInternalsArm64*` hand-assembles a separate raw-pointer pooled allocator in machine code with Darwin-hardcoded `pthread_mutex_t`/`pthread_cond_t` signatures (`0x32AAABA7`/`0x3CB0B1BB`, `NativeEmitterInternalsArm64Encodings.h:158-159`) and `MRS TPIDRRO_EL0` TLS, diverging from the shared `VmHeapArenas` / `VmHeapCore` memory model used by VM, JIT, and `optcpp`. Extract a small C-ABI runtime library (`libprimestruct_rt`) exposing allocation/free/realloc/text/sync primitives backed by the shared heap implementation and have native ARM64 (and x86_64) emit calls into it instead of hand-assembling OS-specific allocator/mutex internals.
  - acceptance:
    - ARM64 native executables link against the shared runtime ABI for heap/text/sync operations with no hardcoded Darwin pthread struct signatures in machine code
    - native threading, heap, and benchmark suites pass with no regression beyond budget
    - full release gate green
  - stop_rule: shared C-ABI runtime extraction and ARM64 native cutover only.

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
    - `scripts/check_spec_docs.py` and `./scripts/compile.sh --release` pass cleanly
  - stop_rule: directory relocation and path updates only; no app or compiler behavior changes.

- [ ] TODO-6872: Reorganize flat `docs/` into Diátaxis categories (`spec/`, `guides/`, `architecture/`, `roadmap/`)
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 1 (docs organization)
  - parallel_track: repo-architecture
  - scope: `docs/` currently contains 61 flat markdown/TSV files mixing normative specs, contributor guides, design plans, historical inventories, and task tracking. Organize `docs/` into `docs/spec/` (existing normative spec), `docs/guides/` (`CodeExamples.md`, `Embedding.md`, `Coding_Guidelines.md`, `TestWatchdog.md`, etc.), `docs/architecture/` (ADRs and active design plans), and `docs/roadmap/` (`todo.md`, `todo_finished.md`, `todo_archive/`, `todo_log.md`, `failing_tests.md`, inventories/TSVs), keeping `docs/PrimeStruct.md` as the top-level doc index. Update `scripts/check_spec_docs.py`, `scripts/check_todo_references.py`, `scripts/archive_todo_finished.py`, `scripts/check_failing_tests_doc.py`, `AGENTS.md`, and cross-doc links. Coordinates with `TODO-6869` for `Hsk1*` docs.
  - acceptance:
    - top-level `docs/` contains only the index (`PrimeStruct.md`) and the four category directories (`spec/`, `guides/`, `architecture/`, `roadmap/`)
    - `scripts/check_spec_docs.py`, `scripts/check_todo_references.py`, `scripts/check_failing_tests_doc.py`, and `scripts/archive_todo_finished.py` pass with updated paths
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: documentation reorganization and link/tooling path updates only; no semantic spec edits.

- [ ] TODO-6873: Categorize `scripts/` into `dev/`, `checks/`, `packaging/`, `demos/`, and `codegen/` with root compatibility entrypoints
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 1 (scripts organization)
  - parallel_track: repo-architecture
  - scope: `scripts/` currently has 94 flat files mixing human dev entrypoints, 30+ CI architecture checks, app bundlers, demo runners, and code generators. Group scripts into `scripts/dev/` (`benchmark.sh`, `code_coverage.sh`, `lines_of_code.sh`, `test_count.sh`, etc.), `scripts/checks/` (all `check_*.py` and their allowlists/waivers), `scripts/packaging/` (`bundle_macos_app.sh`, `build_ios_embed.sh`, `make_app_icon.py`, etc.), `scripts/demos/` (`run_*_spinning_cube*.sh`, `run_canonical_*.sh`), and `scripts/codegen/` (`generate_*.py`). Keep `./scripts/compile.sh` at its existing path and contract per `AGENTS.md`, and update all CMake, CTest, `tests/scripts/`, CI, and doc references. Coordinates with `TODO-6868` and `TODO-6869`.
  - acceptance:
    - `scripts/` is organized into `dev/`, `checks/`, `packaging/`, `demos/`, `codegen/`, and `refactor/` with `./scripts/compile.sh` preserved unchanged in contract
    - all script self-tests under `tests/scripts/` and all CTest script checks pass
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: script categorization and caller path updates only; no changes to check thresholds or build behavior.

- [ ] TODO-6874: Replace hand-maintained `PrimeStructManaged*Suites.cmake` shard ranges with automated test-shard generation
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 2 (build & test ergonomics)
  - parallel_track: repo-architecture
  - scope: Nine `cmake/PrimeStructManaged*Suites.cmake` files manually track `TOTAL_CASES` and `RANGE_LAST` shard bounds, causing registration churn every time a test case is added or removed. Replace manual shard range math with a deterministic shard generator (or CMake-time/script-synced manifest driven by doctest `--list-test-cases`) so adding or removing a `TEST_CASE` no longer requires hand-editing shard tables, while preserving parallel CTest balance and `check_test_registration.py` guarantees.
  - acceptance:
    - manual `TOTAL_CASES`/`RANGE_LAST` edits are no longer required across `cmake/PrimeStructManaged*Suites.cmake`
    - `scripts/check_test_registration.py` and `PrimeStruct_test_inventory` pass with zero dropped or duplicated cases
    - `./scripts/compile.sh --release` passes with no wall-time regression
  - stop_rule: test-shard registration automation only; no changes to test assertions.

- [ ] TODO-6875: Firewall public vs. private headers by moving 78 internal `include/primec/ir_lowerer/` headers into `src/ir_lowerer/` and `include/primec/testing/` into `tests/support/`
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (header firewall)
  - parallel_track: repo-architecture
  - scope: `include/primec/ir_lowerer/` currently exposes 78 private lowering headers in the public include root, and `include/primec/testing/` exposes 17 test-only headers alongside production APIs. Move internal lowering headers beside their `.cpp` files under `src/ir_lowerer/` (keeping only genuine cross-component entrypoints like `IrLowerer.h` public), move `include/primec/testing/` into `tests/support/`, and enforce `PRIVATE` include directories in CMake so downstream libraries cannot include private headers.
  - acceptance:
    - `include/primec/ir_lowerer/` contains only public lowerer entrypoints (or `IrLowerer.h` lives under `include/primec/ir/`) and `include/primec/testing/` is relocated to `tests/support/`
    - `scripts/check_include_layers.py` passes with a smaller or empty allowlist
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: header relocation and CMake `PUBLIC`/`PRIVATE` include-dir tightening only; no functional compiler changes.

- [ ] TODO-6876: Unify top-level `compiler/` and `runtime/` component topology (`compiler/{support,syntax,sema,ir,backends,driver,bin}` and `runtime/{vm,embed,ui}`)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6875
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (component monorepo)
  - parallel_track: repo-architecture
  - scope: Consolidate scattered sibling directories into self-contained component directories, each owning its own `CMakeLists.txt`, `include/` (public API), and `src/` (implementation + private headers): group `text_filter`, `parser`, `ast`, and `frontend` under `compiler/syntax/`; group `backend`, `native_emitter`, and `wasm_emitter` under `compiler/backends/{registry,cpp,opt_cpp,glsl,native,wasm}/`; group `support`, `semantics`, `ir` + `ir_lowerer`, `pipeline`, and `bin/main.cpp` under `compiler/`; and group `runtime` (+ `primevm_main.cpp`), `embed`, and `ui` (+ `native_ui_headless_runner`) under `runtime/{vm,embed,ui}/`. Shrink root `CMakeLists.txt` to top-level options and `add_subdirectory()` orchestration. Preserve history with `git mv`.
  - acceptance:
    - all compiler and runtime targets build from their self-contained `compiler/*` and `runtime/*` subdirectories
    - root `CMakeLists.txt` is <= 200 lines
    - all existing library/executable target names and install exports remain intact; `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory and CMake component reorganization via `git mv` only; no semantic or codegen changes.

- [ ] TODO-6877: Upgrade `check_include_layers.py` into a manifest-driven full-DAG architectural firewall (`architecture.toml`)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (architecture-as-code)
  - parallel_track: repo-architecture
  - scope: `scripts/check_include_layers.py` currently checks only a narrow subset of boundaries (`include -> src`, `src -> tests`, `ir_lowerer -> semantics`, `tests -> src`). Define the complete component dependency DAG (`support -> syntax -> sema -> ir -> backends -> driver`, `ir -> runtime/vm`, etc.) in a single declarative `architecture.toml` manifest and upgrade `check_include_layers.py` to validate both `#include` edges and CMake `target_link_libraries` edges against it, with unit tests under `tests/scripts/`.
  - acceptance:
    - `architecture.toml` declares every `compiler/*` and `runtime/*` component and its allowed upstream dependencies
    - `check_include_layers.py` validates both `#include` and CMake link edges against `architecture.toml` and fails on any undeclared reverse or cross-layer dependency
    - script self-tests and `./scripts/compile.sh --release` pass cleanly
  - stop_rule: manifest and layer-checker enforcement only; no new compiler features.

- [ ] TODO-6878: Decompose the 394-file `sema` megadir into cohesive domain subdirectories
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 4 (megadir decomposition)
  - parallel_track: repo-architecture
  - scope: `src/semantics/` (relocated to `compiler/sema/src/` by `TODO-6876`) holds 394 flat files with zero subdirectories, relying on long filename prefixes for grouping. Subdivide it via `git mv` into cohesive domain directories (`core/`, `expr/`, `inference/`, `statements/`, `monomorph/`, `reflection/`, `effects/`, `product/`), updating `compiler/sema/CMakeLists.txt`, internal includes, and `check_source_file_sizes.py` / `check_include_layers.py` paths.
  - acceptance:
    - zero flat `.cpp` sprawl remains at the root of `compiler/sema/src/`; every file belongs to a named domain subdirectory
    - `git log --follow` preserves history via `git mv`
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory subdivision via `git mv` and build/include path updates only; no validator logic changes.

- [ ] TODO-6879: Decompose the 222-file `ir_lowerer` megadir into cohesive domain subdirectories
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 4 (megadir decomposition)
  - parallel_track: repo-architecture
  - scope: `src/ir_lowerer/` (relocated to `compiler/ir/lowerer/` by `TODO-6876`) holds 222 flat files with zero subdirectories. Subdivide it via `git mv` into cohesive domain directories (`core/`, `expr/`, `calls/`, `types/`, `flow/`), updating `compiler/ir/CMakeLists.txt`, internal includes, and guardrail paths.
  - acceptance:
    - zero flat `.cpp` sprawl remains at the root of `compiler/ir/lowerer/`; every file belongs to a named domain subdirectory
    - `git log --follow` preserves history via `git mv`
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory subdivision via `git mv` and build/include path updates only; no lowering logic changes.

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

Dated investigation history for this task goes in `docs/todo_log.md` under
a matching `## TODO-<id>` heading, not inline here.

## Open Tasks

### Queue Summary

Generated from each task block's own `status`/`parallel_track` fields -
re-derive after editing any block rather than hand-editing this table out
of sync with them.

| ID | Title | Status | Track |
| --- | --- | --- | --- |
| TODO-6389 | Each document window draws its own copy of the box view | ready | dev-box-view |
| TODO-6396 | A display click or resize on the AppKit backend names the window of the last display made | ready | dev-box-view |
| TODO-6390 | A snapshot run's picture costs 23 to 35 MB of the process's peak footprint | ready | editor-memory |
| TODO-6377 | The snapshot says which function and instruction allocated each heap block | ready | dev-vm-ownership |
| TODO-6340 | The VM inspector v1 is part of development mode | ready | dev-vm-inspector |
| TODO-6365 | `ps_ui_open_panel` shows a real panel in a snapshot run that gives no answer | ready | ui-panel-snapshot |
| TODO-6359 | The HTTPS benchmark numbers are repeated on an idle machine | ready | https-bench |
| TODO-6367 | One real Let's Encrypt staging certificate is obtained and renewed on a public machine | ready | https-acme |
| TODO-6393 | The first ctest abort of TODO-6380 (49 results, then `Errors while running CTest`) is still unexplained | deferred | test-stability |
| TODO-5752 | x86_64 native and the Linux JIT take the address ABI of real calls | deferred | native-real-calls |
| TODO-6438 | Audio playback and a microphone so listening and speech evidence can leave pending | deferred | hsk1-tutor |
| TODO-6446 | Listening items play Mandarin through the browser's speech synthesis | deferred | hsk1-tutor |
| TODO-6563 | A native speaker reads word groups 1 to 5 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6716 | A native speaker reads word groups 6 to 29 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6888 | A native speaker reads the contrast pairs, usage notes and templates of 2026-12-07 | deferred | hsk1-tutor |
| TODO-7018 | The StepByStep build and route CTest entries add about 700 s to a loaded gate | blocked | hsk1-tutor |
| TODO-6612 | The sentence tags were derived by rules and have not been read by a person | deferred | hsk1-tutor |
| TODO-6427 | A program with a large constant table emits megabytes of C++ and compiles for minutes | ready | emit-size |
| TODO-7151 | The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines | ready | emit-size |
| TODO-7160 | `readTextInto`, `writeText` and `makeDirectories` do not run in a program compiled with the native backend or optexe | ready | emit-size |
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
| TODO-6082 | `borrowed binding: v (root: v, sink: v)` names the sink | deferred | diagnostics-borrow-sink |
| TODO-6085 | The semantics validator uses the shared demangle helper | blocked | diagnostics-demangle-semantics |
| TODO-6067 | x86_64 native emits FMA3 `vfmadd231sd` and `vfmadd231ss` | deferred | stdlib-math-fma |
| TODO-5545 | Record the macOS AppKit manual smoke checklist | deferred | native-ui-macos-manual |
| TODO-6019 | PrimeScroll built by `make.prime` starts as fast as the script's, measured by a person | ready | build-dogfood |
| TODO-5932 | Libraries carry back-end code | deferred | lib-backend |
| TODO-6276 | `optexe` libraries carry a C++ unit | deferred | lib-backend |
| TODO-6277 | Native libraries are object files joined by a linker | deferred | lib-backend |
| TODO-6306 | Ending and reusing a native string arena costs two system calls | deferred | native-arena-stale-text |
| TODO-6318 | x86_64 native and the JIT emit `CallIndirect` | ready | lib-shapes-backends |
| TODO-6315 | The expansion of indirect calls is deleted | blocked | lib-shapes-backends |
| TODO-5987 | The lowerer's include-only fragments become components | ready | lowerer-fragments |
| TODO-5973 | SoA rewrite passes share one context and one walker | ready | reuse-soa-rewrites |
| TODO-5976 | The semantic product publishes parsed types, and the lowerer stops re-parsing type text | deferred | reuse-type-model |
| TODO-5977 | Semantics diagnostics go through one builder | deferred | reuse-diagnostic-builder |
| TODO-6859 | Switch `IrLowerer` to consume `HirModule` and delete duplicated AST type/method/template re-inference helpers | ready | gemini-audit |
| TODO-6860 | Define typed SSA/CFG IR (`SsaModule`, blocks/phis, explicit value types) and verifier | ready | gemini-audit |
| TODO-6861 | Port IR optimizer passes onto typed SSA IR and delete on-demand `IrCfg` stack-depth reconstruction | blocked | gemini-audit |
| TODO-6862 | Lower typed SSA IR directly to VM, `optcpp`, Wasm, and native regalloc (retiring `IrVirtualRegister` and wrap opcodes) | blocked | gemini-audit |
| TODO-6866 | Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths | ready | gemini-audit |
| TODO-6867 | Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI | ready | gemini-audit |
| TODO-6871 | Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/` | ready | repo-architecture |
| TODO-6872 | Reorganize flat `docs/` into Diátaxis categories (`spec/`, `guides/`, `architecture/`, `roadmap/`) | ready | repo-architecture |
| TODO-6873 | Categorize `scripts/` into `dev/`, `checks/`, `packaging/`, `demos/`, and `codegen/` with root compatibility entrypoints | ready | repo-architecture |
| TODO-6874 | Replace hand-maintained `PrimeStructManaged*Suites.cmake` shard ranges with automated test-shard generation | ready | repo-architecture |
| TODO-6875 | Firewall public vs. private headers by moving 78 internal `include/primec/ir_lowerer/` headers into `src/ir_lowerer/` and `include/primec/testing/` into `tests/support/` | ready | repo-architecture |
| TODO-6876 | Unify top-level `compiler/` and `runtime/` component topology (`compiler/{support,syntax,sema,ir,backends,driver,bin}` and `runtime/{vm,embed,ui}`) | blocked | repo-architecture |
| TODO-6877 | Upgrade `check_include_layers.py` into a manifest-driven full-DAG architectural firewall (`architecture.toml`) | blocked | repo-architecture |
| TODO-6878 | Decompose the 394-file `sema` megadir into cohesive domain subdirectories | blocked | repo-architecture |
| TODO-6879 | Decompose the 222-file `ir_lowerer` megadir into cohesive domain subdirectories | blocked | repo-architecture |
| TODO-7064 | `File<Mode>(path)` in a template instance in the `/File` namespace is not lowered | ready | file-surface |
| TODO-7065 | Opening a `File` with `/std/result` imported fails on the VM | ready | file-surface |
| TODO-7127 | Outlines are compared into change classes | blocked | dev-ide-7 |
| TODO-7128 | The change lens compares against a base outline | blocked | dev-ide-7 |
| TODO-7129 | `--dump-stage` can be limited to one definition path | blocked | dev-ide-8 |
| TODO-7130 | The editor shows the lowered form of the leaf under the cursor | blocked | dev-ide-8 |
| TODO-7131 | The raise lint reports literal suffixes and canonical operator calls with a safe fix | blocked | dev-ide-9 |
| TODO-7132 | The raise lint covers indexing, control flow, call spelling, binding types and template arguments | blocked | dev-ide-9 |
| TODO-7133 | The outline counts raisable constructs and the level lens colors boxes by them | blocked | dev-ide-9 |
| TODO-7134 | `[test]` marks a definition as a test and `primec --test` runs the tests on the VM | blocked | dev-ide-10 |
| TODO-7135 | A test run counts instruction hits per definition | blocked | dev-ide-10 |
| TODO-7136 | The outline merges coverage and the coverage lens shows the tests that reach a box | blocked | dev-ide-10 |
| TODO-7137 | `ensure(...)` is the postcondition form next to `require(...)` and is checked at run time | blocked | dev-ide-11 |
| TODO-7138 | The trust lens colors boxes up to Contracted | blocked | dev-ide-11 |
| TODO-7139 | The review queue lists impure, unreviewed boxes with trust None or Tested | blocked | dev-ide-11 |
| TODO-7140 | A formatter writes one canonical surface spelling | blocked | dev-ide-12 |
| TODO-7141 | The formatter reports through diagnostics and the editor can format a document | blocked | dev-ide-12 |

### Ready Now

- TODO-5603 (startup): the real-launch baseline, measured by a person
- TODO-6871 (repo-architecture): Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/`
- TODO-7151 (emit-size): The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines

### Immediate Next 10

1. TODO-5603
2. TODO-6871
3. TODO-7151

### Priority Lanes

- HTTPS (docs/WebAppsPlan.md, HTTPS; decided 2026-12-01: OpenSSL 3, ACME from the first version): TODO-6343 (TLS server sockets) and TODO-6346 (JSON parser) landed; TODO-6344 (HTTPS in `serve`) landed; TODO-6345 (TLS client and HTTPS client) landed; TODO-6359 (idle-machine HTTPS benchmark) is ready outside Ready Now; TODO-6347 (ACME manager) landed; TODO-6348 (example, `todo_web` with a domain) landed; TODO-6391 (two modules' `Writer` clash) is split: the user-side diagnostic is pinned, TODO-6938 (a stdlib module's `Writer` means its own import) and TODO-6939 (drop the full-path workaround) landed; TODO-6368 (bad-nonce test) landed; TODO-6367 (a person checks one real staging certificate) is ready outside Ready Now
- Development mode of the editor, first (docs/AiWorkflowPlan.md, docs/VmInspectorPlan.md; decided 2026-12-01: a mode of the text editor shown only for an opened PrimeStruct project, drawn with native UI components, Metal only for complicated graphics): TODO-6333 (outline) landed; TODO-6336 (display description) landed; TODO-6334 (folder ABI) landed; TODO-6341 (Open Folder with a file tree) landed; TODO-6338 (VM snapshot) landed; TODO-6371 (the lowerer names locals) landed; TODO-6373 (named parameters of an inlined call, hidden address slot of a struct local) landed; TODO-6339 (heap owners and types) landed; TODO-6372 (compiled-program snapshot goldens) landed; TODO-6335 (a project folder turns on the mode) landed; TODO-6377 (allocation table), TODO-6382 (outline rebuild process) landed, TODO-6337 (box view v1) and TODO-6388 (the box view follows the width of its area) landed, TODO-6340 (inspector v1)
- Editor memory (markdown preview; asked 2026-12-02): TODO-6385 (memory report with the web process) landed; TODO-6386 (preview updates in place) landed; TODO-6387 (fixed cost of a markdown window) landed with the cost recorded as AppKit's own; TODO-6390 (the snapshot picture's own memory) is ready outside Ready Now
- Startup, first (docs/NativeUiPlan.md section 1, "Where a launch goes"): TODO-5603, TODO-5821
- Native PrimeScroll, direct native backend (docs/NativeUiPlan.md): deferred TODO-6306 (the cost of protecting arena regions)
- Native UI (docs/NativeUiPlan.md): bytecode size (TODO-6233 benchmark, TODO-6240 VM target and TODO-6232 source units landed; TODO-5536 closed 2026-11-30); ready outside Ready Now  (the inline report) (the backend contract test) (shortcut parsing); deferred TODO-5533 (Windows and Linux backends, platform scope to decide)
- Effects (docs/spec/language-core.md, Effects): option B (an unannotated callee declares the default set) landed with `effects(none)`, the annotated stdlib and the call-site rule; TODO-6231 (inference, analysis only) landed
- Build system (docs/BuildSystemPlan.md; after the startup lane): TODO-6019
- Modules and libraries (docs/ModulesAndLibrariesPlan.md; after the startup lane): TODO-5933 (`ScriptEngine::addLibrary`) and TODO-6216 (the source-hash compiler build id) landed; TODO-6218 (a link merges only the functions the program reaches) landed; TODO-6217 (`Script::libraries()` and the records in the bytecode) landed; deferred TODO-6219 (the check of the records at load, the options wait for the owner); TODO-6032 (`string` and `Pointer<T>` results) landed; deferred TODO-5932 (back-end code in libraries:  measured the library part of `/std/http` at 0.55 to 0.6 s, under the owner's 1 s trigger, so B does not pay yet; TODO-6276 `optexe` unit and TODO-6277 native stay deferred), TODO-6173 (a borrowed sum parameter, refused as a library root with its rule named) landed, TODO-6213 (the named refusal of sum, `Result` and error struct results) landed, TODO-6222 (a public `[sum]` in the interface and a sum result, option A) landed, TODO-6214 (`vector<T>` results), TODO-6215 (collections-root rule for library roots) and TODO-6223 (packed `Result` and error struct results) landed
- Backend parity:  (Wasm control-flow pattern of two file programs) (Wasm `PrintArgv` fault text); deferred TODO-6182 (Wasm file open errors) (Wasm string heap, byte operations, literals, arguments and `LoadStringLength` landed), TODO-6180 and TODO-6331 (Wasm formatting and parsing of floats) landed, TODO-6059, TODO-6051, TODO-6142 (Linux recursion depths) (Wasm concurrency)
- Frontend and diagnostics (split from TODO-5520): deferred TODO-6082, TODO-6085 (a different receiver text in worker query facts), TODO-6207 (the bare `push` on a stdlib `Vector` has no position)
- Fused `fma` (IR opcodes `FmaF32` and `FmaF64`, done on the VM, the C++ emitters, arm64 native and GLSL): deferred TODO-6067 (x86_64 native FMA3, needs an x86_64 machine) (Wasm exact emulation)
- macOS support: TODO-5545 (needs macOS)
- Optimizing backends (docs/OptimizingBackendsPlan.md): flags ; IR dump ; benchmarks ; test matrix; VM speed ; passes ; real calls TODO-5752
- Multithreading (docs/MultithreadingPrototype.md, Threads For Real; docs/WebAppsPlan.md, Concurrency; after the startup lane): TODO-5872; sessions:  (`Request.cookie`) (`setCookie`) (`randomHex`); TODO-5806 (sessions, option A) is done in TODO-6374 (store with expiry), TODO-6375 (handler API) and TODO-6376 (`todo_web` visit counter and docs); TODO-6400 (a cap on the store) is done
- Code reuse (docs/CodeReusePlan.md; two at a time under rule 18): TODO-5973; deferred TODO-5976, TODO-5977
- Lifecycle slots (outside Ready Now): the slots of `map` and `soa` values (`Mutex<map<K, V>>`) landed; found with them and ready: TODO-6349 (a `soa<T>` local leaks its column), TODO-6350 (`count` of a `Reference<soa<T>>`), TODO-6351 (a `Reference<soa<T>>` parameter's identity), TODO-6352 (`.at` on a borrowed map), TODO-6353 (`contains` in a condition), TODO-6354 (`.at` on a taken map)
- Gemini independent audit (`parallel_track: gemini-audit`, claimed by `gemini-audit`): memory safety/UB (TODO-6836..TODO-6839 landed), semantics/effects/borrow soundness (TODO-6840..TODO-6845 landed), IR/optimizer/native correctness (TODO-6846..TODO-6850 landed), frontend/lexer/import/text-filter bugs and TokenTree pipeline (TODO-6851..TODO-6854 landed), C++ backend consolidation and explicit arena cleanup (TODO-6855, TODO-6856 landed), AppKit unit split (`TODO-6865` landed), CMake modularization and scratch cleanup (`TODO-6868` landed), HSK1 doc/script isolation (`TODO-6869` landed), compact `Expr` + `SymbolId`/`TypeId` (`TODO-6857` landed), typed HIR boundary (`TODO-6858` landed, `TODO-6859` ready next), and remaining architectural consolidation (TODO-6860..6862 typed SSA/CFG IR, TODO-6863..TODO-6864 landed, TODO-6866..6867 unified backend semantics and shared native runtime ABI). Overlapping pre-existing items remain on their original tracks (TODO-6411 landed): TODO-6051, TODO-6059, TODO-5976, TODO-5987.
- Repository architecture moonshot (`parallel_track: repo-architecture`): Phase 0 hygiene (`TODO-6870` landed), Phase 1 domain decoupling and docs/scripts organization (`TODO-6871` in Ready Now; `TODO-6872`, `TODO-6873` ready outside Ready Now), Phase 2 automated test-shard registration (`TODO-6874` ready outside Ready Now), Phase 3 public/private header firewall and unified `compiler/` + `runtime/` topology (`TODO-6875` ready outside Ready Now, `TODO-6876` blocked on `TODO-6875`, `TODO-6877` full-DAG `architecture.toml` firewall blocked on `TODO-6876`), and Phase 4 megadir decomposition (`TODO-6878` `sema` and `TODO-6879` `ir_lowerer`, both blocked on `TODO-6876`).
- IDE slices 5 to 12 of docs/AiWorkflowPlan.md, section 9 (filed 2026-12-09; each leaf is `blocked` on its predecessor, in slice order): slice 5 TODO-7120 (canonical hashes, in Ready Now), TODO-7121 (lens selector and structure lens), TODO-7122 (project metadata), TODO-7123 (Reviewed mark, stale summaries); slice 6 TODO-7124 (purity in the outline), TODO-7125 (purity lens), TODO-7126 (`[pure]`); slice 7 TODO-7127 (change classes), TODO-7128 (change lens); slice 8 TODO-7129 (`--dump-definition`), TODO-7130 (lowered pane); slice 9 TODO-7131 and TODO-7132 (raise lint), TODO-7133 (level lens, fix all); slice 10 TODO-7134 (`[test]`), TODO-7135 (coverage counts), TODO-7136 (coverage lens); slice 11 TODO-7137 (`ensure`), TODO-7138 (trust lens), TODO-7139 (review queue); slice 12 TODO-7140 (formatter), TODO-7141 (format diagnostics, editor action). Slice 13 has no leaves. Decisions needed: TODO-7123 (who computes `stale`), TODO-7126 (namespace transforms), TODO-7128 (the base besides the last commit), TODO-7137 (a contract change is breaking), TODO-7140 (comments)
- HSK 1 tutor — text/non-audio quality first (`parallel_track: hsk1-tutor`, before AI audio and video): content & curriculum depth (`TODO-6950`, `TODO-6951` multi-turn roleplay for 15 tasks; `TODO-6952` imageFillers/templates/difficulty-4/item leaks; `TODO-6953` pragmatics & confusables; `TODO-6964` real-world reading artifacts; `TODO-6965` 246 recognition characters & component drills; `TODO-6966` assessment SC3/SC4, early-group bands & Level 5 rubric check), interactive text UX (`TODO-6954` stroke tracing; `TODO-6955` interactive pinyin chart; `TODO-6956` first-visit onboarding; `TODO-6957` tutor rhythm/Close/shortcuts/IME; `TODO-6958` story reader popover & multi-question feedback; `TODO-6959` `/words` & `/progress` redesign; `TODO-6967` passwordless cross-device sync code). Deferred until text is nailed / native review: `TODO-6438`, `TODO-6446`, `TODO-6563`, `TODO-6716`, `TODO-6888`, `TODO-6612`.

### Execution Queue

Run `ready` leaves in the order listed under Immediate Next 10: the leaves that fix leaks and lifecycle (TODO-5853) first. Ready outside Ready Now (the cap is eight): TODO-6019 (a person measures startup), TODO-6198 (a `Slice` built over any pointer), TODO-6234 (the inline report), TODO-6238 (the native UI contract test), TODO-6239 (shortcut parsing); the Wasm leaf found by the Wasm matrix config that is still ready: TODO-6141 (the heap; TODO-6124 tracks it) and TODO-6320 (the first of the three Wasm concurrency leaves of TODO-6128; TODO-6321 atomics and TODO-6322 locks and channels follow it). Decided 2026-11-20 by the owner; each block carries its `decision:` line. Lanes are independent except where a leaf names `blocked_on`; `Ready Now` is capped at eight.

Multithreading (docs/MultithreadingPrototype.md, Threads For Real), after the startup lane (TODO-5772 is done); not above them in Ready Now or Immediate Next 10. In this order (TODO-5792 and TODO-5835, VM tasks and their lowering, are done, and so are TODO-5793, byte-region checks without a map search, TODO-5794, `optexe` per-thread heap arenas, TODO-5795, `optexe` threads for `[spawn]`, `Atomic<i32>` and `Atomic<i64>` in `/std/sync`, TODO-5797, `Mutex<T>` with `locked(body)`, TODO-5846, `optexe` faults when every task waits, TODO-5798, bounded `Channel<T>`, TODO-5656, the atomic `SharedString` owner count, TODO-5802, `serveWorkers`, and TODO-5803, the apps on workers, measured, and the `SharedString` count inside the text block, are done): arm64 native is done: TODO-5799 (pthreads; TODO-5942, TODO-5943), TODO-5800 (per-thread heaps) and TODO-5801 (atomics, `Mutex`, `Channel`; TODO-5950, TODO-5951). TODO-5799 is done, and TODO-5893 (an unused `/std/tuple/*` import is reported as an unknown import path) is done too, and TODO-5894 (tuple destructuring and the destructured multi-wait inside a nested block are expanded; TODO-5849, each destructured multi-wait binding has its own result type, is done) is done too, and TODO-5847 (spawned calls with builtin `map<K, V>` or owned sum parameters or results run as tasks, done with TODO-5994, `wait(t).count()` of a stdlib `Vector` result waits twice, is done; TODO-5992, builtin `vector<T>` parameters and results, TODO-5993, the stdlib `Vector` and `Map` structs, TODO-5845, the same for `String`, struct and closure values, and TODO-5895, `copy` and `move` scalars and structs, are done) (TODO-5807, destructured multi-wait, TODO-5790, sendable spawn arguments, and TODO-5791, every `Function` sendable by construction, and TODO-5848, `return(wait(t))` of a `String` task result, are done). TODO-5804 (read-only handlers with `app.view` under `RwLock`, with the compile error for a view that writes its state) is done; TODO-5806 (sessions) is done; TODO-5805 (keep-alive) is done; TODO-5854 (a `Mutex` or `Atomic` handle keeps a copy of its first value; the unstored `ctor_only` field, on the construction-only field rule of TODO-5853) is done. Found with `Mutex` (TODO-5852, `wait(a, b)` of two `Task<void>`, is done) in the closures lane: TODO-5934 (a `Reference`-returning call read as a value yields its referent, found with TODO-5850), TODO-5850 (a `Reference`-returning call as a closure argument) and TODO-5851 (a `[ref]` closure written in a generic call) are done. Found with `Channel` and ready, in the Result and control flow lane: TODO-5855 (a method call on a `pick` payload of struct type), TODO-5856 (`pick` on a call result frees an owning payload), TODO-5857 (a `vector<T>` payload reads its count in a `pick` arm), TODO-5858 (`some<Vector<i32>>` of a fresh vector frees it), TODO-5859 (a `pick` expression yields a vector), TODO-5860 (moving a payload binding does not poison a later binding of the same name), TODO-5866 (a closure captures a `pick` payload binding), TODO-5877 (a field an arm of a `pick` expression yields is copied), TODO-5879 (a `pick` expression's result owns a value of its own), TODO-5880 (a payload moved out of a sum local leaves the local moved-from, and a payload of a borrowed sum cannot be moved or returned), TODO-5873 (a sum temporary passed as an argument is destroyed after the call), TODO-5874 (assigning to a `mut` sum local destroys the payload it held), TODO-5883 (assigning to a `mut` builtin vector local destroys what it held and copies a place), TODO-5876 (`return(pick(...))` of a vector and assignment from a `pick` expression), TODO-5875 (`count()` on a local declared `Vector<T>` lowers), TODO-5878 (a `[move name]` lambda capture compiles), TODO-5884 (assignment to a `mut` vector parameter and to an inferred vector-of-struct local keeps one owner), TODO-5882 (a vector of sums destroys the payloads of its elements), TODO-5885 (a vector temporary that is only read is destroyed), TODO-5889 (`a = move(b)` of a vector local takes the vector over), TODO-5890 (the arms of an assigned `pick` may open on the next line), TODO-5881 (a call takes a call to the same definition as its argument on the VM), TODO-5888 (an element of a vector temporary read as a struct or a `String`) and TODO-5887 (`remove_at` and `remove_swap` compile on a vector of sums) are done, and found with them: TODO-5886 (`push` on a local declared `Vector<T>` resolves) is done, and TODO-5978 (a `Vector<String>` leaks what `pop` and `clear` remove and faults after `remove_at`; its element reads by `at` and `[]`) is done, and found with it: TODO-5991 (a field read of a struct a call returns leaves the temporary's copy undestroyed) is done; TODO-5891 (a returned vector field or vector element of a local is a copy) and TODO-5892 (a block expression whose value is an owning local hands it over once) are done. Found with `serveWorkers` (TODO-5865, a `Function` local given positionally to a brace constructor, TODO-5864, a lambda in a generic definition naming its type parameters, and TODO-5935, a lambda parameter naming a struct of its namespace, are done): TODO-5862 (`serveWorkers` on the VM over a scripted net, done), and ready: TODO-5866 (a closure captures a `pick` payload binding). Found measuring the apps on workers (TODO-5803, done): TODO-5867 (a string heap that alternates between block sizes keeps its chunks) and TODO-5869 (1 worker as fast as `serve`; the 32 KB form reached 2.41x with 4 workers, not 2.5x) are done; TODO-5940 (a load generator that costs less per connection than the servers it measures, done: compiled, 1.4 us of user CPU per request, and the kernel's loopback setup is the ceiling; TODO-5871 found every server held to about 14,600 new connections a second by the generator and the kernel's loopback setup, which caps the form with 4 workers at 2.41x); TODO-5871 (that measurement), TODO-5872 (a byte of another thread's block is checked on a slow path, so the worker parses from a copy) and TODO-5870 (a VM program that uses tasks runs its string code on the fast kernel) are done; and in the Result and control flow lane TODO-5868 (a definition's `on_error` handler flows into nested blocks and a block-level `on_error` overrides it, so `serve(app)?` compiles in an `if` block of `main`) and TODO-5936 (a diagnostic in `main` of a program that imports `/std/http/server` reported a stdlib position, found with it) are done.

VM threads (docs/MultithreadingPrototype.md, VM Threads), after the startup lane: the VM gets a threads mode next to its deterministic scheduler. TODO-5896 (`--vm-threads`, a thread and a heap arena per task) and TODO-5897 (Atomic, Mutex and Channel on real primitives, with the deadlock fault) and TODO-5898 (reentrant and main-thread-only host functions) and TODO-5899 (`RunOptions::threads`, fault and cancel through the embed API) and TODO-5900 (the concurrent corpus repeated under `--vm-threads` and under ThreadSanitizer) and TODO-5901 (`--vm-record-sync` and `--vm-replay-sync`, the synchronization order of a threaded run replayed on the deterministic scheduler) landed; TODO-5904 (threads by default) is closed: the default stays the deterministic scheduler; TODO-6075 (a host call yields on it) is closed: it does not, a poller with workers needs `--vm-threads` with `Reentrant` host functions (docs/spec/vm-design.md, Tasks); TODO-5902 (each task on the fast kernel) landed. TODO-5903 (debug sessions run programs with tasks, the first prerequisite of docs/VmInspectorPlan.md) landed.

Build system (docs/BuildSystemPlan.md), after the startup lane: TODO-5906 (directory listing and file metadata, `/std/dir`) and TODO-5915 (incremental builds) landed. TODO-5907 (glob, `/std/glob`) and TODO-6009 (a changed glob listing re-runs a step) and TODO-5918 (staged builds, `Graph.run` and the `build_run` effect) landed; TODO-5916 (subprojects, `b.subproject`) and TODO-5917 (options, `b.option`) landed; TODO-5920 (PrimeScroll builds with `make.prime`) landed; TODO-5919 (function steps, `b.step`) landed; ready: TODO-6019 (person measures startup); and the modules and libraries lane, which splits static libraries (docs/ModulesAndLibrariesPlan.md): TODO-5922 (`primevm --link` merges two IR modules) landed; TODO-6031 (lowering marks string literal pushes, so a library's strings always relocate) landed; TODO-5923 (`--emit=interface`) landed; TODO-5924 (`--emit=lib`) landed; TODO-5925 (`--library` and the link in the pipeline) landed; TODO-5926 (generics and lifecycle helpers cross the library boundary) landed; TODO-5927 (namespace ownership) landed; TODO-5928 (`--emit-uses`) landed; TODO-5929 (symbol-level rebuilds) landed; TODO-5930 (the graph builds libraries and links them) landed; archived as low-value TODO-5931 (the stdlib as a library: measured slower, see docs/todo_finished.md), TODO-6097 (roots below `/std`, so several stdlib libraries link and an owned module is not spliced from the stdlib source; measured 17.8 percent on three modules, numbers in docs/todo_log.md) landed, TODO-6093 (the compiler build id is the linker UUID, with the full hash as the fallback; 5M instructions of a linked library over an empty `main`, numbers in docs/todo_log.md) landed, TODO-6123 (the build command and the script cache key read the compiler build id instead of hashing `primec`: 145.5M to 60.7M instructions of an up-to-date `primec build`, numbers in docs/todo_log.md) landed (the stdlib as a library was measured again after TODO-6092 and stays archived); deferred TODO-5932 (libraries that carry back-end code), TODO-5933 (the embed API loads a library), TODO-6032 (public functions of any shape in a library).

Code reuse (docs/CodeReusePlan.md, section 17 for how to work it): these leaves are `ready` outside `Ready Now` because they are worked by their own pair of agents under rule 18. Start with TODO-5959 (delete the AST C++ and GLSL emitters) and TODO-5960 (one implementation of the execution and definition intra-body diagnostics), which touch different files. Then, as each lands: TODO-5961 (one type-text parser, after TODO-5959), TODO-5962 (one builtin-name classifier, after TODO-5961), TODO-5964 (semantics key-value predicates, after TODO-5960), TODO-5966 (binding validation as rules, not phases) then TODO-5967 and TODO-5968 (the same for template rewrites and call validation). Independent and ready at any time: TODO-5963 (lowerer collection spellings), TODO-5965 (reflection AST builders), TODO-5969 (table-driven float math lowering), TODO-5970 and TODO-5971 (semantic-product fact plumbing), TODO-5972 (lowerer helpers copied per unit), TODO-5973 (SoA rewrite walker), TODO-5974 (shared string, hash, JSON and C-literal helpers), TODO-5975 (opcode categories in the opcode table). Each block's `notes` names the leaves it must not run alongside. Deferred: TODO-5976 (parsed types in the semantic product) and TODO-5977 (one diagnostics builder).

### Task Blocks

- [~] TODO-7127: Outlines are compared into change classes
  - claimed_by: lang-a (worktree-agent-a2e8d122b10645e49), 2026-12-09
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7126
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 7)
  - parallel_track: dev-ide-7
  - scope: Section 5.5: add to `stdlib/std/outline/` a comparison `changes(base, current)` over two outlines that classifies each definition, loudest to quietest: `contract_changed` (contracts are part of the signature; the class is only produced once TODO-7137 exists, and a fixture says so until then), `effects_changed` (declared or inferred effects), `signature_changed` (`hash.signature`), `body_changed` (`hash.body`), `reinstantiated` (a template instance whose template or argument types changed elsewhere), plus `added`, `removed` and `unchanged`. A respelling is `unchanged` by the hashes of TODO-7120. A namespace takes the loudest class of its children with the child named. Specify the result in docs/spec/stdlib-reference.md. This leaf does not run git and does not touch the editor.
  - acceptance:
    - VM tests over fixture outline pairs: a respelling gives `unchanged`; flipping an inferred type gives the class the hashes say; an effect added to a callee gives `effects_changed` for the callee and nothing louder than `reinstantiated` or `unchanged` for callers that did not change; added and removed definitions are listed
    - a namespace reports its loudest child
    - full release gate green
  - stop_rule: the comparison function and its spec; no base source, no lens.

- [~] TODO-7128: The change lens compares against a base outline
  - claimed_by: lang-a (worktree-agent-a2e8d122b10645e49), 2026-12-09
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7127
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 7)
  - parallel_track: dev-ide-7
  - scope: Add the change lens to `describe` (the lens selector of TODO-7121, one color per change class of TODO-7127, tooltip naming the definition) and make the editor obtain a base outline. The base is the last commit by default (section 5.5): the editor writes the committed tree of the project into the project's own `.ps/` scratch area (never outside the project) with `git` run through the process call of TODO-6382, then runs `primec --emit=outline` on it, or reads an outline cached there by commit hash; all of it through the background process, never at launch. A project that is not a git repository has no base and the lens says so. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - decision_needed: what the base is besides the last commit. Section 1 says "since the last AI turn or commit" but section 5.5 defines only the commit default; a snapshot per AI turn needs the owner to say what marks a turn. This leaf builds the commit base only.
  - acceptance:
    - headless editor tests with scripted process answers: the lens needs one base run per commit; a failing base run shows `no base` and keeps the other lenses; a project outside git shows `no base`
    - display snapshots of the change lens with one respelled and one edited definition
    - the lens on a real git project in a real window is checked by a person
    - full release gate green
  - stop_rule: the change lens against the last commit; no history picker.

- [ ] TODO-7129: `--dump-stage` can be limited to one definition path
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7128
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 8)
  - parallel_track: dev-ide-8
  - scope: Section 7: add `--dump-definition <path>` (check the name against the conventions in `src/pipeline/CliUsage.cpp`) that restricts `--dump-stage ast-semantic` and `ir-lowered` to the definition at that path (for IR, the function it lowers to); other stages refuse the flag with a named diagnostic until they are filtered. For a template, `--dump-instance <n>` selects one of the instances the outline lists (`instances`); without it the first instance is dumped and named. An unknown path is a diagnostic and exit code 2. Document it in docs/spec/integration-and-tooling.md and the usage text. Dump comparisons in tests wrap both sides in `primec::testing::stripDumpTimings`. The leaf uses no code of TODO-7128; it is blocked on it only to keep slice order and may be moved up by the owner.
  - acceptance:
    - tests: a one-definition dump of a three-definition fixture holds that definition and no other; a template instance is selectable; an unknown path is exit code 2 with the path named; other stages refuse the flag
    - help text lists the flag
    - full release gate green
  - stop_rule: the filter for `ast-semantic` and `ir-lowered`; no editor pane.

- [ ] TODO-7130: The editor shows the lowered form of the leaf under the cursor
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7129
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 8)
  - parallel_track: dev-ide-8
  - scope: Zoom on a leaf (section 4) gains the lowered form: a side pane or toggle in the development area shows `primec --dump-stage ir-lowered --dump-definition <path>` of the definition under the cursor or the selected leaf, produced through the process call of TODO-6382 off the event loop, replaced when the cursor moves to another definition and kept when a run fails. For a template a chooser lists the instances (`instances` in the outline). Inline inferred types are not in this leaf: they need per-expression spans (docs/spec/integration-and-tooling.md, source-map phase). UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - headless editor tests with scripted process answers: the pane asks for the definition at the cursor; a move to another definition replaces it; a failing run keeps the last text; a template shows an instance chooser
    - a launch without a project makes no process call
    - the pane in a real window is checked by a person
    - full release gate green
  - stop_rule: the lowered pane; no inferred-types view.

- [ ] TODO-7131: The raise lint reports literal suffixes and canonical operator calls with a safe fix
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7130
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Section 8: a construct is unnecessarily low-level when its surface spelling lowers to the identical canonical form. Add a lint pass (its own `.h/.cpp` unit, one small named rule per construct, run by one short function; see the file-size rule in AGENTS.md) that rewrites each candidate in the AST, canonicalizes both and compares through the hashes of TODO-7120, so every finding has an automatic fix by construction. First rules: `0i32`-style literal suffixes where the plain literal infers the same type, and canonical operator calls (`plus(a, b)` and the rest of the operator table in docs/CodeExamples.md) where the operator form lowers identically. Findings are warnings with a code, position and replacement text, delivered through `--emit-diagnostics`; `--lint=raise` switches them on (never on by default). Exemptions: explicit types on public signatures and fields (section 6.4) and files classed as bridge or substrate code in docs/CodeExamples.md, read from a checked list.
  - acceptance:
    - tests: each rule has a positive finding with the replacement and a negative case where the rewrite would change the lowering (a suffix that picks a different type is not reported); a bridge or substrate file is exempt; findings are sorted and deterministic
    - `--emit-diagnostics` JSON shows the code, position and replacement
    - stdlib and examples are not rewritten by this leaf
    - full release gate green
  - stop_rule: two rules and the delivery; no further rules, no fix-all, no lens.

- [ ] TODO-7132: The raise lint covers indexing, control flow, call spelling, binding types and template arguments
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7131
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Add the remaining rules of section 8 to the pass of TODO-7131, one named rule each: `at(values, i)` for `values[i]`, the canonical `if(...)` call and loop spellings for their sugar, method versus free call, a binding type that inference gives anyway, and template arguments that are inferred anyway. Each rule keeps the lower-both-and-compare guarantee and its negative case. A rule that cannot meet it without per-expression spans is left out and gets its own TODO leaf with a repro.
  - acceptance:
    - a positive and a negative test per rule; the exemptions of TODO-7131 hold
    - every replacement lowers to the canonical form of the original; a run over the `examples/` corpus checks it and records counts in docs/todo_log.md
    - full release gate green
  - stop_rule: the rules; no fix-all and no lens.

- [ ] TODO-7133: The outline counts raisable constructs and the level lens colors boxes by them
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7132
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 9)
  - parallel_track: dev-ide-9
  - scope: Section 5.4: add `raisable` (count of raise-lint findings) and `low_level` (explicit canonical calls, `Pointer`, `unsafe` and hand-written template arguments that the lint does not call raisable but that deserve careful reading) to each outline definition, a namespace summing its children (section 3). The level lens on the selector of TODO-7121 colors by them with a tooltip naming the definition responsible. A `Fix all` action in the header report of an entered box applies the lint's replacements to that box's files through the editor's own edit path (undo works; a file with unsaved edits is refused), then the outline rebuilds. The lint runs only when the lens is chosen or `--lint=raise` is given, so a normal outline costs nothing more. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline and display snapshots with the counts; headless test: Fix all rewrites a fixture file as one undo step, refuses a tab with unsaved edits, and the next outline reports zero
    - the lens and Fix all in a real window are checked by a person
    - full release gate green
  - stop_rule: the counts, the lens and the fix-all action; no formatter.

- [ ] TODO-7134: `[test]` marks a definition as a test and `primec --test` runs the tests on the VM
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7133
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Sections 5.2 and 6.3: a `[test]` transform on a parameterless definition marks it as a test (checked transform, docs/spec/transforms.md; published in the semantic product and as `test: true` in the outline). `primec --test <program.prime>` compiles the program, runs every test of the program's own definitions (not the stdlib's) in sorted path order on the VM's deterministic scheduler, reports `pass` or `fail` with the fault text or the failed `require`, and exits non-zero on a failure. A test lowers to nothing in a normal compile or run. Assertion is the existing `require(...)` and faults; no new assertion library. Register the pass in `semanticValidationPassManifest()` with runner coverage if one is added.
  - acceptance:
    - tests: a passing test, a failing `require`, a fault, a test with parameters is a diagnostic, a program without tests says so and exits 0, tests are absent from a normal compile's IR, the stdlib's own `[test]` definitions are not run
    - output order and text are deterministic
    - full release gate green
  - stop_rule: the transform and `--test`; no coverage, no outline numbers.

- [ ] TODO-7135: A test run counts instruction hits per definition
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7134
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Section 5.2: measure instruction hit counts from the VM's per-instruction debug hooks (`VmDebugSession`) while `primec --test` runs, mapped to definitions through the source map, with no instrumentation pass and no cost for a run that does not ask. `primec --test --emit-coverage <file>` writes one deterministic JSON document with a `coverageVersion`: per definition the instructions reached and total, and the tests that reach it (a list, because a test can execute code without asserting anything about it). Specify it in docs/spec/integration-and-tooling.md. Measure the plain step's cost with the hook uninstalled and record it in docs/todo_log.md (it must not slow down; compare the per-step numbers of TODO-6338).
  - acceptance:
    - tests: a fixture with two tests that reach different definitions lists them; an unreached definition reports 0; the JSON is byte-identical across runs; a run without `--emit-coverage` installs no hook
    - the numbers of the plain step before and after are in docs/todo_log.md
    - full release gate green
  - stop_rule: the coverage document; no outline merge, no lens.

- [ ] TODO-7136: The outline merges coverage and the coverage lens shows the tests that reach a box
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7135
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 10)
  - parallel_track: dev-ide-10
  - scope: Section 3 lists tests that reach a definition and instruction coverage as an optional input: `primec --emit=outline --coverage <file>` adds `coverage` (`{"reached": n, "total": n, "tests": [paths]}`) per definition, a namespace summing (section 3). Add the coverage lens to `describe` on the lens selector of TODO-7121 (color by share reached, tooltip naming the definition and its tests). The editor runs `primec --test --emit-coverage` through the process call of TODO-6382 on a `Run tests` action only, never at launch or on open. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline goldens with and without `--coverage`; display snapshot of the lens; headless editor test with scripted process answers: Run tests starts one run, a failing run keeps the old coverage and shows the failure
    - the lens in a real window is checked by a person
    - full release gate green
  - stop_rule: the coverage merge and the lens; no trust ladder.

- [ ] TODO-7137: `ensure(...)` is the postcondition form next to `require(...)` and is checked at run time
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7134
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Sections 5.3 and 6.3. `require<...>` and `require(...)` are the recorded precondition forms (docs/spec/type-resolution-graph.md); add `ensure(condition)` as a postcondition of the enclosing definition that may name the result (settle the spelling of the result binding against docs/spec/language-core.md and docs/CodeExamples.md before coding, and document it). A failed `ensure` is a runtime fault naming the definition and the condition text, on the VM and the optimized C++ emitters; a backend without support refuses it with a named diagnostic (docs/spec/backend-parity). Contracts are part of a definition's public signature, so they enter the signature hash of TODO-7120 and a contract change is `contract_changed` for TODO-7127. The outline gains `contracts` (`[{"kind": "require"|"ensure", "text": "..."}]`) and the box face shows them.
  - decision_needed: docs/AiWorkflowPlan.md section 10, "Whether a contract change is a breaking change for callers". This leaf puts contracts in the signature hash as the least surprising default; if the owner decides otherwise only the hash input changes.
  - acceptance:
    - parser, semantics and VM tests: a passing `ensure`, a failing one with the fault text, `ensure` naming the result, `ensure` outside a definition is a diagnostic
    - outline golden with `contracts`; a contract change changes `hash.signature`
    - the backend-parity note lists the refusals
    - full release gate green
  - stop_rule: `ensure`, the fault and the outline key; no trust lens, no static proof.

- [ ] TODO-7138: The trust lens colors boxes up to Contracted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7137
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Section 5.3: the outline gains `trust` per definition, the machine level: `none` (it compiles), `tested` (the coverage of TODO-7136 lists at least one test) or `contracted` (has `require` or `ensure`, checked at run time), with `reviewed` as a separate flag (the stored mark of TODO-7122 matches the current hash), because Reviewed is tracked next to the machine evidence, not instead of it: a box can be both tested and unreviewed. A namespace takes the lowest level (section 3). The trust lens on the selector of TODO-7121 colors by the machine level with a Reviewed mark and a tooltip naming the definition that lowers the namespace. `property_tested` and `proved` are not produced here. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - outline goldens for each level and for tested-but-unreviewed; display snapshots; headless editor test
    - the lens in a real window is checked by a person
    - full release gate green
  - stop_rule: the ladder up to Contracted and its lens; no property testing, no proof.

- [ ] TODO-7139: The review queue lists impure, unreviewed boxes with trust None or Tested
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7138
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 11)
  - parallel_track: dev-ide-11
  - scope: Section 5.6: a combined filter, not a color: boxes that are not `pure` (TODO-7124), not reviewed (TODO-7122) and have machine trust `none` or `tested` (TODO-7138). `/std/outline` computes the list from the outline (sorted by path, each entry with the reasons it is listed) and the editor shows it as a list in the development area whose click enters the box. Marking a definition reviewed (TODO-7123) removes it on the next outline. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - VM test over fixture outlines for the filter; headless editor test: the list shows the entries, a click enters the box, Mark reviewed removes the entry
    - the list in a real window is checked by a person
    - full release gate green
  - stop_rule: the queue; no instructing the AI from a box (slice 13).

- [ ] TODO-7140: A formatter writes one canonical surface spelling
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7139
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 12)
  - parallel_track: dev-ide-12
  - scope: Section 8: one canonical surface spelling (transform placement, method or free call, spacing, the readable surface form of docs/CodeExamples.md) so diffs and reading are uniform whoever wrote the code. Settle the rules in docs/CodeExamples.md first (the style authority), then add `primec --format <file>` (prints) and `--format --write`, built on the parser and a source printer. The lexer drops comments today (section 2): see decision_needed. Formatting is idempotent and preserves the canonical hash of TODO-7120 (a test asserts both). Files classed as bridge or substrate code are formatted only when named. It reuses the rules of the raise lint (TODO-7131, TODO-7132) where the spellings overlap.
  - decision_needed: comments. The lexer drops them and section 6.2 chose `[summary]` over comments, so the owner decides whether the formatter refuses a file that has comments or the lexer retains them for the formatter. Until then the first version refuses such files with a named diagnostic.
  - acceptance:
    - tests: idempotence over the surface-code files of examples/ that docs/CodeExamples.md names, hash preservation, `--format` of invalid source is a diagnostic, a file with comments is handled as the decision below says
    - docs/CodeExamples.md lists the spelling rules
    - full release gate green
  - stop_rule: the printer, the flags and the rules; no editor integration, no format on save.

- [ ] TODO-7141: The formatter reports through diagnostics and the editor can format a document
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7140
  - created_at: 2026-12-09
  - phase: Development mode (docs/AiWorkflowPlan.md section 9, slice 12)
  - parallel_track: dev-ide-12
  - scope: Make unformatted code a finding: `--lint=format` reports a file that differs from its formatted form through `--emit-diagnostics` (one diagnostic with the replacement text, off by default) so an AI fixes it before a person reviews. In the editor add a `Format document` action in development mode that runs `primec --format` through the process call of TODO-6382 and replaces the text as one undo step; a failing format keeps the text and shows the diagnostic. UI note: agents may not open windows; every test goes through the headless or snapshot paths, and anything that can only be checked in a visible window is listed in the acceptance as "checked by a person".
  - acceptance:
    - tests: the lint reports a deliberately misformatted fixture once with the replacement; headless editor test: Format document is one undo step, a failed run changes nothing
    - the action in a real window is checked by a person
    - full release gate green
  - stop_rule: diagnostic delivery and one editor action; no format on save.

- [ ] TODO-6359: The HTTPS benchmark numbers are repeated on an idle machine
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/WebAppsPlan.md, HTTPS)
  - parallel_track: https-bench
  - scope: The HTTPS scenario of benchmarks/http (list page over TLS against plain HTTP) was measured on 2026-12-02 with a load average of 30 to 65 from other agents' builds, so the plain `serve` row (114 requests/s against 189 for one worker) is not trustworthy. Repeat `python3 benchmarks/http/run_http_benchmarks.py --build-dir build-release` alone on an idle machine (load average under 1 before each scenario) and replace the table in docs/WebAppsPlan.md (HTTPS); if the handshake dominates, say what share of a request it is.
  - acceptance:
    - the table in docs/WebAppsPlan.md has load averages under 1 and no plain-HTTP row that is slower than the same server with more work
  - repro: run the benchmark script on a busy machine; the plain `serve` list page row comes out slower than `1 worker`.
  - stop_rule: re-measure and record; no server changes.

- [ ] TODO-6367: One real Let's Encrypt staging certificate is obtained and renewed on a public machine
  - owner: person
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/WebAppsPlan.md, HTTPS)
  - parallel_track: https-acme
  - depends_on: TODO-6347 (landed)
  - scope: The ACME manager of TODO-6347 is tested against Pebble only. On a machine with a public DNS name and ports 80 and 443 reachable, run the ACME example of docs/spec/stdlib-reference.md (ACME) against the staging directory (the default), check that a certificate is issued and served (`openssl s_client -connect name:443 -servername name`), that a restart reuses the stored certificate, and that a renewal swaps it in (shorten the wait by moving the clock of `acme_renew_if_due` in a scratch program, or wait). Record the date, the directory, what was seen and any difference from Pebble in docs/todo_log.md.
  - acceptance:
    - a note in docs/todo_log.md under TODO-6347 with the result
  - stop_rule: one staging certificate; no production certificate, no load test.

- [ ] TODO-6365: `ps_ui_open_panel` shows a real panel in a snapshot run that gives no answer
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Native UI test hygiene (docs/NativeUiPlan.md section 9)
  - parallel_track: ui-panel-snapshot
  - scope: `ps_ui_save_panel` and `ps_ui_open_folder_panel` cancel at once in a snapshot run (`PRIMESTRUCT_UI_SNAPSHOT`) unless an environment variable answers them, but `ps_ui_open_panel` in `src/ui/appkit/NativeUiAppKit.mm` runs a real `NSOpenPanel` when `PRIMESTRUCT_UI_OPEN_PANEL` is unset, so a driver whose program reaches File > Open without the variable opens a modal panel and waits for a person. Make it cancel in a snapshot run, as the other two do.
  - repro: run an editor bundle with `PRIMESTRUCT_UI_SNAPSHOT=x.png` and `PRIMESTRUCT_UI_COMMANDS=<File > Open command>` and no `PRIMESTRUCT_UI_OPEN_PANEL`: a panel appears.
  - acceptance:
    - the open panel returns "" (cancelled) in a snapshot run without an answer, with a driver step that checks it without a window
    - full release gate green
  - stop_rule: the one guard and its test.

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

- [ ] TODO-6390: A snapshot run's picture costs 23 to 35 MB of the process's peak footprint
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Editor memory (markdown preview)
  - parallel_track: editor-memory
  - depends_on: none (TODO-6385 landed)
  - scope: Measured by TODO-6385 (native editor, `sample.loaded.app` against `sample.after_picture.app`): the picture adds 23 MB for the empty editor and 31 to 35 MB with a preview, so every `/usr/bin/time -l` peak of a snapshot run (and every number earlier in this lane, 44 MB for the empty editor against 22.6 MB in use) is mostly the picture: the 1760 by 1024 bitmap (6.9 MB CGIMAGE), a second 6.9 MB buffer for the PNG encoding and untagged encoder memory. `captureSnapshot` (src/ui/appkit/NativeUiAppKit.mm) could render into a smaller transient (a tile at a time into the PNG destination, or one bitmap handed to the encoder without a copy) so the peak of a snapshot run is close to the app's real footprint. Test-only memory, no effect on a person's editor; it makes the peak numbers of the lane, and of every AppKit test run, honest.
  - repro: `PRIMESTRUCT_UI_SNAPSHOT=<png> PRIMESTRUCT_UI_MEMORY_REPORT=<txt>` on a natively bundled editor: `sample.after_picture.app` minus `sample.loaded.app`.
  - acceptance:
    - the difference between those two samples is under 10 MB for the empty editor, recorded in docs/todo_log.md with the before numbers
    - the snapshot picture is byte-identical to before for the existing screenshot tests
    - full release gate green
  - stop_rule: the memory the picture's capture and encoding use; no change to what is drawn.
- [ ] TODO-6389: Each document window draws its own copy of the box view
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Development mode (docs/AiWorkflowPlan.md section 4)
  - parallel_track: dev-box-view
  - scope: Found with TODO-6337: `syncBoxView` draws the description in the development area of every document window, so n windows build n identical node trees and each redraw repeats it n times. Draw once per outline version and let a window that opens later reuse the picture (or share one display between windows).
  - acceptance:
    - headless test: with two windows one new outline makes one description and one set of node calls per window at most, and a window opened later shows the current picture
    - full release gate green
  - stop_rule: the repeated drawing; no change to the picture.
  - repro: open a project, open a second window (File > New Window); each new outline draws twice in the call log.

- [ ] TODO-6396: A display click or resize on the AppKit backend names the window of the last display made
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Development mode (docs/AiWorkflowPlan.md section 4)
  - parallel_track: dev-box-view
  - scope: Found with TODO-6388: `ps_ui_display_create` in `NativeUiAppKit.mm` sets the one global click sink with a lambda that captures the window of that call, so with two windows that have a display every `display_click` carries the window of the display made last (`ps_ui_event_window()`); the headless backend reports the display's own window. Give the sink the display's window (the resize sink already does) instead of a captured one.
  - acceptance:
    - `tree_probe` fixture: with two windows that each have a display, a click on a box of the first reports the first window in `ps_ui_event_window()`
    - full release gate green
  - stop_rule: the window of the click event; no new ABI call.
  - repro: open two document windows of a project in the editor (or the probe with two windows), click a box in the first window's box view; the event's window is the second window.

- [ ] TODO-6340: The VM inspector v1 is part of development mode
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Development mode, VM inspector (docs/VmInspectorPlan.md section 12, slice 3)
  - parallel_track: dev-vm-inspector
  - depends_on: TODO-6338, TODO-6339
  - scope: Decided 2026-12-01: the inspector is part of the editor's development mode, shown only for an open PrimeStruct project, drawn with native UI components. Run the project's program under `primevm --debug-dap` in its own process; show the tree in "State" (namespace > struct > object, values first, struct tables, "No owner"), the selected item on the right, run controls with the reason for the stop, line breakpoints from the editor gutter and single steps. Read-only. Functions in the tree, memory mode, watches and the timeline are later slices of the plan.
  - acceptance:
    - headless tests against a scripted debug session: the tree of a stopped program shows its objects with field values, a breakpoint set in the gutter stops the program there, a step updates the values
    - a crash of the inspected program does not stop the editor
    - a person checks it on a real project; no test opens a window
    - full release gate green
  - stop_rule: inspector v1 as listed; no editing of state.

- [ ] TODO-6019: PrimeScroll built by `make.prime` starts as fast as the script's, measured by a person
  - owner: ai
  - status: ready
  - created_at: 2026-11-17
  - phase: Build system (acceptance of TODO-5920 that needs a window; see docs/todo_log.md)
  - parallel_track: build-dogfood
  - scope: A person builds both executables (`./scripts/build_native_app.sh examples/apps/text_editor/main.prime /path/script_primescroll` and `primec build examples/apps/text_editor`, which writes `examples/apps/text_editor/out/primescroll`) from one commit and runs `scripts/measure_startup.sh` on each, which shows a window; the agent that wrote make.prime may not open windows. The generated C++ of the two is byte-identical and the dynamic library lists equal (docs/todo_log.md), so the expected result is "within noise".
  - acceptance:
    - the medians of both executables are recorded in docs/todo_log.md and are within noise
    - the executable from `primec build` launches and opens a document
  - stop_rule: measuring and recording; no code change unless the medians differ, then file the cause.

- [ ] TODO-5752: x86_64 native and the Linux JIT take the address ABI of real calls
  - owner: ai
  - status: deferred
  - created_at: 2026-11-09
  - phase: Optimizing backends (split from TODO-5740)
  - parallel_track: native-real-calls
  - scope: Since TODO-5740 the arm64 native backend takes the address ABI of real calls (docs/spec/vm-design.md, Real calls): its locals live at machine addresses in frames that stay in place while callees run, so the lowering sets `realCallAllowStructs` for `IrValidationTarget::Native` on an arm64 macOS host only (src/ir_lowerer/IrLowererLowerSetupStage.cpp). The x86_64 native backend also addresses locals by machine address (rbp-relative), but its register allocator and local promotion were never run with cross-frame addresses, and the Linux JIT translates VM-numbered addresses against the current frame and refuses a function that takes a local address and calls. Enable the address ABI for x86_64 native (checking that address-taken locals stay in memory across calls) and number the JIT's local addresses across frames as the VM does. Deferred: needs a Linux x86_64 machine to run.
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

- [ ] TODO-7018: The StepByStep build and route CTest entries add about 700 s to a loaded gate
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7097
  - created_at: 2026-12-08
  - phase: HSK 1 tutor reliability (follow-up of TODO-6995, TODO-6998 and TODO-6999)
  - parallel_track: hsk1-tutor
  - scope: in the release gate that landed them, `PrimeStruct_hsk1_native_build` took 442 s (about 78 s alone) and `PrimeStruct_hsk1_routes` 253 s; the other two entries took 31 s and 12 s. Both slow entries emit optcpp and run `clang++ -O0` on a large generated file, and the route entry builds the whole app a second time. Make them cheaper rather than raising a timeout: share one stamped build between the entries where the programs allow it, build only what each check needs, and measure again in a full gate.
  - acceptance:
    - a full `./scripts/compile.sh --release` reports the wall time of the four `PrimeStruct_hsk1_*` entries, and the two slow ones together take under 200 s in that loaded gate
    - the entries still fail on a broken course copy and on a route that returns the wrong status
  - stop_rule: the cost of these CTest entries only; no new checks.
  - repro: run `./scripts/compile.sh --release` and read the times of `PrimeStruct_hsk1_native_build` and `PrimeStruct_hsk1_routes` in `build-release/Testing/Temporary/LastTest.log`.
  - notes: 2026-12-08 (sbs-c, 9118f6921 and 15a121fb9): the cost is the compiler, not the test layout. Measured alone: `primec --emit=optcpp` of main.prime 104 s (semantic validation about 74 s, IR passes about 1 s, `-O0`/`-O1`/`-O2` the same) and `clang++ -O0` of its 120 MB of C++ 76 s; engine_check_native 48 s plus 12 s; course_check_native 11 s plus 7 s. Nothing was built twice. Landed: course_check_native.prime is gone (engine_check_native runs the same `load_valid_course` and exits 101 with every problem, so the course entry runs it on the broken copies); `hsk1_watched.build_program` stamps primec by content and skips clang++ while the emitted C++ and shims are unchanged (alone, warm: build 62 s instead of 87 s, routes 127 s instead of 203 s); the beat counts the CPU time of clang's `-cc1` child (TODO-7026). clang++ flags gave nothing (front end about half; no unwind tables slower). Full gates with cold builds at load 40 to 120: native_build 252 s and 386 s, routes 590 s (killed, TODO-7026) and 975 s. The 200 s target needs TODO-7025 (semantic validation time) and TODO-6427 (C++ size); left open for them. 2026-12-09 (lang-b): measured again after semantic validation got faster and TODO-7095 shrank the C++. Alone, cold, on this machine: main.prime `--emit=optcpp` 67 s (user 56 s, 70.7 MB of C++; `--emit=vm --dump-stage ir_lowered` of the same program takes 28 s, so about 40 s is the optcpp emitter) and `clang++ -O0` 25 s; engine_check_native 19 s plus 8 s. A full `./scripts/compile.sh --release` with both stamps removed (cold, as after any primec change; 3549 of 3549 passed in 999 s, load 18 at the start and up to 129): `PrimeStruct_hsk1_native_build` 144 s (it starts early, under the heaviest load), `PrimeStruct_hsk1_routes` 93 s, `PrimeStruct_hsk1_native_course` 27 s, `PrimeStruct_hsk1_native_engine` 12 s. The two slow entries took 237 s together, down from about 700 s but still over 200 s, and the rest is the optcpp emitter and clang's work on its output, so the leaf waits for TODO-7097 (one C++ statement per stack operation; lang-a). The test layout has nothing left to share: the two entries build different programs, each once, and a warm stamp already skips both.

- [ ] TODO-5821: The first toolbar of a launch does not hold up the first frame
  - owner: human
  - status: deferred
  - created_at: 2026-11-09
  - phase: Native PrimeScroll startup (docs/NativeUiPlan.md section 1)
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
  - phase: Native PrimeScroll startup (docs/NativeUiPlan.md section 1)
  - parallel_track: startup
  - scope: The audit, the guard (CTest `PrimeStruct_native_ui_startup_guard`: images beyond a plain AppKit program) and `scripts/measure_startup.sh` are done (docs/todo_log.md under TODO-5603); `scripts/measure_app_startup.sh` is gone. Steps (1) and (2) were measured on 2026-11-19 by an agent the user allowed to show windows, on fresh `ditto` copies of the master bundle (signed and warmed as the install recipe does; the installed app was not touched) and are in docs/NativeUiPlan.md section 1 ("The real-launch baseline of TODO-5603"): (1) `--open --runs 10` first text 305 ms without a file and 330 ms with a small `.txt`; (2) the first launch after an install and warm-up started `main` 4 to 23 ms later than the second, inside the expected 50 ms. Left, for a person at the Mac with a quiet machine (the load stayed at 6 to 20 from other jobs for four hours, so the agent could not get under 4): (3) a sampled real launch for TODO-5756, `scripts/measure_startup.sh --open --sample --runs 3 ~/Applications/PrimeScroll.app` with load under 4 (expected `app_init` at most 150 ms; at load 9.4 on a copy it was 164 ms with `ps_ui_init` at 101 ms, so no verdict), and in the unified log (`log show --last 2m --predicate 'process == "PrimeScroll" OR process == "SafariPlatformSupport.Helper"'`) no AutoFill helper, Writing Tools or window restoration before the first drawn text (the agent's `log show --last 20m` for those processes printed no entries at all, so it checked nothing). Steps (1) and (2) on the installed copy after a reinstall, if the person wants the installed bundle itself measured.
  - acceptance:
    - the numbers of (1) to (3), with the load average, are in docs/NativeUiPlan.md section 1 and docs/todo_log.md; anything over its expectation gets a TODO
  - stop_rule: measurement only.
  - notes: step (3) needs a quiet machine and a person (or an agent allowed to show windows) at the Mac; the guard counts images, not milliseconds.

- [ ] TODO-6256: A named key of a menu shortcut reaches AppKit as its name, not as a key
  - owner: ai
  - status: deferred
  - created_at: 2026-11-24
  - phase: Native UI and host calls (found while landing TODO-6239 and TODO-6237)
  - parallel_track: native-ui-shortcuts
  - scope: An item added with `"cmd+return"`, `"cmd+left"` or `"f5"` is valid for `primec::ui::parseShortcut`, but `parseShortcut` in `src/ui/appkit/NativeUiAppKit.mm` gives `NSMenuItem` the key `"return"` / `"left"` / `"f5"` as its `keyEquivalent`, a string of several characters, where AppKit takes one character (`"\r"`, `NSLeftArrowFunctionKey`, `NSF5FunctionKey`). The behavior is unchanged from before the parser was shared, and it was found by reading the code: it is not verified on a Mac, because no window may be opened here. Map each named key of NativeUiShortcut.h to its character in the AppKit backend.
  - acceptance:
    - (the table landed 2026-11-25: `namedKeyEquivalent` in src/ui/appkit/NativeUiAppKit.mm maps each named key to its AppKit character, and the AppKit backend compiles; what is left is the hand check) a hand check on a Mac (a person) that a menu item with `"cmd+left"` and one with `"f5"` fires its command from the keys; the mapping is a table in the AppKit file with a comment naming each AppKit constant
    - the AppKit backend compiles and the headless contract and shortcut suites pass
  - stop_rule: the key equivalent of named keys in the AppKit backend; no change to the parser or to the headless backend.
  - repro: `primec/ui/NativeUiShortcut.h` accepts the key; read `parseShortcut` in `src/ui/appkit/NativeUiAppKit.mm` (a hand check on a Mac, not run here).
  - notes: deferred: small, not on the critical path of an open goal.

- [ ] TODO-5533: Windows and Linux native UI backends
  - owner: ai
  - status: deferred
  - created_at: 2026-10-08
  - phase: Native UI (docs/NativeUiPlan.md)
  - parallel_track: native-ui-platforms
  - decision (owner, 2026-12-01): Linux uses GTK 4; Windows uses whatever is the best native toolkit there (Win32 common controls unless something better shows up). Paused until development moves to a Linux machine; nothing here can build or run either backend.
  - depends_on: TODO-6238, TODO-6239
  - scope: Implement the version-0 ABI (130 functions, `include/primec/ui/NativeUi.h`) with Win32 common controls and with GTK 4, following the coverage matrix in docs/NativeUiPlan.md section 9. What is known on 2026-11-24: the AppKit backend is 5,369 lines (`src/ui/appkit/NativeUiAppKit.mm`) and the headless one 3,100 (`src/ui/headless/`); a native program reaches a backend by name (the direct native build on macOS loads `libps_ui_appkit.dylib` through `LC_LOAD_DYLIB`, `scripts/build_native_app.sh`); `optexe` programs reach shims by `--link-arg` (the `/std/os` precedent: `os_posix.cpp`); primec has almost no Windows host support (`_WIN32` appears in four files, none in the build of the compiler's backends); nothing on this Mac can compile or run GTK or Win32 code (no GTK headers, no windows may open), so a backend cannot be verified here. The two slices that can be prepared and verified on macOS are TODO-6238 (a backend-neutral contract test) and TODO-6239 (portable shortcut parsing). The rest is platform scope, and it is the owner's.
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
  - done: `scripts/test_watchdog.py` now prints, with every kill, the last eight beats with times, the beat count, the load average, swap use, the free-memory level and every process of the killed group (state, elapsed, CPU time); tests/scripts/test_test_watchdog.py covers it and docs/TestWatchdog.md describes it. A recurrence names the cause in its own log (swap near full and processes in `U`: memory pressure; `S` with no CPU: a stalled child; `R` with CPU near elapsed: a runaway).
  - cause found (2026-11-30, worker-flaky-watchdog): machine sleep, not load and not the tests. (1) `pmset -g log` shows the laptop going to sleep with `Clamshell Sleep` (lid closed, `Using Batt`) every morning and evening, for example 2026-11-26 08:31, 2026-11-26 17:10, 2026-11-27 08:30 to 09:00 and 2026-11-27 16:16 to 17:47, with `Maintenance Sleep` and `DarkWake` cycles in between. `caffeinate -i` (PreventUserIdleSystemSleep) does not stop a clamshell sleep on battery; even on AC only `-s` would. (2) CTest's `TIMEOUT` counts that time: `PrimeStruct_test_inventory` has `TIMEOUT 60` and "ran" 337 s next to `PrimeStruct_test_registration` (`TIMEOUT 300`, 337 s), and 22 entries with `TIMEOUT 300` all ended together at about 1020 s, as a timer that fires for every running entry at wake would. (3) The watchdog's clock is Python's `time.monotonic`, which on macOS is `mach_absolute_time` and does not advance while the machine sleeps (`time.get_clock_info`), so the watchdog never reaches its cap across a sleep, CTest ends the entry first and there is no `test_watchdog` kill line, exactly as in the 2026-11-27 recurrence. (4) The 2026-11-21 recurrence is the other kind: `test_watchdog` itself killed at 295 s at load 99 to 111 with swap use near full. A CPU-bound process at load 33 on 11 cores measures 23 percent of a core, `nice -n 10` and `nice 0` alike (macOS gives `nice` no visible share here), so load 130 to 176 gives about 6 percent: a test that takes 8 s alone takes 130 s or more, and swap makes it worse. (5) TODO-6326 added 212 slow matrix entries on 2026-11-28, after every recurrence above; they spawn the host C++ compiler and add load and process churn, so they raise the starvation risk but explain none of the recorded events.
  - done (watchdog, 2026-11-30): `scripts/test_watchdog.py` compares the wall clock with its monotonic clock at every poll. It writes `the machine slept for about N s` at once, ends every kill message with `clocks since start` (wall, awake, asleep, longest stretch the watchdog was not scheduled), writes the same clocks when CTest ends it with SIGTERM, and the snapshot gains the group's CPU share of one core. `tests/scripts/test_test_watchdog.py` covers each; docs/TestWatchdog.md, "Machine sleep and stalls", describes how to check a `Timeout` against `pmset -g log`.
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

- [ ] TODO-6082: `borrowed binding: v (root: v, sink: v)` names the sink
  - owner: ai
  - status: deferred
  - depends_on: TODO-5977
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10 (split from TODO-5520)
  - parallel_track: diagnostics-borrow-sink
  - scope: The message names the root of the borrow as the sink. The semantic validator code that builds it belongs to TODO-5977 (one diagnostics builder): do it after that leaf or inside it.
  - acceptance:
    - a diagnostics test where the root and the sink differ names each correctly
  - stop_rule: message of that diagnostic only.

- [ ] TODO-6085: The semantics validator uses the shared demangle helper
  - owner: ai
  - status: blocked
  - blocked_on: TODO-5977
  - created_at: 2026-11-19
  - phase: Correctness audit 2026-10 (split from TODO-5520)
  - parallel_track: diagnostics-demangle-semantics
  - scope: `SemanticsValidator::diagnosticTypeText` and `diagnosticDefinitionText` rebuild the template spelling on their own; make them call the helper of TODO-6079.
  - acceptance:
    - both members delegate to `primec/support/DiagnosticNames.h`; semantics diagnostics tests unchanged
    - full release gate green
  - stop_rule: semantics diagnostics builder only.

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
  - phase: Native UI (docs/NativeUiPlan.md)
  - parallel_track: native-ui-macos-manual
  - scope: Run `scripts/bundle_macos_app.sh examples/native_ui/hello_window.prime Hello`, open `build-release/apps/Hello.app` and check by hand: typing marks the window edited, Cmd+S and the Edit menu items work (undo, copy, paste, select all, find), the open and save panels and the alert answer correctly, Cmd+Q and the close button reach the program as events. Record the result in docs/NativeUiPlan.md section 12.
  - acceptance:
    - each item is recorded as passed or filed as a follow-up TODO
  - stop_rule: recording the manual run only.

- [ ] TODO-5932: Libraries carry back-end code
  - owner: ai
  - status: deferred
  - created_at: 2026-11-11
  - phase: Modules and libraries (docs/ModulesAndLibrariesPlan.md, section 13)
  - parallel_track: lib-backend
  - depends_on: TODO-5925
  - scope: IR-level libraries save the front end only; `--emit=optexe` and `--emit=native` still generate code for the whole merged module at every link. Separate back-end compilation needs libraries that carry per-library C++ translation units or machine code that a linker joins, which would also give C callers an `.a` file. The native backend writes executables directly and has no object writer. Needs scoping against both back ends before it starts; split it then.
  - acceptance:
    - TODO-6275 is done (2026-11-26) and its decision says B does not pay yet; so TODO-6276 (`optexe`) and TODO-6277 (native) stay deferred until a library larger than `/std/http` exists, then TODO-6276 is done, and TODO-6277 after it
    - a library built once is not regenerated when only its consumer changes, and the link of the final executable is a real link
  - stop_rule: tracker; the work is in TODO-6275, TODO-6276 and TODO-6277.
  - notes: split 2026-11-26 into a measurement, an `optexe` leaf and a native leaf, as the owner's 2026-11-22 decision orders (A done as TODO-6174; B only if a real library measures more than 1 s of back-end compile; C not before B).
  - measured: 2026-11-21 (release build, macOS arm64; numbers in docs/todo_log.md under TODO-5932). `--emit=optexe` of an empty `main` takes 0.91 s, of which the front end is 0.02 s (69M instructions) and `clang++` parsing the runtime preamble's standard headers alone is 0.64 s (`-fsyntax-only`); a program of 24k generated lines (examples/apps/http_hello) takes 4.18 s, 1.29 s of it the front end (14.6G instructions) and about 2.9 s the C++ compile and link. So the back end is 98 percent of a small program (a fixed cost every translation unit pays) and about 70 percent of an http-sized one. The emitter writes one translation unit with the runtime in an unnamed namespace, passing the runtime as `Rt &rt` (src/backend/IrToOptCppRuntime.h), so a library unit could share it; a string table, host import declarations and struct layouts are per unit, and the optimizer's inlining across the library boundary is lost. The native back end writes executables directly (src/native_emitter/NativeEmitterMachO.cpp, NativeEmitterElf.cpp) and has no object writer.
  - options_to_decide: (A) cut the fixed cost first, without libraries: a precompiled header of the runtime preamble (measured: an empty `main` 0.70 s to 0.39 s), which every optexe and `exe` compile gains and which needs no library ABI. (B) optexe only: a library carries a C++ unit emitted from its own IR (roots with external linkage, names from their paths), the consumer unit declares them, a cache of the object files keyed by archive hash, compiler build id and flags; costs at least one translation unit of compile per library (0.4 s with the header above) and the loss of cross-library inlining, so it pays only for a library whose body is large. (C) native: an object writer for Mach-O and ELF plus a system linker step, also giving C callers an `.a`; large, and only after B proves out.
  - decision: 2026-11-22 (owner): option A first: TODO-6174 (precompiled header or trimmed includes), which every optexe and `exe` compile gains. B (a C++ unit per library) only if a real library measures more than 1 s of back-end compile of a typical program; C not before B. This block stays deferred until that measurement exists.
  - decision: 2026-11-26 (TODO-6275, numbers in docs/todo_log.md under TODO-5932): B does not pay yet. Of the 1.63 s CPU C++ compile of examples/apps/http_hello (27k generated lines, with the precompiled header) the 41 `/std/http*` functions are 0.55 to 0.6 s (35 percent; their own unit with a copy of the runtime is 1.0 to 1.08 s, and the two units together 2.3 to 2.8 s against 1.63 s as one), under the owner's 1 s trigger. Deferred, not dropped: it is reopened when a library measures above 1 s of its own functions.

- [ ] TODO-6276: `optexe` libraries carry a C++ unit
  - owner: ai
  - status: deferred
  - created_at: 2026-11-26
  - phase: Modules and libraries (split from TODO-5932)
  - parallel_track: lib-backend
  - depends_on: TODO-5925
  - scope: Option B of TODO-5932, for `--emit=optexe` only: a library archive also carries a C++ translation unit emitted from its own IR (its roots with external linkage, names derived from their paths; the runtime shared through the precompiled header and `Rt &rt`, src/backend/IrToOptCppRuntime.h), and the consumer's unit declares them. The object files of libraries are cached by archive hash, compiler build id and flags, so a library built once is not recompiled when only its consumer changes. A string table, host import declarations and struct layouts are per unit (the 2026-11-21 measurement in TODO-5932); cross-library inlining is lost, which is why it pays only for a large library.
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
  - scope: Option C of TODO-5932: the native back end writes executables directly (src/native_emitter/NativeEmitterMachO.cpp, NativeEmitterElf.cpp) and has no object writer. A library would carry machine code in an object file (Mach-O and ELF writers, relocations, symbols) and the executable come from a system linker step; this also gives C callers an `.a` file. Large, and only after TODO-6276 has proved the cache and the link step on `optexe`. Needs its own scoping (object writer first, then the linker step) before code.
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
  - scope: a typed operator program is imported, text-filtered and parsed twice: the restart of `runCompilePipelineRound` takes the helpers the scan named and redoes the whole round. Measured (docs/todo_log.md, TODO-6305): one round is about 8 ms of CPU for a Vec2 program of 8 lines (import 7 of it, mostly reading the manifests and checking the extracted symbols) and about 15 ms for 40 operator-heavy functions (import 8, text filter 4.5, parse 2), that is 15 percent and 11 percent of the compile in instructions retired. Reading the manifests and verifying the symbols a second time costs only 2 percent of the instructions (a cache of both was tried and dropped), so the cost is the whole round, not one file. Option A: keep the first round's parse, run the closure scan again with `previouslyExtracted` (already supported) for the missing helpers, text-filter and parse only those segments, and append their definitions and source units; this needs the parser to take a line offset (or the segments to join the filtered text at the end) so diagnostics in a helper still map, and a test that the filters are segment-local (the lazy and whole-file runs must agree). Option B is TODO-6305.
  - acceptance:
    - a typed operator program has `pipelineRestarts` 0 and `pipelineRounds` 1 in the lazy-import tests, the lazy and whole-file VM runs agree, and the instructions retired of the operator-heavy program of docs/todo_log.md fall by the measured round cost
    - a diagnostic inside a helper still names its stdlib unit and line
    - full release gate green
  - stop_rule: how a restart takes the helpers; no change to the operators.
  - repro: `/usr/bin/time -l primec --dump-stage=ast-semantic --entry /main` of the 40-function program described in docs/todo_log.md (TODO-6305), instructions retired.

- [ ] TODO-6305: An operator program imports and parses twice, and a site the prediction cannot type validates twice
  - owner: ai
  - status: deferred
  - deferred_reason: the full fix (the validator takes a helper midway) is not sound as one step, see implementation_notes; the part that paid (TODO-6355) landed and the restart has its own leaf (TODO-6356).
  - created_at: 2026-11-26
  - phase: Compiler performance (left open by the one-validation fix for operator programs)
  - parallel_track: semantic-memory
  - scope: under lazy import, src/pipeline/OperatorHelperPrediction.cpp predicts the `Vec`/`Mat`/`Quat` operator helpers from parameters, typed bindings, brace constructors, nested operators, the `return<T>` of the program's definitions, methods of math types and the math fields of its structs (TODO-6355), and `runCompilePipelineRound` restarts import and parse (not validation) to take them. A site it still cannot type (the result of a generic call, of a lambda or of a `pick`) falls back to the validator's `Program::operatorRewriteDemand` and a second validated round, and a typed operator program still imports and parses twice (TODO-6356). Two mechanisms name the same helpers. The full fix lets validation splice a demanded helper mid-run (after template monomorphization has run over the existing definitions), so one pass covers every site and the prediction can go.
  - implementation_notes: why the full fix is more than one commit and not sound as a splice. The site is validated without its helper (`recordOperatorSite` in src/semantics/SemanticsValidatorExprNumeric.cpp only records the path); the helper is needed by the lowerer. A helper spliced after the passes of `semanticValidationPassManifest()` that run before `ValidatorPasses` (type aliases, lambda closures, the soa rewrites, template monomorphization, function values, convert constructors) would skip them, and each of those passes takes the whole program, so none can run on the new definitions alone; the validator builds its definition tables before it validates, and the semantic product (node ids, indexes, facts) is built from the whole program after it. The stdlib text comes from the pipeline (import, manifests, text filters), which the semantics library does not link. The safe shapes are a provider callback that returns parsed definitions before the passes run (which is a restart again, only cheaper) or the append of TODO-6356.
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
  - scope: the native arena protects the regions of an ended arena (`mprotect` no access) and gives them their access back when the next arena takes one, so each arena that reuses a region makes two system calls: 3,000,000 arenas of one small text took 0.19 to 0.25 s before (about 0.07 microseconds each) and 5.9 to 6.1 s after (about 2.0), measured in a quiet moment on macOS arm64 (docs/todo_log.md). A protect of one page costs the same as one of the whole 256 KiB region, so the cost is the call, not the pages.
  - implementation_notes: options for the owner: (a) accept it (an arena per frame costs microseconds); (b) keep the most recently ended region unprotected until the next arena end, which spends no call on a loop of one arena at a time and leaves the last stale text readable; (c) protect lazily, when more than N regions sit on the free list. Each option weakens the fault for the newest stale text.
  - acceptance:
    - the owner picks an option, or closes the leaf as (a)
  - stop_rule: the cost of the protect and unprotect calls of arenas; no change to which stale uses fault under option (a).
  - repro: native `--emit=native` of a program that opens and ends `StringArena` 3,000,000 times around one `stringFromI32` (see docs/todo_log.md, TODO-6306).

- [ ] TODO-6318: x86_64 native and the JIT emit `CallIndirect`
  - owner: ai
  - status: ready
  - created_at: 2026-11-27
  - phase: Modules and libraries (back ends of TODO-6283, split from TODO-6312)
  - parallel_track: lib-shapes-backends
  - scope: the x86_64 native emitters (src/native_emitter, ELF) and the Linux x86_64 JIT (src/native_emitter/NativeJit.cpp) emit the opcodes as the arm64 emitter does after TODO-6312 (a table of function entries, `call` through a register with the argument stack of a `Call`). x86_64 native and the JIT keep the expansion until then, so the expansion list holds them. This needs an x86_64 Linux machine to build and run.
  - acceptance:
    - the closure programs of the program matrix run on x86_64 native and the JIT without the expansion, on a machine that can run them
    - full release gate green
  - stop_rule: x86_64 native and JIT code generation of the opcodes.
  - repro: `--emit=native` on x86_64 of a program with `Function` values: its IR holds a compare chain instead of `CallIndirect`.
  - note: checked 2026-12-09 (lang-b) on an arm64 macOS machine and left unstarted. Every x86_64 test (the ELF programs of the native backend, tests/unit/ir_pipeline/optimizer/test_ir_native_jit.cpp) is built only for Linux/x86_64 (tests/SuiteRegistrations.cmake), and no x86_64 emulator or Linux VM is installed, so the acceptance (closure programs run without the expansion) cannot be met or checked there; bytes written without running them would not show a wrong dispatch routine or a broken register-allocated value stack. Needs a worker on Linux/x86_64; the arm64 design is src/native_emitter/NativeEmitterInternalsArm64Indirect.h.

- [ ] TODO-6315: The expansion of indirect calls is deleted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6318
  - created_at: 2026-11-26
  - phase: Modules and libraries (end of TODO-6283)
  - parallel_track: lib-shapes-backends
  - depends_on: TODO-6312, TODO-6313, TODO-6314, TODO-6318
  - scope: `expandIndirectCalls` (src/ir/IrIndirectCallExpansion.cpp) and its call in `prepareIrModule` go once every target runs the opcodes. Done 2026-11-27: arm64 native, Wasm and the C++ targets run them, the expansion is run for x86_64 native only, and GLSL refuses a module that has them with a message that names the opcode (test in tests/unit/runtime/test_ir_indirect_calls.cpp). What is left: TODO-6318 (x86_64 native and the JIT) must close first, then delete the pass, its header, its tests and the x86_64 call.
  - acceptance:
    - no source file mentions the expansion
    - full release gate green
  - stop_rule: deleting the compatibility expansion.
  - repro: `grep expandIndirectCalls src` finds the pass today.

- [~] TODO-5973: SoA rewrite passes share one context and one walker
  - owner: ai
  - status: in_progress
  - claimed_by: reuse-a (worktree-agent-a7863bef322c6bc3f), 2026-11-13
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 11)
  - parallel_track: reuse-soa-rewrites
  - scope: src/semantics/SemanticsValidateExperimentalSoaFieldViewRewrites{,CarrierRewrites,HelperRewrites}.cpp and SemanticsValidateBuiltinSoaRewrites{,AccessCountRewrites,MutatorRewrites}.cpp each have a recursive expression walker and a statement walker threaded with the same 8-9 arguments (`bindings`, `allBindings`, `soaCollectionReturnDefinitions`, `specializedSoaVectorElementTypes`, `structFieldNames`, `structPaths`, `visibleSoaFieldHelpers`, the namespace) and repeat the receiver-resolution preamble (`tryReceiverBinding`). The FieldView and HelperRewrites walkers differ in about 120 of 200 lines after renaming. SemanticsValidateBuiltinSoaRewritesAccessCountRewrites.cpp is the most duplicated file in src (67% exact, 75% identifier-normalized). Add a `SoaRewriteContext`, one expression/statement visitor with a per-pass callback, one shared receiver resolver, and a table (name, arity, replacement path) for the access/count rewrites. Before starting, check whether the experimental SoA field-view surface is scheduled for removal; if it is, delete instead of refactoring and say so in the commit.
  - acceptance:
    - one walker and one context serve all six files; the access/count rewrites are table rows
    - SoA semantics, compile-run and program-matrix tests keep their results; AST dumps after semantics of the SoA examples are unchanged
    - full release gate green
  - stop_rule: the six SoA rewrite files and their shared unit only.
  - notes: Safe alongside the lowerer and backend leaves.

- [ ] TODO-5976: The semantic product publishes parsed types, and the lowerer stops re-parsing type text
  - owner: ai
  - status: deferred
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 3)
  - parallel_track: reuse-type-model
  - depends_on: TODO-5961
  - scope: The semantic product carries about 45 `*TypeText*` strings (include/primec/frontend/SemanticProduct.h) and the lowerer re-splits them (163 `splitTemplateTypeName` calls; IrLowererLowerInference* about 5,400 lines and IrLowererSetupType* about 5,700 lines). docs/spec/semantics-lowering-boundary.md says lowering should consume the product without re-derivation; the remaining fallbacks are marked at src/ir_lowerer/IrLowererLowerInferenceBaseKindHelpers.cpp:446 and IrLowererLowerStatementsCallsStage.cpp:314. include/primec/support/CanonicalReceiverType.h is the only structured type today. Publish a parsed, interned type reference (base, arguments, element family, resolved receiver) next to the text fields and move lowerer call sites onto it. Deferred: needs scoping into leaves (which fields first, how the reference is interned, memory cost) after TODO-5961 lands.
  - acceptance:
    - to be written when scoped: the lowerer's `splitTemplateTypeName` call count falls to a stated target, and lowering time on the benchmark suite does not rise
  - stop_rule: do not start before it is split into leaves.
  - notes: deferred: needs scoping.

- [ ] TODO-5977: Semantics diagnostics go through one builder
  - owner: ai
  - status: deferred
  - created_at: 2026-11-12
  - phase: Code reuse (docs/CodeReusePlan.md, section 15)
  - parallel_track: reuse-diagnostic-builder
  - scope: `failExprDiagnostic` is a member (src/semantics/SemanticsValidatorPrivateCore.h:399, used from 63 files), but 81 local `auto fail*Diagnostic = [&]` lambdas also exist (`failExprRootDiagnostic` x9, `failStatementDiagnostic` x4, two each of `failPassesEffects*`, `failNamedArgument*`, `failInferDefinition*`, `failContainerHelper*`), each choosing its own span, label and related-span logic. First list them with what each does differently (a table in docs/todo_log.md under this id); then decide whether a builder is worth it. Deferred: not checked whether the lambdas differ in behavior.
  - acceptance:
    - to be written after the survey: the lambdas that only set a message and a span use one builder, and diagnostic text of the semantics tests is unchanged
  - stop_rule: survey first; do not refactor before the table exists.
  - notes: deferred: needs the survey. Do not run alongside TODO-5960.

- [~] TODO-5987: The lowerer's include-only fragments become components
  - owner: ai
  - claimed_by: lang-b (worktree-agent-a0c33b914e0694284), 2026-12-09
  - status: ready
  - created_at: 2026-11-13
  - phase: Code reuse (docs/CodeReusePlan.md, section 6; proposed by TODO-5968)
  - parallel_track: lowerer-fragments
  - scope: Five src/ir_lowerer headers are not headers: they are bodies of one function, `#include`d in the middle of it to stay under the 1,200-line cap (src/ir_lowerer/IrLowererLowerReturnEmitStage.cpp:467, :473 and :482 include the first three; IrLowererLowerEmitExprContinued.h:497 includes the tail dispatch). Proposed split, one leaf each (they share one function, so they cannot run in parallel): (1) `IrLowererLowerStatementsBindingsContinued.h`, 1,195 lines: the binding-statement lowering from the callee struct surface (`declaredStructSurface`/`calleeStructSurface`) through brace constructors to the initializer kinds; extract (a) struct-surface resolution of a binding's initializer callee and (b) one lowering function per initializer kind (brace constructor, call, literal, reference) taking an explicit binding context. (2) `IrLowererLowerStatementsExprContinued.h`, 885 lines: expression-statement lowering; extract the key-value helper paths (`statementsExprHelpers.resolveSameFamilyKeyValueHelperMemberName`, `keyValueHelperMetadata`, the count helper) as a key-value statement component and the gfx `Buffer.allocate` handling as its own function. (3) `IrLowererLowerEmitExprContinued.h` (497 lines) with `IrLowererLowerEmitExprTailDispatch.h` (1,000 lines) and `...TailDispatchHelpers.{h,cpp}` (71 lines): the tail of `emitExpr`; turn the tail dispatch into an ordered list of rules named by call family (pick/match, native calls, collection helpers, constructors), each taking a plain-data emit context, as TODO-5966, TODO-5967 and TODO-5968 did for semantics. Each leaf is done when its fragment is gone, `check_include_layers.py` and the lowerer tests pass, and IR dumps of examples/ are identical.
  - acceptance:
    - the three leaves above exist as task blocks with their own scope, acceptance and stop_rule
  - stop_rule: this leaf only files the split; no lowerer code changes.
  - notes: Stay out of src/ir_lowerer while TODO-5972 and TODO-5963 are open.
  - progress: 2026-12-09 (lang-b), first step of leaf (1): the vector-constructor classification (`isCollectionVectorConstructorCallee` and `...Path`) and `matchesGeneratedSpecializedCollectionType` are now one component, src/ir_lowerer/IrLowererStructInitializerCallee.cpp, replacing five copies; the fragment IrLowererLowerStatementsBindingsContinued.h lost two local lambdas (1,197 to 1,160 lines), and IrLowererStructReturnPathHelpers.cpp, IrLowererLowerEmitExprTryHelpers.cpp, IrLowererLowerStatementsExprHelpers.cpp and IrLowererLowerEmitExpr.h use the component. IR dumps of the other example apps are identical to before. Left: all five fragments still exist; they share a long chain of locals captured by reference (`info`, `initCallee`, `initStruct`, `localsIn`, `nextLocal`, `setupStage`), so the next step is a plain-data binding context struct (the lambdas `registerOwnedStructLocal` and `adoptStructInitializerCallee` first) and then one function per initializer kind.

- [ ] TODO-6427: A program with a large constant table emits megabytes of C++ and compiles for minutes
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (examples/apps/hsk1_tutor/docs/Hsk1TutorPlan.md)
  - parallel_track: emit-size
  - scope: the HSK 1 tutor's course (about 140 items, 120 words, 18 lessons built by `push(Item{...})` calls) makes `primec --emit=optcpp` write a 13 MB `app.cpp`, and `primec --emit=optexe` (emit plus the C++ compile) takes about six minutes on the development machine, which also makes the deploy build (g++ 14 -O2 -static) slow. Find why a struct literal in a vector push costs so many lines (inlining of the constructor helpers, one temporary per field) and emit data-shaped initialisation compactly, or give programs a constant-table form; TODO-6412 moved the content to JSON, and the output did not shrink: it grew from 13.4 MB (571,503 lines, `--emit=optexe` about 3 minutes) to 16.2 MB (692,702 lines, about 4 minutes), because the course structs now hold `String` values and each copy of an `Item` (16 strings) inlines a field-wise copy; TODO-6435 (no way to borrow a vector element) is the cause the app can name.
  - acceptance:
    - the emitted C++ for the tutor course shrinks by at least a factor of five, or a documented table form emits one initializer per row
    - `primec --emit=optexe examples/apps/hsk1_tutor/main.prime` is measured before and after and the numbers are in the result
    - focused tests only (the owner's machine is slow)
  - stop_rule: emission size for struct literals in pushes; no new optimisation passes elsewhere.
  - repro: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o app.cpp; wc -c app.cpp` prints about 13,400,000 and `c++ -std=c++23 -O2 -pthread app.cpp stdlib/std/net/native/net_shim.cpp stdlib/std/os/os_posix.cpp` runs for minutes.
  - notes: measured 2026-12-08 with element references (`location(values[i])`): turning the tutor's 72 read-only `[T] x{place[i]}` locals into `[Reference<T>] x{location(place[i])}` (in a scratch copy; the app is unchanged) makes `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` write 114,619,760 bytes and 4,918,112 lines instead of 120,147,723 bytes and 5,169,419 lines (-4.6% bytes, -4.9% lines; emit 112 s instead of 119 s on a loaded machine). The element copies are not where most of the output comes from.
  - measurement (2026-12-03, StepByStep at fa00e143e, `--emit=optcpp`): 27.3 MB, 1,168,632 lines, 601 functions. Most of it is a few inlined bodies: `/parse_course` is 40 source lines (examples/apps/hsk1_tutor/course_load.prime) and emits one 111,793-line C++ function with a 25,912-slot `frame`; `/hsk_app` 79,694 lines (16,339 slots); `/main` 59,411; `serveWorkersUntil` 28,351; each `hsk_app` route lambda 14,000-25,000. Line shapes across the file: `sN = frame[N]` 320,796; `frame[N] = sN` 200,529; constant loads 177,813; address adds 127,342; `*ps_resolve(...) =` 65,004 and `= *ps_resolve(...)` 56,163 (a resolved load or store per field), 43,420 labels. The size comes from inlining field-wise struct copies and destroys (16-field `Item`, `String` fields) at every use instead of calling one copy/destroy helper per type, plus one C++ statement per stack-machine IR op with no copy propagation. Directions to weigh: an inlining budget (do not inline a callee past N IR ops or into a body past M), out-of-line copy/destroy helpers per struct type, and peephole folding of `s = frame[a]; frame[b] = s` pairs in the optcpp emitter. Reproduce: `examples/apps/hsk1_tutor/deploy/prepare.sh`, then measure `deploy/src/app.cpp`.
  - notes: measured 2026-12-08 (lang-a, release primec on origin/master of that evening, 11-core machine): `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 120,150,837 bytes and 5,169,480 lines in 165 s (user 119 s), 1,817 functions; the largest are 250,770, 200,310 and 150,693 lines, the first with a 52,746-slot `frame`. Line shapes: `sN = frame[N]` 1,451,885; `frame[N] = sN` 926,325; constant loads 761,063; adds 551,355; `sN = sN` 281,915; resolved stores 281,472 and loads 228,569; labels 188,878. A field copy of a struct is 8 emitted lines (about 350 bytes): address of the target field, address of the source field, a resolved load and a resolved store. Folding the stack temporaries into expressions in the optcpp emitter would cut lines about 8x but bytes only about 3x, so the factor of five needs out-of-line copy/destroy helpers per struct type in the lowerer (or an inlining budget); lang-a released the leaf for that larger change.
  - notes: 2026-12-09 (lang-a): split. TODO-7095 (done) makes the copy and destroy helpers of a struct real calls on the address ABI: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` went from 120,150,837 bytes and 5,169,480 lines to 70,502,423 bytes and 2,964,781 lines (user 59 s); the inline report puts `String.Destroy` at 95,404 added instructions instead of 1,114,304 and `String.Copy` at 63,609 instead of 899,613. Left: TODO-7096 (a `Reference<T>` result, 445,745 instructions from `Sessions.openAt`) and TODO-7097 (one C++ statement per stack operation in the optcpp emitter). TODO-7096 (done) took it to 57.2 MB and 2.36 million lines; TODO-7097 (done, 2026-12-09) folds the stack temporaries into expressions: 25.4 MB and 764,592 lines. `--emit=optexe` of the tutor (with the net and os shims linked) takes 140.7 s before and 134.7 s after TODO-7097, so the C++ compiler's time is no longer the size of the file; the next measurement says where it goes.
  - notes: 2026-12-09 (lang-a): measured after TODO-7096 and TODO-7097: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 25,386,646 bytes and 764,592 lines (120,150,837 and 5,169,480 at the start of the split, so 4.7 times smaller in bytes, just short of the factor five); `primec --emit=optexe` with `--link-arg stdlib/std/net/native/net_shim.cpp --link-arg stdlib/std/os/os_posix.cpp` takes 134.7 s (140.7 s before TODO-7097), 3.2 GB peak. Line shapes now: `frame[N] = frame[N];` 109,990; labels 90,017; `*PS_R(..) = *PS_R(..)` field copies 89,342; constant stores 78,864; `frame[N] = PS_L(N)` 53,604. The largest function is 34,069 lines. Left: TODO-7107.
  - notes: 2026-12-09 (lang-a): measured after TODO-7107 (labels only for jump targets). `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` writes 25,295,401 bytes and 728,554 lines, 4.75 times smaller in bytes than the 120,150,837 at the start of the split (the factor five and the 24 MB target are not met, 1.3 MB short); `--emit=optexe` takes 137.4 s (138.4 s before TODO-7107). The C++ compile is the optimizing back end on the 34,000-line functions: `clang++ -ftime-report -O2` puts 100 s in machine code generation (instruction selection 33 s, 22 s of it system time) and 51 s in the optimizer, while the same file at `-O0` takes 18 s. Left: TODO-7151.

- [ ] TODO-7151: The optexe compile of the tutor spends its time in the -O2 back end on functions of 34,000 lines
  - owner: ai
  - status: ready
  - created_at: 2026-12-09
  - phase: emit size (split from TODO-6427)
  - parallel_track: emit-size
  - scope: `primec --emit=optexe examples/apps/hsk1_tutor/main.prime` (net and os shims linked) takes 137 s, 100 s of it in machine code generation and 51 s in the optimizer of `clang++ -O2`; the same C++ at `-O0` takes 18 s. The tutor's largest emitted functions are about 34,000 lines. Measure with `-ftime-trace` which functions carry the time and what shape makes them slow (one `frame` array whose every slot is addressable, labels and gotos of a huge function, many `PS_R` calls), then change the emitter so the compile gets cheaper: for example `frame` locals that nothing addresses become plain `uint64_t` variables, or a function above a size limit is written with `__attribute__((optnone))` or `[[clang::minsize]]`-style hints only where behaviour is unchanged. Do not lower the default host optimization level for all programs.
  - repro: `time clang++ -std=c++23 -O2 -ffp-contract=off -pthread -ftime-report app.cpp stdlib/std/net/native/net_shim.cpp stdlib/std/os/os_posix.cpp -o app` over `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o app.cpp`.
  - acceptance:
    - the `-ftime-trace` result names the functions and passes that carry the time
    - `primec --emit=optexe` of the tutor is measured before and after, and the optexe tests and benchmarks (`./scripts/benchmark.sh`) show no slower run time
    - TODO-6427 is closed or its remaining gap named
  - stop_rule: the optcpp emitter's function shape; no IR or lowerer changes.

- [ ] TODO-7160: `readTextInto`, `writeText` and `makeDirectories` do not run in a program compiled with the native backend or optexe
  - owner: ai
  - status: ready
  - created_at: 2026-12-09
  - phase: Compiled backends (found by TODO-7123)
  - parallel_track: emit-size
  - scope: `/std/text/view` `readTextInto` and `writeText` and `/std/os` `makeDirectories` work on the VM (`primevm`, `primec --emit=vm`) but not in a compiled program: `primec --emit=native` refuses `readTextInto` (`string heap function is not available on the native backend yet`) and an optexe build links `_ps_os_make_directories`, which the headless/UI link does not provide (`Undefined symbols ... _ps_os_make_directories`). A program such as the editor, which is also built as a compiled program (tests/NativeUiTests.cmake), therefore cannot call `/std/outline_metadata` `load_metadata` and `save_metadata`; TODO-7123 reads and writes `.ps/metadata.json` with `ps_ui_read_text` and `ps_ui_write_text` instead. Make the file functions of those two modules available to the native backend and to an optexe link (the shim `stdlib/std/os/os_posix.cpp` already holds the `ps_os_*` functions), or document which backends have them in docs/spec/stdlib-reference.md.
  - repro: a program that calls `load_metadata(folder.view())` (import /std/outline_metadata/*) and is built with `primec --emit=native` or `scripts/build_native_app.sh --backend headless`; the editor of TODO-7123 with `load_metadata` in `refreshReview` fails in `native_ui_compiled_editor_native` and `native_ui_compiled_editor_headless` with the two messages above.
  - acceptance:
    - the repro compiles and runs on the VM, the native backend and optexe with the same output
    - the stdlib reference says which backends the file functions have
  - stop_rule: the file functions named above; no other string-heap function.

- [~] TODO-6859: Switch `IrLowerer` to consume `HirModule` and delete duplicated AST type/method/template re-inference helpers
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Migrate `src/ir_lowerer/` to lower directly from `HirModule` instead of re-inferring types, overloads, method targets, and template strings from raw AST nodes. Delete the duplicated inference and resolution layers (`IrLowererSetupTypeReturnKindHelpers.cpp`, `IrLowererSetupTypeMethodCallResolution.cpp`, `IrLowererBindingTypeHelpers.cpp`, `IrLowererLowerInferenceFallbackSetup.cpp`, `IrLowererUninitializedStructInference.cpp`, `IrLowererUninitializedTypeHelpers.cpp`, etc.) and replace string-based `SemanticProgram` lookups with direct HIR reads.
  - acceptance:
    - `IrLowerer` takes `const HirModule &` with no fallback AST type/overload/template re-inference
    - duplicated inference/resolution `.cpp` files in `src/ir_lowerer/` are deleted
    - full release gate green
  - stop_rule: `IrLowerer` HIR migration and deletion of duplicated semantic-resolution helpers only.

- [~] TODO-6860: Define typed SSA/CFG IR (`SsaModule`, blocks/phis, explicit value types) and verifier
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Introduce a typed SSA/CFG intermediate representation (`SsaModule`, `SsaFunction`, `SsaBlock` with block parameters / phi nodes, `SsaValue` with explicit `i32`/`i64`/`u64`/`u8`/`f32`/`f64`/`bool`/`ptr` types, explicit terminators `br`/`cond_br`/`ret`/`trap`), a dominance/type verifier, text printer/serializer, and a translator between PSIR and `SsaModule` so the new IR can be validated incrementally against existing programs.
  - acceptance:
    - `SsaModule` verifier enforces dominance, block-parameter arity/type matching, and well-typed operands on every instruction
    - existing compile-run/IR test corpus round-trips cleanly through `SsaModule` verification
    - full release gate green
  - stop_rule: `SsaModule` types, verifier, printer, and PSIR bridge only; optimizer and backend cutover are `TODO-6861` and `TODO-6862`.

- [~] TODO-6861: Port IR optimizer passes onto typed SSA IR and delete on-demand `IrCfg` stack-depth reconstruction
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6860
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Port the IR optimization pipeline (`const-fold`, `cfg-simplify`, `peephole`, `dead-store`, `copy-prop`, `local-sroa`, `loop-rotate`, `if-convert`, and `IrInliner`) to run natively on `SsaModule` instead of reconstructing basic blocks and operand-stack depths on flat PSIR bytecode via `IrCfg`. Retire the stack-bytecode versions of those passes once differential optimization checks pass.
  - acceptance:
    - `scripts/differential_opt_check.py` and all optimizer unit tests pass on `SsaModule` passes
    - on-demand `IrCfg` stack-depth reconstruction is removed from the optimizer pipeline
    - benchmark suite shows equal or better code quality and compile time; full release gate green
  - stop_rule: optimizer pass migration to `SsaModule` only; backend lowering cutover is `TODO-6862`.

- [~] TODO-6862: Lower typed SSA IR directly to VM, `optcpp`, Wasm, and native regalloc (retiring `IrVirtualRegister` and wrap opcodes)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6861
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — typed SSA IR (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Connect `SsaModule` directly to `IrToOptCppEmitter`, `WasmEmitter`, native ARM64/x86_64 register allocation, and a thin SSA-to-VM-bytecode emitter (keeping the VM's fast stack/register execution format as a backend target rather than the compiler's middle-end IR). Delete the separate `IrVirtualRegister` layer (`src/ir/IrVirtualRegister*.cpp`) and eliminate explicit `SextI32`/`ZextU8` wrap opcodes in favor of typed SSA operations.
  - acceptance:
    - all backends emit directly from `SsaModule` and pass the full backend parity and program matrix suites
    - `src/ir/IrVirtualRegister*.cpp` is deleted
    - full release gate green
  - stop_rule: backend cutover to `SsaModule` and deletion of `IrVirtualRegister` only.

- [~] TODO-6866: Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - scope: Pure numeric semantics (`IrPureSemantics.h`) are currently re-implemented independently in `VmFastKernel.cpp`, `IrToOptCppEmitter.cpp`, ARM64 stack + regalloc, x86_64 stack + regalloc, and `WasmEmitter.cpp`, causing recurring drift (wrapping arithmetic, `INT64_MIN / -1`, div-by-zero traps, float-to-int saturation/NaN). Route `VmFastKernel` directly through `IrPureSemantics.h` helpers, add a single exhaustive edge-case conformance test matrix covering every backend, and collapse/retire duplicated native stack-template arithmetic/conversion helpers where the regalloc emitter already covers the opcodes (coordinating with `TODO-6051` and `TODO-6059`).
  - acceptance:
    - `VmFastKernel` calls `IrPureSemantics.h` helpers instead of duplicating numeric logic
    - exhaustive numeric edge-case matrix (`INT64_MIN / -1`, `x / 0`, `NaN`/`Inf`/negative/overflow float-to-int, `i32`/`u8` wrap) runs across VM, `optcpp`, Wasm, and native backends
    - duplicated stack-template emission code in `src/native_emitter/` is reduced cleanly; full release gate green
  - stop_rule: numeric semantics unification and native stack-template deduplication only.

- [~] TODO-6867: Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI
  - owner: ai
  - status: ready
  - claimed_by: gemini-audit (master), 2026-12-06
  - created_at: 2026-12-06
  - phase: Gemini independent audit — backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - scope: `src/native_emitter/NativeEmitterInternalsArm64*` hand-assembles a separate raw-pointer pooled allocator in machine code with Darwin-hardcoded `pthread_mutex_t`/`pthread_cond_t` signatures (`0x32AAABA7`/`0x3CB0B1BB`, `NativeEmitterInternalsArm64Encodings.h:158-159`) and `MRS TPIDRRO_EL0` TLS, diverging from the shared `VmHeapArenas` / `VmHeapCore` memory model used by VM, JIT, and `optcpp`. Extract a small C-ABI runtime library (`libprimestruct_rt`) exposing allocation/free/realloc/text/sync primitives backed by the shared heap implementation and have native ARM64 (and x86_64) emit calls into it instead of hand-assembling OS-specific allocator/mutex internals.
  - acceptance:
    - ARM64 native executables link against the shared runtime ABI for heap/text/sync operations with no hardcoded Darwin pthread struct signatures in machine code
    - native threading, heap, and benchmark suites pass with no regression beyond budget
    - full release gate green
  - stop_rule: shared C-ABI runtime extraction and ARM64 native cutover only.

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
    - `scripts/check_spec_docs.py` and `./scripts/compile.sh --release` pass cleanly
  - stop_rule: directory relocation and path updates only; no app or compiler behavior changes.

- [ ] TODO-6872: Reorganize flat `docs/` into Diátaxis categories (`spec/`, `guides/`, `architecture/`, `roadmap/`)
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 1 (docs organization)
  - parallel_track: repo-architecture
  - scope: `docs/` currently contains 61 flat markdown/TSV files mixing normative specs, contributor guides, design plans, historical inventories, and task tracking. Organize `docs/` into `docs/spec/` (existing normative spec), `docs/guides/` (`CodeExamples.md`, `Embedding.md`, `Coding_Guidelines.md`, `TestWatchdog.md`, etc.), `docs/architecture/` (ADRs and active design plans), and `docs/roadmap/` (`todo.md`, `todo_finished.md`, `todo_archive/`, `todo_log.md`, `failing_tests.md`, inventories/TSVs), keeping `docs/PrimeStruct.md` as the top-level doc index. Update `scripts/check_spec_docs.py`, `scripts/check_todo_references.py`, `scripts/archive_todo_finished.py`, `scripts/check_failing_tests_doc.py`, `AGENTS.md`, and cross-doc links. Coordinates with `TODO-6869` for `Hsk1*` docs.
  - acceptance:
    - top-level `docs/` contains only the index (`PrimeStruct.md`) and the four category directories (`spec/`, `guides/`, `architecture/`, `roadmap/`)
    - `scripts/check_spec_docs.py`, `scripts/check_todo_references.py`, `scripts/check_failing_tests_doc.py`, and `scripts/archive_todo_finished.py` pass with updated paths
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: documentation reorganization and link/tooling path updates only; no semantic spec edits.

- [ ] TODO-6873: Categorize `scripts/` into `dev/`, `checks/`, `packaging/`, `demos/`, and `codegen/` with root compatibility entrypoints
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 1 (scripts organization)
  - parallel_track: repo-architecture
  - scope: `scripts/` currently has 94 flat files mixing human dev entrypoints, 30+ CI architecture checks, app bundlers, demo runners, and code generators. Group scripts into `scripts/dev/` (`benchmark.sh`, `code_coverage.sh`, `lines_of_code.sh`, `test_count.sh`, etc.), `scripts/checks/` (all `check_*.py` and their allowlists/waivers), `scripts/packaging/` (`bundle_macos_app.sh`, `build_ios_embed.sh`, `make_app_icon.py`, etc.), `scripts/demos/` (`run_*_spinning_cube*.sh`, `run_canonical_*.sh`), and `scripts/codegen/` (`generate_*.py`). Keep `./scripts/compile.sh` at its existing path and contract per `AGENTS.md`, and update all CMake, CTest, `tests/scripts/`, CI, and doc references. Coordinates with `TODO-6868` and `TODO-6869`.
  - acceptance:
    - `scripts/` is organized into `dev/`, `checks/`, `packaging/`, `demos/`, `codegen/`, and `refactor/` with `./scripts/compile.sh` preserved unchanged in contract
    - all script self-tests under `tests/scripts/` and all CTest script checks pass
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: script categorization and caller path updates only; no changes to check thresholds or build behavior.

- [ ] TODO-6874: Replace hand-maintained `PrimeStructManaged*Suites.cmake` shard ranges with automated test-shard generation
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 2 (build & test ergonomics)
  - parallel_track: repo-architecture
  - scope: Nine `cmake/PrimeStructManaged*Suites.cmake` files manually track `TOTAL_CASES` and `RANGE_LAST` shard bounds, causing registration churn every time a test case is added or removed. Replace manual shard range math with a deterministic shard generator (or CMake-time/script-synced manifest driven by doctest `--list-test-cases`) so adding or removing a `TEST_CASE` no longer requires hand-editing shard tables, while preserving parallel CTest balance and `check_test_registration.py` guarantees.
  - acceptance:
    - manual `TOTAL_CASES`/`RANGE_LAST` edits are no longer required across `cmake/PrimeStructManaged*Suites.cmake`
    - `scripts/check_test_registration.py` and `PrimeStruct_test_inventory` pass with zero dropped or duplicated cases
    - `./scripts/compile.sh --release` passes with no wall-time regression
  - stop_rule: test-shard registration automation only; no changes to test assertions.

- [ ] TODO-6875: Firewall public vs. private headers by moving 78 internal `include/primec/ir_lowerer/` headers into `src/ir_lowerer/` and `include/primec/testing/` into `tests/support/`
  - owner: ai
  - status: ready
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (header firewall)
  - parallel_track: repo-architecture
  - scope: `include/primec/ir_lowerer/` currently exposes 78 private lowering headers in the public include root, and `include/primec/testing/` exposes 17 test-only headers alongside production APIs. Move internal lowering headers beside their `.cpp` files under `src/ir_lowerer/` (keeping only genuine cross-component entrypoints like `IrLowerer.h` public), move `include/primec/testing/` into `tests/support/`, and enforce `PRIVATE` include directories in CMake so downstream libraries cannot include private headers.
  - acceptance:
    - `include/primec/ir_lowerer/` contains only public lowerer entrypoints (or `IrLowerer.h` lives under `include/primec/ir/`) and `include/primec/testing/` is relocated to `tests/support/`
    - `scripts/check_include_layers.py` passes with a smaller or empty allowlist
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: header relocation and CMake `PUBLIC`/`PRIVATE` include-dir tightening only; no functional compiler changes.

- [ ] TODO-6876: Unify top-level `compiler/` and `runtime/` component topology (`compiler/{support,syntax,sema,ir,backends,driver,bin}` and `runtime/{vm,embed,ui}`)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6875
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (component monorepo)
  - parallel_track: repo-architecture
  - scope: Consolidate scattered sibling directories into self-contained component directories, each owning its own `CMakeLists.txt`, `include/` (public API), and `src/` (implementation + private headers): group `text_filter`, `parser`, `ast`, and `frontend` under `compiler/syntax/`; group `backend`, `native_emitter`, and `wasm_emitter` under `compiler/backends/{registry,cpp,opt_cpp,glsl,native,wasm}/`; group `support`, `semantics`, `ir` + `ir_lowerer`, `pipeline`, and `bin/main.cpp` under `compiler/`; and group `runtime` (+ `primevm_main.cpp`), `embed`, and `ui` (+ `native_ui_headless_runner`) under `runtime/{vm,embed,ui}/`. Shrink root `CMakeLists.txt` to top-level options and `add_subdirectory()` orchestration. Preserve history with `git mv`.
  - acceptance:
    - all compiler and runtime targets build from their self-contained `compiler/*` and `runtime/*` subdirectories
    - root `CMakeLists.txt` is <= 200 lines
    - all existing library/executable target names and install exports remain intact; `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory and CMake component reorganization via `git mv` only; no semantic or codegen changes.

- [ ] TODO-6877: Upgrade `check_include_layers.py` into a manifest-driven full-DAG architectural firewall (`architecture.toml`)
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 3 (architecture-as-code)
  - parallel_track: repo-architecture
  - scope: `scripts/check_include_layers.py` currently checks only a narrow subset of boundaries (`include -> src`, `src -> tests`, `ir_lowerer -> semantics`, `tests -> src`). Define the complete component dependency DAG (`support -> syntax -> sema -> ir -> backends -> driver`, `ir -> runtime/vm`, etc.) in a single declarative `architecture.toml` manifest and upgrade `check_include_layers.py` to validate both `#include` edges and CMake `target_link_libraries` edges against it, with unit tests under `tests/scripts/`.
  - acceptance:
    - `architecture.toml` declares every `compiler/*` and `runtime/*` component and its allowed upstream dependencies
    - `check_include_layers.py` validates both `#include` and CMake link edges against `architecture.toml` and fails on any undeclared reverse or cross-layer dependency
    - script self-tests and `./scripts/compile.sh --release` pass cleanly
  - stop_rule: manifest and layer-checker enforcement only; no new compiler features.

- [ ] TODO-6878: Decompose the 394-file `sema` megadir into cohesive domain subdirectories
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 4 (megadir decomposition)
  - parallel_track: repo-architecture
  - scope: `src/semantics/` (relocated to `compiler/sema/src/` by `TODO-6876`) holds 394 flat files with zero subdirectories, relying on long filename prefixes for grouping. Subdivide it via `git mv` into cohesive domain directories (`core/`, `expr/`, `inference/`, `statements/`, `monomorph/`, `reflection/`, `effects/`, `product/`), updating `compiler/sema/CMakeLists.txt`, internal includes, and `check_source_file_sizes.py` / `check_include_layers.py` paths.
  - acceptance:
    - zero flat `.cpp` sprawl remains at the root of `compiler/sema/src/`; every file belongs to a named domain subdirectory
    - `git log --follow` preserves history via `git mv`
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory subdivision via `git mv` and build/include path updates only; no validator logic changes.

- [ ] TODO-6879: Decompose the 222-file `ir_lowerer` megadir into cohesive domain subdirectories
  - owner: ai
  - status: blocked
  - blocked_on: TODO-6876
  - created_at: 2026-12-06
  - phase: Repo architecture moonshot — Phase 4 (megadir decomposition)
  - parallel_track: repo-architecture
  - scope: `src/ir_lowerer/` (relocated to `compiler/ir/lowerer/` by `TODO-6876`) holds 222 flat files with zero subdirectories. Subdivide it via `git mv` into cohesive domain directories (`core/`, `expr/`, `calls/`, `types/`, `flow/`), updating `compiler/ir/CMakeLists.txt`, internal includes, and guardrail paths.
  - acceptance:
    - zero flat `.cpp` sprawl remains at the root of `compiler/ir/lowerer/`; every file belongs to a named domain subdirectory
    - `git log --follow` preserves history via `git mv`
    - `./scripts/compile.sh --release` passes cleanly
  - stop_rule: directory subdivision via `git mv` and build/include path updates only; no lowering logic changes.

- [~] TODO-7157: The branches of an `if` inside `i64` arithmetic keep `i32` for plain literals
  - owner: ai
  - claimed_by: lang-b (worktree-agent-ae1fa4ddd0cb011a2), 2026-12-09
  - status: ready
  - created_at: 2026-12-09
  - phase: Numeric literals (found by lang-b, 2026-12-09, removing the HSK 1 tutor suffixes)
  - parallel_track: numeric-literals
  - scope: `[i64] year{yoe + era * 400 + if(month <= 2, then() { 1 }, else() { 0 })}` with `i64` operands lowers the two branch literals as `PushI32` where the suffixed `1i64`, `0i64` give `PushI64` (date_text in examples/apps/hsk1_tutor/engine_history.prime keeps the two suffixes for this). A typed binding or `return` types the branches (TODO-7109), an `if` that is an operand of `i64` arithmetic does not. The branches should take the type the arithmetic asks for, as a plain literal beside an `i64` operand does.
  - acceptance:
    - the spelling above lowers to the same IR as the suffixed form, pinned by an IR test, with a negative test for a branch that does not fit; the two suffixes in date_text are removed with `--dump-stage ir_lowered` of hsk1_tutor main.prime unchanged
  - stop_rule: `if` branches that are operands of arithmetic or comparison with a typed operand.
  - repro: `[i64] a{5}` `[i64] b{a + if(a < 3, then() { 1 }, else() { 0 })}`, `primec --emit=vm --dump-stage ir_lowered` shows `PushI32 1`.

