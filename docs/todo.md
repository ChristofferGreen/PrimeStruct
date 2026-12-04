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
one of them is met by `python3 scripts/check_hsk1_course.py` for data, `primec --emit=optcpp main.prime` for the code,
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
| TODO-6384 | A save in the editor starts one outline run, not two | ready | dev-mode-shell |
| TODO-6377 | The snapshot says which function and instruction allocated each heap block | ready | dev-vm-ownership |
| TODO-6340 | The VM inspector v1 is part of development mode | ready | dev-vm-inspector |
| TODO-6365 | `ps_ui_open_panel` shows a real panel in a snapshot run that gives no answer | ready | ui-panel-snapshot |
| TODO-6361 | A host name lookup in `connectHost` can outlast its timeout | deferred | net-resolver |
| TODO-6359 | The HTTPS benchmark numbers are repeated on an idle machine | ready | https-bench |
| TODO-6360 | A VM embedding that never serves HTTPS needs no `tls_*` host bindings | ready | vm-host-verify |
| TODO-6362 | The outline lists generic definitions that no one instantiates | ready | dev-outline |
| TODO-6363 | The outline gives each definition its end position | ready | dev-outline |
| TODO-6364 | `print` and `print_line` refuse a `String` or `StringView` | ready | print-text |
| TODO-6367 | One real Let's Encrypt staging certificate is obtained and renewed on a public machine | ready | https-acme |
| TODO-6368 | The ACME client's bad-nonce retry is tested against an authority that rejects a nonce | ready | https-acme |
| TODO-6391 | A type name that two imported modules both define resolves to one of them without a diagnostic | ready | name-resolution |
| TODO-6393 | The first ctest abort of TODO-6380 (49 results, then `Errors while running CTest`) is still unexplained | deferred | test-stability |
| TODO-5752 | x86_64 native and the Linux JIT take the address ABI of real calls | deferred | native-real-calls |
| TODO-6438 | Audio playback and a microphone so listening and speech evidence can leave pending | deferred | hsk1-tutor |
| TODO-6439 | A plain negative literal does not initialize an `[i64 mut]` binding | ready | literal-inference |
| TODO-6446 | Listening items play Mandarin through the browser's speech synthesis | deferred | hsk1-tutor |
| TODO-6560 | Groups 1 and 5 can only hold lists of pronouns and numbers, not sentences or a story | ready | hsk1-tutor |
| TODO-6562 | Write word groups 11 to 29: examples, story, questions and pictures | deferred | hsk1-tutor |
| TODO-6563 | A native speaker reads word groups 1 to 5 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6726 | Measure words and question words of groups 7 and 9 have no noun or verb to stand with in their own group | ready | hsk1-tutor |
| TODO-6727 | Slot rules refuse 认识 followed by 吗 and 不 followed by 和 (with) | ready | hsk1-tutor |
| TODO-6736 | Slot rules refuse a number after 星期 before a pronoun, verb or 都, and a person word before 星期, 月 or 天 | ready | hsk1-tutor |
| TODO-6741 | The learning path map page | ready | hsk1-tutor |
| TODO-6742 | Step dots between stops and forks in the path | blocked | hsk1-tutor |
| TODO-6743 | Region gates: a mixed skill check that opens the next region | blocked | hsk1-tutor |
| TODO-6744 | Review camp and the Continue bar on the map | blocked | hsk1-tutor |
| TODO-6745 | The learning path map becomes the home page | blocked | hsk1-tutor |
| TODO-6746 | Region landscape art for the learning path | blocked | hsk1-tutor |
| TODO-6753 | StepByStep menu: Path, Practice, Words, Progress, More | blocked | hsk1-tutor |
| TODO-6754 | StepByStep Words page: Ask search and a Stories switch | ready | hsk1-tutor |
| TODO-6755 | StepByStep Progress page: skills, assessment, history | blocked | hsk1-tutor |
| TODO-6756 | StepByStep focused header inside sessions | blocked | hsk1-tutor |
| TODO-6707 | Write word groups 16 to 20: routine, food, meals, wants, shopping | ready | hsk1-tutor |
| TODO-6708 | Write word groups 21 to 25: towns, locations, getting around, school years | deferred | hsk1-tutor |
| TODO-6709 | Write word groups 26 to 29: class, work and leisure, describing, weather and health | deferred | hsk1-tutor |
| TODO-6710 | Slot rules for the words of groups 6 to 14 | ready | hsk1-tutor |
| TODO-6711 | Slot rules for the words of groups 15 to 22 | deferred | hsk1-tutor |
| TODO-6712 | Slot rules for the words of groups 23 to 29 | deferred | hsk1-tutor |
| TODO-6715 | Sentence templates for time, quality, measure, place and modal slots | deferred | hsk1-tutor |
| TODO-6716 | A native speaker reads word groups 6 to 29 and fills reviewed_by | deferred | hsk1-tutor |
| TODO-6463 | The VM's `pow` and `exp` are far off for ordinary arguments | ready | math-accuracy |
| TODO-6555 | Vocabulary entries carry a part of speech and the introduction page shows it | ready | hsk1-tutor |
| TODO-6556 | Contrast pairs for the words that cannot be drawn | ready | hsk1-tutor |
| TODO-6557 | `f(course, g(course)).count()` on a String call result fails VM lowering with "cannot resolve struct layout: Course" | ready | vm-lowering |
| TODO-6558 | `primec --emit=optcpp` cannot resolve struct layout: Course for a struct field passed as an argument or a call result used as an argument | ready | vm-lowering |
| TODO-6526 | `f(course, x).field.count()` on a call result fails VM lowering with "cannot resolve struct layout: Course" | ready | vm-lowering |
| TODO-6464 | A plain float literal stays `f32` in an `f64` context and silently loses digits | ready | literal-inference |
| TODO-6408 | Every word the HSK 1 course teaches has a graded item, and 也 and 都 are practised | ready | hsk1-tutor |
| TODO-6409 | The HSK 1 course teaches and practises the syllabus entries the inventory adds | ready | hsk1-tutor |
| TODO-6473 | The HSK 1 course teaches and practises the food, measure words and shopping words | deferred | hsk1-tutor |
| TODO-6474 | The HSK 1 course teaches and practises the time, numbers and weather words | deferred | hsk1-tutor |
| TODO-6475 | The HSK 1 course teaches and practises the school and work words | deferred | hsk1-tutor |
| TODO-6476 | The HSK 1 course teaches and practises the health, leisure and wants words | deferred | hsk1-tutor |
| TODO-6477 | The HSK 1 course teaches and practises the descriptions, questions, reference and social words | deferred | hsk1-tutor |
| TODO-6571 | Learn on the Words page keeps teaching words instead of returning to the session mix | ready | hsk1-tutor |
| TODO-6620 | Slot rules for the words of groups 6 to 29 | deferred | hsk1-tutor |
| TODO-6612 | The sentence tags were derived by rules and have not been read by a person | deferred | hsk1-tutor |
| TODO-6615 | The word buttons of an order question do nothing without the script | ready | hsk1-tutor |
| TODO-6670 | optcpp "cannot resolve struct layout: Course" appears on call-result method calls that compiled before an unrelated call was added | ready | optcpp-struct-layout |
| TODO-6616 | optcpp reports "cannot resolve struct layout: Course" for a call argument `f(x).view()` | ready | optcpp-struct-layout |
| TODO-6590 | Picture frame: fill the slots to match the word's picture | ready | hsk1-tutor |
| TODO-6591 | The word run: from introduction to sentences, stopping early and stepping down | blocked | hsk1-tutor |
| TODO-6594 | Own sentence at the top level, never evidence | ready | hsk1-tutor |
| TODO-6650 | Slot frames for time words and for words whose neighbours are other little words | ready | hsk1-tutor |
| TODO-6655 | Answer frame for a noun: the question names the verb, the learner answers with the noun | ready | hsk1-tutor |
| TODO-6652 | Slot frame search runs again on every request; keep it per turn | ready | hsk1-tutor |
| TODO-6410 | The HSK 1 course has a second withheld form per skill and the final assessment's integrative scenarios | ready | hsk1-tutor |
| TODO-6411 | An `import<"...">` line after an `import /std/x/*` line is not expanded | ready | import-resolver |
| TODO-6413 | Example apps and the style guide's app sample use the surface style | ready | example-style |
| TODO-6414 | `String + String` needs `/std/text/view/*` imported, or it is reported as a non-numeric arithmetic operand | ready | string-concat |
| TODO-6415 | `String + "literal"` and `"literal" + String` concatenate | ready | string-concat |
| TODO-6646 | A plain integer literal beyond the `i32` range is rejected where an `i64` or `u64` is expected | ready | literal-surface |
| TODO-6421 | A `string` field or literal does not convert to a `StringView` parameter | ready | string-surface |
| TODO-6422 | A handler lambda cannot declare its own effects | ready | web-handlers |
| TODO-6423 | /std/html `beginPage` has no `lang` and no viewport | ready | html-writer |
| TODO-6424 | /std/json `Writer` has no number writers and `Document` no `asI32` | ready | json-writer |
| TODO-6425 | A text file cannot be embedded in a program as a constant | ready | embed-assets |
| TODO-6426 | There are no bitwise operators | ready | integer-ops |
| TODO-6427 | A program with a large constant table emits megabytes of C++ and compiles for minutes | ready | emit-size |
| TODO-6429 | Enums compare with `==` and `!=` without `generate(Equal, NotEqual)` | ready | enum-equality |
| TODO-6430 | Range `for([T] item : items) { ... }` as a transform that lowers to an index loop | ready | range-for |
| TODO-6433 | `/std/file` opens a path that is not a literal and reads a whole file | ready | file-surface |
| TODO-6434 | `primevm` binds the `/std/os` host functions (`readFile`, `fileSize`, `envOr`, `makeDirectories`) | ready | vm-host-os |
| TODO-6435 | A vector element can be borrowed without copying it (`[Reference<Item>] item{...}`) | ready | element-references |
| TODO-6436 | A local named like a root definition (`[Document] main{...}`) is reported as an ambiguous bare name | ready | name-resolution |
| TODO-5821 | The first toolbar of a launch does not hold up the first frame | deferred | startup-toolbar |
| TODO-5603 | The real-launch baseline, measured by a person | ready | startup |
| TODO-6256 | A named key of a menu shortcut reaches AppKit as its name, not as a key | deferred | native-ui-shortcuts |
| TODO-5533 | Windows and Linux native UI backends | deferred | native-ui-platforms |
| TODO-6059 | Native x86_64 float to integer conversion saturates | deferred | numeric-conversions |
| TODO-6051 | Native x86_64 (ELF) division by zero is the VM's runtime fault | deferred | runtime-faults |
| TODO-6142 | The recursion depth of Linux x86_64 native and `exe` is measured | deferred | runtime-faults |
| TODO-6153 | Twelve gate tests hit the 295 s hard cap together and pass alone in under 11 s | deferred | flaky-tests |
| TODO-6349 | A `soa<T>` local leaks its column buffer at scope end | ready | soa-lifecycle |
| TODO-6350 | `count` of a `Reference<soa<T>>` reads the record header | ready | soa-lifecycle |
| TODO-6351 | A `Reference<soa<T>>` parameter does not match the stdlib helpers' `SoaVector<T>` | ready | soa-lifecycle |
| TODO-6352 | `.at(key)` on the `Reference<map<K, V>>` a `Mutex` body or `borrow(*slot)` gives has no lowered definition | ready | map-reference-reads |
| TODO-6353 | `if(values.contains(key))` on a `Mutex<map>` body's reference is not a bool | ready | map-reference-reads |
| TODO-6354 | `.at(key)` on a `map` local initialized from `take(*slot)` is an unknown call | ready | map-reference-reads |
| TODO-6357 | A user method named `ok` is read as `Result.ok`: the call answers true or fails to lower | ready | method-name-ok |
| TODO-6358 | A local named `run` in a stdlib function makes the entry `/std/build_runner/run` of `primec build` ambiguous | ready | local-name-entry |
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

### Ready Now

- TODO-5603 (startup): the real-launch baseline, measured by a person

### Immediate Next 10

1. TODO-5603

### Priority Lanes

- HTTPS (docs/WebAppsPlan.md, HTTPS; decided 2026-12-01: OpenSSL 3, ACME from the first version): TODO-6343 (TLS server sockets) and TODO-6346 (JSON parser) landed; TODO-6344 (HTTPS in `serve`) landed; TODO-6345 (TLS client and HTTPS client) landed; TODO-6359 (idle-machine HTTPS benchmark) is ready outside Ready Now; TODO-6347 (ACME manager) landed; TODO-6348 (example, `todo_web` with a domain) landed; TODO-6391 (two modules' `Writer` clash) is ready outside Ready Now; TODO-6367 (a person checks one real staging certificate) and TODO-6368 (bad-nonce test) are ready outside Ready Now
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
- Result and control flow (outside Ready Now): TODO-6357 (a user method named `ok` is read as `Result.ok`), TODO-6358 (a local named `run` makes the `primec build` entry ambiguous)

### Execution Queue

Run `ready` leaves in the order listed under Immediate Next 10: the leaves that fix leaks and lifecycle (TODO-5853) first. Ready outside Ready Now (the cap is eight): TODO-6019 (a person measures startup), TODO-6198 (a `Slice` built over any pointer), TODO-6234 (the inline report), TODO-6238 (the native UI contract test), TODO-6239 (shortcut parsing); the Wasm leaf found by the Wasm matrix config that is still ready: TODO-6141 (the heap; TODO-6124 tracks it) and TODO-6320 (the first of the three Wasm concurrency leaves of TODO-6128; TODO-6321 atomics and TODO-6322 locks and channels follow it). Decided 2026-11-20 by the owner; each block carries its `decision:` line. Lanes are independent except where a leaf names `blocked_on`; `Ready Now` is capped at eight.

Multithreading (docs/MultithreadingPrototype.md, Threads For Real), after the startup lane (TODO-5772 is done); not above them in Ready Now or Immediate Next 10. In this order (TODO-5792 and TODO-5835, VM tasks and their lowering, are done, and so are TODO-5793, byte-region checks without a map search, TODO-5794, `optexe` per-thread heap arenas, TODO-5795, `optexe` threads for `[spawn]`, `Atomic<i32>` and `Atomic<i64>` in `/std/sync`, TODO-5797, `Mutex<T>` with `locked(body)`, TODO-5846, `optexe` faults when every task waits, TODO-5798, bounded `Channel<T>`, TODO-5656, the atomic `SharedString` owner count, TODO-5802, `serveWorkers`, and TODO-5803, the apps on workers, measured, and the `SharedString` count inside the text block, are done): arm64 native is done: TODO-5799 (pthreads; TODO-5942, TODO-5943), TODO-5800 (per-thread heaps) and TODO-5801 (atomics, `Mutex`, `Channel`; TODO-5950, TODO-5951). TODO-5799 is done, and TODO-5893 (an unused `/std/tuple/*` import is reported as an unknown import path) is done too, and TODO-5894 (tuple destructuring and the destructured multi-wait inside a nested block are expanded; TODO-5849, each destructured multi-wait binding has its own result type, is done) is done too, and TODO-5847 (spawned calls with builtin `map<K, V>` or owned sum parameters or results run as tasks, done with TODO-5994, `wait(t).count()` of a stdlib `Vector` result waits twice, is done; TODO-5992, builtin `vector<T>` parameters and results, TODO-5993, the stdlib `Vector` and `Map` structs, TODO-5845, the same for `String`, struct and closure values, and TODO-5895, `copy` and `move` scalars and structs, are done) (TODO-5807, destructured multi-wait, TODO-5790, sendable spawn arguments, and TODO-5791, every `Function` sendable by construction, and TODO-5848, `return(wait(t))` of a `String` task result, are done). TODO-5804 (read-only handlers with `app.view` under `RwLock`, with the compile error for a view that writes its state) is done; TODO-5806 (sessions) is done; TODO-5805 (keep-alive) is done; TODO-5854 (a `Mutex` or `Atomic` handle keeps a copy of its first value; the unstored `ctor_only` field, on the construction-only field rule of TODO-5853) is done. Found with `Mutex` (TODO-5852, `wait(a, b)` of two `Task<void>`, is done) in the closures lane: TODO-5934 (a `Reference`-returning call read as a value yields its referent, found with TODO-5850), TODO-5850 (a `Reference`-returning call as a closure argument) and TODO-5851 (a `[ref]` closure written in a generic call) are done. Found with `Channel` and ready, in the Result and control flow lane: TODO-5855 (a method call on a `pick` payload of struct type), TODO-5856 (`pick` on a call result frees an owning payload), TODO-5857 (a `vector<T>` payload reads its count in a `pick` arm), TODO-5858 (`some<Vector<i32>>` of a fresh vector frees it), TODO-5859 (a `pick` expression yields a vector), TODO-5860 (moving a payload binding does not poison a later binding of the same name), TODO-5866 (a closure captures a `pick` payload binding), TODO-5877 (a field an arm of a `pick` expression yields is copied), TODO-5879 (a `pick` expression's result owns a value of its own), TODO-5880 (a payload moved out of a sum local leaves the local moved-from, and a payload of a borrowed sum cannot be moved or returned), TODO-5873 (a sum temporary passed as an argument is destroyed after the call), TODO-5874 (assigning to a `mut` sum local destroys the payload it held), TODO-5883 (assigning to a `mut` builtin vector local destroys what it held and copies a place), TODO-5876 (`return(pick(...))` of a vector and assignment from a `pick` expression), TODO-5875 (`count()` on a local declared `Vector<T>` lowers), TODO-5878 (a `[move name]` lambda capture compiles), TODO-5884 (assignment to a `mut` vector parameter and to an inferred vector-of-struct local keeps one owner), TODO-5882 (a vector of sums destroys the payloads of its elements), TODO-5885 (a vector temporary that is only read is destroyed), TODO-5889 (`a = move(b)` of a vector local takes the vector over), TODO-5890 (the arms of an assigned `pick` may open on the next line), TODO-5881 (a call takes a call to the same definition as its argument on the VM), TODO-5888 (an element of a vector temporary read as a struct or a `String`) and TODO-5887 (`remove_at` and `remove_swap` compile on a vector of sums) are done, and found with them: TODO-5886 (`push` on a local declared `Vector<T>` resolves) is done, and TODO-5978 (a `Vector<String>` leaks what `pop` and `clear` remove and faults after `remove_at`; its element reads by `at` and `[]`) is done, and found with it: TODO-5991 (a field read of a struct a call returns leaves the temporary's copy undestroyed) is done; TODO-5891 (a returned vector field or vector element of a local is a copy) and TODO-5892 (a block expression whose value is an owning local hands it over once) are done. Found with `serveWorkers` (TODO-5865, a `Function` local given positionally to a brace constructor, TODO-5864, a lambda in a generic definition naming its type parameters, and TODO-5935, a lambda parameter naming a struct of its namespace, are done): TODO-5862 (`serveWorkers` on the VM over a scripted net, done), and ready: TODO-5866 (a closure captures a `pick` payload binding). Found measuring the apps on workers (TODO-5803, done): TODO-5867 (a string heap that alternates between block sizes keeps its chunks) and TODO-5869 (1 worker as fast as `serve`; the 32 KB form reached 2.41x with 4 workers, not 2.5x) are done; TODO-5940 (a load generator that costs less per connection than the servers it measures, done: compiled, 1.4 us of user CPU per request, and the kernel's loopback setup is the ceiling; TODO-5871 found every server held to about 14,600 new connections a second by the generator and the kernel's loopback setup, which caps the form with 4 workers at 2.41x); TODO-5871 (that measurement), TODO-5872 (a byte of another thread's block is checked on a slow path, so the worker parses from a copy) and TODO-5870 (a VM program that uses tasks runs its string code on the fast kernel) are done; and in the Result and control flow lane TODO-5868 (a definition's `on_error` handler flows into nested blocks and a block-level `on_error` overrides it, so `serve(app)?` compiles in an `if` block of `main`) and TODO-5936 (a diagnostic in `main` of a program that imports `/std/http/server` reported a stdlib position, found with it) are done.

VM threads (docs/MultithreadingPrototype.md, VM Threads), after the startup lane: the VM gets a threads mode next to its deterministic scheduler. TODO-5896 (`--vm-threads`, a thread and a heap arena per task) and TODO-5897 (Atomic, Mutex and Channel on real primitives, with the deadlock fault) and TODO-5898 (reentrant and main-thread-only host functions) and TODO-5899 (`RunOptions::threads`, fault and cancel through the embed API) and TODO-5900 (the concurrent corpus repeated under `--vm-threads` and under ThreadSanitizer) and TODO-5901 (`--vm-record-sync` and `--vm-replay-sync`, the synchronization order of a threaded run replayed on the deterministic scheduler) landed; TODO-5904 (threads by default) is closed: the default stays the deterministic scheduler; TODO-6075 (a host call yields on it) is closed: it does not, a poller with workers needs `--vm-threads` with `Reentrant` host functions (docs/spec/vm-design.md, Tasks); TODO-5902 (each task on the fast kernel) landed. TODO-5903 (debug sessions run programs with tasks, the first prerequisite of docs/VmInspectorPlan.md) landed.

Build system (docs/BuildSystemPlan.md), after the startup lane: TODO-5906 (directory listing and file metadata, `/std/dir`) and TODO-5915 (incremental builds) landed. TODO-5907 (glob, `/std/glob`) and TODO-6009 (a changed glob listing re-runs a step) and TODO-5918 (staged builds, `Graph.run` and the `build_run` effect) landed; TODO-5916 (subprojects, `b.subproject`) and TODO-5917 (options, `b.option`) landed; TODO-5920 (PrimeScroll builds with `make.prime`) landed; TODO-5919 (function steps, `b.step`) landed; ready: TODO-6019 (person measures startup); and the modules and libraries lane, which splits static libraries (docs/ModulesAndLibrariesPlan.md): TODO-5922 (`primevm --link` merges two IR modules) landed; TODO-6031 (lowering marks string literal pushes, so a library's strings always relocate) landed; TODO-5923 (`--emit=interface`) landed; TODO-5924 (`--emit=lib`) landed; TODO-5925 (`--library` and the link in the pipeline) landed; TODO-5926 (generics and lifecycle helpers cross the library boundary) landed; TODO-5927 (namespace ownership) landed; TODO-5928 (`--emit-uses`) landed; TODO-5929 (symbol-level rebuilds) landed; TODO-5930 (the graph builds libraries and links them) landed; archived as low-value TODO-5931 (the stdlib as a library: measured slower, see docs/todo_finished.md), TODO-6097 (roots below `/std`, so several stdlib libraries link and an owned module is not spliced from the stdlib source; measured 17.8 percent on three modules, numbers in docs/todo_log.md) landed, TODO-6093 (the compiler build id is the linker UUID, with the full hash as the fallback; 5M instructions of a linked library over an empty `main`, numbers in docs/todo_log.md) landed, TODO-6123 (the build command and the script cache key read the compiler build id instead of hashing `primec`: 145.5M to 60.7M instructions of an up-to-date `primec build`, numbers in docs/todo_log.md) landed (the stdlib as a library was measured again after TODO-6092 and stays archived); deferred TODO-5932 (libraries that carry back-end code), TODO-5933 (the embed API loads a library), TODO-6032 (public functions of any shape in a library).


Code reuse (docs/CodeReusePlan.md, section 17 for how to work it): these leaves are `ready` outside `Ready Now` because they are worked by their own pair of agents under rule 18. Start with TODO-5959 (delete the AST C++ and GLSL emitters) and TODO-5960 (one implementation of the execution and definition intra-body diagnostics), which touch different files. Then, as each lands: TODO-5961 (one type-text parser, after TODO-5959), TODO-5962 (one builtin-name classifier, after TODO-5961), TODO-5964 (semantics key-value predicates, after TODO-5960), TODO-5966 (binding validation as rules, not phases) then TODO-5967 and TODO-5968 (the same for template rewrites and call validation). Independent and ready at any time: TODO-5963 (lowerer collection spellings), TODO-5965 (reflection AST builders), TODO-5969 (table-driven float math lowering), TODO-5970 and TODO-5971 (semantic-product fact plumbing), TODO-5972 (lowerer helpers copied per unit), TODO-5973 (SoA rewrite walker), TODO-5974 (shared string, hash, JSON and C-literal helpers), TODO-5975 (opcode categories in the opcode table). Each block's `notes` names the leaves it must not run alongside. Deferred: TODO-5976 (parsed types in the semantic product) and TODO-5977 (one diagnostics builder).

### Task Blocks


- [ ] TODO-6361: A host name lookup in `connectHost` can outlast its timeout
  - owner: ai
  - status: deferred
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (found by TODO-6345)
  - parallel_track: net-resolver
  - scope: `net_connect_host` (stdlib/std/net/native/net_shim.cpp) resolves with `getaddrinfo`, which has no timeout, so an unreachable resolver holds the call past `timeoutMs` (and past a signal: it is not interruptible). Resolve in a helper thread, or with `getaddrinfo_a` or `gai_suspend` where available, and give up at the deadline with `timeoutCode()`; the stop signal of /std/os should end the wait with `interruptedCode()`.
  - acceptance:
    - a lookup that does not answer returns `timeoutCode()` within `timeoutMs`, tested without the network (a hook that replaces the resolver in the test build, not the system resolver)
    - full release gate green
  - repro: point the resolver at a silent server and call `connectHost("example.org", 443, 1000)`: it returns after the resolver's own timeout (five seconds or more per attempt), not after one second.
  - stop_rule: the lookup deadline only; no caching, no DNS-over-anything.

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

- [ ] TODO-6360: A VM embedding that never serves HTTPS needs no `tls_*` host bindings
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (found by TODO-6344)
  - parallel_track: vm-host-verify
  - scope: `serve` and `serveWorkers` refer to the `tls_*` host functions (they serve HTTPS when `ServerConfig.tls` is set), and `VmHostFunctions::verify` (src/runtime/VmHost.cpp) rejects every unbound host import of the module at load. So each VM embedding that runs the HTTP server must bind `tls_begin`, `tls_handshake`, `tls_recv`, `tls_send`, `tls_pending` and `tls_close` even when it never serves TLS; optexe does not have the problem (weak stand-ins in net_shim.cpp). TODO-6344 bound stand-ins in tests/unit/runtime/test_vm_serve_workers.cpp. Fix in `verify` or in how the IR collects host imports: for example, defer the unbound-import error to the first call of that import (the message `unbound host function: <name>` stays), or leave out imports that no reachable code calls.
  - acceptance:
    - a VM embedding that binds only the `net_*` and `/std/os` host functions runs a plain-HTTP `serve` and `serveWorkers`, and a call to an unbound function still reports `unbound host function: <name>`
    - the stand-in bindings are removed from tests/unit/runtime/test_vm_serve_workers.cpp
    - full release gate green
  - repro: remove the `tls_*` bindings from `scriptedHosts` in tests/unit/runtime/test_vm_serve_workers.cpp; every case of PrimeStruct_vm_serve_workers fails with `unbound host function: tls_pending (i32) -> i32`.
  - stop_rule: the host-import check only; no TLS changes.

- [ ] TODO-6362: The outline lists generic definitions that no one instantiates
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Development mode (found by TODO-6333)
  - parallel_track: dev-outline
  - scope: `primec --emit=outline` reads the program after monomorphization, which drops a public generic definition (function or struct) that nothing instantiates (`Program::templateDefinitionPaths`), so a library's generic API is missing from its outline, and a generic that is instantiated is reported as its first instance with the instance's concrete parameter types. List every generic definition (the parsed ones the way `--emit=interface` reads them from `parsedDefinitions`) with its template parameters and the types as written, and report the instances as a count.
  - acceptance:
    - the outline of a module whose public generic function is never called lists it with `templateParameters` and its signature as written
    - a generic that is instantiated shows the signature as written, not that of its first instance
    - the golden tests and docs/spec/integration-and-tooling.md (Program Outline) are updated; full release gate green
  - repro: `[public return<T> template<T>] identity([T] value) { return(value) }` in a module with no call: `primec --emit=outline m.prime` has no `/identity`.
  - stop_rule: generic definitions in the outline; no other fields.

- [ ] TODO-6364: `print` and `print_line` refuse a `String` or `StringView`
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Compiler limitations (found by TODO-6336)
  - parallel_track: print-text
  - scope: `print_line(text.view())` and `print(text.view())` for a `String`'s view fail with `print_line requires an integer/bool or string literal/binding argument [PSC1005]`, while docs/spec/stdlib-reference.md (HTTPS client example, `print_line(page.body.view())`) writes it. A program that builds run-time text can print it only by writing the bytes to `/dev/stdout` through `File<Write>` or `writeText` (tests/fixtures/build/build_graph.prime does the first). Make `print`, `print_line`, `print_error` and `print_line_error` accept a `StringView` and a `String` (write the bytes) on the VM and the optimized C++ emitters, or correct the documentation when the decision is that they stay literal-only.
  - repro: `[String mut] text{String{}}` / `text.append("hi")` / `print_line(text.view())` in `main` with `import /std/text/*` and `import /std/text/view/*`; `primevm -I stdlib repro.prime` reports PSC1005 at the `print_line` call.
  - acceptance:
    - the repro prints `hi` on the VM and through optexe; a negative test keeps the diagnostic for an argument that is not text
    - docs/spec/stdlib-reference.md (print section) names the accepted argument types; full release gate green
  - stop_rule: the four print calls and their documentation; no formatting or string interpolation.

- [ ] TODO-6363: The outline gives each definition its end position
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Development mode (found by TODO-6333)
  - parallel_track: dev-outline
  - scope: The `source` of an outline entry holds the line and column where the definition's name is written, because `Definition` records only that position. The box view opens the source at a span and an AI that edits a definition needs its range. Record the end line and column of each definition in the parser (`Definition::sourceEndLine`, `sourceEndColumn`), carry them through the rewrites that copy a definition, and write `endLine` and `endColumn` at the end of `source` (an added key, so `outlineVersion` stays 1).
  - acceptance:
    - the outline of tests/fixtures/outline/shapes.prime has the end of every definition, checked against the closing brace of the source
    - a template instance and a namespace written in the source have the end of their definition; full release gate green
  - stop_rule: the end position of a definition; no per-statement spans.

- [ ] TODO-6391: A type name that two imported modules both define resolves to one of them without a diagnostic
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Frontend (found by TODO-6348)
  - parallel_track: name-resolution
  - scope: `/std/html` and `/std/json` each define a struct `Writer`. A program that imports both (`todo_web` does since it imports `/std/acme`, whose client imports `/std/json`) resolves every unqualified `Writer`, in the program and inside the stdlib modules, to the same one of the two, so `/std/web` (which means the html one) and `/std/acme/client` (the json one) each failed with `unknown method: /std/json/Writer/beginElement` or `unknown call target: beginObject`, or `Reference binding type mismatch`, depending on the order of the imports. TODO-6348 worked around it by writing `/std/html/Writer` and `/std/json/Writer` in full in the stdlib code and in the example. Make a name that is visible from two imported modules a diagnostic that names both paths at the use site (or resolve it in the module that wrote the name: imports of one module must not change what another module's names mean), and then drop the qualification where it was only a workaround.
  - acceptance:
    - a program that imports `/std/html/*` and `/std/json/*` and writes `[Writer mut] w{Writer{}}` gets a diagnostic naming `/std/html/Writer` and `/std/json/Writer`; the same program with the full path compiles
    - a stdlib module that writes `Writer` means its own import whatever else the program imports (a test that imports `/std/web/*` and `/std/acme/manager/*` together)
    - full release gate green
  - repro: a program with `import /std/html/*` and `import /std/json/*` that calls `page.beginElement("p")` on a `[Writer mut] page{Writer{}}`; or `todo_web` with the `/std/html/Writer` and `/std/json/Writer` spellings of TODO-6348 reverted to `Writer`.
  - stop_rule: name lookup across imports; no new import syntax.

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

- [ ] TODO-6368: The ACME client's bad-nonce retry is tested against an authority that rejects a nonce
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Web apps, HTTPS (docs/WebAppsPlan.md, HTTPS)
  - parallel_track: https-acme
  - depends_on: TODO-6347 (landed)
  - scope: `AcmeClient.post` repeats a request three times at most when the authority answers `urn:ietf:params:acme:error:badNonce`, with the fresh nonce of that answer. Pebble rejects nonces at random (`PEBBLE_WFE_NONCEREJECT`), which cannot be pinned, so the tests run it with 0 and the retry has no test. Add a small scripted authority (an HTTPS loopback server in a fixture built on `/std/http/server` with a test certificate) that rejects the first nonce of a request and accepts the second, and check that `registerAccount` succeeds on the VM and as optexe, and that a fourth rejection returns `acmeAccountFailedCode()`.
  - acceptance:
    - a test where the first POST is answered badNonce and the order still completes; a test where every POST is answered badNonce and the code is returned
    - full release gate green
  - stop_rule: the bad-nonce path of the client; no other protocol errors.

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
- [ ] TODO-6384: A save in the editor starts one outline run, not two
  - owner: ai
  - status: ready
  - created_at: 2026-12-02
  - phase: Development mode (docs/AiWorkflowPlan.md section 4.1)
  - parallel_track: dev-mode-shell
  - depends_on: TODO-6382
  - scope: File > Save starts a run, and the watch event of the editor's own write then starts a second run that replaces the first. Skip the watch event when the file on disk is what the editor just wrote (for example `ps_ui_text_view_changed_on_disk` is false), keeping a change by another program.
  - repro: headless: open a project, save a `.prime` file in it, then deliver the folder watch event for that file; two runs start after the open run.
  - acceptance:
    - headless test: a save followed by the watch event of its own write starts one run; a write by another program still starts one
    - full release gate green
  - stop_rule: the duplicate run; no new ABI call unless the existing one cannot tell.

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

- [ ] TODO-6131: The span of an unknown return type is the definition, not the type
  - owner: ai
  - status: ready
  - created_at: 2026-11-20
  - phase: Frontend and diagnostics (found with TODO-6111)
  - parallel_track: unknown-type-diagnostic
  - scope: `unknown return type: NoSuchType on /make` is reported at the definition name (line 2, column 1 in `[return<NoSuchType>]` followed by `make() {`) because a `Transform` carries no source position of its own; TODO-6111 asked for the span of the type. The diagnostic should point at `NoSuchType` inside `[return<...>]`, as the unknown binding type of a parameter points at the parameter.
  - implementation_notes: record the line and column of each transform and template argument in the parser (include/primec/Ast.h `Transform`), then use them in the return-kind diagnostic through the existing source-location plumbing. Mind that the AST header is included everywhere (full rebuild).
  - acceptance:
    - the primary span of an unknown return type is the type text, pinned with file, line and column in a stable-payload diagnostics test
    - full release gate green
  - stop_rule: transform positions for this one diagnostic; no change to other messages.
  - notes: 2026-11-23, looked at and left: the span of the type needs the position of the template argument (a `Transform` carries the position of its name only; `Transform::templateArgs` has none) and the return-kind diagnostic is built in two local lambdas of src/semantics/SemanticsValidatorBuildReturnKinds.cpp (`failReturnKindDiagnostic` through `failDefinitionDiagnostic`, and `addReturnKindDiagnostic` for `--collect-diagnostics`) that choose the span by hand, `failDefinitionDiagnostic` clearing the context a caller sets first. Giving them another span means editing the semantics diagnostic builder (src/semantics/SemanticsValidatorDiagnostics.cpp and those lambdas), which TODO-5977 (one diagnostics builder) owns. Do it after that leaf: record the position of the first template argument in the parser (`ParserListsTransforms.cpp`, `Transform` in include/primec/ast/Ast.h, a full rebuild), add the offset of the unknown name inside the argument text, and pass the span to the builder.

- [ ] TODO-6438: Audio playback and a microphone so listening and speech evidence can leave pending
  - owner: ai
  - status: deferred
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (docs/Hsk1TutorPlan.md)
  - parallel_track: hsk1-tutor
  - scope: audio was deferred (2026-12-03), so listening and speech modalities stay pending and a skill that needs them never reaches its target, which keeps the final assessment locked for real learners (only the labelled preview opens it). Add Mandarin audio (a configured source or recordings) and local microphone capture, so those modalities can earn levels and the assessment's audio questions can be answered.
  - acceptance:
    - a listening item plays audio and its answer counts as listening evidence
    - the assessment can unlock once the other rules hold
  - stop_rule: listening first; speech and a reviewer path are a separate leaf.
  - notes: 2026-12-03, listening playback through the browser's speech synthesis is split out as TODO-6446; this leaf keeps bundled audio and the microphone.

- [ ] TODO-6439: A plain negative literal does not initialize an `[i64 mut]` binding
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Language core (literal inference; found with TODO-6405)
  - parallel_track: literal-inference
  - scope: AGENTS.md and the README say to write plain literals and let the compiler add suffixes, but `[i64 mut] first{-1}` fails with `binding initializer type mismatch [PSC1005]`, so app code still writes `-1i64`. Make a plain integer literal (including a negative one) take the declared integer type of the binding when it fits, or say in the diagnostic to write `-1i64`.
  - acceptance:
    - the repro compiles and returns 0
    - a test pins it and an out-of-range literal still errors
    - full release gate green
  - stop_rule: integer literal typing against a declared binding type only.
  - repro: `[i64] pick() { [i64 mut] first{-1}  return(first) }` `[int] main() { return(0) }` with `primevm`.





- [ ] TODO-6446: Listening items play Mandarin through the browser's speech synthesis
  - owner: ai
  - status: deferred
  - decision: 2026-12-03, the owner skips audio for now; keep this as the cheapest first audio slice for when it is picked up.
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (docs/Hsk1TutorPlan.md; idea from an alternate single-file implementation the owner shared, 2026-12-03)
  - parallel_track: hsk1-tutor
  - scope: the brief (section 7) accepts browser Mandarin TTS "when it speaks the intended prompt accurately". The alternate app plays each listening prompt with `speechSynthesis` and a `zh-CN` voice at rate 0.86, requires one play before the answer is accepted, counts replays, and says "No Mandarin voice available: skip without penalty" when the browser has none. Do the same in web_script.prime for items with `modality: listening`: a Play and a Slower button, the transcript hidden until submission, and the item left pending (as today) when no Mandarin voice exists. Give each listening item an `audio` text (the sentence to speak) in course/*.json instead of the "Play ..." prompt text, and keep a list of high-risk readings (homographs, tone contrasts, 一/不 sandhi) checked by ear. This is the first slice of TODO-6438; the microphone stays there.
  - acceptance:
    - with a Mandarin voice, a listening item plays, accepts an answer after one play and counts as listening evidence
    - without one, the item says so and stays pending (the TODO-6437 audio-off check still passes)
    - course_check fails a listening item that has no `audio` text
  - stop_rule: playback of listening items; speech capture is TODO-6438.
  - repro: on the live site every listening item shows "This question needs listening" with no way to play it.






- [ ] TODO-6560: Groups 1 and 5 can only hold lists of pronouns and numbers, not sentences or a story
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor word groups (found writing TODO-6502)
  - parallel_track: hsk1-tutor
  - scope: docs/Hsk1WordGroupsPlan.md section 1 gives me-and-you and numbers no required group, and the building order lets a line use only a group's own words and its requirements, so the examples and the story of me-and-you are lists (我，你，他，她。) and those of numbers are counts (一百零五。): there is no verb, 是 or 吗 to build a sentence from. TODO-6502 shipped them as lists with questions about reading the words. Decide with the owner: let numbers require me-and-you and people (a numbers story still cannot say much before 个 and 有 in groups 9 and 10), or accept lists for groups 1 and 5 and keep the story as a read-aloud list; and whether a story of a group may be a list at all. If the requirement changes, edit course/groups.json, the plan table and the content.
  - acceptance:
    - the owner's choice is recorded in docs/Hsk1WordGroupsPlan.md
    - groups 1 and 5 match it and the course check passes
  - stop_rule: the decision and, if it changes requirements, groups 1 and 5 only.
  - repro: open /story?group=me-and-you: eight lines of pronouns joined by commas.

- [ ] TODO-6726: Measure words and question words of groups 7 and 9 have no noun or verb to stand with in their own group
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor word groups (found by TODO-6561)
  - parallel_track: hsk1-tutor
  - scope: A word page shows examples of the word's own group, and a line may use only words of the group and the groups it requires. counting-things requires numbers, this-and-that and people, so its only nouns are people: 本, 件, 只 and 杯 have no example of their own (本, 只 and 件 get theirs in having, which count for the band check but not for the page), 口 only the phrases 我们三口人, 些 and 遍 none. questions requires no group with a measure word or with 有, so 几 and 多少 have no sentence and 哪 only has 哪国人 in names-countries. Decide and apply one fix: add `questions` to the requirements of counting-things (then 几个, 几口人, 多少个 and 什么书 are possible in groups 9 and 10) and update the table in docs/Hsk1WordGroupsPlan.md, or show the examples of a later group on the page of a word that has none of its own.
  - acceptance:
    - each of 本 件 只 杯 口 几 多少 哪 has an example on its own page
    - the EXEMPT entries of scripts/check_hsk1_course.py for 几, 多少, 口 and 杯 shrink to what is still not natural
    - the course check passes
  - stop_rule: the requirement or page change and the sentences of those eight words; 些 and 遍 stay exempt.
  - repro: in course/groups.json counting-things has no sentence with 本, 件, 只 or 杯, and questions none with 几 or 多少.

- [ ] TODO-6727: Slot rules refuse 认识 followed by 吗 and 不 followed by 和 (with)
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (found by TODO-6561)
  - parallel_track: hsk1-tutor
  - scope: course/slots.json refuses two pairs of natural Mandarin: 认识 then 吗 (这是什么？你认识吗？ with the object put first) because the rule of 认识 refuses particles after it, and 不 then 和 (你怎么不和朋友说话？) because 和 is only a conjunction in the rules and 不 refuses it. The course check reports "the course sentence pair ... is refused by a slot rule" when a group line uses them, so the lines were written around the pairs. Let the rules accept both and keep the template check green.
  - acceptance:
    - a group line with 你认识吗？ and one with 不和朋友说话 pass the course check
    - the grader of engine_slots.prime and the templates check agree
  - stop_rule: these two rules.
  - repro: add the sentence 这是什么？你认识吗？ to the questions group and run `python3 scripts/check_hsk1_course.py`: it reports the pair 认识 吗.

- [ ] TODO-6736: Slot rules refuse a number after 星期 before a pronoun, verb or 都, and a person word before 星期, 月 or 天
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (found by TODO-6706)
  - parallel_track: hsk1-tutor
  - scope: course/slots.json judges pairs of neighbouring words, so 星期一我不高兴, 星期一去中国吗, 星期一都来吗 and 星期一工作 are refused: the rule of a number refuses a pronoun, an action and 都 after it (right after 三, wrong after 星期一), and the rule of a person word refuses a measure after it, which 星期, 月 and 天 are (老师星期日也不工作). Groups 12 and 15 were written around the pairs with a comma after the weekday (星期一，我不高兴。). Let the rules see 星期 and a number as one weekday, or let a weekday end a time phrase, without letting 三 我 or 老师 个 through.
  - acceptance:
    - a group line with 星期一我不高兴, one with 老师星期日也不工作 and one with 星期一去中国 pass the course check
    - 三我 and 老师个 stay refused, and the templates check stays green
  - stop_rule: the rules of numbers and person words and the checker mirror of engine_slots.prime; no new engine feature.
  - repro: put the sentence 星期一我不高兴。 (segmented 星期 一 我 不 高兴) into the days-dates group without a comma and run `python3 scripts/check_hsk1_course.py`: it reports the pair 一 我.

- [ ] TODO-6562: Write word groups 11 to 29: examples, story, questions and pictures
  - owner: ai
  - status: deferred
  - deferred_reason: waits for TODO-6561 to show the slice size works
  - created_at: 2026-12-04
  - phase: HSK 1 tutor word groups (follow-up of TODO-6561)
  - parallel_track: hsk1-tutor
  - scope: The same work as TODO-6561 for the groups from family (11) to weather-health (29), in slices of five groups, one slice per leaf filed when the one before lands; the contrast pairs wait for TODO-6556.
  - acceptance:
    - each slice passes the course check with its groups complete
  - stop_rule: the slices are filed as TODO-6706 to TODO-6709 (docs/Hsk1ContentGaps.md); do not write more than five groups per commit. Closes when they are done.
  - repro: groups 11 to 29 have no content.

- [ ] TODO-6563: A native speaker reads word groups 1 to 5 and fills reviewed_by
  - owner: human
  - status: deferred
  - deferred_reason: needs a native speaker of Mandarin
  - created_at: 2026-12-04
  - phase: HSK 1 tutor word groups (docs/Hsk1WordGroupsPlan.md section 5)
  - parallel_track: hsk1-tutor
  - scope: course/groups.json groups me-and-you, greetings, people, very-also-all and numbers carry examples, a story and questions written without a native speaker. Spots to check first: 认识你们，高兴！ (a bare 高兴 without 很, which comes in group 4), 对不起，请问！, 我见他。, 我们再见他吧。, 你高兴一点儿。, 我好一点儿。 and 小朋友不是学生。 Set reviewedBy and reviewedOn on each group once read; correct whatever sounds wrong.
  - acceptance:
    - reviewedBy and reviewedOn are set for the five groups, or each correction is made
    - the coverage page's review list no longer names them
  - stop_rule: the five groups; later groups get their own review leaf.
  - repro: open /coverage: the five groups are listed as waiting for a native-speaker review.

- [ ] TODO-6707: Write word groups 16 to 20: routine, food, meals, wants, shopping
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor content gaps (docs/Hsk1ContentGaps.md; slice of TODO-6562)
  - parallel_track: hsk1-tutor
  - scope: The work of TODO-6561 for daily-routine, food-drink, meals-liking, wants-abilities and shopping (55 words, 29 picture words): sentences in all three bands, a story, 2 or 3 questions, the 29 pictures, `contentComplete: true`.
  - acceptance:
    - the five groups are `contentComplete` and the course check reports 0 problems
    - `--gaps` shows every picture of these groups drawn
  - stop_rule: these five groups, at most one commit per group when the pictures make a commit large; next is TODO-6708.
  - repro: `python3 scripts/check_hsk1_course.py --gaps` lists daily-routine to shopping with 0/0/0 sentences and no story.

- [ ] TODO-6708: Write word groups 21 to 25: towns, locations, getting around, school years
  - owner: ai
  - status: deferred
  - deferred_reason: waits for TODO-6707
  - created_at: 2026-12-04
  - phase: HSK 1 tutor content gaps (docs/Hsk1ContentGaps.md; slice of TODO-6562)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6707
  - scope: The work of TODO-6561 for places-town, where-things-are, here-there, getting-around and school-years (48 words, 23 picture words): sentences in all three bands, a story, 2 or 3 questions, the 23 pictures, `contentComplete: true`.
  - acceptance:
    - the five groups are `contentComplete` and the course check reports 0 problems
  - stop_rule: these five groups; next is TODO-6709.
  - repro: `python3 scripts/check_hsk1_course.py --gaps` lists places-town to school-years with 0/0/0 sentences and no story.

- [ ] TODO-6709: Write word groups 26 to 29: class, work and leisure, describing, weather and health
  - owner: ai
  - status: deferred
  - deferred_reason: waits for TODO-6708
  - created_at: 2026-12-04
  - phase: HSK 1 tutor content gaps (docs/Hsk1ContentGaps.md; slice of TODO-6562)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6708
  - scope: The work of TODO-6561 for class-writing, work-leisure, describing and weather-health (36 words, 21 picture words): sentences in all three bands, a story, 2 or 3 questions, the 21 pictures, `contentComplete: true`. With this the groups are 29 of 29 complete and TODO-6562 closes.
  - acceptance:
    - all 29 groups are `contentComplete` and the course check reports 0 problems
    - `--gaps` shows 124 of 124 pictures drawn
  - stop_rule: these four groups.
  - repro: `python3 scripts/check_hsk1_course.py --gaps` lists class-writing to weather-health with 0/0/0 sentences and no story.

- [ ] TODO-6710: Slot rules for the words of groups 6 to 14
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor content gaps (docs/Hsk1ContentGaps.md; slice of TODO-6620)
  - parallel_track: hsk1-tutor
  - scope: course/slots.json has no rule for 83 of the 92 words of groups 6 to 14 (this-and-that to clock-time; counting-things lacks 口 些 第 一半 遍). Write rules for the words the grader would otherwise call unsure: demonstratives, question words, 的, measure words and the nouns that take them, names and languages, family words, time and date words. Follow TODO-6620's scope and keep every rule passing the course check.
  - acceptance:
    - `--gaps` shows at most the words that are only ever given words in frames as having no rule, for these groups
    - `python3 scripts/check_hsk1_course.py` reports 0 problems
  - stop_rule: groups 6 to 14.
  - repro: `python3 scripts/check_hsk1_course.py --gaps`, the slots.json table: this-and-that 10 of 10, questions 9 of 9, family 12 of 13, days-dates 14 of 14.

- [ ] TODO-6711: Slot rules for the words of groups 15 to 22
  - owner: ai
  - status: deferred
  - deferred_reason: waits for the content of these groups (TODO-6706 to TODO-6708) and TODO-6710
  - created_at: 2026-12-04
  - phase: HSK 1 tutor content gaps (docs/Hsk1ContentGaps.md; slice of TODO-6620)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6710
  - scope: 76 of the 86 words of groups 15 to 22 (everyday-actions to where-things-are) have no rule: 听 来 住 工作 学习 了, the routine verbs, the food and drink nouns, 喜欢 爱, 想 要 会 能 可以, shopping words and prices, place nouns and 在 上 下 里 前 后 外 边. Write them as in TODO-6620.
  - acceptance:
    - `--gaps` shows at most the words that are only ever given words in frames as having no rule, for these groups
    - `python3 scripts/check_hsk1_course.py` reports 0 problems
  - stop_rule: groups 15 to 22.
  - repro: `python3 scripts/check_hsk1_course.py --gaps`, the slots.json table: daily-routine 13 of 13, food-drink 12 of 12, places-town 10 of 10.

- [ ] TODO-6712: Slot rules for the words of groups 23 to 29
  - owner: ai
  - status: deferred
  - deferred_reason: waits for the content of these groups (TODO-6708, TODO-6709) and TODO-6711
  - created_at: 2026-12-04
  - phase: HSK 1 tutor content gaps (docs/Hsk1ContentGaps.md; slice of TODO-6620)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6711
  - scope: none of the 64 words of groups 23 to 29 (here-there to weather-health) has a rule: 这里 那儿 and the side words, 车 到 回 坐, school and class words, 公司 上班 唱 玩, the describing words 大 小 多 少 慢 新, weather and illness words. Write them as in TODO-6620.
  - acceptance:
    - `--gaps` shows at most the words that are only ever given words in frames as having no rule, for these groups
    - `python3 scripts/check_hsk1_course.py` reports 0 problems
  - stop_rule: groups 23 to 29; closes TODO-6620 together with TODO-6710 and TODO-6711.
  - repro: `python3 scripts/check_hsk1_course.py --gaps`, the slots.json table: here-there 12 of 12 to weather-health 9 of 9.


- [ ] TODO-6715: Sentence templates for time, quality, measure, place and modal slots
  - owner: ai
  - status: deferred
  - deferred_reason: needs the slot rules of TODO-6710 to TODO-6712 for the words these templates use
  - created_at: 2026-12-04
  - phase: HSK 1 tutor content gaps (docs/Hsk1SentencePracticePlan.md section 7; docs/Hsk1ContentGaps.md)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6710
  - scope: course/templates.json has 14 templates whose slots use only person, drink, food, number, place and animal; 19 of the 25 grading categories (time, quality, measure, object, locative, modal, question, quantity and others) fill no template slot, so a word of those categories gets a written sentence or none. Add about 10 templates (for example `[person] [time] 去 [place]`, `[person] 很 [quality]`, `[person] 想 [action]`, `[person] 在 [place]`, `[number][measure][object]`) with English, a band and the patterns, each passing the template check of scripts/check_hsk1_course.py (at least three right fills, none refused by a slot rule).
  - acceptance:
    - `--gaps` shows at most 12 grading categories with no template slot
    - the template check reports 0 problems
  - stop_rule: about 10 templates; each is reviewed once.
  - repro: `python3 scripts/check_hsk1_course.py --gaps`, templates.json: slots by category lists 6 categories and "grading categories no template slot uses" 19 of 25.

- [ ] TODO-6716: A native speaker reads word groups 6 to 29 and fills reviewed_by
  - owner: human
  - status: deferred
  - deferred_reason: needs a native speaker of Mandarin, and the groups' content (TODO-6561, TODO-6706 to TODO-6709)
  - created_at: 2026-12-04
  - phase: HSK 1 tutor content gaps (docs/Hsk1WordGroupsPlan.md section 5; follow-up of TODO-6563)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6709
  - scope: TODO-6563 says later groups get their own review leaf. When groups 6 to 29 are written, a native speaker reads their sentences, stories and questions, the usage notes of TODO-6713 and TODO-6714 and the sentence tags (TODO-6612), corrects what sounds wrong and sets reviewedBy and reviewedOn on each group.
  - acceptance:
    - reviewedBy and reviewedOn are set for groups 6 to 29, or each correction is made
  - stop_rule: groups 6 to 29; do not start before their content is complete.
  - repro: `python3 scripts/check_hsk1_course.py --gaps`: "groups read by a native speaker" is 0 of 29.

- [ ] TODO-6555: Vocabulary entries carry a part of speech and the introduction page shows it
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor word groups (found implementing TODO-6500)
  - parallel_track: hsk1-tutor
  - scope: docs/Hsk1WordGroupsPlan.md section 2 asks the word page for the part of speech beside the meaning, but course/vocabulary.json has no such field, so the page of TODO-6500 shows the meaning only. Add an optional `pos` field (noun, verb, adjective, adverb, pronoun, measure word, particle, number, conjunction, ... a small checked set) to `VocabEntry`, load it, validate it in course_check, fill it for the entries of groups 1 to 5 (the rest when their group's content is written) and show it on the introduction page under the meaning.
  - acceptance:
    - course_check refuses an unknown `pos` value
    - web_check: the page of 学生 says noun, and a word without `pos` shows none
  - stop_rule: the field, its check, groups 1 to 5 and the display; the other groups are filled with their content leaves.
  - repro: open /word?w=11 (学生): the page has no part of speech.

- [ ] TODO-6620: Slot rules for the words of groups 6 to 29
  - owner: ai
  - status: deferred
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (docs/Hsk1SentencePracticePlan.md; follow-up of TODO-6583)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6588
  - scope: course/slots.json covers the content words of groups 1 to 5 and the verbs 是 在 有 喝 吃 看 去 想 要 买 叫 做 (TODO-6583). Add rules for the words of the later groups as their content lands (nouns that take measure words, 喜欢 学习 工作 住 听 说 写 来 到 回 给 问, time words, place words, 的 了 呢), and approve flagged pairs into course/approved_pairs.json once a reviewer has read them. Every rule must pass scripts/check_hsk1_course.py, which also fails a rule that refuses a pair the course's own sentences use.
  - acceptance:
    - every word of a group with `contentComplete` has a rule for the side its part of speech needs, or is only ever a given word in frames
    - scripts/check_hsk1_course.py reports 0 problems
  - stop_rule: the rules for the groups whose content is complete; later groups follow their content leaves.
  - repro: a frame for 喜欢 or 学习 has no rule, so every filler is unsure.

- [ ] TODO-6615: The word buttons of an order question do nothing without the script
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (found while doing TODO-6585)
  - parallel_track: hsk1-tutor
  - scope: web_tutor.prime `write_answer_controls` writes the chips of an `order` item as `type="button"` buttons that only the script (web_script.prime) turns into appends to the answer field, although the file header, docs/Hsk1SentencePracticePlan.md section 5 and web_check say the field works alone without the script. Without the script a chip does nothing. Give the chips the same no-script path as the sentence tiles of TODO-6585 (submit buttons that post to /tutor/tile and show the question again with the word appended), or build the order question on the tiles themselves, and keep the script's append.
  - acceptance:
    - web_check: with the script off, tapping a chip of an order question adds its word to the answer, and Check grades it
    - a chip tap in a placement or assessment question does not reveal feedback
  - stop_rule: order questions' chips only.
  - repro: open /tutor on a skill with an order item (for example A1-r1 after a miss), run with scripts disabled and tap a chip: the answer field stays empty.

- [ ] TODO-6616: optcpp reports "cannot resolve struct layout: Course" for a call argument `f(x).view()` inside a function that takes a Course
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: Compiler bug found while doing TODO-6585 (same family as TODO-6526, TODO-6557, TODO-6558)
  - parallel_track: optcpp-struct-layout
  - scope: `page.attribute("value", built_text(slots).view())` in `write_tiles_input` (examples/apps/hsk1_tutor/web_tutor.prime, which takes `[Course] course`) made `primec --emit=optcpp main.prime` stop with "optimized C++ backend cannot resolve struct layout: Course" at that argument; binding the String to a local first (`[String] builtValue{built_text(slots)}`) compiles. The error names the wrong struct and the argument, not the real cause (a view of a temporary String in a function with a Course parameter). Find the cause, fix it or give the real diagnostic.
  - acceptance:
    - a small repro with a temporary `.view()` argument in a function that takes a struct parameter compiles with optcpp
  - stop_rule: this one pattern; the other layout bugs have their own leaves.
  - repro: in the pre-fix tree of the commit that added engine_tiles.prime, `cd examples/apps/hsk1_tutor && primec --emit=optcpp main.prime -o x.cpp` with the local binding replaced by the inline `built_text(slots).view()` argument.

- [ ] TODO-6670: optcpp "cannot resolve struct layout: Course" appears on call-result method calls that compiled before an unrelated call was added
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: Compiler bug found while doing TODO-6586 (same family as TODO-6616)
  - parallel_track: optcpp-struct-layout
  - scope: adding a call that passes a Course (`item_tile_count_at(learner, app.course, index)`) to the `/tutor/tile` lambda of examples/apps/hsk1_tutor/main.prime made `primec --emit=optcpp main.prime` fail at `request.formParam("built").view()` and then, one fix at a time, at `request.formParam("quiet").count()` (main.prime) and `slot_join(...).view()` in `slot_tiles` (engine_slot_frames.prime), all of which compiled before the change. Each was cleared by binding the temporary to a local. The error depends on what else is compiled, so the rule that triggers it is not the one TODO-6616 names. Find the rule, fix it or give the real diagnostic.
  - acceptance:
    - the pre-fix tree of the commit that added engine_distractors.prime compiles with optcpp without the local bindings
  - stop_rule: this family of temporary-receiver calls; no app changes.
  - repro: in that commit, undo the `builtText`, `shuffleKey` bindings and the `pending_tile_count` helper in main.prime and engine_slot_frames.prime, then `cd examples/apps/hsk1_tutor && primec --emit=optcpp main.prime -o x.cpp`.

- [ ] TODO-6590: Picture frame: fill the slots to match the word's picture
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (docs/Hsk1SentencePracticePlan.md; owner's direction, 2026-12-04)
  - parallel_track: hsk1-tutor
  - scope: docs/Hsk1SentencePracticePlan.md section 3, frame I: the word's picture with ＿＿ 喝 ＿＿; each picture lists the fillers that match it (a person drinking tea: 茶, 水). Only for words with a picture.
  - acceptance:
    - web_tutor_check: a filler that matches the picture is right, one that fits the slot but not the picture is wrong
  - stop_rule: frame I.
  - repro: the pictures are shown but never used in a question.

- [ ] TODO-6591: The word run: from introduction to sentences, stopping early and stepping down
  - owner: ai
  - status: blocked
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (docs/Hsk1SentencePracticePlan.md; owner's direction, 2026-12-04)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6571, TODO-6587
  - scope: docs/Hsk1SentencePracticePlan.md section 2. Practise this word runs: introduction if new, recognize, recall (both skipped when not due and passed), gap, slot, build, transfer; it ends after two right sentence steps in a row; a miss inserts the next easier step (typed build, tiles, slot, gap) and grades the use track Again. Builds on TODO-6571's word run (Next stays on words).
  - acceptance:
    - web_tutor_check: a run for a known word starts with sentences; a miss steps down; two rights end the run
  - stop_rule: the run's sequence.
  - repro: practising a word only asks for the word itself.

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

- [ ] TODO-6594: Own sentence at the top level, never evidence
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (docs/Hsk1SentencePracticePlan.md; owner's direction, 2026-12-04)
  - parallel_track: hsk1-tutor
  - scope: docs/Hsk1SentencePracticePlan.md section 3, frame J: at use mastery, an optional "Write a sentence with 喝". The tutor checks that the word is there and every word is taught, runs the slot grader on the neighbours of the word, and otherwise uses the unsure path with model sentences and the flag. It records no evidence.
  - acceptance:
    - web_tutor_check: an own sentence with an untaught word is refused with a reason; one with only taught words is accepted or unsure; no track changes
  - stop_rule: frame J.
  - repro: a learner who knows a word has no way to try it freely.


- [ ] TODO-6650: Slot frames for time words and for words whose neighbours are other little words
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (docs/Hsk1SentencePracticePlan.md; follow-up of TODO-6588)
  - parallel_track: hsk1-tutor
  - scope: engine_slot_frames.prime offers B to E only to actions, modals, measure words, nouns and describing words. Time words get the sentence-initial slot of plan section 3 ("今天 ＿＿ 喝 ＿＿"), and particles stay with A, F and G. Time words need slot rules (course/slots.json) for the side after them first.
  - acceptance:
    - engine_check: a met time word with a rule gets a frame whose trial filling grades right; a particle gets none
  - stop_rule: time words only.
  - repro: practise 今天 on the use track: it gets the gap and then the build, never a slot frame.

- [ ] TODO-6652: Slot frame search runs again on every request; keep it per turn
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (docs/Hsk1SentencePracticePlan.md; follow-up of TODO-6588)
  - parallel_track: hsk1-tutor
  - scope: slot_frame_for_stage trial-fills up to four candidate kinds against the met words, and use_tile_count, the card, the tile route and the grader each call it again. Keep the pick and the tiles in the learner state for the turn (or memoise per request) so a turn costs one search, and measure a request on a learner who has met all 309 words.
  - acceptance:
    - a request that shows or grades a slot question searches once; the measured time on a full vocabulary is written in the leaf's result
  - stop_rule: the memo and the measurement.
  - repro: a learner with every word met opens a slot question: the search runs about five times per tile tap.

- [ ] TODO-6556: Contrast pairs for the words that cannot be drawn
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor word groups (found implementing TODO-6500)
  - parallel_track: hsk1-tutor
  - scope: docs/Hsk1WordGroupsPlan.md section 2: a word marked `contrast` (的, 了, 也, 很, 都, 吗 ... 185 entries) gets a contrast pair on its page instead of a picture (我是学生 / 我也是学生), but the course data has no field for the pair, so TODO-6500 shows only the examples for those words. Add `contrast` to the entry or the group (two lines, each segmented like a sentence, with meanings), validate it against the building order, show it on the page for contrast words, and write the pairs of groups 1 to 5. (The name-token half is done in TODO-6502: a name is written `~王:wáng`, the course check requires its pinyin and the word page shows it.) The pairs of groups 1 to 5 stay open here.
  - acceptance:
    - web_check: the page of 也 shows a pair with pinyin and meaning on tap; a picture word shows none
    - course_check refuses a pair that uses a word outside the building order
  - stop_rule: the data field, the check, the display and groups 1 to 5; later groups with their content.
  - repro: open /word?w=N for 也: no contrast pair is shown, only the group's examples (none yet).

- [ ] TODO-6557: `f(course, g(course)).count()` on a String call result fails VM lowering with "cannot resolve struct layout: Course"
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: vm-lowering (found implementing TODO-6500; the same family as TODO-6526)
  - parallel_track: vm-lowering
  - scope: in examples/apps/hsk1_tutor/web_tutor_check.prime a check wrote `c.expect(group_intro_view(course, new_learner(course)).count() == 0, "...")`, where `group_intro_view([Course] course, [Learner] learner)` returns a `String`; `primevm` stopped with `VM lowering error: vm backend cannot resolve struct layout: Course [PSC2001]` at the call. Binding the learner and the result first (`[Learner] outside{new_learner(course)}`, `[String] none{group_intro_view(course, outside)}`, `none.count()`) lowers and runs. TODO-6526 is the same message for a field of a call result; this is a method call on a call result whose argument is itself a call taking the struct. Re-check on a current build, then fix the lowering or give a diagnostic that names the cause; close TODO-6526 with it when one fix covers both.
  - acceptance:
    - the repro lowers and runs, or fails with a diagnostic that names the real limit
    - focused tests only
  - stop_rule: this lowering failure and TODO-6526's, no change to struct layout.
  - repro: in check_group_batches of web_tutor_check.prime put the one-line form back (`group_intro_view(course, new_learner(course)).count() == 0`), then `primevm examples/apps/hsk1_tutor/web_tutor_check.prime` from the repository root.

- [ ] TODO-6558: `primec --emit=optcpp` cannot resolve struct layout: Course for a struct field passed as an argument or a call result used as an argument
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: vm-lowering (found implementing TODO-6500; the same family as TODO-6526 and TODO-6557, in the optcpp backend)
  - parallel_track: vm-lowering
  - scope: two shapes failed `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` with `optimized C++ backend cannot resolve struct layout: Course [PSC2001]` although the VM ran them: (1) in a route lambda, `group_index(app.course.groups, request.queryParam("id").view())`, a vector field of a `Reference<HskApp>` field passed as an argument (worked around with `group_position(app.course, id)`); (2) in `group_intro_view` of web_tutor-side code, `word_intro_page(course, index, batch_eyebrow(group, ...).view(), true, if(last, then() { "a" }, else() { "b" }), step)`, a call with a struct argument whose other arguments are a call result and an `if` expression (worked around by binding both first). Re-check on a current build, then fix the lowering or diagnose the cause.
  - acceptance:
    - both shapes lower in optcpp and on the VM, or fail with a diagnostic that names the limit
  - stop_rule: these lowering failures; no change to struct layout.
  - repro: in main.prime's /group route put back `group_index(app.course.groups, request.queryParam("id").view())`, then `primec --emit=optcpp main.prime -o <out>` from examples/apps/hsk1_tutor.

- [ ] TODO-6463: The VM's `pow` and `exp` are far off for ordinary arguments
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (found writing FSRS-6, TODO-6461)
  - parallel_track: math-accuracy
  - scope: `/std/math/pow` on the VM is wrong by several percent for ordinary f64 arguments, and `exp` is only good to about 1e-7 relative: `pow(16.0f64, 0.5f64)` is 3.7203 (not 4), `pow(14.826904f64, 0.2629f64)` is 1.9665 (not 2.0317), `pow(14.826904f64, 1.0f64)` is 13.0947 (not 14.8269), `exp(1.8722f64)` is 6.502586 vs 6.502586365. `exp(log(x) * y)` built from the VM's own `exp` and `log` gives 3.999998 for the same 16^0.5, so the pow lowering is the weak part. The spec calls these "fast approximations"; an error of 7% on `pow(16, 0.5)` is not within any tolerance a caller can plan for, and it differs from the C++ emitters, so a program gives different numbers on the VM and in the optcpp deploy build. The HSK 1 tutor works around it with its own `fsrs_exp`, `fsrs_log` and `fsrs_pow` (engine_fsrs.prime). Make `pow` accurate to a few ulp for finite positive bases (or document and diagnose the domain it supports) and tighten `exp`, `log`, `exp2`, `log2` and `log10` to the same bound on the VM and native backends.
  - acceptance:
    - the repro prints 4.0 on the VM and matches the C++ baseline within 4 ulp
    - a conformance test pins `pow` and `exp` over a range of bases and exponents
    - docs/spec/host-and-core-library.md states the accuracy bound
  - stop_rule: pow, exp and log accuracy on the VM and native; other math functions get their own leaf.
  - repro: `import /std/math/*` `[int effects(none)] main() { [f64] r{pow(16.0f64, 0.5f64)}  if(r > 3.999f64 && r < 4.001f64) { return(0) }  return(1) }` with `primevm`: exits 1 (the value is 3.7203).

- [ ] TODO-6526: `f(course, x).field.count()` on a call result fails VM lowering with "cannot resolve struct layout: Course"
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor (found while implementing TODO-6507)
  - parallel_track: vm-lowering
  - scope: in examples/apps/hsk1_tutor/engine_check.prime a check function with a `[Course]` parameter that wrote `if(skill_probe(course, item, 1).labels.count() < probe_minimum())` failed `primevm` with `VM lowering error: vm backend cannot resolve struct layout: Course [PSC2001]`; binding the result first (`[ProbeChoices] shown{skill_probe(course, item, 1)}` then `shown.labels.count()`) lowers and runs. It looks like the family of TODO-6432 (field access on an inlined call), here a field of a call result whose callee takes the struct. The shared primevm predates later compiler fixes, so first re-check the repro on a current build; if it still fails, fix the lowering or give a diagnostic that names the cause.
  - acceptance:
    - the repro lowers and runs, or fails with a diagnostic that names the real limit
    - focused tests only (the owner's machine is slow)
  - stop_rule: this one lowering failure; no change to how structs are laid out.
  - repro: in check_probe_items of engine_check.prime replace the local `shown` of the last loop by `skill_probe(course, item, 1).labels.count()` inline, then `primevm examples/apps/hsk1_tutor/engine_check.prime` from the repository root.

- [ ] TODO-6464: A plain float literal stays `f32` in an `f64` context and silently loses digits
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (found writing FSRS-6, TODO-6461)
  - parallel_track: literal-inference
  - scope: the surface rule is plain literals with the type taken from context (`[i64] n{5}`), but a float literal always defaults to `f32`: `[f64] y{0.1}` compiles and holds 0.1 rounded to `f32`, so `y == 0.1f64` is false; `return(0.5)` in an `[f64]` function is a "return type mismatch: expected f64"; and `r * 10.0` with `r` an `f64` is "unsupported operand types for multiply". The first form loses digits without a diagnostic, which is worse than the errors. Give a float literal the type its context asks for (binding, argument, return, operand of an `f64`), as integer literals already get, or reject the silent `f32` widening. The HSK 1 tutor's FSRS-6 weights (engine_fsrs.prime) have to be spelled `0.212f64` because of it, against the surface-style rule of no literal suffixes.
  - acceptance:
    - the repro returns 0 on the VM and optcpp
    - `[f64] y{0.1}`, an f64 argument `f(0.2)`, an f64 return `return(0.5)` and `r * 10.0` compile without suffixes
    - a test pins each form; docs/spec/literals-and-composite-construction.md describes the rule
  - stop_rule: float literal typing from context; integer literals are TODO-6439.
  - repro: `[int effects(none)] main() { [f64] y{0.1}  [f64] z{0.1f64}  if(y == z) { return(0) }  return(1) }` with `primevm`: exits 1.

- [ ] TODO-6408: Every word the HSK 1 course teaches has a graded item, and 也 and 都 are practised
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (found by TODO-6401)
  - parallel_track: hsk1-tutor
  - depends_on: TODO-6401
  - scope: the coverage report of examples/apps/hsk1_tutor/course_check.prime lists 29 `gap vocabulary-not-practised` words (爸爸, 哪, 看, 听, 会, 住, 工作, the social formulas 谢谢 不客气 对不起 没关系 再见 高兴, 中国, 大, 小 and others) and the grammar gap `G-ye-dou` (也 and 都). Write checks, a remediation and withheld items for them in the item files of their skill (greetings: A1; 看 听 住 工作: G1; 会: G4; 大 小 多 少: A2; 也 都: G1 or G2), each only with words their lesson introduced, and keep every skill's invariants. Read the gap list from `primevm examples/apps/hsk1_tutor/course_check.prime`.
  - acceptance:
    - the report has no `vocabulary-not-practised` gap and no `grammar` gap for the words of the lessons that exist; the course check exits 0
    - the test case that expects `gap grammar G-ye-dou` in tests/unit/backend_host/test_hsk1_course.cpp is changed to the new gap list (or to none)
    - full release gate green
  - stop_rule: the words that are already taught; new vocabulary is TODO-6409.

- [ ] TODO-6409: The HSK 1 course teaches and practises the syllabus entries the inventory adds
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (found by TODO-6401)
  - parallel_track: hsk1-tutor
  - depends_on: TODO-6407, TODO-6473, TODO-6474, TODO-6475, TODO-6476, TODO-6477
  - scope: TODO-6407 completed the inventory (309 entries: 300 syllabus words and 9 outside; 51 grammar points, 15 tasks, 246 recognition characters, all verified). Add lessons (introducing the new words by topic: family, daily actions, places, food, weather, time, shopping) and graded items to examples/apps/hsk1_tutor/course/lessons.json and the items_*.json files until the coverage report has no gap. Count of the words no lesson teaches yet is in `primevm examples/apps/hsk1_tutor/course_check.prime` (`gap vocabulary-not-taught`); the tags of the new words are time, daily actions, people, descriptions, food, school, location, numbers, social, family, questions, things, places, reference, travel, shopping, wants, measure words, weather, leisure, work, health. The audit also lists the grammar points, tasks and recognition characters (`gap character`) no graded item uses. Umbrella: split by topic into TODO-6470 (family and people), TODO-6471 (daily actions and things), TODO-6472 (places, location, travel), TODO-6473 (food, measure words, shopping), TODO-6474 (time, numbers, weather), TODO-6475 (school and work), TODO-6476 (health, leisure, wants) and TODO-6477 (descriptions, questions, reference, social); the grammar points, tasks and recognition characters that remain are a follow-up after these close. 2026-12-03: TODO-6470 to 6472 landed; 6473 to 6477 are deferred in favour of the word groups of docs/Hsk1WordGroupsPlan.md.
  - acceptance:
    - the coverage report lists no `vocabulary-not-taught` or `vocabulary-not-practised` gap; the course check exits 0
    - full release gate green
  - stop_rule: closes when the eight slice leaves are done; the vocabulary gap lines are the check. The 27 already-taught words no item practises are TODO-6408.

- [ ] TODO-6473: The HSK 1 course teaches and practises the food, measure words and shopping words
  - owner: ai
  - status: deferred
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (slice of TODO-6409)
  - parallel_track: hsk1-tutor
  - depends_on: TODO-6407
  - notes: 2026-12-03, deferred: the owner chose to teach words in ordered topic groups with introduction pages and stories (docs/Hsk1WordGroupsPlan.md); these words are taught by the group content leaves (TODO-6502 and the group leaves after it). Close this leaf when those groups cover its words.
  - scope: the words (from the `gap vocabulary-not-taught` and `gap vocabulary-not-practised` lines of `primevm examples/apps/hsk1_tutor/course_check.prime`) are food: 包子 菜 饭 好吃 鸡蛋 饺子 面包 面条儿 牛奶 水果 晚饭 午饭 早饭 做饭; measure words: 件 口 些 只; shopping: 贵 卖 便宜 元. Add a food and meals lesson under A2, a measure-word lesson under Q2 and a shopping lesson under Q4 to course/lessons.json, and graded checks (reading, typed and order items, no audio-only ones) and a remediation item per lesson to the items_*.json file of the skill, each only with words introduced by its lesson or earlier, natural sentences, accurate pinyin and a gloss, and every reasonable accepted variant of a typed answer. Keep every skill's invariants (checks, remediation, withheld) and the TODO-6459 rule (no lesson example is the exact answer of a check that follows). Update the pinned counts in load_check.prime and the coverage expectations in tests/unit/backend_host/test_hsk1_course.cpp.
  - acceptance:
    - the coverage report lists none of these words under `vocabulary-not-taught` or `vocabulary-not-practised`; the six hsk1_tutor checks (course, load, engine, web, web_tutor, assessment) exit 0
    - the test case pinning the coverage numbers in tests/unit/backend_host/test_hsk1_course.cpp matches the new report
    - full release gate green
  - repro: `primevm examples/apps/hsk1_tutor/course_check.prime` run from the repository root prints a `gap vocabulary-not-taught` line for each of these words (and the matching `gap vocabulary-not-practised` line).
  - stop_rule: these words only; the other slices are the sibling leaves under TODO-6409; no engine or UI changes.

- [ ] TODO-6474: The HSK 1 course teaches and practises the time, numbers and weather words
  - owner: ai
  - status: deferred
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (slice of TODO-6409)
  - parallel_track: hsk1-tutor
  - depends_on: TODO-6407
  - notes: 2026-12-03, deferred: the owner chose to teach words in ordered topic groups with introduction pages and stories (docs/Hsk1WordGroupsPlan.md); these words are taught by the group content leaves (TODO-6502 and the group leaves after it). Close this leaf when those groups cover its words.
  - scope: the words (from the `gap vocabulary-not-taught` and `gap vocabulary-not-practised` lines of `primevm examples/apps/hsk1_tutor/course_check.prime`) are time: 白天 分 分钟 后 今年 明年 年 去年 日 时候 时间 天 晚 晚上 小时 星期日 星期天 早 早上 中午; numbers: 百 半 第 千 一半; weather: 下雨 雪 雨. Add two time lessons under Q3 (days and years; parts of the day and minutes), a numbers lesson under Q1 and a weather lesson under A2 to course/lessons.json, and graded checks (reading, typed and order items, no audio-only ones) and a remediation item per lesson to the items_*.json file of the skill, each only with words introduced by its lesson or earlier, natural sentences, accurate pinyin and a gloss, and every reasonable accepted variant of a typed answer. Keep every skill's invariants (checks, remediation, withheld) and the TODO-6459 rule (no lesson example is the exact answer of a check that follows). Update the pinned counts in load_check.prime and the coverage expectations in tests/unit/backend_host/test_hsk1_course.cpp.
  - acceptance:
    - the coverage report lists none of these words under `vocabulary-not-taught` or `vocabulary-not-practised`; the six hsk1_tutor checks (course, load, engine, web, web_tutor, assessment) exit 0
    - the test case pinning the coverage numbers in tests/unit/backend_host/test_hsk1_course.cpp matches the new report
    - full release gate green
  - repro: `primevm examples/apps/hsk1_tutor/course_check.prime` run from the repository root prints a `gap vocabulary-not-taught` line for each of these words (and the matching `gap vocabulary-not-practised` line).
  - stop_rule: these words only; the other slices are the sibling leaves under TODO-6409; no engine or UI changes.

- [ ] TODO-6475: The HSK 1 course teaches and practises the school and work words
  - owner: ai
  - status: deferred
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (slice of TODO-6409)
  - parallel_track: hsk1-tutor
  - depends_on: TODO-6407
  - notes: 2026-12-03, deferred: the owner chose to teach words in ordered topic groups with introduction pages and stories (docs/Hsk1WordGroupsPlan.md); these words are taught by the group content leaves (TODO-6502 and the group leaves after it). Close this leaf when those groups cover its words.
  - scope: the words (from the `gap vocabulary-not-taught` and `gap vocabulary-not-practised` lines of `primevm examples/apps/hsk1_tutor/course_check.prime`) are school: 大学 大学生 读 读书 汉语 汉字 课 上课 上学 同学 问题 下课 小学 小学生 写 学 中文 中学 中学生 字; work: 公司 上班 下班. Add a school people and places lesson under V2, a study verbs lesson under G1 and a work lesson under A2 to course/lessons.json, and graded checks (reading, typed and order items, no audio-only ones) and a remediation item per lesson to the items_*.json file of the skill, each only with words introduced by its lesson or earlier, natural sentences, accurate pinyin and a gloss, and every reasonable accepted variant of a typed answer. Keep every skill's invariants (checks, remediation, withheld) and the TODO-6459 rule (no lesson example is the exact answer of a check that follows). Update the pinned counts in load_check.prime and the coverage expectations in tests/unit/backend_host/test_hsk1_course.cpp.
  - acceptance:
    - the coverage report lists none of these words under `vocabulary-not-taught` or `vocabulary-not-practised`; the six hsk1_tutor checks (course, load, engine, web, web_tutor, assessment) exit 0
    - the test case pinning the coverage numbers in tests/unit/backend_host/test_hsk1_course.cpp matches the new report
    - full release gate green
  - repro: `primevm examples/apps/hsk1_tutor/course_check.prime` run from the repository root prints a `gap vocabulary-not-taught` line for each of these words (and the matching `gap vocabulary-not-practised` line).
  - stop_rule: these words only; the other slices are the sibling leaves under TODO-6409; no engine or UI changes.

- [ ] TODO-6476: The HSK 1 course teaches and practises the health, leisure and wants words
  - owner: ai
  - status: deferred
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (slice of TODO-6409)
  - parallel_track: hsk1-tutor
  - depends_on: TODO-6407
  - notes: 2026-12-03, deferred: the owner chose to teach words in ordered topic groups with introduction pages and stories (docs/Hsk1WordGroupsPlan.md); these words are taught by the group content leaves (TODO-6502 and the group leaves after it). Close this leaf when those groups cover its words.
  - scope: the words (from the `gap vocabulary-not-taught` and `gap vocabulary-not-practised` lines of `primevm examples/apps/hsk1_tutor/course_check.prime`) are health: 医生 病 看病 生病; leisure: 唱 电影 歌 玩; wants: 不要 觉得 可以. Add a health lesson and a leisure lesson under A2 and a wants and permission lesson under G4 to course/lessons.json, and graded checks (reading, typed and order items, no audio-only ones) and a remediation item per lesson to the items_*.json file of the skill, each only with words introduced by its lesson or earlier, natural sentences, accurate pinyin and a gloss, and every reasonable accepted variant of a typed answer. Keep every skill's invariants (checks, remediation, withheld) and the TODO-6459 rule (no lesson example is the exact answer of a check that follows). Update the pinned counts in load_check.prime and the coverage expectations in tests/unit/backend_host/test_hsk1_course.cpp.
  - acceptance:
    - the coverage report lists none of these words under `vocabulary-not-taught` or `vocabulary-not-practised`; the six hsk1_tutor checks (course, load, engine, web, web_tutor, assessment) exit 0
    - the test case pinning the coverage numbers in tests/unit/backend_host/test_hsk1_course.cpp matches the new report
    - full release gate green
  - repro: `primevm examples/apps/hsk1_tutor/course_check.prime` run from the repository root prints a `gap vocabulary-not-taught` line for each of these words (and the matching `gap vocabulary-not-practised` line).
  - stop_rule: these words only; the other slices are the sibling leaves under TODO-6409; no engine or UI changes.

- [ ] TODO-6477: The HSK 1 course teaches and practises the descriptions, questions, reference and social words
  - owner: ai
  - status: deferred
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (slice of TODO-6409)
  - parallel_track: hsk1-tutor
  - depends_on: TODO-6407
  - notes: 2026-12-03, deferred: the owner chose to teach words in ordered topic groups with introduction pages and stories (docs/Hsk1WordGroupsPlan.md); these words are taught by the group content leaves (TODO-6502 and the group leaves after it). Close this leaf when those groups cover its words.
  - scope: the words (from the `gap vocabulary-not-taught` and `gap vocabulary-not-practised` lines of `primevm examples/apps/hsk1_tutor/course_check.prime`) are descriptions: 对 非常 还 好看 好听 好玩儿 忙 漂亮 新 一点儿 一些 有点儿 真; questions: 哪个 哪里 哪些 怎么 怎么样; reference: 那个 那些 有的 有些 这个 这些; social: 爱 吧 见 没事 请问 喂. Add a descriptions lesson under G1, a question-words lesson under G2, a this-one/that-one lesson under L1 and a social formulas lesson under A1 to course/lessons.json, and graded checks (reading, typed and order items, no audio-only ones) and a remediation item per lesson to the items_*.json file of the skill, each only with words introduced by its lesson or earlier, natural sentences, accurate pinyin and a gloss, and every reasonable accepted variant of a typed answer. Keep every skill's invariants (checks, remediation, withheld) and the TODO-6459 rule (no lesson example is the exact answer of a check that follows). Update the pinned counts in load_check.prime and the coverage expectations in tests/unit/backend_host/test_hsk1_course.cpp.
  - acceptance:
    - the coverage report lists none of these words under `vocabulary-not-taught` or `vocabulary-not-practised`; the six hsk1_tutor checks (course, load, engine, web, web_tutor, assessment) exit 0
    - the test case pinning the coverage numbers in tests/unit/backend_host/test_hsk1_course.cpp matches the new report
    - full release gate green
  - repro: `primevm examples/apps/hsk1_tutor/course_check.prime` run from the repository root prints a `gap vocabulary-not-taught` line for each of these words (and the matching `gap vocabulary-not-practised` line).
  - stop_rule: these words only; the other slices are the sibling leaves under TODO-6409; no engine or UI changes.

- [ ] TODO-6410: The HSK 1 course has a second withheld form per skill and the final assessment's integrative scenarios
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (found by TODO-6401)
  - parallel_track: hsk1-tutor
  - depends_on: TODO-6401
  - scope: each skill has two withheld items, enough for one assessment form. Brief section 7 needs a fresh mixed form for every later attempt and an integrative scenario (listen to a meeting plan, read a message with a changed time, ask where to meet, answer with the time and place). Add a `form` field to `Item` (or a `course_forms.prime` table) naming the form an item belongs to, author a second and a third withheld item per skill, and author two integrative scenarios as item sequences with a rubric over time and place. The validator checks that every skill appears in every form and that no form item is in the practice rotation.
  - acceptance:
    - the course check fails when a form lacks a skill or an item is both withheld and a check; it passes with three forms and two scenarios
    - full release gate green
  - stop_rule: the data and its validator; running an assessment is TODO-6405.

- [ ] TODO-6411: An `import<"...">` line after an `import /std/x/*` line is not expanded
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor (found by TODO-6401)
  - parallel_track: import-resolver
  - scope: the import resolver (src/frontend/ImportResolver.cpp, `expandImportsInternal`) skips comments while it scans for `import<...>`. In `import /std/text/*` the characters `/*` start a block comment as far as the scan goes, so every `import<"./file.prime">` that comes after such a line is skipped and the parser stops with `Parse error: expected import path [PSC1003]` at the `<`. A program has to put every `import<"...">` line before the first `import /std/.../*` line. Make the scan treat `/*` right after a path segment (a `/` that follows an identifier character) as part of an import path, or tell the author in the diagnostic.
  - acceptance:
    - the repro compiles and exits 0 on the VM, and a test in tests/unit/import_resolver covers an `import<"...">` after a wildcard import
    - full release gate green
  - repro: `tests/fixtures/hsk1/broken_course.prime` with its `import<"...">` lines moved below `import /std/collections/*`, or any file `import /std/text/*` then `import<"./helper.prime">` then `[return<int>] main() { return(0i32) }`: `primevm file.prime` prints `expected import path [PSC1003]` at the `<`.
  - stop_rule: the scan of import directives; no change to import semantics.

- [ ] TODO-6413: Example apps and the style guide's app sample use the surface style
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Docs and examples (docs/CodeExamples.md)
  - parallel_track: example-style
  - scope: rewrite `examples/apps/*/main.prime` (text_editor, todo_web, web_app, hello_button, http_hello) and the app sample in docs/CodeExamples.md (around the `TodoList` with `nextId{1i32}`) in the surface style that docs/CodeExamples.md "Surface Style vs Canonical Form" documents: plain integer and string literals where the compiler adds the suffix, `[T]` instead of `[return<T>]` on definitions, and no effects the compiler adds automatically. The `examples/apps/hsk1_tutor/*.prime` code is included only for the files TODO-6412 keeps (validator, audit, engine, web app); its course struct literals move to JSON there. Decided 2026-12-03 by the owner after agent-written app code copied the canonical, suffix-heavy style. Behaviour must not change.
  - acceptance:
    - `rg -c "[0-9]i(32|64)" examples/apps` drops to the places where a plain literal does not work, each one with a short comment or a filed TODO leaf (repro included) explaining why the suffix stays
    - every rewritten app still builds (`--emit=optexe`) and its existing tests pass (focused ctest cases, not the full suite: the owner's machine is slow)
    - the docs/CodeExamples.md app sample is re-checked with the current compiler
  - stop_rule: style only; no API or behaviour change. A plain literal that fails to compile gets a bug leaf, not a workaround in the compiler here.

- [ ] TODO-6414: `String + String` needs `/std/text/view/*` imported, or it is reported as a non-numeric arithmetic operand
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Strings (docs/spec/strings-and-views.md)
  - parallel_track: string-concat
  - scope: docs/spec/strings-and-views.md lists `a + b` (`opPlus`) and chains (`opPlusMany`) as done, and they work when the program imports both `/std/text/*` and `/std/text/view/*` (tests/unit/backend_host/test_string_conformance.cpp does). With only `import /std/text/*` every `String + String` fails with "arithmetic operators require numeric operands", which names neither `String` nor the missing import. Make `+` on `String` work with `import /std/text/*` alone (the rewrite to `opPlusMany` takes views, so `/std/text` must bring what it needs), or, if that is not possible, report a diagnostic that names `String` and the import.
  - acceptance:
    - a program importing only `/std/text/*` builds and runs `[String] r{a + b}` and `a + stringFromI32(n) + b` on the VM and `optexe`
    - a negative test for `+` on a type with no `opPlus` keeps a clear diagnostic
    - focused tests only (the owner's machine is slow); full gate only if semantics code changes broadly
  - stop_rule: the import dependency and the diagnostic; literal operands are TODO-6415.
  - repro: `import /std/text/*` then in `[i32 effects(heap_alloc)] main()`: `[String] a{stringFrom("x")}`, `[String] b{stringFrom("y")}`, `[String] r{a + b}`; `primevm` reports PSC1005 "arithmetic operators require numeric operands in /main" at the `+`. Adding `import /std/text/view/*` makes it compile.

- [ ] TODO-6415: `String + "literal"` and `"literal" + String` concatenate
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Strings (docs/spec/strings-and-views.md)
  - parallel_track: string-concat
  - depends_on: TODO-6414
  - scope: the owner's direction (2026-12-03): `str1 + str2 + str3` must work for any mix of `String`, string literals and `StringView`, since building text is constant work in app code (for example `"/todos/" + stringFromI32(id) + "/toggle"`). Today a literal operand fails with "arithmetic operators require numeric operands". Extend the `opPlus`/`opPlusMany` rewrite so literal and view operands join a chain (one allocation, left to right, as for Strings); a chain of only literals keeps folding to one literal. Update docs/spec/strings-and-views.md and docs/CodeExamples.md with the form, and use it in examples/apps/todo_web `todo_route`.
  - acceptance:
    - `a + "lit"`, `"lit" + a`, `a + "lit" + b`, `"lit" + view + a` give the right text with one allocation on the VM and `optexe` (allocation count checked as in the existing fused-chain test)
    - an all-literal chain still folds at compile time
    - focused tests only unless the rewrite touches shared semantics broadly
  - stop_rule: concatenation of text operands; numbers are still converted explicitly (`stringFromI32`), and `formatText` stays as is.
  - repro: with `import /std/text/*` and `import /std/text/view/*`: `[String] a{stringFrom("x")}`, `[String] r{a + "lit"}` reports PSC1005 "arithmetic operators require numeric operands"; so do `"lit" + a` and `a + b + "lit"`.

- [ ] TODO-6429: Enums compare with `==` and `!=` without `generate(Equal, NotEqual)`
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Language surface (docs/spec/type-system.md, enums)
  - parallel_track: enum-equality
  - scope: the owner's direction (2026-12-03): equality should be the default for enums. Today docs/spec/type-system.md says entries compare with `==` and `!=` only when the enum also carries `generate(Equal, NotEqual)`, so every enum that is compared (all four in the stdlib, for example `/std/ui/events` `PointerButton`) must say so. Make the `enum` transform generate `Equal` and `NotEqual` itself (an explicit `generate(Equal, NotEqual)` stays accepted, and a duplicate request is not an error). Ordering (`<`) stays opt-in, since an enum's order is not always meaningful. Update the spec and docs/CodeExamples.md, and drop the now-redundant `generate(Equal, NotEqual)` from the stdlib enums.
  - acceptance:
    - `[enum] Role() { check  practice }` with no `generate` compiles `Role.check == Role.practice` and `!=` on the VM and `optexe`
    - an enum that keeps `generate(Equal, NotEqual)` still compiles; `<` on an enum without an ordering generate is still a clear error
    - docs/spec/type-system.md and docs/CodeExamples.md describe the default; check_spec_docs.py passes
    - focused tests (enum and transform tests); the full gate only if the transform change reaches beyond enums
  - stop_rule: default equality for enums; structs keep opt-in `generate`.
  - repro: `[enum] Role() { check  practice }` then `if(Role.check == Role.practice) { ... }` fails without `generate(Equal, NotEqual)` on the enum (docs/spec/type-system.md, Enum example).

- [ ] TODO-6430: Range `for([T] item : items) { ... }` as a transform that lowers to an index loop
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: Language surface (docs/spec/transforms.md, docs/spec/language-core.md)
  - parallel_track: range-for
  - scope: the owner's direction (2026-12-03): add `for([Todo] todo : this.todos) { ... }`, with the `:` form handled by a transform that rewrites it to the existing index loop before semantics runs, so the base language and the backends gain nothing new. Apps now spell every walk over a collection as `for([i32 mut] index{0}; index < items.count(); ++index) { [T] item{items[index]} ... }` (the StepByStep app has 118 such loops; docs/spec/strings-and-views.md lists range-for as "a separate language change"). Spec first, in docs/spec/transforms.md and the loop rules of docs/spec/language-core.md: the collection expression is evaluated once into a hidden binding; the rewrite is `count()` plus `[i]` (or `at`), so it works for `vector<T>`, `Vector<T>`, `array`, `Slice`, `String`/`StringView` bytes and any type with `count()` and an index; the element binding's meaning (`[T] item` reads the element without copying an owning value, `[T mut] item` or `[Reference<T>] item` writes through to it, unless the spec settles on another rule); what happens when the body changes the collection's count (a clear rule, for example a compile error for `push`/`remove` on the walked collection); `break`/`continue`/`return` and `shared_scope` behave as in the index loop; diagnostics point at the user's `for`, not the rewrite. Then the transform, `--dump-stage` showing the rewritten loop, and docs/CodeExamples.md using the form.
  - acceptance:
    - spec text with a minimal runnable example and the expected rewritten form; check_spec_docs.py passes
    - positive tests on the VM and `optexe`: read-only walk over `vector<i32>`, `Vector<String>` (no element copy or allocation, checked with the string heap counters), a write-through walk, `break` and early `return`
    - negative tests: a non-collection operand, a count change inside the body, a missing element type, each with a diagnostic at the `for`
    - a parse + IR golden showing the rewrite (AGENTS.md: positive parse + IR test, negative diagnostic test)
    - focused tests; the full gate before landing since the parser and transforms change
  - stop_rule: range-for over indexable collections; iterators/generators and map key-value walks are separate leaves.
  - repro: `for([Todo] todo : this.todos) { ... }` is a parse error today; the same walk needs a `[i32 mut]` counter, a bound and `++`.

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
  - acceptance:
    - the next gate that hits a hard cap or a silence kill records the new message in `docs/failing_tests.md`, and the cause it names is fixed here (a shared cost paid once, or the test made cheaper); no timeout is raised and no test is retried
    - or twenty consecutive release gates pass with no kill, then this leaf is closed as not reproducible
  - stop_rule: the tests and shared costs the message names; no timeout is raised and no test is retried.
  - repro: run `./scripts/compile.sh --release` while a second one runs in another worktree, then read `build-release/Testing/Temporary/LastTestsFailed.log` and the kill message in `LastTest.log`.

- [ ] TODO-6349: A `soa<T>` local leaks its column buffer at scope end
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Value lifecycle (found with the map and soa slot leaf)
  - parallel_track: soa-lifecycle
  - scope: a `[soa<Particle> mut]` local that pushes at least once is not destroyed when its scope ends: its column buffer stays on the VM and `optexe` heap, once per call of the function. The lowerer names such a local's record `/std/collections/soa/SoaVector__t<hash of the raw element text>` (`specializedExperimentalSoaVectorStructPathForElementType`, which unit tests pin to `dd6edf08e597bb3d` for `Particle`), while the stdlib specialization is `SoaVector__t<hash of "type:Particle">` (`fc1e251518ef318d`). The raw-hash path resolves only through the layout fallback, whose column path has no destroy helper, so the scope-end drop finds nothing to run. The semantic product now publishes the real path for the fact of a `soa` slot (`collection_specializations`, `struct_path`), and a slot of a `soa<T>` reads it; publishing it for every `soa` fact made a call that passes a `soa` local to a `Reference<soa<T>>` parameter fail with a struct parameter type mismatch (the parameter keeps the raw-hash path), so the identities have to change together. Give a local, a parameter and a field the same path and run the column's `Destroy` once.
  - acceptance:
    - the repro below prints `0` after both calls on the VM and `optexe`
    - a `soa<T>` field of a struct and a returned `soa<T>` free their column once; the unit tests that pin the raw-hash path are updated with the reason
    - full release gate green
  - stop_rule: the struct path of `soa<T>` locals, parameters and fields and their scope-end destroy; no change to the soa API.
  - repro: `primec --emit=vm` of a program that imports `/std/text/*`, `/std/collections/*` and `/std/collections/soa/*`, declares `[reflect struct] Particle() { [i32] x{0i32} }` and a `[effects(heap_alloc), return<int>] use_local() { [soa<Particle> mut] out{soa<Particle>{}}  out.push(Particle{9i32})  return(count(out)) }`, and prints `heapLiveBlocks() - start` after `use_local()` in `main`: it prints 1 where 0 is expected.

- [ ] TODO-6350: `count` of a `Reference<soa<T>>` reads the record header
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Value lifecycle (found with the map and soa slot leaf)
  - parallel_track: soa-lifecycle
  - scope: `count(r)` of `[Reference<soa<Particle>>] r{location(owner)}` loads the first slot of the record (the header, the slot count minus one, 5 for the six-slot `SoaVector`) where the local `owner` itself gives the count at slot 2. `emitDynamicVectorCount` (src/ir_lowerer/IrLowererCountAccessHelpersEmit.cpp) takes slot 2 only for a local whose struct path is the soa backing type; a `Reference` or `Pointer` local with the raw-hash path (see TODO-6349) falls through to the generic vector read. `get(r, i)` through the same reference reads the right element.
  - acceptance:
    - the repro prints 3 on the VM, `optexe` and native; a `Pointer<soa<T>>` local and a `Reference<soa<T>>` borrowed from a slot (`borrow(*slot)`) count right too
    - full release gate green
  - stop_rule: the count of a borrowed or pointed-to soa value.
  - repro: `primec --emit=vm` of a program that builds a `soa<Particle>` of three pushes in `owner`, takes `[Reference<soa<Particle>>] stored{location(owner)}` and prints `count(stored)`: it prints 5.

- [ ] TODO-6351: A `Reference<soa<T>>` parameter does not match the stdlib helpers' `SoaVector<T>`
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Value lifecycle (found with the map and soa slot leaf)
  - parallel_track: soa-lifecycle
  - scope: a parameter or lambda parameter declared `[Reference<soa<Particle>>] values` gets the raw-hash path of TODO-6349, so a soa helper call on it (`/std/collections/soa/count_ref<Particle>(values)`) fails in lowering with `struct parameter type mismatch: expected /std/collections/soa/SoaVector__tdd6edf08e597bb3d, got SoaVector<Particle>`. That is why a `Mutex<soa<Particle>>` body cannot use the soa API on the borrowed value (the `.count()` form is an unknown call at semantic validation). The native backend test `native public soa type spelling keeps generated identity rejection` pins the same gap.
  - acceptance:
    - a `Mutex<soa<Particle>>` program whose `locked` body calls `/std/collections/soa/count_ref<Particle>(values)` and `get` runs on the VM, `optexe` and native, and is added to the program matrix
    - the native test that pins the rejection is changed to the accepted behavior, with the reason in the commit
    - full release gate green
  - stop_rule: the type identity of declared `Reference<soa<T>>` and `Pointer<soa<T>>` bindings.
  - repro: `primec --emit=vm` of a program with `cell{Mutex<soa<Particle>>{s}}` and `cell.locked([]([Reference<soa<Particle>>] values) { return(/std/collections/soa/count_ref<Particle>(values)) })`.

- [ ] TODO-6352: `.at(key)` on the `Reference<map<K, V>>` a `Mutex` body or `borrow(*slot)` gives has no lowered definition
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Value lifecycle (found with the map and soa slot leaf)
  - parallel_track: map-reference-reads
  - scope: `values.at(key)` inside `table.locked([]([Reference<map<i32, i32>>] values) { ... })` and `stored.at(key)` of `[Reference<map<i32, i32>>] stored{borrow(*slot)}` fail in lowering with `semantic-product method-call target missing lowered definition: /std/collections/map/at_ref`, where the same call on a reference from `location(table)`, a function parameter or a plain lambda parameter works. The template monomorphizer does not instantiate `at_ref` for a receiver whose reference comes from `borrow`. `at_unsafe(values, key)`, `values.insert`, `values.count()` and `values.contains(key)` as a value work.
  - acceptance:
    - the repro prints 10 on the VM, `optexe` and native
    - full release gate green
  - stop_rule: the instantiation of the `_ref` map helpers for a `borrow`-derived receiver.
  - repro: `primec --emit=vm` of `[map<i32, i32> mut] seed{map<i32, i32>()}  seed.insert(1i32, 10i32)  table{Mutex<map<i32, i32>>{seed}}  print_line(table.locked([]([Reference<map<i32, i32>>] values) { return(values.at(1i32)) }))`.

- [ ] TODO-6353: `if(values.contains(key))` on a `Mutex<map>` body's reference is not a bool
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Value lifecycle (found with the map and soa slot leaf)
  - parallel_track: map-reference-reads
  - scope: in a `locked` body of `Mutex<map<i32, i32>>`, `if(values.contains(key)) { ... }` fails semantic validation with `if condition requires bool`, while `return(values.contains(1i32))` of the same call types as a bool and prints 1. The `contains` result type of a `Reference<map<K, V>>` parameter of a lambda is not inferred in a condition.
  - acceptance:
    - the repro runs and prints 1 on the VM, `optexe` and native
    - full release gate green
  - stop_rule: the inferred type of `contains` on a borrowed map in a condition.
  - repro: `primec --emit=vm` of a `[effects(lock, heap_alloc, io_out), return<int>] main()` with `table{Mutex<map<i32, i32>>{seed}}` and `table.locked([]([Reference<map<i32, i32>>] values) { [i32 mut] sum{0i32}  if(values.contains(1i32)) { sum = 1i32 }  return(sum) })`.

- [ ] TODO-6354: `.at(key)` on a `map` local initialized from `take(*slot)` is an unknown call
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Value lifecycle (found with the map and soa slot leaf)
  - parallel_track: map-reference-reads
  - scope: `[map<i32, i32> mut] out{take(*slot)}` followed by `out.at(4i32)` (or `at(out, 4i32)`) fails semantic validation with `unknown call target: /map/at`, while `out.count()` and `out.insert(k, v)` of the same local resolve and run. A `map` local initialized by `map<i32, i32>()` takes `.at`.
  - acceptance:
    - the repro prints 99 on the VM, `optexe` and native
    - full release gate green
  - stop_rule: method resolution of a map local whose initializer is `take(...)`.
  - repro: `primec --emit=vm` of `[Pointer<uninitialized<map<i32, i32>>> mut] slot{/std/intrinsics/memory/alloc<uninitialized<map<i32, i32>>>(1i32)}  init(*slot, make_table(20i32))  [map<i32, i32> mut] out{take(*slot)}  out.insert(4i32, 99i32)  print_line(out.at(4i32))` with `make_table` returning a three-entry map.

- [ ] TODO-6357: A user method named `ok` is read as `Result.ok`: the call answers true or fails to lower
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Result and control flow (found with `/std/json`, whose `Document` answers `parsed()` for this reason)
  - parallel_track: method-name-ok
  - scope: A method called `ok` on a user struct is taken for the `Result.ok` accessor when the receiver is a local initialized from a call: `probe.ok()` answers true whatever the method returns (a `Probe` whose `ok()` is `this.code == 0` and whose `code` is 1 answers true), and on a larger struct it fails with `VM lowering error: IR backends only support Result.ok with supported payload values [PSC2001]`. The same method under another name (`good()`) answers correctly, and a `Probe{}` receiver with `code` 0 happens to give the right answer. Method resolution must prefer the receiver's own struct method over the `Result` accessor when the receiver is not a `Result`.
  - acceptance:
    - the repro exits 1 on the VM, `optexe` and the C++ emitters, and a struct with a method `ok` can be called like any other
    - a semantics test for a user `ok` method on a struct from a call, from a local and from a field
    - `Result.ok` of a real `Result` is unchanged
    - full release gate green
  - stop_rule: the method name `ok` on a non-`Result` receiver; no other name resolution change.
  - repro: `[struct] Probe() { [i32 mut] code{0i32}  [return<bool> effects(none)] ok() { return(this.code == 0i32) } }  [return<Probe>] make_probe() { [Probe mut] probe{Probe{}}  probe.code = 1i32  return(probe) }  [return<int>] main() { [Probe] probe{make_probe()}  if(probe.ok()) { return(0i32) }  return(1i32) }` run with `primevm --entry /main` exits 0; it must exit 1.

- [ ] TODO-6358: A local named `run` in a stdlib function makes the entry `/std/build_runner/run` of `primec build` ambiguous
  - owner: ai
  - status: ready
  - created_at: 2026-12-01
  - phase: Name resolution (found with `/std/json`)
  - parallel_track: local-name-entry
  - scope: `primec build` appends `import /std/build_runner/*` to `make.prime` and calls `/std/build_runner/run`. When any imported function has a local binding called `run` (`[StringView] run{...}` in a method of `/std/json`'s `Document`, imported by `/std/build`), the build fails with `Semantic error: ambiguous bare name: run could refer to a local value or /std/build_runner/run`, although the local is in another function and the call is by full path. A local of one function must not take part in the resolution of a name in another.
  - acceptance:
    - the repro builds and prints the graph
    - a test with a library function whose local is named like the entry of the program
    - full release gate green
  - stop_rule: the scope of the bare-name ambiguity check; no other resolution change.
  - repro: in `stdlib/std/json/json.prime`, name the local of `readString` that holds the text between two escapes `run` (as it was before this leaf landed), then `./build-release/PrimeStruct_cpp_host_call_tests --test-suite=primestruct.backend.build_graph "--test-case=*dry-run prints*"` fails with the message above.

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

- [ ] TODO-5987: The lowerer's include-only fragments become components
  - owner: ai
  - status: ready
  - created_at: 2026-11-13
  - phase: Code reuse (docs/CodeReusePlan.md, section 6; proposed by TODO-5968)
  - parallel_track: lowerer-fragments
  - scope: Five src/ir_lowerer headers are not headers: they are bodies of one function, `#include`d in the middle of it to stay under the 1,200-line cap (src/ir_lowerer/IrLowererLowerReturnEmitStage.cpp:467, :473 and :482 include the first three; IrLowererLowerEmitExprContinued.h:497 includes the tail dispatch). Proposed split, one leaf each (they share one function, so they cannot run in parallel): (1) `IrLowererLowerStatementsBindingsContinued.h`, 1,195 lines: the binding-statement lowering from the callee struct surface (`declaredStructSurface`/`calleeStructSurface`) through brace constructors to the initializer kinds; extract (a) struct-surface resolution of a binding's initializer callee and (b) one lowering function per initializer kind (brace constructor, call, literal, reference) taking an explicit binding context. (2) `IrLowererLowerStatementsExprContinued.h`, 885 lines: expression-statement lowering; extract the key-value helper paths (`statementsExprHelpers.resolveSameFamilyKeyValueHelperMemberName`, `keyValueHelperMetadata`, the count helper) as a key-value statement component and the gfx `Buffer.allocate` handling as its own function. (3) `IrLowererLowerEmitExprContinued.h` (497 lines) with `IrLowererLowerEmitExprTailDispatch.h` (1,000 lines) and `...TailDispatchHelpers.{h,cpp}` (71 lines): the tail of `emitExpr`; turn the tail dispatch into an ordered list of rules named by call family (pick/match, native calls, collection helpers, constructors), each taking a plain-data emit context, as TODO-5966, TODO-5967 and TODO-5968 did for semantics. Each leaf is done when its fragment is gone, `check_include_layers.py` and the lowerer tests pass, and IR dumps of examples/ are identical.
  - acceptance:
    - the three leaves above exist as task blocks with their own scope, acceptance and stop_rule
  - stop_rule: this leaf only files the split; no lowerer code changes.
  - notes: Stay out of src/ir_lowerer while TODO-5972 and TODO-5963 are open.

- [ ] TODO-6646: A plain integer literal beyond the `i32` range is rejected even where an `i64` or `u64` is expected
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: literal typing (docs/spec/literals-and-composite-construction.md, Expected-type literals)
  - parallel_track: literal-surface
  - scope: the parser checks a plain literal against `i32` before any expected type is known (src/parser/ParserExpr.cpp, `integer literal out of range`), so `[i64] big{5000000000}` and `[u64] n{3000000000}` cannot be written without a suffix. The expected-type conversion only retypes literals that already parsed as `i32`.
  - acceptance:
    - a plain literal that does not fit `i32` but fits the expected `i64` or `u64` compiles; with no such expected type it keeps `integer literal out of range`
  - stop_rule: literals beyond `i32` next to an expected 64-bit type; no change to suffixed literals.
  - repro: `[i32] main() { [i64] big{5000000000} return(0) }` fails with `integer literal out of range`.

- [ ] TODO-6421: A `string` field or literal does not convert to a `StringView` parameter
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: string-surface
  - scope: A `[string]` value (the type of a literal and of the course data's fields) cannot be passed to a `[StringView]` parameter: `text_tag(page, "h2", "", course.branches[b].name)` reports an argument type mismatch and needs `textOf(...)`, while the literal `"h2"` itself converts. App code that reads literal-typed data everywhere (the HSK 1 tutor's course) wraps `textOf` at every call.
  - acceptance:
    - a `[string]` field or local passes to a `[StringView]` parameter without `textOf`
    - `[String]` still needs `.view()`
    - focused tests only (the owner's machine is slow)
  - stop_rule: the implicit conversion for `string` to `StringView`; no change to `String`.
  - repro: `[StringView] v{record.name}` where `name` is a `[string]` field, or the call above; PSC1005 argument type mismatch.

- [ ] TODO-6422: A handler lambda cannot declare its own effects
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: web-handlers
  - scope: The lambdas given to `app.get` and `app.post` take the effects of the definition that contains them (`/prepare requires file_read effect in a lambda in /hsk_app`), so `hsk_app` lists `file_read, file_write` for all of its routes and a route that only needs `heap_alloc` cannot say so. A lambda should be able to write `[effects(heap_alloc, file_write)]` on itself, or the definition should infer the union of its lambdas' effects.
  - acceptance:
    - a route lambda with an `effects(...)` list of its own compiles, and the enclosing definition needs only what it calls itself
    - focused tests only (the owner's machine is slow)
  - stop_rule: lambda effect annotations; not effect inference (TODO-6231).
  - repro: `app.get("/", [effects(file_read)]([Reference<State>] s, [Request] r, [Reference<Response>] p) { ... })` in a definition with `effects(heap_alloc)` only.

- [ ] TODO-6423: /std/html `beginPage` has no `lang` and no viewport
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: html-writer
  - scope: `Writer.beginPage(title)` writes `<html><head><meta charset>` only. An accessible, mobile-ready page needs `<html lang="en">` and `<meta name="viewport" content="width=device-width,initial-scale=1">`; the HSK 1 tutor injects the viewport with `raw` and cannot set `lang` at all.
  - acceptance:
    - `beginPage(title, lang)` (or a config) writes `lang` and `viewport()` writes the viewport meta; the old one-argument form keeps working
    - tests in the html writer suite
    - focused tests only (the owner's machine is slow)
  - stop_rule: those two head features; no template system.
  - repro: `page.beginPage("Today")` then `page.beginBody()`: the output has no `lang` attribute and no viewport meta.

- [ ] TODO-6424: /std/json `Writer` has no number writers and `Document` no `asI32`
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: json-writer
  - scope: A number is written with `rawValue(text)` after building its text by hand (`write_number` in engine_state.prime) and read with `asI64Or` plus `convert<i32>`. `intValue(i64)` and `f64Value`, and `asI32Or`, would remove that glue.
  - acceptance:
    - `json.intValue(n)` writes a whole number as the next value, comma handling included
    - `doc.asI32Or(node, fallback)` reads one
    - tests in tests/unit/backend_host/test_json.cpp
    - focused tests only (the owner's machine is slow)
  - stop_rule: number writing and the i32 reader; no streaming API.
  - repro: `json.key("n")` then `json.intValue(5)` (the call the app wanted to write).

- [ ] TODO-6425: A text file cannot be embedded in a program as a constant
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: embed-assets
  - scope: The stylesheet of a deployed app has to ship inside the one binary (the container holds nothing else), so web_style.prime builds it from about 45 `css(out, "...")` calls instead of keeping a `style.css` that designers can edit and tools can lint. A compile-time `embed("style.css")` that yields a `string` constant (path relative to the source file) would let the file stay a plain file.
  - acceptance:
    - `[string] css{embed("style.css")}` compiles on the VM and `optexe`/`optcpp` and the bytes match the file
    - a missing file is a compile error with the path
    - a size limit with a clear diagnostic
    - focused tests only (the owner's machine is slow)
  - stop_rule: embedding text and binary files as constants; no resource directory or watcher.
  - repro: `[string] css{embed("web_style.css")}` then `response.text(textOf(css), "text/css")` (what examples/apps/hsk1_tutor/web_style.prime wanted).

- [ ] TODO-6426: There are no bitwise operators
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: integer-ops
  - scope: Flag bits and masks are done with division and subtraction (`(mask / bit) - ((mask / bit) / 2) * 2 == 1` in engine_types.prime and engine_evidence.prime; stdlib/std/http/sessions.prime says the same in a comment). `&`, `|`, `^`, `~`, `<<`, `>>` on integers would make flag fields and hashing readable and cheaper.
  - acceptance:
    - the six operators on `i32`, `u32`, `i64`, `u64` and `u8` on the VM and the native, C++ and wasm backends, with the usual C++ precedence
    - shifts past the width are a defined fault or masked, documented in docs/spec
    - focused tests only (the owner's machine is slow)
  - stop_rule: the integer operators; not boolean `&&`/`||` and not new types.
  - repro: `[i32] flags{5}` then `[bool] has{(flags & 4) != 0}` (what the app wanted to write for `mask_has`).

- [ ] TODO-6427: A program with a large constant table emits megabytes of C++ and compiles for minutes
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: emit-size
  - scope: the HSK 1 tutor's course (about 140 items, 120 words, 18 lessons built by `push(Item{...})` calls) makes `primec --emit=optcpp` write a 13 MB `app.cpp`, and `primec --emit=optexe` (emit plus the C++ compile) takes about six minutes on the development machine, which also makes the deploy build (g++ 14 -O2 -static) slow. Find why a struct literal in a vector push costs so many lines (inlining of the constructor helpers, one temporary per field) and emit data-shaped initialisation compactly, or give programs a constant-table form; TODO-6412 moved the content to JSON, and the output did not shrink: it grew from 13.4 MB (571,503 lines, `--emit=optexe` about 3 minutes) to 16.2 MB (692,702 lines, about 4 minutes), because the course structs now hold `String` values and each copy of an `Item` (16 strings) inlines a field-wise copy; TODO-6435 (no way to borrow a vector element) is the cause the app can name.
  - acceptance:
    - the emitted C++ for the tutor course shrinks by at least a factor of five, or a documented table form emits one initializer per row
    - `primec --emit=optexe examples/apps/hsk1_tutor/main.prime` is measured before and after and the numbers are in the result
    - focused tests only (the owner's machine is slow)
  - stop_rule: emission size for struct literals in pushes; no new optimisation passes elsewhere.
  - repro: `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o app.cpp; wc -c app.cpp` prints about 13,400,000 and `c++ -std=c++23 -O2 -pthread app.cpp stdlib/std/net/native/net_shim.cpp stdlib/std/os/os_posix.cpp` runs for minutes.
  - measurement (2026-12-03, StepByStep at fa00e143e, `--emit=optcpp`): 27.3 MB, 1,168,632 lines, 601 functions. Most of it is a few inlined bodies: `/parse_course` is 40 source lines (examples/apps/hsk1_tutor/course_load.prime) and emits one 111,793-line C++ function with a 25,912-slot `frame`; `/hsk_app` 79,694 lines (16,339 slots); `/main` 59,411; `serveWorkersUntil` 28,351; each `hsk_app` route lambda 14,000-25,000. Line shapes across the file: `sN = frame[N]` 320,796; `frame[N] = sN` 200,529; constant loads 177,813; address adds 127,342; `*ps_resolve(...) =` 65,004 and `= *ps_resolve(...)` 56,163 (a resolved load or store per field), 43,420 labels. The size comes from inlining field-wise struct copies and destroys (16-field `Item`, `String` fields) at every use instead of calling one copy/destroy helper per type, plus one C++ statement per stack-machine IR op with no copy propagation. Directions to weigh: an inlining budget (do not inline a callee past N IR ops or into a body past M), out-of-line copy/destroy helpers per struct type, and peephole folding of `s = frame[a]; frame[b] = s` pairs in the optcpp emitter. Reproduce: `examples/apps/hsk1_tutor/deploy/prepare.sh`, then measure `deploy/src/app.cpp`.

- [ ] TODO-6433: `/std/file` opens a path that is not a literal and reads a whole file
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: file-surface
  - scope: `File<Read>(path)` takes a `[string]`, which is a literal's handle, so a program cannot open a file named at run time (an environment variable, a folder argument), and there is no read-everything helper: `read_literal_file` in examples/apps/hsk1_tutor/check_support.prime loops `read_byte` until the first error. The server therefore uses `/std/os` `readFile` (a `String` path), which the VM does not have (TODO-6434), and the course loader has two readers feeding one parser. Add `File<Read>` from a `String` path and `readAll` (or `/std/file` `readText`) that returns the bytes, with the error for a missing file.
  - acceptance:
    - a `String` path opens a file on the VM and in the C++ emitters, and `readAll` returns the whole content or a `FileError`
    - the tutor's VM checks read the course folder named by `COURSE_DIR`, and `check_support.prime` loses its literal-path ladder
    - focused tests only (the owner's machine is slow)
  - stop_rule: opening and reading; no directory listing or streaming API.
  - repro: `[String] name{stringFrom("a.txt")}` then `File<Read>(name)`: argument type mismatch, expected string.

- [ ] TODO-6434: `primevm` binds the `/std/os` host functions
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: vm-host-os
  - scope: a program that calls `readFile`, `fileSize`, `envOr`, `writeFileAtomic` or `makeDirectories` fails on the VM with `VM error: unbound host function: ps_os_write_file_atomic (text, bytes, u64, i32) -> i32`; only the optimized C++ emitters implement `ps_os_*` (stdlib/std/os/os_posix.cpp). The HSK 1 tutor's file reading and its start-up code cannot be checked on the VM, so its loader is split into a pure parser (`course_load.prime`) and an OS reader (`course_read_os.prime`) that no VM check exercises.
  - acceptance:
    - `ps_os_file_size`, `ps_os_read_file`, `ps_os_write_file_atomic` and the environment functions run on the VM, or the leaf records why the VM stays without them
    - a VM check runs `load_valid_course` on the shipped folder
    - focused tests only (the owner's machine is slow)
  - stop_rule: the file and environment host functions; not sockets or the clock.
  - repro: `[return<int> effects(file_write)] main() { writeFileAtomic(stringFrom("x"), stringFrom("y").view().bytes(), false) return(0) }`; `primevm` prints the unbound host function error.

- [ ] TODO-6435: A vector element can be borrowed without copying it
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: element-references
  - scope: `[Item] item{course.items[n]}` copies the element, and an `Item` with 16 `String` fields makes every such copy a field-wise copy in the generated C++ (the tutor's `--emit=optcpp` output went from 13.4 MB to 16.2 MB when its course structs changed from `string` to `String`). `[Reference<Item>] item{location(course.items[n])}` is refused with `location requires a local binding`, and `[Reference<Item>] item{course.items[n]}` with `Reference bindings require location(...)`. Allow a reference binding to a vector element (or a function that returns a reference to an element) so read-only walks need no copy.
  - acceptance:
    - the repro compiles and reads the element without copying it (the emitted C++ has no field-wise copy for it)
    - the tutor's `--emit=optcpp` size is measured with its `[Item] x{items[i]}` locals turned into references, and the numbers go into TODO-6427
    - focused tests only (the owner's machine is slow)
  - stop_rule: read-only and mutable references to vector elements; no iterator type.
  - repro: `[return<int> effects(none)] first([vector<Item>] items) { [Reference<Item>] item{location(items[0])} return(item.lesson) }`: PSC1005 `location requires a local binding`.

- [ ] TODO-6436: A local named like a root definition is reported as an ambiguous bare name
  - owner: ai
  - status: ready
  - created_at: 2026-12-03
  - phase: HSK 1 tutor findings (docs/Hsk1TutorPlan.md)
  - parallel_track: name-resolution
  - scope: `[Document] main{parse(text)}` inside a function of a program that also defines `main` is rejected with `Semantic error: ambiguous bare name: main could refer to a local value or /main`, at a use that is plainly the local. A local that shadows a definition name should win in expression position, or the diagnostic should point at the declaration and say to rename it.
  - acceptance:
    - the repro compiles and returns the local, or the diagnostic names the declaration and the rule
    - focused tests only (the owner's machine is slow)
  - stop_rule: bare names that match a root definition; no change to call resolution.
  - repro: `[return<int> effects(none)] helper() { [i32] main{3} return(main) }` and `[return<int> effects(none)] main() { return(helper()) }`; `primevm` reports the ambiguity.

- [ ] TODO-6655: Answer frame for a noun: the question names the verb, the learner answers with the noun
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor sentence practice (docs/Hsk1SentencePracticePlan.md; follow-up of TODO-6589)
  - parallel_track: hsk1-tutor
  - scope: engine_use_transform.prime gives the answer frame F and the transform frame G only to verbs with an after rule (answer_frame). Plan section 3 also wants F for the word as the answer (你喝什么？ answered with 茶 when the target word is 茶): a noun, person or place word gets a question built from a met verb that accepts it (after_side), with the word itself graded exactly, and G stays verb-only. Particles keep A, F and G with a contrast (TODO-6556).
  - acceptance:
    - engine_check: a met food or drink noun gets an answer question naming a met verb that accepts it; 茶 right, a word the verb refuses wrong
  - stop_rule: nouns only.
  - repro: practise 茶 on the use track: it gets the gap, the slot frames and the build, never an answer question.

- [ ] TODO-6741: The learning path map page
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor learning path (docs/Hsk1PathPlan.md; owner's direction, 2026-12-04)
  - parallel_track: hsk1-tutor
  - scope: docs/Hsk1PathPlan.md sections 1 and 2, in the look of docs/mockups/path_map.html: a server-rendered SVG path, top to bottom, with one stop per group (big character icon, title under it, state locked/ready/in progress/done/mastered from the learner's progress), a you-are-here marker, links on every stop, and an ordered list of the same stops after the map. Works at 375 px without sideways scrolling, without script, in dark mode. Regions are plain bands until TODO-6746.
  - acceptance:
    - the map shows every group in path.json order with the right state for a fresh and a progressed learner
    - the page reads at 375 px and with the script off
  - stop_rule: the map and its stops.
  - repro: the app has no overview of the road through the course.

- [ ] TODO-6742: Step dots between stops and forks in the path
  - owner: ai
  - status: blocked
  - created_at: 2026-12-04
  - phase: HSK 1 tutor learning path (docs/Hsk1PathPlan.md; owner's direction, 2026-12-04)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6741
  - scope: docs/Hsk1PathPlan.md section 1: dots between stops for the steps of a group (word batches, sentences, story, questions), filled when done; a side loop where `requires` allows another order (numbers).
  - acceptance:
    - a group with two batches done shows two filled dots
    - numbers shows as a side loop that rejoins
  - stop_rule: dots and forks.
  - repro: the map does not show progress inside a group or choices of order.

- [ ] TODO-6743: Region gates: a mixed skill check that opens the next region
  - owner: ai
  - status: blocked
  - created_at: 2026-12-04
  - phase: HSK 1 tutor learning path (docs/Hsk1PathPlan.md; owner's direction, 2026-12-04)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6741
  - scope: docs/Hsk1PathPlan.md section 1: a gate at the end of each region tied to its gate skills; a short mixed check (items of those skills) recorded as skill evidence; passing opens the next region's stops; the gate links to the Skill Map.
  - acceptance:
    - a learner who passes the Hello gate sees the Asking stops unlocked
  - stop_rule: gates and their check.
  - repro: regions have no checkpoint.

- [ ] TODO-6744: Review camp and the Continue bar on the map
  - owner: ai
  - status: blocked
  - created_at: 2026-12-04
  - phase: HSK 1 tutor learning path (docs/Hsk1PathPlan.md; owner's direction, 2026-12-04)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6741
  - scope: docs/Hsk1PathPlan.md section 1: a camp beside the current stop with the count of due reviews, linking to the review session; a Continue bar that opens due reviews first when many are due, else the next step of the current stop.
  - acceptance:
    - with reviews due the camp shows the count; Continue opens the right next thing
  - stop_rule: the camp and the bar.
  - repro: the map would not say what to do next.

- [ ] TODO-6745: The learning path map becomes the home page
  - owner: ai
  - status: blocked
  - created_at: 2026-12-04
  - phase: HSK 1 tutor learning path (docs/Hsk1PathPlan.md; owner's direction, 2026-12-04)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6744
  - scope: docs/Hsk1PathPlan.md section 3: `/` shows the map; Today's content moves into the Continue bar and the camp; the nav's Today becomes the map; finishing a step returns to the map with the new dot filled.
  - acceptance:
    - `/` is the map; nothing Today showed is lost
  - stop_rule: the home page switch.
  - repro: the home page is a list, not the road.

- [ ] TODO-6746: Region landscape art for the learning path
  - owner: ai
  - status: blocked
  - created_at: 2026-12-04
  - phase: HSK 1 tutor learning path (docs/Hsk1PathPlan.md; owner's direction, 2026-12-04)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6741
  - scope: docs/Hsk1PathPlan.md section 2, in the style of docs/mockups/path_map.html (bright, chunky, rounded, thick outlines, original art only, no imitation of any game's assets): one hand-drawn flat SVG landscape per region (Hello, Asking, Time, Daily life, Town, School and work), light and dark, checked like the word pictures.
  - acceptance:
    - every region in path.json has its art and passes the image check
  - stop_rule: the six landscapes.
  - repro: regions are plain bands.

- [ ] TODO-6753: StepByStep menu: Path, Practice, Words, Progress, More
  - owner: ai
  - status: blocked
  - created_at: 2026-12-04
  - phase: HSK 1 tutor menu (docs/Hsk1NavPlan.md; owner's request, 2026-12-04)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6741
  - scope: docs/Hsk1NavPlan.md: the header menu becomes Path · Practice · Words · Progress · More (a `<details>` dropdown with Sounds guide, Flagged, Save and restore, About, Coverage); Tutor renamed Practice with a due-review badge; Today removed once TODO-6745 lands (Path points at `/path` until then); the Skill Map moves to `/progress` and `/map` redirects; every page lights the place it belongs to; one row at 375 px with the mark alone.
  - acceptance:
    - every page in the plan's table lights its item; `/map` redirects to `/progress`
    - at 375 px the menu fits one row with no sideways scroll
  - stop_rule: the menu, the move and the mapping.
  - repro: the menu lists Today, Skill Map, Tutor, Words, Assessment and has no place for Stories, Sounds, Flagged or About.

- [ ] TODO-6754: StepByStep Words page: Ask search and a Stories switch
  - owner: ai
  - status: ready
  - created_at: 2026-12-04
  - phase: HSK 1 tutor menu (docs/Hsk1NavPlan.md; owner's request, 2026-12-04)
  - parallel_track: hsk1-tutor
  - scope: docs/Hsk1NavPlan.md: the Words page carries the Ask search box on top and a Words / Stories switch (links, no script), so `/stories` lives under Words.
  - acceptance:
    - from `/words` a learner can search and reach the stories list; both light Words
  - stop_rule: the search box and the switch.
  - repro: stories and Ask are reachable only by direct link.

- [ ] TODO-6755: StepByStep Progress page: skills, assessment, history
  - owner: ai
  - status: blocked
  - created_at: 2026-12-04
  - phase: HSK 1 tutor menu (docs/Hsk1NavPlan.md; owner's request, 2026-12-04)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6753
  - scope: docs/Hsk1NavPlan.md: `/progress` gathers the Skill Map, the Assessment entry (with the last result) and practice history on one page.
  - acceptance:
    - Progress shows skills, the assessment entry and history; nothing the old Skill Map showed is lost
  - stop_rule: the one page.
  - repro: progress is spread over Skill Map and Assessment.

- [ ] TODO-6756: StepByStep focused header inside sessions
  - owner: ai
  - status: blocked
  - created_at: 2026-12-04
  - phase: HSK 1 tutor menu (docs/Hsk1NavPlan.md; owner's request, 2026-12-04)
  - parallel_track: hsk1-tutor
  - blocked_on: TODO-6753
  - scope: docs/Hsk1NavPlan.md "Inside a session": in the tutor, placement, assessment and a region gate the header shows the mark, a short progress line and one Back to the path link instead of the full menu.
  - acceptance:
    - each session page has one way out, back to the path
  - stop_rule: the session header.
  - repro: a session shows the whole menu.
