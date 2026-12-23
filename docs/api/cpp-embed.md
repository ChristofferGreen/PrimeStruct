# C++ Embedding API (`primec::embed`)

[← API Reference Index](README.md)

Public C++ embedding surface parsed from `runtime/embed/include/primec/embed/ScriptEngine.h` and `Script.h`.

| Symbol | Kind | Summary |
| --- | --- | --- |
| `primec::embed::ScriptEngine` | `class` |  |
| `primec::embed::HostType` | `enum class` | Primitive types that can cross the host boundary. |
| `primec::embed::HostThreading` | `enum class` | How a host function takes part in a run that puts tasks on threads (`--vm-threads`, docs/spec/vm-design.md, Tasks on threads). `Serialized` (the default): never entered by two threads at once, behind one lock shared with prints and file operations, so a call that blocks blocks every task's host calls. `Reentrant`: runs without the lock, may be entered by several threads at once and a call that blocks blocks only its own task; the callable must be thread safe. `MainThreadOnly`: runs on the thread that started the run (the native UI) and faults with `<name> called off the main thread` when a spawned task calls it. A run without threads ignores it. |
| `primec::embed::HostText` | `struct` | Owned text across the host boundary (a `String` in the script). A host function takes it as a `HostTextView` (the bytes, valid during the call) and returns it as a `HostText`, which the VM copies into a string-heap block the script owns. |
| `primec::embed::HostTextView` | `struct` |  |
| `primec::embed::HostBindings` | `class` | Host functions a script may call, keyed by name. Signatures are deduced from the C++ callable (int32_t, int64_t, uint64_t, float, double, bool; void or one of those as the result) and must match what the script declares. |
| `primec::embed::ExportSignature` | `struct` | Signature of a function a script exports to the host (see ScriptEngine::exportFunction / Script::call). |
| `primec::embed::CallResult` | `struct` | Result of `Script::call`. Failures (unknown function, signature mismatch, missing host binding, VM error) are data, never exceptions. |
| `primec::embed::ScriptResult` | `struct` | Outcome of compiling or running a script. Failures are reported as data: the embed API never exits the process or writes to stdout/stderr itself. |
| `primec::embed::RunOptions` | `struct` | Where a run's output goes and how it is stopped (Script::run). |
| `primec::embed::LibraryReference` | `struct` | A library a script was linked with (ScriptEngine::addLibrary): the library's name and the hash of its interface at the time the script was compiled. |
| `primec::embed::Script` | `class` | A compiled script. Cheap to copy (shares the compiled module); `run` may be called repeatedly without recompiling. |

## `primec::embed::ScriptEngine`

```cpp
class ScriptEngine
```

| Public Member | Summary |
| --- | --- |
| `void addImportPath(std::string path)` | Adds a directory searched for `import` resolution. The bundled stdlib is located automatically. |
| `void setEntryPath(std::string entryPath)` |  |
| `void setStdlibPath(std::string path)` | Directory holding the PrimeStruct stdlib (the folder containing `std/`). When unset the engine tries $PRIMESTRUCT_STDLIB, then the installed copy (<prefix>/share/primestruct/stdlib), then the source tree it was built from. |
| `void setAllowEffects(std::vector<std::string> effects)` | Holds the script's own code (not the stdlib) to this list of effects, as `primec --allow-effects` does: a definition outside it is a compile diagnostic. Unset (the default): no ceiling. |
| `void addLibrary(std::string path)` | Makes the library archive at `path` (`primec --emit=lib`) available to the scripts this engine compiles: a script writes `import</root>` for a root the archive owns and the compile links the archive's code in, in this process (no `dlopen`, no program is started). The host decides which code a script reaches, as it does with `setAllowEffects`; a script never names a file. An archive that cannot be read, or that another compiler build wrote, is a diagnostic of each script that is compiled. A script that does not import a library compiles as it does without any. |
| `void allowForeignCode(std::vector<std::string> linkArgs = {})` | Lets the scripts of this engine, and the library archives they link, call C functions (`[extern]` declarations). The default is no: a library archive or script that calls foreign code is a compile diagnostic, because that code runs with the host's full rights, outside the VM's effect checks. `linkArgs` are the arguments of the C++ compile that builds the bridge the VM calls C through (VmForeignBridge.h): the libraries, sources and include paths of the C functions, as `--link-arg` gives them to primec. The host chooses this, never a script. |
| `void exportFunction(std::string name, std::vector<HostType> parameters, HostType returnType)` | Declares a script function the host will call with Script::call. Compile generates one entry per export, so each export adds compile time. The function must exist in the script with exactly this signature (primitive types only). |
| `template <class Signature> void exportFunction(std::string name)` |  |
| `template <class F> void bind(std::string name, F callable)` | Host functions applied to every script this engine compiles (a script can still add or override bindings with `Script::bind`). |
| `bool setHostThreading(const std::string &name, HostThreading threading)` | Registers how an already bound host function runs when tasks run on threads (HostThreading in Script.h); false when nothing is bound under that name. A later `bind` of the same name resets it. |
| `Script compileFile(const std::string &path)` |  |
| `Script compileSource(const std::string &name, const std::string &text)` | Compiles in-memory text. `name` is used in diagnostics and as the base for relative imports. |

Source: [`runtime/embed/include/primec/embed/ScriptEngine.h:11`](../../runtime/embed/include/primec/embed/ScriptEngine.h#L11)

## `primec::embed::HostType`

```cpp
enum class HostType : uint8_t
```

Primitive types that can cross the host boundary.

| Enumerator |
| --- |
| `Void` |
| `I32` |
| `I64` |
| `U64` |
| `F32` |
| `F64` |
| `Bool` |
| `String` |
| `U8` |
| `Text` |

Source: [`runtime/embed/include/primec/embed/Script.h:18`](../../runtime/embed/include/primec/embed/Script.h#L18)

## `primec::embed::HostThreading`

```cpp
enum class HostThreading : uint8_t
```

How a host function takes part in a run that puts tasks on threads (`--vm-threads`, docs/spec/vm-design.md, Tasks on threads). `Serialized` (the default): never entered by two threads at once, behind one lock shared with prints and file operations, so a call that blocks blocks every task's host calls. `Reentrant`: runs without the lock, may be entered by several threads at once and a call that blocks blocks only its own task; the callable must be thread safe. `MainThreadOnly`: runs on the thread that started the run (the native UI) and faults with `<name> called off the main thread` when a spawned task calls it. A run without threads ignores it.

| Enumerator |
| --- |
| `Serialized` |
| `Reentrant` |
| `MainThreadOnly` |

Source: [`runtime/embed/include/primec/embed/Script.h:26`](../../runtime/embed/include/primec/embed/Script.h#L26)

## `primec::embed::HostText`

```cpp
struct HostText
```

Owned text across the host boundary (a `String` in the script). A host function takes it as a `HostTextView` (the bytes, valid during the call) and returns it as a `HostText`, which the VM copies into a string-heap block the script owns.

Source: [`runtime/embed/include/primec/embed/Script.h:49`](../../runtime/embed/include/primec/embed/Script.h#L49)

## `primec::embed::HostTextView`

```cpp
struct HostTextView
```

| Public Member | Summary |
| --- | --- |
| `operator std::string_view()` |  |

Source: [`runtime/embed/include/primec/embed/Script.h:57`](../../runtime/embed/include/primec/embed/Script.h#L57)

## `primec::embed::HostBindings`

```cpp
class HostBindings
```

Host functions a script may call, keyed by name. Signatures are deduced from the C++ callable (int32_t, int64_t, uint64_t, float, double, bool; void or one of those as the result) and must match what the script declares.

Source: [`runtime/embed/include/primec/embed/Script.h:142`](../../runtime/embed/include/primec/embed/Script.h#L142)

## `primec::embed::ExportSignature`

```cpp
struct ExportSignature
```

Signature of a function a script exports to the host (see ScriptEngine::exportFunction / Script::call).

Source: [`runtime/embed/include/primec/embed/Script.h:219`](../../runtime/embed/include/primec/embed/Script.h#L219)

## `primec::embed::CallResult`

```cpp
struct CallResult
```

Result of `Script::call`. Failures (unknown function, signature mismatch, missing host binding, VM error) are data, never exceptions.

Source: [`runtime/embed/include/primec/embed/Script.h:226`](../../runtime/embed/include/primec/embed/Script.h#L226)

## `primec::embed::ScriptResult`

```cpp
struct ScriptResult
```

Outcome of compiling or running a script. Failures are reported as data: the embed API never exits the process or writes to stdout/stderr itself.

Source: [`runtime/embed/include/primec/embed/Script.h:238`](../../runtime/embed/include/primec/embed/Script.h#L238)

## `primec::embed::RunOptions`

```cpp
struct RunOptions
```

Where a run's output goes and how it is stopped (Script::run).

Source: [`runtime/embed/include/primec/embed/Script.h:247`](../../runtime/embed/include/primec/embed/Script.h#L247)

## `primec::embed::LibraryReference`

```cpp
struct LibraryReference
```

A library a script was linked with (ScriptEngine::addLibrary): the library's name and the hash of its interface at the time the script was compiled.

Source: [`runtime/embed/include/primec/embed/Script.h:270`](../../runtime/embed/include/primec/embed/Script.h#L270)

## `primec::embed::Script`

```cpp
class Script
```

A compiled script. Cheap to copy (shares the compiled module); `run` may be called repeatedly without recompiling.

| Public Member | Summary |
| --- | --- |
| `bool valid()` | False when compilation failed; `diagnostics()` then says why. |
| `const std::string &diagnostics()` |  |
| `const std::vector<std::string> &sourceFiles()` | The source files the compile of the entry read (the script, its imports and the stdlib files it included): absolute, sorted, without duplicates. Empty for a script loaded from bytecode. |
| `const std::vector<LibraryReference> &libraries()` | The libraries whose interface the script imported, sorted by name: the code of each is merged into the compiled module, so the script runs without the archives. `saveBytecode` records them and `loadBytecode` reads them back. |
| `ScriptResult run(const std::vector<std::string> &args = {})` | Runs the entry definition. `args` become the script's argv after the leading program name. |
| `ScriptResult run(const std::vector<std::string> &args, const RunOptions &options)` | The same with the output captured and/or the run cancellable. |
| `std::vector<std::string> exportedFunctions()` | Exports available for `call`, rendered like "scale(i32, f64) -> f64". |
| `template <class F> void bind(std::string name, F callable)` | Registers a host function for this script (replacing any earlier binding of the same name). Every host function the script declares must be bound with a matching signature before `run`; otherwise `run` fails with a diagnostic and executes nothing. |
| `bool setHostThreading(const std::string &name, HostThreading threading)` | Registers how an already bound host function runs when tasks run on threads (HostThreading above); false when `name` is not bound. |
| `const HostBindings &hostBindings()` |  |
| `void allowForeignCode(std::vector<std::string> linkArgs = {})` | Lets this script run foreign (C) functions its module calls (ScriptEngine::allowForeignCode does this for the scripts an engine compiles); a script loaded from bytecode never may unless the host says so here. A script that calls foreign code and is not allowed to is an error of the run. |
| `std::vector<std::string> requiredHostFunctions()` | Names the host functions this script declares, with their signatures rendered like "host_add(i32, i32) -> i32". |
| `bool checkHostBindings(std::string &error)` | Checks that every required host function is bound with a matching signature. `run` performs the same check. |
| `bool saveBytecode(std::vector<uint8_t> &out, std::string &error)` | Serializes the compiled module to portable bytecode. Returns false with `error` set when the script is not valid. A script linked with libraries is saved with their names and interface hashes beside the code (`libraries()`). Ship the bytes to a host that links only the runtime-only library (for example iOS, where in-process code generation is unavailable) and load them with `loadBytecode`. |
| `static Script loadBytecode(const std::vector<uint8_t> &bytes, const std::string &name = "script")` | Loads bytecode produced by `saveBytecode`. The module is validated for the VM; corrupt, truncated, or incompatible bytes yield an invalid Script whose `diagnostics()` explains why. |

Source: [`runtime/embed/include/primec/embed/Script.h:277`](../../runtime/embed/include/primec/embed/Script.h#L277)
