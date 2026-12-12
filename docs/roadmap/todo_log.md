# PrimeStruct TODO Investigation Log

Dated investigation/progress notes for currently-open `docs/roadmap/todo.md`
task blocks. Each section's heading matches a `TODO-XXXX` in that
file. When a task closes, fold whatever's still relevant into its
resolution note in `docs/roadmap/todo_finished.md` and delete its section
here - this file only ever tracks OPEN tasks' history, same
open-work-only scope rule as `docs/roadmap/todo.md` itself.

## TODO-5977

- 2026-12-10 (survey of the 81 `auto fail*Diagnostic = [&]` lambdas under compiler/sema/src; the shared sink is `SemanticDiagnostics`, reached as `diagnostics_`, which already owns `failExprDiagnostic`, `failDefinitionDiagnostic`, `failDefinitionDiagnosticAt`, `failExecutionDiagnostic` and `failUncontextualizedDiagnostic`; the primary span, the label and the related spans are all chosen there, from the node passed, so no lambda picks a span, label or related span of its own):

  | Group | Lambdas | What differs | Behavior |
  | --- | --- | --- | --- |
  | Bind one expression | 51: `failExprRootDiagnostic` x9, `failStatementDiagnostic` x4, `failNamedArgumentDiagnostic` x2, `failBorrowedBindingDiagnostic` x2 (they wrap another lambda), `failReturnEscapeDiagnostic` (wraps `failReturnDiagnostic`) and 38 single-use ones (`failTryDiagnostic`, `failNumericDiagnostic`, `failCollectionAccessDiagnostic`, `failMethodResolutionDiagnostic`, ...) | the captured expression only (`expr`, `stmt`, `arg`, `param`, `fieldStmt`, `rhsExpr`, `initializer`, `receiver`) | `diagnostics_.failExprDiagnostic(<node>, message)`; the span is that node, no label, no related span |
  | Take the expression per call | 7: `failBlockDiagnostic`, `failExprBodyArgumentDiagnostic`, `failIfDiagnostic`, `failFieldResolutionDiagnostic`, `failLambdaDiagnostic`, `failPickDiagnostic`, `failPickStatementDiagnostic` | the expression is a first parameter instead of a capture | the same `failExprDiagnostic(<param>, message)` |
  | Bind one definition or execution | 4: `failLifecycleDiagnostic`, `failBuildParameterDefinitionDiagnostic`, `failTraitDiagnostic` (definition as a parameter), `failPassesExecutionsDiagnostic` (execution) | the captured node | `failDefinitionDiagnostic(<def>, message)` or `failExecutionDiagnostic(<exec>, message)` |
  | Return a `ReturnKind` | 3: `failInferLateFallbackDiagnostic`, `failInferPreDispatchDiagnostic`, `failInferResolvedCallDiagnostic` | the return value (`Unknown`, the first two through `finish`) | `failExprDiagnostic(expr, message)` then return |
  | Uncontextualized | 1: `failInferGraphDiagnostic` | no node | `failUncontextualizedDiagnostic(message)` |
  | Fallback ladder: definition, else none | 3: `failBuildDefinitionMapDiagnostic`, `failImportDiagnostic`, `failEntryDiagnostic` | an optional `const Definition *` parameter | definition when given, else no context |
  | Fallback ladder: current definition, else none | 4: `failPassesStructLayoutsDiagnostic`, `failOnErrorTransformDiagnostic`, `failContainerHelperDiagnostic` x2 | the validator's current definition, read at call time | the same ladder |
  | Fallback ladder: expression, else current definition, else none | 2: `failPassesDefinitionsDiagnostic`, `failPassesOmittedInitializersDiagnostic` | an optional `const Expr *` parameter | the same ladder with the expression first |
  | Own behavior | 6: `failCapabilityDiagnostic` (execution first, then definition, then none: a third rung), `failInferDefinitionDiagnostic` x2 (drops the message when an error is already set), `failReturnKindDiagnostic` (computes a signature span with `failDefinitionDiagnosticAt`), `failInferGraphCycleDiagnostic` (sorts the cycle's definitions and builds a structured record with related spans), `failKeyValueKeyDiagnostic` (picks one of three messages from the helper name and key type) | real logic | stay, named for what they do |

  Count check: 51 + 7 + 4 + 3 + 1 + 3 + 4 + 2 + 6 = 81.

  Decision: a builder is worth it only for the three fallback ladders (9 lambdas, each repeating the same four-to-eight-line chain of `if` and `return`); `SemanticDiagnostics::failInContext(expr, def, message)` is that chain. The 65 lambdas that only bind a node (the first four groups) are not worth replacing: each is one line, replacing them would put `diagnostics_.failExprDiagnostic(expr, ...)` at every call site (several hundred, touching 60 files) for no change in behavior, and a lambda keeps the captured node out of every call. They stay as the named bind-a-node shorthand. The six lambdas with logic of their own stay.

## TODO-5688

- 2026-11-30 (TODO-6231, release build, macOS arm64, `primec --emit=ir examples/apps/todo_web/main.prime`, `/usr/bin/time -p`, 6 runs each alternating, load average 15 to 22 from other workers): before (no recording) 1.98 to 2.13 s, after (demands and call edges recorded, inference run once per validation) 1.96 to 2.05 s (one 2.44 s outlier under load). No measurable cost, so the inference can be used by option A or C without a time argument.

## TODO-6311

- 2026-11-27 (TODO-6311, release build, macOS arm64, `primec --emit=vm`, a loop of 5,000,000 calls of a `Function<i32, i32>` that the program reassigns on a branch never taken, so the call stays an indirect call; `/usr/bin/time -p`, 3 runs each, machine load average 70 to 130 from other workers, so only the ratio counts):

  | Kernel | User time | Real |
  | --- | --- | --- |
  | step kernel (`PRIMEVM_KERNEL=step`, where a module with the opcodes ran before) | 1.04 to 1.06 s | 2.8 to 3.0 s |
  | fast kernel | 0.11 to 0.12 s (compile included) | 0.15 to 0.22 s |

  About 9 times less user time. The compare chain of the expansion was not measured on the VM: no target takes the expansion into the VM any more, and its cost is the chain length times a compare and a branch per call.

## TODO-6306

- 2026-11-26 (TODO-6117, release build, macOS arm64, `primec --emit=native`, one program: 3,000,000 times `[StringArena] arena{beginStringArena()}` around `[String] text{stringFromI32(round)}`, then a print; `/usr/bin/time -p`, 5 runs):

  | Build | Real | Per arena |
  | --- | --- | --- |
  | before (regions of an ended arena stay mapped, read and write) | 0.19 to 0.25 s | about 0.07 microseconds |
  | after (regions protected at the end, access given back by the next arena that reuses one) | 5.9 to 6.1 s (first run 11 s) | about 2.0 microseconds |

  The added cost is two system calls per arena that reuses a region (`mprotect` no access at the end, `mprotect` read and write at the begin), about 1 microsecond each. Protecting one 16 KiB page instead of the whole 256 KiB region took the same time (5.5 to 6.1 s), so the call dominates, not the pages. The handler installation (two `sigaction` calls) happens once, when the first region is mapped. Measured in a quiet moment; the machine was loaded later (load average above 100) and then both builds ran 5 to 30 times slower, with the same ratio.

## TODO-5931

- 2026-11-20 (TODO-5931, release build, macOS arm64, `primec --emit=vm`, loaded machine, alternating runs, min of 20, instructions retired via `/usr/bin/time -l`; twice, identical instruction counts):

  | Program | Instructions | Real |
  | --- | --- | --- |
  | empty `main` | 61M | 0.01 s |
  | one `linearToSrgbChannel` call, `import /std/math/*` | 3293M | 0.22 s |
  | same call, source of color.prime only (`import<"colorsrc.prime">`) | 425M | 0.03 s |
  | same call, color.psa (`--library`, 80 KB) | 1226M | 0.08 s |
  | one `Vec2` built and read, vector.prime as source | 759M | 0.06 s |
  | same, vector.psa (`--library`, 125 KB) | 1247M | 0.08 s |

  The library costs about 1.2G instructions per link whatever it holds, more than compiling the source it replaces. Building `std.psa` is also refused for matrix, quaternion, image, text/string and map today, and a method with an explicit `self` is seen with one parameter too many through the interface. Decision: low-value, archived without building (threshold: 20 percent of the compile time of a typical program).

## TODO-6093

- 2026-11-20 (the TODO-5931 measurement repeated after TODO-6091 and TODO-6092; release build of master b119b45cf, macOS arm64, `primec --emit=vm`, 20 alternating runs, min of 20, instructions retired from `/usr/bin/time -l`, run twice; the two passes agree to 0.1 percent, the table is the second). The libraries are copies of stdlib files whose `namespace std` is renamed (`lcolor` from math/color.prime, `lvector` from math/vector.prime, `lpath` from path/path.prime) because the real stdlib cannot be consumed as a library today (below); the source runs import the same copy with `import<"lcolor.prime">`, the library runs use `import</lcolor>` and `--library lcolor.psa`, and the programs call one function of each. `lpath` imports `/std/text/*`, `/std/text/view/*` and `/std/collections/vector/*` (it holds its own copy of them, which the link shares by `sharedRoots`), and the programs that use it import the first two from source (the program needs `StringView`).

  | Program | Source | Library | Library / source |
  | --- | --- | --- | --- |
  | empty `main` | 61.5M | | |
  | one call of `lcolor` (82 KB archive) | 379.7M | 182.1M | 0.48 |
  | one `Vec2` dot of `lvector` (129 KB) | 656.7M | 200.1M | 0.30 |
  | one call of `lpath` (338 KB), text from source | 6485.5M | 5899.1M | 0.91 |
  | all three in one program, text from source | 7507.7M | 5997.6M | 0.80 |
  | only `import /std/text/*` and `/std/text/view/*` (no module) | 5749.9M | | |
  | real stdlib: `import /std/math/*`, one `linearToSrgbChannel` call | 3291.1M | | |

  Real time is 0.01 s for the empty program, 0.02 to 0.03 s for color and vector (both ways), 0.51 s against 0.48 s for path, 0.60 s against 0.48 s for all three. Before TODO-6092 the same library runs cost about 1.2G instructions more than their source; they now cost 120M (color) to 140M (vector) over the empty program, which is the build id (the SHA-256 of the 22 MB `primec`, 129M over an empty `main` in all) plus the archive and the link.

  What the numbers say. (1) A library of a module that is the whole cost of a program is 2 to 3.3 times cheaper than its source (color 0.48, vector 0.30): the archive load, the splice and the link are about 2 ms, and the 129M of build id is what remains. (2) A typical program that imports several modules is dominated by `import /std/text/*` and `/std/text/view/*`: 5750M, 77 percent of the 7508M of the three-module program, and that is `String`, which cannot be a library (TODO-6032: `stringFrom` takes a `string` parameter used beyond `count()`). With text from source the three libraries save 1510M, 20.1 percent of the program; path alone saves 9 percent (its own cost is mostly the text imports of its source). So the measured gain reaches the 20 percent bar only in a program that imports exactly the three library-able modules and nothing else of weight, and it misses it for one module. (3) `import /std/math/*` is 3291M because it also brings matrix and quaternion, which cannot be libraries; color and vector as libraries would save at most about 0.5G of that.

  Why the real stdlib cannot be consumed as a library today, apart from the numbers. Every stdlib library has the root `/std` (the root of a library is the first path segment of its symbols), and `loadLibraries` refuses two libraries that own one root: `--library color.psa --library vector.psa` gives `library color and library vector both own /std`. And `import /std/math/*` splices the library interface (the root is owned) and then also the stdlib source (the stdlib pass reads `sourceStdImports` of the expanded text without asking who owns the root), so the definitions exist twice: `cannot link library color: duplicate definition of /std/math/linearToSrgbChannel`; with `import /std/math/linearToSrgbChannel` it is the same. A stdlib library therefore needs a decision, not a patch: one `std.psa` for all of `/std` (then every stdlib module has to build, and text, image, matrix and quaternion do not), or roots below `/std` (`/std/math`), and in both cases the stdlib pass must skip a module the library owns. `IrLinkOptions::sharedRoots` (`/std`, compiler/driver/src/LibraryLink.cpp) only removes a duplicate at the link, after the front end has already paid for the source; the namespace-ownership check (`checkProgramDefinesNoOwnedPath`, compiler/driver/src/LibraryOwnership.cpp) looks at the program's own definitions and imports, not at stdlib splices.

  Cannot be a library today (`--emit=lib` of the file): math/matrix and math/quaternion (`unsupported return type`), image/image (`unsupported return type`), text/string (`stringFrom`, a `string` parameter used beyond `count()`, TODO-6032), text/shared, text/view (`unsupported binding`), collections/map (`unknown import path: /std/collections/equality/*`), collections/equality, errors, buffer_checked, buffer_unchecked, ring_buffer and slice (result, receiver or body shape, TODO-6032), file, dir, glob, sync, scene, ui/events, http/http and http/server, build, build_runner, build_step, gfx, ui/native and web (shapes, `on_error` handlers, unknown call targets). Builds: math/color, math/vector, path, os, json, html, net, maybe, result, panic, tuple, cursor, text/interner, secret, string_map, unicode, unicode_data, unicode_norm, unicode_norm_data, collections/vector, soa and soa_storage, http/files, bench_non_math.

  Decision: not reopened. The bar was at least 20 percent of the compile time of a typical program that imports several stdlib modules, achievable today without language changes; the best measured case sits at 20.1 percent with every other import of weight left out, and a stdlib library is not consumable without a decision about the ownership root of `/std` (and, for most of the value, `String` as a library). TODO-5931 stays archived with these numbers. Found on the way: `import /std/*` ends the compiler with an uncaught `std::out_of_range` (TODO-6094); the fixed cost left is the build id (TODO-6093).

## TODO-6097

- 2026-11-20 (the benchmark of TODO-5931 and TODO-6093 rerun with the real stdlib files as libraries; release build of the TODO-6097 change, macOS arm64, `primec --emit=vm`, instructions retired from `/usr/bin/time -l`, min of 5 runs). The libraries are `primec --emit=lib` of `stdlib/std/math/color.prime`, `math/vector.prime` and `path/path.prime` themselves (roots `/std/math/ColorRGB` and so on, no copy with a renamed namespace). The library runs write `import</std/math>` (and `import</std/path>`) before the imports of the source runs; the programs are the ones of the TODO-6093 table. Outputs and exit codes of every pair are equal (checked for the three-module program: 79 both ways).

  | Program | Source | Libraries | Libraries / source |
  | --- | --- | --- | --- |
  | empty `main` | 62.3M | | |
  | `import /std/math/*`, one `linearToSrgbChannel` call | 3313.3M | 3066.7M (color) / 2405.6M (color and vector) | 0.93 / 0.73 |
  | the same plus one `Vec2` length | 3322.5M | 2412.5M (color and vector) | 0.73 |
  | `import /std/text/*` and `/std/text/view/*` only | 5736.3M | | |
  | one `is_absolute` call of path, text from source | 6591.5M | 5916.2M (path) | 0.90 |
  | color, vector and path in one program, text from source | 10379.3M | 8532.4M (all three) | 0.82 |

  Notes. (1) Several stdlib libraries now link (color and vector, and all three), and `import</std/math>` plus `import /std/math/*` no longer gives `duplicate definition`; before the change `--library color.psa --library vector.psa` was refused (`both own /std`) and one library gave `duplicate definition: /std/math/ColorRGB`. The stdlib source of an owned module is not read: `--emit-deps` of the one-library run lacks `std/math/color.prime` and lists `vector.prime`, `matrix.prime` and `quaternion.prime` (a test counts it). (2) The 20 percent bar of a typical program that imports several stdlib modules: the program with every library-able module and the text imports saves 17.8 percent, so the bar is not met; a program of `/std/math/*` alone saves 27 percent with color and vector, because the cost of that import is mostly color and vector (matrix and quaternion, which cannot be libraries, are 2.4G of the rest). One module (path) saves 10 percent, because the text modules it needs are 5.7G of its 6.6G. The build id is 62M of every run and is TODO-6093. (3) The stdlib libraries are not added to the default build or the build graph: the bar is not met and `String` (text) is not library-able (TODO-6032). Startup of `primec` without `--library` is unchanged (62.3M for an empty `main`, the 61.5M of the TODO-6093 table was another build; the only change on that path is one empty-vector argument).

## TODO-6030

- 2026-11-18 (TODO-6030, release build, macOS arm64, `ctest -R PrimeStruct_vm_threads_corpus_ --parallel 1`, other agents'
  jobs on the machine at load 17 to 20, so entry times are 1.0 to 1.5 times a quiet run): before, 432 corpus entries
  (the program-matrix suites tasks 270, shared_strings 50, channels 44, mutexes 28, atomics 20, and the 20 `cases` entries) took
  296.9 s in all and the slowest 5.45 s (`cases_4_r1`). The time was the front end of each of the 21 runs of a program. After
  (one primevm process compiles a program once and runs the module n times: `primevm --vm-threads --vm-repeat <n>`;
  `runThreadsCorpus` runs the eager schedule in one process and the 20 threads runs in a second): 89 entries took 70.0 s,
  76 percent less, the slowest 3.2 s alone for each entry except `tasks_25` (task_heap_churn, about 0.9 s of real run per
  threads run, so it keeps 10 rounds of 2 runs; its rounds took 3.0 to 4.7 s here, one 7.4 s under a load spike). Per
  group, before then after: tasks 142.9 then 31.0 s (27 entries), shared_strings 87.7 then 12.6 s (5 entries, 2.3 to
  2.8 s each), channels 20.9 then 3.2, mutexes 15.2 then 4.0, atomics 10.5 then 2.6, `cases` 19.8 then 12.3 s (25
  entries of eager plus 4 runs in place of 5, because `cases_4_r1` was above 5 s; they run `primec --emit=vm` per run
  and stay as they were). Every program still runs on the eager schedule once and under `--vm-threads` 20 times.
- 2026-11-17 (TODO-6027): `scripts/dev/tsan_vm_check.sh --also-runtime`
  (ThreadSanitizer build of primevm, primec and PrimeStruct_vm_byte_tests, 5 threads runs per
  program) ran the 19 corpus programs and the runtime suites vm_threads, vm_threads_sync,
  vm_threads_host, vm_sync_replay (TODO-5901: tests/unit/runtime/test_vm_sync_replay.cpp,
  runtime/vm/src/VmSyncLog.cpp), heap_arenas, tasks, atomics, mutexes and conditions: no
  ThreadSanitizer report, exit 0. The embed sync-replay suite (test_embed_sync_replay.cpp) is a
  `repeated` corpus line and is covered by the release gate, not by this script's ThreadSanitizer
  build. TODO-6027 left the 382 corpus entries alone (each at most 2.9 s alone).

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

## TODO-5757

- 2026-11-09: PrimeScroll master bundle (06268bdc7-era code, the same
  bundle throughout), `scripts/dev/measure_startup.sh --runs 9`, snapshot
  first-text medians, load average in brackets. Quiet: 186 (9), 195 (15),
  210 (10), 218 (15). Gates at normal priority: 604 (99), 514 (114),
  360 (76), 370 (70), 231 (57). Gates with the whole of compile.sh under
  `nice` (default 10): 406 (46), 280 (59), 306 (154), 254 (113), 294
  (45); with compile.sh's own `nice -n 10`: 319 (210), 356 (206), 219
  (168). `taskpolicy -c utility ./scripts/compile.sh --release`: 258 (41),
  but 21 tests in 7 minutes and PrimeStruct_embed_exports timed out;
  stopped. ctest totals: normal 1217 s (with these measurements running)
  and 1067 s; nice 944 s and 1082 s. Timeouts seen: smoke driver at
  normal priority (load ~100) and under nice (load ~200), closures matrix
  under nice (load ~200); each passed alone (smoke 100 s, closures 85 s).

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




## TODO-4737

- 2026-07-23c: implemented the safe, verifiable slice of option (b)
  above - deferred the unsafe slice rather than force it. Added
  `tests/unit/ir_pipeline/test_ir_pipeline_validation_ir_lowerer_helpers_classifies_builtin_method_call_targets.cpp`
  (7 true cases covering every exemption, 6 false cases covering
  wrong arity/wrong call name/unknown target) as a scoped,
  machine-checked version of the gap (c) invariant for this specific
  duplication. Verified with a real before/after diff, not just a
  green run: built and ran the full 1387/1389-case
  `ir.pipeline.validation` suite twice (pre-change via `git stash`,
  then with the change restored), diffed the full sorted list of
  failing `TEST CASE:` names from both untruncated runs - byte-for-
  byte identical set of 40 pre-existing failures both times (none
  touch method-call-target exemption logic), with the new file's 2
  cases / 14 assertions passing on top. Zero regressions, zero
  fixed-by-accident. A general "runs in the lowering pipeline,
  checks every published target" invariant pass still isn't
  implemented - only the duplicated flat-string half of the
  exemption surface is single-sourced and regression-tested.
- 2026-09-03: TODO-4724 closed without a reusable extracted seam
  covering the remaining fuzzy-path-matching lambda - confirmed by
  reading its finished-task entry, it wasn't one of the seams
  landed there (that task decomposed a different function
  entirely). This item's remaining scope is unchanged.

## TODO-5904

- 2026-11-17 (TODO-5900, `scripts/dev/tsan_vm_check.sh --repeats 5`, build-tsan/ RelWithDebInfo with clang++ on macOS arm64, 11 cores): the last
  ThreadSanitizer result of the concurrent corpus. Ten corpus runs (the five program-matrix suites tasks, atomics, mutexes, channels and
  shared strings, and the five compile-run task cases), each program on the eager schedule once and under `--vm-threads` five times:
  all passed and no ThreadSanitizer report was written (`primevm` links libclang_rt.tsan). The hand-built runtime suites of
  `PrimeStruct_vm_byte_tests`, built in build-tsan/ and run by hand (vm_threads, vm_threads_sync, vm_threads_host, heap_arenas, tasks, atomics,
  mutexes, conditions), also passed with no report. The release gate runs every program 20 times; rerun the script, and record its
  result here, before the default flips.

## TODO-5902

- 2026-11-17 (from TODO-5896): four tasks that each sum 10^8 integers in a `while` loop of i64 adds: default schedule (flat loop) 1.14 s real; `--vm-threads` (step kernel per task) 12.5 s real, 46.3 s user on an 11-core machine. The threads are about 3.7 times parallel and each task is about 10 times slower than on the flat loop, so the fast kernel per task is what makes the mode faster than the default for CPU-bound tasks.

- 2026-11-20 (release build, macOS arm64, 11 cores, instructions retired by `/usr/bin/time -l`, the `primevm` compile step included, about 2.0e9 of each): the string loop of TODO-5870 (200000 rounds of a `String`, a 3-byte text and four `append`s) in a spawned task on `--vm-threads`: 27.37e9 before (step kernel per task; two more runs 27.38e9 and 27.42e9), 4.46e9 after (runs of 4.44e9 to 4.49e9), against 4.18e9 for the same loop in a program without tasks and 4.18e9 for the task on the default schedule. So a threads-mode task retires 1.07 times the loop without tasks (was 6.5 times). The 0.28e9 that remain (about 1400 instructions per round) are not the polls at calls: a build without the call poll retired the same 4.44e9 to 4.47e9; they are the threads mode's host calls (the one host lock and the thread's heap arena around each of the loop's `__pstext_*` calls), not measured separately. Default mode guards: the plain loop 4.1807e9 before and 4.1810e9 after, the task on the default schedule 4.1832e9 and 4.1820e9 (a second pair 4.1799e9 and 4.1797e9), `fib(32)` 0.986e9 and 0.968e9 (a second pair 0.946e9 and 0.946e9): the default loop is the `Poll = false` instantiation and has no poll. Four tasks that each sum 10^8 integers (`while` loop of i64 adds): `--vm-threads` 11.93 s real, 44.87 s user and 835e9 instructions before; 0.28 s real, 1.01 s user and 14.9e9 after (the default schedule runs the same program in 0.91 s and 11.7e9 instructions, so the threads mode is about 3.2 times faster in wall time and pays about 1.3 times the instructions per task in this tight loop for the poll at the back-edge; the loop has no calls). Startup of `primevm` is unchanged: a `print_line` program retires 61.4e6 to 62.9e6 instructions before and 61.6e6 to 63.4e6 after (three alternating pairs, the spread is the noise), and the dispatch table of each instantiation is filled on first use, and a run without tasks uses only the default one.

## TODO-5901

- 2026-11-17 (release build, macOS arm64): startup of `primevm -O2` on a task-free program (a `print_line("hello")` main; compile, run and
  exit, 40 runs per sample, `bash` loop timed with `perf_counter`): 15.9, 11.8 and 12.8 ms per run in three samples (the spread is the machine,
  not the change). The only code a run without `--vm-record-sync` and `--vm-replay-sync` meets is one pointer on the VM host (null), one
  null test in `executeVmKernel` for a module without tasks, and the same test per scheduler opcode of a module with tasks; `VmSyncLog` has no
  static state and the flags add no work to option parsing beyond four string compares. No before/after binary was built for an A/B.
- 2026-11-17 (TODO-5901): 30 `primevm --vm-threads --vm-record-sync` runs of a two-producer Mutex and Channel program, each replayed with
  `--vm-replay-sync`: all 30 replays printed what their record printed, and the records covered three different arrival orders (17, 2 and 11
  runs), so replay follows the record and not the eager order; the same with `PRIMEVM_KERNEL=step` (15 runs, no difference). A record is 193
  events (about 1.6 KB) for that program.
- 2026-11-19 (TODO-6028, closed by the owner): the gate keeps `nice -n 10` (TODO-5757). TODO-6026 measured the same five entries alone and with 44 and 60
  busy-loop processes at normal priority (11 cores): at `nice -n 10` they took 5 to 15 times their quiet time, at normal priority 2 to 5 times; a load
  average of 124 was seen on 2026-11-19 with several gates running at once, and a gate then advanced about 1% an hour. Timeouts of 300 s reached by
  entries of 2 to 40 s are not explained by CPU load alone (memory pressure or a stalled disk are the suspects). The owner chose a liveness watchdog
  (TODO-6053) over a priority change.

## TODO-6093 (compiler build id)

- 2026-11-20 (release build, macOS arm64, `primec --emit=vm`, instructions retired from `/usr/bin/time -l`, min of 5 runs; the library is one public `add(a, b)` of 5 lines, the program calls it, `--library lib.psa`). After the change: an empty `main` 62.8M, the same program with the library linked 68.0M, so a linked library costs 5.2M instructions over an empty `main`. Before (the TODO-6093 measurement above, the same method, one build earlier): 61.5M for an empty `main` and 120M to 140M more for a linked library, 129M of it the SHA-256 of the 22 MB `primec`. The before/after pair is not from one binary: a copy of the new `primec` with its `LC_UUID` removed does not start (dyld requires the command), so the full-hash path could not be timed in the same build; the fallback is tested through `BuildIdSource::FullHash` and byte images without an identifier instead. The empty `main` is 0.7M above the earlier 62.1M and 62.3M figures of other builds, which is the size of the new code for a program that never links a library (the id is read only when `--library` or `--emit=lib` runs): startup of a compile without a library does not read the executable.
- Determinism, without a timing assertion (`tests/unit/runtime/test_executable_build_id.cpp`): a hand-built Mach-O image and its byte-identical copy give equal ids in both forms, an image with another UUID and other code gives another id in both forms, an ELF image (32 and 64 bit, both byte orders) yields its GNU build-id note and one without the note yields none, and `primevm` of the test build and a byte-identical copy of it give the same id. A rebuilt different `primec` differs because the linker derives its UUID from the content of the output (Apple ld hashes the output, GNU ld and lld hash it with `--build-id`); the unit test stands for that with images that differ in code and identifier, and the compile-run tests read the real `./primec` id and the archives it wrote.

## TODO-6123 (build command compiler id)

- 2026-11-20 (release build, macOS arm64, instructions retired from `/usr/bin/time -l`, an up-to-date `primec build <dir> --jobs 1` of a one-step `ir` project, three runs each). Before (the step key and the script key each SHA-256 the 22 MB `primec`): 145.4M, 145.5M, 145.8M. After (both keys read `executableBuildId`, the linker UUID): 60.4M, 61.1M (the first run after the change is a rebuild: the old keys miss once). The 85M saved is the two hashes (about 42M each) and nothing else changed. `build` is not the compile path, so startup of a plain compile is not touched.


## TODO-6124 (Wasm refusals per leaf)

- 2026-11-21 (after TODO-6146, `PRIMESTRUCT_MATRIX_WASM_COMPILE_ONLY=1` and `PRIMESTRUCT_MATRIX_WASM_RUN=1` of `PrimeStruct_program_matrix_tests`, 514 programs): 164 compile for Wasm, run under node and agree with the VM (none differs, all list `wasm-wasi`). The 350 refusals, first refusal each: `HeapAlloc` 136, `HeapRealloc` 14, `HeapFree` 5, `LoadStringByte` 2 (TODO-6141); host calls 111 and u8 2 (TODO-6127); `unsupported effect mask bits` 32, atomics 18, channels 16 (TODO-6128); recursive calls a real call cannot take 9 (TODO-6140); the struct parameter prologue 2 (TODO-6145); the graphics substrate 1 (by design) and 2 expected frontend diagnostics. No `unsupported control-flow pattern` refusal is left (38 before TODO-6146).
- 2026-11-21 (after TODO-6145, same probes): 166 programs agree on Wasm (the two struct-method programs `frontend_ctor_only_field` and `pick_payload_struct_method` joined), 348 are refused; the struct parameter prologue is no longer a refusal.
- 2026-11-21 (after TODO-6148, same probes): 168 programs agree on Wasm (`native_string_count_and_indexing_21` and `string_scan` joined), 346 are refused; `LoadStringByte` is no longer a refusal. TODO-6141 is split: the slot heap (`HeapAlloc` 136, `HeapRealloc` 14, `HeapFree` 5) is TODO-6149 and the host call behind `heapLiveBlocks()` and the string heap statistics (87 of the 111 host-call refusals) is TODO-6150.
- 2026-11-22 (after TODO-6150, `PRIMESTRUCT_MATRIX_WASM_COMPILE_ONLY=1` and `PRIMESTRUCT_MATRIX_WASM_RUN=1`, release build, 534 cases): 293 programs agree on Wasm (28 joined: the `heapLiveBlocks()` leak checks of the vector, pick, early-return, slot and element programs), 1 differs (`file_io_errno_newline_png`: TODO-6176), 220 are refused. Refusals by first cause: 140 `CallHost` of a `String` program (`__pstext_alloc` and the other string heap functions behind byte regions: TODO-6177 byte regions, TODO-6178 string heap, TODO-6179 byte operations, TODO-6180 float text), 32 unsupported effect mask bits, 16 channel and condition opcodes and 18 `AtomicStore` (TODO-6128), 11 front-end errors reported at a scratch path (not examined), 2 `ZextU8` (TODO-6127), 1 `/std/gfx` substrate. The 87 statistic programs counted for this leaf were mostly `String` programs too: only 28 needed the statistic alone.
- 2026-11-22 (after TODO-6176, same probes, 535 cases): with the working directory preopened the new case `file_io_write_read_roundtrip` agrees on Wasm (294 listed programs agree, 220 refused as before); `file_io_errno_newline_png` still differs because a failed file open is packed differently on Wasm (TODO-6182) and its probe run crashes node (exit 139) when the garbage handle is closed.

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

## TODO-5933

- 2026-11-21 (reading, no code run): `ScriptEngine::compileEntry` builds an `Options` and calls `runCompilePipelineResult` then `prepareIrModule`; `prepareIrModule` links `options.libraryPaths` (compiler/ir/src/IrPreparation.cpp). `loadLibraries` reads each archive and checks `compilerBuildId` against `currentCompilerBuildId()`, the linker UUID of `selfExecutablePath("")`, the running executable. With 5M instructions for the id (TODO-6093) and about 2 ms for the link, the cost of a library per process is small; the id of an embed host differs from `primec`'s, so archives from `primec --emit=lib` are refused there.

## TODO-6032

- 2026-11-21 (`primec --emit=lib` of each of the 59 `stdlib/std/**/*.prime` files in release, first diagnostic of each): 28 build, 31 fail. The 18 that name a shape fail on: result type 9 (collections/errors, dir, file/errors, glob, http/server, web/fragment_script, sync, text/shared, scene), `string` parameter beyond `count()` 4 (build_step, collections/equality, file, text/string), the canonical collections root 4 (buffer_checked, buffer_unchecked, ring_buffer, slice), a generated tail value 1 (ui/events). The other 13 fail before the shape check because the file is not self-contained as a root (build, build_runner, collections/map, gfx and gfx/experimental, http/http, image, math/matrix, math/quaternion, text/view, ui/native/handlers, ui/native, web). A borrowed sum parameter is refused without a name (TODO-6173).


## TODO-6174

- 2026-11-22 (release build, macOS arm64, wall seconds of `primec --emit=optexe` incl. the C++ compile, machine not idle, one run each): empty `main` 2.09 s with `PRIMEC_OPTEXE_PCH=0`, 1.71 s on the cold run that builds the header (one-off, 15.6 MB), 0.95 s warm; examples/apps/http_hello 3.74 s without, 3.33 s with. The header is `build-release/optexe-pch/pch-<key>.pch`, key = hash of the compiler's `-dM -E` macros under the compile flags, the flags and the header text (compiler/support/src/CppPrecompiledHeader.cpp).

## TODO-6149

- 2026-11-22 (refusal accounting of `PRIMESTRUCT_MATRIX_WASM_COMPILE_ONLY=1`, release build): before the heap 168 cases compiled for `--emit=wasm --wasm-profile wasi`; after it 266 compile, and `PRIMESTRUCT_MATRIX_WASM_RUN=1` finds 265 that agree with the VM (168 already listed, 97 newly listed with `wasm-wasi`) and one that differs (`file_io_errno_newline_png`, no WASI preopen in the runner: TODO-6176). The refusals left, by first cause: 168 `CallHost` (`heapLiveBlocks()` and other `__pstext_*` host calls: TODO-6150, TODO-6127), 32 unsupported effect mask bits, 18 `AtomicStore` and 16 channel opcodes (TODO-6128), 11 front-end errors reported at a scratch path (not examined), 2 `ZextU8` (TODO-6127), 1 `/std/gfx` substrate.

## TODO-6194

- 2026-11-23 (release build, macOS arm64, Apple clang 21.0.0, wall seconds of `primec --emit=optexe m.prime -o m` for `[return<int>] main() { return(0i32) }`, three runs each, `/usr/bin/time -p`). Before the fix (the header is refused, the compile runs again without it, two lines on stderr): 0.69, 0.59, 0.63 s. After: 1.10 s on the cold run that builds the header, then 0.33, 0.33 s warm, nothing on stderr. With `PRIMEC_OPTEXE_PCH=0`: 0.59, 0.58, 0.58 s. A cache left by the old layout (a `.pch` without its `pch-<key>.h`) is rebuilt on the first compile without a refusal.

## TODO-6175

- 2026-11-23 (release build, macOS arm64, node 24.2, `PRIMESTRUCT_MATRIX_WASM_RUN=1 ./PrimeStruct_program_matrix_tests`, every case on `vm-O2` and as `--wasm-profile wasi` under node). Before (fixed 2,097,152 slots, 536 cases): 309 programs agree with the VM, 0 differ, 227 refused. After (relocatable regions, 537 cases): 309 agree, 1 differs, 227 refused; the program that differs is `file_io_errno_newline_png` with exit 139, the node 24 crash of TODO-6187 (it agreed in the before run, the crash is nondeterministic), and the 309 agreeing programs include the one new case `vector_reserve_two_million_slots` (a `Vector<i64>` reserved to 2,200,000 slots, which the old heap refused with `VM heap allocation overflow`). So no refused program was a capacity refusal: the 227 refusals are the byte regions, the string heap and the other leaves already listed. Memory declared by a module with a heap: 576 pages (36 MiB) before, 21 pages (1.3 MiB, shadow stack included) after; `vector<i32>` with one push stays at 21 pages after the run, the 2.2 million slot vector ends at 626 pages (39.6 MB of regions, 18 bytes a slot).

## TODO-6220

- 2026-11-23 (release build, macOS arm64, node 24.2, `PRIMESTRUCT_MATRIX_WASM_RUN=1 ./PrimeStruct_program_matrix_tests`, 537 cases, after TODO-6175 and before this change): 309 programs agree with the VM, 1 differs (`file_io_errno_newline_png`, the node 24 crash of TODO-6187, exit 139), 227 are refused. After `ZextU8`, `LoadU8` and `StoreU8` over slots: 311 agree, 1 differs (the same program, the same crash), 225 are refused: `conv_integer_to_u8` and `conv_float_to_u8` moved from refused to agree and now list `wasm-wasi`. The other refusals are unchanged (byte regions and the string heap: TODO-6177 and the leaves behind it).

## TODO-6177

- 2026-11-24 (release build, macOS arm64, node 24.2, `PRIMESTRUCT_MATRIX_WASM_RUN=1 ./PrimeStruct_program_matrix_tests`, 557 cases, every case on `vm-O2` and as `--wasm-profile wasi` under node). Before the byte regions: 311 programs agree with the VM, 1 differs (`file_io_errno_newline_png`, exit 139, the node 24 crash of TODO-6187), 225 are refused. After: 312 agree, 0 differ, 225 refused; the one program that differed agreed this time (the crash is nondeterministic) and no refused program changed: every refusal left is a `CallHost` of a `__pstext_*` function (TODO-6178, TODO-6179, TODO-6180) or one of the other leaves already listed, so `String` programs need the string heap before the byte regions show in the matrix. The byte regions are checked by the IR tests of test_ir_wasm_heap.cpp against the VM.

## TODO-6179

- 2026-11-24 (release build, macOS arm64, node 24.2, `PRIMESTRUCT_MATRIX_WASM_RUN=1 ./PrimeStruct_program_matrix_tests`, 557 cases, every case on `vm-O2` and as `--wasm-profile wasi` under node, with the string heap, large blocks, the limit, arenas, the byte operations, literals and arguments). Before (after the byte regions): 312 programs agree with the VM, 0 differ, 225 refused. After: 456 agree (298 already listed, 158 new), 1 differs, 80 refused. The one that differs is `file_io_errno_newline_png` with exit 139, the node 24 crash of TODO-6187. The 158 new ones are the `String` programs (concatenation, slicing, comparison, search, literals, the `string_arenas_*` programs and the vector, element and pick programs that keep a `String`); they list `wasm-wasi` through `program_matrix_wasm_strings.h`. The refusals left, by first cause: 32 unsupported effect mask bits, 18 `AtomicStore` and 16 channel opcodes (TODO-6128), 11 front-end errors reported at a scratch path (not examined), 2 `LoadStringLength` (TODO-6226) and 1 `/std/gfx` substrate. No program is refused for a `CallHost` any more.

## TODO-6226

- 2026-11-24 (release build, macOS arm64, node 24.2, `PRIMESTRUCT_MATRIX_WASM_RUN=1 ./PrimeStruct_program_matrix_tests`, 557 cases, every case on `vm-O2` and as `--wasm-profile wasi` under node). Before (after the byte operations): 456 agree, 1 differs, 80 refused. After `LoadStringLength`: 458 agree, 1 differs (`file_io_errno_newline_png`, exit 139, the node 24 crash of TODO-6187), 78 refused; the two that moved are `namespaced_handler_fields` and `text_view_http_literals`.

## TODO-5536

- 2026-11-24 (release build, macOS arm64, `ls -l` of `primec --emit=ir -I stdlib <program> -o x.psir`; before and after TODO-6240 lowers `--emit=ir` for the VM target; the PNG row is the reader of `/std/image/png/read` printing width, height and pixel count, so it is smaller than the 4,381,773-byte program of TODO-6232): PNG reader 2,121,846 to 1,305,658 bytes; `examples/apps/text_editor` 22,186,715 to 6,445,640; `examples/apps/web_app` 14,610,447 to 4,749,980; `examples/apps/http_hello` 12,613,431 to 4,012,423; `examples/native_ui/hello_button` 1,671,596 to 1,415,917; `examples/apps/todo_web` failed (`IR backend does not support recursive calls: run_workers<...>`) and is now 8,493,566.

- 2026-11-24 (TODO-6232, schema v41, same programs, `ls -l`): PNG reader probe 1,305,658 to 366,108 bytes; `examples/apps/text_editor` 6,445,640 to 901,880; `examples/apps/web_app` 4,749,980 to 680,341; `examples/apps/http_hello` 4,012,423 to 575,488; `examples/native_ui/hello_button` 1,415,917 to 203,265; `examples/apps/todo_web` 8,493,566 to 1,233,251. `primevm png.psir` median of 10 runs after: 18.4 ms (no controlled before: the v40 file of that program is no longer produced by the compiler; TODO-6240 recorded about 40 ms).

- 2026-11-24 (TODO-6234, release build, macOS arm64, `primec --emit=vm --dump-stage inline-report benchmarks/startup/png.prime`, the PNG reader printing width, height and pixel count): 90 definitions are reached; `/main` is 4,097 instructions of a module of 59 functions (the 32,582 instructions of the scope are the backend-neutral listing, `primec --dump-stage ir-lowered`, which lowers for the scalar ABI; `--emit=ir` now lowers for the VM target, TODO-6240). The call sites emit 9,072 instructions for the definitions they reach, by the reason that keeps a definition inline (instructions added, call sites): `parameter-type` with a `Vector` record 3,000 (63), `parameter-type` with a `File` 1,758 (38), `string-parameter` 1,390 (4), `collections-helper` 676 (52), `unsupported-result` 189 (11), `tiny-leaf` 162 (32), `templated-reference-parameter` 76 (4), `struct-definition` 15 (3); the 58 real calls cost 1,806 (162). Leaves for the top five blockers: TODO-6251 (`Vector` record parameter), TODO-6252 (`File` parameter), TODO-6253 (`string` parameter), TODO-6254 (`field_count` and `field_capacity`), TODO-6255 (stdlib error struct result). The neutral listing (scalar ABI) for the same program: 32,615 instructions added, 28,232 of them behind `scalar-only-parameter` (`vector<i32>` 18,521, a stdlib `Vector` record 5,378, `i32 mut` 2,484, `File` 1,758).

- 2026-11-25 (TODO-6251 experiment, not landed; release build, macOS arm64, `primec --emit=ir -I stdlib benchmarks/startup/png.prime -o x.psir`, `--dump-stage inline-report`): baseline 366,129 bytes, 67 `real call` lines, `count` 2,262 added over 39 sites (`parameter-type`). With the address ABI taking the collections struct for a borrowed parameter and `CollectionsHelper` no longer refusing helpers that take the record: 345,909 bytes (-5.5%), 80 `real call` lines (103 definitions reached), `count` a `real call` still adding 1,989 (51 per site), `vectorSlotUnsafe` 325 and `vectorElementRef` 239 now `unsupported-result`, `ppmReadByteStatus` (`File`) 957 and `readImpl` (`string`) 1,336 unchanged. The program output (`image_invalid_operation` without an input) and a `Vector<Item>` count program were unchanged. No gate was run on the experiment; the edit was reverted.

- 2026-11-25 (TODO-6254, same command and program, release build, macOS arm64): a call of `field_count` or `field_capacity` of a `Vector` (a local, a parameter or a `Reference` receiver) now loads the field of the receiver's address (4 instructions) instead of expanding the accessor body (13: receiver copy, result local, `this` copy, load, jump, reload). `collections-helper` 676 to 208 instructions added (`field_capacity` 416 to 128 over 32 sites, `field_count` 260 to 80 over 20); `--emit=ir` module of the PNG program 366,041 to 357,569 bytes (-2.3%); `primevm` prints the same `image_invalid_operation`. What remains for the Vector record in the report: `count` 2,262 over 39 sites (58 a site, 45 of them the slot-by-slot copy of the borrowed record into the callee's parameter), TODO-6251 re-scoped to that copy.

- 2026-11-25 (TODO-6258): the cause was the pass order, not the worker merge of one kind. `ValidatorPasses` (where the workers collect their call facts) runs before `OmittedStructInitializers`, which rewrites the empty `block` initializer of `[Maybe<T>] result{}` in each generated `/std/maybe/none` instance into a constructor call; the single-worker product is collected after the rewrite. The merge only pruned a worker entry when a fresh entry had the same position with another path, so an entry the rewrite removed stayed. The merge of the direct call, query, bridge-choice and binding facts now drops every worker entry that no fresh entry has. `primec --emit=vm --dump-stage semantic-product` of the PNG program and of the text view program: 1, 2, 3 and 4 workers line for line equal (the PNG program differed by 12 lines: `vector.at` and `map.at` bridge choices and the binding facts of their temporaries). `examples/apps/http_hello` still differs by four query facts, filed as TODO-6259.

- 2026-11-25 (TODO-6252, same command and program, release build, macOS arm64): `File<...>` is one slot (the handle) and the address ABI now passes a borrowed one. `parameter-type` 4,758 to 3,000 instructions added (the `File` part, 1,758, is gone; the 3,000 left are the `Vector` record, TODO-6251); `ppmReadByteStatus` (957 added) is now refused for `on-error-handler` at 627 over 19 sites, filed as TODO-6260; `pngReadU32Be`, `pngReadIhdr`, `pngReadChunkType`, `pngAppendBytes` and `pngValidateSignature` are `real call` (15, 17 and 42 instructions added for the first three); `real call` lines 1,806 to 1,890 instructions, `tiny-leaf` 162 to 142. `--emit=ir` module of the PNG program 357,569 to 347,871 bytes (-2.7%); `primevm` prints the same `image_invalid_operation`.

- 2026-11-25 (TODO-6253, same command and program, release build, macOS arm64): a `string` parameter whose uses are `count()`, `__pstext_literal` or the path of a file open (`File<Mode>(path)` or a `/File/open...` helper, which end in the dynamic open that takes the index from the stack) is a one-slot index for a real call. `string-parameter` 1,390 to 39 instructions added (only `/std/image/png/read`, which forwards its path to `readImpl`, is left); `readImpl` (1,336 added) and `ppmReadByteStatus` (627) are now both refused for `on-error-handler`, 1,963 instructions together (TODO-6260, whose scope and acceptance now name both); `open_read` and `openRead` stay inline for `unsupported-result` (`Result<File<Read>, FileError>`, 15 added). The PNG module is unchanged at 347,871 bytes: no new definition became a real call, so the saving waits for TODO-6260. `primevm` prints the same `image_invalid_operation`.

- 2026-11-25 (TODO-6255, same command and program, release build, macOS arm64): the shape rule was the blocker for the error structs: the body lowering and the call site already return a stdlib error struct through the caller's block, but only a root or an imported function of a library passed `addressAbiShapeBlocker` (`allowSlotResults`). A direct call now takes an error struct result. `unsupported-result` 189 to 96 instructions added: the four `ImageError` constructors (27 each, 108) are now `tiny-leaf` (inline costs less than a call; `tiny-leaf` 142 to 250). The 96 left are a `string` result (`ImageError/why`, 33: TODO-6261) and a packed `Result` result (`ImageError/status`, `imageErrorStatus`, `invalidOperation`, `unsupported_read`, `openRead`, `open_read`, 63: TODO-6262). Experiment, not landed: letting a direct call return a `string`, `Pointer` or packed `Result` (`allowSlotResults` for every call) made `unsupported-result` 0 and failed 14 CTest entries; one of them, `ir lowerer materializes variadic Result packs with indexed why and try access`, returned 15 instead of 24, so a packed `Result` returned by a real call to a direct caller is wrong somewhere. `--emit=ir` module of the PNG program unchanged at 347,871 bytes (a refusal removed, nothing smaller). A program that returns `ImageError` from a function and prints `why()` prints the same four lines on every matrix config.

- 2026-11-25 (TODO-6260, same command and program, release build, macOS arm64): the real-call body lowering already runs a definition's handler (`runLowerStatementsEntryExecutionStep` takes `onErrorByDef`), so the `on_error` refusal and the `uses-try` refusal of a definition with a handler were the whole blocker. `ppmReadByteStatus` 627 to 95 instructions added over 19 sites, `readImpl` 1,336 to 13 over one site (1,963 to 108); both are `real call`. `--emit=ir` module of the PNG program 347,871 to 335,296 bytes (-3.6%); `primevm` prints the same `image_invalid_operation`. The `on-error-handler` code is gone; a definition with `on_error` that returns a packed `Result` is now named `unsupported-result`, or `uses-try` when it also tries: lifting `uses-try` for a body that returns a `Result` made `status-only stdlib Result propagates its error through try` fail on every config (`VM error: unaligned indirect address in IR: 20`, native segfault), the packed-`Result` caller bug of TODO-6262, so only a scalar or void result takes the handler path.

- 2026-11-25 (TODO-6259): the query fact of a field access on a call receiver (`this.routes[index].pattern`) is collected by a worker while the receiver is still `at`, and the rewrites that run after the workers make it `vectorElementRef`. The merge keyed a query fact by scope, name, position and resolved path, so the worker's entry (receiver text `/std/http/Route`) matched the fresh one (`Reference<Route>`) and stayed. The key now holds the receiver text, the type text and the binding text, so a stale entry is pruned and the fresh one appended. `examples/apps/http_hello`: the product of 1, 2 and 4 workers is byte for byte equal (29,856 lines). A small program with a `Vector<Route>` field did not reproduce it (its worker and fresh receiver agree), so the test uses the app.

- 2026-11-25 (TODO-6262, same command and program, release build, macOS arm64): the real-call body lowering ran the statements with no result info for the function (`entryHasResultInfo = false`), where an inlined body runs them with the callee's (`scopedResult`), so a `return(7i64)` (the packed error code) and the packs of `return` were not made as in the expanded body: the variadic Result test returned 15 (the failed `fail_bad()` read as ok) instead of 24. The body now gets `ResultReturnInfo{true, resultHasValue}` of its definition. The packed `Result` shape is `Result<E>` and `Result<T, E>` with a scalar or `File<...>` value; the other 6 failing entries of the experiment had a struct payload (`address of its own frame` on native), a `Buffer` payload and a `Result` body with `try`, which stay inline (`uses-try` for the last). `unsupported-result` lines naming a `Result` 63 to 0 instructions added in the PNG module (only `ImageError/why`, a `string`, 33, is left: TODO-6261); `--emit=ir` module 335,296 to 335,156 bytes; `primevm` prints the same `image_invalid_operation`. The program-matrix case `packed_result_real_call` (and the `on_error` one) also passes on optexe and exe with `PRIMESTRUCT_MATRIX_CONFIGS=all`.

- 2026-11-25 (TODO-6084): the option taken is the prefix through one helper, applied once at the chokepoint: `ir_lowerer::markInternalLoweringError` (IrLowererErrorLocator.cpp) is called where `IrLowerer::lower` finishes a failed lowering, after the template names are spelled as written, so none of the 98 sites that build a `missing semantic-product ...` text changed. The prefix is `internal compiler error (please report it): `. The 39 registry and validator test assertions that compared the whole lowering error carry it now; the helper-level tests (which call a helper, not `lower`) keep the bare text. The messages of the same wording that do not come out of `lower` are not marked: the compile-time evaluation ones (`CompileTimeEvaluation.cpp`, reported by the semantic stage) and the runtime reflection path check of `IrPreparation.cpp`.

- 2026-11-25 (TODO-6181): `__pstext_stat` of a number above 8 is the VM's fault on the WASI profile: a module that calls the statistic function gets the helper `statFault` (type (i64) -> (), `buildWasmStatFaultHelperBody` in WasmEmitterMemory.cpp, which reuses `appendAddressFault` for the message, the number, the newline and `proc_exit(3)`), a data segment with the message text and the `fd_write` import, whether or not the module has a heap or text; the browser profile keeps the `unreachable`. Tests in test_ir_wasm_heap.cpp: 9, 100000000000 and 12 with a heap, 8 then 9, the text-heap form, and the browser trap, all against the VM under node.
- 2026-11-25 (TODO-6251, same command and program, release build, macOS arm64): the parameter bound by `emitInlineDefinitionCallParameters` was copied slot by slot when its argument was a local of kind `Vector` or a `Reference` (the existing by-address binding took only a `Value` local), and nothing checked what the callee can write. A `not mut` collection record parameter whose argument is a local, a `Reference` or a `Vector` local now takes the argument's address when every other parameter of the callee is a plain scalar or another borrowed record. `parameter-type` with a `Vector` record 3,000 to 979 instructions added, `count` 2,262 to 429 (11 a site), module 335,170 to 298,651 bytes. With the guard off, a callee that holds the vector borrowed and pushes through a `Pointer` argument printed 34 where the copy printed 33, so the guard is needed.
- 2026-11-25 (TODO-6263): the packed `Result` of a program that does not import `/std/result` is the address of a payload block for a struct of several slots (a generic struct is looked up as the generic's specialization among the struct paths; a `Buffer` is an array of the producer's frame, not a fixed block, and stays inline), or the error code in the high half; the readers (`usesInlineBufferResultErrorDiscriminator`) call a value an error when its low 32 bits are zero, which the callee's copy uses too (a test on the high half made native, whose addresses are above 4 GiB, read every block as an error). The block of the callee's frame cannot be returned, so a `return` of such a Result copies it into the caller's block and returns that address; the error branch rebuilds the value from its code because the frame-address validation follows adds and subtracts only. The stdlib Result sum (a program that imports `/std/result`) already returned its storage through the caller's block.

- 2026-11-26 (TODO-6303, release build, macOS arm64, 15 runs each of `primec --emit=vm`, wall time on a loaded machine so the numbers are noisy): before, a Vec2 program with `a + a` imported, parsed and validated twice (round counter 2) and a program with `a.length()` once. Lazy: `plus` median 31.1 ms (min 19.0) against `length` 24.6 ms (min 17.2), a gap of 6.5 ms (min 1.8). Whole-file imports do not repeat (`plus` 465 ms, `length` 435 ms). With a linked vector library the helper is already in `program.definitions`, so there was no second round (`plus` 270 ms, `length` 255 ms): the library case needed no fix and is pinned by a test. After: the operator program is validated once; the parse is scanned for operator sites on math types (`predictOperatorRewriteDemand`), the helpers of the typed ones are taken and the program is imported and parsed again before validation (restart counter 1, round counter 1). Lazy `plus` median 27.5 ms against `length` 26.6 ms, a gap of 0.9 ms (min 1.4 ms). A site the scan cannot type (`make_vector() + make_vector()`) still takes a second validated round (counter 2), pinned by a test. Semantic-product memory, the Vec2 `length()` program (at most 6 definitions) and the lazy-import suite are unchanged.

## TODO-6305

- 2026-12-01 (TODO-6305 and TODO-6355, release build, macOS arm64, `/usr/bin/time -l primec --dump-stage=ast-semantic`, instructions retired, three runs each; the machine was at load 300 to 500 so wall time is not reported): the measured program has 40 functions of seven `Vec3` operator sites each, whose operands are fields of a struct, results of calls, parameters and locals, and whose `minus` appears only on a field operand (280 sites). Each function is `[return<Vec3>] step_N([Body] body, [Vec3] push, [f32] dt)` over `import /std/math/Vec3` and `[struct] Body() { [Vec3] pos{...} [Vec3] vel{...} [f32] mass{1.0f32} }`, with the body `[Vec3] drift{body.vel * dt}`, `[Vec3] moved{body.pos + drift}`, `[Vec3] pulled{body.pos - moved + push / body.mass}`, `[Vec3] a{origin() + unit_x()}`, `[Vec3] b{unit_x() + a}`, `[Vec3] c{(a + b) * 0.5f32}` and `return(pulled + c + body.pos)` (`origin` and `unit_x` are `[return<Vec3>]` functions of the program), and `main` adds the 40 results. Before: 1,334M instructions, because no site named `minus` before validation, so `vec3_sub_internal` came from the validator's demand and the program was validated twice. After the prediction types calls, methods and fields: 750M (minus 44 percent), one validation and one restart. An empty program is 67M. One round (import, text filter, parse) of that program is 83M, 11 percent of the compile that is left; one round of the 8-line Vec2 program (`a + a`, `a*2.0f32`) is about 22M of 143M, 15 percent (CPU time of the round: 8 ms of which import 7, text filter 0.2, parse 0.15; for the large program import 8, text filter 4.5, parse 2). A cache that kept the parsed manifests and the verified text of each extracted symbol across the rounds of one compile was built and measured: 146M to 143.5M instructions for the Vec2 program (2 percent), so it was dropped; what a restart repeats is the work of the round, not the file reads. The restart cost is above the 10 percent that the leaf named, so TODO-6356 holds the next step (append the helper closure to the first round's parse). The full fix of TODO-6305 (the validator takes a helper midway) was read against the pass manifest and the pipeline and is not one commit: see its implementation_notes.

## TODO-6317

- 2026-11-27 (does the shared `PsLocals` array of frames, commit d785c0ca5, slow `--emit=exe`?): one release build tree, `primec` built at d785c0ca5^ (9a89d6687) and at d785c0ca5 in turn (never two builds at once), each compiled `benchmarks/<program>.prime` with `--emit=exe`; each executable ran 5 times alternately, `/usr/bin/time -p`, user seconds, macOS arm64, 11 cores. Machine load averaged 97 / 205 / 219 (1, 5, 15 minutes) when the first run began and 54 / 162 / 201 when the last ended (other agents' gates), so the call_fib wall times are noisy; user time is the comparison. Before to after: `call_fib` (fib 32, recursive calls) 2.70 to 2.85 s, median 2.78, then 1.13 to 1.51 s, median 1.46 (about 47% faster: the first run of 5 was loaded, the other four agree within 0.1 s); `aggregate` 1.42 to 1.44, median 1.42, then 1.49 to 1.51, median 1.49 (+4.9%); `json_parse` 3.48 to 3.50, median 3.49, then 3.50 to 3.60, median 3.59 (+2.9%). No call-heavy program is more than 10% slower, so no leaf is filed; `aggregate` and `json_parse` are 3 to 5% slower (cause not examined), `call_fib` is faster (cause not examined). Binaries and raw numbers were kept in the session scratch folder only.

## PrimeScroll launch check

- 2026-12-01 (install of e7e3a7b45 to ~/Applications/PrimeScroll.app, release, `bundle_macos_app.sh --native`, macOS arm64; `open -n -W -a` with `PRIMESTRUCT_UI_SNAPSHOT`, one-line .prime file, wall seconds): old install 3.33 (cold, first run after idle), 1.119, 1.119, 1.076, 1.182; new install 1.229, 1.166, 1.207, 1.188, 1.130, 1.125 (the new bundle was warmed by `warm_macos_app.sh`). Warm medians about 1.12 old and 1.17 new, a difference within the spread of one series, so no regression is claimed. `DYLD_PRINT_LIBRARIES=1` lines of a snapshot launch: 1399 old, 1399 new. The snapshot PNGs of old and new are byte-identical (editor with toolbar and highlighted text). No leaf filed.

## TODO-6341

- 2026-12-02 (release build, macOS arm64, `PrimeStruct_native_ui_startup_guard_editor`, snapshot mode, no folder, load average about 200 so times are noisy; 3 launches after one warm-up, median ms): main 28, app_init 130, loop 216, window 267, text 276, frame 303 (settled 303); 172.5 ms in `ps_ui` calls before the event loop, 0 after. Images loaded 1164, 2 beyond the reference app (the guard's allowance holds), so the tree adds no framework link and no eager lookup: the tree controller, the folder model and the icon lookups are created on the first tree call, which a launch with no folder never makes. A scripted test pins that an editor with no folder makes no tree calls. The guard compares image counts, not time; no before/after timing series was taken on an idle machine.
- 2026-12-02 (to be done by a person): open a folder in the installed app once and check the panel beside the tabs, the sizes and look of the OS file icons, expansion by click and arrow keys, and that a change on disk updates the tree. The AppKit tree is exercised without a window by `PrimeStruct_native_ui_appkit_tree` only.

## TODO-6347

- 2026-12-02 (to be done by a person, TODO-6367): obtain, restart-reuse and renew one certificate from Let's Encrypt staging on a public machine with ports 80 and 443 reachable, and record the result here. Everything so far ran against Pebble (loopback, a test authority); no real authority, DNS name or port 80 from the internet has been involved.

## TODO-6337

- 2026-12-02 (release build, macOS arm64, `PrimeStruct_native_ui_startup_guard_editor`, snapshot mode, no folder, median ms): main 24, app_init 85, loop 133, window 162, text 168, frame 194, settled 194; 98.9 ms in ps_ui calls before the event loop (init 64.3, window_create 28.4, text_view_create 4.0, window_show 2.2), 0 after; images loaded 1164, 2 beyond the reference (as in the earlier records). Earlier records (TODO-6335 frame 186, TODO-6382 frame 158) were taken at other machine loads and no baseline build was kept, so the difference is load, not code: a launch with no folder makes no display, go-to-line or display-click call (tested in the editor box view suite).
- 2026-12-02: full release gate green, 3,373 of 3,373 tests.
- 2026-12-02: each document window draws its own copy of the view (TODO-6389), and the layout width is a fixed 640 units (TODO-6388). A failed outline run still shows no diagnostics (see TODO-6382).
- 2026-12-02 PERSON HAND CHECK (no test opens a window): in the installed app open a real PrimeStruct project folder and check: boxes with labels and effect badges are drawn in the development area (480 points wide) in light and dark; a click on a box that holds others enters it, with its header on top; the `< ..` row goes back up one level; a click on a leaf opens its source file at the span line; saving a file redraws the view after the outline run; a project with no `main.prime` shows the muted note; a launch with no folder looks and starts as before.

## TODO-6388

- 2026-12-03: the display reports the width of its area (`ps_ui_display_area_width`, `Display.areaWidth`) and a changed width as `display_resize` (19); the event comes once until the program reads the width, so a drag of the sidebar divider is one description. AppKit: an observer of the scroll area's frame (`NSViewFrameDidChangeNotification`), only after the first display; headless: `pushDisplayResize` merges waiting resizes. The editor describes for the area's width (320 units at least, 640 while it reads 0) and again when a window's width differs from the one it drew for. A headless area starts 480 wide, so the existing box view tests see 480 instead of 640.
- 2026-12-03 PERSON HAND CHECK (no test opens a window): in the installed app open a real PrimeStruct project folder, then drag the sidebar divider: the boxes of the box view fill the development area's new width after the drag (a short moment while dragging is fine), a very narrow area scrolls sideways, and the view does not flicker or redraw without end.
- 2026-12-03: the click event's window on AppKit is the window of the last display made (TODO-6396, a click names the wrong window with two displays); the resize event names the right one.

## TODO-6382

- 2026-12-02 (release build, macOS arm64, `PrimeStruct_native_ui_startup_guard_editor`, snapshot mode, no folder, 3 launches after one warm-up, median ms, load average 3.7): main 14, app_init 68, loop 106, window 132, text 137, frame 158 (settled 158); 87.7 ms in `ps_ui` calls before the event loop (init 55.4, window_create 26.7, text_view_create 3.5, window_show 2.1), 0 after. Images loaded 1164, 2 beyond the reference app: the same count as the TODO-6335 record, so the change adds no framework link and no eager lookup (the process host is created on the first `ps_ui_process_start`). A launch with no folder makes no `ps_ui_process` call (the no-folder editor test checks the call log). The numbers are not slower than the TODO-6335 record (main 13, loop 119, frame 186); the machine was quieter, so no before/after series was taken.
- 2026-12-02: a failed run keeps the last outline but its stderr text is not stored; diagnostics for it belong to TODO-6337 and later. A folder with only `make.prime` or `.ps` files starts no run (TODO-6383); File > Save is followed by the watch event of the editor's own write and starts a second run (TODO-6384).
- 2026-12-02: while testing, an editor scenario that never closed its dirty tab looped on quit requests in the headless backend and its call log grew until free disk fell to 356 MiB; the scenarios now answer the alert, and the suites run in 2.7 s with no disk change. That was the cause of the coordinator's disk dip.

## TODO-6378

- 2026-12-02: full `caffeinate -i ./scripts/compile.sh --release` on master 1afe53d40 (contains the memory-owner walk, 2250d8f98, and its fix for TODO-6379): 3,366 of 3,366 tests passed, 1152.7 s of ctest.

## TODO-6377

- 2026-12-02 (release build, macOS arm64, one debug session stepping a 300,000-iteration counter loop with `continueExecution`, no snapshot request, best of 5 runs, repeated runs listed): before the allocation table 11.20 and 11.04 ns per step for a loop with no heap opcode, 17.38 and 17.48 ns per step for a loop that allocates and frees 2 slots each iteration (14 steps per iteration); after it 11.93, 11.67, 11.39 and 11.67 ns per step, and 20.31, 20.23, 20.39 and 20.20 ns per step. The steps that are not heap opcodes pay one opcode test (about 0.5 ns, 4 percent, close to the run-to-run spread of 0.3 ns); a HeapAlloc plus HeapFree pair pays about 40 ns for the table insert and erase. A run that is not a debug session has no table and its dispatch is untouched. The measurement was a temporary test case, not committed.
- 2026-12-02: full `caffeinate -i ./scripts/compile.sh --release` on master 55a836a27: 3,367 of 3,367 tests passed (run by the coordinating session; the agent stopped on the disk rule).

## TODO-6335

- 2026-12-02 (release build, macOS arm64, `PrimeStruct_native_ui_startup_guard_editor`, snapshot mode, no folder, 3 launches after one warm-up, median ms; the machine was much quieter than at the TODO-6341 record): main 13, app_init 77, loop 119, window 148, text 157, frame 186 (settled 186); 100.1 ms in `ps_ui` calls before the event loop (window_create 30.8, text_view_create 3.8, window_show 2.1), 0 after. Images loaded 1164, 2 beyond the reference app: the same counts as the TODO-6341 record, so the change adds no framework link and no eager lookup. A launch with no folder makes no `path_is_file` and no `development_area` call (the no-folder editor test checks the call log). The program gained two functions that a launch never runs; the two ms values of that record (loop 216, frame 303) came from a machine at load 200 and are not comparable, and no before/after series on the same quiet machine was taken (no master build was kept).
- 2026-12-02 (to be done by a person): open a folder with a `main.prime` in the installed app after it is rebuilt and check the empty area between the tree and the tab (about 320 points wide, the tree keeps its width, resizing the window changes the tab only), and that a folder of plain files shows no area.
- 2026-12-02: full `caffeinate -i ./scripts/compile.sh --release` on 041b2c5f8: 3,367 of 3,367 tests passed, 973.6 s of ctest.

## TODO-6385

Baseline for TODO-6386 (in-place preview update) and TODO-6387 (fixed cost of a markdown window); TODO-6386 and TODO-6387 landed (TODO-6386's numbers are at the end of this section, TODO-6387's in `## TODO-6387`).

How to repeat: bundle the editor natively (`PS_NO_DOCUMENT_TYPES=1 PS_UI_ELEMENT=1 PS_NO_WARMUP=1 bash scripts/packaging/bundle_macos_app.sh --native examples/apps/text_editor/main.prime MemEd <dir> build-release`), then run its binary in snapshot mode: `PRIMESTRUCT_UI_SNAPSHOT=<png> PRIMESTRUCT_UI_MEMORY_REPORT=<txt> PRIMESTRUCT_UI_PREFS=restoreSession=0,previewMarkdown=1 PRIMESTRUCT_UI_MEMORY_REFRESHES=1,50,200 MemEd <file>.md`. The report is key=value lines: `app_footprint` and `web_footprint` (the last sample before the picture), `sample.<label>.*` per sample, `phase.<label>` (the footprint each group of `ps_ui_*` calls added), `region.<sample>.<tag>` (dirtied plus swapped pages by VM tag, an upper bound: pages dirtied once and freed still count). All numbers are bytes of `phys_footprint` (app: `task_info` TASK_VM_INFO; web content process: the view's `_webProcessIdentifier`, then `proc_pid_rusage` RUSAGE_INFO_V4 `ri_phys_footprint`, both read by the app itself). A bundle of the default kind (bytecode runner) is not what is installed: its `launch_start` is 32 MB against 2 MB native because the runner holds 25 MB of malloc before `ps_ui_init`.

- 2026-12-02 (release build, macOS arm64, native bundle, machine under load from other workers; MB are MiB):
  - The earlier peaks (empty editor 44 MB, `.txt` 48 MB, `.md` 63 to 67 MB, `.md` with preview 76 to 96 MB) were taken with `/usr/bin/time -l` and include the snapshot picture. The picture costs 23 MB for the empty editor (22.6 before, 45.8 after; the 1760 by 1024 bitmap is 6.9 MB of CGIMAGE, another 6.9 MB of large malloc for the PNG encoding, the rest untagged encoder memory) and 31 to 35 MB with the preview (58.5 before, 91.2 after). A person's editor never pays it. The numbers below are taken before the picture.
  - App footprint before the picture, by run: empty editor 22.6 to 22.9 MB; 75 KB `.txt` 25.7; 300 KB `.txt` 26.3; 363 byte `.md` 36.5; 75 KB `.md` 40.2; 75 KB `.md` with the preview 58 to 62 (after load; 59.8 after 200 refreshes).
  - Preview, 75,230 byte `.md` (150 sections: paragraphs, a list, a code block each), `PRIMESTRUCT_UI_PREFS=previewMarkdown=1`, scripted refreshes (one `renderPreview` per run-loop turn once the page before has loaded; footprint in MB):

    | after | app | web content process |
    | --- | --- | --- |
    | page loaded | 61.3 / 58.5 / 58.1 | 39.4 / 40.4 / 40.2 |
    | 1 refresh | 62.0 / 59.2 / 58.5 | 51.8 / 51.6 / 48.0 |
    | 5 refreshes | 59.6 | 73.6 |
    | 10 refreshes | 59.7 | 114.6 |
    | 20 refreshes | 59.8 | 126.0 |
    | 50 refreshes | 62.6 / 59.9 / 59.5 | 132.4 / 136.3 / 126.1 |
    | 100 refreshes | 59.8 | 128.0 |
    | 200 refreshes | 62.5 / 59.8 / 59.9 | 130.6 / 122.2 / 130.8 |

    (three runs for the load, 1, 50 and 200 rows; one run for the others.) The app process stays flat (about +1.3 MB over 200 refreshes). The web content process triples in the first 10 to 20 refreshes (40 to about 125 MB) and then stays at 120 to 136 MB: it does not grow without bound, but every edit is a navigation and WebKit keeps the earlier documents' memory (page cache, back-forward list) until it reaches its own ceiling. This is the figure TODO-6386 has to bring down; the web process is about twice the app process.
  - Empty editor against the plain AppKit reference (`tools/startup_probe/reference_app.m` with a `task_info` print after each step, built by hand; reference 19.0 MB after its first turns, malloc in use 5.1 MB), footprint added by each step in MB, editor / reference:

    | step | editor | reference |
    | --- | --- | --- |
    | process start | 2.1 | 1.8 |
    | `NSApplication sharedApplication` | 4.8 | 4.0 |
    | application menu | 0.9 | 0 |
    | `finishLaunching` | 1.2 | 0.6 |
    | window | 4.4 | 4.6 |
    | text view | 0.6 | 0.6 |
    | `window_show` / order front | 0.5 | 0.2 |
    | rest of the setup before the loop (defaults, the program's own heap and `ps_ui_init` remainder) | about 1.2 | 0 |
    | first run-loop turns (first display and layout) | 6.7 | 7.1 |
    | total | 22.6 | 19.0 |

    The empty editor is 3.6 MB above the AppKit floor (malloc in use 6.4 MB against 5.1), spread over the application menu (0.9), `finishLaunching` (0.6 more), the shared application object (0.8 more: probably the delegate and the registered defaults, not split further), the setup the program does before the loop (1.2) and the window show (0.3 more). No part is above 2 MB, so no leaf was filed for it: the 44 MB the earlier measurement named is 23 MB of picture, 19 MB of AppKit and 3.6 MB of ours.
  - What a markdown window adds (TODO-6387): `ps_ui_window_set_toolbar` adds 12.6 MB for the markdown toolbar (the other calls are the same as for a `.txt`), and a markdown window is 36.5 MB against 22.6 for the empty editor and 25.7 for a `.txt` of the same text as the 75 KB `.md`. A plain `NSToolbar` with 12 items in the reference program costs 6.1 MB when attached and 5.4 MB over the whole run (labels only: 24.4 MB against 19.0 after the first turns; with 12 SF Symbol images 25.2, so the symbols add 0.8). So about 5.5 MB of the toolbar is AppKit's own and about 5 MB is the editor's (its two menu items with whole menus, the segmented control, the symbol images, the toolbar delegate).
  - What the preview adds in the app process: `ps_ui_window_set_preview` adds 9.5 MB at attach (WebKit loaded by `dlopen`, the `WKWebView`, the first page started) and about 9 MB more in the first run-loop turns (compositing layers for the web view), 19 MB over a markdown window without the preview, before the web content process (40 MB) is counted. That part is inherent to showing a `WKWebView`; the editor builds it only when a preview is on.
- Found: the report's `region.*` numbers count pages ever dirtied, not the live private pages (the submap region info has no dirty count), so they overstate malloc regions; the footprints and phase deltas are the figures to use.

- 2026-12-02, after TODO-6386 (the preview patches its loaded page in place; release build, native bundle, 74,939 byte `.md` of 190 sections, MiB, three runs each; the TODO-6385 table above is the before):
  - Same command as above (`PRIMESTRUCT_UI_MEMORY_REFRESHES=1,20,50,200`), each refresh a refresh of the same text, which now changes nothing in the page (an empty patch, no script): web content process 30.0 after the load, 33.2 / 33.6 / 33.3 after 1 refresh, 32.3 after 20, 28.4 after 50, 29.0 after 200; against 40 after the load, 50 after 1, 126 after 20 and 130 after 200 before. `web_navigations=1`: the delegate saw only the first load. App process 49.5 to 51.6 throughout.
  - Real edits (`PRIMESTRUCT_UI_MEMORY_EDIT=1` adds a paragraph in the middle of the text before every refresh, so each refresh replaces blocks and shifts the data-line numbers of all that follow): web content process 29.9 to 30.2 after the load, 30.9 to 34.4 after 1 edit, 36.0 to 38.6 after 20, 34.1 to 35.5 after 50, 43.5 to 43.7 after 200. The text itself has grown by 200 paragraphs by then (the page shows more), so the last step is mostly content. `web_navigations=1`.
  - First attempt, replacing the whole body with `innerHTML` on every refresh (no block patch): navigations 1, but the web process still grew from 18 to 33 MB after the load to 72 MB after 20 to 200 refreshes: a body of 75 KB sent as a script and rebuilt each time is itself the churn, so only the changed blocks are sent now.

- 2026-12-03 (TODO-6369, File > Reload keeps the first visible line): `ps_ui_text_view_first_line` and `ps_ui_text_view_set_first_line` read and set the line at the top of a text view; the editor's `load_keeping_scroll` runs only in `reload_from_disk` and `follow_disk`, never on the launch path. Startup (`PrimeStruct_native_ui_startup_guard_editor`, release build, 3 launches after one warm-up, median ms, the machine at load average 43 from other workers, so absolute values are above the quiet-machine records): main 17, app_init 107, loop 157, window 190, text 197, frame 223 (settled 223); 116.6 ms in `ps_ui` calls before the event loop (init 72.9, window_create 36.0, text_view_create 5.1, window_show 2.6), 0 after; images loaded 1164, 2 beyond the reference app, the same counts as the 2026-12-02 records. The change adds no `ps_ui` call, no framework and no lookup to a launch (the call counts match the earlier records); the ms values are not comparable with the quiet-machine ones because of the load.
- 2026-12-03 (found while testing TODO-6369): the AppKit text view's height follows its text only after a layout turn, so a scroll set right after `loadFile` was clamped by the old text's height; `ps_ui_text_view_set_first_line` lays the text out and sizes the view first. The first-line read uses the same one-inset offset as the set (the preview's line-to-offset code), so set N reads back N.
- 2026-12-03 (to be done by a person): in the installed app, open a long file, scroll to the middle, choose File > Reload (and change the file in another program with the tab clean): the view stays at the same first line; a file shortened below that line shows its last lines at the top.

## TODO-6387

Closed 2026-12-03: the markdown toolbar's cost is AppKit's own drawing of what the toolbar shows; no part of the editor's share can be cut without changing it. Baseline numbers: `## TODO-6385`.

Command: the TODO-6385 recipe with a 36-byte `.md` (`PRIMESTRUCT_UI_PREFS=restoreSession=0,previewMarkdown=0`), release build, native bundle, three runs; bytes, then MiB.
- Before and after (the build of the toolbar is unchanged): `phase.window_set_toolbar` 13,074,480 to 13,123,632 (12.5 MiB); `sample.loaded.app` 35,259,328 to 35,357,632 (33.7 MiB); `phase.menus` 32,768 to 65,536 for 98 calls; `phase.toolbar` 0.
- Inside the attach (temporary phases in `itemForItemIdentifier`, removed): segmented control created 1.25 MB, symbol images created 0.5, buttons 0.2, menu items 0.1; the attach as a whole 11.2 MB, so most of it is AppKit's layout and drawing after the items exist.
- Variants of the items, `phase.window_set_toolbar` in MB: as built 13.0; no symbols 9.9 (-3.1); segmented control as a plain button 10.4 (-2.6); an `NSToolbarItemGroup` for the segments 13.3 to 13.5 (no change); menu items as plain buttons 11.4 (-1.6); an empty menu inside the `NSMenuToolbarItem` 13.1 to 13.2 (no change); no menu indicator 12.4 (-0.7); no symbols, no segmented control, no menu items 7.4.
- Sharing the symbol images between windows (a cache by symbol and description): a second markdown window's toolbar adds 4.8 MB (11.3 MB for one toolbar, 16.1 for two, `PRIMESTRUCT_UI_COMMANDS=1000050` with two `.md` tabs) with and without the cache; dropped. `malloc_zone_pressure_relief` after the attach: no change in the footprint, dropped.
- Result: menus built when first opened save nothing (the menu items' share is below 0.1 MB; the menu button costs the same with an empty menu), images and delegates are already per-toolbar cheap, and what remains is drawing the symbols, the segmented control and the menu buttons. Nothing was removed or changed.
- First show: nothing in the code of a launch or of a markdown window's show changed (`PrimeStruct_native_ui_startup_guard_editor`, release, median ms of 3: main 17, window 158, text 164, frame 192, 105.8 ms in `ps_ui` calls before the loop, 0 after; images loaded 1164, 2 beyond the reference app, the same as the 2026-12-03 record under `## TODO-6385`).
- Owner note (a product decision): the floor of 12 bare items is 7.4 MB here (AppKit's own about 5.5); the symbols add 3.1, the segmented control 2.6 and the two menu buttons 1.6. A toolbar shown on demand would save the whole 13 MB for a markdown file that is only read, and a toolbar with fewer or no symbol buttons would save up to 3 MB; either changes what the person sees.
- Added: the tabs report (`PRIMESTRUCT_UI_TABS_REPORT`) lists the selected tab's toolbar menus and their items (`toolbar_menu=<label>: item|item|-`), checked for the markdown toolbar in `PrimeStruct_native_ui_compiled_app_editor_session` (the `switched` launch), no window shown.

## TODO-6429

- 2026-12-07 (step-a, not landed): making the `enum` rewrite (`rewriteEnumDefinition` in
  compiler/sema/src/rewrites/SemanticsValidateTransformsEnums.cpp) append `Equal` and `NotEqual` to the enum's `generate`
  transform (adding one when missing, skipping a helper the program defines) makes `[enum] Role() { check  practice }`
  compare with `==`/`!=` on the VM, optexe and native. A full gate then failed outside the enum tests:
  `text_filters_dumps_1_10`, `emit_interface_1_4`, `emit_interface_9_12`, `emit_outline_1_4` and
  `library_consume_7_8`, which pin dumps and emitted interfaces where every enum now carries the generated helpers
  (goldens to refresh, or the default helpers to hide from interface emission), and the new `semantics.enum` cases
  failed to parse their sources (`[enum]` with a `[int]` main: check the test sources before blaming the change).

## TODO-6463

- 2026-12-07 (step-a, not landed): the VM/native `exp` is a 12-term Taylor series with no argument reduction, the
  `log` builtin reduces only to [0.5, 2] with 4 atanh terms, and `pow` uses `emitLogSeries` with no reduction at all
  (so `pow(16, 0.5)` is 3.72). A host prototype of the replacement measured over 2M random arguments against the C
  library: exp and exp2 1 ulp, log/log2/log10 1 ulp, pow 1 ulp for |y log x| < 8, 3 ulp < 64, 9 ulp < 256, 25 ulp
  to the overflow limit. Shape: compute in f64 (widen f32, round once); exp: n = round(x / ln2),
  r = (x - n * Ln2Hi) - n * Ln2Lo with Ln2Hi = 6.93147180369123816490e-01 and Ln2Lo = 1.90821492927058770002e-10,
  Horner of 14 Taylor terms, scale by 2^n by binary powering in two halves (no bit-cast opcode exists); log: scale
  by 2^+-64 and then 2 into m in [sqrt(1/2), sqrt(2)], z = (m - 1) / (m + 1) carried as zHigh + zLow (Dekker product
  with the splitter 134217729), 2z + 2z^3 * (1/3 + z^2/5 + ... 11 terms), summed with e * Ln2Hi in two parts;
  log2/log10 multiply the two-part log by a two-part 1 / ln b; pow: two-part log, Dekker product with y, exp of the
  two-part product (guard |y * logHigh| > 1000 before splitting), with pow(x, 0) = pow(1, y) = 1, NaN for x < 0,
  the zero/infinite base limits, and +inf handled before the log (its reduction loop would not end).
- 2026-12-09 (lang-a, TODO-7121 structure lens): hand check pending (a person, in a real window): open a PrimeStruct
  project in PrimeScroll and choose `structure` in the first row of the development area; the boxes should be
  colored by state (`dead`, `duplicate`, `large`, `ok` tokens, which the theme maps), leaf boxes taller the longer
  the code, and a hover on a box names the definition behind its color. The plates are green (ok), orange (large), yellow
  (duplicate) and red (dead) in runtime/ui/src/appkit/NativeUiAppKitDisplay.mm, which a person should judge; the tooltip is in the
  description but the display cannot show one yet (TODO-7147). Startup: a
  launch that never opens a project makes no display call (editor_boxview "a launch with no folder and a folder
  that is no project make no display call" passes), and `/std/outline` was already imported by the editor.
- 2026-12-09 (lang-a, TODO-7123 Reviewed mark): hand check pending (a person, in a real window): open a PrimeStruct project in
  PrimeScroll that has `[summary("...")]` transforms; the first outline writes `.ps/metadata.json` with the summary stamps. In the
  development area click `mark reviewed` on a definition's box: a `reviewed` badge replaces the link, the file gets the hash and
  the date, and entering the box shows `reviewed <date>` in its report. Edit the body of that definition and save: the badge
  reads `changed since review` and the link comes back; a summary whose body changed is drawn in the `stale` token (green and orange
  plates for `reviewed` and `changed`, an orange text for `stale` and a faint one for `missing`, in
  runtime/ui/src/appkit/NativeUiAppKitDisplay.mm, which a person should judge) and the report lists `stale summaries` and `missing summaries`. The date is local
  time (`ps_ui_today`).
- 2026-12-09 (lang-a, TODO-7152 tooltip): hand check pending (a person, in a real window): open a PrimeStruct project in
  PrimeScroll, choose `structure` in the first row of the development area and hold the pointer over a box: a tooltip
  `<path>: <why>` appears (for a dead function `<path>: dead, not reached from the entry point or a public definition`); in
  the effects lens no box has a tooltip. The call is `ps_ui_display_set_tooltip` (`NSView.toolTip` in
  runtime/ui/src/appkit/NativeUiAppKitDisplay.mm).
- 2026-12-09 (lang-a, TODO-7125 purity lens): hand check pending (a person, in a real window): open a PrimeStruct project in
  PrimeScroll, choose `purity` in the first row of the development area: boxes are green (pure), yellow (allocates), orange
  (mutates arguments), brown (mutates global state) or red (touches the world); a namespace is as red as the worst
  definition beneath it, and hovering it shows `touches_world, made by <path>` with the function that makes it red. Enter a
  box: the report shows `purity <level>` and a link to the responsible definition. The colors are in
  runtime/ui/src/appkit/NativeUiAppKitDisplay.mm.
- 2026-12-09 (lang-a, TODO-7128 change lens): hand check pending (a person, in a real window, on a real git project): open a
  PrimeStruct project that is a git repository in PrimeScroll and choose `change` in the first row of the development area. After
  a moment (git, tar and the compiler run in the background, the first time per commit; the files are under `.ps/base/`) the
  boxes are colored by class: gray unchanged, blue reinstantiated, green added, yellow body changed, orange signature changed,
  red effects changed, purple contract changed, brown for a namespace that lost a definition; hovering a box shows
  `<path>: <class>` (a namespace names the child that makes its class). Edit a function body and save: its box turns yellow;
  respell it (`a + b` to `plus(a, b)`) and it stays gray. A folder that is not a git repository shows `no base: not a git
  repository`. The colors are in runtime/ui/src/appkit/NativeUiAppKitDisplay.mm, which a person should judge.
- 2026-12-09 (lang-a, TODO-7130 lowered pane): hand check pending (a person, in a real window): open a PrimeStruct project
  in PrimeScroll, click a function that the entry point calls for real (a recursive one) in the box view, then choose
  `lowered` in the first row. The area shows `function <n> <path> ...` and one muted line per instruction; choosing
  `lowered` again goes back to the boxes. A function that is inlined everywhere shows the note that it has no lowered
  form; a template lists `instance 0`, `instance 1` and the text follows the choice.
- 2026-12-10 (lang-a, TODO-7136 coverage lens): hand check pending (a person, in a real window): open a PrimeStruct project
  with `[test]` definitions in PrimeScroll, choose `coverage` in the first row of the development area: `no coverage`, and
  no process started. Run > Run Tests (cmd+option+T): the row shows `running tests...`, then the boxes turn green (every
  instruction reached), yellow (some), red (none) or gray (not listed, such as a test); hovering a box shows `<path>: <r> of
  <t> instructions reached by <tests>`, and entering a box lists the tests that reach it and the functions nothing reaches.
  Break a test and run again: the row says `tests failed, coverage of the last good run` and the colors stay. The colors
  are in runtime/ui/src/appkit/NativeUiAppKitDisplay.mm, which a person should judge.
- 2026-12-10 (lang-a, TODO-7181 gutter, TODO-7198 selection event): hand check pending (a person, in a real window): open a
  PrimeStruct project, show the line numbers (View > Show Line Numbers) and click a line number of a file in the project:
  a red dot appears beside the number and a click on it again removes the dot; with Run > Inspect Program the program stops
  at that line. The dot is `PSLineNumberRuler` in runtime/ui/src/appkit/NativeUiAppKitText.mm (position, size and color are for a
  person to judge, as is whether a click on the number's right edge hits the line). With the lowered pane shown, move the
  cursor into another function with the arrow keys or a click in the text: the pane follows at once, without typing.
- 2026-12-10 (lang-a, TODO-7180 breakpoint at the caret): hand check pending (a person, in a real window): open a PrimeStruct
  project, open a file in it, put the caret on a line that holds code and choose Run > Toggle Breakpoint (cmd+shift+b); then
  Run > Inspect Program, Continue: the program stops at that line ("Stopped at a breakpoint") and the inspector lists
  `<file>:<line>` under the controls; a click on that row removes the breakpoint (Continue then runs to the end). A tab with
  no file, or a folder that is no project, does nothing.
- 2026-12-09 (lang-b, TODO-6340 VM inspector v1): hand check pending (a person, in a real window): open a PrimeStruct project
  in PrimeScroll (a folder with a main.prime), then Run > Inspect Program (cmd+shift+d). The development area becomes the
  inspector: Continue, Step, Stop and Boxes at the top, "Stopped at the start of the program", the call stack, and the objects
  by namespace and struct; click an object or a frame to see its values on the right, Step to see them change line by line,
  Continue to run to the end ("The program ended with code N", Run starts it again), Boxes to return to the box view. Check
  that the program's own output does not appear in the area, that the editor stays responsive during a long Step, and that
  quitting with a session open leaves no `primevm` running. The layout constants are in stdlib/std/inspector/state.prime
  (`Layout`); the colors are the tokens of the outline display.
- 2026-12-09 (lang-b, TODO-6340): the recorded adapter transcripts in tests/fixtures/inspector/seg_*.frames come from
  `primevm <program> --debug-dap` for a small program of three struct locals (line 21 to 25 stepped, then `continue` to exit
  code 11), captured by sending `initialize`, `launch`, `setBreakpoints`, `configurationDone`, `next` until the line changes
  (as the client does), `primestruct/snapshot` and `continue`; the source path was rewritten to /project/main.prime.
- 2026-12-10 (lang-b, TODO-7141 Format Document): hand check pending (a person, in a real window): open a PrimeStruct project
  in PrimeScroll (a folder with a main.prime), open a `.prime` file with uneven layout (indentation, `a+b`, a space before a
  call's parenthesis) and no comment, and choose Run > Format Document (cmd+alt+f). The text changes to the canonical layout
  and Edit > Undo brings the old text back in one step; the tab shows its unsaved mark (nothing is saved). Type a character
  first and choose it again: an alert asks to save first. Put a comment in the file, save, choose it: an alert shows the
  compiler's message naming the comment and the text stays. The headless cases are in
  tests/unit/ui/test_native_ui_editor_format.cpp.

## TODO-7151

- 2026-12-09 (lang-b): `-ftime-trace` of the tutor's optcpp output (`primec --emit=optcpp examples/apps/hsk1_tutor/main.prime`
  took 98 s wall, 65 s user; 729,181 lines, 25.4 MB of C++), compiled with `clang++ -std=c++23 -O2 -ffp-contract=off -pthread -c`
  on arm64 macOS (the net and os shims are not part of this measurement): 106 s of 106 s in the compiler, 97.7 s of it in the
  back end. `OptModule` (the LLVM optimizer) 52.7 s, of which InstCombine 18.1 s and the module inliner pipeline
  (`ModuleInlinerWrapperPass`) 19.5 s; the machine-code passes take the rest, with Register Coalescer 5.5 s, Greedy Register
  Allocator 3.7 s, instruction selection 1.3 s and Live Interval Analysis 1.0 s on the functions that were traced (the trace
  granularity was 200 ms, so small functions are not listed).
- The time is spread, not concentrated: the most expensive single function is `ps_f521` at 6.2 s of optimizer time, then
  `ps_f617` 2.7 s, `ps_f229` 2.4 s, `ps_f629` 2.1 s and `ps_f668`, `ps_f1293` 1.3 s each; the ten largest together are about
  20 s of the 52 s. So a size limit on a few huge functions (the leaf's `optnone` idea) would save roughly a third at most,
  and the inliner and InstCombine share (37.6 s together) points at the many small `ps_f` functions the optimizer inlines into
  each other. Not done: counting how many of those 34,000-line functions are called once (the inliner's cheapest
  cases) and whether `__attribute__((noinline))` on emitted functions above a line count keeps run time equal; each trial is a
  100 s compile, and the benchmark run for the acceptance needs an idle machine.
- 2026-12-10 (lang-a): `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` is 639,070 lines and 20.7 MB (70.8 s user, 1.5 GB);
  1,817 emitted functions `ps_fN`, 631,583 lines in them: 977 functions are above 100 lines (595,162 lines), 481 above 300
  (502,629), 114 above 1,000 (303,951), 22 above 3,000 and 4 above 10,000 (82,558 lines; the largest, `ps_f229`, is 29,528
  lines); 571 functions are called from at most one place. Experiment: the same file with `__attribute__((noinline))` put on
  every definition above N lines, `clang++ -std=c++23 -O2 -ffp-contract=off -pthread -c`, user CPU on a shared machine (the
  unmarked file twice: 126.7 s and 107.0 s, so the noise is about 15 %): N=300 129.9 s, N=100 120.4 s, N=1000 142.2 s; object
  sizes 18.59 MB (base), 18.31, 18.22 and 18.46 MB; peak memory 3.1 to 3.8 GB (base) against 2.6 to 3.2 GB. No variant is
  measurably faster to compile, so the inliner's time is not in the calls to the big functions; no emitter change was made and
  the run time of the variants was not measured. The post-processing scripts were in the worktree only (`.lang-a/`, not committed).
- 2026-12-10 (lang-b, change): the cost is the field copies. `PS_COPY_FIELDS` was a `for` loop with two `PS_R` (inlined `ps_resolve`) per copy at 27,926 sites; clang unrolled and optimized each. Bisection on text variants of the emitted tutor (`clang++ -std=c++23 -O2 -ffp-contract=off -pthread -c`, user CPU, interleaved with the unmodified file, machine shared and noisy): the macro calling one `[[gnu::noinline]]` function `ps_copy_fields` 78.9 and 60.9 s against 147.6 and 106.9 s base; every `PS_R` as an out-of-line wrapper 126.6 and 116.3 s (no gain). Tried and not landed: the fault paths of `ps_resolve` moved to one cold function (105.0, 111.6, 112.8 s against 120.7, 101.4, 110.0 s), and `_Pragma("clang loop unroll(disable) vectorize(disable)")` on the loop (118.5, 97.9, 102.8 s against 117.2, 157.0, 108.8 s). Landed: emitter writes `ps_copy_fields(rt, PS_FRAME_ARGS, ...)` (`PS_FRAME_ARGS` is defined beside `PS_R`, per function). Result, three interleaved runs under the shared lock, user CPU base 112.1, 105.1, 114.3 s (mean 110.5) and new 61.3, 56.7, 58.4 s (mean 58.8): 47 % less; output 642,103 lines, 20,824,498 bytes (639,070 and 20,732,542 before: the call text is longer than the old macro use).
- 2026-12-10 (lang-b, run time): `./scripts/dev/benchmark.sh --build-dir <dir> --runs 5` with the base primec and the new one, two interleaved rounds under the lock. `primestruct_optexe` median seconds, base then new (round 1, round 2): aggregate 0.0092, 0.0110 and 0.0065, 0.0060; json_scan 0.0060, 0.0093 and 0.0062, 0.0104; json_parse 0.0159, 0.0124 and 0.0145, 0.0119; call_fib 0.0188, 0.0211 and 0.0190, 0.0216; float_series 0.0188, 0.0220 and 0.0191, 0.0227. The differences are inside the spread between the two rounds of the same binary (up to 50 %), so the machine was too noisy to show a difference of a few percent; none of these programs copies struct fields in a hot loop. Left unmeasured: a struct-copy-heavy hot loop (a call per run of copies replaces an inlined loop of 2 to 6 copies).

## TODO-7259

- 2026-12-10 (lang-b): bytes of `primec --emit=ir` (what scripts/dev/benchmark.sh measures; macOS arm64, release) of hello_button / text_editor, built per commit: 2026-11-24 b71337624 203,265 / 901,880; 2026-11-28 3a8593026 194,434 / 877,804; 2026-12-01 be6955821 194,434 / 877,804; 2026-12-03 00f5ed019 287,479 / 2,252,366; 2026-12-05 fe84198c1 400,692 / 2,415,906; 2026-12-08 100b944f1 397,695 / 2,258,480; 2026-12-08 dfd188d51 417,609 / 2,433,220; 2026-12-09 07ef19b76 - / 3,645,228; 2026-12-09 c1db83f5f 406,319 / 5,146,661; 2026-12-10 HEAD 432,229 / 5,792,256.
- What the bytecode holds (HEAD, schema v43): hello_button 36 functions, 19,130 instructions (13 bytes each, 289 KB), 125 struct layouts (31 KB), debug slots 38 KB, source map and imports 111 KB; `/std/ui` is 187 KB of it, of which `AppHandlers.run` (the event loop with every handler kind: clicks, ranges, changes, windows, keys, table, folder, tooltip, selection) is 150 KB alone. text_editor 673 functions, 272,175 instructions (4.1 MB), debug slots 562 KB, source map 1.6 MB; `/std/outline` 982 KB, `/std/inspector` 676 KB, `/std/ui` 506 KB, `/std/outline_metadata` 215 KB, `/main` 553 KB, the `Editor/*` functions the rest.
- Cause: the growth is features. 2026-12-01 to 12-03 the editor gained development mode, the box view and the outline run (+1.4 MB); 12-03 to 12-05 the UI library gained TextField, SearchField, TableView, sheets, containers and ProcessHost (+113 KB in hello_button's event loop); 12-08 to 12-09 the editor gained the change lens, the level lens, the lowered pane, the Reviewed mark and the inspector (+2.9 MB). No compiler change is in the jumps: the commits at each step touch stdlib/std/ui, outline, inspector and examples/apps/text_editor.
- Waste checked: functions whose instruction bytes (debug ids ignored) equal another's cost 44 KB of the editor's 5.8 MB (0.8 percent, the per-lambda clone and release helpers and `Function` copy thunks); whether the module keeps a function that nothing calls was not measured. Nothing worth a leaf.
- Decision: the limits are raised in benchmarks/benchmark_baseline.json (hello_button 215,000 to 440,000, the editor 950,000 to 5,900,000; the check allows 5 percent above), with the reason in the baseline notes. No bytecode format change.

## TODO-7275

- 2026-12-10 (lang-b): the table handlers (selection, activation, context menu) keep the program's closure in a payload-reading closure like the other kinds of TODO-7264, so `AppHandlers.run` reads a table payload only when the app registers one. With TODO-7270 and TODO-7269 fixed the move compiles. Sizes of `primec --emit=ir` (bytes): hello_button (examples/native_ui/hello_button.prime, the benchmark's `bytecode_medium`) 295,435 to 231,634; text_editor 5,760,432 to 5,680,595. Limit `bytecode_medium` 300,000 to 240,000 in benchmarks/benchmark_baseline.json. Behaviour: the last registered handler of a kind is still the one called.

## TODO-7269

- 2026-12-10 (lang-b): reproduced with `Reg<State>` (a method `onEv` that passes a lambda, or a local bound to one, to `this.add`, whose parameter is `Function<void, Reference<State>, i32>`). The monomorphizer boxes a closure argument into the parameter's `Function` where `conversionCallees` (TemplateMonomorphExpectedTypeSites.cpp) finds the callee: for a method call it joins the receiver's struct path and the method name and looks that up in `ctx.sourceDefs`. In a method of an instance the receiver `this` is `/Reg__t93e74d16a7cdb43c`, which has no source definitions, so the lookup found nothing and the argument stayed a closure; the validator then reported `expected /__Function2__t... got /onEv__lambda0__t...`. A non-generic struct's `this` is the source struct, hence the asymmetry. Fix: for a call on `this` the lookup falls back to the source struct (the instance path without its `__t` suffix) and `expectedParameterTypes` carries the scope's template substitutions, which resolve the `State` of the parameter's `Function<...>` type. A closure that does not fit still gets the signature diagnostic (`it takes 3 arguments, the Function passes 2`). A call on another instance of a generic struct (`other.add(...)`) is not converted; it is a separate case left as it was.

## TODO-7270

- 2026-12-10 (lang-b): the repro of the leaf (`AppHandlers<Greeter>` beside `[vector<String> mut] names` and `names[0]`, with the table handler vectors removed from stdlib/std/ui/native/handlers.prime) is rejected by the check of the arguments of a resolved call (`SemanticsValidatorExprResolvedCallArguments.cpp`): the parameter `values` of `/std/collections/vector/at` has the instance type `Vector__tf25186461204c207` whose element type is spelled `/std/text/String` (the spelling of the first instantiation; the hash is the same without the other instances), the argument `names` is spelled `String` (as written), and the two texts were compared as strings. Without the other instances the argument's spelling is the resolved one, so the check passed; the leaf's `isCompatibleCanonicalVectorReceiver` change did not matter because the diagnostic comes from the earlier check.
- Fix: `TypeCheckerExprs::vectorElementTypesMatch` (SemanticsValidatorExprArgumentValidation.cpp) accepts equal texts and otherwise compares the struct paths the two spellings resolve to (the namespace of the argument, then the import alias tables); it replaces the plain text comparison at the resolved-call check and at the four sites of the vector receiver rules in `validateArgumentTypeAgainstParam`. Two spellings that do not name the same struct (`vector<i32>` for `vector<String>`) are still rejected. A smaller repro without the ui stdlib was not found (generic structs holding `vector</std/text/String>`, aliased element types, functions and fields of `vector<String>` all passed before the fix); the tests use the `AppHandlers<Greeter>` repro itself (test_semantics_text_views.cpp) and pin it for the table handlers' move (TODO-7275).

## TODO-7264

- 2026-12-10 (lang-b): reachability over the IR of `primec --emit=ir` (`--dump-stage ir_lowered`; edges are `Call`, `CallVoid` and `FunctionAddress`, from function 0): hello_button 36 functions, 19,130 instructions, none unreachable; text_editor 673 functions, 272,175 instructions, none unreachable. The lowerer lowers only the definitions the entry reaches, so no function is kept without a caller. The waste was inside functions: hello_button's `AppHandlers.run` was 10,386 instructions (54 percent of the module) and `main` 4,701 (the construction of the 30 handler vectors); `run` held the code that reads the payload of every event kind (opened file, folder change, process, folder tree, display click, text field, table, progress, selection, gutter) whether or not the program registers a handler, plus `folder_change` 266, `process_event` 615 and `table_context_menu_event` 659 instructions. text_editor: `run` is 10,376 instructions, 4 percent of the module; the editor registers nearly every kind, so little of it is waste (the module's size is the outline, inspector and box-view libraries listed under TODO-7259).
- Change: `AppHandlers.addEvent(kind, handler)` and `NativeEventHandler<State>`; each registration (`onOpenFile`, `onFolderChange`, `onProcessEvent`, `onTreeFile`, `onDisplayClick`, `onTextFieldChange`, `onTextFieldSubmit`, `onProgress`, `onSelectionChange`, `onGutterClick`) wraps the app's handler in a closure that reads the payload, so the reading code is compiled for the kinds an app registers; `run` looks up the last handler of the event's kind in one loop. Behaviour is unchanged (the last registered handler of a kind is called; the end of a process shares the output's handler). Sizes with `--emit=ir`: hello_button 432,229 to 295,435 bytes (`run` 10,386 to 5,959 instructions, `main` 4,701 to 3,423); with the table kinds also moved (an experiment, not landed) 231,691 (`run` 4,376, `main` 2,997); text_editor 5,792,256 to 5,760,432.
- Not done, and why: the table kinds (selection, activation, context menu) stay typed vectors. With them gone as well, `names[0]` on a `vector<String>` fails semantic validation in any program that instantiates `AppHandlers` (and in the editor), see TODO-7270; the cause was not found (a change of the vector receiver check in compiler/sema/src/expr/calls/SemanticsValidatorExprArgumentValidation.cpp to compare element types by struct path did not cure it and was dropped). A lambda passed directly to a `Function` parameter in a generic method is rejected (TODO-7269); the registrations bind the closure to a typed local first. Other widget kinds' vectors (`ranges`, `changes`, `finds`, `keys`, the pointer vectors) remain in `main` and `run`; moving them needs per-kind lookup code of their own and was not measured.

## TODO-7254

- 2026-12-10 (lang-b): benchmarks/struct_copy.prime keeps four stdlib `Vector`s of structs of 2, 3, 4 and 6 `u64` fields (two elements each) and 500,000 times copies element 0 out, changes one field, moves element 1 to 0 and the changed copy to 1, and sums one field of each element 1; the C, C++ and Rust versions use arrays and print the same 10417260432125000. Local structs of a `main` are scalar-replaced by the optimizer (a first version with plain locals compiled to no field copies at all), so the copies only exist through the vectors' memory.
- Timing: `primec` built from 37f06392b~1 (base) and from 993c1870c (new), `--emit=optexe struct_copy.prime`, user CPU seconds of 7 runs alternating base, new under the shared lock (macOS arm64): base 0.353 0.338 0.332 0.344 0.362 0.339 0.333 (mean 0.3443); new 0.367 0.344 0.350 0.364 0.353 0.343 0.344 (mean 0.3521). New is 2.3 % slower, slower in 6 of 7 pairs (paired difference mean 8.7 ms, sd about 10 ms); the base runs alone vary by 9 %. The emitted loop has the 3, 4, 5 and 7 slot runs of the vector's element reads and writes.
- Decision, no emitter change: the tutor's `PS_COPY_FIELDS` runs by field count are 2: 491, 3: 13,117, 4: 166, 5: 12,226, 6: 81, 7: 166, 8: 1,440, 9 to 15: 238 (27,925 in all). Emitting the inline loop for runs of at most N fields needs N of 5 to cover the benchmark's copies, which leaves only 1,925 runs out of line, so the 47 % compile CPU gain of TODO-7151 (base 110.5 s, new 58.8 s, 3 interleaved runs) would be lost. A 2 % cost for a loop made of struct copies is the price chosen; the tutor compile was not repeated because the emitter did not change.
- Full benchmark run (`benchmark.sh --runs 5`, machine shared): struct_copy means c 0.012 s, cpp 0.0074, rust 0.0067, primestruct_cpp 0.315, vm 1.90, native 0.218, optexe 0.374. The same run fails the startup rows `bytecode_large` (5,792,256 bytes against 997,500 allowed) and `bytecode_medium` (432,229 against 225,750): filed as TODO-7259.

## 2026-12-09: raise lint over examples (TODO-7131, TODO-7132)

`primec --lint=raise` on every `.prime` file directly under `examples/*/` (not `examples/apps`, not hsk1_tutor): 71 files
compiled, 129 `PSL0001` literal-suffix, 30 `PSL0002` operator-call and 2 `PSL0003` index-call findings; no `PSL0004`
(none of those examples writes a statement-position `if(...)` call). Every finding is one that the lint compiled and
compared before reporting.

## 2026-12-09: instruction hit counts (TODO-7135)

`primec --test --emit-coverage` counts through the debug session's `beforeInstruction` hook (`runtime/vm/src/VmTestRunner.cpp`).
No code of the plain step path changed: `VmDebugSession` already tested `hooks_.beforeInstruction` before this change and a
plain `Vm::execute` (what `--test` without coverage and every other run take) does not use the session, so the per-step
cost of a run that does not ask is the one of TODO-6338 unchanged; no new timing was taken. A test of the cost of the
hook itself was not measured. Limitation: an unreached definition is not lowered, so `total` is `null` for it.
- 2026-12-10 (lang-a, TODO-7138 trust lens): hand check pending (a person, in a real window): open a PrimeStruct project, press Run > Run Tests, choose the `trust` lens: boxes are red (none), yellow (tested) or green (contracted), a namespace shows the lowest and its tooltip names the function; a reviewed box shows the badge and `, reviewed` in the tooltip.
- 2026-12-10 (lang-a, TODO-7139 review queue): hand check pending (a person, in a real window): after Run > Run Tests choose the `queue` lens in a project with impure functions: the report lists them with their reasons, a click enters the box (a function opens its source) and `mark reviewed` removes the entry.

## 2026-12-10: the primec time of the StepByStep tutor (TODO-7228)

`primec --emit=optcpp examples/apps/hsk1_tutor/main.prime`, user CPU, alone and then interleaved with a baseline built from
origin/master (the machine was loaded by other workers, so only the ratio is stable). Phase table before the change, from
temporary timers in a scratch build (CPU seconds, one run, not committed):

| phase | seconds | share |
| --- | --- | --- |
| import, parse, transforms | 0.3 | 0.5 % |
| template monomorphization | 2.1 | 4 % |
| semantic validation of definitions | 28.5 | 52 % |
| semantic product publication | 10.8 | 20 % |
| IR lowering and passes (`prepareIrModule`) | 12.6 | 23 % |
| optcpp emitter (`backend.emit`) | 0.3 | 0.5 % |
| total | 55 | |

The TODO-7018 notes put 24 s on the emitter; that was a mix-up (`--dump-stage ir_lowered` of the same program takes as long
as the emit). Inside validation 74,080 calls are validated by 149,849 `validateExpr` visits and each of the eight call rules
costs 2 to 6 s, so the cost is per call, not per definition. A statistical profile (a `SIGPROF` handler in a scratch build)
showed `classifyExplicitVectorHelperReceiver` (six collection resolvers on the receiver) at 15 % of the run although only a
rooted vector helper spelling uses its answer, `hasImportedDefinitionPath` and `hasDefinitionPath` at about 14 % (a scan of
every import or definition per call, building strings per element), `matchesResolvedFamilyPath` building three strings per
candidate, the case-insensitive struct lookup scanning all struct names per call, and the module of a scope path scanning all
imports per published fact.

After the change: 27.2, 31.8 and 26.7 s against 59.4, 66.7 and 62.5 s for the baseline in the same loop (ratio 0.43 to
0.48); the baseline alone is 52 to 55 s, so the new compiler is about 25 s alone. Emitted C++ of all six example apps and
their `--dump-stage ir_lowered` output (lines with `_ms=` removed) are byte-identical to the baseline.

What is left, in the order of the last profile (share of samples): per-call construction of the builtin collection dispatch
resolvers (about 9 %: some twenty closures with heap-allocated captures built for every validated call and for every
`inferQueryExprTypeText`), the semantic-product snapshot pass that infers every call again (about 13 %), and the IR
lowerer's input structs of `std::function` members copied per inlined call (`runLowerReturnEmitStage`, about 5 %). The
lowerer part waits for the header move in `src/ir_lowerer`.

## TODO-5976

- 2026-12-10 (lang-b): scoped. The product already carries parsed types: `SemanticProgram::typeTable` (TypeTable.h) interns
  every published type text into a `CanonicalType` (kind, base, argument `TypeId`s, canonical text), and the facts hold the
  `TypeId` beside the text (`bindingTypeId`, `elementTypeId`, `keyTypeId`, `valueTypeId`, `returnTypeId`, `queryTypeId`,
  the `...IdTyped` Result fields). Only the HIR lowering reads them; the IR lowerer reads none (`rg TypeId compiler/ir/lowerer`).
  Decision: reuse that table as the interned reference; no second interner and no new storage per fact.
- Measured with a temporary counter in `splitTemplateTypeName` (not committed), `primec --emit=optcpp`, release build:

  | app | calls to the end of semantics | misses | calls after | miss rate | bytes split after | `splitTopLevelTemplateArgs` after |
  | --- | --- | --- | --- | --- | --- | --- |
  | hsk1_tutor | 11,805,911 | 6,162 | 3,758,623 | 0.09 % (3,344 of the misses) | 48.1 MB | 11,633 |
  | web_app | 608,768 | 1,291 | 141,059 | 0.29 % | 1.76 MB | 1,694 |

  So the lowerer-side cost is the lookup, not the parse: every call hashes the whole text and copies base and arguments
  out of the memo. Memory of the interned references on hsk1_tutor: 876 types, 117,346 bytes (canonical text, argument
  ids, `sizeof(CanonicalType)`), already paid by the product today; web_app 143 types, 18.9 KB.
- Which field is re-split most, by references in compiler/ir/lowerer (direct reads / files / split calls in those files):
  `bindingTypeText` 235 / 50 / 102; `elementTypeText` 104 / 26 / 66; `resultErrorType` 66 / 21 / 63; `queryTypeText`
  62 / 34 / 55; `valueTypeText` 45 / 20 / 48; `resultValueType` 51 / 11 / 48; `keyTypeText` 10 / 9 / 28; `receiverBindingTypeText`
  19 / 14 / 22; `payloadTypeText` 24 / 5 / 20; `returnKind` 79 / 18 / 17. The binding-type field is first by a factor of two,
  then the element type and the Result types, so the leaves run in that order (TODO-7280..7284).
- Design of the reference: the exact answer of `splitTemplateTypeName` must not change (emitted code is compared byte for
  byte), and a `CanonicalType` is a canonicalization (`, ` between arguments, `int` read as `i32`). A reference therefore
  answers the split only when its canonical text equals the fact's published text; otherwise the text is split as before.
- 2026-12-11 (lang-b): TODO-7285 and TODO-7284 landed; measured with the same temporary counter (not committed), now also keyed by
  caller (`__builtin_return_address`), `primec --emit=optcpp`, release build, calls after `Semantics::validate`:

  | step | hsk1_tutor | web_app |
  | --- | --- | --- |
  | after TODO-7283 (start of this session) | 3,670,116 | 139,017 |
  | after TODO-7285 (fact-fed classifiers read the reference) | 2,719,783 | 115,154 |
  | after TODO-7284 (non-splittable texts answered before the memo) | 291,180 | 27,383 |

  The top callers at the start were `extractTopLevelUninitializedTypeText` (498 k, a prefix test now), `valueKindFromTypeName` (318 k),
  `resolveStructTypePathFromScope` (276 k), `typeTextUsesRawBuiltinSoaVectorLayout` (195 k), most of them on texts without
  an argument list; the lowerer's `splitTemplateTypeName` (IrLowererHelpers.h) now answers those without the memo. 92 percent below the
  original 3,758,623. Lowering time: user CPU of `primec --emit=optcpp`, three interleaved runs, baseline against new:
  hsk1_tutor 23.57/23.88/23.60 s against 23.43/23.67/23.50 s, text_editor 5.89/6.09/5.87 s against 5.94/5.89/5.85 s (unchanged).
  What is left (291 k): HIR `resolveCanonicalTypeText` 118 k, `valueKindFromTypeName` 39 k, `classifySemanticKeyValueAccessTypeText` 34 k and
  six smaller sites; they are TODO-7296. StructSlotLayoutHelpers and StructReturnPathHelpers split only AST text (struct fields,
  `return<T>` transforms) and keep the text form.

## TODO-7296

- 2026-12-11 (lang-b): counter as for TODO-5976 (temporary, not committed), `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime`,
  calls to `splitTemplateTypeName` after `Semantics::validate`. Start: 291,180. HIR `resolveCanonicalTypeText` now splits through
  the semantic product's `TypeTable` (`splitCanonicalType`) and answers texts that cannot split without a lookup: 118,749 to 0,
  total 172,431. The six apps' `--emit=optcpp`, `--emit=ir` and `--dump-stage ir_lowered` outputs are byte-identical to a primec
  built from master before the change.
- 2026-12-11 (lang-b): `valueKindFromTypeName` answers every base but `File` and `Buffer` from the text before the first `<`
  (38,897 to 0); `classifySemanticKeyValueAccessTypeText` takes the fact's `TypeId` and splits through `splitSemanticTypeRef`
  (34,220 to 0); `extractExpectedArrayExtent` does the same for the binding fact (18,317 to 0). Total 81,004; outputs of the six
  apps byte-identical.
- 2026-12-11 (lang-b): the inline target classifier (`isInlineVectorTypeText`, `isInlineCollectionAccessTypeText`) and the native tail
  array/vector resolver take the fact's `TypeId` (9,315 + 1,861 + 14,170 calls to 0). `resolveStructTypePathFromScope` splits an
  argument list only when the text before the first `<` is a struct (13,891 to 0). `extractTopLevelUninitializedTypeText` and
  `resolveSumDefinitionForTypeText` read a text once and need no memo: they use the new `scanTemplateTypeName` (views, no
  copies, no memo; `splitTemplateTypeName` itself now calls it on a miss) (11,699 + 5,608 to 0). Total 26,684 (from 291,180);
  outputs of the six apps byte-identical.
- 2026-12-11 (lang-b): finished. Lowering time, user CPU of `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime` on a loaded machine,
  three interleaved runs, before against after: 40.33/39.77/42.10 s against 40.72/40.05/34.54 s (not up). Full release gate green
  (3,617 of 3,617).

## TODO-7362

- 2026-12-12 (lang-b): probe, temporary and not committed: `probeFallback(stage, expr, astKind)` called at each `return` of the call case of
  `inferExprKind` (IrLowererLowerInferenceDispatchSetup.cpp), logging the stage, whether `expr.semanticNodeId` is set, whether
  `currentHirIndex()->findExpr` finds it, the HIR type text and the AST kind (env `PS_PROBE_FILE`). `primec --emit=ir` over every
  `examples/**/*.prime` including `hsk1_tutor`: 10,099 probes, every one with an id and an `HirExpr`. By stage and HIR type base:
  `directReturn` Pointer 4,698 (ast Int64), String 451, Reference 345, structs a few hundred (Int64); `baseKind` Pointer 2,280 (Int64),
  `vector<...>` 363 and structs (Unknown); `pointer` Pointer<uninitialized<T>> 593 (Unknown), 93 UInt8, 48 Int64; `operatorFallback1/2`
  i32 (Int32); `unresolved` 323 (Unknown). `countAccessGpu` never fired. So the AST kind is a stage policy, not
  `valueKindFromTypeName(typeText)`, and a HIR read must reproduce it (including the deliberate Unknown answers) to leave the IR unchanged.
- 2026-12-12 (lang-b): TODO-7351 landed (the module and `HirIndex` reach the lowerer, byte-identical outputs of the six apps). The
  AST rewrites in `compiler/ir/lowerer` that clear `semanticNodeId` (31 sites in 18 files) did not reach a fallback stage in the corpus above.
- 2026-12-12 (lang-b): landed. Counter over the whole release suite (ctest with the temporary probe): 2,238,988 probes, 2,163,567 agree, 74,719 have no HIR answer, 702 disagree (0.03 percent); the disagreements are AST answers that depend on the expression's syntax, filed as TODO-7398..TODO-7401. TODO-7352..TODO-7356 are ready.

- 2026-12-12 (lang-b): the four disagreement leaves landed one by one. Dual counter (temporary, not committed: a wrapper of `inferExprKind` comparing the final answer of every call-shaped expression with `valueKindOfHirExpr`, log lines `agree`/`DIS`, run over the whole release suite with `PS_PROBE_FILE`): before 2,167,442 agree and 112 disagree (the 123 `noh` have no HIR node); after the field-read leaf 197 of the 213 disagreements over the examples and test fixtures were gone, after the struct leaf 66 of 112 (the 7 `Entry`/`Marker` constructions went with it), after the pointer block and `alloc`/`realloc` leaves 0 of 2,167,523. Emitted `--emit=optcpp`, `--emit=ir` and `--dump-stage ir_lowered` of the six apps are byte-identical to a primec of master at each step. The plain-data struct keeps the two answers the lowerer always gave (Unknown for a construction and an element read, Int64 for a call): a construction lays the fields out in place and has no single kind, a returned value is one slot.

## TODO-7352

- 2026-12-12 (lang-b): scope assessment, not started. `IrLowererSetupTypeReturnKindHelpers.cpp` is 1,125 lines and its file-local header 231; `resolveMethodCallReturnKind`, `resolveDefinitionCallReturnKind`, `resolveCountMethodCallReturnKind` and `resolveCapacityMethodCallReturnKind` have 21 uses in 15 production files and 83 uses in 9 unit-test files that call them with hand-built `Expr` trees and semantic facts. Deleting the functions deletes those tests, and replacing them without changing an assertion is not possible, so the leaf needs a decision on the tests first. The `ReturnInfo` of a definition (`returnsArray` for a struct return, `kind`) is not in the HIR `typeId`: a struct return answers `returnsArray` there and `MatchedButUnsupported` in the dispatch, which the HIR answers Int64 by type. TODO-7357 stays blocked.

## TODO-7379

- 2026-12-12 (lang-a): the SSA optimizer pipeline against the stack pipeline. `./scripts/dev/benchmark.sh --build-dir build-release --report-json ... --baseline-json benchmarks/benchmark_baseline.json` on macOS arm64
  after the clean release build: baseline check passed (30 entries); bytecode_small 9.1 ms, bytecode_medium 10.9 ms, bytecode_large 68 ms, bytecode_png 13.0 ms, `primec` C++ compile of the 100,000-line program 4.19 s and native 4.09 s.
  `differential_opt_check.py --build-dir build-release`: 901 programs, 901 ok, 0 differing. All 288 optimizer unit tests, whose goldens compare the exact PSIR listing of every pass, pass
  unchanged, so the emitted code of those cases is byte-identical to the stack versions'. Full release gate: 3626 of 3626 tests, 1003 s of test time; the clean build took 8.6 min.
  Not measured: a side-by-side compile time of the old pipeline (the stack versions are deleted and no second build tree is allowed in this task); the benchmark thresholds are the check.

