# 5. Standard Library Reference

[← 4. Toolchain & CLI Manual](04-toolchain-and-cli.md) · [Documentation Hub](../README.md) · **Next:** [6. Embedding & Foreign Interop →](06-embedding-and-ffi.md)

---

PrimeStruct's standard library lives under `stdlib/std/` and is imported via hierarchical `/std/<module>/*` paths. Imports are loaded lazily using pre-indexed symbol manifests so unused modules add zero compile-time overhead.

---

## 5.1 Root Builtins (No Import Required)

| Builtin | Signature / Form | Effects | Description |
| --- | --- | --- | --- |
| `print` / `print_line` | `print_line(value)` | `io_out` | Write numbers, `bool`, `string`, or `String`/`StringView` (VM/`optexe`) to stdout |
| `print_error` / `print_line_error` | `print_line_error(value)` | `io_err` | Write diagnostic output to stderr |
| `convert<T>` | `convert<f64>(n)` | `none` | Explicit checked numeric/scalar type conversion |
| `count` | `values.count()` / `count(values)` | `none` | Element count of an `array`, `vector`, `map`, `Slice`, or `String` |
| `location` / `dereference` | `location(x)`, `dereference(ref)` | `none` | Construct or read/write through a `Reference<T>` or `Pointer<T>` |
| `move` | `move(binding)` | `none` | Transfer value ownership from a `mut` binding |
| `Result.ok` / `Result.why` | `Result.ok(v)` | `none` | Construct or inspect `Result<T, E>` / `Result<E>` values |

---

## 5.2 Collections, Views, and Tuples

### `/std/collections/*` — `vector<T>`, `map<K, V>`, and `ContainerError`

```prime
import /std/collections/*

[int effects(heap_alloc)]
demo_collections() {
  [vector<int> mut] items{10, 20}
  items.reserve(8)
  items.push(30)

  [map<int, int>] scores{1, 100, 2, 250}
  return(items[2] + scores[2] + scores.count())
}
```

- **`array<T>`** *(core)*: Fixed-length value sequence (`array<int>{1, 2, 3}`, `.count()`, `arr[i]`, `.at(i)`, `.at_unsafe(i)`).
- **`vector<T>`** *(stdlib-owned)*: Dynamic heap-backed sequence with RAII `Move`/`Destroy` lifecycle hooks.
  - Queries: `.count()`, `.capacity()`, `v[i]`, `.at(i)` (traps with exit `3` out of bounds), `.at_unsafe(i)`.
  - Statement mutators (require `mut` receiver and `heap_alloc` on growth): `.push(value)`, `.pop()`, `.reserve(cap)`, `.clear()`, `.remove_at(index)`, `.remove_swap(index)`.
- **`map<K, V>`** *(stdlib-owned)*: Associative key-value map (`[map<K, V>] m{k1, v1, k2, v2}`, `.count()`, `contains(m, key)`, `m[key]`, `.at(key)`).
- **`ContainerError`**: Typed error payload (`ContainerError.missingKey()`, `.indexOutOfBounds()`, `.empty()`, `.capacityExceeded()`, `.why()`).

### `/std/collections/soa/*` — Structure of Arrays (`soa<T>`)

Transforms struct records into column-oriented storage (`soa<Particle>`) for SIMD/cache-friendly update passes, with `to_soa(vector<T>)` and `to_aos(soa<T>)` conversions and typed field-view accessors.

### `/std/collections/slice/*` & `/std/cursor/*` — Borrowed Views and Iteration

- **`Slice<T, Cap>`** (`Read` / `Write` capability tags): Non-owning range view created via `values.slice(start, end)` with `.count()` and checked `window[i]` indexing.
- **`Cursor<T>`**: Checked forward and reverse sequence cursors (`startVector`, `limitVector`, `reverseStartVector`, `reverseLimitVector`, `readVector`, `advance`, `retreat`, `cursorNotEqual`).

### `/std/tuple/*` — Heterogeneous Product Types

- **`tuple<Ts...>`**: Constructed with braces (`tuple<int, bool>{42, true}`) and accessed by compile-time integer index via `get<0>(t)` / `get<1>(t)`.

### `/std/maybe/*` — Optional Values

- **`Maybe<T>`**: Sum-like optional value constructed with `some<T>(value)` or `none<T>()` and unwrapped exhaustively via `pick(...)`.

---

## 5.3 Text and Unicode (`/std/text/*`)

PrimeStruct separates compile-time string literals from owned heap text and borrowed views:

| Module | Primary Types | Purpose |
| --- | --- | --- |
| *(core)* | `string` | Immutable UTF-8 module string-table handle (`"literal"`) |
| `/std/text/*` | `String` | Owned, growable UTF-8 byte buffer (`stringFrom("...")`, `+` concatenation, `.count()`, `.view()`); requires `effects(heap_alloc)` |
| `/std/text/view/*` | `StringView` | Zero-copy borrowed UTF-8 byte slice with slicing, searching, trimming, and parsing helpers |
| `/std/text/shared/*` | `SharedString` | Atomically reference-counted immutable string handle shareable across tasks |
| `/std/text/secret/*` | `SecretString` | Constant-time compared, zeroed-on-drop sensitive text buffer |
| `/std/text/interner/*` & `string_map` | `StringInterner`, `StringMap<V>` | Deduplicated symbol interning and string-keyed hash maps |
| `/std/text/unicode/*` & `unicode_norm` | Unicode helpers | Code-point iteration, UTF-8 validation, character classes, and NFC/NFD normalization |

---

## 5.4 Math and Linear Algebra (`/std/math/*`)

- **Constants & Scalar Functions:** `pi`, `tau`, `e`, `abs`, `min`, `max`, `clamp`, `lerp`, `sign`, `floor`, `ceil`, `round`, `trunc`, `fract`, `sqrt`, `cbrt`, `hypot`, `pow`, `exp`, `exp2`, `log`, `log2`, `log10`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `fma`, `is_nan`, `is_inf`, `is_finite`.
  - Transcendentals `pow`, `exp`, `exp2`, `log`, `log2`, and `log10` are guaranteed within **4 ULP** of libm on `f64` across VM, native, and C++ backends.
- **Nominal Linear Algebra & Color Types:**
  - Vectors: `Vec2`, `Vec3`, `Vec4` (`.length()`, `.normalize()`, `.toNormalized()`, component-wise `+`/`-`, scalar `*`/`/`).
  - Matrices: `Mat2`, `Mat3`, `Mat4` (`m00`..`m33` row-column fields, column-vector `Mat * Vec` convention, `Mat * Mat`).
  - Rotations: `Quat` (`x`, `y`, `z`, `w`, Hamilton `Quat * Quat`, `Quat * Vec3` vector rotation, `quat_to_mat3`, `quat_to_mat4`, `mat3_to_quat`).
  - Colors: `ColorRGB`, `ColorRGBA`, `ColorSRGB`, `ColorSRGBA` (distinct nominal types preventing accidental linear/sRGB mixing).

---

## 5.5 Filesystem, Paths, and OS

| Module | Capabilities & Primary APIs | Effects |
| --- | --- | --- |
| `/std/file/*` | `File<Read>`, `File<Write>`, `File<Append>`, `FileError` (`.why()`), `readAll`, `writeAll`, buffered byte/line I/O | `file_read`, `file_write` |
| `/std/path/*` & `/std/file_path/*` | Pure lexical path joining, normalization, parent/stem/extension extraction | `none` / `heap_alloc` |
| `/std/dir/*` & `/std/glob/*` | Directory listing, directory creation, and deterministic glob pattern matching | `file_read`, `file_write` |
| `/std/os/*` | Environment queries, clocks/timers, signals, and platform host services | host-dependent |

---

## 5.6 Serialization, Networking, and Web

| Module | Purpose |
| --- | --- |
| `/std/json/*` | Deterministic JSON parsing, value inspection, and serialization |
| `/std/net/*` & `/std/net/tls/*` | TCP/UDP sockets, DNS resolution, TLS client/server streams (`effects(net_io)`) |
| `/std/http/*` & `/std/http/server/*` | HTTP/1.1 client requests, `Router`, request/response builders, static file serving, and middleware (`withRequestLog`) |
| `/std/acme/*` | Automated TLS certificate management (ACME challenges, client, renewal manager) |
| `/std/html/*` & `/std/web/*` | Structured HTML escaping/generation and web application primitives |

---

## 5.7 Concurrency and Synchronization (`/std/sync/*`)

Shared-state handles for task concurrency (run deterministically under `primevm --vm-schedule-seed <n>` or in parallel under `primevm --vm-threads` and `--emit=optexe`):

- **`Atomic<i32>` / `Atomic<i64>`:** Sequentially consistent reference-counted atomic integer cells (`load`, `store`, `add`, `exchange`, `compareExchange`; requires `effects(atomic)`).
- **`Mutex<T>`:** Exclusive lock owning a sendable value `T`; accessed via scoped callback `mutex.locked([](state_ref) { ... })` (`effects(lock)`).
- **`RwLock<T>`:** Writer-preferring reader-writer lock (`rw.read(fn)`, `rw.write(fn)`; `effects(lock)`).
- **`Channel<T>`:** Bounded MPMC message queue (`Channel<int>{[capacity] 16}`, `.send(v)`, `.trySend(v)`, `.receive()`, `.tryReceive()`, `.close()`; `effects(channel)`).

---

## 5.8 Tooling, FFI, Graphics, and UI Modules

- **`/std/test/*`:** `check(bool)` assertion primitive for unit and shrinking property tests (`effects(none)`).
- **`/std/build/*`:** `Build`, `Compiler`, and `Graph` APIs for `make.prime` declarative build scripts.
- **`/std/ffi/*`:** C ABI type aliases (`c_char`, `c_short`, `c_int`, `c_uint`, `c_long`, `c_ulong`, `c_size`, `c_ssize`, `c_void`), `RawPointer<T>`, `rawFrom`, `checked`, `read`, `write`, `readC` (`effects(ffi)` / `[unsafe]`).
- **`/std/outline/*` & `/std/inspector/*`:** Program outline parsing, review metadata (`.ps/metadata.json`), and VM state inspection models.
- **`/std/gfx/*`, `/std/image/*`, `/std/scene/*`, `/std/ui/*`:** Hybrid GPU rendering (`Device`, `Swapchain`, `RenderPass`, `Buffer<T>`, `VertexColored`), image encoding/decoding, scene graphs, and native retain/immediate UI components.

---

## 5.9 Backend Availability Matrix

| Surface / Module Family | `primevm` (`vm`) | `optexe` / `optcpp` | `native` | `wasm` (`wasi`) | `spirv` / `glsl` |
| --- | :---: | :---: | :---: | :---: | :---: |
| Scalars, structs, enums, `[sum]`, generics, contracts | Yes | Yes | Yes | Yes | Subset |
| `array<T>`, `vector<T>`, `map<K, V>`, `soa<T>` | Yes | Yes | Yes | Yes | Fixed arrays |
| `/std/math/*` (`Vec*`, `Mat*`, `Quat`, transcendentals) | Yes | Yes | Yes | Yes | Yes |
| `/std/text/*` (`String`, `StringView`) | Yes | Yes | Literals (`string`) | Core string heap | — |
| `/std/file/*`, `/std/net/*`, `/std/http/*`, `/std/ffi/*` | Yes | Yes | Partial (`--link-arg`) | WASI subset | — |
| `/std/sync/*` (`Atomic`, `Mutex`, `RwLock`, `Channel`) | Yes (seeded & OS threads) | Yes | — | Single-task inline | — |

---

[← 4. Toolchain & CLI Manual](04-toolchain-and-cli.md) · [Documentation Hub](../README.md) · **Next:** [6. Embedding & Foreign Interop →](06-embedding-and-ffi.md)
