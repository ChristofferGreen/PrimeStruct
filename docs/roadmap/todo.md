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
| TODO-6396 | A display click or resize on the AppKit backend names the window of the last display made | ready | dev-box-view |
| TODO-6390 | A snapshot run's picture costs 23 to 35 MB of the process's peak footprint | ready | editor-memory |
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
| TODO-7353 | Read method-call targets from HIR and delete `IrLowererSetupTypeMethodCallResolution*` | blocked | gemini-audit |
| TODO-7354 | Read binding types from HIR and delete `IrLowererBindingTypeHelpers*` | blocked | gemini-audit |
| TODO-7506 | A binding typed `/Buffer` is a Buffer in the AST and a plain value in the HIR | ready | gemini-audit |
| TODO-7507 | A binding the semantic product has no fact for is a Value in the AST and a Vector in the HIR | ready | gemini-audit |
| TODO-7508 | The struct path of a `Pointer<uninitialized<soa<...>>>` binding differs between the semantic product and the HIR | ready | gemini-audit |
| TODO-7509 | Delete the rest of `IrLowererBindingTypeHelpers*`: transform fallbacks, coverage validators, `hasExplicitBindingTypeTransform` | ready | gemini-audit |
| TODO-7355 | Read inferred expression kinds from HIR and delete `IrLowererLowerInferenceFallbackSetup.cpp` | blocked | gemini-audit |
| TODO-7520 | Calls the lowerer rewrites keep the node id of the call they replace, and the calls with no HIR expression are counted | ready | gemini-audit |
| TODO-7521 | The inference setups read method-call targets from HIR | blocked | gemini-audit |
| TODO-7522 | The access and call helpers read method-call targets from HIR | blocked | gemini-audit |
| TODO-7523 | The statement, flow and binding emitters read method-call targets from HIR | blocked | gemini-audit |
| TODO-7524 | The inline, emit, pipeline, result and struct lowering read method-call targets from HIR | blocked | gemini-audit |
| TODO-7525 | Delete `IrLowererSetupTypeMethodCallResolution*` | blocked | gemini-audit |
| TODO-7526 | The call fallback of the expression-kind inference reads collection access kinds from HIR | ready | gemini-audit |
| TODO-7527 | Delete `IrLowererLowerInferenceFallbackSetup.cpp` | blocked | gemini-audit |
| TODO-7356 | Read struct paths of uninitialized storage from HIR and delete `IrLowererUninitialized*` inference | blocked | gemini-audit |
| TODO-7515 | The lowerer derives a specialized vector struct path with another hash than the semantic product publishes | ready | gemini-audit |
| TODO-7516 | A binding of type `Task<T>` has the struct path of `T` in the semantic product and none in the HIR | ready | gemini-audit |
| TODO-7517 | A binding whose type is already a specialized or plain struct path has an empty struct path in the AST and a path in the HIR | ready | gemini-audit |
| TODO-7518 | Read the struct path of a fact-typed expression from its HIR type and delete the fact-text path of `resolveSemanticExprStructPath` | blocked | gemini-audit |
| TODO-7357 | `IrLowerer::lower` takes only the `HirModule`: drop `Program` and `SemanticProgram` inference inputs | blocked | gemini-audit |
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
| TODO-7494 | arm64 native names the lock holder with `pthread_self`, not `MRS TPIDRRO_EL0` | blocked | gemini-audit |
| TODO-7495 | A shared C-ABI runtime (`libprimestruct_rt`) backs the native heap, text and sync routines | ready | gemini-audit |
| TODO-7540 | The native runtime sources and the arm64 blob generated from them are checked in | ready | gemini-audit |
| TODO-7541 | arm64 native embeds the runtime blob, and non-threaded heap calls go into it | blocked | gemini-audit |
| TODO-7542 | The threaded arm64 heap (per-thread states, remote frees, the state pool) runs in the runtime blob | blocked | gemini-audit |
| TODO-7543 | The arm64 text routines (block sizes, limit, statistics, arenas) run in the runtime blob | blocked | gemini-audit |
| TODO-7544 | The arm64 lock and condition routines run in the runtime blob | blocked | gemini-audit |
| TODO-7545 | The hand-assembled arm64 allocator and its encodings are deleted | blocked | gemini-audit |
| TODO-7546 | x86_64 native calls an embedded runtime blob for heap, text and sync | blocked | gemini-audit |
| TODO-6866 | Unify backend numeric semantics across VM fast kernel, `optcpp`, ARM64, x86_64, and Wasm and retire redundant native stack-template paths | ready | gemini-audit |
| TODO-6867 | Replace ARM64 hand-assembled Darwin-hardcoded pooled allocator with a shared C/C++ runtime ABI | ready | gemini-audit |
| TODO-6871 | Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/` | ready | repo-architecture |
| TODO-7334 | Move `docs/failing_tests.md` into `docs/roadmap/` once `scripts/compile.sh` may change its path constant | deferred | repo-architecture |

### Ready Now

- TODO-5603 (startup): the real-launch baseline, measured by a person
- TODO-6871 (repo-architecture): Promote showcase apps from `examples/apps/` to top-level `apps/` and move `examples/borrow_checker_negative/` into `tests/`
- TODO-7520 (gemini-audit): Calls the lowerer rewrites keep the node id of the call they replace, and the calls with no HIR expression are counted
- TODO-7526 (gemini-audit): The call fallback of the expression-kind inference reads collection access kinds from HIR
- TODO-7540 (gemini-audit): The native runtime sources and the arm64 blob generated from them are checked in

### Immediate Next 10

1. TODO-5603
2. TODO-6871
3. TODO-7540

### Priority Lanes

- HTTPS (docs/architecture/WebAppsPlan.md, HTTPS; decided 2026-12-01: OpenSSL 3, ACME from the first version): TODO-6343 (TLS server sockets) and TODO-6346 (JSON parser) landed; TODO-6344 (HTTPS in `serve`) landed; TODO-6345 (TLS client and HTTPS client) landed; TODO-6359 (idle-machine HTTPS benchmark) is ready outside Ready Now; TODO-6347 (ACME manager) landed; TODO-6348 (example, `todo_web` with a domain) landed; TODO-6391 (two modules' `Writer` clash) is split: the user-side diagnostic is pinned, TODO-6938 (a stdlib module's `Writer` means its own import) and TODO-6939 (drop the full-path workaround) landed; TODO-6368 (bad-nonce test) landed; TODO-6367 (a person checks one real staging certificate) is ready outside Ready Now
- Development mode of the editor, first (docs/architecture/AiWorkflowPlan.md, docs/architecture/VmInspectorPlan.md; decided 2026-12-01: a mode of the text editor shown only for an opened PrimeStruct project, drawn with native UI components, Metal only for complicated graphics): TODO-6333 (outline) landed; TODO-6336 (display description) landed; TODO-6334 (folder ABI) landed; TODO-6341 (Open Folder with a file tree) landed; TODO-6338 (VM snapshot) landed; TODO-6371 (the lowerer names locals) landed; TODO-6373 (named parameters of an inlined call, hidden address slot of a struct local) landed; TODO-6339 (heap owners and types) landed; TODO-6372 (compiled-program snapshot goldens) landed; TODO-6335 (a project folder turns on the mode) landed; TODO-6377 (allocation table), TODO-6382 (outline rebuild process) landed, TODO-6337 (box view v1) and TODO-6388 (the box view follows the width of its area) landed, TODO-6340 (inspector v1: debug session, State tree, run controls, headless tests) landed, TODO-7180 (breakpoint at the caret line), TODO-7181 (gutter breakpoints), TODO-7176, TODO-7177 (adapter bugs) and TODO-7178 (`Process.write`) landed
- Editor memory (markdown preview; asked 2026-12-02): TODO-6385 (memory report with the web process) landed; TODO-6386 (preview updates in place) landed; TODO-6387 (fixed cost of a markdown window) landed with the cost recorded as AppKit's own; TODO-6390 (the snapshot picture's own memory) is ready outside Ready Now
- Startup, first (docs/architecture/NativeUiPlan.md section 1, "Where a launch goes"): TODO-5603, TODO-5821
- Native PrimeScroll, direct native backend (docs/architecture/NativeUiPlan.md): deferred TODO-6306 (the cost of protecting arena regions)
- Native UI (docs/architecture/NativeUiPlan.md): bytecode size (TODO-6233 benchmark, TODO-6240 VM target and TODO-6232 source units landed; TODO-5536 closed 2026-11-30); ready outside Ready Now  (the inline report) (the backend contract test) (shortcut parsing); deferred TODO-5533 (Windows and Linux backends, platform scope to decide)
- Effects (docs/spec/language-core.md, Effects): option B (an unannotated callee declares the default set) landed with `effects(none)`, the annotated stdlib and the call-site rule; TODO-6231 (inference, analysis only) landed
- Build system (docs/architecture/BuildSystemPlan.md; after the startup lane): TODO-6019
- Modules and libraries (docs/architecture/ModulesAndLibrariesPlan.md; after the startup lane): TODO-5933 (`ScriptEngine::addLibrary`) and TODO-6216 (the source-hash compiler build id) landed; TODO-6218 (a link merges only the functions the program reaches) landed; TODO-6217 (`Script::libraries()` and the records in the bytecode) landed; deferred TODO-6219 (the check of the records at load, the options wait for the owner); TODO-6032 (`string` and `Pointer<T>` results) landed; deferred TODO-5932 (back-end code in libraries:  measured the library part of `/std/http` at 0.55 to 0.6 s, under the owner's 1 s trigger, so B does not pay yet; TODO-6276 `optexe` unit and TODO-6277 native stay deferred), TODO-6173 (a borrowed sum parameter, refused as a library root with its rule named) landed, TODO-6213 (the named refusal of sum, `Result` and error struct results) landed, TODO-6222 (a public `[sum]` in the interface and a sum result, option A) landed, TODO-6214 (`vector<T>` results), TODO-6215 (collections-root rule for library roots) and TODO-6223 (packed `Result` and error struct results) landed
- Backend parity:  (Wasm control-flow pattern of two file programs) (Wasm `PrintArgv` fault text); deferred TODO-6182 (Wasm file open errors) (Wasm string heap, byte operations, literals, arguments and `LoadStringLength` landed), TODO-6180 and TODO-6331 (Wasm formatting and parsing of floats) landed, TODO-6059, TODO-6051, TODO-6142 (Linux recursion depths) (Wasm concurrency)
- Frontend and diagnostics (split from TODO-5520): deferred TODO-6207 (the bare `push` on a stdlib `Vector` has no position)
- Fused `fma` (IR opcodes `FmaF32` and `FmaF64`, done on the VM, the C++ emitters, arm64 native and GLSL): deferred TODO-6067 (x86_64 native FMA3, needs an x86_64 machine) (Wasm exact emulation)
- macOS support: TODO-5545 (needs macOS)
- Optimizing backends (docs/architecture/OptimizingBackendsPlan.md): flags ; IR dump ; benchmarks ; test matrix; VM speed ; passes ; real calls TODO-5752
- Multithreading (docs/architecture/MultithreadingPrototype.md, Threads For Real; docs/architecture/WebAppsPlan.md, Concurrency; after the startup lane): TODO-5872; sessions:  (`Request.cookie`) (`setCookie`) (`randomHex`); TODO-5806 (sessions, option A) is done in TODO-6374 (store with expiry), TODO-6375 (handler API) and TODO-6376 (`todo_web` visit counter and docs); TODO-6400 (a cap on the store) is done
- Lifecycle slots (outside Ready Now): the slots of `map` and `soa` values (`Mutex<map<K, V>>`) landed; found with them and ready: TODO-6349 (a `soa<T>` local leaks its column), TODO-6350 (`count` of a `Reference<soa<T>>`), TODO-6351 (a `Reference<soa<T>>` parameter's identity), TODO-6352 (`.at` on a borrowed map), TODO-6353 (`contains` in a condition), TODO-6354 (`.at` on a taken map)
- Gemini independent audit (`parallel_track: gemini-audit`, claimed by `gemini-audit`): memory safety/UB (TODO-6836..TODO-6839 landed), semantics/effects/borrow soundness (TODO-6840..TODO-6845 landed), IR/optimizer/native correctness (TODO-6846..TODO-6850 landed), frontend/lexer/import/text-filter bugs and TokenTree pipeline (TODO-6851..TODO-6854 landed), C++ backend consolidation and explicit arena cleanup (TODO-6855, TODO-6856 landed), AppKit unit split (`TODO-6865` landed), CMake modularization and scratch cleanup (`TODO-6868` landed), HSK1 doc/script isolation (`TODO-6869` landed), compact `Expr` + `SymbolId`/`TypeId` (`TODO-6857` landed), typed HIR boundary (`TODO-6858` landed, `TODO-6859` ready next), and remaining architectural consolidation (..6862 typed SSA/CFG IR;  is taken over by `lang-a` and split into  (types, printer) (verifier) (PSIR to SSA) and  (SSA to PSIR, corpus round trip), ready outside Ready Now; TODO-6863..TODO-6864 landed, TODO-6866..6867 unified backend semantics and shared native runtime ABI). TODO-6861 (the optimizer on typed SSA): its sub-leaves .. landed (benchmark comparison) and TODO-7380 (`cfg-simplify` without a PSIR version) landed; TODO-7381 is blocked on TODO-6862; TODO-6862 (backends from SSA) is split into TODO-7386..TODO-7393, TODO-7406 and TODO-7408..of which TODO-7386, TODO-7387 and TODO-7389 (`optcpp` and the other C++ emit kinds from SSA) landed and TODO-7388 (split into TODO-7409..) and  (split into TODO-7411 and ) are ready, of which TODO-7411 landed. Overlapping pre-existing items remain on their original tracks (TODO-6411 landed): TODO-6051, TODO-6059, TODO-5976.
- Repository architecture moonshot (`parallel_track: repo-architecture`): Phase 0 hygiene (`TODO-6870` landed), Phase 1 domain decoupling and docs/scripts organization (`TODO-6871` in Ready Now; `TODO-6872` landed; `TODO-6873` landed; `TODO-7334` moves `failing_tests.md`, deferred), Phase 2 automated test-shard registration (`TODO-6874` landed), Phase 3 public/private header firewall and unified `compiler/` + `runtime/` topology (`TODO-6875` landed, `TODO-6876` landed, `TODO-6877` full-DAG `architecture.toml` firewall landed; its exceptions are removed by `TODO-7301`..`TODO-7308` and `TODO-7309` made every target match its component through its children `TODO-7314`..`TODO-7319`, landed), and Phase 4 megadir decomposition (`TODO-6878` `sema` landed; `TODO-6879` `ir_lowerer` landed).
- IDE slices 5 to 12 of docs/architecture/AiWorkflowPlan.md, section 9 (filed 2026-12-09; each leaf is `blocked` on its predecessor, in slice order): slice 5 TODO-7120 (canonical hashes, in Ready Now), TODO-7121 (lens selector and structure lens), TODO-7122 (project metadata), TODO-7123 (Reviewed mark, stale summaries); slice 6 TODO-7124 (purity in the outline), TODO-7125 (purity lens), TODO-7126 (`[pure]`); slice 7 TODO-7127 (change classes), TODO-7128 (change lens); slice 8 TODO-7129 (`--dump-definition`), TODO-7130 (lowered pane); slice 9 TODO-7131 and TODO-7132 (raise lint), TODO-7133 (level lens, fix all); slice 10 TODO-7134 (`[test]`), TODO-7135 (coverage counts), TODO-7136 (coverage lens); slice 11 TODO-7137 (`ensure`), TODO-7138 (trust lens), TODO-7139 (review queue); slice 12 TODO-7140 (formatter), TODO-7141 (format diagnostics, editor action). Slice 13 has no leaves. Decisions needed: TODO-7123 (who computes `stale`), TODO-7126 (namespace transforms), TODO-7128 (the base besides the last commit), TODO-7137 (a contract change is breaking), TODO-7140 (comments)
- HSK 1 tutor — text/non-audio quality first (`parallel_track: hsk1-tutor`, before AI audio and video): content & curriculum depth (`TODO-6950`, `TODO-6951` multi-turn roleplay for 15 tasks; `TODO-6952` imageFillers/templates/difficulty-4/item leaks; `TODO-6953` pragmatics & confusables; `TODO-6964` real-world reading artifacts; `TODO-6965` 246 recognition characters & component drills; `TODO-6966` assessment SC3/SC4, early-group bands & Level 5 rubric check), interactive text UX (`TODO-6954` stroke tracing; `TODO-6955` interactive pinyin chart; `TODO-6956` first-visit onboarding; `TODO-6957` tutor rhythm/Close/shortcuts/IME; `TODO-6958` story reader popover & multi-question feedback; `TODO-6959` `/words` & `/progress` redesign; `TODO-6967` passwordless cross-device sync code). Deferred until text is nailed / native review: `TODO-6438`, `TODO-6446`, `TODO-6563`, `TODO-6716`, `TODO-6888`, `TODO-6612`.

### Execution Queue

Run `ready` leaves in the order listed under Immediate Next 10: the leaves that fix leaks and lifecycle (TODO-5853) first. Ready outside Ready Now (the cap is eight): TODO-6019 (a person measures startup), TODO-6198 (a `Slice` built over any pointer), TODO-6234 (the inline report), TODO-6238 (the native UI contract test), TODO-6239 (shortcut parsing); the Wasm leaf found by the Wasm matrix config that is still ready: TODO-6141 (the heap; TODO-6124 tracks it) and TODO-6320 (the first of the three Wasm concurrency leaves of TODO-6128; TODO-6321 atomics and TODO-6322 locks and channels follow it). Decided 2026-11-20 by the owner; each block carries its `decision:` line. Lanes are independent except where a leaf names `blocked_on`; `Ready Now` is capped at eight.

Multithreading (docs/architecture/MultithreadingPrototype.md, Threads For Real), after the startup lane (TODO-5772 is done); not above them in Ready Now or Immediate Next 10. In this order (TODO-5792 and TODO-5835, VM tasks and their lowering, are done, and so are TODO-5793, byte-region checks without a map search, TODO-5794, `optexe` per-thread heap arenas, TODO-5795, `optexe` threads for `[spawn]`, `Atomic<i32>` and `Atomic<i64>` in `/std/sync`, TODO-5797, `Mutex<T>` with `locked(body)`, TODO-5846, `optexe` faults when every task waits, TODO-5798, bounded `Channel<T>`, TODO-5656, the atomic `SharedString` owner count, TODO-5802, `serveWorkers`, and TODO-5803, the apps on workers, measured, and the `SharedString` count inside the text block, are done): arm64 native is done: TODO-5799 (pthreads; TODO-5942, TODO-5943), TODO-5800 (per-thread heaps) and TODO-5801 (atomics, `Mutex`, `Channel`; TODO-5950, TODO-5951). TODO-5799 is done, and TODO-5893 (an unused `/std/tuple/*` import is reported as an unknown import path) is done too, and TODO-5894 (tuple destructuring and the destructured multi-wait inside a nested block are expanded; TODO-5849, each destructured multi-wait binding has its own result type, is done) is done too, and TODO-5847 (spawned calls with builtin `map<K, V>` or owned sum parameters or results run as tasks, done with TODO-5994, `wait(t).count()` of a stdlib `Vector` result waits twice, is done; TODO-5992, builtin `vector<T>` parameters and results, TODO-5993, the stdlib `Vector` and `Map` structs, TODO-5845, the same for `String`, struct and closure values, and TODO-5895, `copy` and `move` scalars and structs, are done) (TODO-5807, destructured multi-wait, TODO-5790, sendable spawn arguments, and TODO-5791, every `Function` sendable by construction, and TODO-5848, `return(wait(t))` of a `String` task result, are done). TODO-5804 (read-only handlers with `app.view` under `RwLock`, with the compile error for a view that writes its state) is done; TODO-5806 (sessions) is done; TODO-5805 (keep-alive) is done; TODO-5854 (a `Mutex` or `Atomic` handle keeps a copy of its first value; the unstored `ctor_only` field, on the construction-only field rule of TODO-5853) is done. Found with `Mutex` (TODO-5852, `wait(a, b)` of two `Task<void>`, is done) in the closures lane: TODO-5934 (a `Reference`-returning call read as a value yields its referent, found with TODO-5850), TODO-5850 (a `Reference`-returning call as a closure argument) and TODO-5851 (a `[ref]` closure written in a generic call) are done. Found with `Channel` and ready, in the Result and control flow lane: TODO-5855 (a method call on a `pick` payload of struct type), TODO-5856 (`pick` on a call result frees an owning payload), TODO-5857 (a `vector<T>` payload reads its count in a `pick` arm), TODO-5858 (`some<Vector<i32>>` of a fresh vector frees it), TODO-5859 (a `pick` expression yields a vector), TODO-5860 (moving a payload binding does not poison a later binding of the same name), TODO-5866 (a closure captures a `pick` payload binding), TODO-5877 (a field an arm of a `pick` expression yields is copied), TODO-5879 (a `pick` expression's result owns a value of its own), TODO-5880 (a payload moved out of a sum local leaves the local moved-from, and a payload of a borrowed sum cannot be moved or returned), TODO-5873 (a sum temporary passed as an argument is destroyed after the call), TODO-5874 (assigning to a `mut` sum local destroys the payload it held), TODO-5883 (assigning to a `mut` builtin vector local destroys what it held and copies a place), TODO-5876 (`return(pick(...))` of a vector and assignment from a `pick` expression), TODO-5875 (`count()` on a local declared `Vector<T>` lowers), TODO-5878 (a `[move name]` lambda capture compiles), TODO-5884 (assignment to a `mut` vector parameter and to an inferred vector-of-struct local keeps one owner), TODO-5882 (a vector of sums destroys the payloads of its elements), TODO-5885 (a vector temporary that is only read is destroyed), TODO-5889 (`a = move(b)` of a vector local takes the vector over), TODO-5890 (the arms of an assigned `pick` may open on the next line), TODO-5881 (a call takes a call to the same definition as its argument on the VM), TODO-5888 (an element of a vector temporary read as a struct or a `String`) and TODO-5887 (`remove_at` and `remove_swap` compile on a vector of sums) are done, and found with them: TODO-5886 (`push` on a local declared `Vector<T>` resolves) is done, and TODO-5978 (a `Vector<String>` leaks what `pop` and `clear` remove and faults after `remove_at`; its element reads by `at` and `[]`) is done, and found with it: TODO-5991 (a field read of a struct a call returns leaves the temporary's copy undestroyed) is done; TODO-5891 (a returned vector field or vector element of a local is a copy) and TODO-5892 (a block expression whose value is an owning local hands it over once) are done. Found with `serveWorkers` (TODO-5865, a `Function` local given positionally to a brace constructor, TODO-5864, a lambda in a generic definition naming its type parameters, and TODO-5935, a lambda parameter naming a struct of its namespace, are done): TODO-5862 (`serveWorkers` on the VM over a scripted net, done), and ready: TODO-5866 (a closure captures a `pick` payload binding). Found measuring the apps on workers (TODO-5803, done): TODO-5867 (a string heap that alternates between block sizes keeps its chunks) and TODO-5869 (1 worker as fast as `serve`; the 32 KB form reached 2.41x with 4 workers, not 2.5x) are done; TODO-5940 (a load generator that costs less per connection than the servers it measures, done: compiled, 1.4 us of user CPU per request, and the kernel's loopback setup is the ceiling; TODO-5871 found every server held to about 14,600 new connections a second by the generator and the kernel's loopback setup, which caps the form with 4 workers at 2.41x); TODO-5871 (that measurement), TODO-5872 (a byte of another thread's block is checked on a slow path, so the worker parses from a copy) and TODO-5870 (a VM program that uses tasks runs its string code on the fast kernel) are done; and in the Result and control flow lane TODO-5868 (a definition's `on_error` handler flows into nested blocks and a block-level `on_error` overrides it, so `serve(app)?` compiles in an `if` block of `main`) and TODO-5936 (a diagnostic in `main` of a program that imports `/std/http/server` reported a stdlib position, found with it) are done.

VM threads (docs/architecture/MultithreadingPrototype.md, VM Threads), after the startup lane: the VM gets a threads mode next to its deterministic scheduler. TODO-5896 (`--vm-threads`, a thread and a heap arena per task) and TODO-5897 (Atomic, Mutex and Channel on real primitives, with the deadlock fault) and TODO-5898 (reentrant and main-thread-only host functions) and TODO-5899 (`RunOptions::threads`, fault and cancel through the embed API) and TODO-5900 (the concurrent corpus repeated under `--vm-threads` and under ThreadSanitizer) and TODO-5901 (`--vm-record-sync` and `--vm-replay-sync`, the synchronization order of a threaded run replayed on the deterministic scheduler) landed; TODO-5904 (threads by default) is closed: the default stays the deterministic scheduler; TODO-6075 (a host call yields on it) is closed: it does not, a poller with workers needs `--vm-threads` with `Reentrant` host functions (docs/spec/vm-design.md, Tasks); TODO-5902 (each task on the fast kernel) landed. TODO-5903 (debug sessions run programs with tasks, the first prerequisite of docs/architecture/VmInspectorPlan.md) landed.

Build system (docs/architecture/BuildSystemPlan.md), after the startup lane: TODO-5906 (directory listing and file metadata, `/std/dir`) and TODO-5915 (incremental builds) landed. TODO-5907 (glob, `/std/glob`) and TODO-6009 (a changed glob listing re-runs a step) and TODO-5918 (staged builds, `Graph.run` and the `build_run` effect) landed; TODO-5916 (subprojects, `b.subproject`) and TODO-5917 (options, `b.option`) landed; TODO-5920 (PrimeScroll builds with `make.prime`) landed; TODO-5919 (function steps, `b.step`) landed; ready: TODO-6019 (person measures startup); and the modules and libraries lane, which splits static libraries (docs/architecture/ModulesAndLibrariesPlan.md): TODO-5922 (`primevm --link` merges two IR modules) landed; TODO-6031 (lowering marks string literal pushes, so a library's strings always relocate) landed; TODO-5923 (`--emit=interface`) landed; TODO-5924 (`--emit=lib`) landed; TODO-5925 (`--library` and the link in the pipeline) landed; TODO-5926 (generics and lifecycle helpers cross the library boundary) landed; TODO-5927 (namespace ownership) landed; TODO-5928 (`--emit-uses`) landed; TODO-5929 (symbol-level rebuilds) landed; TODO-5930 (the graph builds libraries and links them) landed; archived as low-value TODO-5931 (the stdlib as a library: measured slower, see docs/roadmap/todo_finished.md), TODO-6097 (roots below `/std`, so several stdlib libraries link and an owned module is not spliced from the stdlib source; measured 17.8 percent on three modules, numbers in docs/roadmap/todo_log.md) landed, TODO-6093 (the compiler build id is the linker UUID, with the full hash as the fallback; 5M instructions of a linked library over an empty `main`, numbers in docs/roadmap/todo_log.md) landed, TODO-6123 (the build command and the script cache key read the compiler build id instead of hashing `primec`: 145.5M to 60.7M instructions of an up-to-date `primec build`, numbers in docs/roadmap/todo_log.md) landed (the stdlib as a library was measured again after TODO-6092 and stays archived); deferred TODO-5932 (libraries that carry back-end code), TODO-5933 (the embed API loads a library), TODO-6032 (public functions of any shape in a library).

Code reuse (docs/architecture/CodeReusePlan.md, section 17 for how to work it): these leaves are `ready` outside `Ready Now` because they are worked by their own pair of agents under rule 18. Start with TODO-5959 (delete the AST C++ and GLSL emitters) and TODO-5960 (one implementation of the execution and definition intra-body diagnostics), which touch different files. Then, as each lands: TODO-5961 (one type-text parser, after TODO-5959), TODO-5962 (one builtin-name classifier, after TODO-5961), TODO-5964 (semantics key-value predicates, after TODO-5960), TODO-5966 (binding validation as rules, not phases) then TODO-5967 and TODO-5968 (the same for template rewrites and call validation). Independent and ready at any time: TODO-5963 (lowerer collection spellings), TODO-5965 (reflection AST builders), TODO-5969 (table-driven float math lowering), TODO-5970 and TODO-5971 (semantic-product fact plumbing), TODO-5972 (lowerer helpers copied per unit), TODO-5974 (shared string, hash, JSON and C-literal helpers), TODO-5975 (opcode categories in the opcode table). Each block's `notes` names the leaves it must not run alongside. TODO-5976 (parsed types in the semantic product) and TODO-7296 (the type-text splits it left) are finished.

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

- [ ] TODO-6365: `ps_ui_open_panel` shows a real panel in a snapshot run that gives no answer
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Native UI test hygiene (docs/architecture/NativeUiPlan.md section 9)
  - parallel_track: ui-panel-snapshot
  - scope: `ps_ui_save_panel` and `ps_ui_open_folder_panel` cancel at once in a snapshot run (`PRIMESTRUCT_UI_SNAPSHOT`) unless an environment variable answers them, but `ps_ui_open_panel` in `runtime/ui/src/appkit/NativeUiAppKit.mm` runs a real `NSOpenPanel` when `PRIMESTRUCT_UI_OPEN_PANEL` is unset, so a driver whose program reaches File > Open without the variable opens a modal panel and waits for a person. Make it cancel in a snapshot run, as the other two do.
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
  - scope: Measured by TODO-6385 (native editor, `sample.loaded.app` against `sample.after_picture.app`): the picture adds 23 MB for the empty editor and 31 to 35 MB with a preview, so every `/usr/bin/time -l` peak of a snapshot run (and every number earlier in this lane, 44 MB for the empty editor against 22.6 MB in use) is mostly the picture: the 1760 by 1024 bitmap (6.9 MB CGIMAGE), a second 6.9 MB buffer for the PNG encoding and untagged encoder memory. `captureSnapshot` (runtime/ui/src/appkit/NativeUiAppKit.mm) could render into a smaller transient (a tile at a time into the PNG destination, or one bitmap handed to the encoder without a copy) so the peak of a snapshot run is close to the app's real footprint. Test-only memory, no effect on a person's editor; it makes the peak numbers of the lane, and of every AppKit test run, honest.
  - repro: `PRIMESTRUCT_UI_SNAPSHOT=<png> PRIMESTRUCT_UI_MEMORY_REPORT=<txt>` on a natively bundled editor: `sample.after_picture.app` minus `sample.loaded.app`.
  - acceptance:
    - the difference between those two samples is under 10 MB for the empty editor, recorded in docs/roadmap/todo_log.md with the before numbers
    - the snapshot picture is byte-identical to before for the existing screenshot tests
    - full release gate green
  - stop_rule: the memory the picture's capture and encoding use; no change to what is drawn.
- [ ] TODO-6396: A display click or resize on the AppKit backend names the window of the last display made
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Development mode (docs/architecture/AiWorkflowPlan.md section 4)
  - parallel_track: dev-box-view
  - scope: Found with TODO-6388: `ps_ui_display_create` in `NativeUiAppKit.mm` sets the one global click sink with a lambda that captures the window of that call, so with two windows that have a display every `display_click` carries the window of the display made last (`ps_ui_event_window()`); the headless backend reports the display's own window. Give the sink the display's window (the resize sink already does) instead of a captured one.
  - acceptance:
    - `tree_probe` fixture: with two windows that each have a display, a click on a box of the first reports the first window in `ps_ui_event_window()`
    - full release gate green
  - stop_rule: the window of the click event; no new ABI call.
  - repro: open two document windows of a project in the editor (or the probe with two windows), click a box in the first window's box view; the event's window is the second window.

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

- [ ] TODO-7353: Read method-call targets from HIR and delete `IrLowererSetupTypeMethodCallResolution*`
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7525
  - children: TODO-7520 (rewrites keep node ids), TODO-7521..TODO-7524 (readers by directory), TODO-7525 (delete the files). This leaf closes with TODO-7525.
  - created_at: 2026-12-11
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: `compiler/ir/lowerer/inference/IrLowererSetupTypeMethodCallResolution.cpp` and `IrLowererSetupTypeMethodCallResolutionFileLocal.h`: the definition a method call resolves to is `HirCallExpr::calleeDefId`, not a receiver-type string search over the definition map. Method: for each fact the family derives from the AST, read it from the `HirModule` (through the index of TODO-7351) instead; if HIR lacks a fact the helper needs, add the field to `Hir.h`/`HirLowerer.cpp` in this leaf's first commit; check the HIR answer against the AST answer over the whole suite with a temporary dual-computation counter before the AST path is deleted; then delete the AST path, and the file when it is empty.
  - acceptance:
    - no function of the named files is left in `compiler/ir/lowerer/` and the files are deleted (or, where a function is still used by another family, it moves to that family's file with a note in this block)
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical before and after
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted
    - `./scripts/compile.sh --release` green
  - stop_rule: this family's files only; another family's helper that still needs the AST stays for its own leaf.

- [~] TODO-7354: Read binding types from HIR and delete `IrLowererBindingTypeHelpers*`
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7509
  - claimed_by: lang-a (worktree-agent-a3b25ddc3ed640ad1), 2026-12-12
  - created_at: 2026-12-11
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - children: TODO-7505 (done: HIR binding facts, the adapters read the HIR local), TODO-7506..TODO-7508 (disagreement classes of the counter), TODO-7509 (the AST fallbacks and the rest of the files)
  - depends_on: TODO-6859
  - scope: `compiler/ir/lowerer/bindings/IrLowererBindingTypeHelpers.cpp`, `IrLowererBindingTypeHelpers.h` and `IrLowererBindingTypeHelpersFileLocal.h`: the type of a binding is `HirLocalDecl::typeId`, not the text of its transforms parsed again. Method: for each fact the family derives from the AST, read it from the `HirModule` (through the index of TODO-7351) instead; if HIR lacks a fact the helper needs, add the field to `Hir.h`/`HirLowerer.cpp` in this leaf's first commit; check the HIR answer against the AST answer over the whole suite with a temporary dual-computation counter before the AST path is deleted; then delete the AST path, and the file when it is empty.
  - acceptance:
    - no function of the named files is left in `compiler/ir/lowerer/` and the files are deleted (or, where a function is still used by another family, it moves to that family's file with a note in this block)
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical before and after
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted
    - `./scripts/compile.sh --release` green
  - stop_rule: this family's files only; another family's helper that still needs the AST stays for its own leaf.

- [ ] TODO-7506: A binding typed `/Buffer` is a Buffer in the AST and a plain value in the HIR
  - owner: ai
  - status: ready
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7354
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: In the full release suite eight binding probes of `makeBindingTypeAdapters().bindingKind` answer Buffer from the AST and Value from `bindingKindOfHirType` for a HIR local whose type text is `/Buffer` (the type with its template arguments gone). Find which bindings these are (probe: print the binding name and scope when the HIR type is `/Buffer`), decide which answer is right and make the HIR type or `bindingKindOfHirType` give it. Since TODO-7505 the lowerer uses the HIR answer.
  - acceptance:
    - a unit test pins the decided kind of a binding whose HIR type is `/Buffer`
    - the probe shows none of this class
  - stop_rule: these bindings only.

- [ ] TODO-7507: A binding the semantic product has no fact for is a Value in the AST and a Vector in the HIR
  - owner: ai
  - status: ready
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7354
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: Six binding probes of `bindingKind` in the full release suite answer Value from the AST and Vector from the HIR local of type `vector<i32>`: the AST finds no binding fact and falls back to Value. Find the bindings, decide whether the missing fact or the HIR is right, and fix the one that is wrong. Since TODO-7505 the lowerer uses the HIR answer.
  - acceptance:
    - a unit test or a compile-run test covers the binding
    - the probe shows none of this class
  - stop_rule: these bindings only.

- [ ] TODO-7508: The struct path of a `Pointer<uninitialized<soa<...>>>` binding differs between the semantic product and the HIR
  - owner: ai
  - status: ready
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7354
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: One probe of `setReferenceArrayInfo` in the full release suite gives `/std/collections/soa/SoaVector__tfc1e251518ef318d` from the collection specialization fact and `/std/collections/soa/SoaVector__tdd6edf08e597bb3d` from `setReferenceTargetInfoOfHirType` for the HIR type `Pointer<uninitialized<soa</Particle>>>`: the element spelling the published path is built from differs from the HIR type text. Find the test (probe: print the scope path), find the spelling the published path uses, and make the HIR rule build the same specialized path. Since TODO-7505 the lowerer uses the HIR answer.
  - acceptance:
    - a unit test pins the struct path of a pointer to an uninitialized `soa` slot
    - the probe shows none of this class
  - stop_rule: this binding shape only.

- [ ] TODO-7509: Delete the rest of `IrLowererBindingTypeHelpers*`: transform fallbacks, coverage validators, `hasExplicitBindingTypeTransform`
  - owner: ai
  - status: ready
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7354
  - parallel_track: gemini-audit
  - depends_on: TODO-7505
  - scope: What TODO-7354 leaves after TODO-7505: `bindingKindFromTransforms`, `bindingValueKindFromTransforms`, `setReferenceArrayInfoFromTransforms`, `isStringBindingType`, `isFileErrorBindingType` (the AST answer of a binding the HIR has no local for: 126 probes of the release suite have a semantic node id but no HIR local, about 500,000 are built by the lowerer and carry none), the `validateSemanticProduct*Coverage` functions, `builtinMapReturnTypeText` and `hasExplicitBindingTypeTransform` (the source spelling of a binding, which the HIR does not record: add a flag to `HirLocalDecl` or keep it). Give the temporaries and the lowerer-built bindings an HIR local or a type, then delete the semantic-product binding-fact and collection-specialization classifiers that TODO-7505 left as the fallback of a binding with no HIR local (`bindingKindFromTypeText`, `bindingValueKindFromTypeText`, `isStringBindingTypeText`, `isFileErrorBindingTypeText`, `setReferenceArrayInfoFromTypeText` and the three `...FromCollectionSpecialization` functions in `IrLowererBindingTypeHelpersFileLocal.h`), together with the unit tests that build bindings from hand-made facts and no HIR (in `test_ir_pipeline_validation_ir_lowerer_uninitialized_type_helpers_build_storage_resolver_from_definition_field_ind.cpp` and `..._runtime_error_helpers_emit_fileerror_why_call_paths.cpp`), each replaced by a test of the HIR path first. Then delete the transform fallbacks and move what is left to the family that uses it.
  - acceptance:
    - no binding fallback reads `Expr::transforms()` for a type
    - the six `examples/apps` are byte-identical before and after
    - `./scripts/compile.sh --release` green
  - stop_rule: the helpers named here; the callers' own use of transforms stays for their leaves.

- [ ] TODO-7355: Read inferred expression kinds from HIR and delete `IrLowererLowerInferenceFallbackSetup.cpp`
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7527
  - children: TODO-7526 (call fallback), TODO-7527 (the other fallbacks, then delete the file). This leaf closes with TODO-7527.
  - created_at: 2026-12-11
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: `compiler/ir/lowerer/inference/IrLowererLowerInferenceFallbackSetup.cpp`: the call fallbacks of the expression-kind inference (collection access value kinds, field-access collection info) read `HirExpr::typeId` and `HirFieldAccessExpr`. Method: for each fact the family derives from the AST, read it from the `HirModule` (through the index of TODO-7351) instead; if HIR lacks a fact the helper needs, add the field to `Hir.h`/`HirLowerer.cpp` in this leaf's first commit; check the HIR answer against the AST answer over the whole suite with a temporary dual-computation counter before the AST path is deleted; then delete the AST path, and the file when it is empty.
  - acceptance:
    - no function of the named files is left in `compiler/ir/lowerer/` and the files are deleted (or, where a function is still used by another family, it moves to that family's file with a note in this block)
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical before and after
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted
    - `./scripts/compile.sh --release` green
  - stop_rule: this family's files only; another family's helper that still needs the AST stays for its own leaf.

- [~] TODO-7520: Calls the lowerer rewrites keep the node id of the call they replace, and the calls with no HIR expression are counted
  - owner: ai
  - status: ready
  - claimed_by: lang-b (worktree-agent-a9dcefd418ced9f54), 2026-12-12
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: The method-call resolution of TODO-7353 can read `HirCallExpr::calleeDefId` only for a call the HIR has. The rewrites that replace one call by another (`emit/IrLowererLowerEmitExprTailDispatchHelpers.cpp` `rewrittenExpr`, the collection rewrites of `access/` and `inline/`, `IrLowererCountAccessCalls.cpp`, `IrLowererInlineCallDispatcher.cpp`) copy or rebuild an `Expr` with `semanticNodeId = 0`; the HIR has no expression for them, so the three setups answered them from the AST until TODO-7470. Method: a temporary counter at `resolveMethodCallDefinition` (not committed) lists, over the whole release suite, each call that reaches it with no HIR expression, grouped by the site that built it; each rewrite then keeps the node id of the call it replaces (the HIR type and callee of the original are the answer of the rewritten call), and a call the lowerer invents from nothing (string equality, contract operands) is answered by its site, as TODO-7470 did.
  - acceptance:
    - the counter lists no call without a HIR expression at `resolveMethodCallDefinition` over the whole release suite, except calls built by a site named in the commit body
    - a unit test per rewrite site pins that the rewritten call has the node id of the original
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical to a `primec` built from `origin/master` right before the commit
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted (counter, not committed)
    - `./scripts/compile.sh --release` green
  - stop_rule: the node ids of the rewrites and the counter only; no reader changes in this leaf.

- [ ] TODO-7521: The inference setups read method-call targets from HIR
  - owner: ai
  - status: blocked
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-7520
  - scope: The readers of `resolveMethodCallDefinition` in `compiler/ir/lowerer/inference/` (`IrLowererLowerInference*Setup.cpp`, `IrLowererSetupInferenceHelpers.cpp`, `IrLowererReturnInferenceHelpers.cpp`: `rg -l resolveMethodCallDefinition compiler/ir/lowerer/inference`, 9 files) read the callee of a method call from `HirCallExpr::calleeDefId` through `HirIndex`, mapped back to the `Definition` by path, instead of the receiver-type string search.
  - acceptance:
    - no file of `compiler/ir/lowerer/inference/` calls `resolveMethodCallDefinition` or `resolveMethodCallDefinitionFromExpr`
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical to a `primec` built from `origin/master` right before the commit
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted (counter, not committed)
    - `./scripts/compile.sh --release` green
  - stop_rule: the inference directory only; the other directories keep the AST resolver for their own leaves.

- [ ] TODO-7522: The access and call helpers read method-call targets from HIR
  - owner: ai
  - status: blocked
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-7520
  - scope: The readers of `resolveMethodCallDefinition` in `compiler/ir/lowerer/access/` and `compiler/ir/lowerer/calls/` (12 files) read `HirCallExpr::calleeDefId`.
  - acceptance:
    - no file of `compiler/ir/lowerer/access/` or `compiler/ir/lowerer/calls/` calls `resolveMethodCallDefinition`
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical to a `primec` built from `origin/master` right before the commit
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted (counter, not committed)
    - `./scripts/compile.sh --release` green
  - stop_rule: access/ and calls/ only.

- [ ] TODO-7523: The statement, flow and binding emitters read method-call targets from HIR
  - owner: ai
  - status: blocked
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-7520
  - scope: The readers of `resolveMethodCallDefinition` in `compiler/ir/lowerer/statements/`, `compiler/ir/lowerer/flow/` and `compiler/ir/lowerer/bindings/` (25 files) read `HirCallExpr::calleeDefId`. `bindings/IrLowererBindingTypeHelpers*` belongs to TODO-7354 (lang-a): leave those two files to it.
  - acceptance:
    - no file of `compiler/ir/lowerer/statements/` or `compiler/ir/lowerer/flow/` calls `resolveMethodCallDefinition`
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical to a `primec` built from `origin/master` right before the commit
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted (counter, not committed)
    - `./scripts/compile.sh --release` green
  - stop_rule: statements/, flow/ and the bindings readers outside `IrLowererBindingTypeHelpers*`.

- [ ] TODO-7524: The inline, emit, pipeline, result and struct lowering read method-call targets from HIR
  - owner: ai
  - status: blocked
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-7520
  - scope: The readers of `resolveMethodCallDefinition` in `compiler/ir/lowerer/inline/`, `compiler/ir/lowerer/emit/`, `compiler/ir/lowerer/pipeline/`, `compiler/ir/lowerer/results/` and `compiler/ir/lowerer/structs/` (29 files) read `HirCallExpr::calleeDefId`; the callback that the pipeline hands to the stages (`LowerInferenceSetupBootstrapState::resolveMethodCallDefinition`) is then unused and removed.
  - acceptance:
    - `rg resolveMethodCallDefinition compiler/ir/lowerer/` prints nothing outside `inference/IrLowererSetupTypeMethodCallResolution*`
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical to a `primec` built from `origin/master` right before the commit
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted (counter, not committed)
    - `./scripts/compile.sh --release` green
  - stop_rule: these five directories only.

- [ ] TODO-7525: Delete `IrLowererSetupTypeMethodCallResolution*`
  - owner: ai
  - status: blocked
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-7521, TODO-7522, TODO-7523, TODO-7524
  - scope: With no reader left (TODO-7521..TODO-7524), `inference/IrLowererSetupTypeMethodCallResolution.cpp`, its file-local header, `IrLowererSetupTypeMethodTargetHelpers.cpp` and `IrLowererSetupTypeReceiverTargetHelpers.*` are deleted with the unit tests that only call them (each named in the commit body with the HIR-path test that replaces it); `resolveReturnInfoKindForPath` goes with them.
  - acceptance:
    - none of the named files exists
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical to a `primec` built from `origin/master` right before the commit
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted (counter, not committed)
    - `./scripts/compile.sh --release` green
  - stop_rule: the family files only.

- [ ] TODO-7526: The call fallback of the expression-kind inference reads collection access kinds from HIR
  - owner: ai
  - status: ready
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: `compiler/ir/lowerer/inference/IrLowererLowerInferenceFallbackSetup.cpp` `runLowerInferenceExprKindCallFallbackSetup` (about 390 lines: collection access value kinds, field-access collection info) reads `HirExpr::typeId` and `HirFieldAccessExpr` of the call or field access; the dual counter compares the HIR kind with the AST kind per access shape first.
  - acceptance:
    - `runLowerInferenceExprKindCallFallbackSetup` holds no AST access-kind derivation
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical to a `primec` built from `origin/master` right before the commit
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted (counter, not committed)
    - `./scripts/compile.sh --release` green
  - stop_rule: the call fallback function only.

- [ ] TODO-7527: Delete `IrLowererLowerInferenceFallbackSetup.cpp`
  - owner: ai
  - status: blocked
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - depends_on: TODO-7526
  - scope: The operator, control-flow and pointer fallbacks (`runLowerInferenceExprKindCallOperatorFallbackSetup`, `...ControlFlowFallbackSetup`, `...PointerFallbackSetup`, about 270 lines) read the type of the operator, `if`/`match` and pointer expressions from `HirExpr::typeId`; with TODO-7526 done the file is empty and deleted.
  - acceptance:
    - `compiler/ir/lowerer/inference/IrLowererLowerInferenceFallbackSetup.cpp` does not exist
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical to a `primec` built from `origin/master` right before the commit
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted (counter, not committed)
    - `./scripts/compile.sh --release` green
  - stop_rule: the file named only.

- [~] TODO-7356: Read struct paths of uninitialized storage from HIR and delete `IrLowererUninitialized*` inference
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7518
  - claimed_by: lang-a (worktree-agent-a3b25ddc3ed640ad1), 2026-12-12
  - created_at: 2026-12-11
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-6859
  - parallel_track: gemini-audit
  - children: TODO-7515..TODO-7517 (disagreement classes of the counter), TODO-7518 (the fact-text path of the expression struct path). The call-target and definition-map inference of the same file stays for a later leaf once TODO-7518 lands.
  - depends_on: TODO-6859
  - scope: `compiler/ir/lowerer/inference/IrLowererUninitializedStructInference.cpp`, `compiler/ir/lowerer/bindings/IrLowererUninitializedTypeHelpers.{h,cpp}` and the setup builders they feed: the struct path of an expression is its HIR type (`HirStruct` by `DefId`), not `SemanticProgram` fact text trimmed and parsed again. Method: for each fact the family derives from the AST, read it from the `HirModule` (through the index of TODO-7351) instead; if HIR lacks a fact the helper needs, add the field to `Hir.h`/`HirLowerer.cpp` in this leaf's first commit; check the HIR answer against the AST answer over the whole suite with a temporary dual-computation counter before the AST path is deleted; then delete the AST path, and the file when it is empty.
  - acceptance:
    - no function of the named files is left in `compiler/ir/lowerer/` and the files are deleted (or, where a function is still used by another family, it moves to that family's file with a note in this block)
    - `--emit=optcpp`, `--emit=ir` and `--emit=optcpp --dump-stage ir_lowered` (timing lines removed) of the six `examples/apps` are byte-identical before and after
    - the dual-computation counter read zero mismatches over the whole release suite before the AST path was deleted
    - `./scripts/compile.sh --release` green
  - stop_rule: this family's files only; another family's helper that still needs the AST stays for its own leaf.

- [ ] TODO-7515: The lowerer derives a specialized vector struct path with another hash than the semantic product publishes
  - owner: ai
  - status: ready
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7356
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: In the full release suite 8,055 probes of `resolveSemanticExprStructPath` (IrLowererUninitializedStructInference.cpp) for a binding of type `vector</std/text/String>` get `/std/collections/vector/Vector__t4fe73f4b02468ba6` from the collection specialization fact and `/std/collections/vector/Vector__te9b2aed715171fb6` from `inferUninitializedTargetStructPath` of the HIR type text; 2,566 more for `vector</std/json/DocumentNode>`, 2,270 for `vector</std/build/Node>` and about 3,000 for other element types (the same for `map` and `soa` paths, and for `Reference` and `Pointer` of them). The lowerer's `specializedCollectionVectorRecordPathForElementType` and the semantic analysis disagree on the spelling of the element the hash is taken of (probably the leading slash of a struct path). Decide which spelling is the contract, make both agree and pin it with a test. Repro: a probe at `resolveSemanticExprStructPath` comparing the fact path with `inferUninitializedTargetStructPath(typeText of the HIR expr)`, run over `build-release` ctest.
  - acceptance:
    - one spelling of the element for the hash, used by the semantic analysis and the lowerer (unit test of a struct element and of a nested `vector<vector<T>>`)
    - the probe shows none of this class
  - stop_rule: the hash input of the specialized `vector`, `map` and `soa` paths.

- [ ] TODO-7516: A binding of type `Task<T>` has the struct path of `T` in the semantic product and none in the HIR
  - owner: ai
  - status: ready
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7356
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: 220 probes of `resolveSemanticExprStructPath` (140 `Task</std/text/String>`, 80 `Task</Reply>`) get the struct path of the task's result from the semantic-product fact (the code unwraps `Task<...>` for a name read by a multi-wait) and an empty path from the HIR type text. Give the HIR rule the same unwrapping, with a test.
  - acceptance:
    - a unit test of the HIR rule for a `Task<Struct>` name
    - the probe shows none of this class
  - stop_rule: the `Task<T>` wait case.

- [ ] TODO-7517: A binding whose type is already a specialized or plain struct path has an empty struct path in the AST and a path in the HIR
  - owner: ai
  - status: ready
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7356
  - parallel_track: gemini-audit
  - depends_on: TODO-6859
  - scope: About 1,400 probes (961 `/std/collections/map/MapValue__t...`, 372 `/std/collections/soa/SoaVector__t...`, 20 `/std/collections/vector/Vector__t...`, 16 `/File`, 13 `/Particle`) have a semantic fact with a struct-path type text for which the AST path returns the empty string and the HIR rule the path; and 715+400+311+126+33 probes of `map<i32, i32>`, `Reference<map<..>>` and `Pointer<uninitialized<map<..>>>` have the published `MapValue__t...` path from the fact and none from the HIR text. Decide the right answer for each and make the HIR rule agree. Repro: the probe of TODO-7515 over `build-release` ctest.
  - acceptance:
    - unit tests of the decided answers
    - the probe shows none of this class
  - stop_rule: these binding types.

- [ ] TODO-7518: Read the struct path of a fact-typed expression from its HIR type and delete the fact-text path of `resolveSemanticExprStructPath`
  - owner: ai
  - status: ready
  - created_at: 2026-12-12
  - phase: Gemini independent audit — typed HIR boundary (2026-12-06), children of TODO-7356
  - parallel_track: gemini-audit
  - depends_on: TODO-7517
  - scope: After TODO-7515, TODO-7516 and TODO-7517: `resolveSemanticExprStructPath` and `resolveSemanticTryValueStructPath` in `compiler/ir/lowerer/inference/IrLowererUninitializedStructInference.cpp` read the type of the expression's HIR node (`HirExpr::typeId`, or the `HirLocalDecl` of a binding) instead of the binding, local-auto, query and try fact text, with the AST path for an expression with no HIR node. The counter at this stage of the work: 2,163,208 probes agree, 19,093 disagree in the classes above, 337,060 expressions with no fact have an empty HIR path, 228 have a HIR path where the AST finds none, 1,035 have no HIR node.
  - acceptance:
    - the dual counter over the whole release suite is zero
    - the six `examples/apps` are byte-identical before and after
    - `./scripts/compile.sh --release` green
  - stop_rule: the two functions named here; the call-target and definition-map inference stay for the rest of TODO-7356.

- [ ] TODO-7357: `IrLowerer::lower` takes only the `HirModule`: drop `Program` and `SemanticProgram` inference inputs
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7353, TODO-7354, TODO-7355, TODO-7356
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

- [ ] TODO-7494: arm64 native names the lock holder with `pthread_self`, not `MRS TPIDRRO_EL0`
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7544
  - created_at: 2026-12-12
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7493
  - scope: Part of TODO-6867. The lock token is the thread pointer read with `MRS x0, TPIDRRO_EL0` and the low bits cleared (Darwin's user thread pointer register). Take it from the `pthread_self` import (an opaque non-null value, unique per live thread) so no machine code reads a Darwin register convention. Measure the lock fast path.
  - acceptance:
    - `MrsThreadPointer` and `AndClearLowBits` are gone; mutex and rwlock suites pass; the lock benchmark is not slower beyond noise (numbers in the commit)
  - stop_rule: the lock token only.
  - notes: held back 2026-12-12: the thread pointer is also the thread identity of the pooled heap's hot path (`emitHeapResolveState`, `ThreadHeap.h`), so replacing it in the lock routines alone removes no dependency and adds a library call to the uncontended lock. It is decided together with TODO-7495 (what the native heap becomes); then both go at once.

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

- [ ] TODO-7540: The native runtime sources and the arm64 blob generated from them are checked in
  - owner: ai
  - status: ready
  - created_at: 2026-12-13
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7493
  - scope: Part of TODO-7495 (decided 2026-12-13: the runtime is precompiled machine code the emitter copies into the executable). `compiler/backends/native/src/runtime/PrimeRt.c` (C with a C ABI, freestanding, no floating point registers) holds the heap routines of the arm64 slot allocator (alloc, free, realloc) over the allocator state of the data segment (`rt_state`, laid out by `PrimeRtLayout.h`, which the emitter checks its own constants against). `scripts/codegen/generate_native_runtime_blob.py` compiles it with clang for arm64 (position independent, `-ffixed-x12` to `-ffixed-x15` so a heap call keeps the registers the text templates hold across it) and writes `compiler/backends/native/src/NativeRuntimeBlobData.h`: the code words, the entry points and the relocations (branches to imported libSystem functions, the page of `rt_state`, strings of the blob). The generated header is checked in, not built by CMake: the build then needs no arm64 clang (an ELF or non-Apple host builds the same sources) and the bytes are reproducible; `scripts/checks/check_native_runtime_blob.py` (ctest `PrimeStruct_native_runtime_blob`) compares a digest of the sources and generator with the one the header records, so a stale blob fails. Nothing uses the blob yet.
  - acceptance:
    - the generator runs on an arm64 macOS host and rewrites the header byte for byte; the check fails after an edit of PrimeRt.c that is not regenerated
    - the generator rejects writable data, unknown relocations and data accesses other than `rt_state`
  - stop_rule: the sources, the generator, the generated header and the check; the emitter does not use it yet.

- [ ] TODO-7541: arm64 native embeds the runtime blob, and non-threaded heap calls go into it
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7540
  - created_at: 2026-12-13
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7540
  - scope: Part of TODO-7495. `emitHeapRuntime` copies the blob variant of the module (plain, or with the string heap counters when `textStats_`) into the code after the functions when the module is not threaded, resolves its relocations when the data segment's address is known (ADRP page and page offset of `rt_state`, of a string of the blob) and binds its imports (`mmap`, `munmap`, `write`, `_exit`) through stubs that save x12 to x15 and the link register around the libSystem call, and patches the BL sites of `HeapAlloc`, `HeapAllocBytes`, `HeapRealloc`, `HeapFree` and the text allocation to the blob's entry points (the register convention of the call sites is unchanged: x1 and x2 in for alloc, x0 for free, x0 and x1 for realloc; nothing else of the templates changes, so the pinned text-allocation words stay). The hand-written alloc, free and realloc bodies of `NativeEmitterInternalsArm64Heap.h` that only a non-threaded module used are deleted; a threaded module keeps them until TODO-7542. Separate from a commit that only adds the mechanism because a blob nothing calls is untested code. Budget: the run time of each `benchmarks/*.prime` program built with `--emit=native` stays within 5% of the value before the commit (or inside the run-to-run noise measured the same way), the binary size grows by at most the embedded blob minus the hand-written code the commit deletes, and the native compile time of the bench programs stays within 3%; the numbers go in the commit message.
  - acceptance:
    - the heap, text, arena and thread suites and the native compile-run suites pass; a double free and a realloc of a free block still print their text and exit 3; `--emit=native` still writes one file with no link step
    - benchmark run time, binary size and compile time before and after, with numbers, inside the budget
  - stop_rule: non-threaded modules, plain and textStats variants; threaded modules are TODO-7542.

- [ ] TODO-7542: The threaded arm64 heap (per-thread states, remote frees, the state pool) runs in the runtime blob
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7541
  - created_at: 2026-12-13
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7541
  - scope: Part of TODO-7495. The runtime blob gets the threaded variants: the per-thread allocator state lookup (the thread's identity through the `pthread_self` import and the `pthread_getspecific` key, so no Darwin thread pointer register is read), the chunk alignment and owner word, the remote-free list (compare-and-swap push, exchange and drain), the state pool with its lock, and the thread start and end hooks the task routines call. Deletes `NativeEmitterInternalsArm64ThreadHeap.h` and the threaded branches of the heap routines. Budget: the run time of each `benchmarks/*.prime` program built with `--emit=native` stays within 5% of the value before the commit (or inside the run-to-run noise measured the same way), the binary size grows by at most the embedded blob minus the hand-written code the commit deletes, and the native compile time of the bench programs stays within 3%; the numbers go in the commit message.
  - acceptance:
    - the thread, task, channel and heap-on-threads suites pass; the thread benchmarks are inside the budget (the thread identity is a library call now: measure it)
  - stop_rule: the threaded heap states only; text and sync are separate leaves.

- [ ] TODO-7543: The arm64 text routines (block sizes, limit, statistics, arenas) run in the runtime blob
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7542
  - created_at: 2026-12-13
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7542
  - scope: Part of TODO-7495. `emitTextAlloc`, the text copy and argument helpers and the string arenas (`NativeEmitterInternalsArm64Arena.h`, `NativeEmitterInternalsArm64Core.h` text parts, `NativeEmitterInternalsArm64Host.h`) become calls into the blob, with the VM's block-size classes shared from one table. The test that pins the words of `emitTextAlloc` (`arm64TextAllocWords`) is re-stated only with a user decision: if this leaf needs it, stop and report. Budget: the run time of each `benchmarks/*.prime` program built with `--emit=native` stays within 5% of the value before the commit (or inside the run-to-run noise measured the same way), the binary size grows by at most the embedded blob minus the hand-written code the commit deletes, and the native compile time of the bench programs stays within 3%; the numbers go in the commit message.
  - acceptance:
    - string, arena and text-statistics suites pass; text benchmarks inside the budget
  - stop_rule: text allocation, size classes, limit, statistics and arenas.

- [ ] TODO-7544: The arm64 lock and condition routines run in the runtime blob
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7542
  - created_at: 2026-12-13
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7542
  - scope: Part of TODO-7495. The mutex, rwlock and condition routines of `NativeEmitterInternalsArm64Sync.h` (a futex-free wait state over `pthread_mutex_t` and `pthread_cond_t` calls) become C in the blob, which creates and uses the pthread objects through imports with no hardcoded Darwin struct signatures in machine code. Budget: the run time of each `benchmarks/*.prime` program built with `--emit=native` stays within 5% of the value before the commit (or inside the run-to-run noise measured the same way), the binary size grows by at most the embedded blob minus the hand-written code the commit deletes, and the native compile time of the bench programs stays within 3%; the numbers go in the commit message.
  - acceptance:
    - the mutex, rwlock, condition and channel suites pass; the lock benchmark is inside the budget
  - stop_rule: the sync routines only.

- [ ] TODO-7545: The hand-assembled arm64 allocator and its encodings are deleted
  - owner: ai
  - status: blocked
  - blocked_on: TODO-7544
  - created_at: 2026-12-13
  - phase: Gemini independent audit - backend & runtime unification (2026-12-06)
  - parallel_track: gemini-audit
  - depends_on: TODO-7544
  - scope: Part of TODO-7495. What the cutover leaves unused is removed: `NativeEmitterInternalsArm64Heap.h` bodies, `ThreadHeap.h`, the hand-written parts of `Sync.h`, the heap encodings (`arm64_heap`, the Darwin pthread signatures of `NativeEmitterInternalsArm64Encodings.h`) and the emitter members only they used.
  - acceptance:
    - no hand-written allocator, thread-state or lock machine code remains in `compiler/backends/native/src/`; full release gate green
  - stop_rule: deletion of the unused hand-written runtime only.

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

