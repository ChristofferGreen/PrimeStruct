# PrimeStruct TODO Investigation Log

Dated investigation/progress notes for currently-open `docs/roadmap/todo.md`
task blocks. Each section's heading matches a `TODO-XXXX` in that
file. When a task closes, fold whatever's still relevant into its
resolution note in `docs/roadmap/todo_finished.md` and delete its section
here - this file only ever tracks OPEN tasks' history, same
open-work-only scope rule as `docs/roadmap/todo.md` itself.

## TODO-8054

- 2026-12-29: First attempt stopped before editing after auditing the IR, SSA, VM, and `optcpp` value carriers:
  1. All current value carriers (`VmFastKernel`, `VmExecutionKernel`, `IrPureSemantics::evalPureOpcode`, `opt_cpp` SSA locals/values) are strictly `uint64_t` (`IrSlotBytes = 16` is an address stride only).
  2. `IrOpcode : uint8_t` has 101 free slots (`153..253`); `IrSchemaVersion = 48u` (bumps to `49`); `sizeof(IrInstruction) == 24` is static-asserted.
  3. `SsaTypeMask = uint16_t` uses 9/16 bits, so `F32x4`, `I32x4`, `I16x8`, and `U8x16` (bits `9..12`) fit without widening `SsaTypeMask`.
  Approved design: SSA-native `struct alignas(16) Simd128 { uint64_t lo = 0; uint64_t hi = 0; };` carrier (keeping 64-bit scalar stack/locals untouched) and 11 compact parameterized `IrOpcode`s (`SimdSplat`, `SimdExtractLane`, `SimdReplaceLane`, `SimdLoad`, `SimdStore`, `SimdUnary`, `SimdBinary`, `SimdTernary`, `SimdCmp`, `SimdShuffle`, `SimdSelect`) with lane type, sub-op, and lane/alignment/shuffle immediates packed into `uint64_t imm`.
  Split into `TODO-8093` (IR/SSA types, opcodes, pack/unpack helpers, `IrPureSemantics` reference, verifier/printer/cfg/validation/serialization), `TODO-8094` (VM scalar emulation), and `TODO-8095` (`optcpp` lowering and bit-exact VM-vs-`optcpp` parity).

## TODO-8053

- 2026-12-29: Lifting the non-loop-carried restriction in `SsaPassMem2Reg.cpp` passed semantics and parity (`ir_ssa` 77/77, `ir_ssa_corpus` 4/4, 7/7 benchmark `-O0` vs `-O2` on VM + ARM64 native + Wasm emit; only `test_ir_passes.cpp:3053` failed on its old contract), **but** regressed Wasm `-O2` byte size by **+1083 bytes (+2.09%)**:
  - `json_parse.prime`: `1211 -> 2153 (+942 bytes, +77.8%)` (PSIR `24 locals / 275 insts -> 40 locals / 372 insts`)
  - `aggregate`: `345 -> 373 (+28)`, `float_series`: `380 -> 410 (+30)`, `json_scan`: `720 -> 752 (+32)`, `vector_sum`: `4319 -> 4370 (+51)`, `call_fib`: `320`, `struct_copy`: `44596`
  - Root causes: (1) `SsaToPsir.cpp` (1,184 lines, near 1,200 cap) has no phi-web coalescing when `empty_ == false`; (2) Wasm still round-trips `SSA -> PSIR -> SSA`, and `WasmEmitterStructuredBody.cpp` (1,183 lines) allocates a fresh `persistentLocal_` per block parameter with no coalescing; (3) `SsaPassIfConvert.cpp` (native-only) only matches `LoadLocal`/`StoreLocal`.
  Filed prerequisite `TODO-8092` and set `TODO-8053` `blocked_on: TODO-8092`.

## TODO-8033

- 2026-12-29: First attempt stopped before modifying code after auditing the remaining coupling in `IrLowerer` and `IrPreparation`:
  1. `IrLowererFunctionEmitter.h` (96 lines) is still a thin linear-PSIR wrapper; 1,832 raw `function.instructions` / `instructions.push_back` / etc. sites remain across `compiler/ir/lowerer/`.
  2. Post-lowering transforms on `IrModule` total ~2,563 lines: `applyEntryResultExitCode*` (362), `removeLibraryEntryStub` (44), `linkIrModule` (555 + 160), `expandIndirectCalls` (189), `validateIrModule` (1,197), and `inlineIrModuleCalls` (216).
  3. `optimizeSsaModule(SsaModule&, ...)` and `IrSsaSession(SsaModule&)` already exist, but `IrPreparation.cpp:265` calls `optimizeIrModule(ir, ..., ssa)`, which writes every changed function back to `ir` after each pass (`IrSsaSession.cpp:178-193`) and re-validates `ir`.
  4. `SsaModule` does not yet carry `inlineReport`, `foreignStructChecks`, or `functionProvenance`.
  Split into `TODO-8087` (stop eager per-pass PSIR writeback), `TODO-8088` (port small post-lowering transforms), `TODO-8089` (port inline/link), `TODO-8090` (`SsaBuilder`-backed lowerer), and `TODO-8091` (target-specific `verifySsaModule` parity).

## TODO-7956

- 2026-12-18 (split from TODO-7719): the quantifiers and `->` work in bodies, but the contract half did not fit. `require(...)` and `ensure(...)` arguments are strings, and `HirContractClauses.cpp` accepts only one comparison of integer literals, parameters, `count(parameter)` and `result` (`classifyContractOperand`); any other `require` text is dropped without a check and any other `ensure` text is an error. A quantifier clause needs the clause parsed, validated and emitted as an expression, which is a change of the contract subsystem and not of the quantifier feature. Landed: the lexer, parser, `->` operator, `rewriteQuantifiers` and value blocks that hold loops; open: TODO-7956.

## TODO-6306

- 2026-11-26 (TODO-6117, release build, macOS arm64, `primec --emit=native`, one program: 3,000,000 times `[StringArena] arena{beginStringArena()}` around `[String] text{stringFromI32(round)}`, then a print; `/usr/bin/time -p`, 5 runs):

  | Build | Real | Per arena |
  | --- | --- | --- |
  | before (regions of an ended arena stay mapped, read and write) | 0.19 to 0.25 s | about 0.07 microseconds |
  | after (regions protected at the end, access given back by the next arena that reuses one) | 5.9 to 6.1 s (first run 11 s) | about 2.0 microseconds |

  The added cost is two system calls per arena that reuses a region (`mprotect` no access at the end, `mprotect` read and write at the begin), about 1 microsecond each. Protecting one 16 KiB page instead of the whole 256 KiB region took the same time (5.5 to 6.1 s), so the call dominates, not the pages. The handler installation (two `sigaction` calls) happens once, when the first region is mapped. Measured in a quiet moment; the machine was loaded later (load average above 100) and then both builds ran 5 to 30 times slower, with the same ratio.

## TODO-6019

- 2026-11-17 (found by TODO-5920): `examples/apps/text_editor/make.prime`
  against `scripts/packaging/build_native_app.sh` (appkit, release build
  directory, one worktree, nothing launched). Same: the generated C++
  (`primescroll.cpp`, 1,153,458 bytes, SHA-256 3b0b0cb3...) and the
  `otool -L` library list of the executables. Differences: (1) the
  runner always passes `-O<n>`; without one `primec` optimizes a native
  program at level 2 (compiler/bin/src/main.cpp), so make.prime says
  `cc.optimize(2i32)`; with the default 0 the executable is 1.8 MB
  instead of 1.0 MB. (2) The executables differ in 8 bytes of size and
  in content (1,015,336 and 1,015,344 bytes): paths in the object
  files, not code, since the C++ is identical. (3) The executable is
  `<project>/out/primescroll`, not a path the caller names. (4) The
  runner leaves `out/primescroll.cpp`; the script deletes it
  (fixed by TODO-6018). (5) No `--direct` form: no step copied
  `libps_ui_appkit.dylib` (fixed by TODO-6017: `--option direct=true`). (6) The backend libraries are
  CMake products; the graph reads them through `--option build_dir`
  and cannot build them (needs command steps, not planned yet). (7) Cold
  `primec build` of the folder 3.4 s of which the script compile is
  about 2.5 s (TODO-6016).
- Startup was not measured: `scripts/dev/measure_startup.sh` shows a window
  and the agent may not open one. A person measures both (this leaf).

## TODO-5603

- 2026-11-19 (agent allowed to show windows until 07:20; fresh `ditto` copies of the master bundle at scratch paths,
  never the installed app; load 5 to 22 from other jobs, never under 4): `--open` on a copy signed and warmed as the
  install recipe does. (1) 10 runs, no file, three rounds: first text 296, 305 and 362 ms (loads 6 to 17, round
  loads rose to 27); with `small.txt` 330 ms (load 9.5 to 13.5). (2) first launch after install and warm-up, three
  fresh copies, `--runs 1` twice each: warm-up (first) `main` 71.9, 55.7 and 57.2 ms against 48.8, 52.0 and 50.1 ms
  for the second launch (an earlier first try measured 834 ms because the probe library had been rebuilt just before and is
  itself new code). (3) `--open --sample --runs 3` at load 9.4: `main` 60, `app_init` 164, `loop` 205, window 234, first
  text 242 ms; `ps_ui_init` 101 ms (sampled: `-[NSApplication init]` 44 to 49 percent, the menu-bar presentation
  instances 21 to 37 percent), `window_create` 17, `window_show` 9, `text_view_create` 3.5; no verdict, since the
  condition is a load under 4. `log show --last 20m --predicate 'process == "PrimeScroll" OR process ==
  "SafariPlatformSupport.Helper"'` printed no entries. TextEdit and the reference editor figures are in docs/architecture/NativeUiPlan.md
  section 1.

- 2026-11-09: launch audit (M3 Pro, 11 cores, 18 GB, macOS 27.0.1
  26A434). Tools: `scripts/dev/measure_startup.sh` with
  `tools/startup_probe/startup_probe.c` (phases from the kernel's process
  start; time inside interposed ps_ui calls before the first
  `ps_ui_wait_event`; optional 1 ms main-thread sampler; session
  injection through `PS_PROBE_SESSION`), the unified log, and a scratch
  reference editor (Objective-C++, one NSWindow, NSScrollView and
  NSTextView, policy Prohibited, exits after its first drawRect).
  Snapshot mode reads no preferences or session and never activates.
- `DYLD_PRINT_STATISTICS` prints nothing under dyld4.
  `DYLD_PRINT_LIBRARIES` (images, not counting "move loaded to delayed"
  lines): installed 1274 (1403 lines, baseline 1404), master 1269,
  hello_button 1266, reference editor 1263. WebKit is image ~950 in all
  of them, AppKit's own closure.
- Snapshot medians, load ~10, ms from process start
  (main/app_init/loop/window/text): master 06268bdc7 bundle
  26/113/167/210/217 (15 runs); installed 2026-10-27 32/121/175/212/220
  (15); reference editor main 13, finishLaunching 92, orderFront 150,
  text 192 (15). Interleaved 15 runs of the same primec's builds:
  handlers 2cead3370-era 179, loop 279a3d4b3 213, reference 212 (text).
- Inside the 50 ms from app_init to loop (no file): window_create 34-38,
  window_show 2-17, text_view_create 3-4, ~120 menu/pref calls 1.5 ms in
  total, PrimeStruct code under 2 ms. ps_ui_init 85-112 ms (sampled:
  -[NSApplication init] 63%, of which _NSInitializeAppContext and the
  menu-bar presentation's WindowServer connection most).
- Document and session (master, load ~10, 9 runs): `.prime` 50 KB as
  argument loop 241 (set_toolbar 61, load 5, highlight 3); session
  small.txt + editor.prime + plan.md (preview 1) loop 559, window 245,
  text 254 (add_tab 2x 166, set_toolbar 4x 112, set_preview_mode 94,
  window_create 3x 46). Earlier runs: plan.md preview only +300-350,
  missing session file +0. Sampled: add_tab is tab-group layout under
  -[NSWindow _addTabbedWindow:ordered:]. Open-file event after a
  restored session: new tab, window_create 16 + add_tab 86.
- New code (cdhash never seen), direct exec, snapshot: editor exe
  exec-to-main 357-517 against 18-34 after (4 trials); 50 KB hello_window
  341-349 against 16-29; plain C `int main` wall 299-369 against 52-63;
  reference editor main 255-280 against 12-20; new dylib only 194-246
  against 14-26; master bundle (exe and dylib new) 428. Log of one:
  amfid "adhoc signed" (no chain), syspolicyd "GK process assessment",
  CloudKit ticket lookup 149 ms (QUIC connection reused, request
  timeouts 3.0 s), "ticket not available", XProtect scan 11 ms, kernel
  AppleSystemPolicy "evaluation result: exec, allowed, cache" wakes the
  waiting exec. Later launches: cached, ~10 ms of amfid per image.
- Load: during another agent's release gate (load 85-126, swap 2.8 GB
  used, 85 MB free) the reference editor's first text was 473-1057 ms
  (6 runs); PrimeScroll installed first draw 240-383, hello_button
  window 605-1169; one run with 3916 major faults reached its first
  window at 1173 ms.
- Unified log, user launches (request -> Launch Services CHECKIN):
  11-08 21:45:21 207, 21:45:56 61, 21:52:27 149, 22:43:55 96; 11-09
  09:50:20 160, 10:29:11 81, 10:31:29 119 ms. Login relaunch 11-07
  18:50:57 5610 ms (launched stopped, role LaunchTAL). 10:29:11 (Finder
  opened a document): spawn +3, amfid dylib +30, CHECKIN +78,
  SignalReady (finishLaunching done) +353, odoc +393, "Restoring
  windows" +430, CursorUI (text view key) +480, AutoFill helper +483;
  Finder's double click was 10:29:11.007, its "Asking CSUI to launch"
  .320. 10:31:29: CHECKIN +110, SignalReady +560, odoc +600, CursorUI
  +900. 21:45:21: linkd rejected AppIntents registration 4 times
  (requiresValidatedBundle), WritingTools/GenerativeModels availability
  +380, Spotlight donation +540 and +920.
- The user's saved session (`ps.list.session.files`) names one file under
  ~/Library/CloudStorage/OneDrive-Arm that no longer exists; a failing
  stat there takes 0.04 ms, but a present, evicted cloud file would be
  downloaded by `loadFile` before the first frame.
- Not measured here (needs a person at the machine): the Launch Services
  path with the probe (`scripts/dev/measure_startup.sh --open`), the first
  Finder launch after an install, a launch after a reboot, Instruments
  App Launch.
- 2026-11-09, the guard: dyld's `DYLD_PRINT_LIBRARIES` lines include
  "move delayed to loaded: name" (105 of them for PrimeScroll), which the
  earlier counts took for images: the distinct image paths are 1164 for
  PrimeScroll, 1161 for a plain AppKit program with one window and text
  view (tools/startup_probe/reference_app.m). Images PrimeScroll loads
  and the reference does not: libps_ui_appkit.dylib, MenuBarClientCore
  and (not every run) CampoUIServices. Linking AVKit adds AVKit,
  AVKitCore and PIP (checked with DYLD_INSERT_LIBRARIES on PrimeScroll:
  6 extra images against the guard's limit of 4). CTest
  `PrimeStruct_native_ui_startup_guard` builds hello_window and
  PrimeScroll natively and runs `scripts/dev/measure_startup.sh --runs 3
  --reference <reference_app> --max-extra-images 4` on each (about 20 s;
  hello_window 2 extra images, PrimeScroll 2). The probe also reports the
  peak resident set (101 to 105 MB in snapshot mode), so
  `scripts/measure_app_startup.sh` (whose mean included the snapshot's
  600 ms idle wait) is removed. The probe imports the calls a backend may
  predate weakly, so it loads into an app built before them.




## TODO-5932

- 2026-11-21 (release build of the branch that adds TODO-6172, macOS arm64, `primec` release, one run each; `/usr/bin/time -l` for instructions retired and real time; the C++ compiler is the system `clang++`). `--emit=optexe` against `--emit=optcpp` (the same C++ text, not compiled):

  | Program | `optcpp` (front end) | `optexe` | Generated lines |
  | --- | --- | --- | --- |
  | empty `main` | 0.02 s, 69M | 0.91 s | 555 |
  | benchmarks/call_fib.prime | 0.02 s, 86M | 1.38 s | 609 |
  | benchmarks/json_parse.prime | 0.03 s, 250M | 0.84 s | 893 |
  | examples/apps/http_hello (link flags missing, so the link step failed after the compile) | 1.29 s, 14.6G | 4.18 s | 23,739 |
  | benchmarks/http/bench_server.prime (same) | 1.45 s, 16.7G | 4.27 s | 35,930 |

  Of the empty `main`'s 0.91 s, `clang++ -std=c++23 -fsyntax-only` of the generated unit is 0.64 s; one header alone costs 0.06 s (`<cmath>`) to 0.28 s (`<vector>`). With the include block precompiled (`-x c++-header`, 15.6 MB, 0.60 s to build once) and `-include-pch`, the empty `main` compiles in 0.39 s instead of 0.70 s (`-O2 -ffp-contract=off -pthread`, no link). So a library translation unit would pay at least the same fixed cost as the program.

- 2026-11-26 (TODO-6275, `build-release/primec` of 2026-11-25 07:28 from the main checkout, which has the precompiled header of TODO-6174; macOS arm64, Apple clang; the machine was loaded by other sessions, load average 33 to 58, so the figures are user CPU seconds of `clang++ -std=c++23 -O2 -ffp-contract=off -pthread -include-pch <runtime pch> -c`, 5 runs each, the first of a set often cold). The program is examples/apps/http_hello (27,377 generated lines, 98 functions): `/std/http*` 41 functions and 18,281 lines (67 percent of the lines), other `/std` 53 functions and 3,823 lines, the program 4 functions and 4,523 lines. Libraries could not be used for the split itself: `--emit=lib stdlib/std/http/http.prime` is refused (not self-contained as a root, TODO-6032), and the consumer of `--emit=lib stdlib/std/http/server.prime` fails to parse the interface (TODO-6278). So the unit was split by hand, which is what option B would emit: each `ps_fN` function body was assigned to a path by its `missing return in IR function <path>` string, then three units were made from the one text (functions left out stay as the forward declarations the unit already has; the library's functions marked `used` so the compiler keeps them):

  | Unit | CPU seconds (min, spread of the quiet runs) |
  | --- | --- |
  | the whole program, as `--emit=optexe` writes it | 1.62 to 1.64 (loaded runs 1.65 to 2.95) |
  | runtime and fixed part only (every function left out) | 0.43 to 0.49 |
  | library unit: the 41 `/std/http*` functions plus the fixed part | 1.00 to 1.08 |
  | consumer unit: the other `/std` and the program, without `/std/http*` | 1.30 to 1.69 (noisy; 1.10 on one quiet run) |

  So the C++ compile that belongs to the library's functions is about 0.55 to 0.6 s (library unit minus the fixed part), 35 percent of the 1.63 s compile of the whole program; with its own copy of the fixed part the library unit costs 1.0 to 1.08 s, and the two units together 2.3 to 2.8 s against 1.63 s as one, because each unit pays the runtime and no inlining crosses the boundary. A change in the consumer alone would skip the library unit and save at most 0.6 s of the 1.63 s. The link of the executable is 0.4 to 0.6 s CPU either way. `-ftime-trace` agrees on shares: of the function-level optimizer time, `/std/http*` functions 1.14 of 3.1 s (37 percent), the runtime in the unit 1.45 s (47 percent), the rest 0.52 s.
  decision: B does not pay yet: the library part is 0.55 to 0.6 s (1.0 s only if its copy of the fixed runtime cost is counted, which option B would pay on top), under the owner's 1 s trigger, on the largest stdlib module a program uses.

## TODO-6305

- 2026-12-01 (TODO-6305 and TODO-6355, release build, macOS arm64, `/usr/bin/time -l primec --dump-stage=ast-semantic`, instructions retired, three runs each; the machine was at load 300 to 500 so wall time is not reported): the measured program has 40 functions of seven `Vec3` operator sites each, whose operands are fields of a struct, results of calls, parameters and locals, and whose `minus` appears only on a field operand (280 sites). Each function is `[return<Vec3>] step_N([Body] body, [Vec3] push, [f32] dt)` over `import /std/math/Vec3` and `[struct] Body() { [Vec3] pos{...} [Vec3] vel{...} [f32] mass{1.0f32} }`, with the body `[Vec3] drift{body.vel * dt}`, `[Vec3] moved{body.pos + drift}`, `[Vec3] pulled{body.pos - moved + push / body.mass}`, `[Vec3] a{origin() + unit_x()}`, `[Vec3] b{unit_x() + a}`, `[Vec3] c{(a + b) * 0.5f32}` and `return(pulled + c + body.pos)` (`origin` and `unit_x` are `[return<Vec3>]` functions of the program), and `main` adds the 40 results. Before: 1,334M instructions, because no site named `minus` before validation, so `vec3_sub_internal` came from the validator's demand and the program was validated twice. After the prediction types calls, methods and fields: 750M (minus 44 percent), one validation and one restart. An empty program is 67M. One round (import, text filter, parse) of that program is 83M, 11 percent of the compile that is left; one round of the 8-line Vec2 program (`a + a`, `a*2.0f32`) is about 22M of 143M, 15 percent (CPU time of the round: 8 ms of which import 7, text filter 0.2, parse 0.15; for the large program import 8, text filter 4.5, parse 2). A cache that kept the parsed manifests and the verified text of each extracted symbol across the rounds of one compile was built and measured: 146M to 143.5M instructions for the Vec2 program (2 percent), so it was dropped; what a restart repeats is the work of the round, not the file reads. The restart cost is above the 10 percent that the leaf named, so TODO-6356 holds the next step (append the helper closure to the first round's parse). The full fix of TODO-6305 (the validator takes a helper midway) was read against the pass manifest and the pipeline and is not one commit: see its implementation_notes.


## TODO-7357

- 2026-12-19 (lang-b): attempt to remove the AST fallbacks. With `currentHirPublishedFacts` no longer honouring `withoutHirProduct` (all 43 regions in `compiler/ir/lowerer` off), `hsk1_tutor` and `todo_web` change in `--emit=ir`, `--emit=optcpp` and `--dump-stage ir_lowered` (`hsk1_tutor.optcpp.cpp`: `frame[109]` becomes `frame[70]`); the other four apps are identical. The cause seen is the same one the regions guard: a `Reference<Writer>` binding keeps its declared text under the AST path and resolves to `/std/html/Writer` under the HIR path, so the lowered locals differ. The byte-identical acceptance therefore needs the HIR path to reproduce the AST answer region by region, or the owner to accept the new (smaller) output. The leaf is split per lowerer directory (TODO-7965..TODO-7968) and the `Program` input is TODO-7969; `IrLowerer::lower` has no AST-free emitter path because `HirModule` holds no AST pointers and 66 files walk `Expr` trees.

## TODO-7891

- 2026-12-18 (lang-b, first attempt, not gated): the attempt to land TODO-7891 whole was run out of room before one build, so none of it is verified by a gate. What the attempt showed:
  - The lowerer needs a HIR-owned copy of the product's string table, type table, definitions, sum type/variant metadata, collection specializations, try facts, binding facts (and their node index), local-auto facts, struct field metadata and the query-fact source-position index. The attempt adds them to `HirPublishedFacts` (`publishProductTables` in `compiler/ir/hir/HirCallTargets.cpp`) with readers in `core/IrLowererHirFacts.h` (`hasHirPublishedFacts`, `hirString`, `findHirDefinition`, `lookupHirCallTarget`, `hirDefinitions`, ...).
  - Dropping the plumbing (`semanticProgram`, `semanticIndex`, `semanticProductTargets` parameters, fields and lambda captures in 150 files) is mechanical but a token-aware codemod is needed: regex rewrites of guards and designated initializers cut statements in half in a dozen places (`stateOut\n}` in `IrLowererLowerInferenceSetup.cpp`, a truncated `makeCallResolutionAdapters`, a truncated input guard in `IrLowererLowerStatementsCallsStage.cpp`). A pair of overloads (without and with the product) collapses to one signature; keep the second definition, delete the first.
  - The coverage validators and the completeness matrix move to `compiler/ir/src/product_validation/` and run from `prepareIrModule` (`primec/ir/IrSemanticProductValidation.h`: `validateSemanticProductForLowering`) under an `HirLoweringScope`. They keep `(program, const SemanticProgram *, error)`, so the four `*_semantic_product_rejects*` test files only change what they call.
  - `IrLowerer::lower` takes `const HirModule &` in the slot of the product and loses the trailing `const HirModule *`; `TestCommand.cpp` and `LibraryBuild.cpp` build the HIR with `lowerAstToHir` when the pipeline output has none.
  - Tests: 197 `.lower(program, &semanticProgram, ...)` calls become `lower(program, primec::testing::hirForLowering(program, semanticProgram), ...)` (`tests/support/HirForLowering.h`). More than 30 helper-level test files pass `&semanticProgram` or a `SemanticProductTargetAdapter` to lowerer helpers and need `HirCallTargetsScope` instead; they were not touched.
  - Syntax-only checks of the 228 lowerer translation units passed (apart from the files named above) before the test work started; nothing was linked or run. The work is on branch `lang-b-dev` of the lang-b worktree.

## TODO-7969

- 2026-12-19 (lang-a): attempt. Read the lowerer for what it takes from the AST before changing a line. `compiler/ir/lowerer` is 428 files and 97,456 lines; `program` is named in 66 files (230 times), but the bodies are walked through `Definition` pointers: `const Expr &` appears 2929 times in 315 files, `.args()` 1825 times, `.name()` 940, `isMethodCall` 386, `isBinding` 216, `templateArgs()` 213, `bodyArguments()` 135, `transforms()` 81. `HirExpr`/`HirStmt` keep `TypeId`s, call targets and locals, but no expression transforms, no template-argument text, no names beyond symbols and no body-argument shape, so a first directory (`effects/`: `validateProgramEffectsForBackendSurface` reads `effects(...)` transforms on every expression) cannot be ported before the HIR carries them. One commit cannot do this. The leaf is split into TODO-7971 (the HIR carries what the emitters read), TODO-7972..TODO-7975 (the analyses, then the emitters by directory) and TODO-7976 (the signature); TODO-7969 closes with them. Not done on purpose: giving `HirFunction` a `const Definition *` so the signature drops `Program` at once. That meets the signature test and none of the intent (lowering from the HIR), and keeps every AST walk; it is a decision for the owner.

## TODO-7973

- 2026-12-19 (lang-a): attempt. Surveyed `pipeline/` (33 files, 152 `const Expr &` uses, 93 `const Definition`, 65 `defMap`, 106 `LocalMap`), `structs/` (32 files: 298, 259, 163, 143) and `bindings/` (25 files: 131, 55, 60, 53) before changing a line, and found the directories cannot be moved one at a time. 48 `std::function` aliases under `compiler/ir/lowerer` take `const Expr &` (`ExprLocalsValueKindFn` alone is in 54 files, `ExprLocalsPredicateFn`, `BindingKindFn`, `InferStructExprPathWithLocalsFn`, ...), and the `emitExpr`/`inferExprKind`/`resolveDefinitionCall` callbacks appear in 202 files: `pipeline/` builds them from lambdas over the emitters of every other directory and passes them into `structs/` and `bindings/` helpers, so a signature changed in one directory breaks the callers and callbacks of the rest. The per-directory leaves (TODO-7973..TODO-7975) therefore wait for a shared step: TODO-7979 adds an AST-free view of an expression with the read API of `Expr` (and an overlay for the nodes the lowerer builds itself, which carry no `semanticNodeId`), TODO-7980 moves the shared signatures onto it in one mechanical commit, and TODO-7973..TODO-7975 then remove what each directory still reads of `Definition` and `Program`. No code changed for this attempt.

## TODO-7409

- 2026-12-21 (lang-b): attempt. Read the emitter before changing it: a structured function is converted SSA to PSIR (`structureWasmModule`, empty stack between blocks, arguments in locals) and then emitted by the typed-stack walk (`emitTypedInstruction`, `coerceOperands`, `computeLocalLayout`, `inferWasmLocalTypes`), so "instructions from SSA values" is not a swap of one opcode switch: the walk's operand conversions come from a stack of types it tracks while emitting, the wasm type of every local comes from repeated dry-run emission (`typeState.inferring`, up to 64 rounds across the module), and the local layout scans `function.instructions`. A direct translator needs those three replaced together before any opcode family moves, and a block can mix families, so each family also needs the PSIR walk as its fallback until the last one moves. What the attempt delivered instead is the part of the leaf that shrinks bytes: the block-parameter copies at single-predecessor blocks and at a branch's own argument (TODO-7988): -O2 sum 60,912 to 60,886 (the jump patterns: 60,858). The 28 bytes left are copies at joins with several incoming edges, which need a liveness check (a loop re-reading a value defined outside it): TODO-7992. The rest is split by what the attempt found: layout and types (TODO-7989), scalar opcodes (TODO-7990), local/memory/call opcodes (TODO-7991).

## TODO-7990 (2026-12-21, lang-b: released, no code attempt)

Read `emitTypedInstruction`, `coerceOperands` and `opSignature` (`WasmEmitterTypes.cpp`) against the scope. The wasm type
a scalar opcode wants is already a pure function of the opcode (`opSignature`). The only input from the tracked stack is
the actual type of each operand, which decides the conversion (wrap, extend, slot conversion) and, for a deep operand,
the scratch local that holds the values above it. Since TODO-7989 the same actual types exist per SSA value
(`WasmEmitterSsaTypes.cpp`, cross-checked against the emitter on 884 corpus programs), so the types could be passed in. But
the tracked stack must stay for every block that has any opcode of TODO-7991 or TODO-7410, which is nearly every block, and
the positions of deep operands come from the stack shape, not from types. A scalar-only step would therefore add a second
source for a fact the first still supplies, with no deletion and no byte change. The stack can only go when all three
leaves move together. Compile time of a Wasm emit of the 7 benchmark modules at -O2 (best of 5, process start included):
419 ms before TODO-7988/7989, 408 ms after (the dry-run inference of structured functions is gone; startup dominates).

## TODO-7409 (2026-12-21, lang-b: merged TODO-7990, TODO-7991 and TODO-7410 back)

The split into scalar opcodes (7990), local/memory/call opcodes (7991) and helper opcodes (7410) cut across one mechanism:
the emitter's tracked type stack and the PSIR walk that feeds it. A block with any opcode of the next family still needs
the stack, so no family could delete anything alone (finding of the TODO-7990 read, above). Decision 2026-12-21: take it
whole as TODO-7409; 7990, 7991 and 7410 are finished by merge, not done. TODO-7992 left 15 bytes over the jump patterns,
which are `if` results held in locals; the merged leaf removes them by yielding block results.

## TODO-7409 attempt, 2026-12-21 (lang-b): what failed and what landed

Attempted whole. What worked: TODO-7994 (an `if` whose arms store one local that the next code loads first and nothing
else touches becomes an `if (result t)`; checked per `if` with rollback, so a case it does not fit is emitted as before).
It took the -O2 sum from 60,873 to 60,861 and the differential corpus stays at 0 differing. What did not: deleting the
tracked stack. It is read by every opcode emitter, not only the scalar ones: the helper opcodes of `WasmEmitterIo`,
`WasmEmitterHeap`, `WasmEmitterByteHeap`, `WasmEmitterTextHeap`, `WasmEmitterTextOps` and the sync and atomic code pop
their operands from it and take scratch locals (`acquireScratch`) from the emitter state, so no family can be moved
alone, and moving all of them is a rewrite of about 7,000 lines whose design is open (explicit operand locals plus a
peephole, or a stack scheduler over SSA values). The byte target stays short by 3 bytes in `vector_sum`; TODO-7995 holds it.
Slot numbering grouped by type was tried for the local declaration runs and changed no byte, so it was not kept.

## TODO-7393 (2026-12-23, agy-coordinator): re-blocked on SSA lowerer cutover

Investigation found no existing integer-to-integer typed SSA conversion opcodes: all 14 `Convert*` opcodes in
`IrOpcodeTable.h` (lines 142-155) and `SsaOpSignature.cpp` (lines 341-369) are float-to-int, int-to-float, or
`f32`-to-`f64`. `SsaInstruction` only has `SsaInstructionKind::Op` (wrapping `IrOpcode` directly) and
`SsaInstructionKind::Cast` (explicitly bit-preserving, so it cannot implement `SextI32` truncation/sign-extension or
`ZextU8` masking). In addition, `IrLowerer` still emits PSIR (`IrModule`), and `VmFastKernel` fuses `SextI32` sequences
(`AddI32; SextI32`, etc.). Deleting `SextI32` and `ZextU8` from `IrOpcodeTable` (which also shifts contiguous enum
values enforced by `static_assert` and `check_ir_opcode_table.py`) requires `IrLowerer` to emit `SsaModule` directly
(`TODO-7381`) and backends to consume `SsaModule` (`TODO-7388`, `TODO-7391`), or degrading them to multi-op sequences
which breaks fast-kernel fusions without being typed SSA conversions. Re-blocked on `TODO-7381`.

## TODO-8024 (2026-12-23, agy-coordinator): split into 4 phases (TODO-8030..TODO-8033)

Audit of `compiler/ir/lowerer/` showed direct `SsaModule` emission cannot be implemented honestly as a single commit
or thin streaming sink:
- 437 files in `compiler/ir/lowerer/`: 88 reference `IrInstruction`, 80 take `std::vector<IrInstruction>`, 78 access
  `.instructions`, and 44 index `instructions[...]` directly with 155 in-place jump-target backpatches.
- Non-append reads/mutations exist in `ReturnStatementPrep.cpp` (`back()`/`pop_back()`), `CallHelpers.cpp` (`back()`
  peek), `StatementCallHelpers.cpp` (`begin()..end()` scan and `back()`), `LowerStatementsSourceMapStep.cpp`
  (post-lowering index sweep for `debugId`), and `SharedReturnExits.cpp` (retroactive exit patches).
- `SsaFromPsir` still runs up to `MaxInferenceRounds = 6` fixed-point rounds (`SsaTypeTable`) over the whole
  `IrModule`, and post-lowering stages (`applyEntryResultExitCode`, `removeLibraryEntryStub`, `linkLibraries`,
  `expandIndirectCalls`, `validateIrModule`, `inlineIrModuleCalls`) all consume `IrModule`.
- `compiler/ir/src/optimizer/` already has 0 `buildIrCfg` calls; `IrOptimizer.cpp:220` has 1 (inside
  `verifyIrModuleForOptimization`, only when `verifyEachPass` is true).

Split into:
1. `TODO-8030`: accept pre-built `SsaModule` in `IrOptimizer`/`IrSsaSession` and replace `IrOptimizer.cpp:220`'s
   `buildIrCfg` with `verifySsaModule`.
2. `TODO-8031`: replace raw `instructions[...]` backpatching and `pop_back()`/`back()` peeking in `IrLowerer` with a
   label/block emitter seam backed by `IrFunction`.
3. `TODO-8032`: emit typed signatures and local/slot types from `HirModule` during lowering to skip 6-round
   `SsaTypeTable` inference.
4. `TODO-8033`: add `SsaBuilder`-backed emitter in `IrLowerer`, port post-lowering transforms to `SsaModule`, and wire
   `IrLowerer -> SsaModule -> IrOptimizer -> emitSsa`.
