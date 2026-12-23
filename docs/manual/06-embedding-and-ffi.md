# 6. Embedding & Foreign Interop

[← 5. Standard Library Reference](05-standard-library.md) · [Documentation Hub](../README.md)

---

PrimeStruct supports clean native interoperability in **both directions**:

1. **Embedding PrimeStruct inside a C++ host application** (desktop, server, game engine, or iOS app without JIT).
2. **Calling C and C++ libraries from PrimeStruct** using `/std/ffi`, `[extern(...)]` declarations, and automatic header binding generation (`primec bind`).

---

## Part A — Embedding PrimeStruct in C++ Hosts

PrimeStruct installs two CMake library targets behind a single header (`primec/embed/Script.h` and `primec/embed/ScriptEngine.h`), neither of which ever calls `std::exit` or writes uncaptured output to `stdout`/`stderr`:

| CMake Target | Underlying Library | Contents | Typical Host |
| --- | --- | --- | --- |
| `PrimeStruct::embed` | `primec_embed_lib` | Full compiler front end + IR optimizer + VM (`ScriptEngine` & `Script`) | Desktop tools, servers, live-reloading hosts that compile `.prime` source at run time |
| `PrimeStruct::embed_runtime` | `primec_embed_runtime_lib` | Bytecode deserializer + IR validator + VM only (`Script`, ~200–435 KB) | Mobile (iOS/iPadOS), consoles, or sandboxed hosts running precompiled `.psir` modules without JIT or compiler symbols |

### A.1 CMake Integration

Install PrimeStruct to a prefix and link the desired target in your host `CMakeLists.txt`:

```bash
cmake --install build-release --prefix /opt/primestruct
```

```cmake
find_package(PrimeStruct REQUIRED)

# Option 1: Full source compilation + VM execution
target_link_libraries(my_host PRIVATE PrimeStruct::embed)

# Option 2: Lightweight precompiled bytecode (.psir) runner only
target_link_libraries(my_ios_host PRIVATE PrimeStruct::embed_runtime)
```

For cross-compiling to iOS or strict sandbox environments where `posix_spawn`/`waitpid` are forbidden, configure PrimeStruct with:

```bash
cmake -S . -B build-ios -DCMAKE_SYSTEM_NAME=iOS \
  -DPRIMESTRUCT_EMBED_ONLY=ON \
  -DPRIMESTRUCT_EMBED_NO_PROCESS=ON
```

*(Both flags automatically default to `ON` when `CMAKE_SYSTEM_NAME` is `iOS`.)*

### A.2 Compiling and Running Source In-Process

```cpp
#include "primec/embed/ScriptEngine.h"

#include <atomic>
#include <iostream>

int main() {
  primec::embed::ScriptEngine engine;

  auto script = engine.compileSource("/plugin.prime", R"(
    [int effects(none)]
    compute_bonus([int] level) {
      return(level * 15 + 10)
    }

    [int]
    main() {
      print_line("Plugin initialized")
      return(compute_bonus(4))
    }
  )");

  if (!script.valid()) {
    for (const auto &diag : script.diagnostics()) {
      std::cerr << diag.message << "\n";
    }
    return 1;
  }

  std::atomic<bool> cancelFlag{false};
  primec::embed::RunOptions options;
  options.cancel = &cancelFlag;
  options.output = [](int fd, std::string_view chunk) {
    if (fd == 1) {
      std::cout << chunk;
    } else {
      std::cerr << chunk;
    }
  };

  auto result = script.run(options);
  if (!result.ok) {
    return 1;
  }
  std::cout << "Exit value: " << result.exitCode << "\n"; // 70
  return 0;
}
```

### A.3 Ahead-of-Time Bytecode (`.psir`) Workflow

For `PrimeStruct::embed_runtime` hosts, precompile scripts during your asset build step using `primec --emit=ir`:

```bash
primec --emit=ir scripts/gameplay.prime -o assets/gameplay.psir
```

At runtime, load and validate the `.psir` module directly into `primec::embed::Script` without shipping the parser, type checker, or IR lowerer. For full host-callback registration and multi-entry call APIs, see [`docs/guides/Embedding.md`](../guides/Embedding.md).

---

## Part B — Calling C and C++ from PrimeStruct (`/std/ffi`)

### B.1 Foreign Declarations and C Types

Import `/std/ffi/*` for LP64 C type aliases (`c_char`, `c_short`, `c_int`, `c_uint`, `c_long`, `c_ulong`, `c_size`, `c_ssize`, `c_void`) and `RawPointer<T>`:

```prime
import /std/ffi/*

[public namespace extern(abi="c", header="math.h")]
c_math {
  [public extern(symbol="hypot") trusted pure return<f64>]
  hypot([f64] x, [f64] y) {}
}

import /c_math/*

[int]
main() {
  dist{hypot(3.0, 4.0)}
  if(dist == 5.0) {
    return(0)
  }
  return(1)
}
```

- Foreign calls carry `effects(ffi)` by default unless explicitly annotated `[effects(none)]` (for pure C math/query functions) or narrowed to domain effects.
- Structs passed across a C boundary by layout use `[struct layout(c)]`, which preserves native C field offsets and widths in `--emit=optcpp` / `--emit=optexe`.
- Nullable foreign addresses use `RawPointer<T>`. Safe code can store, compare, and pass `RawPointer<T>` handles back to C; dereferencing them via `checked`, `read`, `write`, or `readC` requires an explicit `[unsafe]` block/function.

### B.2 Linking Native Code and `.psa` Foreign Propagation

Pass C/C++ source files, object files, or shared library flags via `--link-arg`:

```bash
# Compile and link a C shim into an optimized native executable
primec --emit=optexe app.prime --link-arg native/shim.c -o app

# Or run directly on the VM with dynamic/compiled C bindings
primevm app.prime --link-arg native/shim.c
```

When you package an FFI wrapper module into a `.psa` library archive (`primec --emit=lib sqlite_wrapper.prime --link-arg -lsqlite3 -o sqlite.psa`), the archive records its foreign link metadata in its `foreign` section. Downstream applications simply compile with `primec --library sqlite.psa app.prime`—no repeated `--link-arg` flags needed.

### B.3 Automatic Binding Generation (`primec bind`)

Instead of writing `[extern]` declarations by hand, `primec bind` (powered by `primec-bindgen` when built with `libclang`) generates deterministic, timestamp-free PrimeStruct FFI modules directly from C or C++ headers:

```bash
# Generate bindings for a C header
primec bind /usr/include/zlib.h \
  --namespace zlib \
  --lib z \
  --prefix-strip gz \
  -o src/zlib_ffi.prime

# Generate bindings for a C++ header (classes become RAII handles, exceptions map to Result<T, CppError>)
primec bind include/spatial_index.hpp \
  --c++ \
  --std c++20 \
  --namespace spatial \
  -I include \
  -o src/spatial_ffi.prime
```

Key `primec bind` capabilities:
- `--handle Type:destroy_fn` — Wraps opaque C pointers in RAII PrimeStruct handle structs whose `Destroy()` hook automatically invokes `destroy_fn` at scope exit.
- `--pure <fn>` / `--effects fn:e1,e2` — Refines generated function effects from the default `ffi` effect.
- `--c++` — Wraps C++ classes as `layout(cpp_opaque)` handles, maps `std::string_view` to `StringView` and byte `std::span` to `ReadSlice<u8>`/`WriteSlice<u8>`, preserves `noexcept` scalar returns, and wraps throwing methods in `Result<T, CppError>`.

---

[← 5. Standard Library Reference](05-standard-library.md) · [Documentation Hub](../README.md)
