# Standard Library Reference

> Part of the [PrimeStruct specification index](../PrimeStruct.md). Classification: **normative (draft)**.

### Standard Library Reference (v0)
- **Status:** stable snapshot of the current builtin surface (v0).
- **Versioning (planned):**
  - Each package declares a semantic version (e.g., `1.2.0`).
  - `import<..., version="1.2.0">` selects a specific package revision.
  - There is no compiler flag to pin the default package set yet; use explicit versions in `import` declarations.
- **Namespaces:**
  - `/std/math/*` is imported via `import /std/math/*` (or explicit names like `import /std/math/sin /std/math/pi`).
  - Core builtins (`assign`, `count`, `print*`, `convert`, etc.) live in the root namespace.
- **Conformance markers:**
  - **`C++`**: supported only by the C++ emitter (VM/native reject).
  - **`VM/native`**: supported by the VM + native backends.
  - **`VM/native (limited)`**: supported with the listed restrictions.
- **Conformance notes:**
  - String comparisons are **`C++`** only; VM/native reject them.
  - `map<K, V>` keys currently use the builtin ordered-map `Comparable` subset: `i32`, `i64`, `u64`, `f32`, `f64`,
    `bool`, or `string`. Template parameters defer this check until monomorphisation; user-defined `Comparable` keys
    remain blocked on the future stdlib-owned map runtime.
  - Builtin `map<K, V>` values must be numeric/bool for **`VM/native`**; string values remain **`C++`** only on the
    builtin map path, while the experimental stdlib map helper path now has VM/native `mapTryAt` coverage for string
    values.
  - A `map<K, V>` whose value `V` is a struct runs on VM, optexe and native through the stdlib map: insert, overwrite,
    `at`, `contains` and `count` copy and destroy each value once. The map has no `remove` and no iteration, and a map
    cannot yet be a struct field.
  - String indexing in **`VM/native (limited)`** requires string literals or bindings backed by literals.
  - `vector<T>` is specified as a C++-style dynamic contiguous sequence
    (`push`/`reserve` may grow capacity). VM/native now use a heap-backed
    `count/capacity/data_ptr` record for vector locals, so push/reserve growth
    reallocates backing storage while preserving existing elements up to the
    current deterministic `1024` local dynamic-capacity limit.
  - Stdlib collection helpers now share `ContainerError` for deterministic error payloads: `containerMissingKey()`
    (`1`), `containerIndexOutOfBounds()` (`2`), `containerEmpty()` (`3`), and `containerCapacityExceeded()` (`4`).
    `containerErrorStatus(err)` packs a status-only `Result<ContainerError>`, `containerErrorResult<T>(err)` packs a
    `Result<T, ContainerError>` error value for the current IR-backed backends, the public
    `/ContainerError/why([ContainerError] err)` wrapper keeps explicit type-owned error strings on the stdlib surface,
    the canonical type-owned `ContainerError.missingKey()`, `ContainerError.indexOutOfBounds()`,
    `ContainerError.empty()`, and `ContainerError.capacityExceeded()` helpers keep the current constructor values on
    that same surface, the public camelCase root wrappers `/ContainerError/missingKey()`,
    `/ContainerError/indexOutOfBounds()`, `/ContainerError/empty()`, and `/ContainerError/capacityExceeded()` expose
    those same values for slash-call code, compatibility wrappers keep the older snake_case root spellings, and
    `Result.why(Result<ContainerError>)` maps container error codes to the same stable literal-backed messages.
    Builtin empty-vector `pop` runtime aborts and checked vector indexing/removal aborts now use the same `"container
    empty"` / `"container index out of bounds"` wording across VM/native/C++ flows.
  - Canonical `/std/collections/vector/*` is now the sole public namespaced vector contract. The
    `/std/collections/vector/*` family owns the internal backing adapter behind that
    public contract, while direct `/std/collections/experimental_vector/*`
    source imports are rejected. The legacy experimental shim remains only as
    forwarding storage identity behind the internal backing adapter. That
    backing adapter (`vector<T>(...)`, `vectorNew`, `vectorSingle`,
    `vectorPair`, `vectorTriple`, `vectorQuad`, `vectorQuint`, `vectorSext`, `vectorSept`, `vectorOct`, `vectorCount`,
    `vectorCapacity`, `vectorReserve`, `vectorPush`, `vectorPop`, `vectorClear`, `vectorRemoveAt`,
    `vectorRemoveSwap`, `vectorAt`, `vectorAtUnsafe`) returns the current `.prime` `Vector<T>` record backed by
    heap-pointer storage, but user-facing docs/examples should prefer the canonical wrappers in
    `stdlib/std/collections/vector.prime` instead of treating the experimental shim as a peer public API. The
    current slice includes a real variadic `.prime` constructor built on `[args<T>]` parameters, with the older
    fixed-arity helper names retained as backing compatibility forwarders, plus reserve/push and pop/clear/remove
    helpers on that pointer-backed storage. `Vector<T>` now carries `.prime` `Move` and `Destroy` hooks plus
    `Pointer<uninitialized<T>>` slot storage, so constructor materialization, growth, checked/unchecked access,
    removed-element destruction, survivor compaction/swap, and scope-exit cleanup all run through stdlib-owned
    `init(...)`, `borrow(...)`, `take(...)`, and `drop(...)` flows instead of reusing builtin vector ownership gates.
    Imported canonical `/std/collections/vector/*` helper spellings still
    rewrite onto that same backing implementation whenever their receiver is an
    experimental `Vector<T>` value. The old `/std/collections/vectorCount` /
    `vectorCapacity` / `vectorPush`-style wrapper helpers and fixed-arity
    `vectorSingle` / `vectorPair`-style constructor aliases are no longer
    published by the public `/std/collections` wrapper layer; user-facing code
    should use canonical `/std/collections/vector/*` paths or method sugar
    instead. Imported
    positional canonical `/std/collections/vector/vector<T>(...)` calls now prefer a real variadic canonical wrapper
    over that same backing constructor for `auto` bindings and temporary receiver flows, and imported named-argument
    legacy constructor-shaped canonical calls now resolve through same-path fixed-arity
    `/std/collections/vector/vector` overloads instead of helper-path rewrites for those same inferred and temporary
    receiver cases. Canonical and bare statement calls to vector mutators such
    as `push`, `pop`, `reserve`, `clear`, `remove_at`, and `remove_swap` now
    resolve through visible `.prime` helper definitions and deterministic
    missing-import diagnostics instead of a compiler-owned vector
    statement-helper emitter. Wrapper-layer
    `/std/collections/vectorPush`-style mutator aliases are removed from the
    public wrapper layer instead of rewriting back into raw builtin-vector
    emission.
    Direct `/std/collections/experimental_vector/vectorPush`-style source
    imports now fail with an import diagnostic; use canonical
    `/std/collections/vector/*` imports instead. Experimental
    `Vector<T>.set_field_count` and
    `set_field_capacity` statement calls plus `field_count`, `field_capacity`,
    `set_field_count`, and `set_field_capacity` inline helper calls now inline
    their visible `.prime` helper definitions instead of using C++ fast paths
    that write fixed count/capacity header slots directly. Vector metadata
    expression fallbacks and constructor/header materialization now route
    through visible `.prime` definitions or declarative layout facts. Canonical
    `/std/collections/vector/*` `pop` / `clear` helpers now reuse that same
    backing discard path for ownership-sensitive element types on explicit
    experimental `Vector<T>` bindings, and canonical
    `/std/collections/vector/*` `remove_at` / `remove_swap` helpers now reuse the backing indexed-removal path for
    those same explicit experimental `Vector<T>` bindings. On a local declared `Vector<T>`, the method forms `push`,
    `pop`, `reserve`, `clear`, `remove_at` and `remove_swap` resolve to those helpers, and the receiver must be
    declared `mut` (`push changes values, which is not mutable` otherwise); the bare call form `push(values, x)`
    stays an unknown call target, reported at the call with the method form to write
    (`unknown call target: /std/collections/vector/push; call it as a method: values.push(...)`). A `string` (a literal, a local or a parameter) is pushed into a `Vector<string>`
    or a `vector<string>` like another scalar. The argument of `push` has the element type of the vector (the
    conversions of a binding's initializer apply): any other argument is
    `argument type mismatch for /std/collections/vector/push parameter value: expected <T> got <U>`
    (`Vector<Item>.push(5i32)`, `Vector<i32>.push(true)`, `vector<i64>.push(5i32)`, a `string` for a non-`string`
    vector), reported at the argument.
    Explicit canonical read/access calls to
    `/std/collections/vector/count`, `capacity`, `at`, and `at_unsafe` now fall through to visible `.prime` helper
    definitions instead of count/access classifier raw vector emitters; rooted
    `/vector/*` helper spellings are rejected unless an explicit same-path user
    definition exists, and direct `/std/collections/experimental_vector/*`
    source imports are rejected.
  - Canonical `/std/collections/map/*` is now the sole public namespaced map contract. The
    `/std/collections/internal_map/*` module now owns the map backing implementation behind that
    public contract while preserving the current compatibility `Map<K, V>` identity. The backing helpers
    (`Entry<K, V>`, `entry(key, value)`,
    `map<K, V>(entries...)`, `mapNew`, `mapSingle`, `mapDouble`, `mapPair`, `mapTriple`, `mapQuad`, `mapQuint`,
    `mapSext`, `mapSept`, `mapOct`, `insertImpl`, `countImpl`, `containsImpl`, `tryAtImpl`, `atImpl`, `atUnsafeImpl`,
    `insertRefImpl`, `countRefImpl`, `containsRefImpl`, `tryAtRefImpl`, `atRefImpl`, `atUnsafeRefImpl`) return the current
    `.prime` `Map<K, V>` struct backed by parallel vector storage, but user-facing
    docs/examples should prefer the canonical wrappers in `stdlib/std/collections/map.prime` instead of treating the
    experimental compatibility shim as a peer public API. The current constructor surface includes a real variadic `.prime`
    `map(entries...)` helper over trailing `[args<Entry<K, V>>]` parameters, with the older fixed-arity helper names
    retained as backing compatibility forwarders. Lookup follows `Comparable<K>` inside the internal `.prime`
    substrate: `findIndexImpl` and `borrowedFindIndexImpl` scan the parallel key vector, `containsImpl` compares the
    found index with the key count, `tryAtImpl` returns `Result<ContainerError>` with `containerMissingKey()` for misses,
    `atImpl` preserves the checked missing-key trap path, and `atUnsafeImpl` keeps the unchecked payload access path.
    `insertImpl` and `insertRefImpl` overwrite duplicate keys by `drop(...)`ing and `init(...)`ing the payload slot, or
    grow the parallel key/value vectors through internal vector pushes when the key is new. Constructor-backed
    canonical `map<K, V>` bindings and non-local map receivers now route direct
    `/std/collections/map/insert(...)`, `.insert(...)`, and
    `/std/collections/map/insert_ref(...)` through those `.prime` helper bodies
    on VM/native instead of the stale flat builtin insert rewrite. Borrowed
    `Reference<map<K, V>>` values now support
    distinct `*Ref` free-helper calls plus `.count()`/`.contains()`/`.tryAt()`/`.at()`/`.at_unsafe()`/`.insert()`
    method-call sugar through `.prime` `/Reference/*` helpers, and both value plus borrowed-reference experimental maps
    now participate in shared `value[key]` bracket access with the same key/type diagnostics as other map helper forms.
- **Core builtins (root namespace):**
  - **`assign(target, value)`** (statement): mutates a mutable binding or dereferenced pointer.
  - **`increment(target)` / `decrement(target)`** (statement): mutation helpers used by `++`/`--` desugaring.
  - **`if(cond, then() { ... }, else() { ... })`**: canonical conditional form after desugaring.
  - **`loop(count, do() { ... })`** (statement): loop helper with integer count.
  - **`while(cond, do() { ... })`** (statement): loop helper with bool condition.
  - **`for(init, cond, step, do() { ... })`** (statement): loop helper with init/cond/step.
  - **`return(value)`**: explicit return helper.
  - **`count(value)` / `value.count()`**: collection length. Vector forms currently require `import /std/collections/*`.
  - **`contains(value, key)`**: map key probe without triggering the checked missing-key abort path used by `at(value,
    key)`.
  - **`at(value, index)` / `value.at(index)` / `value[index]` / `at_unsafe(value, index)`**: bounds-checked and
    unchecked indexing (`value[index]` and `value.at(index)` are the same safe operation). Vector forms currently
    require `import /std/collections/*`.
  - **`print*`**: `print`, `print_line`, `print_error`, `print_line_error`. Each takes one argument: an integer or
    `bool`, a `string` (literal or binding), or run-time text, a `String` or a `StringView` (`print_line(text)`,
    `print_line(text.view())`), whose bytes are written as they are, on the VM and the optimized C++ backends
    (`optcpp`, `optexe`). For run-time text the call becomes `/std/text/printString(text, newline)` or
    `/std/text/view/printView(text, newline)` (`printStringError`/`printViewError` for the error forms), so the text
    module must be imported; any other argument is `print_line requires an integer/bool or string literal/binding
    argument`.
  - **Collections:** `array<T>{...}`, `vector<T>{...}`, and stdlib map helpers such as
    `/std/collections/map/map<K, V>(key, value, ...)` or
    `/std/collections/map/map<K, V>(/std/collections/map/entry<K, V>(key, value))`. Legacy call-shaped collection helpers
    remain compatibility helper surfaces.
  - **Pointer helpers:** `location`, `dereference`.
  - **Ownership helpers:** `move`, `clone`.
  - **Uninitialized helpers (draft):** `init`, `drop`, `take`, `borrow`.
  - **GPU builtins (draft):**
    - `Buffer<T>` is a hybrid GPU resource-handle surface: allocation, upload/readback, dispatch, and storage access
      stay in language/runtime substrate, while higher-level wrappers should converge on stdlib `.prime` definitions.
      Canonical and experimental `/std/gfx/*` now provide `.prime`-authored `Buffer.count()`, `Buffer.empty()`,
      `Buffer.is_valid()`, `Buffer.readback()`, and compute-only `Buffer.load(index)` / `Buffer.store(index, value)`
      convenience helpers, the preferred constructor-shaped `Buffer<T>(count)` allocation surface, plus explicit
      slash-call `/std/gfx/Buffer/allocate<T>(count)`, `/std/gfx/Buffer/upload(...)`, `/std/gfx/Buffer/load(...)`, and
      `/std/gfx/Buffer/store(...)` wrappers over the public handle layout and builtin host
      allocation/readback/upload/storage substrate.
    - `/std/gpu/global_id_x()` → `i32` (kernel invocation x coordinate).
    - `/std/gpu/global_id_y()` → `i32` (kernel invocation y coordinate).
    - `/std/gpu/global_id_z()` → `i32` (kernel invocation z coordinate).
    - `/std/gpu/buffer_load(Buffer<T>, index)` / `/std/gpu/buffer_store(Buffer<T>, index, value)` for storage buffers.
    - `/std/gpu/buffer<T>(count)` / `/std/gpu/upload(array<T>)` / `/std/gpu/readback(Buffer<T>)` for host-side resource
      management.
    - `/std/gpu/dispatch(kernel, gx, gy, gz, args...)` submits a compute kernel and requires `effects(gpu_dispatch)`.
      For determinism in v1, dispatch is blocking and `/std/gpu/readback` returns only after completion.
  - **Operators (desugared forms):** `plus`, `minus`, `multiply`, `divide`, `negate`, `increment`, `decrement`.
  - **Comparisons/booleans:** `greater_than`, `less_than`, `greater_equal`, `less_equal`, `equal`, `not_equal`, `and`,
    `or`, `not`.
  - **Result helpers (draft):**
  - `Result<Error>` is a status-only wrapper for fallible operations; `Result<T, Error>` carries a value on success.
  - **ADT migration note:** `/std/result/*` now exposes importable `Result<E>` and value-carrying `Result<T, E>` sums
    at the same public path. `Result<E>` has a unit `ok` variant, an `error(E)` payload variant, default construction
    to `ok`, and an `ok<E>()` helper; error construction currently uses explicit sum construction such as
    `Result<E>{[error] err}`. `Result<T, E>` has `ok` and `error` payload variants plus explicit
    `ok<T, E>(value)` / `error<T, E>(err)` construction helpers. Legacy packed status-only `Result<Error>` values
    without the stdlib import remain a compiler/runtime bridge and produce a deterministic compatibility diagnostic
    if used as a `pick` target. `try(...)`
    semantic validation and semantic-product metadata accept both `Result<T, E>` and the qualified
    `/std/result/Result<T, E>` spelling for value-carrying results. IR-backed `try(...)` now consumes local imported
    stdlib value-result sums for `return<int> on_error<...>` status-code flows by branching on the `ok`/`error` tag,
    and Result-returning functions can propagate local imported stdlib value-result sum errors by copying the
    `error` payload into the declared return `Result` sum after running the active `on_error` handler. Direct calls
    that return imported stdlib value-result sums can also be consumed through postfix `?` on those same VM/native
    sum-backed paths. Typed imported value-carrying sum
    locals/returns may use `Result.ok(value)` as an `ok`-variant compatibility initializer on IR-backed VM/native
    paths, and typed imported value-carrying sum locals/returns may use the `Result.map(result, fn)` and
    `Result.and_then(result, fn)` compatibility helpers when the source is a local imported stdlib Result sum or a
    direct call returning one; `Result.map2(left, right, fn)` compatibility is available when both sources are local
    imported stdlib Result sums or direct calls returning them. Dereferenced local `Reference<Result<T, E>>` and
    `Pointer<Result<T, E>>` values can feed
    `try(...)`, `Result.error(...)`, and `Result.why(...)` when they point at imported stdlib Result sums.
    `Result.error(value)` already reads the imported value-carrying sum tag on those paths, so it returns `false` for
    `ok` and `true` for `error` values from `/std/result/*`.
    `Result.why(value)` also reads imported value-carrying sums, yielding the empty string for `ok` and calling the
    error payload type's `why` helper for `error`. IR-backed `try(...)` also consumes local, direct-call, and
    dereferenced local `Reference<Result<E>>` / `Pointer<Result<E>>` imported status-only `Result<E>` sums for
    status-code returns and Result-return error propagation. IR-backed `Result.error(...)` / `Result.why(...)` also
    inspect imported status-only `Result<E>` sums from locals, direct calls, and dereferenced local
    `Reference<Result<E>>` / `Pointer<Result<E>>` sources instead of falling back to the legacy packed-status bridge.
    The source C++ emitter still uses a compatibility Result bridge, but it now preserves nested
    `Result<T...>` types under `Reference` / `Pointer` and recognizes dereferenced local/indexed borrowed Result
    operands for `try(...)`, `Result.error(...)`, and `Result.why(...)`. Its source C++ Result storage-width decisions
    and construction/accessor expression emission are quarantined behind named emitter helpers. Value-carrying Result
    storage emits the tagged `ps_result_value` bridge type instead of raw `uint64_t` return/binding types or legacy
    `ps_legacy_result_*` helper names. That generated type has separate tag, error-payload, and `ok` success fields
    plus explicit ok/error construction helpers and value-qualified accessor helper names. The generated bridge uses
    named ok/error tag constants, and it does not retain raw
    packed-integer construction, conversion, generic `ps_result_*` value accessors, or `ps_result_pack(...)`
    compatibility. Status-only source C++ Result storage emits the tagged `ps_result_status` bridge type instead of
    raw `uint32_t` return/binding types, with the same named ok/error tag constants and low-level file helper status
    codes wrapped at the source Result boundary. Explicit source C++ `Result<T, E>{[ok] value}`,
    `Result<T, E>{[error] err}`, `Result<E>{}`, `Result<E>{ok}`, and `Result<E>{[error] err}` constructors route
    through those bridge helpers for supported scalar-compatible payloads. Source C++ `Result.why(...)` binds the
    bridge operand once, returns an empty string for `ok`, and only calls the error-domain `why` helper for `error`
    payloads. Explicit source C++ `ok` and `error` constructors pack single-field int-backed success/error structs
    through their code field before entering the value-carrying or status-only bridge. Direct source C++
    `Result.ok(value)` uses the same single-field success-struct packing path before entering the bridge.
    Result helper compatibility adapter inventory:
    - **Semantic validation and type inference:** `compiler/sema/src/expr/SemanticsValidatorExprResultFile.cpp`,
      `compiler/sema/src/validator/SemanticsValidatorResultHelpers.cpp`, `compiler/sema/src/expr/SemanticsValidatorExprSumConstructors.cpp`,
      `compiler/sema/src/statements/SemanticsValidatorStatementReturns.cpp`, `compiler/sema/src/definitions/SemanticsValidatorBuildParameters.cpp`,
      `compiler/sema/src/inference/SemanticsValidatorInferGraph.cpp`, `compiler/sema/src/inference/SemanticsValidatorInferPreDispatchCalls.cpp`,
      `compiler/sema/src/monomorph/TemplateMonomorphBindingCallInference.h`, and
      `compiler/sema/src/monomorph/collections/TemplateMonomorphExperimentalCollectionValueRewrites.h` own the remaining semantic acceptance,
      type inference, parameter inference, and collection-payload rewrite paths for `Result.ok`, `Result.map`,
      `Result.and_then`, and `Result.map2` compatibility. Retirement decision: keep them fenced until the same helper
      calls are either implemented as ordinary `/std/result/*` helpers or intentionally rejected with deterministic
      migration diagnostics.
    - **IR metadata and helper-call inference:** `compiler/ir/lowerer/results/IrLowererResultHelpers.cpp`,
      `compiler/ir/lowerer/inference/IrLowererLowerInferenceBaseKindHelpers.cpp`,
      `compiler/ir/lowerer/inference/IrLowererLowerInferenceDispatchSetup.cpp`,
      `compiler/ir/lowerer/flow/IrLowererLowerEmitExprTryHelpers.cpp`,
      `compiler/ir/lowerer/statements/IrLowererStatementBindingTypeMetadata.cpp`, and
      `compiler/ir/lowerer/inference/IrLowererStructExprPath.cpp` own helper-result metadata, base-kind inference,
      direct-call `try(...)` operand inference, binding metadata, and direct `Result.ok(...)` payload-struct inference.
      Retirement decision: delete the syntax-fallback pieces after semantic-product facts fully describe helper-call
      results and stdlib sum construction covers the payload cases directly.
    - **IR/backend lowering:** `compiler/ir/lowerer/structs/IrLowererLowerSumHelpers.cpp`,
      `compiler/ir/lowerer/IrLowererLowerEmitExprResultHelpers.h`,
      `compiler/ir/lowerer/results/IrLowererPackedResultHelpers.cpp`, and
      `compiler/ir/lowerer/statements/IrLowererStatementBindingStatementEmit.cpp` own the remaining VM/native sum lowering and packed
      bridge emission for `Result.ok`, `Result.map`, `Result.and_then`, and `Result.map2` compatibility. Retirement
      decision: keep the stdlib-sum lowering only until ordinary stdlib helper calls can lower without bespoke
      result-helper branches, and delete packed bridge emission after source and IR-backed paths no longer need packed
      Result values.
  - `Result<T, Error>` is in transition: explicit imported value construction is stdlib-owned, while `?` propagation
    and the minimum success/error runtime contract stay language-defined until the sum-backed propagation contract is
    implemented. The semantic `try(...)` contract already recognizes the unqualified and qualified stdlib-owned
    value-result type spellings, and the IR-backed VM/native paths already branch on local stdlib Result sums for
    status-code returns, Result-return error propagation, direct-call postfix `?` operands, and imported status-only
    `try(...)` operands across local, direct-call, and dereferenced local pointer/reference sources, plus status-only
    `Result.error(...)` / `Result.why(...)` helpers on those same operand families. The source C++ emitter now mirrors
    the borrowed/pointer helper operand inference while still using a compatibility bridge; storage-width decisions and
    construction/accessor expression emission are quarantined behind named emitter helpers. Value-carrying Result
    storage is named through the tagged `ps_result_value` bridge type, uses tag-based error checks, and no longer
    accepts or converts back to a raw packed integer, generic value accessor helper, or `ps_result_pack(...)` helper.
    Source C++ Result bridge construction and checks now share named ok/error tag constants, and value-carrying
    storage uses an `ok` field for the success payload. Status-only source C++ Result storage is named through the
    tagged `ps_result_status` bridge type, uses tag-based error checks, and wraps raw low-level file helper status
    codes at the source Result boundary. Explicit source C++ Result sum constructors for supported scalar-compatible
    ok/error payloads now lower through the same bridge helpers. Source C++ `Result.why(...)` uses those tag checks
    before extracting the error payload, so `ok` bridge values yield the empty string instead of calling the
    error-domain `why` helper. Explicit source C++ `ok` and `error` constructors pack single-field int-backed
    success/error structs through their code field before entering the bridge. Direct source C++ `Result.ok(value)`
    does the same for local or explicitly constructed single-field success structs, and source C++
    `Result.map(...)` / `Result.map2(...)` bridge outputs use that same single-field success-struct packing path.
  - `Result.ok()` (or `Result.ok(value)` for value-carrying results) constructs a success value.
  - `Result.error()` returns `true` when the result is an error.
  - `Result.why()` returns an owned `string` describing the error (heap-allocated by default).
  - Nested `Result.map(...)`, `Result.and_then(...)`, and `Result.map2(...)` expressions now preserve enough
    `Result` metadata for downstream `Result.error(...)`, `Result.why(...)`, `try(...)`, and `[auto]` bindings on the
    semantics side. Lambda-backed execution now covers `Result.map(...)`, `Result.and_then(...)`, and
    `Result.map2(...)` on IR-backed native/VM paths for the current `i32`/`bool`/`f32`/`string` payload subset as
    well as the C++ emitter path, including direct `Result.ok(...)` source expressions instead of only local- or
    definition-backed `Result` inputs, and the IR-side result resolver now recognizes those direct combinator
    expressions themselves so VM/native `try(...)`, `Result.error(...)`, and `Result.why(...)` can consume them
    without an intermediate binding. IR-backed auto bindings now also preserve that same `Result` metadata for direct
    `Result.ok(...)`, `Result.map(...)`, `Result.and_then(...)`, and `Result.map2(...)` initializer expressions, so
    later `try(...)`, `Result.error(...)`, and `Result.why(...)` calls can consume the bound local without forcing an
    explicit `Result<...>` annotation.
  - Direct `Result.ok(...)` expressions now participate in that same metadata flow, including `Result.and_then(...)`
    lambdas that return `Result.ok(...)` and need to inherit the input `Result` error domain instead of depending on
    an unrelated outer context. Unsupported wider payload kinds now reject through the same explicit IR-backed
    contract across `Result.ok(...)`, `Result.map(...)`, `Result.and_then(...)`, and `Result.map2(...)`, and
    VM/native now also resolve simple value-carrying `Result.and_then(...)` lambda returns that end in an explicit
    block-bodied `return(...)` or in a final `if(...)` expression whose `then(){...}` / `else(){...}` branches each
    produce a `Result`, instead of forcing those lambdas down to a single direct expression. The same IR inference now
    recognizes direct string `try(Result.map(...))`, `try(Result.and_then(...))`, and `try(Result.map2(...))`
    expressions for downstream string consumers such as `count(...)` and `print_line(...)` without an intermediate
    binding, and the lowerer’s call-base inference helper now resolves those same direct combinators for `try(...)`
    while reusing the configured inference state for ordinary mapped/chained arithmetic bodies instead of depending on
    the later dispatch-only path. That same call-base path also now resolves definition-backed and receiver-method
    `Result` sources inside those combinators, so named helpers such as `greeting()` and method-sugar helpers such as
    `reader.read()` can feed direct `Result.map(...)`, `Result.and_then(...)`, and `Result.map2(...)` consumers on
    IR-backed VM/native paths without an intermediate local.
  - `/std/file/*` now also exposes a stdlib-owned `FileError` namespace surface: `FileError.why(err)`,
    `FileError.status(err)`, `FileError.result<T>(err)`, `FileError.eof()`, and `FileError.isEof(err)` resolve
    through `/std/file/FileError/*` even in direct nested `Result.error(...)` / `Result.why(...)` expressions, while
    receiver-style `err.status()` / `err.result<T>()` method sugar now routes through the same stdlib-owned FileError
    helpers as `err.why()` / `err.isEof()`. The old root `/FileError/*` wrappers and package-level
    `fileErrorStatus(err)` / `fileErrorResult<T>(err)` compatibility helpers are removed, while `fileReadEof()` and
    `fileErrorIsEof(err)` remain as the narrow convenience helpers over that same type-owned implementation.
  - Stdlib containers use `Result<ContainerError>` / `Result<T, ContainerError>` as the shared error contract;
    `ContainerError.status(err)` / `ContainerError.result<T>(err)` now own the type-level packing surface while
    `containerErrorStatus(err)` / `containerErrorResult<T>(err)` remain compatibility helpers,
    `/ContainerError/status([ContainerError] err)` and `/ContainerError/result<T>([ContainerError] err)` are the
    public root wrappers for those packers, `/ContainerError/why([ContainerError] err)` is the explicit public
    wrapper for container error strings, `ContainerError.missingKey()`, `ContainerError.indexOutOfBounds()`,
    `ContainerError.empty()`, and `ContainerError.capacityExceeded()` are the canonical constructor helpers,
    `/ContainerError/missingKey()`, `/ContainerError/indexOutOfBounds()`, `/ContainerError/empty()`, and
    `/ContainerError/capacityExceeded()` expose the same values on the public root surface, compatibility wrappers keep
    `/ContainerError/missing_key()`, `/ContainerError/index_out_of_bounds()`, and
    `/ContainerError/capacity_exceeded()` available for migration, and unknown codes fall back to
    `"container error"`. On current IR-backed backends, `Result.ok(value)`
    plus `Result.map(...)`, `Result.and_then(...)`, and `Result.map2(...)` support `i32`, `bool`, `f32`, `string`,
    ordinary user structs whose payload storage stays on the existing stack-backed struct path, the single-slot
    int-backed stdlib error structs (`FileError`, `ImageError`, `ContainerError`, `GfxError`), packed
    `File<Mode>` handles, and `Buffer<T>` handles on VM plus native codegen when downstream `try(...)` consumers
    stay explicitly typed. Direct `Result.ok(...)` plus downstream `try(...)` also preserve `array<T>` /
    `vector<T>` handles whose element kinds fit the current collection contract, and `map<K, V>` handles whose
    key/value kinds fit that same map contract. Native executable `Result<Buffer<T>, GfxError>` values preserve
    `try(...)`, `Result.error(...)`, and success/error `Result.why(...)` on that same explicitly typed path.
    Downstream `try(...)` preserves those direct handle/error-struct payloads, rebuilds single-slot struct payloads,
    and keeps multi-slot struct payloads on that same pointer-backed struct path on VM/native. Other wider payloads
    remain unsupported; add a concrete Result payload TODO before widening that IR-backed payload contract.
    Value-carrying
    container helpers such as `mapTryAt` can now return string values when the underlying container path supports
    them.
  - Canonical and experimental stdlib gfx use `Result<GfxError>` / `Result<T, GfxError>` as their shared error
    contract; `GfxError.why(err)`, `GfxError.status(err)`, the public `windowCreateFailed()` /
    `deviceCreateFailed()` / `swapchainCreateFailed()` / `meshCreateFailed()` / `pipelineCreateFailed()` /
    `materialCreateFailed()` / `frameAcquireFailed()` / `queueSubmitFailed()` / `framePresentFailed()`
    wrappers, and receiver-style `err.why()` / `err.status()` / `err.result<T>()`
    explicitly prefer the matching canonical or experimental `GfxError` helper surface. The old canonical
    root `/GfxError/*` compatibility wrappers plus the package-level `gfxErrorStatus(err)` / `gfxErrorResult<T>(err)`
    aliases are removed so mixed canonical+experimental imports no longer need a second public gfx error path or a
    second package helper layer.
  - The postfix `?` operator unwraps a `Result` or propagates the error (see Error Handling).
    - `Result.map(result, fn)` applies `fn` to the success value (if any) and returns a new `Result`.
    - `Result.and_then(result, fn)` (a.k.a. bind) applies `fn` to the success value and flattens the result.
    - `Result.map2(a, b, fn)` applies `fn` if both results are ok; otherwise returns the first error.

Signature sketches (not surface syntax; a stored `T -> U` callable is spelled `Function<U, T>`, see
value-lifecycle.md, Function values):
```
Result.map      : Result<T, Error> x (T -> U) -> Result<U, Error>
Result.and_then : Result<T, Error> x (T -> Result<U, Error>) -> Result<U, Error>
Result.map2     : Result<A, Error> x Result<B, Error> x (A, B -> C) -> Result<C, Error>
```

Example (surface):
```
[return<Result<i32, ParseError>>]
parse_and_double([string] text) {
  return(Result.map(parse_i32(text), []([i32] v) { return(multiply(v, 2i32)) }))
}

[return<Result<i32, FileError>>]
sum_two_files([string] a, [string] b) {
  return(Result.map2(read_i32(a), read_i32(b), []([i32] x, [i32] y) {
    return(plus(x, y))
  }))
}
```

### UI events (`/std/ui/events`)

`import /std/ui/events/*` gives the values a control's handler receives (docs/architecture/WebAppsPlan.md, principle 7). Web pages
(`/std/web`) and native windows pass the same structs, so a handler written as a
`Function<void, Reference<State>, PointerEvent>` can be attached to either. The module is pure data with small helpers
and no host calls, so it runs on the VM, the native backend and optexe.

- `PointerButton` is an enum: `none` (-1), `primary` (0), `secondary` (1), `middle` (2), the values of the retired
  `/std/ui` event records. `none` is a pointer that moved, or a click no button made, such as a key that activated a
  button.
- `Modifiers` holds the modifier keys as `bits`: 1 shift, 2 control, 4 alt (option), 8 meta (command), also named
  `Modifiers.shiftBit`, `controlBit`, `altBit` and `metaBit`. `shift()`, `control()`, `alt()` and `meta()` test one
  key and `any()` whether any is held. A set is written by adding bits:
  `Modifiers{[bits] Modifiers.shiftBit + Modifiers.metaBit}` (there are no bitwise operators).
- `Key` is a character, by its Unicode code point (`code` 0 or more), or a named key (`code` below 0): `Key.enter`,
  `tab`, `escape`, `backspace`, `delete`, `left`, `right`, `up`, `down`, `home`, `end`, `pageUp` and `pageDown`
  (-1 to -13). `characterKey(codePoint)` makes the key of a character; `isCharacter()` and `character()` (the code
  point, or -1) read it.
- `PointerEvent` (`onClick`, `onMouseDown`, `onMouseUp`, `onMouseOver`): `button`; `x` and `y` in the control's own
  coordinates from its top left corner, valid when `hasPosition`; `modifiers`; `clickCount` (1 for a single click, 2
  for a double click; for a native press or release, the count of the click it belongs to, 2 for the second press
  of a double click; 0 for a move, and for a press or release on the web). A web form post has no position.
- `KeyEvent` (`onKeyDown`, `onKeyUp`, while the control has focus): `key`, `modifiers` and `isRepeat`, true for a key
  down the system repeats while the key is held (`repeat` is a loop keyword, so the field is not called that).
- `ChangeEvent` (`onChange`): `checked`, the new state of a check box, and `index`, the newly selected item of a popup
  or list (-1 when none). Each control sets the field it has.

The enums and `Key` and `Modifiers` compare with `==` and `!=`: an enum has the generated `Equal` and `NotEqual` by
default, the two structs declare `generate(Equal, NotEqual)`, and `==` calls the generated `Equal`, `!=` the
generated `NotEqual` (docs/spec/transforms.md). A
`PointerButton` is an enum rather than a sum because its alternatives carry no payload, and an enum entry reads as a
value (`PointerButton.secondary`) in a comparison, where a sum would need a `pick`. A handler reads:

```prime
[effects(heap_alloc)]
on_click([Reference<Editor>] editor, [PointerEvent] event) {
  if(event.button == PointerButton.secondary) {
    editor.showMenu(event.x, event.y)
  } else {
    if(event.modifiers.shift()) {
      editor.extendSelection()
    }
  }
}
```

### Native UI (`/std/ui/native`)

`import /std/ui/native/*` brings in the native-widget surface of the version-0 C ABI
([Native UI plan](../architecture/NativeUiPlan.md)). It runs on the VM only: the embedding runner binds the `ps_ui_*` host
functions (`primec/ui/NativeUiBindings.h`) to a backend (headless in tests, AppKit on macOS).

- `start_app(name) -> App`: starts the app on the calling thread; `app.started` is false when it cannot start.
- `App`: `window(title, width, height) -> Window`, `textView() -> TextView`, `menu(title) -> Menu`,
  `waitEvent() -> AppEvent`, `openPanel(title)` and `savePanel(title, suggestedName)` (empty text means cancelled; test the result with
  `panelChosen() -> bool`, since `count` of a host-returned text is not yet reliable), `chooseFolder(title) -> String` (the same for a folder) and `watchFolder(path) -> FolderWatch` (`started() -> bool`, `stop() -> bool`; changes under the folder reach `AppHandlers.onFolderChange`; nothing is watched before this is called), `folderTree() -> FolderTree` (`started()`, `setRoot(path) -> bool`, `itemChanged(path) -> bool`, `setExpanded(path, expanded) -> bool`: a folder shown as a tree of files and folders with the system's icons in the sidebar of windows, `Window.setSidebar(tree)` and `hideSidebar()`; a folder is listed only when the user opens it; the user choosing a file reaches `AppHandlers.onTreeFile`) and `isFolder(path) -> bool`; `TextView.changedOnDisk(path) -> bool` is true when the file is no longer what the view last read or wrote,
  `alert(message, detail, buttons) -> i32` (button titles separated by `\n`, returns the pressed index), `quit()`,
  the preferences `boolPref(key, fallback) -> bool` / `setBoolPref(key, value) -> bool` (booleans kept between runs), and integers and lists of texts `intPref(key, fallback)`, `setIntPref`, `listClear(key)`, `listAdd(key, item)`, `listCount(key)`, `listGet(key, index) -> String`, and the recent files `addRecent(path)`, `recentPath(index) -> String`, `clearRecent()`.
- `Window`: `setPreview(bool)`, `hasPreview()` and `refreshPreview()` (the markdown preview beside the window's text view), `setAutosaveName(name)` (remember the window's frame between runs), `setTitle`, `setContent(textView)`, `content() -> TextView`, `setEdited(bool)`, `show()`, `close()`,
  `addTab(window)` (joins that window to this one's tab group and selects it), `addBackgroundTab(window)` (joins it
  right after this window, neither shown nor selected: the platform builds it when it is first picked; for a restored
  session), and the document path kept with the window:
  `setPath(file)`, `path()`, `hasPath()`, `tabCount()`, `tabAt(index)` (tab-bar order) and `select()`. `App` adds `activeWindow()`, `windowCount()`, `windowAt(index)`.
- `TextView`: `text()`, `setText(text)`, `widget()` (for the pointer and key handlers), `setMonospace(bool)`, `setLineNumbers(bool)` (a bar of line numbers, one per paragraph, left of the text), `setGutterMarks(lines)` (a red dot beside the numbered lines of a comma separated list, `"24,30"`), `watchSelection(bool)` (the selection moving then reaches `AppHandlers.onSelectionChange`; a click on a line number reaches `onGutterClick` with a `GutterEvent` of the view and the line), `setWrapping(bool)` (wrap long lines, the default), `isModified()`, `clearModified()`, and
  `loadFile(path)` / `saveFile(path)` (the backend reads or writes the UTF-8 file itself; `false` means see
  `app.lastError()`; a successful load leaves the view unmodified, a save does not clear the modified flag), and
  `clearStyles()` / `addStyle(startByte, endByte, rgb, flags)` (colour and bold/italic over UTF-8 byte ranges), and `highlight(path)` (syntax highlighting chosen by the file
  name's extension).
- Controls for a settings window (`Widget`, `Label`, `CheckBox`, `Popup`, `Form`, `Tabs`, made by `App.label(text)`, `checkBox(title, checked)`, `popup()`, `form()`, `tabs()`): each has `widget()`; `CheckBox`: `setChecked(bool)`, `isChecked()`; `Popup`: `addItem(title)`, `select(index)`, `selected() -> i32`; `Form`: `heading(title)`, `row(label, widget)`, `control(widget)`; `Tabs`: `add(title, widget)`, `select(index)`; `Label`: `setText(text)`. `Window.setContentWidget(widget)` and `setSettingsStyle()`, `TextView.setFontSize(points)`, `App.setPreviewScrollMode(mode)` (0 independently, 1 linearly, 2 by block, 3 the page follows the text cursor), and the event `AppEvent.controlChanged` (the `Widget` the user changed). `ItemList` (`App.itemList()`; `widget()`, `addItem(text)`, `setItem(index, text)`, `count()`, `setSelected(index, bool)`, `isSelected(index)`; the user's change of the selection is a `controlChanged`, the program's own changes make no event), `Button` (`App.button(title)`; `widget()`, `setTitle(text)`; a click is a `controlChanged`), `AppEvent.openFile` (the system asks the app to open a file; `App.eventText()` is its path), and the file types: `App.documentTypeCount()`, `documentTypeName(i)`, `documentTypeExtensions(i)` (the types the app declares), `appPath()`, `defaultApp(extension)`, `setDefaultApp(extensions, application)` (comma separated extensions; "" is this app).
- `Menu`: `item(title, shortcut, commandId)`, `setChecked(commandId, bool)` (a check mark on those items), `setEnabled(command, bool)` (greys out or re-enables the items of a command), `followPreview(commandId)` (the check mark shows whether the active window has a preview), `submenu(title, menu)`, `clear()`, `addRecentFiles(firstCommandId, maxItems) -> i32` (one item per recent file; `addRecentFileCommands(range)` with handlers), `separator()`, the standard items `undo redo cut copy paste selectAll
  find quit about hide hideOthers minimize zoom bringAllToFront fullScreen help showTabBar mergeAllWindows
  moveTabToNewWindow nextTab previousTab`, and `addToBar()`,
  `addToBarAsApp()`, `addToBarAsWindow()`, `addToBarAsHelp()`. Shortcuts are portable (`"cmd+s"`).
- `AppEvent` is `quitRequested | command(i32) | windowCloseRequested(Window) | textChanged(Window)`; typing,
  selection, clipboard and undo stay inside the native widget.

Example (`examples/native_ui/hello_window.prime`):
```
import /std/ui/native/*

[return<int>]
main() {
  [App] app{start_app("Hello")}
  [Window] window{app.window("Untitled", 720i32, 480i32)}
  [TextView] editor{app.textView()}
  window.setContent(editor)
  editor.setText("Hello, native UI")
  window.show()
  [mut] running{true}
  while(running) {
    pick(app.waitEvent()) {
      command(id) {
      }
      windowCloseRequested(w) {
        w.close()
        running = false
      }
      textChanged(w) {
        w.setEdited(true)
      }
      quitRequested {
        running = false
      }
    }
  }
  return(0i32)
}
```

#### Handlers (`AppHandlers<State>`)

Controls take handler closures instead of a loop over `waitEvent` (docs/architecture/WebAppsPlan.md, principle 7; the table of
events is in [Native UI plan](../architecture/NativeUiPlan.md) section 5). `AppHandlers<State>{[state] value}` holds the app's
state and the handlers, each registered once at setup, and `app.run(handlers)` waits on the events and calls their
handlers until the app quits. A handler is a `Function<void, Reference<State>, Event>`, with `Event` a
`/std/ui/events` struct (`import /std/ui/events/*`), the type a `/std/web` control takes too:

- `command(handler) -> Command` (a `PointerEvent` handler) and `Menu.item(title, shortcut, command)`,
  `Toolbar.button(title, symbol, command)`, `Menu.setChecked(command, checked)` (overloads of the methods that take a
  command id; `commandItem`, `commandButton` and `setCommandChecked` are the same by name, for an argument that is a
  method call, whose type the overloads cannot select on): a menu item and a
  toolbar button with the same `Command` call the same closure. The event is a click of the primary button with no
  position (`clickCount` 1): a command carries no pointer details. Ids start at `first_command_id()` (1000000), in
  the order of registration. `Menu.followPreviewCommand(command)`, `Window.selectToolbarCommand(command)` and
  `Window.runScriptCommand(name, text, command)` (the command arrives when the run ends) take a `Command` too.
- `commandRange(count, handler) -> CommandRange` (`first`, `count`; `at(offset) -> Command`): `count` consecutive
  commands with one `Function<void, Reference<State>, i32>` handler, which gets the offset of the chosen one. The
  controls that take consecutive ids take the range: `Toolbar.commandSegments(titles, range)` (one segment per
  command) and `Menu.addRecentFileCommands(range) -> i32` (at most one recent file per command; the offset is the
  index `App.recentPath` takes).
- `onClick(button, handler)` (`PointerEvent`, as above); `onChange(checkBox, handler)`, `onChange(popup, handler)`,
  `onChange(itemList, handler)` (overloaded on the control; `onCheckBoxChange`, `onPopupChange` and `onListChange` are
  the same by name; `ChangeEvent`: `checked`, or `index`, the first selected row of a list or -1). For a control made after setup (a window built on first use),
  `onClickOf(find, handler)`, `onCheckBoxChangeOf`, `onPopupChangeOf` and `onListChangeOf(find, handler)` take a
  `find` closure (`Function<u64, Reference<State>>`) that gives the control's handle from the state when a control
  changes, 0 while there is none.
- `onMouseOver(widget, handler)`, `onMouseDown`, `onMouseUp` (`PointerEvent`) and `onKeyDown`, `onKeyUp`
  (`KeyEvent`, while the widget has focus) take any control or text view as a `Widget` (`button.widget()`,
  `textView.widget()`). The pointer events have a position from the widget's top left corner (a text view's visible
  part) and the modifiers; a press or release has its button and click count, the pointer entering has no button
  and `clickCount` 0. A text view keeps the keys it uses: its key handlers see only the others, such as Escape and
  Command combinations it has no binding for. Only widgets with such handlers are watched by the platform, and the
  last handler registered for an event of a widget is the one called. A whole click on a button calls its press,
  release and click handlers in that order.
- `onFirstFrame(handler)` (`Function<void, Reference<State>, Window>`) runs once, after the first window the app
  showed has been drawn, with that window: the place for launch work the first frame does not need, such as restoring
  the last session (PrimeScroll). A file the system asked the app to open at launch comes to `onOpenFile` before it.
  On a platform that cannot report the first frame (`PS_UI_FEATURE_FIRST_FRAME` of the C ABI) it runs before the
  first event. and `onTextChange(handler)` (`Function<void, Reference<State>, Window>`, for every
  window); without a close handler a close request closes the window. `onOpenFile(handler)` gets the path as a
  `String`. `onQuit(handler)` is a `Function<bool, Reference<State>>`: `run` returns when it gives `true`.
- `onTreeFile(handler)` (`Function<void, Reference<State>, String>`) runs when the user chooses a file in a folder tree
  (`App.folderTree`); the handler gets the file's path.
- `onDisplayClick(handler)` (`Function<void, Reference<State>, String>`) runs when the user clicks a box with an id of a
  display (`Window.developmentDisplay() -> Display`: `started()`, `clear()`, `setSize(width, height)`, `addBox(parent, x, y,
  width, height, color, id)`, `addLabel(parent, x, y, width, height, color, text)` and `addBadge(...)`, each add returning
  the node, or 0; native boxes, labels and badges in a scroll area in the window's development area, `color` a theme
  token such as the ones of the outline display description); the handler gets the box's id. `Display.areaWidth()` is the width of the
  display's area in layout units (0 for no display; reading it re-arms the `display_resize` event of a changed width, so a drag
  of the sidebar divider is one event); `TextView.gotoLine(line)`
  selects a line (from 1) and scrolls it into view. `TextView.firstLine()` is the line at the top of the visible text
  (1 for a view that is not shown or whose text fits) and `TextView.setFirstLine(line)` scrolls so that line is at the
  top, or as near as the text allows (a line past the last is the last; the selection and the text stay).
- `onProcessEvent(handler)` (`Function<void, Reference<State>, ProcessEvent>`) runs for the output and the end of the child
  processes `app.startProcess(program, arguments, folder, timeoutMs) -> Process` starts (`program` a path or a name looked
  up beside the app, `arguments` one argument per line, `folder` the working folder or "", `timeoutMs` 0 for no limit; the
  call returns at once and `started()` is false when it could not start). `ProcessEvent` has the `process` handle, `kind`
  (`ProcessEventKind.output` or `exit`), for output the `stream` (`ProcessStream.standardOutput`, `standardError`) and the
  `text` (a piece: join pieces before reading), for the end the `status` (exit code, or minus the signal) and `timedOut`.
  `Process` has `write(text)`, `closeInput()` and `stop()` (no exit event follows a stop). `BackgroundRun`
  (`stdlib/std/ui/native/background.prime`) wraps the common case: `start(app, program, arguments, folder, timeoutMs)`
  replaces a run in flight, `take(event)` collects the standard output of the run in flight, `latest()` is the output of
  the last run that ended with code 0 in time (a failing run leaves it), `runs` counts those runs, `failedLast`, `running()`,
  `cancel()` and `forget()`.
- `onFolderChange(handler)` (`Function<void, Reference<State>, FolderChange>`) runs for a file or folder created, changed or
  deleted under a folder that `app.watchFolder(path)` watches: `FolderChange` has the `watch` handle, `kind`
  (`FolderChangeKind.created`, `changed`, `deleted`) and the item's `path` (a `String` that starts with the path given to
  `watchFolder`). A program that holds a file open treats `created` like `changed` for it. The last handler registered is the
  one called (`PS_UI_FEATURE_FOLDER_WATCH` of the C ABI).
- `afterEvent(handler)` (`Function<bool, Reference<State>>`) runs after every event, whether a handler took it or
  not: the place to bring what the handlers changed on screen once. `run` returns when it gives `false`.
- `run` returns on a request to quit that no quit handler refuses, and after a close request when no window is open
  (with an `afterEvent` handler, when that gives `false` instead). Events without a handler are dropped. The last `onWindowClose`, `onTextChange`, `onOpenFile` or `onQuit` registered
  is the one called. `waitEvent` stays for programs with their own loop.

Example (`examples/native_ui/hello_button.prime`):
```
[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("Hello Button")}
  [Window] window{app.window("Hello", 320i32, 120i32)}
  [Button] hello{app.button("Say hello")}
  window.setContentWidget(hello.widget())
  [AppHandlers<Greeter> mut] handlers{AppHandlers<Greeter>{[state] Greeter{[button] hello}}}
  [mut] sayHello{[mut said{0i32}]([Reference<Greeter>] greeter, [PointerEvent] event) {
    said = said + 1i32
    greeter.say(greeting(said))
  }}
  handlers.onClick(hello, sayHello)
  window.show()
  app.run(handlers)
  return(0i32)
}
```

The closure is bound to a local before it is passed so the handler has a name; a lambda with any capture list, `mut`
captures included, can also be written in the call.

### Operating system (`/std/os`)

`import /std/os/*` gives a long-running program such as a server its configuration, a clock and a clean
stop. The functions are `[host]` calls answered by the POSIX shim `stdlib/std/os/os_posix.cpp`, linked into an
`--emit=optexe` program:

```bash
primec --emit=optexe server.prime -o server --link-arg stdlib/std/os/os_posix.cpp
```

On the VM, `primevm` and `primec --emit=vm` answer the file and environment functions themselves (`envOr`,
`fileSize`, `readFile`, `writeFileAtomic`, `makeDirectories`, `removeFile`) with the shim's results
(runtime/vm/src/VmOsHost.cpp). The clock, the stop signal, `logLine`, `randomBytes` and `runProcess` stay unbound there:
a program that calls one fails at that call with `unbound host function: <name>`. An embedding host
(`primec::embed::ScriptEngine`) binds none of them unless it binds them itself.

- `envOr(name, fallback) -> String`: the environment variable `name`, or `fallback` when it is not set.
- `monotonicMs() -> i64`: milliseconds on `CLOCK_MONOTONIC`; it never goes backwards and is not wall-clock time, so
  only differences mean anything (idle timeouts).
- `stopRequested() -> bool`: true once the process has received SIGTERM or SIGINT. The shim installs both handlers
  when the program starts; they set a flag and do not restart interrupted system calls (no `SA_RESTART`), so a
  blocking socket call returns `EINTR` and the loop around it can check the flag and stop.
- `logLine(line) -> i32`: writes the `String` `line` and a line feed to stderr in one go. stderr is not buffered,
  so a supervisor sees the line at once. Returns the bytes written, or -1.
- `cpuCount() -> i32`: how many processors are online, at least 1 (`sysconf(_SC_NPROCESSORS_ONLN)`): how many
  threads can run at once.
- `blockStopSignals() -> i32`: blocks SIGTERM and SIGINT on the calling thread and returns 0, or -100 - the error.
  A worker task calls it first, so a signal does not interrupt the worker's own reads and writes (`serveWorkers`
  does this for its workers). A signal that arrives before a worker has called it can be delivered to that worker;
  the flag is still set, and a loop that must see it at once watches `stopSignalFd()`.
- `stopSignalFd() -> i32`: a descriptor that is readable from the moment the process has received SIGTERM or
  SIGINT, and stays readable; a negative code when it cannot be opened. The signal handler writes to a pipe, so it
  does not matter which thread the signal was delivered to, or whether it arrived before the first call. A loop
  that waits in `/std/net` `poll` watches it while `stopRequested()` is false: a signal that arrives between the
  check and the wait then ends the wait at once. Do not read from it or close it.

- `randomHex(byteCount) -> String` (`heap_alloc`): `byteCount` random bytes, 1 to 64, as lower-case hex (twice as
  many digits), for example `randomHex(16)` is a 32-digit session id. The bytes come from the operating system's
  cryptographic generator (`getentropy`, which the shim calls in pieces of at most 256 bytes: it exists on macOS and on
  glibc 2.25 and later), so a value is fine for a session id or a CSRF token; the function is not a seeded generator
  and there is no `Random` struct. The result is an empty `String` when the call fails or `byteCount` is outside
  1..64. It takes `heap_alloc` (the other functions take none) because the result is built in a `String` on the
  heap. The host function is `ps_os_random_bytes(buffer, count) -> i32` (0, or -100 - errno). It runs on
  `--emit=optexe` with the shim; on the VM it is unbound (`unbound host function: ps_os_random_bytes (bytes, u64) ->
  i32`) until an embedder binds it, as tests/unit/runtime/test_vm_os_random.cpp does with a scripted source; the
  native and wasm backends refuse the program at compile time like any program that calls a host function.
- `fileSize(path) -> i64` (`file_read`): the size of the regular file `path` (a `String`), -1 for a file that is not
  regular (a directory), or -100 - errno.
- `readFile(path, out, maxBytes) -> i32` (`file_read`, `heap_alloc`): replaces the `String` `out` with the bytes of
  the file (binary safe). Returns 0, -2 when the file is over `maxBytes`, or the negative code of `fileSize` or
  -100 - errno of a failed read.

- `wallSeconds() -> i64`: seconds since 1970-01-01 UTC on the wall clock, which jumps when the clock is set: for the dates of
  a certificate, not for measuring time (`monotonicMs` does that). The shim calls `time(2)`.
- `writeFileAtomic(path, data, secret) -> i32` (`file_write`, `unsafe`): replaces the file `path` with the bytes of the
  `ReadSlice<u8>` `data` so that a reader sees the old contents or the new, never part of them (a file beside it is
  written, flushed with `fsync` and renamed over `path`). With `secret` true only the owner can read the file (mode 0600:
  a private key). Returns 0 or -100 - errno.
- `makeDirectories(path) -> i32` (`file_write`): makes the folder and the missing folders above it, readable by the owner
  only (mode 0700); 0 when the folder exists afterwards, or -100 - errno.
- `removeFile(path) -> i32` (`file_write`): deletes a file; 0 also when there was none, or -100 - errno.

The other functions take no effect, except `randomHex`, `readFile` and the file functions above. Like every host call they leave the deterministic subset of the language
(docs/spec/host-and-core-library.md), and a program that never calls them links without the shim. The VM and
`primevm` have no binding for them and report `unbound host function: ps_os_env_or ...`.

```prime
import /std/os/*
import /std/text/*

[return<int> effects(heap_alloc, io_out)]
main() {
  [String] port{envOr(stringFrom("PORT"), stringFrom("8080"))}
  [i64] start{monotonicMs()}
  print_line("serving")
  while(!stopRequested() && monotonicMs() - start < 1000i64) {
  }
  return(port.count())
}
```

### Network (`/std/net`)

`import /std/net/*` gives a server TCP sockets over IPv4 and a pipe to wake a thread that waits on them. The `std::net` functions call `[host]`
functions answered by the POSIX shim `stdlib/std/net/native/net_shim.cpp`, linked into an `--emit=optexe` program
(usually together with `/std/os`, whose stop flag ends the accept loop):

```bash
primec --emit=optexe server.prime -o server --link-arg stdlib/std/net/native/net_shim.cpp \
  --link-arg stdlib/std/os/os_posix.cpp
```

A socket is an `i32` descriptor. Byte buffers are a `vector<u8>` slice's `dataUnsafe()` followed by its `u64` length
(docs/spec/host-and-core-library.md, Byte buffers). Every call that can block takes `timeoutMs` (negative waits
forever), and every call returns a neutral negative code on failure instead of an errno, so the same checks work on
Linux and macOS:

| Code | Function | Meaning |
| --- | --- | --- |
| -1 | `timeoutCode()` | the call did not finish within `timeoutMs` |
| -2 | `closedCode()` | the peer closed or reset the connection (`ECONNRESET`, `EPIPE`, `ENOTCONN`, `ECONNABORTED`) |
| -3 | `againCode()` | the socket was not ready (`EAGAIN`) |
| -4 | `interruptedCode()` | a signal arrived (`EINTR`): with `/std/os` linked, check `stopRequested()` |
| -100 - errno | | anything else, for example -101 for `EPERM` when a sandbox forbids sockets |

- `listen(port, backlog) -> i32`: a listening socket on every interface (`SO_REUSEADDR`); port 0 picks a free port.
- `listenLoopback(port, backlog) -> i32`: the same on 127.0.0.1 only, for tests and local tools.
- `localPort(socket) -> i32`: the port a socket is bound to (the one picked for port 0).
- `accept(listener, timeoutMs) -> i32`: the next connection.
- `recv(socket, buffer, length, timeoutMs) -> i64`: reads up to `length` bytes; 0 means the peer closed.
- `recvInto(socket, buffer, timeoutMs) -> i64`, `sendFrom(socket, data, timeoutMs) -> i64` and
  `pollWatch(interest, timeoutMs) -> i32` are `recv`, `send` and `poll` over a `WriteSlice<u8>` / `ReadSlice<u8>` /
  `WriteSlice<u8>`: the length is the slice's count, so the pointer and the length cannot disagree, and a caller needs
  no `[unsafe]` or `dataUnsafe()`.
- `send(socket, data, length, timeoutMs) -> i64`: writes all `length` bytes; a timeout or signal after some bytes
  returns the count written so far. A peer that has gone gives `closedCode()`, never `SIGPIPE`.
- `poll(interest, length, timeoutMs) -> i32`: waits until one of the marked sockets is readable: a listener has a
  connection waiting, or a connection has data, end of input or an error. `interest` is a byte buffer with one byte
  per descriptor (`length` bytes); a nonzero byte at index fd watches fd. On return each watched byte is 2 when that
  socket is ready and 1 when it is not. Returns how many sockets are ready, `timeoutCode()` when none became ready in
  time, or `interruptedCode()` when a signal arrived.
- `close(socket) -> i32`: 0 or a negative code.
- `connectLoopback(port, timeoutMs) -> i32`: a client connection to 127.0.0.1, for tests and health checks.
- `connectHost(host, port, timeoutMs) -> i32`: a client connection to a DNS name or an address literal (`host` is
  `name.view().bytes()`). The name is resolved with the system resolver (`getaddrinfo`) on a helper thread, so the
  lookup ends at the deadline (`timeoutCode()`) or at the stop signal of `/std/os` (`interruptedCode()`) even when the
  resolver does not answer, and each address, IPv4 and IPv6, is tried in turn within the rest of the one `timeoutMs`.
  An address literal needs no lookup. Returns the socket, `resolveFailedCode()` (-8) when the name does not resolve, or
  the code of the last address that failed.
- `wakePipe() -> WakePipe`: a pipe with which one thread wakes another that waits in `poll`. `WakePipe` has two
  descriptors, `reader` and `writer`, both non-blocking; when opening fails, `reader` is the negative code. The
  waiting thread marks `reader` in its `poll` interest beside its sockets. Close both ends with `close`.
- `wake(writer) -> i32`: makes `reader` readable, from any thread. It never blocks, and wakes that have not been
  taken yet count as one. Returns 0 or a negative code.
- `takeWakes(reader)`: takes the pending wakes, so `reader` is readable again only after the next `wake`. Take them
  before looking at what the wake was about, so that a wake that arrives meanwhile is not lost.

The wrappers carry `effects(net_io)` (docs/spec/language-core.md, Effects); wasm and GLSL reject that effect. The
shim installs no signal handlers and keeps no state. The VM and `primevm` have no binding for the host functions and
report `unbound host function: net_listen ...`; native, wasm and GLSL reject host calls. POSIX only.

#### TLS (`/std/net/tls`)

`import /std/net/tls/*` (beside `/std/net/*`) adds server-side and client-side TLS over OpenSSL 3, the same library on every
platform. TLS 1.2 and 1.3 only, OpenSSL's default ciphers, ALPN `http/1.1`. The host side is
`stdlib/std/net/native/tls_shim.cpp`, linked with `net_shim.cpp` and the OpenSSL libraries into an `--emit=optexe`
program; `scripts/dev/openssl3_flags.sh` prints the `--link-arg` flags that find OpenSSL 3:

```bash
primec --emit=optexe server.prime -o server --link-arg stdlib/std/net/native/net_shim.cpp \
  --link-arg stdlib/std/net/native/tls_shim.cpp --link-arg stdlib/std/os/os_posix.cpp $(scripts/dev/openssl3_flags.sh)
```

The script looks at `$OPENSSL_PREFIX`, then Homebrew's `openssl@3` (it comes before `pkg-config` on purpose: on a
Mac `pkg-config` can name another OpenSSL formula, a 4.x one), then `pkg-config` (3 or newer on Linux). It says what it
looked for and exits 1 when OpenSSL 3 is missing, and `tls_shim.cpp` stops with an `#error` that names the missing
headers; nothing is installed or downloaded. The VM has no sockets of its own: an embedding that binds the `net_*`
and `tls_*` host functions (tests/unit/backend_host/test_tls.cpp binds the shims) runs the same program.

A server context holds a certificate chain and a key; a client context holds trusted certificate authorities. A
connection is a socket that has done the handshake. Both are small positive `i32` handles; a handle that was closed
answers `-100 - EBADF` instead of reaching freed memory. The codes are those of `/std/net` plus these:

| Code | Function | Meaning |
| --- | --- | --- |
| -5 | `handshakeFailedCode()` | the handshake failed: the peer spoke plain HTTP or another protocol, offered no TLS version or cipher in common, or sent a malformed message |
| -6 | `certificateRejectedCode()` | a certificate or key was rejected: not PEM, encrypted, not usable, or the key does not belong to the certificate |
| -7 | `tlsUnavailableCode()` | the program was linked without `tls_shim.cpp` (the stand-ins in `net_shim.cpp` answer this) |
| -9 | `certificateUntrustedCode()` | client: the server's certificate did not verify: no chain to a trusted authority, expired, not valid for a server |
| -10 | `hostnameMismatchCode()` | client: the certificate verified but is not valid for the name that was asked for |

- `tlsContext(certificatePem, keyPem) -> i32`: a context from PEM bytes (`ReadSlice<u8>`): the certificate chain, the
  server's certificate first, and the private key without a password. The bytes can come from a file
  (`/std/os` `readFile`) or from a certificate obtained at run time (ACME).
- `tlsReplaceCertificate(context, certificatePem, keyPem) -> i32`: swaps the certificate and key while connections are
  open. Handshakes that begin later use the new ones; connections that are open keep theirs; a rejected pair leaves the
  context as it was. Safe to call from any thread.
- `tlsFreeContext(context) -> i32`: releases a context; connections made from it stay valid.
- `tlsAccept(context, socket, timeoutMs) -> i32`: the handshake on an accepted socket, waiting at most `timeoutMs`.
  Returns the connection. On success the connection owns the socket (`tlsClose` closes it); on any failure, a timeout
  included, the socket is still the caller's to `close`. A plain-HTTP client gives `handshakeFailedCode()` at once, a
  client that closes without a word `closedCode()`.
- `tlsBegin(context, socket) -> i32` and `tlsHandshake(connection, timeoutMs) -> i32`: the two halves of `tlsAccept`,
  for a server that must not wait on one client. `tlsBegin` does no I/O and takes the socket (set to non-blocking).
  `tlsHandshake` returns 0 when established, `timeoutCode()` when the peer has not finished (the handshake keeps its
  place: call again, for example once `tlsSocket(connection)` is readable in `poll`), `handshakeFailedCode()` or
  `closedCode()`. After a failure call `tlsClose`.
- `tlsRecvInto(connection, buffer, timeoutMs) -> i64`, `tlsSendFrom(connection, data, timeoutMs) -> i64`: as `recvInto`
  and `sendFrom`: the count, 0 when the peer closed (close_notify, or the socket closed), or a negative code. A write
  that a timeout or signal stops returns the count written. No call raises `SIGPIPE`.
- `tlsPending(connection) -> i32`: 1 when `tlsRecvInto` can return data without waiting for the socket. `poll` on the
  socket does not see bytes OpenSSL has already read, so a server checks this before it waits.
- `tlsSocket(connection) -> i32`: the descriptor to watch with `poll`; do not read, write or close it.
- `tlsClose(connection) -> i32`: sends close_notify without waiting for the answer and closes the socket.

One connection has one user at a time; different threads may use different connections, and one context, at once.

**The client side.** A client verifies the server; there is no way to turn the check off.

- `tlsClientContext(authoritiesPem, systemRoots) -> i32`: a context that trusts the certificates in `authoritiesPem`
  (PEM text, one or more, or empty for none) and, when `systemRoots` is true, the system trust store as well: OpenSSL's
  default locations of the OpenSSL 3 the program links (Homebrew's `openssl@3` has its own `cert.pem`; a Linux
  package uses `/etc/ssl`), with `SSL_CERT_FILE` and `SSL_CERT_DIR` honoured. A context with neither trusts nobody.
  `certificateRejectedCode()` when the text holds no certificate. `tlsClientContextFromFile(path, systemRoots)` reads
  the authorities from a PEM file (an empty path means none). TLS 1.2 and 1.3 only; ALPN offers `http/1.1`.
- `tlsConnect(context, socket, serverName, timeoutMs) -> i32`: the client handshake on a connected socket
  (`connectHost`), waiting at most `timeoutMs`. The hello carries `serverName` (SNI), and the certificate must chain to
  an authority of the context and be valid for that name: a DNS name is matched against the certificate's DNS entries
  (wildcards as in RFC 6125), an IP address literal against its IP entries (and sent without SNI). On success the
  connection owns the socket, and `tlsRecvInto`, `tlsSendFrom` and `tlsClose` are the ones of the server side; on any
  failure the socket is still the caller's to `close`. A server that closes without close_notify reads as end of input.
  Failures are `certificateUntrustedCode()` or `hostnameMismatchCode()` for the certificate, `handshakeFailedCode()` for
  a peer that does not speak TLS, `closedCode()`, `timeoutCode()` or another negative code.

```
[i32] context{tlsClientContext(authorities.view().bytes(), true)}
[i32] socket{connectHost(host.view().bytes(), 443i32, 10000i32)}
[i32] connection{tlsConnect(context, socket, host.view().bytes(), 10000i32)}
```

A program that does not use TLS links without OpenSSL: `net_shim.cpp` defines every `tls_*` host function weakly,
answering `tlsUnavailableCode()`. An embedding that binds host functions to the VM binds the ones the program refers
to (`tls_client_context_new` and `tls_connect` for the client, `net_connect_host` for `connectHost`);
`tests/unit/backend_host/tls_test_support.h` binds the whole set.

`apps/http_hello/main.prime` is a complete server on `/std/http/server`: a `Router` behind
`withRequestLog`, served until SIGTERM, with the port and bind address taken from the environment.

```prime
import /std/collections/*
import /std/net/*

[unsafe return<int> effects(heap_alloc, net_io)]
main() {
  [i32] listener{listenLoopback(0i32, 4i32)}
  [i32] client{connectLoopback(localPort(listener), 1000i32)}
  [i32] server{accept(listener, 1000i32)}
  [vector<u8> mut] message{vector<u8>(104u8, 105u8)}
  [mut] outgoing{message.sliceMut(0i32, 2i32)}
  send(client, outgoing.dataUnsafe(), 2u64, 1000i32)
  [vector<u8> mut] inbox{vector<u8>(0u8, 0u8, 0u8, 0u8)}
  [mut] window{inbox.sliceMut(0i32, 4i32)}
  [i64] count{recv(server, window.dataUnsafe(), 4u64, 1000i32)}
  close(client)
  close(server)
  close(listener)
  return(convert<i32>(count))
}
```

### HTTP (`/std/http`)

`import /std/http/*` parses HTTP/1.1 requests and builds responses. It is pure code over bytes that have already
arrived, so it runs on the VM and every backend. The subset is deliberately small: bodies by `Content-Length` only,
no chunked encoding and no TLS; `Connection: keep-alive` and `close` are honored by the server (`/std/http/server`). Text parameters are
`StringView`s, and a string literal passes to one as it is: `request.header("Host")`, `response.text("ok",
"text/plain")` (docs/spec/strings-and-views.md, Current surface of the text view).

- `parseRequest(text, maxBodyBytes) -> Request` parses one request from the start of a `StringView`. The request's
  `outcome()` is 0 when it is complete (`isComplete()`), 1 when more bytes are needed (`needsMore()`), or the status
  to answer:
  - 400 for a malformed request line, header line or `Content-Length`;
  - 413 for a body over `maxBodyBytes`;
  - 501 for any `Transfer-Encoding`;
  - 505 for a version other than `HTTP/1.0` or `HTTP/1.1`.

  A request line that is already wrong is rejected before the head is complete. `length()` is how many bytes the
  complete request took; bytes after it are left alone.
- `parseRequestBytes(bytes, maxBodyBytes)` does the same over a `ReadSlice<u8>`, such as a receive buffer. Bytes that
  end inside a UTF-8 sequence need more; bytes that cannot be UTF-8 answer 400.
- `Request` is a carrier. Its fields are `StringView`s into the parsed bytes, so it allocates nothing and is valid
  while those bytes are:
  - `method`, `target`, `path` (the target before `?`), `query` (after it, without the `?`), `version` and `body`;
  - `headers`, the header lines as sent.
  - `route`, the pattern of the route that `Router.call` matched (see `pathParam` below); empty otherwise.

  `header(name)` gives the value of the first header with that name, compared ASCII case-insensitively, without
  surrounding white space, or an empty view when the header is absent. The other header accessors are
  `hasHeader(name)`, `headerCount()`, `headerName(i)` and `headerValue(i)`. Header lookups scan the header block; there
  is no header table.

  Cookies are read from the first `Cookie` header line (RFC 6265, section 4.2.1): `cookie(name) -> StringView` is the
  value of the first pair `name=value` whose name equals `name` (case-sensitive), or an empty view; `hasCookie(name)`
  tells an absent cookie from one with an empty value. Pairs are separated by `;` with white space around them; a pair
  without `=` or with an empty name is skipped, a value in double quotes loses them, and nothing is percent-decoded. The
  views point into the request, so nothing allocates. Writing a cookie is `Response.setCookie` (below).

  Query and form parameters are read the same way, by scanning:
  - `queryParam(name) -> String` gives the decoded value of the first parameter of `query` whose decoded name is
    `name`; `formParam(name) -> String` does the same over the body when it is a form. Parameters are separated by
    `&`; a parameter is `name=value` or a bare `name`, and its value is everything after the first `=`. Decoding
    turns `+` into a space and `%XX` (two hex digits of either case) into that byte, in names and values alike.
  - The value is always an owned `String`, also when nothing needed decoding: one return type is simpler than a view
    or a copy depending on the bytes, and a parameter value is small. It is valid after the request bytes are reused.
  - The value is empty when the parameter is missing, has no value (`a=` or `a`), holds a malformed escape (a `%` not
    followed by two hex digits) or decodes to bytes that are not UTF-8. Reading a parameter never faults.
  - `hasQueryParam(name)` and `hasFormParam(name)` tell a missing parameter from an empty one: they are true for `a=`
    and `a`, and for a parameter whose value is malformed. With repeated parameters (`?tag=a&tag=b`) `queryParam` and
    `formParam` give the first, as with headers.
  - All values of a name are read by count and index, like the header accessors: `queryParamCount(name) -> i32` and
    `queryParamAt(name, index) -> String`, and `formParamCount` and `formParamAt` for a form body. The index counts
    from 0 in the order sent; each call rescans the text and allocates only the returned `String`; an index that is
    out of range (negative or at least the count) gives an empty `String`, and a body that is not a form has count 0.
  - A body is a form when `isFormBody()`: its `Content-Type` is `application/x-www-form-urlencoded`, compared ASCII
    case-insensitively after dropping parameters such as `; charset=utf-8` and surrounding white space. For any other
    body `formParam` is empty and `hasFormParam` false. Multipart bodies are not decoded.

  ```prime
  [String] name{request.queryParam("name")}         // "/hello?name=Ada%20L" gives "Ada L"
  [String] title{request.formParam("title")}        // a body "title=Buy+milk" gives "Buy milk"
  [i32] tags{request.queryParamCount("tag")}        // "/p?tag=a&tag=b" gives 2
  [String] second{request.queryParamAt("tag", 1i32)} // and "b"
  ```
- `Response` is built by a handler and serialized by the server:
  - `status` is 200 unless set, and `body` is a `String`;
  - `header(name, value)` adds a header line, dropping CR and LF bytes so that a value cannot end the head;
  - `text(body, contentType)` replaces the body and adds `Content-Type`;
  - `html(page)` replaces the body with `page`, a `String` such as the `out` of a `/std/html` `Writer`, and adds
    `Content-Type: text/html; charset=utf-8`. It takes the `String` rather than the `Writer` so that `/std/http` does
    not depend on `/std/html` and a page can come from anywhere; the bytes are copied into the body, whose buffer is
    kept between requests;
  - `redirect(location)` answers 303 See Other with a `Location` header, the reply to a form POST that the browser
    follows with a GET (post/redirect/get); `redirect(status, location)` takes another status, such as 301, 302, 307
    or 308. Both empty the body, so the response serializes with `Content-Length: 0`;
  - `setCookie(name, value) -> bool` adds `Set-Cookie: name=value; Path=/; HttpOnly; SameSite=Lax`, and
    `setCookie(name, value, maxAgeSeconds) -> bool` adds `; Max-Age=<n>` after those attributes. `clearCookie(name) ->
    bool` adds the same cookie with an empty value and `Max-Age=0`, which tells the browser to drop it. These
    attributes are always written, and `; Secure` follows them when the server serves HTTPS (`Response.secure`, which
    `serve` and `serveWorkers` set when `ServerConfig.tls` is on and `secureCookies` is true; a response made by hand
    has it false; [HTTPS](#https-serverconfigtls) below). A call
    returns false and adds no header when the name is empty or holds `=`, when the name or the value holds a byte
    outside the cookie-octet set of RFC 6265 (controls, space, `"`, `,`, `;`, `\`, non-ASCII), or when
    `maxAgeSeconds` is negative; a handler therefore cannot add an attribute or split the header block. Each call
    adds a header line, so two cookies are two `Set-Cookie` lines;
  - `clear()` makes it an empty 200 again and keeps its buffers.

  `serialize()` gives the bytes to send: the status line with its reason phrase (`reasonPhrase(code)`, empty for codes
  it does not know), the header lines, `Content-Length`, `Connection: close`, a blank line and the body.
  `serializeConnection(true)` says `Connection: keep-alive` instead, for a connection that stays open (the
  `Content-Length` is what lets the client find the end of the body). `serializeReply(keepAlive, withBody)` is
  `serializeConnection(keepAlive)`, without the body bytes when `withBody` is false: `serve` and `serveWorkers` answer a
  `HEAD` request this way, so its head, `Content-Length` included, is the GET's. Statuses 1xx,
  204 and 304 get neither a `Content-Length` nor a body. `request.allowsReuse()` says whether the client allows
  another request on the connection: HTTP/1.1 does unless `Connection` lists `close`, HTTP/1.0 only when it lists
  `keep-alive`. `statusResponse(code)` is the bare answer to a rejected
  request.
- `Router` is a handler that dispatches to other handlers. Each route is a method, a pattern and a
  `RequestHandler`, the alias of `Function<void, Request, Reference<Response>>` that `/std/http` declares. A pattern is a prefix ending in `*`, which matches any path that
  starts with the text before the `*` (its other bytes, `:` included, are literal), or else a path whose segments
  (between `/`s) must match the request path's segments one for one: a `:name` segment matches any one non-empty
  segment, every other segment only itself. So `/todos/:id` matches `/todos/7` but not `/todos`, `/todos/` or
  `/todos/7/x`, and `/users/:user/posts/:post` matches `/users/ada/posts/3`. Routes are added with
  `get(pattern, handler)`, `post`, `put`, `delete` or `route(method, pattern, handler)`; the handler is a lambda, a
  struct with `call` or a named definition, converted to the `Function` where it is passed. `call(request,
  response)` runs the first route that matches, in the order the routes were added, so a literal `/todos/new` listed
  before `/todos/:id` wins for that path. A `HEAD` request that no `HEAD` route of its path matches runs the first
  `get` route of the path, and the server sends the answer without its body (RFC 9110 section 9.3.2);
  `routeMethodMatch(routeMethod, requestMethod)` is that rule (2 for the same method, 1 for a HEAD on a GET route, 0
  otherwise) and `readsResource(request)` is true for a GET or a HEAD. When none matches, the status is 405 if some
  route matches the path under another method, and 404 otherwise, for a HEAD too. `Router` has a `call` method, so it can be passed wherever a handler is
  expected, such as `serve`, middleware or a generic parameter.

  `request.pathParam(name)` is the request path's segment at the place of the `:name` segment, a `StringView` into the
  path as sent (not percent-decoded), or an empty view when the matched pattern has no such segment.
  `request.pathParamDecoded(name)` gives the same segment as an owned `String` with `%XX` decoded and `+` left alone (a
  `+` in a path is a literal plus, RFC 3986, unlike in a query); a `%` not followed by two hex digits, or bytes that are
  not UTF-8 after decoding, give an empty `String`, and `pathParam` still tells a missing segment. Before it calls
  the handler, `call` sets the request's `route` field to the matched pattern, and `pathParam` walks that pattern and
  the path again. The request is passed by value, so the handler gets its own copy with `route` set. Keeping the
  pattern rather than a table of captured segments keeps `Request` a small carrier of views with no limit on the
  number of parameters and nothing to copy per parameter; the pattern is a view into the program's string table, so
  it stays valid. `route` is empty outside a router, so `pathParam` is then empty; a router inside another router's
  handler sets it to its own pattern.

  ```prime
  [Router mut] router{Router{}}
  router.get("/health", []([Request] request, [Reference<Response>] response) {
    response.text("ok", "text/plain")
  })
  router.get("/todos/:id", []([Request] request, [Reference<Response>] response) {
    response.text(request.pathParam("id"), "text/plain")
  })
  router.call(request, location(response))
  ```
- `AppRouter<State>` is a `Router` that also holds the app's state and passes it to every handler, so routes can
  share and change it. Its `state` field is a `State`, set at construction (`AppRouter<TodoList>{[state]
  TodoList{}}`) and readable afterwards (`app.state`). Each route's handler is a
  `StateRequestHandler<State>`, the alias of `Function<void, Reference<State>, Request, Reference<Response>>`: the state comes first, as a reference to the
  router's own field. Routes are added and matched exactly as for `Router` (`get`, `post`, `put`, `delete`, `route`,
  the same patterns, 404 and 405, `pathParam`), and `AppRouter` has the same `call(request, response)`, so it is
  passed to `serve` or middleware as it is: `serve(withRequestLog(app), config)`.

  `app.view(pattern, handler)` registers a read-only GET route, which answers HEAD as well (`readsOnly` is true for
  both, so `serveWorkers` runs a HEAD on a view under the read lock): the handler is a `StateViewHandler<State>`, the alias of
  `Function<void, State, Request, Reference<Response>>`, so the state comes in as `[State] state`, a read-only
  borrow, not a `Reference<State>`. A request that a view matches is answered by the view before the `get` and other
  routes are tried (so a view wins over a `get` of the same pattern); a path that only a view has answers 405 to
  another method. `serve` runs a view as it runs any handler; `serveWorkers` runs it under the read lock, beside other
  views. A view cannot change the state: a write to a field of the `[State]` parameter, or a call of a `[mut]` method on it,
  is a compile error (docs/spec/value-lifecycle.md, Read-only roots).

  The state is a parameter rather than a capture because a handler stored in a `Function` cannot hold a `[ref]`
  capture (docs/spec/value-lifecycle.md, Lambdas): a closure that borrowed an outer `TodoList` could outlive it. A
  value capture would give each route its own copy, so a todo added by one route would be invisible to another. The
  router owns the one copy and lends it to the handler for the length of the call; the server calls one handler at
  a time (`serve` has one thread, `serveWorkers` holds the handler in an `RwLock` and runs `get`, `post`, `put`, `delete` and `route` handlers under its write lock), so that needs no locking. A handler registered with `view` is the exception: see below. Keeping the state in the router, rather than passing it to `serve` next to the router, keeps
  `serve` and middleware unchanged: they see one handler. `Router` stays as it is for handlers without state.

  ```prime
  [struct]
  Counter() {
    [i32 mut] clicks{0i32}
  }

  [AppRouter<Counter> mut] app{AppRouter<Counter>{[state] Counter{}}}
  app.post("/click", []([Reference<Counter>] counter, [Request] request, [Reference<Response>] response) {
    counter.clicks = counter.clicks + 1i32
    response.redirect("/")
  })
  ```

  A handler may declare the state and the response `mut` instead of `Reference<...>`: `[Counter mut] counter` and
  `[Response mut] response` bind to the same places (docs/spec/value-lifecycle.md, Function values).

  A lambda or a named definition converts to the handler `Function` at `get`, `post` and the others, as for
  `Router`: the implicit conversion happens at a method of a generic struct instance, whose parameter types are known
  once the struct is instantiated. `apps/todo_web/main.prime` is a whole app on it.
- `routeMatches(pattern, path)` tells whether a path matches a route pattern by the rules above, for page layers that
  keep their own route table, such as `WebApp<State>` of `/std/web`.
- A definition with plain struct parameters and a plain struct result (such as `parseRequest`) is one real call on the
  VM and under `--emit=optcpp`/`optexe` (docs/spec/vm-design.md, Real calls), so the number of call sites does not
  multiply the generated code.

### Web controls (`/std/web`)

`import /std/web/*` is the page layer over `/std/http` and `/std/html`: controls that take their handler closures
directly (docs/architecture/WebAppsPlan.md, principle 7). Code that uses it also imports `/std/html`, `/std/http` and
`/std/ui/events` for the types it names.

- `WebApp<State>` routes exactly as `AppRouter<State>` does: a `state` field set at construction
  (`WebApp<Greeter>{[state] Greeter{}}`), `get`, `post`, `put`, `delete` and `route` with handlers that take a
  `Reference<State>` first, the same patterns, 404 and 405, and `call(request, response)`, so it is passed to `serve`
  or middleware as it is. Moving an app from `AppRouter` to `WebApp` changes only the type.
- `app.button(id, title, handler)` registers a button and returns its `Control`. `handler` is a
  `Function<void, Reference<State>, PointerEvent>` (`/std/ui/events`): a lambda, a named definition or a closure
  bound to a local, which may hold `mut` captures of its own. The id names the generated route
  `POST /_on/<id>/click`; paths that start with `/_on/` belong to the controls and never reach the routes.
- A `Control` is the control's `id`, `title` and `target`, entries of the string table (`string`), and its `events`
  bits (see the handlers below), so it owns and borrows nothing and copies as three indices and an `i32`. A page
  route captures it by value (a `[hello]` capture list) or receives it as a parameter, and writes it with `hello.write(page)`
  (a `/std/html` `Writer`): `<form method="post" action="/_on/hello/click"><button type="submit">Say hello</button>
  </form>`, the title escaped. `clickRoute()` is the route as a `String`. `swapping(id)` returns the control with
  `target` set to a region's id (see Fragments below), and its form then carries `data-ps-target="id"`.
- A POST to a control's route calls its handler with the app's state and a `PointerEvent` of the `primary` button
  with `clickCount` 1, no modifiers and no position (`hasPosition` false): a form post carries none. It then answers
  303 to `backPath(request)`, the path and query of the request's `Referer` (the page the form was on) or `/` when
  there is none; only the path is kept, so the redirect stays on the server. Another method on a control's route is
  405 and a `/_on/` path no control has is 404.
- Each id is registered once. A second `button` with a taken id prints `duplicate control id: <id>` to stderr and
  stops the program (`panic`), at setup, before the server listens; the language has no error that `button` could
  return without every app writing `?` after each registration.

Controls are registered once, when the app is set up, never while a page renders: the closure lives in the app, so
its `mut` captures last from request to request, while a closure made during rendering would start again every
request. The page gets the control from registration, so a page can only write a control that has a handler. A
button that acts on one of many records, such as the Done button of each todo in `apps/todo_web`, is still a
form posting to a route with the record's id in its path: a control is one button with one handler.

```prime
[return<WebApp<Greeter>> effects(heap_alloc, io_err)]
hello_app() {
  [WebApp<Greeter> mut] app{WebApp<Greeter>{[state] Greeter{}}}
  [mut] sayHello{[mut said{0i32}]([Reference<Greeter>] greeter, [PointerEvent] event) {
    said = said + 1i32
    greeter.say(greeting(said))
  }}
  [Control] hello{app.button("hello", "Say hello", sayHello)}
  app.get("/", [hello]([Reference<Greeter>] greeter, [Request] request, [Reference<Response>] response) {
    response.html(greeting_page(greeter, hello))
  })
  return(app)
}
```

`WebApp` is its own type in its own module rather than more methods on `AppRouter`, so that `/std/http` keeps
depending on neither `/std/html` nor `/std/ui/events`, and the page layer, where routes, HTML and events meet, has one
place to grow (fragments and hover and key handlers, below). `apps/hello_button/main.prime` is a
whole app on it.

**Fragments.** A click can replace part of a page instead of loading the page again, with no JavaScript written by
the app (docs/architecture/WebAppsPlan.md, principle 4):

- `app.region(id, render)` registers a region. `id` is the id of the element that holds it, and `render` is a
  `Function<void, Reference<Writer>, Reference<State>>` that writes the element's contents from the state. The page
  writes the element and calls the same function inside it, so one function writes the region in the page and as a
  fragment, and the two cannot differ. A second `region` with a taken id prints `duplicate region id: <id>` and stops
  the program, as `button` does.
- A form names the region it replaces with `page.fragmentTarget(id)` (`/std/html`), which writes
  `data-ps-target="id"` on the form's start tag; a `Control` made with `swapping(id)` writes it on its own form.
- `writeFragmentScript(page)`, in the head, writes `<script src="/_web/app.js" defer></script>`
  (`fragmentScriptPath()`; the header's name is `fragmentHeader()`, and the script itself `fragmentScript()`). Paths that start
  with `/_web/` belong to the app: `GET /_web/app.js` answers the script as `text/javascript; charset=utf-8`, another
  method there is 405 and another path 404.
- The script handles the submit of a POST form that has `data-ps-target`: it stops the page load and posts the form's
  fields with `fetch`, as an urlencoded body, to the form's `action`, with the header `X-PrimeStruct-Fragment: <id>`
  and without following a redirect. An answer that carries the same header is a fragment: its body replaces the
  contents (`innerHTML`) of the element with that id. Any other answer (a redirect, an error, a failed connection)
  reloads the page, which then shows the state after the change. Requests go one at a time, so swaps land in the
  order the clicks were made; the forms inside a swapped region work again, because the script listens on the
  document.
- On the server, when a route or a control answers a request whose fragment header names a registered region with a
  303, the app replaces that answer with a 200: `Content-Type: text/html; charset=utf-8`,
  `X-PrimeStruct-Fragment: <id>` and the region's HTML from `render`. Handlers do not change: they make the change
  and redirect, as for a plain form, and the app turns the redirect into the fragment. Any other status, and a region
  id that no `region` registered, is sent as it is.
- Without the script (not loaded, blocked, or an old browser) the same forms post and redirect back, so every page
  works the same with a full load.

```prime
[effects(heap_alloc)]
write_todos([Reference<Writer>] page, [Reference<TodoList>] list) {
  for([i32 mut] index{0i32}; index < list.todos.count(); ++index) {
    write_todo(page, list.todos[index])            // each todo's forms call page.fragmentTarget("todos")
  }
}

app.region("todos", write_todos)                   // at setup; the page writes <ul id="todos"> around write_todos
```

The region's id travels in the request, rather than in a table from route to region in the app, so that any POST
route can answer a fragment, such as the Done button of each todo in `apps/todo_web`, which is an ordinary
route with the todo's id in its path rather than a control. Turning the redirect into the fragment, rather than
letting handlers answer fragments themselves, keeps one handler for the plain form and the script. `render` writes
the contents rather than the element, so the page chooses the element (a `ul` for a list) and the function needs no
id. There is no client-side state or templating: the server writes all HTML, and the script only moves it.

The script is the fixed asset `stdlib/std/web/app.js`. The program carries the same bytes in a raw literal
(`stdlib/std/web/fragment_script.prime`), so a server binary reads no file to serve it. Its budget is **5120 bytes**
(5 KB), unminified and with its comments; it is 4914 bytes, of which the fragment part is about 1.5 KB and the
events below the rest. `tests/unit/backend_host/test_web.cpp` checks the budget and that the literal holds the
asset's bytes, and the todo_web loopback test that the server sends them.

**Hover, press, release and key handlers.** A control takes the other handlers of principle 7 too, registered at
setup like its click:

- `app.onMouseOver(control, handler)`, `onMouseDown` and `onMouseUp` take a
  `Function<void, Reference<State>, PointerEvent>`; `app.onKeyDown(control, handler)` and `onKeyUp` take a
  `Function<void, Reference<State>, KeyEvent>`. `control` is the `[Control mut]` that `button` returned: each
  registration adds the event to its `events` bits (`Control.mouseOverEvent` 1, `mouseDownEvent` 2, `mouseUpEvent` 4,
  `keyDownEvent` 8, `keyUpEvent` 16), so the page writes the control after its handlers are registered. A second
  handler for one event of a control prints `duplicate handler: <id> <event>`, and a control of another app
  `unknown control: <id>`; both stop the program.
- A control with events writes `data-ps-id="<id>"` and `data-ps-on="mouseover mousedown ..."` on its button, and
  `tabindex="0"` when it has a key handler, because some browsers leave a button out of the keyboard focus order.
- These events have no HTML-only form: only the fragment script sends them, each as a POST to
  `/_on/<id>/<event>` (`mouseover`, `mousedown`, `mouseup`, `keydown`, `keyup`) with an urlencoded body and, when the
  control's form has `data-ps-target`, the fragment header naming that region. The app decodes the body
  (`pointerEventOf(request)`, `keyEventOf(request)`), calls the handler and answers as for a click: 303 to the page,
  or the region's fragment when the request names one. A control without a region therefore reloads its page after
  each event, so a control that reacts to hover or keys should swap a region.

  | Event | Body | Decoded as |
  | --- | --- | --- |
  | `mouseover` | `button=-1&x=12&y=5&modifiers=0` | `PointerEvent`, `button` `none`, `clickCount` 0 |
  | `mousedown`, `mouseup` | `button=1&x=3&y=4&modifiers=9` | `button` -1 none, 0 primary, 1 secondary, 2 middle |
  | `keydown`, `keyup` | `key=97&repeat=1&modifiers=1` | `KeyEvent`: `Key{[code] key}`, `isRepeat` when `repeat` is 1 |

  `x` and `y` are the pointer's position in the control's box from its top left corner, rounded to whole pixels;
  `hasPosition` is true when `x` is present. `modifiers` holds the bits of `Modifiers` (1 shift, 2 control, 4 alt,
  8 meta). `key` is the code point of a key that types one character, or a named key's code (`Enter` -1 through
  `PageDown` -13); the script sends no event for other keys, such as a modifier pressed alone, or for a pointer
  button other than the three. A field that is missing takes the value of `PointerEvent{}` or `KeyEvent{}`.
- **Round trips.** Every event is a request and an answer, so the script keeps them few: the pointer must rest on a
  control for 100 ms before one `mouseover` is sent, and leaving it sooner sends nothing (moves within the control send
  nothing either). Requests go one at a time, as for clicks. Hover that only changes how a control looks, such as a
  highlight, belongs in CSS (`:hover`), which costs no request; a hover handler is for a change of the app's state.
- **Focus.** Key events go to the focused control only: the script reads `document.activeElement`, and a press on a
  control with key handlers focuses it, since some browsers do not focus a clicked button. When a swap replaces the
  focused control, the new control with the same `data-ps-id` gets the focus back, so typing continues.

```prime
[Control mut] pad{app.button("pad", "Pad", on_click).swapping("pad")}
app.onMouseOver(pad, show_hint)                    // ([Reference<Pad>] pad, [PointerEvent] event)
app.onKeyDown(pad, move_cursor)                    // ([Reference<Pad>] pad, [KeyEvent] event), while focused
```

### HTTP server (`/std/http/server`)

`import /std/http/server/*` runs the request loop over `/std/net`. It needs both shims at link time:

```bash
primec --emit=optexe app.prime -o app --link-arg stdlib/std/net/native/net_shim.cpp \
  --link-arg stdlib/std/os/os_posix.cpp
```

- `serve(handler, config) -> Result<ServeError>` serves until the process receives SIGTERM or SIGINT (`/std/os`
  `stopRequested()`), then returns `Result.ok()`.
- `serveUntil(handler, config, stop)` serves until `stop()`, any callable returning `bool`, is true.
- `serveWorkers(handler, config)` and `serveWorkersUntil(handler, config, stop)` are the same server on several
  threads ([Workers](#workers-serveworkers) below).
- **Handlers:** `handler` is any callable taking `(Request, Reference<Response>)`, such as a lambda, a struct with
  `call`, a `Router`, an `AppRouter` or a middleware closure. It is a generic parameter, so the call is direct and the
  handler keeps its state between requests.
- **The loop** of `serve` is single-threaded. It waits with `poll` on the listener and every open connection together and
  serves whichever is ready, so a client that connects and sends nothing (a browser's spare connection) or sends
  slowly holds only its own slot:
  1. Wait until a socket is ready or the first deadline passes, at most `acceptTimeoutMs`. That bounds how long the
     stop condition goes unchecked; a signal also ends the wait at once.
  2. Accept a waiting connection into a free slot. Up to `maxConnections` are open at once; while all are, new
     connections wait in the listen backlog until a slot frees (they are not answered 503).
  3. Read what has arrived on a ready connection until `parseRequestBytes` says the request is complete or
     rejected. The whole request must arrive within `readTimeoutMs` of the accept, and a client that is closed,
     silent or too slow is dropped without an answer.
  4. Call the handler with a cleared `Response` and write the response. Writing blocks the loop, for at most
     `writeTimeoutMs`; a response that fits in the socket's send buffer, as most do, is written at once.
  5. Keep the connection or close it (persistent connections). The response says `Connection: keep-alive` and the
     slot goes back to waiting for the next request when `keepAlive` is set, the client allows it
     (`request.allowsReuse()`), fewer than `maxRequestsPerConnection` requests have been answered on it and no byte
     followed the request; otherwise it says `Connection: close` and the connection closes after it. A pipelined
     request (bytes after the first request) is therefore not answered: the client sees the close and resends. A
     kept connection waits at most `keepAliveTimeoutMs` for its next request (on `monotonicMs()`, so a test drives
     it with a scripted clock) and is closed silently when that passes; once the first bytes of the next request
     arrive, `readTimeoutMs` applies to the whole request again. An idle connection holds a slot of
     `maxConnections`. A rejected request (400, 413, 501, 505) always closes.
- **Rejected requests** get a bare status (`statusResponse`) and never reach the handler: 400, 413, 501 and 505, plus
  413 for a request that does not fit in `maxRequestBytes`. The connection keeps its slot and its input is read and
  discarded until it pauses for 50 ms (at most 8 rounds), so the client sees the answer rather than a reset.
- **Memory:** each slot has its own `maxRequestBytes` buffer, allocated the first time the slot is used, so the
  buffers take at most `maxConnections * maxRequestBytes` (1 MiB with the defaults).
- **`ServerConfig`** fields and their defaults:
  - `port{8080}`; 0 picks a free port;
  - `backlog{64}`;
  - `maxRequestBytes{65536}`, the buffer that holds the head and body together;
  - `acceptTimeoutMs{500}`, `readTimeoutMs{5000}` and `writeTimeoutMs{5000}`;
  - `loopbackOnly{false}`, which listens on 127.0.0.1 only;
  - `announce{true}`, which prints `listening on <port>` to stderr once listening;
  - `maxConnections{16}`, how many connections are open at once (a value below 1 means 1);
  - `keepAlive{true}`, whether a connection may stay open for more requests; `maxRequestsPerConnection{1000}`, how many
    requests one connection carries (0: no cap); `keepAliveTimeoutMs{5000}`, how long an answered connection waits
    for its next request;
  - `workers{0}`, how many worker tasks `serveWorkers` starts: 0 means one per processor (`/std/os` `cpuCount()`),
    and at most 64 are started. `serve` ignores it.
- **Middleware:** `withRequestLog(next)` wraps any handler in a `RequestLog<Next>` and logs `METHOD target STATUS Nms`
  for each request through `logLine`. Middleware is a generic struct with a `call`, so wrapping is zero-cost and
  composes: `serve(withRequestLog(router), config)`. A `RequestLog` forwards `readsOnly` and `callView` (below) to
  its `next`, so a view stays a view behind it. A middleware chain may also be erased into a
  `Function` (a closure that holds a `Function`: docs/spec/value-lifecycle.md, Function values), which costs a heap
  block per layer, and then it writes.
- **`ServeError`:** the only error is failing to listen. Its `code` is the `/std/net` code, and `why()` names the
  common causes (sockets not permitted, port in use).
- **Checking the result:** use `serve(...)?` in a `main` with `on_error<ServeError, handler>`; the handler prints
  `err.why()` and `main` exits with the error code.

```prime
import /std/http/*
import /std/http/server/*
import /std/text/view/*

[effects(io_err)]
log_serve_error([ServeError] err) {
  print_line_error(err.why())
}

[return<int> effects(heap_alloc, io_err, net_io, file_read) on_error<ServeError, log_serve_error>]
main() {
  [Router mut] router{Router{}}
  router.get("/", []([Request] request, [Reference<Response>] response) {
    response.text("hello\n", "text/plain")
  })
  serve(withRequestLog(router), ServerConfig{[port] 8080i32})?
  return(0i32)
}
```

#### Workers (`serveWorkers`)

`serveWorkers(handler, config) -> Result<ServeError>` serves like `serve`, with `config.workers` worker tasks beside
the loop; `serveWorkersUntil(handler, config, stop)` is its `serveUntil`. Both need
`effects(net_io, heap_alloc, io_err, task, lock, channel, atomic)`. A task is a thread on `optexe`. The VM has no
sockets, so `primevm` and `primec --emit=vm` report `unbound host function: net_listen ...`; an embedder that binds
the `/std/net` and `/std/os` host functions runs the server on the VM's tasks (see Workers on the VM below).

- **The loop** only accepts and watches: it polls the listener, the open connections and a wake pipe (`/std/net`
  `wakePipe`). A new connection goes straight to the workers over a `Channel`, and so does a watched connection
  that becomes readable. A worker that closes a connection does not wake the loop, which takes the slot back on its
  next round and asks to be woken only while every slot is taken. The loop never
  waits for a worker, so a full set of busy workers does not stop it from accepting or from seeing the stop condition.
- **A worker** reads what has arrived on the connection. A request that has not arrived yet or is incomplete goes
  back to the loop to be watched again, so a client that stalls in the middle of a request holds its slot and never a worker. A complete request is
  answered by that worker: it calls the handler, serializes the response, writes it (at most `writeTimeoutMs`) and
  then closes the connection or, when it is kept alive (step 5 of the `serve` loop), hands it back to the loop, which
  watches it for the next request until `keepAliveTimeoutMs`; a worker also closes instead of keeping once the server
  is stopping. Rejected requests get the same bare status as under `serve` and are drained by the loop.
- **The handler runs inside an `RwLock`.** The handler moves into an `RwLock<Handler>` (`/std/sync`; the workers are
  generic over `Handler`). A request for which `readsOnly(handler, request)` is true is answered by
  `callView(handler, request, response)` inside `read`, any number at a time; every other request calls the
  handler inside `write`, one at a time. `readsOnly` and `callView` are overloads in `/std/http`: the generic
  default says `false` (a lambda, a `Router`, middleware that does not forward), and `AppRouter<State>`, `WebApp<State>`
  and `RequestLog<Next>` have their own, so `AppRouter.view` and `WebApp.view` handlers are the ones that read.
  A `Router`, `AppRouter<State>` or `WebApp<State>` therefore keeps plain state with no locking of its own, and its
  `get`, `post` and other handlers are written exactly as for `serve`. Receiving, parsing, serializing and sending
  run in parallel, and so do the views; the other handlers, building their page's HTML included, do not. A view
  handler is a `Function`, whose `call` needs a mutable place, so each request calls its own clone of the stored
  one: one small heap block per request. A request that no view answers takes the read lock once to ask
  `readsOnly` and then the write lock.
- **The handler must be sendable**, because the tasks share it: an app whose state holds a `Pointer` or a
  `StringView` is rejected where the server hands it to its workers, with the path to the field: ``spawn argument
  `app` of ... is not sendable: field `value` of RwLock<WebApp<Borrowed>>, field `state` of WebApp<Borrowed>, field
  `bytes` of Borrowed is Pointer<u8>``.
- **Stopping:** when `stop()` is true the loop stops listening, closes the connections that wait for input and
  ends the workers; each worker finishes the request it is answering, and a connection still queued for a worker is
  closed unanswered. Then the call returns `Result.ok()`. The loop watches `/std/os` `stopSignalFd()` beside its
  sockets, so `serveWorkers` sees SIGTERM or SIGINT at once: whichever thread takes the signal, also while the
  workers are still starting, and also between the loop's check of `stop()` and its wait.
- **Errors:** failing to listen or to open the wake pipe is the `ServeError`, returned before any worker starts.
- **Memory:** the request buffers of all slots are one block of `maxConnections * maxRequestBytes` bytes,
  allocated when the server starts (`serve` allocates each slot's buffer on first use). Each worker also keeps one
  block of `maxRequestBytes`, in which it parses a copy of the request, and one `Response`.
- **Workers on the VM:** a host function that takes a `Pointer<u8>` buffer and its `u64` length is bound on the VM
  like any other: the VM passes the host a `uint8_t *` to the first of the `length` bytes after checking that they
  lie in one live byte region, as `optexe` does (address 0 with length 0 is null; anything else is the fault `invalid
  byte pointer passed to host function`). `Script::bind` has no host type for a buffer, so a test or tool that
  answers `/std/net` binds `VmHostFunctions` directly. `tests/unit/runtime/test_vm_serve_workers.cpp` answers the
  calls the server makes from a scripted net (a fixed list of connections and their request bytes; it records what
  the server sends; no ports, real clock or sleeps; its clock is a number that a `poll` finding nothing ready
  advances by its timeout, which is how the idle timeout runs out) and serves five requests with 2 workers on the eager schedule,
  schedule seeds 1 to 3 and task threads, with the same responses and counter each time; a `/std/net` function it
  does not bind is reported as `unbound host function: <name>`. On the deterministic scheduler the loop must give a
  worker a chance to run, which a host `poll` cannot (a host call never yields, and without a seed only a spawn, a
  wait, a block and a task's end switch tasks): the test's stop condition waits on a `Channel` the handler fills
  whenever the last `poll` found nothing ready. Real sockets on the VM are not provided.

```prime
import /std/http/*
import /std/http/server/*
import /std/text/*
import /std/text/view/*

[struct]
Counter() {
  [i64 mut] hits{0i64}
}

[effects(io_err)]
log_serve_error([ServeError] err) {
  print_line_error(err.why())
}

[effects(heap_alloc)]
count_hit([Reference<Counter>] counter, [Request] request, [Reference<Response>] response) {
  counter.hits = counter.hits + 1i64
  response.body.appendI64(counter.hits)
}

[return<int> effects(heap_alloc, io_err, net_io, file_read, task, lock, channel, atomic) on_error<ServeError, log_serve_error>]
main() {
  [AppRouter<Counter> mut] app{AppRouter<Counter>{[state] Counter{}}}
  app.post("/hit", count_hit)
  serveWorkers(withRequestLog(app), ServerConfig{[port] 8080i32, [workers] 4i32})?
  return(0i32)
}
```

#### HTTPS (`ServerConfig.tls`)

`serve`, `serveUntil`, `serveWorkers` and `serveWorkersUntil` speak HTTPS when `ServerConfig.tls` holds a TLS context of
`/std/net/tls` ([TLS](#tls-stdnettls)). The handler, the routers and the apps are unchanged: `WebApp<State>` and
`AppRouter<State>` need only the config.

```
[ServerConfig] config{ServerConfig{[port] 8443i32, [tls] tlsContextFromFiles(certificate, key), [hstsSeconds] 31536000i32,
                                   [redirectPort] 8080i32}}
serveWorkers(withRequestLog(app), config)?
```

- `tls{0}`: 0 serves plain HTTP; a positive value is a context (`tlsContext`, `tlsContextFromFiles`); a negative value is
  the code of a context that could not be made, which `serve` returns as its `ServeError` before it listens, so
  `[tls] tlsContextFromFiles(...)` needs no check (`why()` says "the certificate or key was rejected" for -6, "the
  certificate or key file was not found" for -102 and "linked without tls_shim.cpp" for -7). The server does not free
  the context, and a certificate swapped in with `tlsReplaceCertificate` reaches the next handshake: this is where a
  certificate source that renews (ACME) plugs in, with no other change to the config.
- **The handshake runs where the request read runs.** Under `serve` a new connection takes a slot like any other and
  `tlsBegin` plus a non-waiting `tlsHandshake` run when the slot is first ready to read; under `serveWorkers` the
  poller hands the new connection to a worker, which does the same. A client that has not sent its hello (or has sent
  half of it) costs the try that found it unready and then holds only its slot, which the poll watches again, until
  `readTimeoutMs` after the accept; a client that speaks plain HTTP to the HTTPS port fails the handshake and is
  closed. The accept loop never handshakes and never waits.
- **Keep-alive works as over plain HTTP** (same `keepAlive`, `maxRequestsPerConnection` and `keepAliveTimeoutMs`); a
  request is read again at once while the TLS connection holds decrypted bytes (`tlsPending`), because `poll` on the
  socket does not see them, and a connection with decrypted bytes left after a response is not kept (a pipelined
  request is closed as over plain HTTP). A closing connection sends close_notify.
- `hstsSeconds{0}`: when positive, every response carries `Strict-Transport-Security: max-age=<n>`. It is not sent
  on the redirect, because browsers ignore HSTS received over plain HTTP.
- `secureCookies{true}`: `Response.setCookie` adds `; Secure` while TLS is on.
- **The redirect listener:** with `tls` on, `redirectPort{-1}` (a port; 0 picks a free one, announced as `redirecting
  on <port>`) opens a plain-HTTP listener that is polled with the others (under `serveWorkers` it is accepted by the
  poller and answered by a worker, so it never blocks either). Every request on it is answered `301 Moved
  Permanently` with `Location: https://<Host without its port>[:port]<target>` and `Content-Length: 0`, and a request
  without a `Host` gets 400. The port is `publicPort{0}`, which defaults to the port the server listens on and is left
  out when it is 443. It holds a slot of `maxConnections` while a visitor is connected.
- `acmeChallenges{""}`: a folder (`String`). The redirect listener answers `GET /.well-known/acme-challenge/<token>` from
  it before it redirects anything: 200 with the text of the file `<folder>/<token>` (`Content-Type:
  application/octet-stream`), or 404 when the token is not a valid one (1 to 128 letters, digits, `-` and `_`: nothing else
  is ever joined to the folder) or has no file. It reads the file for each request, so a challenge that the ACME manager
  publishes or withdraws while the server runs is seen at once. Empty answers no challenge. This is the HTTP-01 answer of
  [ACME](#acme-stdacme) (`AcmeConfig.stateFolder` + `/challenges`). Because the listener reads files, `serve` and the
  other three functions need `effects(file_read)` among the effects of the caller.
- `listener{-1}` and `redirectListener{-1}`: descriptors of sockets that are already listening, served instead of
  listening on `port` and `redirectPort`; the server closes them when it stops. A supervisor that hands over a socket
  and a test that must know its port use them.

Linking: `/std/http/server` refers to the `tls_*` host functions, so `net_shim.cpp` carries weak stand-ins that answer
`tlsUnavailableCode()` (-7). A program that never sets `tls` links with `net_shim.cpp` and `os_posix.cpp` alone and
needs no OpenSSL; one that serves HTTPS adds `tls_shim.cpp` and the flags of `scripts/dev/openssl3_flags.sh`, whose real
functions replace the stand-ins. The VM runs `serve` over HTTPS when the embedding binds the `net_*`, `tls_*` and
`/std/os` host functions (tests/unit/backend_host/test_https.cpp does); its `serveWorkers` tasks are cooperative, so a
poller that waits on a real socket never lets a worker run, and the worker loop over sockets is for optexe.
`apps/todo_web` and `apps/hello_button` serve HTTPS when `TLS_CERT_FILE` and `TLS_KEY_FILE` name PEM
files (`REDIRECT_PORT` adds the redirect listener).

#### HTTPS client (`/std/http/client`)

`import /std/http/client/*` is a minimal HTTPS client on `/std/net/tls`: one request on one connection that is closed
afterwards, no pooling, no redirects, no cookies, no HTTP/2. Build with the shims and OpenSSL as for TLS above (the
[ACME client](#acme-stdacme) uses it).

```
[ClientConfig mut] config{ClientConfig{}}
[ClientResponse] page{https_get(config, "example.org", 443i32, "/index.html")}
if(page.succeeded() && page.status == 200i32) {
  print_line(page.body.view())
}
```

- `ClientConfig`: `authoritiesFile{""}` (a PEM file with extra authorities to trust, such as a test server's CA),
  `systemRoots{true}`, `timeoutMs{30000}` (each step: connect, handshake, one read or write), `maxBodyBytes{16 MiB}`,
  `maxHeadBytes{64 KiB}`.
- `ClientRequest`: `method`, `host` (the name the certificate must be valid for, and the `Host` header), `port{443}`,
  `target`, `address` (where to connect when it is not `host`), `body`, and `header(name, value)` (CR and LF bytes are
  dropped). `client_request(method, host, port, target)` makes one. The client writes `Host`, `Connection: close`,
  `Accept-Encoding: identity` and, for a body or a POST or PUT, `Content-Length`.
- `https_request(config, request)`, `https_get(config, host, port, target)` and `https_post(config, host, port, target,
  contentType, body)` return a `ClientResponse`: `status` (0 when none was read), `error` (0, or a negative code),
  `headerLines` (the lines after the status line), `body`, `succeeded()` and `header(name)` (first match, ASCII
  case-insensitive, trimmed; empty when absent). The body ends at `Content-Length`, at the last chunk of `Transfer-Encoding:
  chunked` (extensions and trailers are skipped), or at the end of the connection; a HEAD, 1xx, 204 or 304 answer has none.
- Errors are the codes of `/std/net` and `/std/net/tls` (`resolveFailedCode()`, `timeoutCode()`, `closedCode()`,
  `certificateUntrustedCode()`, `hostnameMismatchCode()`, `tlsUnavailableCode()`, ...) or `clientInvalidResponseCode()`
  (-20: not HTTP/1.x, bad framing, or a connection that ended inside a framed body), `clientTooLargeCode()` (-21) and
  `clientInvalidRequestCode()` (-22: an empty method, host or target, or one with a space or control byte, or a bad port).
  A redirect is an answer like any other: read `Location` and ask again.

### ACME (`/std/acme`)

An app that is given its domain names gets and renews its Let's Encrypt certificates itself (RFC 8555, HTTP-01, ECDSA
P-256 keys through OpenSSL 3), and swaps a renewed certificate into the running server without a restart. Four modules:
`import /std/acme/*` (the challenge store), `/std/acme/crypto/*` (keys, signatures, requests), `/std/acme/client/*` (the
protocol, one `AcmeClient`) and `/std/acme/manager/*` (the lifecycle). An app imports `/std/acme/*` and
`/std/acme/manager/*`. Build with the net, TLS and ACME shims, `os_posix.cpp` and OpenSSL:

```bash
primec --emit=optexe app.prime -o app --link-arg stdlib/std/net/native/net_shim.cpp \
  --link-arg stdlib/std/net/native/tls_shim.cpp --link-arg stdlib/std/net/native/acme_shim.cpp \
  --link-arg stdlib/std/os/os_posix.cpp $(scripts/dev/openssl3_flags.sh)
```

**Staging first.** `AcmeConfig` talks to Let's Encrypt's *staging* directory unless `directoryUrl` says otherwise:
staging certificates are not trusted by browsers, but its rate limits are loose, so a mistake costs nothing. Check that
one is issued and renewed, then set `directoryUrl{acme_production_directory()}`. The terms of service of the authority
must be read and agreed to with `termsOfServiceAgreed{true}`; without it `acme_context` fails with
`acmeTermsNotAgreedCode()` (-35) and `problem` holds the terms URL.

```
import /std/acme/*
import /std/acme/manager/*
import /std/http/*
import /std/http/server/*
import /std/net/*
import /std/os/*
import /std/text/*
import /std/text/view/*

[return<int> effects(heap_alloc, io_err, net_io, file_read, file_write, task, lock, channel, atomic) on_error<ServeError, log_serve_error>]
main() {
  [AcmeConfig mut] acme{acme_config("example.org,www.example.org", "admin@example.org", "/var/lib/myapp/acme")}
  acme.termsOfServiceAgreed = true
  // Port 80 for the authority's challenge, answered by the manager while there is no server yet.
  [i32] challenges{listen(80i32, 16i32)}
  acme.challengeListener = challenges
  [i32] context{acme_context(acme)}
  close(challenges)
  acme.challengeListener = -1i32
  [AppRouter<Counter> mut] app{AppRouter<Counter>{[state] Counter{}}}
  // The server answers HTTPS on 443, and plain HTTP on 80: challenges from the folder, a redirect for the rest.
  [ServerConfig] config{ServerConfig{[port] 443i32, [tls] context, [redirectPort] 80i32, [hstsSeconds] 31536000i32,
                                     [acmeChallenges] acme_challenge_folder(acme)}}
  [Task<void>] renewals{[spawn] acme_renew_loop(acme, context)}
  serveWorkers(withRequestLog(app), config)?
  wait(renewals)
  return(0i32)
}
```

- `acme_config(domains, contact, stateFolder) -> AcmeConfig`: `domains` is a comma separated list of DNS names (the first
  is the certificate's common name; letters, digits, dots, hyphens and a leading `*.` only), `contact` an e-mail address the
  authority may warn (empty for none). Fields to set after: `directoryUrl` (empty is staging), `termsOfServiceAgreed`,
  `challengeFolder` (empty is `<stateFolder>/challenges`), `challengeListener` (below), `authoritiesFile` and
  `systemRoots` (the trust for the authority's own HTTPS: a test authority's CA), `timeoutMs{30000}` (each request),
  `pollIntervalMs{1000}` and `validationTimeoutMs{120000}` (how long to wait for a name or an order), `checkIntervalMs{3600000}`
  (how often `acme_renew_loop` looks at the clock).
- **State folder.** `account.key.pem` (the account's ECDSA P-256 key, made on first use, mode 0600) and `server.pem` (the
  certificate's private key and its chain in one file, replaced atomically, mode 0600, so a restart never sees a key that
  does not belong to the chain). The folder is made when it does not exist. Keep it on persistent storage: a restart then
  reuses the certificate and the account instead of ordering again (Let's Encrypt limits orders).
- `acme_context(config) -> i32`: the TLS context for `ServerConfig.tls`. It loads `server.pem` and uses it while it covers
  every configured name, has not expired and is before two thirds of its lifetime; otherwise it orders a new certificate
  (`acme_order`), and when that fails but the stored one is still in date it logs the failure and uses the stored one. A
  negative result is the code of the failed step (below) or `certificateRejectedCode()`.
- `acme_order(config) -> AcmeCertificate`: the whole of RFC 8555 for HTTP-01: directory, account (found by its key, or made),
  order, one challenge per name (answer published in the challenge folder, the authority told it is ready, the
  authorization polled until valid), finalize with a request signed by a new certificate key, download, check that the
  chain covers the names, store. `AcmeCertificate` holds `code`, `problem` (the authority's problem type and detail, or
  a transport code), `keyPem`, `chainPem`, `notBefore` and `notAfter` (seconds since the epoch). A bad nonce answer is
  repeated with the fresh nonce, three times at most. `acme_load(config)` reads the stored one.
- **Renewal.** `acme_renew_if_due(config, context, nowSeconds) -> AcmeRenewal` renews when `nowSeconds` (the wall clock,
  `wallSeconds()`) is at or past `acme_renewal_seconds(notBefore, notAfter)` (two thirds of the lifetime) of the stored
  certificate, or when none is stored: it orders, stores and swaps the certificate into `context` with
  `tlsReplaceCertificate`, so the next handshake uses it and open connections keep theirs, with no restart. `AcmeRenewal`
  has `code`, `renewed`, `problem` and `notAfter`. A failure leaves the certificate in use and in the folder unchanged.
  `acme_renew_loop(config, context)` runs it every `checkIntervalMs` until `stopRequested()`; run it in a task beside the
  server. After a failure it logs one line to stderr (`acme: renewing the certificate failed (code -32): ...`) and tries
  again after `acme_backoff_ms(n)`: one minute, doubling, at most one hour. Passing the time as an argument is what a test
  uses to renew without waiting.
- **HTTP-01 and port 80.** The authority fetches `http://<name>/.well-known/acme-challenge/<token>` on port 80 and expects
  the key authorization. The manager writes it to `<challengeFolder>/<token>` and removes it when the name is validated or
  the order fails. A running server's redirect listener serves the folder (`ServerConfig.acmeChallenges`, above); before
  the first certificate exists there is no server, so set `challengeListener` to a socket already listening on port 80 and
  the manager answers the authority itself while it waits (`challenge_serve_once(listener, folder, waitMs)`), then
  close it and start the server.
- **Codes.** `acmeDirectoryFailedCode()` -30, `acmeAccountFailedCode()` -31, `acmeOrderFailedCode()` -32,
  `acmeChallengeFailedCode()` -33, `acmeTimeoutCode()` -34, `acmeTermsNotAgreedCode()` -35, `acmeStateErrorCode()` -36,
  `acmeCertificateInvalidCode()` -37, `acmeCryptoFailedCode()` -38.
- **The protocol and the cryptography** are separate modules for a client of another authority: `AcmeClient` (`discover`,
  `useAccountKey`, `registerAccount`, `newOrder`, `readAuthorization`, `answerChallenge`, `finalizeOrder`,
  `downloadCertificate`; each returns 0 or a code and leaves the authority's explanation in `problem`) and `acme_generate_key`,
  `acme_jwk_of`, `acme_thumbprint_of`, `acme_sign_es256`, `acme_csr_of`, `acme_base64url_of`, `acme_certificate_seconds`
  and `acme_certificate_covers_names`, which call the host functions of `acme_shim.cpp`.
- **Not in this module:** DNS-01, TLS-ALPN-01, wildcard certificates (a `*.` name needs DNS-01), external account
  binding, certificate revocation, account key rollover, ACME renewal information (ARI), IP address certificates.
- **Tests.** tests/unit/backend_host/test_acme.cpp checks the shim with OpenSSL, runs the pieces that need no authority
  and runs tests/fixtures/http/acme_server.prime against Pebble (Let's Encrypt's test server) on the VM and as an optexe
  program: first order over HTTP-01, restart and reuse from the state folder, renewal and hot swap, and a failed renewal
  that keeps the old certificate. The CTest entries `PrimeStruct_acme_pebble_vm` and `PrimeStruct_acme_pebble_optexe` run
  through `scripts/dev/run_with_pebble.sh`, which looks for Pebble in `PEBBLE_BIN`, on `PATH` and in `~/go/bin` and ends the
  entry as skipped, with the reason, when it is not installed (`go install github.com/letsencrypt/pebble/v2/cmd/pebble@latest`).
  Nothing here has been run against Let's Encrypt itself: see docs/roadmap/todo_log.md for the pending staging check.

### Static files (`/std/http/files`)

`import /std/http/files/*` answers a request from a directory, over `/std/os` `readFile` (link the `/std/os` shim).

- `safe_relative_path(path) -> bool`: false for an empty path, an absolute path (leading `/`), a NUL or backslash
  byte and any `..` segment. Percent escapes are not decoded.
- `content_type_for(path) -> StringView`: by extension (html, css, js, json, png, jpg, svg, txt), else
  `application/octet-stream`.
- `serve_file(response, root, relative, maxBytes)` (`file_read`, `heap_alloc`): 200 with the file and its
  `Content-Type`; 403 for an unsafe path; 404 for a missing file or a directory; 413 for a file over `maxBytes`. The
  handler's enclosing definition needs `file_read` too, because `Function` values carry no effects.

```prime
router.get("/static/*", []([Request] request, [Reference<Response>] response) {
  serve_file(response, "public", request.path.slice(8i32, request.path.count()), 1048576i32)
})
```

`apps/web_app/main.prime` serves `$STATIC_DIR` this way.

### Sessions (`/std/http/sessions`)

`import /std/http/sessions/*` is a store of per-visitor data by session id with idle expiry. It holds no cookies and
speaks no HTTP: reading and setting the cookie is the handler API that builds on it. It needs the `/std/os` shim for the
random source and the clock (on the VM, `ps_os_random_bytes` and `ps_os_monotonic_ms` must be bound by the embedder).

- `SessionConfig`: `idleMs` (`i64`, 1800000, 30 minutes), `cookieName` (`String`, `"sid"`) and `secure` (`bool`, false) and
  `maxSessions` (`i32`, 10000; below 1 it holds as 1). The store reads `idleMs` and `maxSessions`; `cookieName` and `secure`
  are for the handler API. At `maxSessions` a `create` drops the least recently used session to make room (the first of
  equals), so a client that sends no cookie makes a session per request but cannot grow the store past the cap; the newest
  sessions stay.
- `Sessions<Data>{initial, config}` (`Sessions<Data>{initial}` for the default config; `initial` is the value `open` gives a new session, kept so a `Data` that has no default value still works; a generic can now make a default `Data` with `Data{}`): the store. A session is kept at exactly `idleMs` of idle
  time and dropped after more. There is no timer thread: every `create`, `findId` and `sweep` first drops what has been idle
  too long.
  - `create(data) -> String` (`heap_alloc`): makes a session holding `data` and returns its id, 32 lower-case hex characters
    from 16 bytes of `randomHex`. The id is empty and nothing is stored when the random source fails.
  - `findId(id) -> i32` (`heap_alloc`): the slot of the session with that id, or -1 for an unknown, malformed or expired
    id; a session found is used now and lives another `idleMs`. The id is compared with every session's in constant time
    (the differences are summed with no early exit), after a check that it is 32 lower-case hex characters.
  - `data(slot) -> Reference<Data>`: the stored value, a place: `data(slot).count = ...` changes it. A slot is a
    position in the store, valid until the next call that creates, finds, removes or sweeps.
  - `remove(id) -> bool`, `sweep()`, `count()`: end a session, drop the idle ones, and how many are held (idle ones that no
    call has dropped yet included).
  - `createAt(nowMs, data)`, `findIdAt(nowMs, id)` and `sweepAt(nowMs)` are the same with the time given instead of read from
    `monotonicMs()`: a test scripts the clock by passing it (tests/fixtures/http/sessions.prime).
  - `open(request, response) -> Reference<Data>` (`heap_alloc`, in a handler that may change the state): the request's
    session as a place. A live session named by the `SessionConfig.cookieName` cookie is refreshed; no cookie, a forged or
    an expired one makes a new session (a copy of `initial`) and sets the cookie with `Response.setCookie` (Path=/, HttpOnly,
    SameSite=Lax, and Secure when `SessionConfig.secure` or `Response.secure` is on). `find(request) -> i32`
    (`effects(none)`) is the slot of the request's live session or -1; it creates, refreshes and drops nothing, so a `view`
    may call it, and `read(slot) -> Reference<Data>` reads the value. `open` in a view is the compile error of a view that
    changes its state. `openAt(nowMs, request, response)` and `findAt(nowMs, request)` take the time
    (tests/fixtures/http/session_handlers.prime).
- `session_id_valid(id) -> bool` and `session_ids_equal(left, right) -> bool` are the id check and the constant-time
  comparison the store uses.
- Limits: sessions live in memory, so a restart ends them all, and they are not shared between processes. There are no
  CSRF tokens: `SameSite=Lax` keeps the cookie off cross-site POSTs, but a form that changes state should still check
  what it needs to. `Secure` is off by default; turn it on with `SessionConfig{[secure] true}` when the site is only
  served over HTTPS (under TLS the server sets it anyway). A handler that calls `open` is a `get`/`post`/... handler,
  which `serveWorkers` runs one at a time; a view only reads with `find` and `read`.

```prime
import /std/http/sessions/*
import /std/text/*
import /std/text/view/*

[struct]
Visits() {
  [i32 mut] count{0i32}
}

[return<int> effects(heap_alloc)]
main() {
  [Sessions<Visits> mut] sessions{Sessions<Visits>{Visits{}, SessionConfig{60000i64}}}
  [String] id{sessions.createAt(0i64, Visits{})}
  [i32] slot{sessions.findIdAt(30000i64, id.view())}
  sessions.data(slot).count = sessions.data(slot).count + 1i32
  [i32] gone{sessions.findIdAt(100000i64, id.view())}
  return(if(slot >= 0i32 && gone < 0i32 && id.count() == 32i32, then() { 0i32 }, else() { 1i32 }))
}
```

In a web app the `Sessions<Data>` lives in the app's state and the handlers use `open` and `find`
(`apps/todo_web` counts the visits of each visitor this way; `Sessions<Visits>{Visits{}}` takes `initial`, the
value a new session starts with). The first request has no cookie, so `open` makes a session and sets it:

```prime
import /std/http/*
import /std/http/sessions/*
import /std/text/*
import /std/web/*

[struct]
Visits() {
  [i32 mut] count{0i32}
}

[struct]
Site() {
  [Sessions<Visits> mut] sessions{Sessions<Visits>{Visits{}}}
}

[effects(heap_alloc)]
visit([Reference<Site>] site, [Request] request, [Reference<Response>] response) {
  [Reference<Visits> mut] visits{site.sessions.open(request, response)}
  visits.count = visits.count + 1i32
  response.body.appendI64(convert<i64>(visits.count))
}

// A view cannot create a session: it reads the one the request names, if any.
[effects(heap_alloc)]
peek([Site] site, [Request] request, [Reference<Response>] response) {
  [i32] slot{site.sessions.find(request)}
  response.body.appendI64(convert<i64>(if(slot < 0i32, then() { 0i32 }, else() { site.sessions.read(slot).count })))
}

[return<WebApp<Site>> effects(heap_alloc)]
site_app() {
  [WebApp<Site> mut] app{WebApp<Site>{[state] Site{}}}
  app.get("/visit", visit)
  app.view("/peek", peek)
  return(app)
}
```

Serve it with `serve(site_app())` (the program also imports `/std/http/server/*` and links the net and os shims); the
first `GET /visit` answers `1` with a `Set-Cookie: sid=<32 hex digits>; Path=/; HttpOnly; SameSite=Lax` header, and
the same request with `Cookie: sid=<that id>` answers `2`.

### File writes after the lock (`/std/http/writes`)

`import /std/http/writes/*` lets a handler hand a durable file write to a task of its own, so no disk flush runs while
the handler holds the app's lock. A `serveWorkers` handler that is not a view runs inside the write lock, one at a time;
`/std/os` `writeFileAtomic` flushes the file to disk, so a handler that calls it makes every other request wait for the
disk. It needs the `/std/os` shim (an `optexe` program links stdlib/std/os/os_posix.cpp).

- `FileWriter{}` (`FileWriter{[capacity] n}`, default 64; `[secret] true` writes every file readable by the owner
  only, as `writeFileAtomic`'s `secret`): a queue of writes. A copy shares the queue, so the app's state holds one and
  the writer's task another.
  - `write(path, data)` (`heap_alloc`, `lock`, `channel`): queues `data` as the whole new contents of the file at `path`. No disk
    I/O happens; it waits only while `capacity` writes are queued and not yet written.
  - `close()` (`channel`): ends the queue; what is queued is still written, and a later `write` faults.
  - `unwritten(path, data) -> bool` (`heap_alloc`, `lock`, `channel`): the newest contents queued for `path` that the task has
    not written yet, in the `String mut` `data`; false, with `data` unchanged, when none is waiting. A handler that
    reads a file back reads this first, so it never acts on a file older than a write it queued.
  - `failed(path) -> bool` (`heap_alloc`, `lock`, `channel`): whether the last finished write of `path` failed; a later write of
    it that succeeds clears it. A handler reads it on a later request to tell the user.
- `FileWrite`: a queued write, `path` and `data` (`String`).
- `runFileWriter(writer) -> i32` (`heap_alloc`, `lock`, `channel`, `file_write`): writes the queued files with `writeFileAtomic`,
  one at a time and in the order they were queued, until the writer is closed and empty, and returns how many writes
  failed. Each failure is logged to stderr as `cannot write <path>: error <code>` (`code` is the `-100 - errno` of
  `writeFileAtomic`). Run it on a task: handlers queue under the write lock one at a time, so two writes of one path
  land in the order the handlers ran.

```prime
import /std/http/writes/*
import /std/os/*
import /std/sync/*
import /std/text/*

[struct]
Journal() {
  [FileWriter] writer{FileWriter{}}
  [i32 mut] turns{0}
}

[effects(heap_alloc, lock, channel)]
record_turn([RwLock<Journal>] journal) {
  [mut] answer{[]([Reference<Journal>] state) {
    state.turns = state.turns + 1
    [String mut] text{stringFrom("turn ")}
    text.appendI64(convert<i64>(state.turns))
    state.writer.write(stringFrom("journal.txt"), text)
  }}
  journal.write(answer)
}

[int effects(heap_alloc, file_write, task, lock, channel)]
main() {
  [FileWriter] writer{FileWriter{}}
  [Task<i32>] saving{[spawn] runFileWriter(writer)}
  [RwLock<Journal>] journal{RwLock<Journal>{Journal{[writer] writer}}}
  record_turn(journal)
  record_turn(journal)
  writer.close()
  return(wait(saving))
}
```

In a server the `FileWriter` lives in the handler's state, `runFileWriter` is spawned before `serveWorkers` and the
writer is closed and its task waited for when `serveWorkers` returns (tests/fixtures/http/file_writes.prime queues 80
writes from two tasks under an `RwLock` write). Queueing needs the `lock` and `channel` effects in the handler (the writer keeps its record of queued and failed writes in a
`Mutex`), which `serveWorkers` already requires of its caller. apps/hsk1_tutor/main.prime saves its learners this way: a
`secret` writer, `unwritten` before every read of a state file and `failed` for the warning on the next page.

### Shared state (`/std/sync`)

`import /std/sync/*` provides `Atomic<i32>` and `Atomic<i64>`, `Mutex<T>`, `RwLock<T>` and `Channel<T>` (below); `/std/http/server`
`serveWorkers` is built from all three. The atomics
are integer cells that several tasks read and change without losing an update (docs/architecture/MultithreadingPrototype.md, Atomic). An `Atomic` is a handle: a copy shares the cell,
so a task that is given one works on the same integer as its spawner, and the cell is freed when its last handle is
destroyed. The type is `[sendable]`.

| Method | Result |
| --- | --- |
| `load()` | the value |
| `store(value)` | nothing |
| `add(delta)` | the value before the addition; the sum wraps |
| `exchange(value)` | the value before the store |
| `compareExchange(expected, desired)` | `true` when the cell held `expected` and now holds `desired` |

Every operation is sequentially consistent and needs the `atomic` effect (`atomic operation requires atomic
effect`); making an `Atomic` needs `heap_alloc`. `Atomic<T>` of any other type is `Atomic requires i32 or i64`.

```prime
import /std/sync/*

[effects(atomic), return<void>]
count_hits([Atomic<i64>] hits, [i32] times) {
  [i32 mut] i{0i32}
  while(i < times) {
    hits.add(1i64)
    i = i + 1i32
  }
}

[effects(atomic, heap_alloc, io_out, task), return<int>]
main() {
  hits{Atomic<i64>{0i64}}
  [Task<void>] first{[spawn] count_hits(hits, 1000i32)}
  [Task<void>] second{[spawn] count_hits(hits, 1000i32)}
  wait(first, second)
  print_line(hits.load())
  return(0i32)
}
```

This prints `2000` on the VM, under every schedule seed, and on `optexe`, where the two tasks are threads. The
operations are IR opcodes (docs/spec/vm-design.md, Atomics); GLSL, the browser Wasm profile and native off arm64 macOS reject
the program with `atomic operations are not supported by the <backend> backend`; the WASI profile of Wasm runs them as plain
memory operations (one thread).

`Mutex<T>` owns a value of a sendable type `T` in a heap cell and lets one task at a time reach it
(docs/architecture/MultithreadingPrototype.md, Mutex). `Mutex<Tally>{Tally{}}` makes one holding that value (a temporary moves in, a place is copied once). It is a
handle like `Atomic`, two pointers and a flag whatever `T` is (the value is a `ctor_only` field, which the struct does not store): a copy shares the value, so a spawned call that takes one works on the same value as its
spawner, and the last handle destroyed destroys the value. The type is `[sendable]`.

Its one method is `locked(body)`: it locks, calls the closure `body` with a `Reference<T>` to the value, unlocks
on every way out of `body`, and returns what `body` returns (nothing, for a body that returns nothing). A task that
calls `locked` while another holds the lock waits. `body` runs on the calling task, so it may borrow the caller's
locals with `[ref name]`. `locked` needs the `lock` effect (`mutex operation requires lock effect`); making a
`Mutex` needs `heap_alloc`.

```prime
import /std/sync/*

[struct]
Tally() {
  [i64 mut] total{0i64}
  [i32 mut] entries{0i32}
}

[effects(lock), return<void>]
record([Mutex<Tally>] tally, [i64] amount) {
  tally.locked([amount]([Reference<Tally>] state) {
    state.total = state.total + amount
    state.entries = state.entries + 1i32
  })
}

[effects(task, lock, heap_alloc, io_out), return<int>]
main() {
  tally{Mutex<Tally>{Tally{}}}
  [Task<void>] left{[spawn] record(tally, 3i64)}
  [Task<void>] right{[spawn] record(tally, 4i64)}
  wait(left, right)
  [i64] total{tally.locked([]([Reference<Tally>] state) { return(state.total) })}
  print_line(total)
  return(0i32)
}
```

This prints `7` on the VM, under every schedule seed, and on `optexe`.

- A body that assigns to a scalar value declares its parameter `[Reference<i64> mut] value`; fields of a struct
  are assigned through a plain `[Reference<Tally>] state`. A plain `Reference` gates only whole-value `assign`
  (see Pointers and references: what a plain `Reference<T>` may do).
- A body may capture by reference. It is written in the call (`tally.locked([ref seen]([Reference<Tally>] state) { seen = state.total })`)
  or bound to a local first and passed by name (`[mut] look{[ref seen]([Reference<Tally>] state) { ... }}` then
  `tally.locked(look)`), which is how a body that runs more than once is written.
- `T` must be sendable: `Mutex<StringView>` is `Mutex element StringView is not sendable`, and a struct names the
  field, ``Mutex element Record is not sendable: field `next` is Reference<Record>``.
- The reference stays in the body. A body that takes the value as a borrowed parameter and returns it gets
  `borrowed parameter escapes via return`; returning a `Reference<T>` parameter returns a copy of the value.
- Locking a mutex again inside its own body ends the program with `mutex locked again by the task that holds it`
  (exit code 3). Two tasks that lock two mutexes in opposite orders can wait for each other for ever: the VM
  ends the program with `deadlock: every task is waiting` (exit code 3).
- The lock and unlock are IR opcodes (docs/spec/vm-design.md, Mutexes); GLSL, the browser Wasm profile and native off arm64 macOS reject
  the program with `mutex operations are not supported by the <backend> backend`; the WASI profile of Wasm runs them on one
  thread (a lock another task holds is a blocking site that ends the program with exit code 3).

`RwLock<T>` is a `Mutex<T>` that lets tasks read together (docs/architecture/MultithreadingPrototype.md, RwLock).
`RwLock<Tally>{Tally{}}` makes one holding a copy of the value; it is a sendable handle like `Mutex`. `read(body)`
calls `body` with the value as a read-only `T` (`[Tally] state`) while other tasks may be inside `read` too;
`write(body)` calls it with a `Reference<T>` and the task is alone inside. Both unlock on every way out of `body`,
return what `body` returns, and need the `lock` effect (making one needs `heap_alloc`).

```prime
import /std/sync/*

[effects(lock), return<i64>]
total([RwLock<Tally>] tally) {
  return(tally.read([]([Tally] state) { return(state.total) }))
}
```

- A body of `read` that assigns to its parameter is a compile error (a write to a borrowed parameter).
- A task that waits to write keeps new readers out: readers already inside finish, the writer runs, and the readers
  that waited follow. A stream of readers cannot starve a writer.
- There is no holder to record: calling `read` or `write` on a lock inside its own `read` body, or `write` inside its
  own `write` body, waits for ever and ends the program with `deadlock: every task is waiting` when nothing else can
  run.
- It is stdlib code over the lock and condition opcodes (docs/spec/vm-design.md, Mutexes and Conditions); it runs
  wherever `Mutex` and `Channel` do (the VM, `optexe`, arm64 native).

`Channel<T>` is a bounded queue of a sendable type `T` that tasks use to hand values to each other
(docs/architecture/MultithreadingPrototype.md, Channel). `Channel<i64>{[capacity] 4i32}` makes one that holds up to four items
(a capacity below 1 is 1). It is a handle like `Mutex`: a copy shares the queue, so a spawned call that takes one
sends to and receives from the same queue as its spawner, and the last handle destroyed destroys the items still
queued. The type is `[sendable]`.

| Method | Result |
| --- | --- |
| `send(value)` | Moves `value` into the queue. Waits while the queue is full. |
| `receive()` | A `Maybe<T>`: the oldest item, waiting while the queue is empty and open; `none` once the channel is closed and empty. |
| `close()` | Ends the channel. Receivers get what is queued and then `none`. Closing twice is allowed. |

The three need the `channel` effect (`channel operation requires channel effect`); making a `Channel` needs
`heap_alloc`. Items arrive in the order they were sent, and each item is received once, whichever task receives it.

```prime
import /std/sync/*

[effects(channel)]
produce([Channel<i64>] jobs, [i64] count) {
  [i64 mut] i{0i64}
  while(i < count) {
    jobs.send(i)
    i = i + 1i64
  }
  jobs.close()
}

[effects(channel), return<i64>]
sum_jobs([Channel<i64>] jobs) {
  [i64 mut] sum{0i64}
  [bool mut] open{true}
  while(open) {
    pick(jobs.receive()) {
      none {
        open = false
      }
      some(job) {
        sum = sum + job
      }
    }
  }
  return(sum)
}

[effects(task, channel, heap_alloc, io_out), return<int>]
main() {
  jobs{Channel<i64>{[capacity] 4i32}}
  [Task<void>] producer{[spawn] produce(jobs, 100i64)}
  [Task<i64>] consumer{[spawn] sum_jobs(jobs)}
  wait(producer)
  print_line(wait(consumer))
  return(0i32)
}
```

This prints `4950` on the VM, under every schedule seed, and on `optexe`.

- A send on a closed channel ends the program with `send on a closed channel` (exit code 3); so does a send that
  was waiting on a full channel when it was closed.
- `T` must be sendable: `Channel<Pointer<u8>>` is `Channel element Pointer<u8> is not sendable`. A `String`,
  a struct of sendable fields and another handle (`Atomic`, `Mutex`, `Channel`) are sendable.
- A `String` made while a `StringArena` is open cannot be sent, since the arena frees it when the scope ends:
  `string escapes its arena via channel (arena: arena)`.
- A received item that owns memory (a `String`) is freed where it is received: `pick(lines.receive())` destroys
  the payload when the `pick` ends, unless an arm moved it out (`[String] owned{move(line)}`).
- A task that receives from an open channel nobody sends on waits for ever: the VM and `optexe` end the program
  with `deadlock: every task is waiting` (exit code 3) once every task waits.
- The waits are IR opcodes (docs/spec/vm-design.md, Conditions); GLSL, the browser Wasm profile and native off arm64 macOS reject the
  program with `channel operations are not supported by the <backend> backend`; the WASI profile of Wasm runs a `Channel`
  on one thread: a send and a receive that find room or a value never wait, and one that would wait ends the program with
  exit code 3 and a message that begins `wasm:`.

### JSON writer and parser (`/std/json`)

`import /std/json/*` provides `Writer`, which builds JSON text in its public `out` `String`, and `parse`, which reads
JSON text into a `Document`. The writer puts the commas and colons where they belong, nests objects and arrays, and
escapes `"`, `\` and control bytes in strings (other bytes, such as UTF-8, pass through). It does not check that calls
are balanced.

- `beginObject()` / `endObject()`, `beginArray()` / `endArray()`
- `key(name)` before each member value of an object
- `stringValue(text)`, `intValue(n)` (an `i64`; `i64Value(n)` is the same), `f64Value(x)`, `boolValue(b)`,
  `nullValue()`; `text` is a `StringView`. `f64Value` writes the shortest text that reads back as the same `f64`
  (`2.5`, `0.1`, `-3`, `1e+300`); JSON has no NaN or infinity, so it writes those as `null`
- `rawValue(json)` writes text that is already valid JSON (a value built elsewhere) as the next value, as given

```prime
import /std/json/*
import /std/text/*
import /std/text/view/*

[return<int> effects(heap_alloc)]
main() {
  [Writer mut] w{Writer{}}
  w.beginObject()
  w.key("ok")
  w.boolValue(true)
  w.key("ids")
  w.beginArray()
  w.intValue(1)
  w.intValue(2)
  w.endArray()
  w.key("ratio")
  w.f64Value(convert<f64>(1) / convert<f64>(4))
  w.endObject()
  // w.out is {"ok":true,"ids":[1,2],"ratio":0.25}
  return(w.out.count())
}
```

#### JSON parser

`parse(text)` reads one JSON value (RFC 8259, strictly) from a `StringView` and answers a `Document`; `parseBytes(bytes)`
does the same for a `ReadSlice<u8>` that was not checked to be UTF-8 (a network read, a file). The grammar is exactly
the RFC's: no comments, no trailing commas, no leading zeros or `+`, no `NaN` or `Infinity`, no single quotes, no raw
control bytes in strings, no byte order mark; only space, tab, line feed and carriage return are white space; any value
may be the top value. Check `parsed()` before reading.

- Errors name the byte offset: `errorOffset()` is the offset of the first byte the parser could not accept (the length
  of the text when it ended too soon), `errorCode()` is one of the `ParseError` values (`endOfInput`, `unexpectedByte`,
  `invalidNumber`, `invalidEscape`, `invalidUnicodeEscape`, `unpairedSurrogate`, `controlByte`, `invalidUtf8`,
  `tooDeep`, `trailingContent`, `expectedKey`, `expectedColon`, `expectedSeparator`), `errorMessage()` is its text and
  `describeError()` a `String` such as `unexpected byte at byte 7`. A document that did not parse has no values.
  A `\u` escape that is half of a surrogate pair is `unpairedSurrogate` at the backslash that starts it, and bytes that
  are not UTF-8 (`parseBytes`) are `invalidUtf8` at the first of them, unless a syntax error comes before it.
- Depth: arrays and objects may nest 128 levels deep (the top value is level 1); `parseLimited(text, maxDepth)` and
  `parseBytesLimited(bytes, maxDepth)` choose another limit. A deeper bracket is `tooDeep` at that bracket, so a hostile
  document cannot use more stack than the limit allows: the parser recurses once per level.
- A value is an `i32` node number, `-1` for none. `root()` is the top value; `get(object, key)` and `at(array, index)`
  (also `at(object, index)` for the member `index`) find a child; `firstChild(node)` and `nextSibling(node)` walk the
  children in the order of the text; `count(node)` counts them; `key(member)` is a member's key. Every accessor
  answers `false`, `0`, `-1` or empty text for `-1` and for a value of the wrong kind, so a chain of lookups needs no
  check between the steps: `doc.text(doc.get(doc.get(root, "a"), "b"))` is empty when either is missing.
- Kinds: `kindOf(node)` is a `ValueKind` (`nullKind`, `boolKind`, `numberKind`, `stringKind`, `arrayKind`,
  `objectKind`) or `-1`; `isNull`, `isBool`, `isNumber`, `isString`, `isArray` and `isObject` ask one kind;
  `boolValue(node)` is true only for `true`.
- A string is decoded: `\"`, `\\`, `\/`, `\b`, `\f`, `\n`, `\r`, `\t` and `\uXXXX` become their bytes, a surrogate
  pair `\ud83d\ude00` becomes one four-byte UTF-8 sequence, and `\u0000` is a NUL byte of the text. `text(node)` is a
  `StringView` of the decoded string. Keys are decoded the same way and compared as decoded text; with equal keys,
  `get` finds the first.
- A number keeps its text exactly as written (`text(node)`, so `12345678901234567890` and `1E22` lose nothing);
  `asI64Into(node, out)` stores the value and answers true when the number has no fraction or exponent and fits an
  `i64`, `asI32Into(node, out)` the same for an `i32` (a whole number past the `i32` range is refused, not cut),
  `asF64Into(node, out)` when it is finite as an `f64` (correctly rounded); `asI64Or(node, fallback)`,
  `asI32Or(node, fallback)` and `asF64Or(node, fallback)` answer the fallback otherwise.
- The document owns its text: the views of `text` and `key` are valid while the document lives and is not changed, not
  while the input does. The parser keeps one copy of the input while it runs and frees it before it returns.
- The accessors do not mutate; the document is an immutable tree of one `vector` of nodes and one `String` pool.
  The parser needs `heap_alloc`; the accessors need no effects.

```prime
import /std/json/*
import /std/text/*
import /std/text/view/*

[return<int> effects(heap_alloc)]
main() {
  [Document] doc{parse("{\"status\": \"valid\", \"orders\": [\"a\", \"b\"], \"retry\": 3, \"expires\": 1.5e3}")}
  if(!doc.parsed()) {
    // doc.describeError() is, for example, `expected ':' after the key at byte 9`
    return(1i32)
  }
  [i32] root{doc.root()}
  if(!doc.text(doc.get(root, "status")).equalsText("valid")) {
    return(2i32)
  }
  [i32 mut] listed{0i32}
  [i32 mut] order{doc.firstChild(doc.get(root, "orders"))}
  while(order >= 0i32) {
    listed = listed + 1i32
    order = doc.nextSibling(order)
  }
  [i32] retry{doc.asI32Or(doc.get(root, "retry"), 0)}
  [f64] expires{doc.asF64Or(doc.get(root, "expires"), 0.0f64)}
  if(listed == 2i32 && retry == 3 && expires == 1500.0f64) {
    return(0i32)
  }
  return(3i32)
}
```

`parse` and `Document` run on the VM, optexe and the WASI profile of Wasm; the native backends do not yet answer the
`f64` text conversion that `asF64Into` uses. Tests: `tests/unit/backend_host/test_json.cpp` over the fixtures in
`tests/fixtures/json/` (valid and invalid documents in the style of JSONTestSuite, the writer round trip, the depth
limit, and a check that the parser leaks no String heap block).

### HTML writer (`/std/html`)

`import /std/html/*` provides `Writer`, which builds an HTML page in its public `out` `String`, in the style of the JSON
writer. Escaping is the default: text and attribute values are escaped as they are written (`&`, `<`, `>` and `"` as
character references, and `'` too in attribute values; other bytes, such as UTF-8, pass through), and element and
attribute names keep only ASCII letters, digits, `-`, `_`, `:` and `.`, so a name cannot end a tag. `raw(markup)` is
the only call that writes its text unescaped; it is for markup the program wrote itself, never for text from a
request. The writer does not check that calls are balanced or that an element is allowed where it is written.

**Attributes follow the start tag they belong to.** A call that writes a start tag and nothing after it
(`beginElement`, `voidElement`, `input`, `beginForm`, `beginSelect`, `stylesheet`) leaves the tag open, then
`attribute(name, value)` and `booleanAttribute(name)` add to it, and the next call of any other kind writes the `>`.
An attribute call with no open tag is ignored. This reads like the markup it writes, one call per attribute and no
closing call, and it costs one `bool` of state. An attribute-list value would need a vector of pairs per element. An
explicit `endAttributes()` would be one more call at every element, and forgetting it would put content inside the tag.

- Elements: `beginElement(name)` / `endElement(name)`, `voidElement(name)` for an element without an end tag (`br`,
  `img`, `meta`), and `element(name, text)` for `<name>text</name>`
- Attributes: `attribute(name, value)`, `booleanAttribute(name)`
- Content: `text(text)` (escaped), `raw(markup)` (unescaped)
- Page: `beginPage(title)` writes `<!doctype html><html><head><meta charset="utf-8"><title>…</title>`;
  `beginPage([title] t, [lang] l)` writes the same with `<html lang="…">`, the language of the page (an attribute
  value, escaped); `viewport()` writes `<meta name="viewport" content="width=device-width,initial-scale=1">` in the
  head, so a phone lays the page out at its own width; `stylesheet(href)` writes `<link rel="stylesheet" href="…">` in the head; `beginBody()` ends the head and starts the
  body; `endPage()` ends the body and the page
- Forms: `beginForm(method, action)` / `endForm()`; `label(forId, text)`; `input(type, name, value)`, left open for
  attributes such as `id` or `required`; `button(text)`, a `<button type="submit">`; `beginSelect(name)`,
  `option(value, text, selected)` and `endSelect()`; `textarea(name, text)`, which writes an extra newline after the
  start tag when the text starts with one, because a browser drops the first
- Scripts and fragments: `script(src)` writes `<script src="…" defer></script>`, a script that runs once the page is
  parsed; `fragmentTarget(id)` writes `data-ps-target="id"` on an open form tag, the region that the fragment script
  of `/std/web` replaces with the form's answer
- Every name, text and value parameter is a `StringView`, so a literal passes as it is and a `String` passes as
  `s.view()`

A page is a function that returns the writer's `out`, and a handler passes it to `Response.html`. A button is a
`<button>` in a `<form method="post">` whose route redirects back:

```prime
import /std/html/*
import /std/http/*
import /std/text/*
import /std/text/view/*

[return<String> effects(heap_alloc)]
counter_page([i32] clicks) {
  [Writer mut] page{Writer{}}
  page.beginPage([title] "Counter", [lang] "en")
  page.viewport()
  page.beginBody()
  [String] count{stringFromI32(clicks)}
  page.element("p", count.view())
  page.beginForm("post", "/add")
  page.button("Add one")
  page.endForm()
  page.endPage()
  return(page.out)
}

[return<int> effects(heap_alloc)]
main() {
  [Response mut] response{Response{}}
  response.html(counter_page(3i32))
  // The body is <!doctype html>...<p>3</p><form method="post" action="/add"><button type="submit">Add one</button>...
  [Response mut] added{Response{}}
  added.redirect("/")
  // added serializes as HTTP/1.1 303 See Other, Location: /, Content-Length: 0
  return(response.status)
}
```

`/std/html` and `/std/json` both name their writer `Writer`. One file may import both and name each by its full path;
an unqualified `Writer` is an `import creates name conflict: Writer is exported by /std/html/Writer and
/std/json/Writer` error (docs/guides/PrimeStruct_SyntaxSpec.md, Imports):

```
import /std/html/*
import /std/json/*

[return<int> effects(heap_alloc)]
main() {
  [/std/html/Writer mut] page{/std/html/Writer{}}
  [/std/json/Writer mut] value{/std/json/Writer{}}
  page.element("p", "text")
  value.beginObject()
  value.endObject()
  return(0i32)
}
```

Inside the stdlib a bare type name means the definition its own file imports: `/std/web` imports `/std/html` and
writes `Writer`, `/std/acme/client` imports `/std/json` and writes `Writer`, and a program that loads both modules
compiles. When more than one loaded module exports a bare type name used in a stdlib definition, and no namespace
around the definition defines it, the compiler gives it the full path of the one module the definition's file imports
(compiler/driver/src/StdlibBareTypeNames.cpp, run after parsing). Names in user files resolve as before.

### Whole files by path (`/std/file_path`)

`import /std/file_path/*` provides `readAll(path, out)`, which replaces the `String` `out` with every byte of the file
whose path is the `StringView` `path` (a `String` built at run time passes as `s.view()`) and returns
`Result<FileError>`. It is a module of its own, like `/std/dir`, so a program that imports only `/std/file` does not
parse the text modules; the VM and `--emit=optexe`/`--emit=optcpp` answer its host functions. The contract and an
example are in docs/spec/errors-and-file-io.md (File I/O, Whole files by path).

### Directory listing (`/std/dir`)

`import /std/dir/*` lists one directory (it is a module of its own, not part of `/std/file`, so a program that imports
`/std/file` does not parse it). The VM and `--emit=optexe` answer its `__pstext_dir_list` host
function themselves, like the whole-file text functions of `/std/text/view`, so no shim is linked. A program that does
not import the module declares no such host import and starts as before. The native backends do not answer it yet.

- `DirEntry`: `name` (`String`), `kind`, `size` (`i64`) and `modifiedSeconds` (`i64`), with `isFile()` and
  `isDirectory()`. `kind` is `dirKindFile()` (0), `dirKindDirectory()` (1) or `dirKindOther()` (2). A symbolic link is
  followed, so it has the kind of its target and a dangling link is `other`. `size` is the byte size of a regular file
  and 0 for anything else, `modifiedSeconds` the modification time in seconds since the Unix epoch (0 for an entry that
  cannot be examined, such as a dangling link).
- `listDirectory(path, out) -> Result<FileError>` (`file_read`, `heap_alloc`): replaces the `vector<DirEntry>` `out`
  with the entries of the directory `path` (a `StringView`), sorted bytewise by name (so `Zed` comes before `alpha`
  and a leading dot before both), with "." and ".." left out; one level only, no recursion. A missing or unreadable
  directory returns the `errno` as a `FileError` (`Result.why` gives `ENOENT`, `ENOTDIR`, `EACCES`) and leaves `out`
  alone. A name that contains a line feed is not listed. The listing is not a snapshot: a directory that changes while
  it is read gives either state.

```prime
import /std/file/*
import /std/dir/*
import /std/collections/vector/*
import /std/text/*
import /std/text/view/*

[return<int> effects(io_out, file_read, heap_alloc)]
main() {
  [vector<DirEntry> mut] entries{vector<DirEntry>{}}
  [Result<FileError>] listed{listDirectory(".", entries)}
  if(Result.error(listed)) {
    print_line(Result.why(listed))
    return(1i32)
  }
  for([i32 mut] i{0i32}, i < entries.count(), i++) {
    print_line(entries[i].size)
  }
  return(0i32)
}
```

### Glob patterns (`/std/glob`)

`import /std/glob/*` expands a glob pattern over the file system. It is written in PrimeStruct over `listDirectory`
of `/std/dir` and `join` of `/std/path`, so the VM and `--emit=optexe` give the same answer; like `/std/dir` it is a
module of its own, and a program that does not import it declares no host import for it.

- `glob(base, pattern, matches, listed) -> Result<FileError>` (`file_read`, `heap_alloc`): `base` and `pattern` are
  `StringView`s; `matches` and `listed` are `vector<String>`s that the call replaces.
  - `matches` holds the paths under the directory `base` that match, each `base` joined with the path of the entry below
    it (`src/a.prime` for base `src`, pattern `*.prime`; an empty base is the working directory and adds nothing),
    sorted bytewise as whole paths (so `a.prime` is before `a/m.prime` and `Zed` before `alpha`) and without duplicates.
  - `listed` holds the directories the walk read (`.` for an empty base), sorted bytewise without duplicates. It is what
    a build treats as the inputs of the expansion: a file added to or removed from one of them can change `matches`,
    and nothing outside them can. A walk reads only the directories the pattern can reach.
  - A pattern with no match is `Result.ok()` with empty `matches`.
- The pattern grammar is the whole of it: a `/`-separated list of segments, each of
  - `*`, `?` and literal bytes: `*` matches any run of bytes within one name (none included), `?` any one byte (not a
    UTF-8 character), anything else itself;
  - `**` alone: any number of directories, none included. As the last segment it matches every entry below.
  There are no bracket expressions, no negation, no brace alternatives and no escapes. Entries of every kind match, a
  directory as well as a file; a symbolic link is followed and has the kind of its target.
- A name that begins with a dot matches only a segment that begins with a dot, so `*`, `?` and `**` never match or
  enter `.git` or `.hidden`, while `.*` and `**/.dot.prime` do.
- Errors: a bad pattern returns `EINVAL` (22): empty, absolute (starts with `/`), an empty segment (`a//b`, a trailing
  `/`), a `.` or `..` segment, or a `**` inside a longer segment (`a**`). Consecutive `**` segments are one. A missing
  or unreadable `base` or directory below it returns the `errno` of `listDirectory` (`ENOENT`, `EACCES`). A walk more
  than 64 directories deep, which a symbolic link to a parent directory causes under `**`, returns 40 (`ELOOP` on Linux; `Result.why` has no name for it on macOS).
  After an error `matches` and `listed` are empty.

```prime
import /std/glob/*
import /std/file/*
import /std/collections/vector/*
import /std/text/*
import /std/text/view/*

[return<int> effects(io_out, file_read, heap_alloc)]
main() {
  [vector<String> mut] sources{vector<String>{}}
  [vector<String> mut] listed{vector<String>{}}
  [Result<FileError>] found{glob("src", "**/*.prime", sources, listed)}
  if(Result.error(found)) {
    print_line(Result.why(found))
    return(1i32)
  }
  print_line(sources.count())
  return(0i32)
}
```

### Outline display description (`/std/outline`)

`import /std/outline/*` provides `describe(outlineText, entered, width)`, which turns the outline of a program
(`primec --emit=outline`, outline version 1, docs/spec/integration-and-tooling.md "Program Outline") into a display
description: a tree of laid-out boxes, texts and badges as deterministic JSON text (docs/architecture/AiWorkflowPlan.md section 4.2).
All layout is decided here, once, so a renderer only draws rectangles and text and reports a click by the `id` of the
box it hit. `outlineText` and `entered` are `StringView`s and `width` is the width of the view in layout units; the
result is a `String`. `entered` is the path of the box to enter (its report on top, its definitions below) or `""` for
the whole program. The module reads the outline with `/std/json` `parse` and writes the description with the `/std/json`
`Writer`; it needs `heap_alloc`, draws nothing and is loaded only by a program that imports it.
`describe(outlineText, entered, width, lens)` takes a lens as a fourth argument (below); without one the lens is
`effects`.

```prime
import /std/outline/*
import /std/text/*
import /std/text/view/*

[return<int> effects(file_read, file_write, heap_alloc)]
main() {
  [String mut] outline{String{}}
  if(readTextInto("main.outline.json", outline) != 0i32) {
    return(1i32)
  }
  [String] description{describe(outline.view(), "/app", 960i32)}
  return(writeText("main.display.json", description.view()))
}
```

The description is one JSON object with `displayVersion` (1), `entered` (the path entered, `""` for the program),
`width`, `height` and `root`. The text has one node per line, and the same outline, path and width always give the same
bytes. The vocabulary is a node with these keys, in this order:

| Key | Value |
| --- | --- |
| `type` | `box` (a rectangle with `children`), `text` (one line of text) or `badge` (a short label drawn on a plate) |
| `id` | The path of the definition a box stands for, which a renderer reports when the box is clicked; `null` for a text or badge, and for the view and report boxes, which are not clickable |
| `x`, `y`, `width`, `height` | The rectangle in layout units, absolute from the top left of the view; a child lies inside its parent |
| `color` | A color token, never a color value (below); a renderer maps tokens to its theme |
| `tooltip` | Only in a description made with a lens other than `effects`, between `color` and `text`: the text to show on hover, `null` for a node that has none |
| `text` | The text of a `text` or `badge`; `null` for a box |
| `children` | The nodes inside a box, in drawing order; `[]` for a text or badge |

Layout units: a text is as wide as its code points times 8 (`Metrics.charWidth`) and 16 tall, a row is 20 apart, a box
has 8 of padding and its children are 6 apart, a child box is indented by the padding and a link row under a heading by
16. A text is never wrapped or cut: a long text runs past the box and a renderer clips it.

The color tokens: `background` (the view), `header` (the report), `namespace`, `struct`, `enum`, `sum`, `function`
and `method` (a definition's box, by its kind), `title`, `text` and `muted` (texts), `link` (a clickable row),
`public`, `private` (the visibility mark), `network`, `files`, `state` (effect badges) and `error`. The structure lens adds
the state tokens `ok`, `large`, `duplicate` and `dead`, and the purity lens the level tokens `pure`, `allocates`,
`mutates_arguments`, `mutates_global` and `touches_world`, and the change lens the class tokens `unchanged`, `reinstantiated`,
`added`, `body_changed`, `signature_changed`, `effects_changed`, `contract_changed` and `removed`, and the level lens
the tokens `raisable`, `low_level` and `plain`, and the coverage lens the tokens `covered`, `partial`, `uncovered` and
`unknown`, and the trust lens the tokens `none`, `tested` and `contracted` (`unknown` for a box with no function beneath it). The review notes (below) add `reviewed` and `changed` (badges), `stale` and
`missing` (summary texts).

Lenses (docs/architecture/AiWorkflowPlan.md section 5): one lens is active at a time, and it decides what colors the boxes of the
definitions. `effects` (the default) colors a box by its kind, as above, and a description made with it has no `tooltip`
key (the snapshots under `tests/fixtures/display/` are of it). `structure` is computed from the outline alone
(section 5.7) and gives each definition one state, the worst that applies: `dead` (not reached from the entry point or from
a public definition through `callees`; a struct, enum or sum that is reached also reaches its `Create`, `Destroy`,
`Copy`, `Move`, `Equal` and `NotEqual`), `duplicate` (another function or method has the same `hash.signature` and
`hash.body` of the outline, docs/spec/integration-and-tooling.md Program Outline; an outline without hashes has none),
`large` (a function or method of 50 source lines or more, counted from the line of its name to the line of its closing
`}` in `source`) or `ok`. A box with no boxes inside it is also taller the more source lines it has: one layout unit per
line, at most 400 lines count, so the area of a leaf follows its size and a namespace or struct, whose height is the sum of
its children's, follows the size of what it holds. The measure is source lines, not instructions: the outline carries no
instruction counts. A namespace, struct, enum or sum takes the worst state of what is inside it (and its own), and
the first definition in path order that has that state is the one its tooltip names. The tooltip of a definition's box is
`<path>: <why>` with the path of the responsible definition: `dead, not reached from the entry point or a public
definition`, `duplicate of <path>`, `<n> lines, large`, `<n> lines`, or `ok` for a definition that has no span. Every
box of a definition gets a tooltip; texts and badges have `null`. `purity` colors each definition's box by the `purity` of
the outline (docs/spec/integration-and-tooling.md, Program Outline; an outline without it reads as `pure`) with the level
as the color token, and a namespace by its own level, which is the worst beneath it. The tooltip is the level, followed by
`, made by <path>` with the `purityCause` when that is another definition (the level alone when the box is the one
responsible or is pure), so a red namespace leads to the function that makes it red. The report of an entered box has a
`purity <level>` row and, when another definition is responsible, a link row to it. The sizes are those of the `effects`
lens. `level` needs an outline made with `--lint=raise` (docs/spec/integration-and-tooling.md, Program Outline, Level; a
plain outline gives one `error` text, `no lint counts`) and colors each definition's box `raisable` when its `raisable`
count is above 0, else `low_level` when its `lowLevel` count is, else `plain`; the tooltip is `<path>: <n> raisable, <m>
low-level` followed by `, first in <path>` when the first definition (in path order) whose own text holds the construct is another
one. The report of an entered box (and of the program) has a `level <n> raisable, <m> low-level` row, a `Fix all` link
row with the id `fix-all<path>` (just `fix-all` for the program) when something is raisable, and the definitions that hold
the constructs under `raisable in` and `low-level in`. `change` colors each definition's box by its class in a comparison with a base outline
(`describe(outline, entered, width, "change", notes, changesText)`, where `changesText` is the text `changes` makes, below):
the class is the color token, the tooltip is `<path>: <class>` (a namespace adds ` (<child>)`, the child that makes its class),
and the report of an entered box has a `change <class>` row and, for a namespace, a link row to that child. A definition the
comparison does not list reads as `unchanged`; a definition that is gone is not drawn, but colors the namespace that lost it
`removed`. Without a comparison (an empty `changesText`, or one that has a `problem`) the lens gives a description with one
`error` text, `no base` followed by `: <problem>` when there is one. `coverage` needs an outline made with `--coverage` (docs/spec/integration-and-tooling.md, Program
Outline, Coverage; a plain outline gives one `error` text, `no coverage`) and colors each definition's box `covered` when
every instruction of it was reached (`reached` at least `total`), `partial` when some were, `uncovered` when none was
(also a definition whose `total` is `null`: no test's module holds it) and `unknown` when its `coverage` is `null`; the
tooltip is `<path>: <r> of <t> instructions reached by <tests>` (the first three tests, then `and <n> more`; `, no test
reaches it` for none; `<path>: no coverage` for `unknown`). The report of an entered box (and of the program) has a
`coverage <r> of <t> instructions reached` row (the sum over the functions inside), the tests that reach the entered box
under `reached by` and the functions no test reaches under `not reached in`, each a link row. A lens name that is not
`effects`, `structure`, `purity`, `change`, `level`, `coverage` or `trust` gives a description with one `error` text (`no such lens`). `trust` needs the same outline as `coverage` (`no coverage` otherwise) and colors each box by its `trust` member: `contracted`, `tested` or `none`, `unknown` when it is `null`. The tooltip is `<path>: <level>`, with `, lowered by <function>` for a namespace or type whose level is below `contracted`, and `, reviewed` when the review notes mark it, so Reviewed shows next to the machine level (the badge and the `mark-reviewed` action come from the notes as in every lens). The report has a `trust <level>` row (`trust` for the program), a row counting the functions inside by level, and a link to the function that lowers an entered namespace.

Review queue (docs/architecture/AiWorkflowPlan.md section 5.6): a combined filter, not a color. A function is queued when it is not `pure` (its `purity` is another level), is not reviewed (the notes do not say `reviewed`: unreviewed, `changed` since the review, or another scheme; without notes nothing is reviewed), has machine trust `none` or `tested`, and is not a stdlib definition; a test, a namespace and a type are never queued. `reviewQueue(outline, notes)` returns it as JSON text `{"queueVersion": 1, "entries": [{"path": ..., "reasons": ["impure: <level>", "trust <level>", "<unreviewed | changed since review | review scheme changed>"]}]}` sorted by path (a text that is not an outline, or one made without `--coverage`, gives `{"queueVersion": 1, "problem": ...}`). The lens `queue` is the trust lens with the queue in the report (of the entered box, or of the program): a `review queue <n>` row, then per entry a link row that enters the box, a muted row with the reasons and, when the notes allow it, the `mark-reviewed<path>` row; after Mark reviewed the entry is gone on the next description. The editor chooses the lens in the
development area (below).

Review notes: `describe(outline, entered, width, lens, notes)` takes the text `review_notes` of `/std/outline_metadata` makes
(below; `describe` without it, or with an empty or other text, draws none of this). A definition of the project then has, after its
effect badges, the badge `reviewed` (token `reviewed`) when its Reviewed mark was made at the hash it has now, the badge
`changed since review` (token `changed`) when the mark is at another hash (`review scheme changed` for a mark made under
another hash scheme), and, when it has a hash and no valid mark, a `mark-reviewed<path>` box (token `link`, text `mark
reviewed`) that reports a click with that id (`mark-reviewed/app/open_port`; the id holds no `:` or `;`). A stale summary
(its stamp is not the hash the definition has now: it was written for an older body) has the color token `stale`
instead of `muted`: a summary is a claim, and this one is likely out of date. A definition with no summary has the text
row `no summary` (token `missing`). The header report of an entered box also has `reviewed <date>` under its summary when it
is reviewed, and, after the effect rows, the heading `stale summaries` and `missing summaries` (only when some exist),
each with one link row per definition inside the box, in path order. The report of the whole program lists them all. The
definitions of the standard library and of libraries have no notes and nothing of this.

The tree: `root` is the view box, which holds the report box followed by the boxes of the definitions shown (the
top-level definitions for the program, the children of the entered definition otherwise), each nested by its children
(namespace, struct, method). A definition's box holds a row of its name, kind (`namespace`, `struct`, `function`, ...)
and badges, then its summary when it has one, then `name(parameters) -> returns` for a function or method, then its
children. A box is a leaf when it holds none. The badges are the visibility (`public` or `private`; none for a
namespace) and one per effect the definition and everything it calls demand: `touches the network` for `net_io`,
`writes files` for `file_write` and `writes global state` for `global_write`; a namespace shows the union of what is
inside it, and other effects have no badge.

The header report is the first box in the view and describes the entered definition: its title row (path, kind, badges), the summary, the
signature, `source file:line`, then the effects used inside it, each as a text row (the badge label, or the effect's name)
followed by one link row per definition that is responsible for it, then `calls` and `called by` with a link row per
definition. A definition is responsible for an effect when it is inside the entered box, demands the effect, holds no
definitions of its own and calls nothing inside the box that demands it, so a link names where the effect enters the
box. For the whole program the report is the title `program`, `entry <path>` and the same effect rows. A link row is a
box with the path as `id` that holds one `link` text. Effects are listed in bytewise order.

`locate(outlineText, path)` gives a `Location` for the definition at `path`: `found`, `leaf` (it holds no definitions: a
click on it opens its source, a click on another box enters it), `file` and `line` of its source span as the outline spells
them (a file relative to the folder the compiler ran in). `found` is false for a text that is not an outline of version 1
and for a path with no definition. The editor's box view uses it (docs/architecture/NativeUiPlan.md section 19).

A text that is not an outline of version 1 (its parse error is the text) or an `entered` path with no definition gives a
description with the view box and one `error` text, so a renderer has one thing to draw. A cycle in `children` is cut at
64 levels.

### Instance count (`/std/outline`)

`instanceCount(outlineText, path) -> i32` gives how many instances the compiler made of the template at `path` (the
outline's `instances`; 0 for a definition that is no template, an unknown path or a text that is not an outline). The
editor's lowered pane uses it to list the instances `--dump-instance` can select
(docs/spec/integration-and-tooling.md, Dump one definition).

### Outline cursor (`/std/outline`)

`definition_at(outlineText, file, line) -> String` (`stdlib/std/outline/cursor.prime`) names the innermost function or method
of an outline (`primec --emit=outline`) whose `source` is in `file` (spelled as the outline spells it) and holds the 1-based
`line`; the empty String when none does (a line in a namespace or struct outside its functions, another file, line below 1, a
text that is not an outline). The editor uses it with `TextView.cursorLine()` to make the lowered pane follow the text cursor.

### Outline fixes (`/std/outline`)

`fix_files(outlineText, box) -> vector<String>` names the files (as the outline's `source.file`) that have raise-lint findings
inside `box` (a definition path; empty for the program), from an outline made with `--lint=raise`; empty for any other text.
`fix_edit(outlineText, box, file, source) -> RangeEdit` makes, from the text `source` of that file, the one replacement that
applies every finding inside `box` in it: `ok`, the range (`startLine`, `startColumn`, `endLine`, `endColumn`, from 1, columns
in bytes, the end exclusive), the new `text` of the range, the `count` applied and the `skipped` ones that overlapped the one
before. It is not `ok` (nothing is to be applied) when the text at a finding is not the finding's `original` (the file changed
since the lint) or the file has no finding inside the box. `TextView.replaceRange(startLine, startColumn, endLine,
endColumn, text)` (`ps_ui_text_view_replace_range`) applies such a range as one undoable change that marks the view modified.
The editor's `Fix all` refuses when a tab that holds one of the files has unsaved edits, applies one replacement per file,
saves it and builds the outline again.

### Outline changes (`/std/outline`)

`changes(baseText, currentText) -> String` (`import /std/outline/*`, stdlib/std/outline/changes.prime) compares two program
outlines (outline version 1, the base and the current one) and gives one change class per definition as JSON
(docs/architecture/AiWorkflowPlan.md section 5.5). It runs no git and draws nothing; the lens that colors the classes reads its result.

Classes, quietest first (the rank a namespace takes the highest of):

| Class | A definition both outlines have gets it when |
| --- | --- |
| `unchanged` | nothing below differs. A respelling is `unchanged`: the comparison reads `hash.signature` and `hash.body`, which do not depend on how the source was written, and a changed summary is not part of either hash |
| `reinstantiated` | its own hashes are equal, but what it takes from elsewhere differs: its inferred effects, its `callees`, its `purity` or its number of `instances` (a template that one more call site instantiates). The outline names no instance argument types, so a changed argument type shows only through these |
| `added` | the current outline has it and the base does not |
| `body_changed` | `hash.body` differs |
| `signature_changed` | `hash.signature` differs (a changed parameter, transform, template parameter or inferred return type) or its `kind` differs |
| `effects_changed` | its declared effects differ (a definition that declares none, which takes the default set, differs from one that declares an empty list), or its inferred effects differ and its own text changed too |
| `contract_changed` | its `contracts` differ. Contracts are part of the signature hash, but the class is louder than `effects_changed`. The key is read only when an outline has it, so no class is `contract_changed` until the outline carries contracts; an absent `contracts` equals an empty one |
| `removed` | the base outline has it and the current one does not |

Several differences give the loudest class that applies (`contract_changed` is checked first, then `effects_changed`, `signature_changed`, `body_changed`, `reinstantiated`). An inferred effect that
moved while the definition's own text did not (a caller of a callee that now prints) is `reinstantiated`, not
`effects_changed`: the caller was not edited. A namespace has no hash; it takes the highest rank among its children,
the children it lost included, and `child` names the first child that has it. Two outlines whose `hash.scheme` differs for
a definition both have cannot be compared: the result is a `problem`.

The text is `{"changesVersion":1,"definitions":[{"path","class","child"}...],"counts":{<class>:<number>...}}` with one
entry for every definition of the current outline in outline order, then one `removed` entry for each definition only the
base has (in the base's order). `child` is empty except for a namespace whose class comes from a child. `counts` has every
class, in the order of the table, with the number of definitions of that class. A text that is not an outline of version 1
(or two outlines of different hash schemes) gives `{"changesVersion":1,"problem":"..."}` and no `definitions`.

### The base outline of the change lens (`/std/ui/native`)

`BaseOutline` (`stdlib/std/ui/native/base_outline.prime`) gets the outline the change lens compares with: the outline of the
last commit of the project, by background processes one after the other, started only by `request(app, projectFolder)`
(the editor calls it when the change lens is chosen, and again when a new current outline arrives while that lens is in use;
nothing runs at launch or in another lens). The programs are named by absolute path because `startProcess` does not search
`PATH`: `/usr/bin/git rev-parse HEAD` names the commit; when `<project>/.ps/base/<commit>.outline.json` exists it is the answer
and nothing else runs; otherwise `/usr/bin/git archive --format=tar --prefix=<commit>/ --output=<project>/.ps/base/<commit>.tar
HEAD` writes the committed tree (git's index and working tree are not touched), `/usr/bin/tar -xf <that file> -C
<project>/.ps/base` unpacks it, `/bin/rm -f` removes the archive, and `primec --emit=outline --import-path <tree> <tree>/<entry>`
runs in `<project>/.ps/base/<commit>/`, its output is kept in `<commit>.outline.json` and is the base. All files are inside the
project's `.ps` folder, and the editor ignores `.prime` files under `.ps/` when it decides whether a change can change the outline.
A request while a run is in flight is answered when it ends, so a new current outline costs one `git rev-parse` and builds
the base again only for a commit it has not seen. `ready()` says there is a base (`text`); otherwise `problem` says why:
`not a git repository` (neither a `.git` folder nor a `.git` file in the project folder), `the repository has no commit`,
`the last commit has no .prime file at the top`, or `a step of reading the last commit failed`. `version` goes up whenever
`text` or `problem` changes. The base is the last commit only; a base per AI turn is not built (docs/roadmap/todo.md, TODO-7128).

### Project metadata (`/std/outline_metadata`)

`import /std/outline_metadata/*` reads and writes `ProjectRoot/.ps/metadata.json`: the facts about a project that are not
in its source (docs/architecture/AiWorkflowPlan.md section 4.3). It is a module of its own, so a program that does not review
definitions never loads it. It uses `/std/os` (`makeDirectories`) and `/std/text/view` (`readTextInto`, `writeText`), so
it runs on the VM (`primevm`, `primec --emit=vm`) and the optimized C++ backends.

A `Metadata` holds one `Mark` per definition path: the Reviewed mark (`hash`, `scheme`, `date`; `hash` is empty when there
is none) and the summary stamp (`summary` text and `summaryHash`, the hash the definition had when that text last
changed). `load_metadata(folder)` reads `folder/.ps/metadata.json`; a missing file is an empty value, and a file that
cannot be read, is not JSON or has another `formatVersion` is a value whose `problem` text names why. `save_metadata(folder,
metadata)` writes it, making `.ps` when needed, and returns 0, `-1` when the value has a `problem` (nothing is written, so
a newer or damaged file is never overwritten) or the code of the failed write; it leaves a file alone that already holds
the bytes. Methods of `Metadata`:

- `markReviewed(path, hash, scheme, date)` and `clearReview(path)` set and remove a Reviewed mark.
- `isReviewed(path, hash)` is true when the mark's hash is the given one. An edit that changes the canonical hash of a
  definition (docs/spec/integration-and-tooling.md, Program Outline, `hash`) therefore clears the mark in effect, and a
  respelling that keeps the hash does not.
- `reviewState(path, hash, scheme)` is `unreviewed`, `reviewed`, `changed` (a mark at another hash) or `scheme changed`
  (a mark made under another hash scheme: its hash cannot be compared, so it is reported, neither trusted nor cleared
  silently).
- `stampSummary(path, summary, hash)` stores the summary text with `hash` and returns true when the text is new; the same
  text keeps its older stamp, so a summary is stale when its stamp differs from the definition's hash now.
  `summaryStamp(path)` reads the stamp.

Review facts against an outline (`import /std/outline_metadata/*` too, stdlib/std/outline_metadata/review.prime). The
editor, not the compiler, compares the stamps with the hashes of the outline (docs/architecture/AiWorkflowPlan.md section 4.3): the
compiler never reads the metadata file.

- `stamp_summaries(metadata, outlineText) -> bool` records `stampSummary` for every definition of the project (a source unit
  `primary` or `import`; not `stdlib` or `library`) that has a hash and a summary, and is true when a stamp changed, which
  is when the file has to be saved. The same text keeps its older stamp, so a body edit makes the summary stale and a
  changed text with the same hash is stamped again and is not stale.
- `mark_definition_reviewed(metadata, outlineText, path, date) -> bool` stores a Reviewed mark at the `hash.whole` and
  `hash.scheme` the outline gives the definition; false for a path that is not a definition of the project or has no hash
  (a namespace).
- `review_notes(metadata, outlineText) -> String` is the JSON `{"notesVersion": 1, "definitions": {path: {"review",
  "date", "reviewable", "summary"}}}` for the definitions of the project in outline order: `review` is the `reviewState`
  of the definition at its hash, `date` the mark's, `reviewable` whether it has a hash, `summary` `fresh`, `stale` or
  `missing`. `describe` of `/std/outline` takes it (above).

The file is JSON with sorted keys and one definition per line:

```
{
"definitions": {
"/a/one": {"reviewed": {"date": "2026-12-08", "hash": "...", "scheme": "..."}, "summary": {"hash": "...", "text": "..."}},
"/b/two": {"reviewed": {"date": "2026-12-09", "hash": "...", "scheme": "..."}}
},
"formatVersion": 1
}
```

Definitions are in path order and the keys of every object in key order, so the file is the same whatever order the calls
came in, a round trip is byte-identical, and two people's edits to different definitions change different lines and
merge as plain text. `formatVersion` is 1; a reader of another version reports it and does not write. The file is
committed with the project; `.ps/cache` is not.

### VM inspector (`/std/inspector`)

`import /std/inspector/*` is the part of the VM inspector (docs/architecture/VmInspectorPlan.md) that does not draw: a client of the
debug session of `primevm --debug-dap` and the description of a stopped program's state. It needs `heap_alloc`, starts no
process and draws nothing; the editor's development mode (`apps/text_editor/main.prime`) starts the process with
`App.startProcess`, gives the module what the process writes and draws the description with the box view's painter.

- `DebugClient` is a state machine over the Debug Adapter Protocol (docs/spec/integration-and-tooling.md, `Content-Length`
  framing). `begin()` queues `initialize` and `launch`; `takeOutput() -> String` hands out the requests queued since the
  last call, the bytes to write to the process's standard input; `feed(piece)` takes a piece of its standard output (a frame
  can arrive in parts, and several in one piece; bytes before a frame are skipped) and `feedErrors(piece)` a piece of its
  standard error. The client answers `initialized` with the breakpoints and `configurationDone`, and each `stopped` event
  with a `primestruct/snapshot` request; `snapshot` is the answer of the last settled stop (docs/spec/vm-design.md "State
  snapshot") and `stops` counts them, so a window knows when to draw again. `resume()` sends `continue`; `stepLine()` steps to
  the next source line, into calls (a VM step is one instruction, so the client sends `next` again while the position, the
  function and the line, has not left the line it started on, at most 400 times, and publishes only the settled stop);
  `setBreakpoints(file, lines)` replaces the line breakpoints of one file and keeps those of the others (sent at once to a session that has started, for that file; one `setBreakpoints` request per file that has a line goes at `initialized`, in the order the files were first set; `clearBreakpoints()` drops all of them; a
  line the adapter answers with "ambiguous source breakpoint at line N; specify column (matches: a,b)" is sent again with
  the first column named, once per line, in `columns`);
  `finish()` sends `disconnect` and ends the session; `processEnded(status, timedOut)` says the process ended: a program that
  already ended (`exited`) leaves the session as it was, any other end is `DebugPhase.failed` with the first line the process
  wrote to its standard error, else "The program ended unexpectedly (status N)" or "The program ran out of time". `phase`
  is one of `DebugPhase.idle`, `starting`, `paused`, `running`, `exited` and `failed`; `reason` is the state in words
  ("Stopped at the start of the program", "Stopped at a breakpoint", "Stopped after a step", "The program ended with code
  11"); `exitCode` is the program's.
- `StateReader` reads a snapshot (`load(text)`, `valid()`, `stoppedTask()`, `frames()`, `topFrame()`, `topLine()`,
  `topFunction()`, `heapBlocks()`, `noOwner()` and short forms of the document's calls).
- `describe_inspector(snapshot, status, failed, controls, selected, areaWidth) -> String` writes the inspector as a display
  description of the vocabulary of `describe` above (one JSON object with `displayVersion`, `entered` `""`, `width`, `height`
  and `root`; every node has `type`, `id`, `x`, `y`, `width`, `height`, `color`, `text` and `children` in this order; the
  colors are the tokens of the outline display, never a color value), so the editor draws it with the same painter. At the top
  are the controls (`controls` is a `ControlState` of four bools: `run` shows Run alone, else `continueRun`, `step` and
  `stop` enable Continue, Step and Stop, and the ones that cannot be used are muted with no id; Boxes goes back to the box
  view) and the `status` line (`failed` draws it as an error). Below are the tree on the left (300 units wide) and the
  selected item on the right. The tree is **Call stack** (a row per frame of the stopped task, innermost first, `/main
  line 21`), **Objects** (namespace, then struct with its count, then its objects: the struct locals of the stopped
  task's frames, and heap blocks the typed walk reached that are typed as a struct; library structs (`/std/...`) and
  template instances are left out; a struct with more than 20 objects shows 5 and "N more") and **No owner** (the size of
  the live blocks no one owns, when there are some). A clickable row is a box with the id `dbg-sel:<key>`: `f:<n>` (frame
  `n`), `o:<n>:<local>` (a struct local of frame `n`), `h:<address>` (a heap block), `s:<type>` (a struct) and `n` (No
  owner); the controls have the ids `dbg-run`, `dbg-continue`, `dbg-step`, `dbg-stop` and `dbg-close`. The selected row is
  drawn with the `header` color. The right side shows, for a frame, its named locals (the temporaries `slotN` are left out),
  for an object its type and its fields value first (a nested struct is a heading with its fields indented), for a heap
  object its size, its retained bytes and where it was made (its fields are not read yet), for a struct a table with a row
  per object (the first 200) and a column per leaf field of the first struct local (the first 6), and for No owner the
  blocks with their sizes and allocation sites. The same snapshot, selection and width always give the same bytes.
- `describe_inspector_with_breakpoints(snapshot, status, failed, controls, selected, areaWidth, breakpoints)` is
  `describe_inspector` with the breakpoints a person has set listed under the controls: `breakpoints` is one `file:line`
  per line of text, drawn as a muted "Breakpoints" title and a row each, the box `dbg-bp:<n>` for the nth (a click removes
  it); empty text draws nothing, and `describe_inspector` is the call with empty text. `BreakpointSet` keeps them as pairs of
  an absolute file path and a line from 1, apart from any session: `toggle(file, line)` (true when it was set), `removeAt`,
  `linesOf(file)`, `distinctFiles()` (each file that has a line, in the order first set), `activeFile()` (the file toggled last) and `rows(folder)` (the file relative to `folder`).

The editor adds Run > Inspect Program (the project's entry under `primevm --debug-dap`, in a process of its own; only for
an opened project), Continue, Step and Stop Debugging, with the controls of the description as the same actions, and
Run > Toggle Breakpoint (cmd+shift+b), which sets the line breakpoint at the caret line of the current tab (a tab that has a
file; development mode only) or removes it (a click on a line number in the gutter of that tab does the same for that line,
and every tab with a file shows a red dot beside the lines that have a breakpoint), starts each later session with the breakpoints and, while a session goes, sends
them. A toggle while a session goes sends the lines of that file (the adapter keeps each file's until that file is sent again); a
new session starts with the breakpoints of every file, one request per file, after the client was cleared and given each file's lines. A crash
or a hang of the program ends or holds only the session; the editor goes on.

### Paths (`/std/path`)

`import /std/path/*` provides textual path functions for POSIX paths: the separator is `/`, and a path that starts with
`/` is absolute. They work on the text alone, with no file system access, no host call and no effect beyond
`heap_alloc`: they never check that a path exists, never follow a symbolic link and never read the working directory,
so `normalize("a/link/..")` is `a` whether or not `link` is a link. Windows separators and drive letters are not
interpreted. Every path parameter is a `StringView` (a literal passes as it is, a `String` as `s.view()`) and every
result is an owned `String`, except `is_absolute`.

- `join(base, path)`: `path` alone when it is absolute or `base` is empty, `base` alone when `path` is empty, else
  the two with one `/` between them (none is added when `base` already ends with one). Nothing is resolved:
  `join("a", "../b")` is `a/../b`, and `join("a", "/b")` is `/b`.
- `parent(path)`: the path without its last component and the separators before it. `parent("a/b/")` is `a`,
  `parent("/a")` and `parent("/")` are `/`, and a path with no separator, including `""`, gives `.`.
- `file_name(path)`: the last component, ignoring trailing separators: `file_name("a/b.txt/")` is `b.txt`;
  `file_name("")` and `file_name("/")` are `""`.
- `stem(path)` and `extension(path)`: the file name without and with its last extension. The extension keeps its
  dot: `extension("a/b.tar.gz")` is `.gz` and `stem` of it is `b.tar`. A name that starts with a dot (`.bashrc`) or
  ends with one (`a.`) has no extension, so `extension` gives `""` and `stem` gives the whole name.
- `is_absolute(path) -> bool`: the path starts with `/`.
- `normalize(path)`: removes `.` components and repeated and trailing separators and resolves `..` against the
  component before it. A `..` that has nothing to remove is kept at the start of a relative path (`../a`) and dropped
  at the root (`/..` is `/`). An empty relative result is `.`.
- `relative_to(path, base)`: the path that leads from `base` to `path`, both normalized first:
  `relative_to("/a/b/c", "/a")` is `b/c`, `relative_to("/a/x", "/a/b")` is `../x`, and the same path gives `.`. The
  result is `""` when the text cannot say: one path is absolute and the other is not, or the rest of `base` still
  contains `..` (`relative_to("a", "../b")`), since that depends on the working directory.

```prime
import /std/path/*
import /std/text/*
import /std/text/view/*

[return<int> effects(heap_alloc)]
main() {
  [String] source{join("src/app", "../lib/util.tar.gz")}
  [String] clean{normalize(source.view())}
  [bool] cleaned{clean.equalsText("src/lib/util.tar.gz")}
  if(!cleaned) {
    return(1i32)
  }
  [bool] split{stem(clean.view()).equalsText("util.tar") && extension(clean.view()).equalsText(".gz")}
  if(!split) {
    return(2i32)
  }
  [bool] placed{parent(clean.view()).equalsText("src/lib") && !is_absolute(clean.view())}
  if(!placed) {
    return(3i32)
  }
  [bool] related{relative_to("/work/src/lib", "/work/out").equalsText("../src/lib")}
  if(!related) {
    return(4i32)
  }
  return(0i32)
}
```

### C types (`/std/ffi`)

`import /std/ffi/*` names the C types a foreign function signature uses (docs/architecture/FfiPlan.md). Each integer name
is a type alias, the same type as its target (docs/spec/type-system.md, Type Aliases): `c_char` is `i8`, `c_short`
`i16`, `c_int` `i32`, `c_uint` `u32`, `c_long` and `c_ssize` `i64`, `c_ulong` and `c_size` `u64`. The widths are the LP64
ones of macOS arm64 and Linux x86_64; a target with 32-bit `long` needs its own table. `c_void` is an empty struct, the
pointee of `RawPointer<c_void>`. `RawPointer<T>` is a nullable address of a `T` that a foreign function returns or takes: a
struct of one `u64` `address` (0 is null), so safe code copies it, compares `address` and passes it on, and
`RawPointer<RawPointer<T>>` is an out parameter. It cannot be dereferenced (`RawPointer<T> cannot be dereferenced in safe
code`), indexed or borrowed, so it never stands for valid storage the way a `Pointer<T>` does; `checked<T>(raw)` (an `[unsafe_api]` function) is the
checked conversion to `Maybe<Pointer<T>>`: `none` for the address 0 and `some` for every other address, on every backend. `some`
means non-null and nothing more: `optexe` and native hold real machine addresses and cannot test them for liveness, so a
stale or foreign address gives `some` and the VM does not answer differently (TODO-7758 revisits this with the C-ABI bridge).
A typed `RawPointer<T>` cannot be built from an address outside `/std/ffi` (`RawPointer<i32> cannot be built from an address: make it with rawFrom, ...`); the null pointer `RawPointer<T>{}` and every `RawPointer<c_void>` can. A `RawPointer<T>` with a `T` other than `c_void` always points at a VM value (`rawFrom` of a local): `read`, `write` and a foreign call parameter of that type go through VM slots, and a foreign function that returns a typed pointer is rejected (`would be read as a VM value`). Memory C owns has the C layout, so such a function declares `RawPointer<c_void>`, and `readC<S>(raw)` and `writeC<S>(raw, value)` (`optcpp` and `optexe` only; `[unsafe_api]`, `effects(ffi)`) copy a `[struct layout(c)]` `S` between that memory and a VM value, field by field. `read<T>(raw)` and `write<T>(raw, value)` read and write through the address, and `rawFrom<T>(pointer)` makes a raw
address of a pointer to hand to foreign code; all three are `[unsafe_api]`, so a safe definition cannot call them. A null
or dangling address is the caller's fault: the VM faults on it by name, the C++ emitters and native leave it undefined, so
call `checked` first. `CppError` carries an `i32` code (0 when none is known) for `Result<T, CppError>`.

```
import /std/ffi/*

[return<int>]
main() {
  [c_uint] all_bits{convert<c_uint>(-1)}
  return(if(equal(all_bits, 4294967295u32), then() { 1 }, else() { 0 }))
}
```

### Build graph (`/std/build`)

`import /std/build/*` provides the values a build script works with (docs/architecture/BuildSystemPlan.md, sections 3 to 5): a
`Build` adds nodes to a `Graph` and `graph.export()` returns the graph as JSON. Nothing here runs anything, lists a
directory or starts a process; the module needs only the `heap_alloc` effect (its strings and vectors), which the
`build` run profile allows. Running the graph, the loader for `make.prime` and glob are later slices.

- `Compiler`: a snapshot of compiler settings with public fields `emitKind` (default `"exe"`), `optimization`
  (default 0), `entryPath` (default `"/main"`), and the lists `importPaths`, `transforms`, `defaultEffects` and
  `linkArgs`. Setters: `emit(kind)`, `optimize(level)`, `entry(path)`, `importPath(path)`, `transform(name)`,
  `defaultEffect(name)`, `linkArg(arg)`. A copy is independent of the original. `toJson()` returns it as a JSON object.
- `Foreign`: the settings of a foreign (C or C++) library, a value like `Compiler`: `Build.foreignC(header)` and
  `foreignCpp(header)` start one, and the setters `source(path)` (a C or C++ file linked in), `includeDir(path)`,
  `linkLib(name)`, `bindings(path)` (the file of `[extern]` declarations the archive is compiled from), `std(name)`,
  `prefixStrip(text)`, `handle(type, destroy)`, `pure(name)`, `only(name)`, `instantiate("ns::f<int>")` (a C++ function template instance), `effects(name)`, `inferEffects(on)` and
  `verifyEffects(on)` change it. `Build.foreignLibrary(name, settings)` adds the target `lib:<name>` (kind
  `foreign_library`, output `<name>.psa`): the runner compiles the bindings with `--emit=lib` and the sources, libraries and
  include directories as link arguments, and links like any library (`link`, `linkLibrary`, `watch`, `subproject`). The step
  depends on the header and every file it includes (the host compiler's `-MM` list), so editing a watched header
  rebuilds the archive and, because the downstream steps compare the symbols they used, not the downstream program. The
  archive carries the link arguments (Library Archive, `foreign`), so a program that links it needs none. A foreign
  library with a header and no `bindings` is declared by `primec-bindgen` (`primec bind`, Integration and Tooling,
  "Generating Bindings"): the step writes `<name>.bindings.prime` into the output directory and compiles that, with the
  header's directory as an include directory; `prefixStrip`, `handle(type, destroy)`, `pure`, `only` and
  `effects("function:effect,effect")` are the generator's policies, and the first `linkLib` names the `lib` key. A
  library with neither a header nor `bindings` is a problem of the export.
- `Build`: `compiler()` returns a `Compiler` with the defaults; `compile(name, cc, source)`, `executable(name, cc,
  source)` and `library(name, cc, source)` add a target with the settings `cc` has at the call; `link(executableName,
  libraryName)` adds the dependency edge of an executable on a library and `linkLibrary(libraryName, dependencyName)` the
  edge of a library on another (a library always compiles with `--emit=lib`, whatever `cc` says); `subproject(dir)` includes the graph of
  `<dir>/make.prime` (it records the folder; `primec build` runs that script and merges it, see Build Command,
  Subprojects; a folder named twice counts once); `option(name, default[, description])` declares a build option and returns its
  value (`--option name=value`, else the default; `bool`, `i32` or a `String` that is a literal, see Build Command,
  Options); `graph()` returns the `Graph` built so far. Names and sources are
  `StringView`s.
- `Graph`: `nodes` (a vector of `Node`), `nodeCount()` and `export()`; `run()` (`build_run`, `heap_alloc`) executes the
  graph at that point and is the one call that is not a pure value: the runner starts the script once per stage, `run`
  of an earlier stage returns, and the wanted one writes the export with `"incomplete":true` and ends the script
  (docs/spec/integration-and-tooling.md, Build Command, Stages). `exportStage(incomplete)` is `export` with that marker.
- `copy(name, from, to)` adds a copy step (id `copy:<name>`, kind `copy`, `source` the file relative to the project, `output`
  its place in the output directory, no `compiler` object, `"runnable":true`): the runner removes the target, copies the
  file as a new file and caches the step by the content hashes of the source and of the copy, so an unchanged source is not
  copied again and an edited or deleted copy re-runs only this step. A destination that is absolute or leaves the output
  directory, and a source that is not a file, are diagnostics of `primec build`.
- `step(name, inputs, outputs, source, function)` adds a function step (id `step:<name>`, kind `function`; TODO-5919):
  `inputs` and `outputs` are `vector<String>`s of the files the definition reads (relative to the project) and writes
  (relative to the output directory), `source` is the file with the definition and `function` its path, such as
  `"/generate"`. The node exports `source`, `function`, `inputs`, `outputs` and no `output` or `compiler` object, and the
  export gets `"selfContained":false` after `problems` (absent when no step is a function step). A step with no outputs
  is a problem (`step <name> declares no outputs`). The runner runs the definition in-process on a VM thread (see Build
  Command, Function steps). The sandbox of the definition is its own effect list under the ceiling that the runner
  applies, and its writes go through `/std/build_step`, described next.
- `primec build` deletes the `<output>.cpp` that `--emit=optexe` leaves next to the executable of an `optexe` step; the
  executable is the result.
- Node ids are derived from the target name: `compile:<name>`, `exe:<name>`, `copy:<name>`, `step:<name>`, `lib:<name>` and `link:<exe>><lib>` and `link:lib:<lib>><lib>`.
  A library's output is `<name>.psa`. Every node exports with `"runnable":true`; the runner builds libraries and links them
  (docs/spec/integration-and-tooling.md, Build Command, Libraries in a graph).
- `export()` is deterministic and compact: `{"version":1,"nodes":[...],"problems":[...]}`. Nodes are sorted by id (bytewise,
  then by their JSON text), so the order of the calls that built the graph does not show. A node has `id`, `kind`
  (`compile`, `executable`, `copy`, `function`, `library` or `link`), `name`, `source`, `output`, a `compiler` object (`emit`, `optimize`,
  `entry`, `import_paths`, `transforms`, `default_effects`, `link_args`, each list in call order) and `runnable`; a link
  has `from` and `to` instead of the target fields. `problems` is a list of messages in node order: `duplicate id <id>`
  for a second node with an id, and `link <id> names a missing executable|library <id>` for an edge whose target is
  not in the graph (the edge may be added before its targets). A graph with problems still exports. When
  `subproject` was called the export also has `"subprojects":[...]` (the folders, sorted bytewise) after `problems`, and when `option` was called `"options":[...]` (name, type, default, description and value as text, sorted by name). There are no hashes;
  the runner computes them.

```prime
import /std/build/*

[return<Graph> effects(heap_alloc)]
build([Build mut] b) {
  [Compiler mut] cc{b.compiler()}
  cc.emit("optexe")
  cc.optimize(2i32)
  [Compiler mut] vm{cc}
  vm.emit("vm")
  b.executable("app", cc, "src/main.prime")
  b.compile("app_vm", vm, "src/main.prime")
  return(b.graph())
}

[return<int> effects(heap_alloc)]
main() {
  [Build mut] b{Build{}}
  [Graph] graph{build(b)}
  return(graph.nodeCount())
}
```

### Function steps (`/std/build_step`)

`import /std/build_step/*` is what the definition of a function step (`Build.step` above) imports; it is not part of
`/std/build`, so a `make.prime` cannot call it (the build profile's import allowlist does not name it). Two host calls
back it, bound by `primec build` for the step that runs: a plain program that calls them fails with an unbound host
function.

- `write_output(path, text)` (`heap_alloc`) writes `text` to the file `path`, relative to the output directory, creating
  the folders in front of it and replacing an old file. The run stops with `build step <name> writes outside the output
  directory: <path>` when `path` is empty, absolute, leaves the directory with `..`, passes through a symbolic link that
  points out of it, or names a symbolic link. The check is in the host function, so it holds for every task the definition
  spawns.
- `project_path(relative)` (`heap_alloc`) returns the project directory followed by `/` and `relative`, a path `/std/file`
  can open whatever the working directory (the process keeps the directory it was started in).

```prime
import /std/build_step/*

[return<i32> effects(heap_alloc)]
generate() {
  write_output("generated.prime", "[return<i32>]\nmain() {\n  return(7i32)\n}\n")
  return(0i32)
}
```

The fixture `tests/fixtures/build/build_graph.prime` prints the export of a larger graph (two configurations of one
program, a library and a link edge) and checks that the String heap is balanced; its output is the golden file
`tests/fixtures/build/build_graph.golden.json`.

### SIMD (`/std/simd` and `/std/intrinsics/simd`)

Portable 128-bit SIMD is exposed through `/std/intrinsics/simd/*` and the style-aligned `std/simd` library
(`stdlib/std/simd/simd.prime` and `stdlib/std/simd/dsp.prime`). The underlying IR opcodes and deterministic lane
semantics are specified in [VM Design: Portable 128-bit SIMD](vm-design.md#portable-128-bit-simd).

#### Intrinsics (`/std/intrinsics/simd/*`)

- **Pure lane and dot intrinsics (6, `effects(none)` compatible, safe):**
  `simd_f32x4_dot`, `simd_f32x4_unary_lane`, `simd_f32x4_binary_lane`, `simd_f32x4_ternary_lane`,
  `simd_i32x4_unary_lane`, and `simd_i32x4_binary_lane`.
  Operation names and lane indices must be compile-time constants.
- **Contiguous buffer intrinsics (12, require an `unsafe` definition):**
  `simd_buf_extract_f32x4`, `simd_buf_extract_i32x4`, `simd_buf_extract_i16x8`, `simd_buf_extract_u8x16`,
  `simd_buf_splat_store`, `simd_buf_replace_lane`, `simd_buf_unary`, `simd_buf_binary`, `simd_buf_ternary`,
  `simd_buf_cmp`, `simd_buf_select`, and `simd_buf_shuffle`.
  Buffers must be `Pointer<u8>` contiguous 16-byte regions; `alignExp` (0..4) and op/lane/shuffle selectors must be
  compile-time constants. Because `HeapAllocBytes` is 8-byte aligned, stdlib helpers pass `alignExp = 3`.

#### Standard library (`std/simd`)

- **`stdlib/std/simd/simd.prime`** defines pure value types and methods:
  - `F32x4` (`f32x4_splat`, `get`, `set`, `add`, `sub`, `mul`, `div`, `fma`, `fnma`, `min`, `max`, `neg`, `abs`,
    `sqrt`, `floor`, `ceil`, `trunc`, `nearest`, `bitNot`, `bitAnd`, `bitOr`, `bitXor`, `bitAndNot`, `dot`)
  - `I32x4` (`i32x4_splat`, `get`, `set`, `add`, `sub`, `mul`, `min`, `max`, `satAdd`, `satSub`, `neg`, `abs`,
    `satNeg`, `satAbs`, `bitNot`, `bitAnd`, `bitOr`, `bitXor`, `bitAndNot`, `shl`, `shrS`, `shrU`)
  - `I16x8` (`i16x8_splat`, `get`, `set`; stored in widened `i32` lanes)
  - `U8x16` (`u8x16_splat`, `get`, `set`)
- **`stdlib/std/simd/dsp.prime`** defines `unsafe` `effects(none)` helpers over 8-byte aligned 16-byte `Pointer<u8>`
  buffers: `f32x4_buffer_{splat,get,load,store,add,sub,mul,div,fma,min,max,abs,neg,sqrt,cmp_gt,select}`,
  `i32x4_buffer_{splat,sat_add,sat_sub}`, `i16x8_buffer_{splat,get,sat_add,sat_sub}`,
  `u8x16_buffer_{splat,sat_add,sat_sub,blend,broadcast_lane0}`, and `scale_audio_block_f32x4`.

`std/math`'s `Vec4` and `Mat4` remain scalar until register-ABI lowering for 128-bit SIMD values lands.

#### Example

```prime
import /std/simd/*

[f32 effects(none)]
compute_dot() {
  [F32x4] a{F32x4{1.0, 2.0, 3.0, 4.0}}
  [F32x4] b{F32x4{2.0, 3.0, 4.0, 5.0}}
  [F32x4] scaled{a.mul(b)}
  return(scaled.dot(f32x4_splat(1.0)))
}

[int]
main() {
  [f32] total{compute_dot()}
  print_line(convert<i32>(total))
  return(0)
}
```
