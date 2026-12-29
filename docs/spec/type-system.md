# Type System v1

> Part of the [PrimeStruct specification index](../PrimeStruct.md). Classification: **normative (draft)**.

## Type System v1 (draft)

### Goals
- Deterministic, explicit typing across backends.
- Minimal implicit behavior; no hidden conversions.
- Portable core type set with explicit backend extensions.
- Whole-program checks remain supported, but local reasoning is preferred.

### Type Grammar (canonical)
- **Atomic:** `bool`, `i8`, `i16`, `i32`, `i64`, `u8`, `u16`, `u32`, `u64`, `f32`, `f64`, `string`, `void`, `Self`.
  `i8`, `i16`, `u16` and `u32` are fixed-width scalars (literals `5i8`, `5i16`, `5u16`, `5u32`; a literal outside the type's range is
  rejected, and a plain literal in range takes the type of the binding, parameter, return or other operand that expects it).
  A value of one of them mixed with another integer type needs an explicit `convert<T>(x)`, and `convert<T>` accepts every
  pair of scalar types. Equality and ordered comparison need both operands of one type. Arithmetic wraps within the width: `i8`, `i16`
  and `u16` live in an `i32` slot and `u32` in an `i64` slot, and the lowerer cuts the result back to the width after every
  operation that can leave it. On the VM a binding, parameter, return, literal, `convert<T>`, comparison, `print_line` and
  assignment of one of them runs (`convert<i8>(200)` is `-56`, `convert<u16>(-1)` is `65535`, `convert<u32>(-1)` is
  `4294967295`; widening keeps the value, `convert<u64>(convert<i8>(-1))` is `18446744073709551615`). `+ - * /`, `increment`/`decrement`,
  `& | ^ ~` and `<< >>` run on the VM, `--emit=optcpp`, `--emit=optexe`, native arm64 and Wasm and wrap at the width (`127i8 + 1i8` is `-128`, `0u16 - 1u16` is `65535`,
  `4294967295u32 * 2u32` is `4294967294`); shift counts are taken modulo the width; negation of `u16` and `u32` and mixing with
  other integer types are rejected. `convert<T>` of a float to one of them truncates through `i64` and saturates at the type's range (`convert<i8>(300.0)` is `127`, `convert<u16>(-1.0)` is `0`, a NaN is `0`). Lowering rejects other uses of `i8`, `i16` and `u16` with an unsupported scalar type diagnostic; `u32` runs on the full lowering surface (math builtins, struct methods, `layout(c)` fields, `vector<u32>`, `ReadSlice<u32>`, `WriteSlice<u32>`, `Maybe<u32>`, `Result<u32, E>`, and `pick`/`match`). A struct field of one of them, an `array<T>` element and a `Pointer<T>` or `Reference<T>` target hold the value in a slot like a local of that type (the struct layout reports the real width: 1, 2 or 4 bytes), so a store of an in-range value reads back unchanged and arithmetic wraps at the width before the store; an index past the end of an `array<i16>` faults as for any array. Other containers of `i8`, `i16` and `u16` (`vector<T>`, `map<K, V>`, `Result<T, E>`) are still rejected at lowering.
  `u8` is an unsigned byte (literals `65u8`, 0 to 255; larger literals are rejected). `+ - *` and `increment`/
  `decrement` wrap modulo 256, `/` and comparisons are unsigned, `convert<u8>(x)` keeps the low eight bits of an integer (`convert<u8>(300)` is 44; a float
  saturates instead, see Numeric Conversions), and a `u8` mixed with any other integer type needs an explicit `convert`. `u8` is a
  struct field of one byte, may cross the `[host]` boundary (zero-extended in the VM slot), and is VM-only until the
  native/C++/wasm/GLSL backends gain byte support. `pow`, `lerp` and negation reject `u8`; convert to `u64` first.
  **Integer overflow is defined wrapping** (decided 2026-12-15, TODO-7740). `+ - *`, negation, `increment`/`decrement`
  and `i32`/`i64` `/` wrap two's-complement at the type's width on every backend; there is no overflow trap and no undefined
  behaviour. With `a{2147483647}`, `a + 1` is `-2147483648`, `a * 2` is `-2`, and `-2147483648 / -1` is `-2147483648`;
  `9223372036854775807i64 + 1i64` is `-9223372036854775808`. Division by zero is still a runtime error. A function that
  must not overflow says so in its contract (`ensure(result >= a)`); overflow is not a safety obligation of `[prove]`
  (`docs/architecture/FormalVerificationPlan.md`).
  Element storage is packed: `vector<u8>` and `Pointer<u8>` buffers keep one byte per element in a VM byte region
  (a `Pointer<u8>` steps one byte), while `u8` locals and fields use a slot. `array<u8>` is packed too: the text
  filter that handles collection literals spells `array<u8>` as `vector<u8>` (outside strings, comments and import lines), so an
  `array<u8>` has the header (count, capacity) and the byte region of a `vector<u8>`, one byte per element, and it also
  has `push`, `reserve` and `view()`; every other `array<T>` keeps the inline slot form.
  Planned ([Strings, Text and Slices](strings-and-views.md)): `string` as a borrowed read-only UTF-8 view (literals
  are static `string`s), and the owned `String`.
- **Composite:** `array<T>`, `vector<T>`, `map<K, V>`, `Pointer<T>`, `Reference<T>`,
  stdlib-owned `soa<T>`, stdlib-owned `tuple<Ts...>`, and draft math value
  types (`Mat2`, `Mat3`, `Mat4`, `Quat`).
- **User types:** struct definitions and named aliases, including
  stdlib-owned scene descriptor structs imported from `/std/scene/*`.
- **Template applications:** `Name<T1, T2, ...>`.

### Type Aliases
A definition carrying `[alias<Target>]` names the type `Target`, so a long type is spelled out once:

```prime
[public alias<Function<void, Request, Reference<Response>>>]
Handler() {}
```

- **Declaration:** `[alias<Type>] Name() {}` at the root or inside a namespace; the definition has no parameters and no
  body. `public` makes the alias visible through an import (`import /lib/*` or `import /lib/Handler`), as for any
  definition; without it the alias is private to its namespace and the namespaces inside it. The target is any type
  text, including `Function`, `Reference`, `Pointer` and generic struct instances.
- **Use:** `Name` is replaced by its target wherever a type is written: a binding (`[Handler mut] handler`), a
  parameter, a field, a `return<Name>`, a template argument (`vector<Name>()`, `Reference<Name>`) and a brace
  constructor (`Name{...}` builds the target type). The name is looked up like a struct name: the enclosing
  namespaces first, then the root, then the imports. An alias is the same type as its target, not a new one: a value
  of the target type passes where the alias is expected and back, and diagnostics name the target.
- **Aliases of aliases** resolve to the final target. A cycle is an error naming it:
  `type alias cycle: /A -> /B -> /A`.
- **Generic aliases:** `[alias<Box<T>>] Wrapped<T>() {}` takes template arguments at its use: `Wrapped<i32>` is
  `Box<i32>`. The argument count must match (`type alias /Wrapped takes 1 template argument, 0 given`), and a
  non-generic alias takes none.
- **Lowering:** the `type-aliases` pass is the first semantic pass (before the transform pass, lambda closures and
  template monomorphization), so no later pass sees an alias. The alias definition stays as an empty struct, so an import of its
  path finds a definition; its name is not a usable type afterwards.

```prime
import /std/collections/*

[struct]
Box<T>() {
  [T] value{}
}

[alias<Box<i32>>]
IntBox() {}

[alias<Function<i32, i32>>]
Step() {}

[alias<Box<T>>]
Wrapped<T>() {}

[struct]
Holder() {
  [Step mut] step
}

[return<int> effects(heap_alloc)]
main() {
  [IntBox] cell{IntBox{[value] 7i32}}
  [Wrapped<i32>] wrapped{Wrapped<i32>{[value] 5i32}}
  [Holder mut] holder{Holder{[step] []([i32] x) { return(x + 1i32) }}}
  return(cell.value + wrapped.value + holder.step(10i32))
}
```

This runs on the VM, native and `optexe` and exits with 23. The semantic AST (`--dump-stage ast-semantic`) is the one
of the same program with `Box<i32>`, `Box<i32>` and `Function<i32, i32>` written out: the alias adds nothing to the IR.

### Core Type Set (portable)
- `bool`, `i32`, `i64`, `u64`, `u8`, `f32`, `f64`, `string`.
- `array<T>`, `vector<T>`, `map<K, V>` where parameters are core types.
- `soa<T>` for explicit structure-of-arrays storage of SoA-safe struct `T`.
  The public API is stdlib-owned on top of generic language/runtime SoA
  substrate rather than a compiler-owned collection contract. `soa_vector<T>`
  is a rejected compatibility spelling.
- `tuple<Ts...>` for heterogeneous product values implemented in stdlib
  `.prime` on top of generic type-pack storage and indexing substrate.
- Draft extension: `Mat2`, `Mat3`, `Mat4`, and `Quat` with explicit conversion-only interaction rules (not yet portable
  across backends).
- `Pointer<T>`, `Reference<T>` where `T` is primitive or a struct type.
- Capability-parameterized views are a core design direction, not yet a parsed
  surface: `Reference<T, Capability>` is the count-one view form and
  `Slice<T, Capability>` is the contiguous runtime-count view form. Both share
  semantic `View<T, Capability>` borrow, provenance, extent, and capability
  facts over valid `Pointer<T>` storage.
- User-defined structs with layout manifests.
- Types outside this set are backend-specific and must be rejected by backends that do not support them.

### Type Ownership Model (architectural direction)
The ownership matrix below is the canonical reference for which public type surfaces stay
language/runtime-owned, which remain hybrid, and which should move fully into stdlib
`.prime` implementations.

- `core`
  Public types/surfaces: fixed-width scalars (planned: `u8`), `string`, `array<T>`, `Pointer<T>`, `Reference<T>`,
  and the capability view model around `Reference<T, Capability>` / `Slice<T, Capability>`. Planned: `string`
  becomes the borrowed UTF-8 view of [Strings, Text and Slices](strings-and-views.md). Closures and
  `Function<R, A...>` are core too: the compiler generates their structs and the routines their addresses name from
  lambdas and conversions (value-lifecycle.md, Lambdas and Function values: a `Function` holds three function addresses
  and the closure's heap block), with no stdlib source.
  Ownership rule: language/runtime owns both the public surface and the substrate because other
  features depend on them directly.
  Migration stance: treat these as stable substrate; delete workaround routing around them instead
  of trying to de-builtinize them.
- `hybrid`
  Public types/surfaces: `Result<T, Error>`, `File<Mode>`, `Buffer<T>`, `/std/gfx/*`, and (planned) the owned
  `String`: its API and string heap live in the stdlib, with runtime substrate only for byte memory and the host
  boundary ([Strings, Text and Slices](strings-and-views.md)).
  Ownership rule: keep only minimal builtin/runtime substrate for propagation, host I/O, and
  device interaction. Imported value-carrying `Result<T, Error>` construction now has a
  stdlib-owned sum surface under `/std/result/*`; `Result.ok(value)`,
  `Result.map(result, fn)`, `Result.and_then(result, fn)`, and
  `Result.map2(left, right, fn)` remain typed value-carrying sum
  compatibility paths on IR-backed VM/native. Those paths accept local
  imported Result sum sources and direct calls returning imported Result sums.
  Imported
  status-only `Result<Error>` construction, `pick`, `try(...)`, and
  `Result.error(...)` / `Result.why(...)` operands now live in stdlib on
  IR-backed VM/native for local, direct-call, and dereferenced local
  pointer/reference sources. `?` propagation still uses the hybrid bridge.
  Migration stance: move public constructors, helper APIs, and error-domain behavior into stdlib
  `.prime` wherever practical, then delete the old compatibility paths once the bridge is empty.
- `stdlib-owned`
  Public types/surfaces: `Maybe<T>`, `vector<T>`, `map<K, V>`, the public
  `Map<K, V>` wrapper struct, `soa<T>`,
  `tuple<Ts...>`, and the `/std/scene` descriptor surface (`Scene`, `Node`,
  `Transform`, `Camera`, `Material`, `Light`, and `Primitive`).
  Ownership rule: public API should live in stdlib `.prime` on top of minimal generic substrate.
  Migration stance: prefer slices that replace type-named compiler special cases with generic
  allocation/layout/drop substrate, then delete the old compatibility paths.

- `vector<T>` and `map<K, V>` therefore still appear in the portable type set today, but that
  should not be read as a permanent compiler-owned collection contract.
- Final map/vector compiler-knowledge invariant: release validation runs the
  broad zero audit over production C++ so map/vector semantics and
  implementation stay in stdlib `.prime` plus `.psmeta` metadata files, while
  C++ treats them as ordinary included stdlib code on generic substrate rather
  than as type-specific compiler branches.
- `soa<T>` is the promoted stdlib-owned public collection spelling over the
  current SoA backing identity. `soa_vector<T>` and direct experimental SoA
  imports are rejected compatibility spellings, not ordinary public API.
- `tuple<Ts...>` is a stdlib-owned heterogeneous product type. It is not a
  compiler-owned tuple envelope, fixed-arity family, opcode, or backend runtime
  object.
- `/std/scene` is a stdlib-owned data model for renderer-facing descriptors.
  The compiler owns no scene graph, camera, material, light, or primitive
  special case; renderer/runtime slices consume authored scene records through
  ordinary imported stdlib definitions.

### Stdlib Surface-Style Boundary
This boundary is the scope reference for the stdlib surface-style cleanup lane in
`docs/roadmap/todo.md`. It decides which `stdlib/std` paths should read like
user-facing library code and which ones remain intentionally canonical,
bridge-oriented, or substrate-heavy while ownership migrations are still in
flight.

- **Style-aligned surface code:** `stdlib/std/math/*`, `stdlib/std/maybe/*`,
  `stdlib/std/file/*`, `stdlib/std/image/*`, `stdlib/std/ui/native/*`,
  `stdlib/std/ui/events/*`,
  `stdlib/std/scene/*`,
  `stdlib/std/collections/vector.prime`,
  `stdlib/std/collections/map.prime`,
  `stdlib/std/collections/errors.prime`,
  `stdlib/std/collections/soa.prime`,
  `stdlib/std/tuple/tuple.prime`, and
  `stdlib/std/gfx/gfx.prime`.
- **Internal implementation, bridge, or substrate code:** `stdlib/std/bench_non_math/*`,
  `stdlib/std/collections/collections.prime`,
  `stdlib/std/collections/experimental_vector.prime`,
  `stdlib/std/collections/experimental_map.prime`,
  `stdlib/std/collections/experimental_soa_vector.prime`,
  `stdlib/std/collections/experimental_soa_vector_conversions.prime`,
  `stdlib/std/collections/internal_*`, and
  `stdlib/std/gfx/experimental.prime`.
- **Mixed-directory rule:** `stdlib/std/collections` and `stdlib/std/gfx`
  remain mixed on purpose, so contributors should follow the file-level mapping
  above rather than assuming the whole directory has one style target.

Style-aligned modules should follow `docs/guides/CodeExamples.md`. The internal implementation or
bridge-oriented files may stay helper-heavy until the relevant migration or
cleanup TODO explicitly retargets them.

### Stdlib Module Inclusion Manifest
Stdlib import expansion may use small checked module metadata when a slash
import root should append a deterministic source file instead of scanning a
directory. The first manifest lives at `stdlib/std/modules.psmeta`. Each
`[module]` entry declares a `root` such as `/std/gfx` and a relative
`source_file` such as `std/gfx/gfx.prime`; `source_file` must stay under the
stdlib root and must name a `.prime` file. The compile pipeline consumes this
field before falling back to ordinary directory/module-file discovery, so
direct imports and wildcard imports can share the same manifest-owned module
root without adding new C++ path heuristics.

### Vector/Map Bridge Contract
This contract is the scope reference for future vector/map ownership-cutover
TODOs. Follow-on bridge tasks should share this boundary instead of
re-defining it piecemeal.

- **Bridge-owned public contract:** exact and wildcard `/std/collections`
  imports for `vector`/`map`, constructor and literal-rewrite surfaces for
  `vector<T>` and `map<K, V>`, collection helper families, compatibility
  spellings plus removed-helper diagnostics, semantic surface IDs, and lowerer
  dispatch metadata.
- **Stdlib-owned surface metadata:** canonical vector and map
  helper/import/constructor metadata is derived from `[public]` stdlib
  declarations by `StdlibSurfaceRegistry` (TODO-4635 deleted
  `stdlib/std/collections/surfaces.psmeta`). Production C++
  keeps the surface ids and registry APIs, but the canonical collection member
  lists, import aliases, lowering spellings, and vector mutator helper subset
  live with the stdlib collection source. Old vector compatibility spellings are
  intentionally absent from that metadata; rooted helper aliases are removed,
  and direct experimental vector source imports are rejected by import
  validation. Old rooted map helper aliases, `mapCount`-style wrapper
  spellings, and experimental map helper spellings are also absent from that
  metadata; direct experimental map imports and public `mapCount`-style
  wrapper bridges are rejected or retired, and lowerer/emitter production C++
  no longer adapts internal `mapCount`-style helper spellings as canonical map
  operations.
- **Migration-only seams:** experimental map implementation modules remain
  temporary compatibility seams. Rooted `/vector/*` and `/map/*` helper
  spellings no longer act as builtin compatibility aliases for canonical
  `/std/collections/*` helpers; explicit user definitions under those paths
  remain ordinary definitions.
- **User functions named like constructors:** a user definition named
  `vector`, `map` or `array` is an ordinary function. A call of it wins over
  the builtin constructor spelling in value position, as a bare statement and
  in block form; the statement's result is dropped like that of any other
  user function (it is not destroyed as a fresh builtin vector unless the
  function returns `vector<T>`).
- **Element reads of a builtin `vector<T>`:** `items[i]`, `at` and `at_unsafe` on a `vector<T>` call the helpers of
  `/std/collections/vector`, for a local and a parameter alike, so the file needs `import /std/collections/*`
  (or `/std/collections/vector/*`). Without it the read is `unknown call target: /std/collections/vector/at
  (indexing a vector needs import /std/collections/*)`.
- **Rooted same-path shadows (vector and map, symmetric):** an explicit user
  definition at a rooted same-path helper is an intentional override for the
  matching bare call on that receiver family, not a retiring alias. Bare
  `count(v)`, `count_ref(v)`, and `capacity(v)` on a `vector<T>` receiver call
  a user `/vector/count`, `/vector/count_ref`, or `/vector/capacity`
  definition when one exists. Bare `count(m)` and `count_ref(m)` on a
  `map<K, V>` receiver call a user `/map/count` or `/map/count_ref`
  definition in the same way (TODO-4809). Template monomorphization rewrites
  the call onto the rooted path before the canonical
  `/std/collections/*` import preference is considered, so the rooted shadow
  wins even when the canonical helper is also imported. Method sugar
  (`values.count()`) is not covered by this rule and keeps its
  canonical-helper routing. Because the call is resolved to a real
  definition, `--collect-diagnostics` reports its argument-count and
  argument-type mismatches against the rooted path (for example `argument
  count mismatch for /map/count`) alongside other diagnostics in the same
  definition or execution, instead of treating it as a builtin `count`.
  Example:
  ```
  [return<i32>]
  /map/count([map<i32, i32>] values) {
    return(96i32)
  }
  [return<i32>]
  main() {
    [map<i32, i32>] values{map<i32, i32>(1i32, 2i32)}
    return(count(values))   // calls /map/count, exits with 96
  }
  ```
- **Cutover status:** The vector/map adapter cutover is complete for semantic,
  template-monomorph, and lowerer helper path-candidate decisions; direct
  experimental vector source imports are rejected, map surface metadata is now
  stdlib-owned, and the surface manifest no longer advertises map compatibility
  spellings.
  Direct experimental map source imports are also rejected, public
  `mapCount`-style wrapper bridges are retired, semantic validation no longer
  recognizes `mapCount`-style helper names as special map branches, and release
  validation gates reject reintroduced semantic or lowerer/emitter
  `mapCount`-style adapter traces; TODO-4464 owns the remaining broad
  production C++ map-surface audit.
- **Compatibility adapter inventory:** map insert helper compatibility no
  longer lives in the central surface manifest; the `CollectionsMapHelpers`
  registry metadata now classifies only canonical `/std/collections/map/*`
  helpers. Definition/execution intra-body diagnostics no longer carry special
  removed-map helper classification branches, and semantic pre-dispatch helper
  path candidates no longer mirror rooted and canonical map helpers. Native tail
  map-access helper probes no longer count rooted `/map/*` imports or
  definitions as canonical map helper availability, and semantic helper-path
  preference no longer cross-resolves rooted `/map/*` and canonical
  `/std/collections/map/*` definitions, and semantic method resolution no
  longer treats explicit rooted `/map/*` method targets as canonical
  `/std/collections/map/*` helper calls, and inline/native dispatch no longer
  treats rooted `/map/*` or experimental map helper raw paths as canonical map
  helper aliases. The internal `mapCount`-style `.prime` implementation names
  now lower as ordinary helper definitions rather than lowerer/emitter adapter
  spellings. Template
  monomorphization still asks the registry for preferred experimental
  vector/SoA helper spellings instead of carrying bespoke
  canonical-to-experimental helper maps. SoA public helper, constructor,
  import-alias, field-view, and conversion metadata is derived from
  `[public]` stdlib declarations by `StdlibSurfaceRegistry` (TODO-4635
  replaced `stdlib/std/collections/surfaces.psmeta`). The
  `soa<T>` public surface is declared in stdlib without old `soa_vector`, rooted
  `/soa_vector`, mixed-helper, experimental wrapper, or conversion-helper
  compatibility spellings. The registry keeps surface ids and generic APIs in C++,
  but it no longer owns SoA public collection member lists, import aliases,
  helper aliases, constructor spellings, or conversion spellings as handwritten
  tables.
  Vector/map and SoA constructor compatibility is metadata-backed by the
  constructor surface adapters outside the removed map compatibility spellings.
  Gfx Buffer helper compatibility is routed through
  `StdlibSurfaceRegistry::GfxBufferHelpers` for canonical `/std/gfx/Buffer/*`,
  legacy `/std/gfx/experimental/Buffer/*`, and rooted `/Buffer/*` helper
  spellings before semantic gfx-buffer rewrites and GPU wrapper diagnostics
  choose canonical builtin targets. Remaining explicit removed-helper
  diagnostics, import spellings, wildcard expansion, user-defined helper
  precedence, field-view field-name lowering, gfx constructor sugar, and lowerer
  raw-path dispatch checks are syntax/provenance-owned or lowering-owned.
- **Internal implementation seams:** `/std/collections/internal_vector/*`
  owns the canonical vector backing adapter while preserving the current
  `/std/collections/experimental_vector/Vector` compatibility type identity.
  `/std/collections/experimental_vector/*` is rejected as a source import and
  remains only as a legacy forwarding shim behind the internal vector module.
  `/std/collections/internal_map/*` owns the canonical map backing adapter
  while preserving the current `/std/collections/experimental_map/Map`
  compatibility type identity. `/std/collections/experimental_map/*` is
  rejected as a source import and remains only as a legacy forwarding shim
  behind the internal map module.
- **Out of scope for this bridge lane:** `array<T>` core ownership, promoted
  `soa<T>` implementation details, and runtime storage/allocator
  redesign stay outside the vector/map bridge contract and require separate
  TODO lanes when they move.

### Stdlib De-Experimentalization Policy
This policy is the scope reference for the stdlib de-experimentalization lane
in `docs/roadmap/todo.md`. Use it to classify every `experimental` stdlib namespace
before renaming, deleting, or promoting that surface.

- **Canonical public API:** a non-`experimental` namespace that docs, examples,
  and future compiler-path authority should treat as the long-term user-facing
  contract.
- **Temporary compatibility namespace:** an `experimental` namespace that
  remains importable only to preserve current behavior while the canonical
  namespace or maturity decision finishes. Every compatibility namespace must
  get an explicit exit or downgrade TODO before work starts to retire, promote,
  or reclassify it.
- **Internal substrate/helper namespace:** an `experimental` namespace that is
  implementation plumbing rather than public API. It may stay imported by
  wrappers, conformance harnesses, or bridge code, but it should not be
  presented as an ordinary user-facing contract.
- **Default rule:** no `experimental` namespace counts as canonical public API
  by default. If a surface still needs public incubation, the docs must say so
  explicitly, and future promotion or retirement work must be tied to a
  concrete TODO instead of relying on blanket `experimental` wording.

Current `stdlib/std` experimental and internal module classification:

| Namespace family | Current role | Current interpretation | Follow-up |
| --- | --- | --- | --- |
| `/std/collections/vector/*` | Internal substrate/helper namespace | Internal vector backing adapter used by canonical `/std/collections/vector/*`; it preserves the current compatibility `Vector<T>` type identity until the final vector surface audit. | TODO-4373 |
| `/std/collections/experimental_vector/*` | Rejected compatibility namespace | Direct source imports are rejected; the shim remains only as legacy forwarding storage identity behind `/std/collections/vector/*` until the final vector surface audit. | TODO-4373 |
| `/std/collections/experimental_map/*` | Rejected compatibility namespace | Direct source imports are rejected; the shim remains only as legacy forwarding storage identity behind `/std/collections/map/*` until the final map surface audit. | TODO-4464 |
| `/std/gfx/experimental/*` | Temporary compatibility namespace | Legacy compatibility shim over canonical `/std/gfx/*`; no longer part of the public gfx contract and retained only for targeted compatibility coverage while the residual seam remains importable. | none |
| `/std/collections/experimental_soa_vector/*` | Retired compatibility namespace | Retired and merged into `/std/collections/soa/*` (TODO-4633); direct source imports are rejected. Ordinary code must use `/std/collections/soa/*`. | none |
| `/std/collections/experimental_soa_vector_conversions/*` | Retired compatibility namespace | Retired and merged into `/std/collections/soa/*` (TODO-4633); direct source imports are rejected. Conversion helpers are now part of `/std/collections/soa/*`. | none |
| `/std/collections/buffer_checked/*` | Internal substrate/helper namespace | Explicitly internal checked buffer plumbing for container conformance and memory-wrapper flows, not a stable user-facing stdlib API. Renamed from `internal_buffer_checked` in TODO-4634. | none |
| `/std/collections/buffer_unchecked/*` | Internal substrate/helper namespace | Explicitly internal unchecked buffer plumbing for container conformance and memory-wrapper flows, not a stable user-facing stdlib API. Renamed from `internal_buffer_unchecked` in TODO-4634. | none |
| `/std/collections/soa_storage/*` | Internal substrate/helper namespace | Explicitly internal SoA storage/layout plumbing used by wrappers and lowering bridges, not a canonical surface contract. Renamed from `internal_soa_storage` in TODO-4633. | none |

The policy implication is immediate: vector/map/gfx/SoA work should prefer
canonical non-`experimental` namespaces in docs and compiler authority, while
substrate helpers should be treated as explicit implementation namespaces
rather than as candidate public APIs.

### SoA Public Collection Contract
This section is the scope reference for the promoted `soa<T>` public
surface. It remains separate from vector/map implementation details because SoA
uses a distinct structure-of-arrays substrate and field-view invalidation model.

- **Current status:** `soa<T>` is the promoted stdlib-owned public collection
  type spelling and normalizes onto the existing SoA backing identity.
  `soa_vector<T>` and direct experimental SoA imports are rejected
  compatibility spellings; ordinary public code should use the canonical SoA
  namespace below.
- **Current user-facing surface:** `/std/collections/soa/*` is the canonical
  public helper spelling. The canonical wrapper owns ordinary constructor,
  count/get/ref, reserve/push, field-view, and AoS conversion helper names.
  Old `soa_vector<T>`, `/std/collections/soa_vector/*`,
  `/std/collections/soa_vector_conversions/*`, rooted `/soa_vector/*`,
  `SoaVector<T>`, `soaVector*`, and direct experimental SoA imports are
  rejected compatibility spellings. One source-locked wildcard canonical
  parity program runs
  across C++ emitter, VM, and native for construction/read/ref/mutator,
  field-view, and conversion behavior without direct experimental SoA imports
  in the test source. The canonical ECS example lives at
  `examples/3.Surface/soa_ecs.prime`.
- **Stdlib-owned surface metadata:** canonical `soa` helper/import/constructor,
  field-view, and conversion metadata is derived from `[public]` stdlib
  declarations by `StdlibSurfaceRegistry`. Generic compiler/runtime SoA substrate
  metadata remains separate.
- **Rejected compatibility seams:** `/std/collections/soa_vector*` and
  `/std/collections/experimental_soa_vector*` direct imports reject with a
  stable diagnostic pointing users to `/std/collections/soa/*`. `soa_vector<T>`
  type spelling also rejects in favor of `soa<T>`.
- **Internal substrate:** Implementation helpers are consolidated into
  `/std/collections/soa/*` (merged from `internal_soa_vector`,
  `internal_soa_vector_conversions`, `experimental_soa_vector`, and
  `experimental_soa_vector_conversions` in TODO-4633) and
  `/std/collections/soa_storage/*` (renamed from `internal_soa_storage` in
  TODO-4633). None of these are public APIs. The inline-parameter and direct
  lowerer wrapper-dispatch bridges no longer use rooted `/soa_vector/*`,
  `/to_aos`, or `/to_aos_ref` spellings as hidden raw fallbacks.
- **Promoted contract:** public behavior is owned by canonical stdlib surfaces
  and the remaining compiler/runtime pieces are generic substrate rather than
  SoA-specific compatibility paths:
  - Construction, read/ref, mutator, and field-view helpers are spelled through
    `/std/collections/soa/*` with `soa<T>` public type spelling; method sugar
    lowers to those same canonical helpers and preserves deterministic
    user-helper shadowing.
  - AoS/SoA conversions are spelled through `/std/collections/soa/*`;
    conversion receivers do not require direct imports of experimental
    conversion modules or legacy `/std/collections/soa_vector*` modules in
    ordinary code.
  - Borrowed `ref(...)` values, field views, structural mutation, explicit
    conversions, owner destroy, and scope exit share one documented
    invalidation model, and invalid escapes fail with deterministic diagnostics.
  - C++ emitter, VM, and native coverage exercise the same canonical
    construction/read/ref/mutator, field-view, and conversion programs where
    each backend supports the feature; unsupported paths reject explicitly
    instead of falling back to hidden raw-builtin behavior.
  - `/std/collections/soa_storage/*` remains implementation-only;
    direct old SoA compatibility imports are rejected.

### Generic SoA Substrate Boundary
This boundary is the scope reference for keeping compiler/runtime-owned SoA
behavior separate from the public `soa<T>` collection surface. It exists so
future `soa` work can delete public collection special cases without deleting
the generic layout and storage primitives that the stdlib wrapper still needs.

- **Public collection surface:** user code should spell the collection as
  `soa<T>` and import `/std/collections/soa/*`. Public construction,
  count/get/ref, push/reserve, field-view, conversion helper names, import
  aliases, and compatibility spelling rejection belong in stdlib wrapper
  modules or focused diagnostics, not in compiler-owned policy.
- **Accessor naming rule:** the soa accessor family composes two axes:
  the base name says what is returned (`get` = value, `ref` =
  `Reference<T>`), and the `_ref` suffix says the receiver is borrowed
  (`Reference<SoaVector<T>>`). `ref_ref` is therefore `ref` on a borrowed
  receiver, the same `<accessor>_ref` form as `count_ref`/`get_ref`; the
  suffix is the language-wide borrowed-receiver convention (vector and
  map use it too), so the name is intentionally not special-cased.
- **No-import helper rule:** the public helpers (`count`/`count_ref`,
  `get`/`get_ref`, `ref`/`ref_ref`, `to_aos`/`to_aos_ref`, `push`,
  `reserve`) exist only as `/std/collections/soa/*` wrappers. When a call
  to one of them has a `soa<T>` (or `SoaVector<T>`) receiver and the
  wrapper is not visible (neither `/std/collections/soa/*` nor
  `/std/collections/*` is imported), semantic validation rejects it with
  `soa helper requires import /std/collections/soa/*: <helper>`. The rule
  is the same for read helpers and mutators and for every spelling: bare
  (`count(values)`), method (`values.push(...)`), slash-method
  (`values./soa/count()`), rooted (`/soa/count(values)`), and canonical
  (`/std/collections/soa/count(values)`). A user same-path shadow
  (`/soa/<helper>` or root `/<helper>`) still wins and is not rejected.
  Constructing `soa<T>()` without the import stays allowed. No helper call
  reaches IR lowering without its wrapper definition.
  ```
  import /std/collections/soa/*

  [struct reflect]
  Particle() {
    [i32] x{1i32}
  }

  [effects(heap_alloc), return<int>]
  main() {
    [soa<Particle> mut] values{soa<Particle>()}
    values.push(Particle(3i32))
    return(values.count())
  }
  ```
  Dropping the import line from this example makes both `values.push(...)`
  and `values.count()` fail semantic validation with the diagnostic above.
- **Rooted helper rule:** with the wrapper visible, a rooted direct call
  `/soa/<helper>(values, ...)` on a `soa<T>` receiver is the non-method
  twin of the slash-method form `values./soa/<helper>(...)` and routes the
  same way for every public helper (`count`, `get`, `ref`, `to_aos`,
  `push`, `reserve` and their `_ref` variants): to a visible user
  `/soa/<helper>` shadow when one exists, otherwise to the canonical
  `/std/collections/soa/<helper>` wrapper. A rooted call on a non-soa
  receiver (for example `vector<i32>`) still rejects with
  `unknown call target: /soa/<helper>`, and no diagnostic names the
  retired `/std/collections/soa_vector/*` family.
  ```
  import /std/collections/*
  import /std/collections/soa/*

  [struct reflect]
  Particle() {
    [i32] x{3i32}
  }

  [effects(heap_alloc), return<int>]
  main() {
    [soa<Particle> mut] values{soa<Particle>()}
    /soa/reserve(values, 4i32)
    /soa/push(values, Particle{})
    [int] counted{/soa/count(values)}
    [Particle] picked{/soa/get(values, 0i32)}
    [Particle] borrowed{/soa/ref(values, 0i32)}
    [int] unpacked{/soa/to_aos(values).count()}
    return(plus(plus(counted, unpacked), plus(picked.x, borrowed.x)))
  }
  ```
  This exits with 8 on vm and native.
- **Allowed compiler/runtime substrate:** field-layout/codegen/introspection,
  generated `SoaSchema*` metadata, `SoaColumn<T>` column storage,
  `SoaFieldView<T>` non-owning field views, checked-buffer allocation/growth,
  byte-addressable field-slot addressing, borrow-root provenance, and
  invalidation tracking may remain compiler/runtime-owned when they are generic
  over reflected storage rather than public collection helper names.
- **Internal `.prime` substrate fixtures:** `/std/collections/soa_storage/*`
  owns `SoaColumn<T>`, `SoaColumnsN<...>`, `SoaFieldView<T>`,
  `soaColumnFieldSlotUnsafe<Struct, Field>(...)`, and field-view read/ref/write
  helpers. Reflection runtime coverage imports that storage module to exercise
  generated `SoaSchema*` and `SoaSchemaStorage` helpers without using public
  `soa_vector` collection helpers.
- **Rejected compatibility names:** `soa_vector<T>`,
  `/std/collections/soa_vector/*`, rooted `/soa_vector/*`, `SoaVector<T>`,
  `soaVector*`, and direct experimental SoA imports are no longer public
  collection spellings. Focused rejection tests keep their diagnostics stable.
- **Current helper-lowering gap:** canonical `soa<T>` construction, helper
  calls, field-view borrow roots, and live structural-mutation invalidation
  are covered now. Remaining SoA public-surface work should move helper
  behavior through ordinary `.prime` bodies before compatibility cleanup.

### Numeric Conversions

`convert<T>(x)` between the numeric types has one meaning on every backend. The rules follow C++ where C++ defines the
result and fix a result where C++ leaves it undefined.

- **Integer to integer** wraps modulo 2^N of the target width N, like a C++ conversion to an unsigned type; a signed
  target reads the wrapped bits as two's complement. `convert<i32>(4294967297i64)` is `1` and equals `1i32`,
  `convert<i32>(2147483648i64)` is `-2147483648`, `convert<i32>(18446744073709551615u64)` is `-1`, and
  `convert<u8>(300)` is `44`. Widening keeps the value: an `i32` widens by sign extension (`convert<u64>(-1i32)` is
  `18446744073709551615`), a `u8` by zero extension.

- **Float to integer** truncates toward zero. A value beyond the target's range, and an infinity, becomes the target's
  minimum or maximum; NaN becomes `0`; a float below zero converts to `0` for an unsigned target (`u64`, `u8`). The
  conversion never faults and never wraps: `convert<i32>(3000000000.0)` is `2147483647`, `convert<u64>(-1.0)` is `0`,
  `convert<u8>(300.0)` is `255`, `convert<i64>(1.0 / 0.0)` is `9223372036854775807`, and a NaN converts to `0`. C++ leaves
  the out of range and NaN cases undefined; the VM, native and C++ backends all give the result above, and the C++
  emitters cast only a value strictly inside the target's range. A float converts to `u8` through `u64` and then
  clamps at 255.
- **Backends.** The rules hold on the VM, `optcpp`/`optexe`, `cpp`/`exe` and arm64 native (the matrix suite
  `program_matrix.conversions` runs them on each). Wasm emits the saturating truncations (`i32.trunc_sat_f64_s` and the
  rest, prefix `0xfc`), which have exactly this rule; the emitter test checks the bytes and a compile-run suite runs the output under Node and compares it with the VM. GLSL is the narrowed profile (32-bit integers and `f32` payloads) and already clamps and maps NaN to 0 at the
  32-bit limits, so a `u64` saturates at 2147483647 there. Gap: x86_64 native float to integer keeps the CPU's result for NaN
  and out of range values (TODO-6059, deferred). Wasm types every local and parameter by the values it holds (an IR local carries no type), narrows an `i64`
  with `i32.wrap_i64` (modulo 2^32, like the VM's `SextI32`) and widens an `i32` with `i64.extend_i32_s`; `u8` is not
  supported on Wasm.

```
[effects(io_out), return<int>]
main() {
  print_line(convert<i32>(4294967297i64))  // 1
  print_line(convert<i32>(2147483648i64))  // -2147483648
  print_line(convert<u8>(300))             // 44
  print_line(convert<u8>(300.0f64))        // 255
  print_line(convert<i32>(3000000000.0f64))  // 2147483647
  print_line(convert<u64>(-1.0f64))        // 0
  print_line(convert<i64>(0.0f64 / 0.0f64))  // 0
  return(0i32)
}
```

### Backend Profiles
- A definition is well-typed only with respect to a backend profile.
- Profiles include: `vm_native`, `glsl`, `cpp`.
- Each profile declares supported types, effects, and constructs.
- A definition may declare `[profile(vm_native, cpp)]`. If omitted, the compiler target profile is used.

### Typing Context
- Type checking runs after import expansion and namespace resolution.
- The typing context maps local bindings, parameters, signatures, struct layouts, and import aliases to resolved types.

### Expression Rules
- **Literals:** fixed type determined by suffix (`1i32`, `2u64`, `3u8`, `1.0f32`, `"hi"utf8`, `true`).
  A plain integer literal adopts an `i64`, `u64`, `u8`, `f64` or `f32` that a binding, return, argument or unsigned
  operand expects when its value fits (see Literals and Composite Construction, Expected-type literals).
  A literal with an explicit suffix (`5i32`) keeps that type.
- **Bindings:** declared type in the transform list, or `auto` if omitted.
  A binding initializer takes its declared type exactly. A float of the other width is never converted implicitly,
  in either direction: `[f64] z{a}` for an `f32` value `a` and `[f32] z{2.5f64}` are `binding initializer type
  mismatch: expected f64 got f32; write convert<f64>(...)` (and the `f32` form); write `[f64] z{convert<f64>(a)}`
  (or a plain literal, `[f64] z{1.5}`). A call argument of the other float width for an `f32` or `f64` parameter is
  the same `argument type mismatch`, and so is an integer or `bool` value for an `f32` or `f64` parameter
  (`take(a)` for an `i32` `a` is `argument type mismatch for /take parameter v: expected f64 got i32; write
  convert<f64>(...)`); a plain literal there takes the parameter's type. The software `integer`, `decimal` and `complex` bindings keep accepting the
  narrower scalars, which they hold without loss.
- **Calls:** well-typed if the callee resolves to a definition or builtin, and every argument matches the parameter
  type. A `vector<T>` is not an `array<T>`: passing one to an `[array<T>]` parameter is `argument type mismatch for
  /first parameter values: expected array<i32> got vector<i32>`, as a map or `soa<T>` argument there is.
- **Constructors:** value construction uses brace forms (`Type{...}` and context-typed `{...}`), never call syntax.
  Struct constructors map positional/labeled entries to fields; all fields must be provided or defaulted.
  Each value takes its field's type exactly: a value of another fixed-width scalar type (`i32`, `i64`, `u64`, `u8`,
  `f32`, `f64`, `bool`) is `field initializer type mismatch for /Holder field v: expected f64 got f32; write
  convert<f64>(...)`, positional or labeled; a plain literal takes the field's type.
- **`convert<T>` and `T{...}`:** explicit conversions; `T` must be a supported conversion target.
- **`assign(target, value)`:** allowed only when `target` is mutable and `value` has the exact same type.
  For the primitive scalars (`i32`, `i64`, `u64`, `u8`, `f32`, `f64`, `bool`) this is the diagnostic
  `assign value type mismatch: expected i64, got f64`, whether the target is a local, a `Reference` or `Pointer`
  dereference (`*r = 2.5f64`) or a field; there is no widening, narrowing or bool conversion on assignment, write
  `convert<T>(value)`. A struct target is compared by struct path (same message).
- **Matrix/quaternion operators (draft):** matrix and quaternion arithmetic is explicit and shape-checked; no implicit
  widening or family conversion is allowed.
- **Control flow:** `if`, `while`, and `for` conditions must be `bool`. `loop(count)` requires an integer type.
- **Pointers/references:** targets are restricted as described in pointer rules; no implicit conversions.

### Definition Rules
- Parameters use binding syntax and must resolve to concrete types before lowering (per instantiation).
- Return types are explicit (`return<T>`) or inferred from `return(value)` sites when `return<auto>` is used.
- All `return(value)` statements in a definition must agree on the same type.
- `return()` is only valid for `void`.

### Inference Rules
- `auto` is allowed on bindings, parameters, and return transforms.
- Signature `auto` introduces implicit template parameters; template arguments are inferred per call site from
  parameter and return constraints.
- Binding `auto` is inferred from the initializer within the definition.
- Unresolved or conflicting `auto` is a diagnostic.

### Traits and Constraints
- Traits are explicit requirements over named functions (not operators).
- Trait constraints are explicit in signatures; no inference of trait bounds.
- A type satisfies a trait if all required functions resolve in the current program and backend profile.
- Minimal built-in traits:
  - `Additive<T>` requires `plus(T, T) -> T`.
  - `Multiplicative<T>` requires `multiply(T, T) -> T`.
  - `Comparable<T>` requires `equal(T, T) -> bool` and `less_than(T, T) -> bool`.
  - `Indexable<T, Elem>` requires `count(T) -> i32` and `at(T, i32) -> Elem`.
Example (trait constraints are transforms on definitions):
```
[return<i32> Additive<i32> Comparable<i32>]
sum([i32] left, [i32] right) {
  return(plus(left, right))
}
```

Existing transform-style trait constraints such as `[Additive<i32>]` remain
source-compatible compatibility vocabulary. New procedural generic code should
prefer the requirement predicate vocabulary, for example
`[require<meta.has_trait<typeof<value>>(Additive)>]`, so trait checks compose
with type equality, construction, lifecycle, field/member, and compile-time
value predicates in one `require<...>` transform.

### Parametric Types
- Type parameters are explicit in signatures or implicit via `auto` in signatures.
- Type arguments must be fully concrete before lowering.
- Template argument inference is limited to local call sites.

### User Types Named Like Builtin Types
- A program may define its own struct named like a builtin generic type. The builtin type needs template arguments
  and a user struct of that name does not take any, so the two spellings never collide: a bare `Task` (a binding type,
  a field, a parameter or return type, or the construction `Task{...}`) names the user's struct, and `Task<T>` stays the
  builtin task handle (`[Task<i32>] handle{[spawn] work()}`, `wait(handle)`). A struct named `Task` is never a task
  handle, so `wait(task)` on it is rejected with `wait requires a task handle binding`.
- A bare `Task` with no user struct in scope remains an error (`Task requires exactly one template argument` for
  `Task{}`). This is the same rule as for user functions named like constructors (see the Vector/Map Bridge Contract):
  the user definition wins for the spelling it can accept.
- The rule holds for the builtin generic type names `Task<T>`, `File<Mode>`, `Buffer<T>`, `Pointer<T>` and
  `Reference<T>`: a struct named `File`, `Buffer`, `Pointer` or `Reference` is constructed, bound, passed and returned
  by its bare name, and `Buffer<i32>`, `Pointer<i32>` and `Reference<i32>` next to such a user struct stay the
  builtin types. A bare `File{}` or `Buffer{}` with no such struct is still an error. The names are
  listed in one place, `compiler/support/include/primec/support/BuiltinGenericTypes.h`; a site that matches such a name by spelling
  asks `spellingNamesBuiltinGenericType` instead of comparing the name, so a further name is added to that list only.
- The map's entry type is named by its path only (`/std/collections/map/Entry<K, V>`). A bare `Entry` is an ordinary
  struct name: a user struct named `Entry` is the user's struct everywhere, including in the vector helpers instantiated
  for a `vector<Entry>` (which name the element type by its bare spelling) and next to a `map` or `StringMap` in the
  same program; it is never taken for the key/value storage.
- A program that defines its own `File` struct can also import `/std/file/*`. The templated spelling is always the
  builtin file handle: `File<Read>(path)` opens a file (inside the stdlib helpers as well), `[File<Read>]` is the
  handle type, and only the bare `File{...}` constructs the user's struct. The stdlib helpers keep their `/File/...`
  paths (`/File/openRead`, `/File/readByte<Mode, T>`, `/File/writeLine<Mode>`, ...) and the method sugar on the handle
  (`file.write(...)`, `file.readByte(...)`) next to the user struct: the helpers are defined on the handle's
  `File<Mode>` parameter, so they never apply to a value of the user's struct. A user `/File/<name>` function of the
  same path as a stdlib helper is a duplicate definition, as for any two definitions of one path.

### Algebraic Data Types (v1.1 target)
- `enum` introduces tagged union types.
- Enum syntax follows the standard envelope rules; the `enum` transform rewrites the declaration to an ordinary struct
  plus static bindings so the base language never needs a dedicated enum form.
- Enums use an integer backing type. The default is `i32`; `enum<i64>` and `enum<u64>` select other widths.
- Entries may specify explicit integer literal values (via `Name = 5i32` or `assign(Name, 5i32)`), and omitted values
  auto-increment from `0` or the previous entry. Values must fit in the backing type; unsigned enums reject negatives.
- Pattern matching must be exhaustive and type-checked.
- `match` expressions have a single result type.

Enum example (surface):
```
[enum]
Colors {
  Blue = 5
  Red
  Green
}
```

Enum example (desugared shape):
```
[struct]
Colors() {
  [i32] value{0i32}

  [public static Colors] Blue{Colors{[value] 5i32}}
  [public static Colors] Red{Colors{[value] 6i32}}
  [public static Colors] Green{Colors{[value] 7i32}}
}
```

Enum entry access uses static field syntax (`Colors.Blue`) and rewrites to brace construction (`Colors{[value] 5i32}`).
Entries compare with `==` and `!=` by default: the `enum` transform generates the `Equal` and `NotEqual` helpers
itself, the field-wise comparison over `value` (docs/spec/transforms.md). An explicit `generate(Equal, NotEqual)` is
still accepted and merges with the default, and an `Equal` or `NotEqual` the enum defines itself is kept. Ordering
(`<`) stays opt-in, since the order of an enum's entries is not always meaningful.

### Ownership and Mutability
- `mut` marks writeable bindings.
- `move(x)` consumes a binding and forbids use until reinitialized.
- References cannot be moved.
- **Borrow rules (safe scope):**
  - A `Reference<T>` is a borrow of a storage location.
  - `mut` on a `Reference` gates only whole-value `assign`; a plain `Reference<Struct>` may change fields and call
    `[mut]` helpers (see Pointers and references: what a plain `Reference<T>` may do).
  - Many immutable borrows are allowed, or one mutable borrow; they may not overlap.
  - Borrows can end at last use before lexical scope exit (non-lexical lifetimes), including alias tracking through
    `location(ref)`.
  - Last-use analysis is conservative across complex control flow: if later use cannot be proven absent, the borrow
    stays active.
  - Borrowing a field borrows the whole struct value (no field-splitting in v1).
  - A field of type `Reference<T>` is construction-only: brace construction binds it once, and an assignment to it
    (`keeper.kept = value`) is the diagnostic `Reference field cannot be reassigned: kept`. A write through the field
    is `*this.kept = value` (or `*keeper.kept = value`), which stores into the referent on every backend and never
    rebinds the field, as assigning to a reference member does in C++. The field must be declared `mut`
    (`[Reference<T> mut] kept`); a write through one that is not is the diagnostic `Reference field is not mutable:
    kept`. Binding a `Reference` local to `location(this.kept)` and assigning that local works too. The validator asks one component (`fieldBindingFor`,
    `compiler/sema/src/definitions/SemanticsFieldModifiers.h`) whether a field is set only by construction, so a later field modifier
    with a related rule extends that one place.
  - **Construction-only fields (`ctor_only`):** a field marked `[ctor_only T] name` (a modifier like `[mut]`, `[public]`;
    stdlib surface syntax, valid only on a field of a `[struct]`) takes the brace argument like any field, and the
    defaults of the fields after it read it by name, but the struct does not store it. It has no layout slot and no
    entry in the semantic product's field metadata (a `Mutex<T>` handle is the same size for every `T`), the struct's
    implicit `Destroy` and `Copy` skip it, and reading it after construction (`handle.name`, `this.name`) is the
    diagnostic `construction-only field is not stored: /Type/name`. The argument is held in locals of the constructing
    frame: a temporary is moved in, a place is copied, and the defaults that follow own the value from there (a
    `[ctor_only T move] initial` read as `makeCell<T>(initial)` hands it to a `[T move]` parameter; a value no default
    takes is not destroyed, so a `ctor_only` field that no later default reads is rejected: `ctor_only field is never
    read by a later field default`). A field without a default is required (`Mutex<T>{}` is `argument count mismatch`).
    `ctor_only` on a local, a parameter, a field of a struct without `[struct]`, or together with `static` is the
    diagnostic `ctor_only is only valid on struct fields` (or `cannot be combined with static`). The stdlib uses it for
    `Mutex<T>`, `RwLock<T>` and `Atomic<T>` (docs/architecture/MultithreadingPrototype.md, Mutex).
  - Borrowed bindings cannot be reassigned or moved until all borrows end.
  - `return<Reference<T>>` accepts either a direct `Reference<T>` parameter (`return(paramRef)`) or a direct
    parameter-rooted borrowed carrier such as `return(borrow(dereference(slot)))` when the borrowed storage is
    rooted in parameter-owned `uninitialized<T>` storage; local and non-parameter-rooted reference escapes are still
    rejected.
- **Unsafe scopes:** `[unsafe]` on a definition allows aliasing within that body, and also allows pointer-to-reference
  initialization from pointer-like expressions when types match. References created there must not escape the unsafe
  scope. Unsafe scopes are aliasing barriers for optimization.
- **Unsafe calls:** `[unsafe]` definitions may be called from safe code; the call does not taint the caller as long as
  unsafe-created references do not escape. `[unsafe_api]` definitions (unsafe to call, like the raw stdlib buffer
  wrappers) may only be called from `[unsafe]` or `[unsafe_api]` definitions.
- **Memory safety (partly implemented; open work TODO-5511):** safe code cannot read or write memory that has been freed. The
  compiler enforces it with these rules; code that breaks the guarantee from inside an `[unsafe]` definition (or a safe
  API built on one incorrectly) is the author's responsibility.
  - Freeing and reinterpreting memory is unsafe: `/std/intrinsics/memory/free`, `realloc`, `at_unsafe` and
    `reinterpret` are only accepted in `[unsafe]`/`[unsafe_api]` definitions, and wrappers around them are
    `[unsafe_api]`. `alloc` stays safe (without `free` it can only leak).
  - Containers own their storage. A borrow of an element or of storage inside a container (a reference returned by a
    container helper, a view, an iterator) borrows the container: the container cannot be structurally changed
    (grown, shrunk, cleared, moved or destroyed) while the borrow is live. Implemented for SoA field views and element
    references and for read-only collection views (a non-`mut` `vector`/`map`/`soa_vector` binding initialized from a
    place); a borrow ends at its last use. The helpers that free, take, drop, initialize or borrow a slot of a
    container's storage (`vectorFreeStorage`, `vectorSlotUnsafe`, `vectorBorrowSlot`, `vectorTakeSlot`,
    `vectorDropSlot`, `vectorInitSlot`, `vectorDropRange`, the ring buffer's `slotUnsafe` and the SoA
    `soaColumnSlotUnsafe`, `soaColumnFieldSlotUnsafe`, `soaColumnFieldViewUnsafe`, `soaFieldViewSlotUnsafe` and
    `soaColumn{Init,Drop,Take,Borrow}Slot`/`soaColumnDropRange`) are `[unsafe_api]`: only
    `[unsafe]` code may call them, so safe code cannot hold an untracked reference into container storage. The
    public container operations built on them (`push`, `pop`, `at`, `reserve`, ...) are `[unsafe]` definitions that
    safe code may call. The storage fields of `Vector` (`fieldCount`, `fieldCapacity`, `data`, `ownsData`), `MapValue`
    (`keys`, `payloads`) and `SoaColumn` (`count`, `capacity`, `data`, `ownsData`) are `[private]` (see Field
    visibility), so safe code outside the collections module cannot copy or resize a container's storage, and a
    brace constructor such as `Vector<i32>{5i32, 5i32, v.data}` is `private field is not accessible`. A helper of the
    library that is not `[public]` (`vectorCheckShape`, `vectorReserveInternal`, `vectorAlloc`) and the methods marked
    `[private]` (`Vector.set_field_count`, `set_field_capacity`, `field_count`, `field_capacity`, `owns_storage`) cannot
    be called from outside their namespace, by absolute path either (`<path> is private`, see Exports in
    `backend-type-support.md`);
    the `[unsafe_api]` helpers above are the unsafe API of their module and are `[public unsafe_api]`, callable from
    `[unsafe]` definitions only. The pointer and count of `ReadSlice` and `WriteSlice` are `[private]` the same way, and
    `readSliceMake` and `writeSliceMake` are `[public unsafe_api]`: safe code cannot claim a count over a pointer
    (`ReadSlice<i32>{[data] location(x), [fieldCount] 1000i32}` is `private field is not accessible`, and a call of
    the constructors is `requires an unsafe definition`); it takes slices from `vector`, `array`, `String` and
    `StringView` views, which are `[unsafe]` definitions safe code may call.
  - **Library code above the primitives is safe.** An `[unsafe]` body is trusted and unchecked (aliasing checks are off
    for all of it) while safe code calls it without seeing that, so the stdlib keeps unsafety in a few small
    primitives, each next to what it guards: the slice module, the container storage internals, and one primitive per
    host call that takes a pointer and a length (`/std/net` `recvInto`, `sendFrom` and `pollWatch` take a slice, so the
    pointer and the count cannot disagree) or per view over bytes (`/std/text/view` `utf8ErrorOffsetOfBytes`,
    `textViewOfBytes`, `utf8SequenceAtBytes`). Everything that calls them (`parseRequestBytes`, `textFromBytes`,
    `stringFromUtf8Lossy`, the `/std/http/server` loops) is a safe definition and never calls `dataUnsafe()`.
  - Parameters borrow their arguments by default (see Parameter Passing in `value-lifecycle.md`); a borrowed
    parameter cannot escape the call.
  - A pointer or reference to a local (`location(x)`) cannot escape the local's scope: returning it, storing it in a
    longer-lived place, or passing it to a `move`/`copy` parameter that keeps it is rejected. For pointers this is
    implemented outside `[unsafe]` definitions for a pointer rooted at a local (`location(x)` or `location(x.field)`, a
    `Pointer` binding initialized from one, or pointer arithmetic on either): returning it is `pointer escapes via
    return (root: x)`, and assigning it to a place written through a parameter (a `Reference` or `mut` borrowed
    parameter, one of its fields, or what a parameter pointer points at) is `pointer escapes via assignment to <param>
    (root: x)`. Assigning it to a local declared in an enclosing block (or to one of its fields) is `pointer escapes
    via assignment to <local> (root: x)`, and passing it to a `move`/`copy` parameter of a call that also takes a
    `mut` borrow of a longer-lived place (a parameter, or a local declared in an enclosing block, such as the vector in
    `vectorPush(outer, location(x))`) is `pointer escapes via argument to <callee> (root: x)`. Locals declared in the
    same block as `x`, or in blocks nested inside it, may hold it.
  - A `Pointer` rooted at a binding (`[Pointer<T>] p{location(x)}`, or `location(x.field)`) is a borrow of `x` until
    the pointer's last use, for moves: `move(x)` and passing `x` to a `move` parameter while `p` is used later is `borrowed binding: x (root: x, sink: p)`. Writing `x` while a pointer to
    it is live stays allowed (a pointer is not an exclusive borrow). A `Reference` alias or a read-only view of `x`
    that is used later blocks the same move. Passing `location(x)`, or a `Reference` local aliasing `x`, to a
    `[Reference<T> mut]` parameter while a read-only view of `x` is used later is the same diagnostic
    (`sink: <view>`), because the callee may grow, shrink or clear the container the view reads. A view of `dereference(r)` (or of its field) for a `Reference` parameter or local `r` is rooted at `r`: changing the
    container through `r` (`dereference(r).clear()`, `r.push(x)`) while the view is used later is `borrowed binding: r
    (root: r, sink: <view>)`. When `r` aliases a local (`[Reference<vector<i32>>] r{location(v)}`), such a view also borrows
    that local: changing `v` directly (`v.clear()`, `v.push(x)`, `v = ...`) while the view is used later is `borrowed
    binding: v (root: v, sink: <view>)`, even when `r` is not used again.
  - Copying a container copies its elements; two containers never share storage in safe code.
  - Use-after-move is tracked per control-flow path: a binding moved on any path reaching a use is a compile error
    (implemented for `if` branches, where a branch ending in `return` does not reach the code after it, and for loops,
    where moving a binding from outside the loop without reassigning it in the body is an error).

### Layout and Struct Semantics
- Structs record layout manifests in IR.
- Recursive-by-value struct layouts are rejected.
- `[pod]` asserts trivially-copyable semantics and is validated.

### Diagnostics
- Diagnostics include expected type, actual type, source span, and backend profile.
- Diagnostic messages must be stable for snapshot testing.

### Conformance Tests (required)
- **Positive typing:** literals, calls, struct construction, pointers/references.
- **Negative typing:** return mismatch, invalid assign, invalid convert, invalid pointer target.
- **Inference:** binding inference, implicit-template inference, unresolved `auto`.
- **Traits:** satisfied, missing requirement, incorrect signature.

### Type Semantics (draft)
- **Nested generics:** template arguments may themselves be generic envelopes (`map<i32, array<i32>>`), and the parser
  preserves the nested envelope string for later lowering.
- **Struct template arguments name the struct:** a struct written without its namespace as a template argument is
  resolved where it is written, so `Channel<Job>` inside `namespace zed` and `Channel</zed/Job>` elsewhere are one
  instantiation (likewise `Mutex<Job>`, `vector<Job>` and every other generic type).
- **Heterogeneous type-pack storage:** a struct with a final type-pack
  parameter can expand that pack in stored-field position with `[Ts...] values`.
  Each specialization replaces the expansion with deterministic internal
  fields named `__pack_values_0`, `__pack_values_1`, etc., in pack-argument
  order. Zero-length packs produce no stored fields. These generated fields
  participate in brace construction, layout, and semantic-product field
  metadata as ordinary fields. Helper parameters and helper-local bindings may
  use the same `[Ts...] name` expansion, while return/type envelopes and call
  template arguments may spell `Ts...` where specialization expands it into
  zero or more concrete template arguments. Generated reflection helpers such
  as `Clone` and `CopyFrom` consume the same expanded source-order field list,
  so helper field order matches reflection metadata order. Generic `Ts[I]`
  pack indexing and `pack_at<I, fieldStem>(receiver)` access are available to
  `.prime` helpers after monomorphization.
- **Field visibility:** stack-value declarations accept `[public]` or `[private]` transforms (default: public); they are
  mutually exclusive. The compiler records `visibility` metadata per field so tooling and backends enforce access rules
  consistently. Field visibility is in-language field-access metadata; it does not make a field a package-importable API
  symbol. A `[private]` field may be named by the struct's own body and by every definition in the struct's namespace
  and the namespaces nested in it (the rule private type aliases follow); a struct at the root has the whole program as
  its namespace. Reading it (`b.secret`), writing it, taking `location(b.secret)` and passing an explicit
  brace-constructor argument for it from any other definition is `private field is not accessible: <struct>/<field>`.
  Leaving it out of a brace constructor (`Box{}`) uses its default.
  `[private]` on a method or a namespace-level definition is the same rule at the call site (`<path> is private`, see
  Exports in `backend-type-support.md`): a method without the mark is callable wherever its struct is.
- **Static members:** add `[static]` to hoist storage to namespace scope while reusing the field’s visibility transform.
  Static fields still participate in the struct manifest so documentation and reflection stay aligned, but only one
  storage slot exists per struct definition.
- **Example:**
  ```
  import /std/math/*
  namespace demo {
    [struct]
    brush_settings() {
      [f32] size{12.0f32}
      [private f32] jitter{0.1f32}
      [private static handle<Texture>] palette{load_default_palette()}

      [public]
      Create() {
        assign(this.size, clamp(this.size, 1.0f32, 64.0f32))
      }
    }
  }
  ```
- **Constructor semantics:** struct constructors use field initializers as defaults; `Create`/`Destroy` remain optional
  hooks. Constant member behavior follows the normal `mut` rules (immutable unless declared `mut`).
  - **Zero-arg constructor exists when:** either (a) every field has an initializer, or (b) a `Create()` helper exists
    and initializes every field (including `uninitialized<T>` fields via `init`).
  - **Execution order:** field initializers run first, then `Create()` runs (if present) and may override field values.
  - **Effect interaction:** a zero-arg constructor is outside-effect-free only when both `Create()` (if present) and all
    field initializers are effect-free under the “no outside effects” rules.
