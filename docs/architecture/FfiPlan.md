# Foreign Function Interface (C and C++): Plan

Classification: **design direction**. Nothing here is implemented yet. The phased leaves live in `docs/roadmap/todo.md` (`TODO-7619` through `TODO-7635`).

This plan builds directly on:
- the Envelope model and transform rules (`docs/spec/transforms.md`),
- the capability/effect and `[unsafe_api]` boundary (`docs/architecture/MemoryCapabilities.md`, `docs/spec/pointers-and-references.md`),
- the implemented Module & `.psa` archive system (`docs/architecture/ModulesAndLibrariesPlan.md`, `docs/spec/integration-and-tooling.md`),
- the implemented `make.prime` build graph (`docs/architecture/BuildSystemPlan.md`, `stdlib/std/build/build.prime`).

## 1. Goals and Design Principles

1. **Zero new grammar.** Foreign libraries, functions, C structs, opaque handles, and C++ classes are ordinary PrimeStruct envelopes (`[namespace]`, `[struct]`, `[handle]`, functions) carrying `[extern(...)]` and layout/contract transforms.
2. **Explicit effects and safety by default.** Every raw `[extern]` function defaults to `[unsafe_api]` and `effects(ffi)` (outside default `io_out`, blocked by `--profile build` and sandboxed `--allow-effects`). Narrowing to `[trusted]` or narrower effects is an explicit, auditable boundary.
3. **One module system.** A foreign library (raw bindings, header-imported, or a safe PrimeStruct facade over private `[extern]` calls) compiles to the **exact same `.psa` archive** owning a namespace root (`/sqlite`, `/imgui`), linked with `--library` / `b.link` / `b.linkLibrary`, with symbol-level early cutoff (`--emit-uses`).
4. **Compact generated C++ and bridges.** Reducing generated C++ code size is a priority across the compiler. Direct `optcpp`/`optexe` lowering emits direct calls and a single shared exception helper (no per-call wrapper bloat); VM/Native bridge generation is strictly reachability-pruned to symbols the program actually calls.
5. **Lean, LLVM-free core compiler.** `primec` and `primec_embed_runtime_lib` never link against Clang or LLVM. Header extraction and LLVM-IR effect analysis live in an optional standalone `primec-bindgen` tool invoked by `BuildRunner` or `primec bind`.
6. **Zero silent ABI drift.** When `header="..."` is declared, C++ lowering and bridge generation emit compile-time `static_assert` layout and signature checks against the real header.

## 2. Settled Design Decisions

| # | Decision | Choice |
|---|---|---|
| 1 | `[extern]` vs `[host]` | Keep `[host]` (embedder `Script::bind` callbacks) distinct from `[extern(...)]` (linked C/C++ libraries); share underlying IR import table mechanics. Allow `[namespace extern(...)]` for shared library/header/ABI defaults. |
| 2 | Default safety posture | Strict: raw `[extern]` is `[unsafe_api]` + `effects(ffi)` by default unless explicitly marked `[trusted]` or wrapped in a safe PrimeStruct function. |
| 3 | Narrow fixed-width scalars | Add `i8`, `i16`, `u16`, `u32` as core fixed-width scalar types, plus target-aware aliases (`c_char`, `c_short`, `c_int`, `c_uint`, `c_long`, `c_ulong`, `c_size`, `c_ssize`, `c_void`, `RawPointer<T>`, `CppError`) in `/std/ffi`. |
| 4 | VM execution of foreign calls | Generated compact C-ABI bridge `.dylib` for both C and C++ (zero new third-party dependencies, handles inline C functions and C++ uniformly, cached by `make.prime`). Optional `libffi` path may be added later if compiler-free VM C calls are needed. |
| 5 | C++ class storage & code size | Start with `layout(cpp_opaque)` (bridge-managed handles on VM/Native; direct inline stack values with zero wrapper bloat on `optcpp`/`optexe`). Keep generated C++ minimal (reachability-pruned, shared exception helper). Add inline aligned stack storage `layout(cpp)` on VM/Native as a follow-up. |
| 6 | Header extractor & effect proofs | Standalone optional `primec-bindgen` (`libclang` + optional LLVM-IR effect analyzer). Manual `[extern]` works with zero LLVM/Clang dependency. |
| 7 | Golden conformance targets | **C:** `zlib` (`crc32` + `Slice<u8>`) and `sqlite3` (opaque RAII handles, `c_str`, out-params, error codes, `layout(c)` structs). **C++:** deterministic in-repo C++20 fixture (classes, RAII, `const`/`mut`, overloads, templates, `std::span`/`std::string_view`, exceptions) plus optional real-world showcase (`glm` / `ImGui`). |

## 3. Canonical Surface Syntax

### 3.1 C Libraries (`abi="c"`)

```prime
import /std/ffi/*

[namespace extern(abi="c", lib="sqlite3", header="sqlite3.h") effects(ffi)]
sqlite {
  // Opaque handle: non-copyable by default, synthesizes Destroy() calling `close`
  [public opaque handle destroy(close)]
  Db {}

  // C-ABI struct: target C layout/padding, ABI-checked against header
  [public struct layout(c)]
  MemStat {
    [i64] current{0}
    [i64] highwater{0}
  }

  // Raw foreign function (unsafe_api by default; symbol defaults to function name)
  [public extern(symbol="sqlite3_open_v2") c_int effects(file_read, file_write, heap_alloc)]
  open_v2([c_str] filename, [RawPointer<RawPointer<Db>> mut] out_db, [c_int] flags, [c_str_opt] vfs) {}

  [public extern(symbol="sqlite3_close") c_int effects(heap_alloc)]
  close([RawPointer<Db>] db) {}

  // Audited pure foreign function
  [public extern(symbol="sqlite3_libversion_number") pure trusted c_int]
  version_number() {}
}
```

### 3.2 Checked Boundary Contracts

Boundary transforms lower C idioms directly to safe PrimeStruct types:
- **`[Slice<T> c_ptr_len]`** (optional `order="len_ptr"`, `len_type=c_int`): marshals a `Slice<T>` to a `(const T*, size_t)` or `(T*, size_t)` pair, respecting PrimeStruct borrow exclusivity (`mut` for writable buffers).
- **`[c_str]` / `[c_str_opt]` / `[c_str_owned(free=...)]`**: borrows NUL-terminated strings (rejecting embedded NULs deterministically, zero-copy when already NUL-terminated), maps `Maybe<StringView>` to nullable `const char*`, or adopts foreign-allocated strings with a named deleter.
- Implemented surface (TODO-7623): a parameter declared `[c_str]`, `[c_str_opt]`, `[c_ptr_len]`, `[c_len_ptr]`, `[c_ptr_len_int]` or `[c_len_ptr_int]` takes a `string`, `StringView`, `Maybe<StringView>` or (for the last four) `ReadSlice<u8>` / `WriteSlice<u8>` argument and the call converts it (`cStr`, `cStrOpt`, `cPtrLen`, ... in `/std/ffi`); nothing is copied, a text with a NUL byte or not followed by one stops the program. `takeCStr(raw)` copies a returned `char *` into a `String`; the named-deleter form `[c_str_owned(free=...)]` is an opaque handle (below) that a foreign function returns.
- **`[opaque handle destroy(fn)]`**: non-copyable RAII handle whose `Destroy()` calls `fn` automatically when leaving scope.
- **`[c_fn]`**: C function pointer type for callbacks: `CFn0<R>` .. `CFn3<R, A0, A1, A2>` of `/std/ffi` (docs/spec/transforms.md, C callbacks); the argument is the address of a named function, never a lambda.
- **Threading transforms**: default `serialized` on `--vm-threads` (matching `HostThreading` in `docs/guides/Embedding.md`), with opt-in `thread_safe` or `main_thread_only`.

### 3.3 C++ Libraries (`abi="cpp"`)

```prime
[namespace extern(abi="cpp", header="engine/mesh.hpp", std="c++20") effects(ffi)]
mesh {
  [public extern(cpp_type="engine::Mesh") struct layout(cpp_opaque) non_copyable]
  Mesh {
    [public extern(cpp_ctor) Result<Mesh, CppError> effects(heap_alloc)]
    from_file([StringView] path) {}

    [extern(cpp_dtor) void effects(heap_alloc)]
    Destroy() {}

    [extern(cpp_move) void effects(none)]
    Move([Reference<Mesh>] other) {}

    [public extern(cpp_method="vertex_count") pure trusted u64]
    vertexCount() {}

    [public extern(cpp_method="scale") mut void effects(none)]
    scale([f32] factor) {}

    [public extern(cpp_method="attribute<float>") Slice<f32> effects(none)]
    floatAttribute([StringView] name) {}
  }
}
```

- **On `optcpp`/`optexe`:** emits `#include "engine/mesh.hpp"` and direct calls (`mesh.scale(factor)`). Methods returning `Result<T, CppError>` route through one shared compact template helper (`ps_cpp_try`) rather than duplicating `try/catch` boilerplate at every call site; `noexcept` calls emit no `try/catch`. Zero-copy bridging for `std::string_view` ↔ `StringView` (needs the foreign byte regions of the VM, `optexe` and arm64 native heaps, TODO-7952: `VmHeapCore::registerForeign` / `releaseForeign`, `rt_foreign_resolve` on native). A `layout(cpp_opaque)` method that returns `std::string_view` / `std::span<const unsigned char>` returns a `StringView` / `ReadSlice<u8>` over the object's own bytes (symbol form `view> expr`, host functions `__pstext_foreign_view(owner, base, length)` and `__pstext_foreign_release(owner)`): a read-only foreign region held for the handle, released by the handle's destroy, and tied to the handle by the slice-loan rules (docs/spec/transforms.md, C++ classes; TODO-7951), `std::span<T>` ↔ `Slice<T>`, `std::optional<T>` ↔ `Maybe<T>`.
- **On Native & VM:** generates a single compact, reachability-pruned `*_ps_bridge.cpp` compiled once and cached by header + interface SHA-256, exporting minimal `extern "C"` thunks only for used symbols (making header-only C++ libraries like `glm` or `Eigen` work on VM and Native as well).

## 4. Integration with Modules (`.psa`) and `make.prime`

### 4.1 `.psa` Archive Extensions
1. **`manifest`**: optional `target=<triple>` (defaults to `any` for pure PrimeStruct libraries; foreign-backed libraries record their target triple and refuse cross-target links with a rebuild diagnostic) plus `foreign_libs` / header metadata.
2. **`foreign` section (optional)**: serialized `IrForeignImport` descriptors, link flags, C++ header/std requirements, and bridge specs. `IrLinker` merges foreign imports by `(abi, symbol, signature)` (matching `host_imports`) and rejects conflicting signatures deterministically.
3. **`[imported]` vs `[extern]` in `interface`**: `[imported(lib)]` remains compiler-generated for PrimeStruct-IR-backed functions in `code`; `[extern(...)]` is allowed in `interface` for direct zero-wrapper foreign exports. Hybrid libraries can mix both freely.
4. **Embedding sandbox (`primec_embed`)**: `ScriptEngine::addLibrary` rejects `.psa` archives carrying a `foreign` section by default unless the C++ host explicitly opts in, preserving the zero-`dlopen` guarantee in `docs/guides/Embedding.md`.

### 4.2 `make.prime` (`stdlib/std/build/build.prime`) Coherence
Follows the exact `Compiler` value-snapshot pattern (`[Foreign mut] ...` → `b.foreignLibrary(name, settings)` emitting `id: "lib:<name>"`, `output: "<name>.psa"`):

```prime
import /std/build/*

[return<Graph> effects(heap_alloc)]
build([Build mut] b) {
  [Foreign mut] sqlite{b.foreignC("sqlite3.h")}
  sqlite.linkLib("sqlite3")
  sqlite.prefixStrip("sqlite3_")
  sqlite.handle("sqlite3", "sqlite3_close")
  sqlite.pure("libversion_number")

  b.foreignLibrary("sqlite_raw", sqlite)
  b.library("db", lib, "src/db.prime")
  b.linkLibrary("db", "sqlite_raw")

  [Compiler mut] cc{b.compiler()}
  cc.emit("optexe")
  b.executable("app", cc, "src/main.prime")
  b.link("app", "db")
  return(b.graph())
}
```

- `b.link`, `b.linkLibrary`, `b.watch("lib:<name>", ...)`, `b.subproject(...)`, `BuildStepScheduler`, and `BuildLibraryCutoff` (`--emit-uses`) all work without new edge kinds.
- Transitive foreign link requirements propagate automatically from linked `.psa` archives during final linking.
- `make.prime` remains pure data construction under `--profile build` (no process spawning; exact `--dry-run`). Transitive `#include` headers are recorded into `cacheFile + ".deps"` by `BuildRunner`.

## 5. Static Effect Inference & Verification (LLVM IR)

We do **not** compile C/C++ into PrimeStruct IR (PSIR). Instead, when C/C++ source files are supplied in `Foreign` (`sources(...)`) and `inferEffects(true)` or `verifyEffects(true)` is enabled, `primec-bindgen` runs a static effect pass over Clang-emitted LLVM IR:

| LLVM IR / C++ leaf | PrimeStruct effect |
|---|---|
| `malloc`, `calloc`, `realloc`, `free`, `operator new`/`delete` | `heap_alloc` |
| `open`, `fopen`, `read`, `stat` | `file_read` |
| `write`, `fwrite` (non-stdio), `unlink`, `rename`, `mkdir` | `file_write` |
| `printf`, `puts`, `fwrite` to stdout/stderr | `io_out` / `io_err` |
| `socket`, `connect`, `send`, `recv`, `getaddrinfo` | `net_io` |
| Non-constant global stores / `volatile` | `global_write` |
| Unresolved indirect calls, unknown virtual dispatch, inline `asm`, opaque `.dylib` calls | `ffi` (sound fallback) |
| LLVM `memory(none)` / `constexpr` / `[[gnu::const]]` with no leaf effects | `effects(none)` / `[pure]` |

- **Inference mode:** emits the proven minimal effect set into the generated `.psa` interface.
- **Verification mode:** fails the build if a user policy claims narrower effects (e.g., `pure`) than the transitive C/C++ call graph actually performs.
- **Orthogonality:** effect proofs establish capability bounds (no hidden allocations, file I/O, or network I/O), not C memory safety; `[unsafe_api]` vs `[trusted]` remains independent.

## 6. Phased Delivery Slices

| Phase | TODOs | Scope |
|---|---|---|
| **Phase 1: Canonical C FFI Core** | `TODO-7619`, `TODO-7631`, `TODO-7620`..`TODO-7622`, `TODO-7632` | Core `i8`/`i16`/`u16`/`u32`; `RawPointer<T>` + `/std/ffi`; `[extern]` + `effects(ffi)` + `[unsafe_api]`/`[trusted]`; `[struct layout(c)]` + `static_assert` ABI checks; `IrForeignImport`/`CallForeign` + `IrLinker` + compact `optcpp`; `arm64` native `CallForeign`. |
| **Phase 2: Boundary Contracts & VM** | `TODO-7623`, `TODO-7633`, `TODO-7624`, `TODO-7625` | `c_str*` + `Slice<T> c_ptr_len`; `[opaque handle destroy(...)]` RAII; non-capturing `[c_fn]` callbacks; compact reachability-pruned C-ABI VM bridge `.dylib` + foreign threading transforms + `primec_embed` opt-in guard. |
| **Phase 3: `.psa` Modules, `make.prime` & `primec-bindgen`** | `TODO-7626`..`TODO-7628` | `.psa` `foreign` section + `target=<triple>` + transitive link propagation; `std/build` `[Foreign]` + `b.foreignLibrary` + `.deps`/early-cutoff; optional `libclang`-based `primec-bindgen` + `zlib`/`sqlite3` golden tests. |
| **Phase 4: C++ Interop & LLVM-IR Effect Proofs** | `TODO-7629`, `TODO-7634`, `TODO-7630`, `TODO-7635` | `primec` `abi="cpp"` core (`layout(cpp_opaque)`, lifecycle hooks, `const`/`mut`, compact `ps_cpp_try` → `Result<T, CppError>`, `std::` views) on `optcpp`/`optexe`; VM/Native C++ bridge + `primec-bindgen` C++ extraction; opt-in LLVM-IR static effect inference/verification; inline `layout(cpp)` stack storage on VM/Native. |
