# Build System: Plan

Classification: **design direction**. Nothing here is implemented. The leaves are the Build system lane of
`docs/roadmap/todo.md` (TODO-5905 to TODO-5920; static libraries are TODO-5922 to TODO-5933). It is a companion to `docs/architecture/AiWorkflowPlan.md` (the project box view reads the
same project folder) and to `docs/architecture/MultithreadingPrototype.md`, VM Threads (steps that are PrimeStruct functions run on
VM threads).

## 1. Goal

A project builds with its own language. A `make.prime` in the project root, and in any subfolder, is a PrimeStruct
program that runs on the VM and describes how to compile the project: which compiler settings, which inputs, which
outputs. `primec build` runs it and executes what it describes. There is no second language and no generator step.

Why this fits PrimeStruct:

- **One language.** The people and the AI that write the project write its build, and the box view and the inspector
  work on a build script like on any other program.
- **The VM is deterministic and sandboxable.** A build script gets only the effects the runner grants, so what a
  build file may do is checked by the language and shown in review.
- **One source, many targets.** `--emit` already selects vm, native, exe, optexe, optcpp, wasm, glsl and spirv
  outputs; a build describes several of them from one set of sources.

## 2. What exists today

Checked in the sources on 2026-11-11.

| Piece | Where | State |
| --- | --- | --- |
| Compiler settings | `compiler/support/include/primec/support/Options.h`, `compiler/driver/src/CliUsage.cpp` | Everything a build needs is a flag already: `-o`, `--out-dir`, `--emit`, `--entry`, `-I`, `-O0` to `-O3`, `--opt-pass`, `--link-arg`, `--default-effects`, the transform lists, `--vm-schedule-seed` |
| Compiling as a library | `compiler/driver/include/primec/pipeline/CompilePipeline.h`, `primec_embed` | The pipeline can run in-process; the embed API takes host functions bound by the embedder and a cancel flag (`runtime/embed/include/primec/embed/Script.h`) |
| Compilation unit | `docs/spec/source-pipeline.md` | Whole program: imports flatten into one stream, so a build of `.prime` sources has an entry point and an import closure, not a list of files to compile one by one. The compiler records an expanded-source ledger of the files it read |
| The current recipe | `scripts/packaging/build_native_app.sh` | Compiles a program with `--emit=optexe` and links a UI backend through `--link-arg` (or `--direct` with the native backend) |
| Stdlib for a build script | `stdlib/std/os/os.prime`, `stdlib/std/file/file.prime` | Environment variable, CPU count, file size, reading a file, opening files. Directory listing with kind, size and modification time is `/std/dir` (TODO-5906); glob is `/std/glob` (TODO-5907), which also returns the directories it listed so the cache can treat them as inputs (TODO-6009); path functions are `/std/path` |
| Host functions | `[host]` definitions, for example `ps_os_*` in `stdlib/std/os/os.prime`, bound in the VM host table and in `*_posix.cpp` for `optexe` | The pattern for new host calls |
| Effect checks | `docs/spec/language-core.md`, Effects | A definition without `[effects]` gets the default set (`io_out`); `--default-effects` changes it. There is no ceiling that caps what a definition may declare |
| Embed library | `scripts/checks/check_embed_no_process.sh` | `primec_embed` must stay free of process spawning, so the build runner lives in `primec` |

## 3. The model

**`make.prime` builds a graph value.** Calls on a `Build` value add nodes to a `Graph`: compile steps, files,
settings. Nothing runs while the graph is built. The graph is an ordinary value in the script, so functions can return
subgraphs and a subfolder's script can return its own.

There are two ways to finish:

- **Return the graph (the convention).** `build` returns the `Graph` and `primec build` decides what happens: run it,
  or print it with `--dry-run`.
- **Run it in the script (staged builds).** `graph.run()` executes the graph at that point, so the script can read
  what a stage produced, such as the files a generator wrote, and build a second graph from it. The call needs a build
  effect (open name, `build_run`) that the runner grants. In a dry run the output ends at the first `run` and says it
  is incomplete, because later stages depend on results that do not exist yet.

The alternative of an executing script (every call runs its command at once) was rejected: a script that runs
commands needs a process effect, a dry run cannot be exact, and nothing can be parallel without hand-written waits. An
implicit-forcing variant (lazy handles) was rejected because it hides where execution happens; the explicit `run` has
the one dangerous call in plain sight.

## 4. The graph

| Node | Meaning | First version |
| --- | --- | --- |
| Compile step | A compiler snapshot (emit kind, optimization, import paths, entry, transforms, default effects, link arguments), an entry file and its output | Yes |
| Copy step | `b.copy(name, from, to)`: a file of the project copied into the output directory by the runner (target removed first, cached by content hash; the destination must stay inside the output directory). PrimeScroll's `--option direct=true` copies `libps_ui_appkit.dylib` next to the executable | Yes (TODO-6017) |
| Command step | An external command with declared inputs and outputs | Later, with the runner |
| Function step | A PrimeStruct function that runs in the runner on a VM thread, with declared inputs and outputs: `b.step(name, inputs, outputs, source, function)` | Yes (TODO-5919) |
| Static library, link edge | A library target and a dependency of an executable on it | `b.library(name, cc, source)` builds `<name>.psa` with `--emit=lib`; `b.link(exe, lib)` and `b.linkLibrary(lib, dep)` make the linking step compile against the library closure after it is built (TODO-5930, section 7) |

- **Export** is deterministic JSON: a version, nodes sorted by id, ids derived from target names. Hashes are the
  runner's job (section 8), not the script's.
- **Not always self-contained.** A function step exports as the function's path, the file that holds it and, in
  `primec build --dry-run`, the files of its import closure that are inside the project; the graph carries
  `"selfContained":false` because only the runner can execute it. The export is for inspection and for tools such as the
  box view. How function steps work (TODO-5919): the runner compiles the step's file with the embedding library in its own
  process, one step at a time (the compile pipeline keeps process-wide state), and runs each compiled definition on a worker
  thread next to the other steps; tasks the definition spawns run on VM threads. The sandbox is the effect list the
  definition declares, held under a ceiling without `file_write`, `net_io` and `build_run`; its writes go through
  `write_output` of `/std/build_step`, a host call that checks the path against the output directory (this is the
  path confinement: it is one function with a unit test, so it did not need a leaf of its own). The one argument that
  differs from the first sketch: `b.step` takes the file as well as the function path, because the runner cannot run a
  closure of the script, and a definition in `make.prime` itself would run under the profile's ceiling.
- **Ordering inside a stage** (TODO-6029): steps of a stage run in parallel unless `b.after(stepId, dependencyId)` says
  otherwise. The edge exports as `"after":[ids]` on the waiting node; the runner starts a step only when every step it
  names has finished successfully (a scheduler hands steps to the workers, so one worker never waits on a step that it
  would have to run itself), and a failure stops the build as before, leaving the steps behind it skipped. A missing id
  and a cycle are problems of the export (and are checked again by the runner). The cache stays per step: a step that is
  up to date counts as finished. A generator function step and the compile of its output therefore build in one stage
  and one `primec build`; `graph.run()` stays for a script that must read the generated files itself (a glob).
- The script runs once and quickly; it needs only `file_read` to list files. Executing steps is the runner's work.

## 5. The script (run)

This is `tests/fixtures/build/build_script.prime`, compiled and run under `--profile build` on the VM and as an `optexe`
executable (`primec --profile build --emit=vm tests/fixtures/build/build_script.prime` exits with 4, the number of nodes it
made). `build` is the script; the `main` below it only stands in for the runner, which `primec build --dry-run` replaces: it
runs `build` through the stdlib entry `/std/build_runner/run` and prints the export (docs/spec/integration-and-tooling.md,
Build Command).

```
import /std/build/*

[return<Graph> effects(heap_alloc)]
build([Build mut] b) {
  [Compiler mut] cc{b.compiler()}
  cc.emit("optexe")
  cc.optimize(2i32)
  cc.importPath("stdlib")
  cc.linkArg("native/host.cpp")

  [Compiler mut] vm{cc}
  vm.emit("vm")
  vm.optimize(0i32)

  [Compiler mut] lib{b.compiler()}
  lib.emit("lib")
  lib.importPath("stdlib")

  b.executable("primescroll", cc, "src/main.prime")
  b.compile("primescroll_vm", vm, "src/main.prime")
  b.library("core", lib, "src/core.prime")
  b.link("primescroll", "core")
  return(b.graph())
}

// `primec build --dry-run` ignores this main; as a plain program, it runs the script and returns how many nodes it made.
[return<int> effects(heap_alloc)]
main() {
  [Build mut] b{Build{}}
  [Graph] graph{build(b)}
  return(graph.nodeCount())
}
```

- A compiler object holds the settings. `[Compiler mut] vm{cc}` copies it, and changing `emit` on the copy gives the
  same program as a second target. A target keeps the settings its compiler had at the call.
- The script needs only `heap_alloc` (its strings and vectors). It does not need `file_read` yet: nothing lists a
  directory unless it imports `/std/glob` or `/std/dir`, and `--profile build` allows `file_read` and `heap_alloc`. `--allow-effects file_read`
  alone rejects it.
- `graph.export()` returns the deterministic JSON of section 4. `tests/fixtures/build/build_graph.prime` prints the export
  of a graph like this one; the output is `tests/fixtures/build/build_graph.golden.json`, and building the same
  graph in the opposite call order gives the same text.
- File arrays come from `b.files("src/**/*.prime")` (glob exists as `/std/glob`; `b.files` itself is not written yet); for `.prime` sources the compiler discovers the
  import closure itself, so arrays matter most for native glue passed through link arguments. `b.files` is not part of the graph value yet. Options are: `b.option("native_ui", true, "Build the native UI")` returns
  the value of `primec build --option native_ui=false` or the default (bool, i32 or String), lists itself in the export's
  `"options"` and in `primec build --list-options`; the runner gives every script (root, subprojects, each stage) the same
  values as program arguments, so they are not in the script cache key and reach the step keys only through the graph
  they change (TODO-5917).

## 6. The run profile

A build script has different defaults from a normal program. They are set together by one named profile, `build`, and
not by a pile of flags. **The runner chooses the profile, never the file**: a `make.prime` cannot relax its own
sandbox, and a project that needs more is granted it in its configuration, where review sees it.

| Default | Program (today) | Build script |
| --- | --- | --- |
| Entry | `/main` | A stdlib wrapper that constructs `Build`, calls the script's `build`, and hands the graph to the runner |
| Default effects | `io_out` | None; printing goes through a logging call |
| Effect ceiling | None | A set the runner grants (`file_read`, `heap_alloc`, and `build_run` to the root script); a larger declaration in user code is a diagnostic |
| Imports | Anything | An allowlist (`/std/build`, `/std/path`, `/std/file`, collections); not `/std/net`, `/std/ui` or process control |
| Optimization | `-O2` on the VM | `-O0`: the script runs once |
| Environment | `/std/os` | Only a call that records the variable as an input |
| Clock | `/std/os` `monotonicMs` | Not importable |
| Paths | Relative to the working directory | Relative to the folder of the `make.prime` |
| Task schedule | Eager or seeded | Deterministic |

The ceiling and the allowlist are checks on user code. The stdlib is trusted, and the host functions the runner binds
are what bounds it, as with the embed API.

## 7. Subprojects and libraries

- **Subprojects.** `b.subproject("examples")` runs that folder's `make.prime` under the same profile and merges its
  graph under its own namespace. Inclusion is explicit, as `add_subdirectory` is, so every target has a visible
  origin. Only the root script may call `run`. A file included twice is evaluated once; a cycle is a diagnostic.
  Landed in TODO-5916 (see section 11 for how it loads, and docs/spec/integration-and-tooling.md, Subprojects, for the
  merge rules).
- **Libraries.** Static libraries link into an executable, and `primec build` builds and links them (TODO-5930; the graph
  nodes are in section 2). The design is
  `docs/architecture/ModulesAndLibrariesPlan.md`: a library is the interface of a module as PrimeStruct text plus its unoptimized
  IR in one archive, linked at the IR level, with symbol-level hashes giving early cutoff. its leaves are TODO-5922 to
  TODO-5933.

## 8. Caching

- The compiler writes the files it read (`--emit-deps`, TODO-5914); the ledger of source units already exists.
- A step's key is its compiler settings, the content hashes of its import closure and the compiler version. An output
  that exists with an equal key is up to date.
- A glob is an input of a step too: `b.watch(id, listed)` records the directories a `/std/glob` call listed on the
  node, and the cache hashes each directory's listing (names and kinds). A directory that gains or loses an entry runs
  the step again (TODO-6009).
- The compiled `make.prime` is cached too (TODO-6014): compiling the script with the build stdlib took 2.6 s of every
  `primec build`, up to date or not. `primec build --dry-run` stores the script's VM IR as `make-script-*.cache.ir`
  beside a cache entry whose key is the compiler version, the compile arguments, the script text and the import paths,
  and whose deps are the content hashes of every file the compile read (`--emit-deps`, stdlib included). A run with a
  current entry loads the IR and runs it; the script's own globs and file reads always run. An up-to-date build of a
  one-step graph went from 2.64 s to 0.21 s; a build with no entry still compiles: 2.6 s, then 1.9 s once the IR validator's
  frame-address analysis stopped copying one bit per local at every edge, then about 1.0 s (TODO-6016: the semantic product
  memoizes the return binding of a definition and the type text of a receiver chain, and the export helpers of
  `/std/build` are methods that read their own vector fields, so they are real calls and `Graph/exportStage` is 6,300
  instructions, not 40,000).
- A function step (TODO-5919) is cached too: its key holds the compiler hash, the file, the function, the declared inputs and
  outputs and the output directory, and its entry holds the content hash of every file the compile read (the step file,
  its imports, the stdlib), of every declared input and of all outputs. A step that is up to date is not compiled. A file
  the definition reads and the script did not declare as an input is not tracked: declare the inputs.
- The cache lives in `ProjectRoot/.ps/cache/` and is not committed; `.ps/metadata.json` of the AI workflow plan is.
- This is one mechanism with the cross-invocation symbol cache of `docs/architecture/LibrarySymbolManifestLazyImports.md` (its
  Phase 5), at a different granularity; it should not become a second cache.

## 9. VM threads

The runner executes independent steps in parallel itself, in C++. VM threads (`docs/architecture/MultithreadingPrototype.md`)
matter in two places: a step that is a PrimeStruct function runs on its own thread next to the others, and the
script's own tasks work as in any program. The runner stays in C++ because it has to exist before the compiler can
build anything; rewriting it in PrimeStruct is possible later.

## 10. Slices

Leaves in the Build system lane; the VM threads lane has its own list.

| Leaf | What |
| --- | --- |
| TODO-5905 | `/std/path`, textual path functions |
| TODO-5906 | `/std/file` lists a directory and reports kind, size and modification time (also needed by "Open PrimeStruct Project") |
| TODO-5907 | glob patterns over the listing |
| TODO-5908 | `--allow-effects`, the effect ceiling for user code |
| TODO-5909 | `--allow-import`, the import allowlist |
| TODO-5910 | `--profile build` |
| TODO-5911 | `/std/build` graph values and the JSON export |
| TODO-5912 | `primec build --dry-run` |
| TODO-5913 | `primec build` runs compile steps in parallel |
| TODO-5914 | `--emit-deps` |
| TODO-5915 | incremental builds from the cache |
| TODO-5916 | subprojects |
| TODO-5917 | options |
| TODO-5918 | staged builds with `run` |
| TODO-5919 | PrimeStruct-function steps (landed) |
| TODO-5920 | PrimeScroll builds with `make.prime` (replaces `scripts/packaging/build_native_app.sh` only after parity) |
| TODO-5922 to TODO-5933 | static libraries, split in `docs/architecture/ModulesAndLibrariesPlan.md` section 16 |

## 11. Open decisions

- **In-process or separate compiler per step.** Decided by TODO-5913: a separate `primec` process per step. The
  compile pipeline keeps process-wide state (the compile arena of `primec`, the counters of the lowerer) that two
  concurrent in-process compiles would share, so parallel steps would need that state made thread-local first; a
  process per step runs in parallel today, isolates a compiler crash to one step and gives each step its own
  diagnostics. `primec build` runs `primec` itself (found through the path of the running executable); the embed
  library stays free of process spawning because the runner lives in `primec`. In-process steps can replace this once
  the pipeline is re-entrant.
- **The name of the run effect:** decided in TODO-5918: `build_run` (bit `1 << 16`), granted by the build profile to the
  root script. Subprojects (TODO-5916) run under a ceiling without it, which makes `run` there a diagnostic.
  Staging is done by running the script once per stage (`--stage <n>`) rather than suspending it: the VM has no
  coroutines, the script is deterministic, and the runner cache makes the repeat of stage 1 cheap.
- **Whether the ceiling applies to library code.** Proposed: user code only.
- **How a subproject is loaded:** decided in TODO-5916: a separate VM run per script whose exported graph the runner
  merges. A script cannot start a process, so `b.subproject` only records the folder in the export (`"subprojects"`);
  `primec build` runs each named `make.prime` as `primec build --dry-run --raw <dir>` (a level of scripts at once) under
  the options of the project minus `build_run`, and merges the exports by prefixing ids and rebasing paths. One program
  importing every script would need one entry name per file and would let a subproject's definitions collide with the
  project's; a separate run also gives each script its own compile cache entry and its own diagnostics, and makes the
  ceiling a plain option.
- **The library format** (section 7) and whether libraries merge before optimization.
- **File name:** `make.prime`, as proposed, or `build.prime`. `make` suggests GNU make's semantics, which this is not.
- **Fetching dependencies over the network** needs a lock file with hashes and the `net_io` effect; out of scope.
- **Tests and install steps** wait for `primec --test` of the AI workflow plan.
