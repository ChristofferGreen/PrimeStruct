# Pointers and References

> Part of the [PrimeStruct specification index](../PrimeStruct.md). Classification: **normative**.

## Pointers & References
- **Explicit envelopes:** `Pointer<T>`, `Reference<T>` mirror C++ semantics; no implicit conversions.
- **Safe pointer optionality:** in safe code, `Pointer<T>` is a valid non-null storage identity, not an ordinary
  nullable address. There is no safe `null` pointer inhabitant; `0x0` remains just a numeric value. A safe API that
  might not produce a valid pointer must expose that possibility as `Maybe<Pointer<T>>` or
  `Result<Pointer<T>, ErrorT>` before callers can dereference, borrow, or construct views from it. `Reference<T>`
  inherits this invariant because it is initialized from a valid storage location or pointer. Raw or foreign nullable
  addresses remain unsafe adapter material, such as `RawPointer<T>` plus an FFI validation wrapper; converting one into
  `Pointer<T>` or `Reference<T>` requires boundary validation that returns `Maybe` or `Result` on failure.
- **Capability-parameterized views:** the normative view model is semantic
  `View<T, Capability>` over valid `Pointer<T>` storage plus extent,
  provenance, and capability facts. Canonical rule:
  `Reference<T, Capability>` is the non-null single-element view with
  `count == 1`; `Slice<T, Capability>` is the contiguous multi-element view
  with a runtime `count`; both share semantic `View<T, Capability>` borrow,
  provenance, extent, and capability facts over valid `Pointer<T>` storage.
  `Reference<T, Capability>` is not nullable and does not carry an absence
  state; optional production still uses `Maybe<Pointer<T>>`,
  `Maybe<Reference<T, Capability>>`, or an appropriate `Result` wrapper.
  `Slice<T, Capability>` carries a runtime element count and borrows
  `values[start, end)` or another contiguous proven range from its source
  storage. Both forms share provenance, lifetime/escape, capability authority,
  and alias/exclusivity rules; their capability parameter is compile-time
  authority metadata unless a future capability explicitly needs runtime state.
  Standard capability names such as read/write authority remain design
  vocabulary until the corresponding parser and semantic leaves land. Current
  implementation boundary: parser and lowering support the existing
  `Reference<T>`, array, and pointer surfaces only; do not rely on
  `Reference<T, Capability>` or `Slice<T, Capability>` source syntax before a
  later implementation leaf adds it.
  The planned slice surface (making slices from every contiguous container,
  borrowing, the return-from-parameter rule and the shared operations) and the
  `string` text view built on it are specified in
  [Strings, Text and Slices](strings-and-views.md).
- **Qualifiers:** `restrict<T>` is allowed on bindings and parameters only; it must match the binding type (including
  template args) and acts as an explicit type constraint. There is no `readonly` qualifier yet; use `mut` to opt into
  mutation.
- **Target whitelist:** `Pointer<T>` targets always support primitive and struct pointees. Additional specialized
  pointer targets are accepted only where the language/runtime has explicit handling (for example the supported
  `array<T>`, `vector<T>`, header-only `soa<T>`, `map<K, V>`, `File<Mode>`, `Result<T, Error>`, and `FileError`
  surfaces described elsewhere in this spec). `Reference<T>` targets always support primitive and struct pointees, and
  selected explicit wrapper cases such as `array<T>`, `vector<T>`, header-only `soa<T>`, `map<K, V>`,
  `File<Mode>`, `Result<T, Error>`, and `FileError` where the runtime has dedicated handling. Heap intrinsics still
  reject `alloc<array<T>>` even though location-backed `Pointer<array<T>>` bindings are accepted.
- **Backend limits:** VM/native lowering rejects `Pointer<string>` / `Reference<string>` (string pointers are not
  supported). Entry-argument arrays are not addressable (`location(args)` is invalid).
- **Surface syntax:** canonical syntax uses explicit calls (`location`, `dereference`, `plus`/`minus`); the `operators`
  text transform rewrites `&name`/`*name` sugar into those calls.
- **Reference binding:** in safe scopes, `Reference<T>` bindings are initialized from `location(...)`. In `[unsafe]`
  scopes they may also be initialized from pointer-like expressions (`Pointer<T>`/`Reference<T>` values and pointer
  arithmetic results) when the target type matches. References behave like `*Pointer<T>` in use. Use `mut` on the
  reference binding to allow `assign(ref, value)`.
- **What a plain `Reference<T>` may do (decided):** `mut` on a reference binding or parameter gates only whole-value
  `assign(ref, value)`. A plain `[Reference<Struct>]` parameter may still change the fields of the struct it refers to
  (`state.total = ...`) and call `[mut]` helpers on it (`state.bump()`), including the structural helpers of the
  stdlib struct containers (`Vector`, `Map`, `SoaColumn`: `push`, `clear`, `pop`); `Reference<vector<T>>` is no
  different. A plain `Reference` is therefore not a read-only reference: it only cannot be re-pointed at a different
  value. Write `[Reference<T> mut]` when the callee replaces the whole value, and document a callee that changes
  its referent structurally. The borrow checks account for this: passing a live view's root to a plain
  `Reference<container>` parameter whose body changes it structurally (directly or through callees) is a
  `borrowed binding` error while the view is still read afterwards; read-only `Reference` parameters are fine.
  Assigning a field that owns a container (`state.items = vector<i32>(7i32)`) counts as a structural change of the
  struct, because it frees the storage a view of the old field reads; assigning a scalar field does not. A lambda in
  the callee counts through its capture list: creating a lambda that captures the parameter by `Reference` is a
  change when its body replaces a container field of the capture or calls a structural helper on it, whether or not
  the lambda is called; a lambda that only reads, or writes a scalar field, is not. A call of an opaque `Function`
  value has no body to read, so the check cannot see what it changes: a callee that changes the container through a
  `Function` it is given is not followed (a documented limit of the view check; there is no `Function<..., mut>`).
  - Runnable example (exit code 15: the struct changes through a plain reference, the `i32` needs `mut`):
    ```
    [struct]
    Tally() {
      [i32 mut] total{0i32}

      [mut return<void>]
      bump() {
        this.total = plus(this.total, 1i32)
      }
    }

    [return<void>]
    add_five([Reference<Tally>] state) {
      state.total = plus(state.total, 5i32)
      state.bump()
    }

    [return<void>]
    replace([Reference<i32> mut] target) {
      assign(target, 9i32)
    }

    [return<i32>]
    main() {
      [Tally mut] tally{Tally{}}
      add_five(location(tally))
      [i32 mut] value{1i32}
      replace(location(value))
      return(plus(tally.total, value))
    }
    ```
    Dropping `mut` from `replace`'s parameter is rejected with `assign target must be a mutable binding: target`.
- **Exclusivity of `Reference<T> mut` (normative):** a `[Reference<T> mut]` local binding is an exclusive borrow
  of the place its `location(...)` names (a binding, a field chain such as `p.x`, or the binding that holds an
  element's collection). The borrow is live from its binding until the last use of the reference (or of anything
  derived from it); the same liveness decides every other `borrowed binding` check. While a `mut` borrow of a
  place is live:
  - **no second borrow:** another `Reference` binding (`mut` or not) of an overlapping place is rejected with
    `borrow conflict: <place> (root: <place>, sink: <new reference>); <place> is already borrowed by mutable
    reference <live reference>`;
  - **no access through another name:** reading, assigning or moving the borrowed place (or a field of it, or
    the whole value when a field is borrowed) through its original name is rejected with `borrowed binding:
    <place> (root: <place>, sink: <live reference>); <place> cannot be read while mutable reference <live
    reference> is live`;
  - **no aliased arguments:** a call that passes a `mut` borrow (a `[... mut]` parameter, or a `[Reference<T>]`
    parameter fed `location(place)`) together with another borrow of an overlapping place in the same call is
    rejected with `borrow conflict: <place> (root: <place>, sink: <parameter>); <place> is passed to <other
    parameter> of the same call`. Plain by-value arguments are read before the call runs and are not borrows.
  Two places overlap when they are the same, or one is a field path inside the other (`p` and `p.x`); `p.x` and
  `p.y` are disjoint, and every element of one collection is the same place. Shared (non-`mut`) `Reference`
  bindings may overlap each other and are exclusive only against a live `mut` borrow. A borrow ends at its last
  use, so sequential borrows of one place are fine. `Pointer<T>` values and `[unsafe]` definitions are outside
  the rule: they may alias, and the compiler does not track them.
  - Runnable example (exit code 3: disjoint fields borrowed together, a place borrowed again after the first
    borrow ended):
    ```
    [struct]
    Pair() {
      [i32 mut] left{0i32}
      [i32 mut] right{0i32}
    }

    [return<void>]
    set_both([Reference<i32> mut] a, [Reference<i32> mut] b) {
      assign(a, 1i32)
      assign(b, 2i32)
    }

    [return<i32>]
    main() {
      [Pair mut] pair{Pair{}}
      set_both(location(pair.left), location(pair.right))
      [Reference<i32> mut] first{location(pair.left)}
      assign(first, 3i32)
      [Reference<i32> mut] second{location(pair.left)}
      assign(second, plus(pair.right, 1i32))
      return(pair.left)
    }
    ```
    `set_both(location(pair.left), location(pair.left))` is `borrow conflict`, and reading `pair.left` between
    `first{...}` and `assign(first, 3i32)` is `borrowed binding`.
- **Array pointers:** `Pointer<array<T>>` is allowed for location-backed locals/parameters and participates in the same
  read-only array receiver API (`count`/`at`/indexing) that value and reference arrays use.
- **Array references:** `Reference<array<T>>` is allowed; treat the reference like an array value for `count`/`at` and
  other array operations while still using `location(...)` to form the reference.
- **Element references:** `location(values[i])` (also `location(holder.items[i])`, `at_unsafe` unchecked) on a
  `vector<T>` local, parameter or vector field is the address of that element in the buffer, so
  `[Reference<Item>] item{location(course.items[n])}` reads the element without copying it and
  `[Reference<Item> mut] item{location(items[n])}` writes the element itself. The reference borrows the binding that
  holds the vector: until its last use a `push`, `pop`, `clear`, `reserve` or `remove_*` of that vector (which may move
  or free the elements) is `borrowed binding: items (root: items, sink: item); items cannot change while item still
  refers to one of its elements`, and a `mut` element reference needs a mutable vector (`Reference binding requires
  mutable root: values`). A `vector<u8>` element (packed bytes) has no address of its own.
- **Core pointer calls:** `location(value)` yields a pointer to a local binding or parameter (entry argument arrays are
  not addressable); `location(ref)` returns the pointer stored by a `Reference<T>` binding; `dereference(ptr)` reads
  through a pointer/reference form; `assign(dereference(ptr), value)` writes through the pointer. Pointer writes require
  the pointer binding to be declared `mut`; attempting to assign through an immutable pointer or reference is rejected.
- **Heap intrinsics (semantic contract):** `/std/intrinsics/memory/alloc<T>(count)` returns `Pointer<T>`,
  `/std/intrinsics/memory/realloc(ptr, count)` returns the same `Pointer<T>` target type as `ptr`, and
  `/std/intrinsics/memory/free(ptr)` releases a pointer allocation. These names are recognized only in qualified
  `/std/intrinsics/memory/*` form. All three require `effects(heap_alloc)` (or the active default effects set), reject
  named/block arguments, and use element counts rather than raw byte sizes. `alloc` requires exactly one template
  argument plus one integer count argument; `realloc` requires one pointer argument plus one integer count argument;
  `free` requires one pointer argument and takes no template arguments. Current implementation status: semantic
  validation recognizes and validates all three calls; VM/native/IR-to-C++ lowering now lowers `alloc` onto the shared
  `HeapAlloc` runtime path (including struct element-count expansion by slot width), `free` now lowers onto `HeapFree`,
  `realloc` now lowers onto `HeapRealloc` on VM/native/IR-to-C++ backends, VM/IR-to-C++ runtimes reject dereferences
  through freed heap pointers deterministically (also after the memory is reused; see the heap note in
  `vm-design.md`), and `realloc` preserves slot payloads across successful growth/shrink
  reallocation while treating counts as element counts rather than raw bytes.
  `reinterpret<T>` also takes a `u64` address (the `address` of a `RawPointer<T>`, `/std/ffi`) and `convert<u64>(pointer)` gives
  a pointer's address; the second is accepted only in an unsafe definition, so safe code cannot turn a pointer into a
  number or a number into a pointer. `/std/ffi` `checked<T>(raw)` makes the `Maybe<Pointer<T>>` of a raw address: `none` for
  0, `some` for any other address on every backend (non-null only; liveness is not tested). This is a decision, not a gap:
  the VM could test one of its own heap addresses (`VmHeapCore::slotAt`), but `optexe` and native hold real machine addresses
  and can only compare with null, and a foreign address the VM got from a host function is an opaque number it never reads,
  so a stale VM address and a foreign one cannot be told apart by value. A liveness answer would make one program give `none`
  on the VM and `some` elsewhere. A freed address is `some` on the VM, `optexe` and native alike (compile-run test
  `checked answers some for a freed address on the VM, optexe and native alike`); the VM faults on a read through it by name.
  Safety: `free`, `realloc`, `at_unsafe` and `reinterpret` are unsafe operations, accepted only inside `[unsafe]` or
  `[unsafe_api]` definitions (`free requires an unsafe definition`; the memory-safety rules are under Ownership and
  Mutability in `type-system.md`). The stdlib buffer wrappers around them (`bufferGrow`, `bufferFree`,
  `bufferOffsetUnsafe`, `bufferReinterpret*`, `bufferWriteUnsafe`, `bufferReadUnsafe`) are `[unsafe_api]`, and the
  containers use them from `[unsafe]` helpers behind safe public APIs.
  Current implementation boundary: the built-in heap intrinsics still return bare `Pointer<T>` values in the
  compiler/runtime. The safe API direction for allocation that can fail is a stdlib wrapper returning
  `Maybe<Pointer<T>>` or `Result<Pointer<T>, AllocError>` rather than treating null as a valid `Pointer<T>`.
- **Checked pointer element access:** `/std/intrinsics/memory/at(ptr, index, count)` returns the same `Pointer<T>`
  target type as `ptr` after checked element-wise pointer arithmetic. It is recognized only in qualified
  `/std/intrinsics/memory/*` form, takes no template arguments, rejects named/block arguments, requires `ptr` to be a
  `Pointer<T>`, and currently requires `index` and `count` to use the same integer kind (`i32`, `i64`, or `u64`). Signed
  negative `index`/`count` values and `index >= count` fail deterministically with `pointer index out of bounds`.
  Lowering scales the element offset by the pointee slot width, so struct pointers step by full struct slot counts
  rather than raw scalar slots.
- **Unchecked pointer element access:** `/std/intrinsics/memory/at_unsafe(ptr, index)` returns the same `Pointer<T>`
  target type as `ptr` after unchecked element-wise pointer arithmetic. It is recognized only in qualified
  `/std/intrinsics/memory/*` form, takes no template arguments, rejects named/block arguments, requires `ptr` to be a
  `Pointer<T>`, and requires `index` to be an integer (`i32`, `i64`, or `u64`). Lowering scales the element offset by
  the pointee slot width just like checked `at(...)`, but performs no bounds check; this is the intended primitive for
  relocation/growth code paths in future stdlib-owned containers.
- **Internal pointer-helper shims:** `/std/collections/buffer_checked/*` and
  `/std/collections/buffer_unchecked/*` are explicit internal `.prime` helper namespaces used for
  container-conformance work. They wrap the qualified memory intrinsics into small alloc/grow/free plus
  checked/unchecked offset, read, and write helpers so future stdlib `vector`/`map` implementations can be proven
  through import-driven VM/native/C++ tests without presenting those helpers as candidate public collection APIs.
  VM/native conformance now also covers a non-vector `Pointer<uninitialized<T>>`
  fixture that allocates raw slots, initializes values with `init(...)`, moves a
  dynamic prefix between two buffers with `take(...)` plus `init(...)`, borrows
  moved storage with `borrow(dereference(slot))`, drops initialized survivors,
  frees both buffers, and checks that checked-offset failures still report
  `pointer index out of bounds` rather than vector-specific diagnostics.
  - When any `/std...` import is present, the stdlib now also provides canonical `.prime` wrappers at
    `/std/collections/vector/*` over the internal vector backing implementation.
    That imported path is now the sole public namespaced vector contract; the
    experimental vector namespace remains a backing seam rather than a peer
    public API. Canonical
    `/std/collections/vector/vector(...)`, `/std/collections/vector/count(...)`,
    `/std/collections/vector/capacity(...)`, `/std/collections/vector/at(...)`,
    `/std/collections/vector/at_unsafe(...)`, `/std/collections/vector/push(...)`, `/std/collections/vector/pop(...)`,
    `/std/collections/vector/reserve(...)`, `/std/collections/vector/clear(...)`,
    `/std/collections/vector/remove_at(...)`, and `/std/collections/vector/remove_swap(...)` calls now require either
    that imported stdlib path or an explicit source definition, and explicit canonical method forms such as
    `values./std/collections/vector/push(...)`, `values./std/collections/vector/pop()`,
    `values./std/collections/vector/reserve(...)`, `values./std/collections/vector/clear()`,
    `values./std/collections/vector/remove_at(...)`, and `values./std/collections/vector/remove_swap(...)` now reject
    with same-path `unknown method` diagnostics when no imported or declared canonical helper exists. The same
    explicit-helper rule now also covers bare builtin-vector `count()` method sugar: local `vector<T>` bindings such as
    `values.count()` reject with same-path `unknown method: /vector/count` unless an imported canonical helper or
    explicit `/vector/count` definition exists. Local non-vector explicit canonical slash-method `count()` and
    `capacity()` also now stay on that same-path rule: bindings such as `mapValues./std/collections/vector/count()`,
    `items./std/collections/vector/capacity()`, and `text./std/collections/vector/capacity()` reject with same-path
    `unknown method: /std/collections/vector/count` or `/std/collections/vector/capacity` unless a same-path helper
    exists. Wrapper-returned non-vector collection receivers now follow that same explicit-helper rule on both direct
    and slash-method `count`/`capacity` edges: `wrapMap()./std/collections/vector/capacity()`,
    `wrapMap()./vector/capacity()`, and `wrapMap()./vector/count()` reject with same-path `unknown method` diagnostics
    unless a same-path helper is declared, while direct canonical `/std/collections/vector/count(wrapMap())`,
    `/std/collections/vector/count(wrapText())`, and `/std/collections/vector/count(wrapArray())` calls also reject with
    same-path `unknown call target` diagnostics unless a same-path helper exists. Those canonical namespaced helper
    declarations now use experimental `Vector<T>` receivers directly where
    needed, but the old imported `/std/collections/vectorCount` /
    `vectorCapacity` / `vectorPush`-style wrappers and fixed-arity constructor
    aliases no longer form a public collection import surface. Canonical
    constructor/count/capacity/access wrappers plus statement-position mutators
    still follow ordinary definition argument rules such as named-argument
    support.
  - When any `/std...` import is present, the stdlib also provides canonical `.prime` wrappers at
    `/std/collections/map/*` over the current internal map helper substrate. That imported
    path is now the sole public namespaced map contract; the internal map module remains the backing seam while the
    experimental map namespace is a compatibility shim rather than a peer public API. Imported
    `/std/collections/map/map(...)`, `/std/collections/map/count(...)`, `/std/collections/map/contains(...)`,
    `/std/collections/map/tryAt(...)`, `/std/collections/map/at(...)`, and `/std/collections/map/at_unsafe(...)`
    wrappers follow ordinary definition argument rules such as named-argument support. Canonical
    `/std/collections/map/map(...)` legacy constructor-shaped builder calls, `/std/collections/map/count(...)` count calls,
    `/std/collections/map/contains(...)` contains calls, `/std/collections/map/tryAt(...)` calls, and canonical
    `/std/collections/map/at(...)` plus `/std/collections/map/at_unsafe(...)` access calls now require those imported
    wrappers or an explicit source definition instead of falling back to builtin `/map/map`, `/map/count`,
    `/map/contains`, `/map/tryAt`, or `/map/at*` handling. Explicit removed compatibility `/map/count(...)`,
    `/map/contains(...)`, `/map/tryAt(...)`, `/map/at(...)`, and `/map/at_unsafe(...)` spellings also no longer inherit
    canonical `/std/collections/map/*` behavior and now require explicit `/map/count`, `/map/contains`, `/map/tryAt`,
    `/map/at`, or `/map/at_unsafe` definitions. Internal map substrate imports
    of `/std/collections/internal_map/*` extend canonical namespaced helper
    calls in three distinct ways: value `Map<K, V>` receivers can use call-form
    `/std/collections/map/count|contains|tryAt|at|at_unsafe`, which now lowers
    through the ordinary canonical `.prime` wrapper definitions over the
    internal map/vector substrate. Canonical `insert` and `insert_ref`
    wrappers on canonical map bindings now also stay on the internal `.prime`
    insert substrate instead of the stale flat-map builtin rewrite.
    Direct canonical helper receivers built from canonical `/std/collections/map/map(...)`
    constructor expressions now rewrite those inner constructors onto
    `/std/collections/internal_map/mapNew|mapSingle|mapDouble|mapPair|...`; direct
    method-call receivers built from those same constructor expressions now do the same before method lowering; explicit
    `[Map<K, V>]` bindings, explicit `return<Map<K, V>>` definitions, direct arguments flowing into explicit `[Map<K,
    V>]` parameters plus inferred `[auto]` parameters backed by experimental-map default initializers, helper-wrapped
    argument expressions flowing into those explicit or inferred parameter targets, those same explicit or inferred
    parameter targets reached through method-call sugar, explicit or inferred experimental `Map<K, V>` struct fields
    initialized through struct-constructor arguments, direct `assign(values, ...)` writes into explicit `[Map<K, V>
    mut]` locals or parameters plus explicit or inferred experimental `Map<K, V>` struct fields, both explicit-template
    plus implicit-template legacy constructor-shaped calls flowing through `[auto]` locals and `return<auto>` definitions,
    `return<auto>` definitions whose inferred result is an experimental `Map<K, V>`, block-bodied value returns inside
    those inferred-return definitions, helper-wrapped return-path expressions inside those explicit or inferred
    experimental-map definitions, `auto` bindings nested inside those returned blocks, and direct method-call receivers
    produced by those inferred experimental-map definitions can initialize from either canonical
    `/std/collections/map/map(...)`, which rewrites onto or infers
    `/std/collections/internal_map/mapNew|mapSingle|mapDouble|mapPair|...` plus the compatibility `Map<K, V>`
    type during template monomorphization; and borrowed `Reference<Map<K, V>>` receivers use the overload-free canonical
    spellings `/std/collections/map/count_ref|contains_ref|tryAt_ref|at_ref|at_unsafe_ref`. Bare builtin map method
    sugar now follows the same import-driven path:
    `values.count()`, `values.contains(...)`, and `values.tryAt(...)` require imported canonical
    `/std/collections/map/count`, `/std/collections/map/contains`, and `/std/collections/map/tryAt` wrappers or explicit
    `/map/count`, `/map/contains`, and `/map/tryAt` definitions, while `values.at(...)` plus `values.at_unsafe(...)`
    require imported canonical `/std/collections/map/at*` wrappers or explicit `/map/at*` definitions, instead of
    falling back to compiler-owned builtin method semantics. Bare root `count(values)`, `contains(values, key)`,
    `at(values, key)`, and `at_unsafe(values, key)` calls on builtin `map<K, V>` targets now follow that same helper
    path: `count(values)` requires imported canonical `/std/collections/map/count` or explicit `/count` or `/map/count`
    definitions, while `contains(values, key)` and `at*(values, key)` require imported canonical
    `/std/collections/map/contains` or `/std/collections/map/at*` helpers, or explicit `/contains`, `/at`,
    `/at_unsafe` (taking the map first) or `/map/*` definitions, instead of falling back to compiler-owned builtin
    call semantics; a program's own root `/at` or `/at_unsafe` whose first parameter is a map receives the bare call, with
    or without the map helpers imported, while the method spellings `m.at(k)` and `m.at_unsafe(k)` keep the map helper.
    Such a helper does not take a vector: indexing a vector (`numbers[1]`, which is `at(numbers, 1)`) and a bare
    `at(numbers, i)` or `at_unsafe(numbers, i)` on a vector binding stay the vector's element read, and so do the
    method spellings `numbers.at(i)` and `numbers.at_unsafe(i)`.
    The stdlib's own element
    reads of an `args<T>` pack or an array (the `map`, `vector` and `soa` constructors from values, `panic`) spell
    the builtin access `/std/collections/at(values, index)`, a path the program does not define, so a program's root
    `/at` never takes them over.
- **Pointer/reference helper returns:** explicit helper return transforms such as `return<Pointer<T>>` and
  `return<Reference<T>>` lower through the address-like `i64` return path on VM/native/IR-backed backends (unless they
  wrap one of the collection envelopes handled separately), so imported `.prime` helpers can pass checked-access
  pointers between allocation, growth, and indexing helpers without backend-specific special cases.
- **Pointer arithmetic:** `plus(ptr, offset)` and `minus(ptr, offset)` treat `offset` as a byte offset. VM/native frames
  currently space locals in 16-byte slots, so adding or subtracting `16` advances one local slot. Offsets accept `i32`,
  `i64`, or `u64` in the front-end; non-integer offsets are rejected, and the native backend lowers all three widths.
  - Pointer + pointer is rejected; only pointer ± integer offsets are allowed.
  - Offsets are interpreted as unsigned byte counts at runtime; negative offsets require signed operands (e.g.,
    `-16i64`).
  - Example: `plus(location(second), -16i64)` steps back one 16-byte slot.
  - Example: `minus(location(second), 16u64)` also steps back one 16-byte slot.
  - You can use `location(ref)` inside pointer arithmetic when starting from a `Reference<T>` binding.
  - The C++ emitter performs raw pointer arithmetic on actual addresses; offsets are only well-defined within the same
    allocated object.
  - Minimal runnable example:
    ```
    [return<i32>]
    main() {
      [i32 mut] value{2i32}
      [Pointer<i32> mut] ptr{location(value)}
      assign(dereference(ptr), 4i32)
      return(value)
    }
    ```
  - Expected IR (shape only):
    ```
    PushI32 2
    StoreLocal value
    AddressOfLocal value
    StoreLocal ptr
    LoadLocal ptr
    PushI32 4
    StoreIndirect
    Pop
    LoadLocal value
    ReturnI32
    ```
- **Reference example:** `Reference<T>` behaves like a dereferenced pointer in value positions while still storing the
  address.
  - Minimal runnable example:
    ```
    [return<i32>]
    main() {
      [i32 mut] value{2i32}
      [Reference<i32> mut] ref{location(value)}
      assign(ref, 4i32)
      return(ref)
    }
    ```
  - You can recover a raw pointer from a reference via `location(ref)` when needed for pointer arithmetic or passing
    into APIs.
  - Expected IR (shape only):
    ```
    PushI32 2
    StoreLocal value
    AddressOfLocal value
    StoreLocal ref
    LoadLocal ref
    PushI32 4
    StoreIndirect
    Pop
    LoadLocal ref
    LoadIndirect
    ReturnI32
    ```
  - References can be used directly in arithmetic (e.g., `plus(ref, 2i32)`), and `location(ref)` yields the underlying
    pointer.
- **Ownership:** references are non-owning, frame-bound views. Pointer ownership tags (`raw`, `unique`, `shared`) are
  reserved for future allocator integrations.
- **Raw memory:** `memory::load/store` primitives expose byte-level access; opt-in to highlight unsafe operations.
- **Layout control:** attributes like `[packed]` guarantee interop-friendly layouts for C++/GLSL.
- **Open design:** pointer qualifier syntax, aliasing rules (restrict/readonly), and GPU backend constraints remain TBD.
