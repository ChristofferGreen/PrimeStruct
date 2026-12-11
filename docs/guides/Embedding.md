# Embedding PrimeStruct in a C++ host

Two libraries, one API (`primec/embed/Script.h`):

| Library | Contains | Use when |
| --- | --- | --- |
| `primec_embed_lib` | full compiler + VM (`ScriptEngine`, `Script`) | desktop/server hosts that compile source at run time |
| `primec_embed_runtime_lib` | VM + IR (de)serialization/validation only (`Script`) | hosts that run precompiled bytecode, notably iOS (no JIT, no on-device compiler) |

The runtime-only test binary is ~435 KB (release, unstripped) and contains no
parser, semantics, or lowerer symbols.

## Using it from CMake

```sh
cmake --install build-release --prefix /opt/primestruct
cmake -S examples/embed -B build -DCMAKE_PREFIX_PATH=/opt/primestruct
```

```cmake
find_package(PrimeStruct REQUIRED)
target_link_libraries(host PRIVATE PrimeStruct::embed)          # compile + run
target_link_libraries(host PRIVATE PrimeStruct::embed_runtime)  # bytecode only
```

The install carries the stdlib at `<prefix>/share/primestruct/stdlib`. The engine
finds it via `ScriptEngine::setStdlibPath`, then `$PRIMESTRUCT_STDLIB`, then the
prefix baked in at configure time, then the source tree it was built from. If
you relocate the install, call `setStdlibPath` or set the environment variable.
`examples/embed/` has a full-compile host (`embed_example`) and a runtime-only
host (`embed_bytecode_runner`, ~200 KB); CTest `PrimeStruct_embed_install_package`
installs, builds and runs both against the installed package.

## Compile and run

```cpp
#include "primec/embed/ScriptEngine.h"

primec::embed::ScriptEngine engine;
auto script = engine.compileSource("/hello.prime", R"(
[return<int>]
main() {
  return(7i32)
}
)");
if (!script.valid()) { /* script.diagnostics() */ }
auto result = script.run();   // result.ok, result.exitCode == 7
```

Errors are returned as data (`ScriptResult::diagnostics`); the API never exits
the process or writes to stdout/stderr.

To capture what a script prints, or to stop one that does not end, pass
`RunOptions`:

```cpp
std::atomic<bool> stop{false};
primec::embed::RunOptions options;
options.output = [&](int fd, std::string_view chunk) { /* fd 1 = stdout, 2 = stderr */ };
options.cancel = &stop;                  // set it to true from another thread to stop the run
auto result = script.run({}, options);   // stopped: !result.ok, "VM error: execution stopped"
```

The output callback runs on the thread that runs the script. A run with a cancel
flag uses the plain interpreter, which polls the flag every 1024 steps; without a
flag the run takes the fast kernel and cannot be stopped.

## Using a precompiled library

A library archive built by `primec --emit=lib` (or by the host's own compiler) can be linked into the scripts an
engine compiles. The host adds the archive; the script names the library's root:

```cpp
primec::embed::ScriptEngine engine;
engine.addLibrary("/path/to/ui.psa");
auto script = engine.compileSource("/main.prime", R"(
import</ui>
import /ui/*

[return<int>]
main() {
  return(add(40i32, 2i32))
}
)");
```

The link runs in this process: no program is started and nothing is loaded with `dlopen`. The host decides which code a
script can reach, as it does with `setAllowEffects`; a script never names a file. An archive that is missing, damaged
or written by another compiler build is a diagnostic of the compile (`library was built by another compiler build`).
The compiler build id is a hash of the compiler sources (docs/spec/integration-and-tooling.md, Library Archive), so a
host and a `primec` built from one source tree agree on which archives they load. A script that imports no library
compiles as it does without one; an engine with no library pays nothing.

## Calling script functions from the host

Declare the functions the host will call, then call them by name:

```cpp
engine.exportFunction<double(int32_t, double)>("scale");
engine.exportFunction<int32_t(int32_t, int32_t)>("add");
auto script = engine.compileSource("/lib.prime", source);

auto r = script.call<double>("scale", 3, 2.5);   // r.ok, r.value == 7.5, r.diagnostics
auto s = script.call<int32_t>("add", 40, 2);
```

Types are `int32_t`, `int64_t`, `uint64_t`, `float`, `double`, `bool` (and `void`
results). A mismatch with the declaration, an unknown name, or a missing host
binding is an error value in `CallResult`, never undefined behavior. Each export
compiles its own entry (a generated wrapper that fetches arguments and reports
the result through reserved `__psarg_*` / `__psret_*` host functions), so exports
add compile time but calls are plain VM runs. A script with exports may omit
`main`. `saveBytecode` then writes a `PSBN` bundle (all modules plus signatures)
that `loadBytecode` restores in the runtime-only library, which can `call` the
exports without a compiler. `Script::call` is safe to use from several threads
on one `Script`.

Text crosses the boundary as the stdlib `String` (`import /std/text/*`). An exported
function declares `[String]` parameters and a `String` result, while the C++ side
stays as it was: arguments (`std::string_view`, `std::string`, `const char *`) are
copied into the call and `call<std::string>` returns the result. The generated
wrapper fetches each text argument through the reserved `__psarg_text` host
function, which gives the script a fresh `String` block, and reports a text result
through `__psret_text`. A `[String]` parameter is a borrow of the caller's value;
declare it `[String copy]` when the function returns it or keeps it. Inside the
script the argument is an ordinary `String`: `text.count()`, `text.byteAt(i)`,
`equalsText`, and forwarding to host functions all work. Empty, UTF-8 and large
text are fine. Text crosses NUL-terminated, like a C string, so a NUL byte ends it.
The compiled module is shared and never copied per call, and the script's `String`s
free their blocks when they go out of scope.

## Calling the host from a script

Bind C++ callables by name; signatures come from the callable's primitive
parameter types (`int32_t`, `int64_t`, `uint64_t`, `float`, `double`, `bool`,
strings; `void`, one of those, or `std::string`/`std::string_view`/`HostText` as the result):

```cpp
script.bind("host_add", [](int32_t a, int32_t b) { return a + b; });
engine.bind("log_value", [](int32_t v) { /* ... */ });   // applies to every compiled script
```

A script run with tasks on threads (`--vm-threads`) calls host functions one at a time by default. An embedder
whose function is thread safe and may block (a socket `recv`) registers it with
`script.setHostThreading("name", primec::embed::HostThreading::Reentrant)`, so a blocked call blocks only its own
task; `HostThreading::MainThreadOnly` (a UI call) makes the call fault with `<name> called off the main thread`
when a spawned task makes it. A run without threads ignores the setting.

A threaded run can write the order of its synchronization events (`RunOptions::syncRecord`, with `threads`), and a
later run on the deterministic scheduler can follow that file (`RunOptions::syncReplay`, without `threads`), so the
script prints what the threaded run printed when its output is ordered by locks, channels and atomics. The file is
refused with a diagnostic for another script. Host calls are not recorded; see docs/spec/vm-design.md,
Synchronization record and replay.

Scripts declare the host functions they call with `[host]` definitions (see
"Host functions (embedding)" in `docs/spec/host-and-core-library.md`):

```prime
[host return<int>]
host_add([i32] a, [i32] b) {
}
```

These lower to the `CallHost` IR opcode and the module's host import table. `Script::requiredHostFunctions()` lists what a script needs
and `checkHostBindings()` reports anything missing or mismatched; `run()` checks
the bound signatures first and returns a diagnostic without executing anything
on a mismatch, while a missing binding fails only when the script calls it
(`unbound host function: <name> <signature>`), so a host function the run never
reaches needs no binding.
Host functions that throw are reported as errors. Only the VM and `--emit=ir`
bytecode support host calls (native/C++/wasm/GLSL emission rejects them); VM
debug sessions and `primevm` have no bindings. Offline bytecode that declares
host functions loads in the runtime-only library, which then needs the same
`bind` calls before `run`.

### Text that the script owns

A script's owned text is the stdlib `String` (`import /std/text/*`, docs/spec/strings-and-views.md). A `[host]`
definition may name `String` as a parameter or result type:

```prime
import /std/text/*

[host return<String>]
host_greet([String] name) {
}
```

On the C++ side a `String` parameter is a `primec::embed::HostTextView` (a `std::string_view` over the
NUL-terminated bytes, valid during the call, with no copy) and a `String` result is a `primec::embed::HostText`
(a `std::string`), which the VM copies into a fresh block of the script's string heap; the script owns it and
frees it like any `String`. Empty text crosses as no block at all.

```cpp
script.bind("host_greet", [](primec::embed::HostTextView name) {
  return primec::embed::HostText("hello " + std::string(name.value));
});
```

A host function whose C++ callable returns `std::string`, `std::string_view` or `const char *` returns a `String`
too (declare it `[host return<String>]`; `[host return<string>]` is rejected). The `std::string`/`std::string_view`
parameter forms carry a static `string` (a literal or other module text) and nothing built at run time; take
`HostTextView` for a `String` parameter.

## Precompiled bytecode

```cpp
std::vector<uint8_t> bytes; std::string error;
script.saveBytecode(bytes, error);                       // full library
auto loaded = primec::embed::Script::loadBytecode(bytes); // runtime-only OK
```

Offline from the command line: `primec --emit=ir main.prime -o main.psir`
writes the same serialized module; `Script::loadBytecode` loads it. A `.psir` file is VM bytecode: `--emit=ir`
lowers the program for the VM target (struct, `String` and collection calls are real calls, and tasks run on the
VM's scheduler), the target every consumer of the file loads it for.

Loaded modules are validated for the VM target; corrupt, truncated, or
wrong-version bytes produce an invalid `Script` with a diagnostic.

A script linked with libraries (`addLibrary`, above) carries their code in its module, so its bytecode runs without the
archives and without the host that compiled it. `Script::libraries()` names the libraries the script imported, each with
the hash of its interface at compile time; `saveBytecode` writes them beside the code (a `PSBN` bundle of version 2)
and `loadBytecode` reads them back. A script that imports no library is saved as before, byte for byte.

The records are information only. `loadBytecode` is static and holds no library, so it checks nothing against them: the
bytecode is self-contained, a library archive that changed afterwards has no effect on a script compiled before it, and a
host that wants to know whether its scripts are older than an archive compares `Script::libraries()` with the archive
itself. A check at load (for example `ScriptEngine::loadBytecode`, which would compare the records with the libraries
given to `addLibrary`) comes when a host asks for it.

## Bytecode compatibility

Bytecode is the serialized `IrModule` (magic `RISP`, then a format version).
Ship bytecode and runtime built from the same IR version; a version mismatch is
rejected at load. `tests/unit/embed/embed_fixture_bytecode.h` pins the current
format and the full-library test fails when it drifts.

## iOS

iOS forbids generating executable code in-process and spawning processes, and
discourages heavy on-device compilation. The embedding libraries are built for
that: the VM is a plain interpreter (no JIT, no executable memory), and process
spawning is compiled out (`PRIMESTRUCT_EMBED_NO_PROCESS`, automatically on for iOS;
archive import roots then report that they need process spawning, so extract
archives and pass directories). Recommended shape:

1. **Compile offline** on a desktop: `primec --emit=ir main.prime -o main.psir`
   (or `ScriptEngine` + `Script::saveBytecode` with exports for a `PSBN` bundle).
2. **Ship the bytes** in the app bundle.
3. **Link only `PrimeStructEmbedRuntime.xcframework`** (VM + bytecode loader, ~200 KB
   of code), `Script::loadBytecode`, `bind` the host functions the script
   declares, and `run`/`call`.

Compiling scripts on the device is possible with `PrimeStructEmbed.xcframework`,
which adds the compiler; add the `stdlib` folder to the app bundle as a folder
reference and call `ScriptEngine::setStdlibPath(<bundle path>/stdlib)`.

Build: on macOS with Xcode 15+ run `scripts/packaging/build_ios_embed.sh` (deployment target
15.0 by default; builds device and simulator slices, combines the static
libraries with `libtool`, and creates both XCFrameworks under `build-ios/`).
Equivalent manual configure for one slice:

```sh
cmake -S . -B build-ios-device -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
      -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
      -DPRIMESTRUCT_EMBED_ONLY=ON -DPRIMESTRUCT_EMBED_NO_PROCESS=ON
cmake --build build-ios-device --target primec_embed_runtime_lib primec_embed_lib
```

`PRIMESTRUCT_EMBED_ONLY` skips `primec`/`primevm` and the tests. Link the host with
`-lc++`. Apple's App Review Guidelines (section 2.5.2) restrict downloading code that
changes an app's features, so check them before loading scripts from the network.

What is verified where: the Linux build with `PRIMESTRUCT_EMBED_NO_PROCESS=ON` and
`PRIMESTRUCT_EMBED_ONLY=ON` is checked by `scripts/checks/check_embed_no_process.sh` (builds,
runs the embed test suites, and scans the libraries for `posix_spawn`, `fork`,
`exec*`, `system`, `popen`, `waitpid`, `mprotect`, `dlopen`). The iOS cross-compile
and XCFramework packaging themselves have not been run in this repository's CI
(it has no macOS runner): run `scripts/packaging/build_ios_embed.sh` on a Mac and report any
toolchain errors.

## Lifetime and threading

- The embed API compiles and runs using the system allocator, so compiled `Script`s own
  ordinary heap memory and can outlive the engine that produced them (or be copied,
  moved, and run on another thread). Repeated compiles, failed compiles, `run`, and `call`
  do not grow memory (`primestruct.embed.lifetime` checks resident-set growth over
  thousands of iterations).
- A compiled `Script` shares its immutable modules between copies. `run`,
  `call`, `requiredHostFunctions`, `checkHostBindings`, and `saveBytecode` are
  safe to call concurrently on one `Script`. `bind` mutates that `Script`'s own
  binding table and must not run concurrently with its other methods; bind before
  sharing, or give each thread its own copy.
- Independent `ScriptEngine`s may compile on different threads at once, and a
  compile yields the same bytecode no matter what was compiled before or
  alongside it. One `ScriptEngine` is not safe to mutate (`addImportPath`,
  `exportFunction`, `bind`) while another thread compiles with it.
- Host callbacks run on the thread that called `run`/`call`; the engine adds no
  locking around them.
- ThreadSanitizer smoke: configure with `-DPRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE=ON`
  and run `PrimeStruct_embed_tsan_smoke` (two engines compiling and running
  concurrently, one script shared by several threads); it is clean.

## Tests

Suites live in `tests/unit/embed/`: `script_engine`, `diagnostics`, `exports`, `bytecode`
(round trip, determinism, truncation/corruption fuzzing), `threads`, `lifetime`, `no_process`, `host_calls` (hand-built IR, VM
and binding API), `host_language` (`[host]` source declarations, backend rejection, offline bytecode), and
`runtime_only` (a separate binary linking only `primec_embed_runtime_lib`). The
fixture programs are in `embed_fixture_programs.h`; their pinned bytecode is
regenerated with
`PRIMESTRUCT_EMBED_REGEN_FIXTURES=<repo>/tests/unit/embed/embed_fixture_bytecode.h
build-release/PrimeStruct_embed_tests --test-case="*regenerates*"`.

`loadBytecode` is hardened against corrupt input (counts are bounded by the
remaining bytes, found by the corruption fuzzing), but it validates structure,
not behavior: do not run bytecode from an untrusted source.
