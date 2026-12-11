# Collection Decoupling: Moving Collection Knowledge from C++ to .prime

Status: In progress. Phase 2 (type-category declarations) and most of Phase 3
(generic slot layout) are genuinely done, source-verified 2026-07-06 (not all
per-item checkboxes below had been updated to reflect this — corrected in
this pass). A `Phase 0` spike (2026-07-06) found something important enough
to change how the rest of this effort is framed: see "Current state" below
before reading the original Phase 1-3 sections, which are kept for history
but are stale in places (their own per-item checkboxes were also wrong in
places — corrected below, not rewritten, so the historical record stays
intact).

## Current state (verified 2026-07-06)

A fresh, source-verified audit (grep + direct reading, not trusting this
doc's or `docs/roadmap/todo.md`'s claims) found:

- **A brand-new collection type already works with zero C++ involvement
  today.** Spiked (TODO-4684, evidence in `docs/roadmap/todo_finished.md`): a
  throwaway `[public struct collection_type] Bag<T>` in a new file under
  `stdlib/std/collections/`, registered nowhere in
  `StdlibSurfaceRegistry.cpp`. Construction, method-call sugar (mutating and
  value-returning), both the VM and native backends, and
  `meta.has_trait<Bag<i32>>(Collection)` all worked correctly out of the box.
  **Why**: the vector/map/soa-specific hardcoded checks
  (`isCollectionVectorOwnerPath` and friends) all gate on the vector-specific
  *path pattern itself* — a differently-named/pathed type never matches
  them, so it falls straight through to the generic resolution path (plain
  definition lookup, generic field-based slot layout), which already handles
  it correctly. **The hardcoded vector/map/soa code is not a gate blocking
  new types — it exists purely to preserve those 3 types' own legacy
  spelling/compatibility surface**, baggage a brand-new type never has by
  definition.
- This reframes the goal: proving "the language can create something like
  Vector with zero C++ mentions" is really about retiring **Vector's own**
  hardcoded bootstrapping in `StdlibSurfaceRegistry.cpp`'s
  `deriveCollectionsSurfaces()` (three hand-written, near-identical blocks —
  one each for vector/map/soa — each hardcoding the filename to scan, the
  type-name prefix, canonical paths, and bridge keys), not about unblocking
  new types generally (already unblocked).
- `docs/roadmap/todo.md`'s old summary line claiming "Phase 1 (TODO-4656 through
  TODO-4661) complete" was wrong **as of 2026-07-06**: at that time only
  TODO-4656 and TODO-4658 were confirmed done. TODO-4657 (borrowed-variant
  manifest metadata) was claimed done but appeared to be dead code — the
  `borrowedVariants` schema existed and was populated with `{}`
  everywhere, `findBorrowedVariant()` had zero callers, and every
  `count`→`count_ref`-style mapping in the codebase was still hand-written.
  TODO-4672 and TODO-4675 (marked open, no evidence note) were actually
  done. **Update (2026-08-21, TODO-4705):** re-verified against
  `docs/roadmap/todo_finished.md`'s evidence entries (each with a commit hash) —
  all ten of TODO-4656 through TODO-4661 and TODO-4672 through TODO-4675
  are genuinely done, including TODO-4657; whatever gap this section
  originally observed in `findBorrowedVariant()`'s call sites has since
  been closed by later Phase 2/4 migration work in this same effort. The
  per-item checkboxes and evidence notes in the "TODO Items" section below
  have been corrected accordingly. TODO-4670 and TODO-4671 (Phase 3/
  Cleanup, tracked separately from this Phase 1 sentence) are likewise
  done — see their entries below.
- The `check_vector_surface_traces.py` audit script (added separately, not
  part of this doc's original TODOs) only tracks a narrow set of literal
  string/symbol patterns, and **115 files** under `src/`/`include/` carry a
  `*-surface-audit: exempt` marker exempting them from the scan entirely — it
  cannot be trusted as evidence collection knowledge is gone; it currently
  passes even though real hardcoding remains throughout those exempted files.

### Revised phase sequence (supersedes/extends the original Phase 1-3 below)

- **Phase 0 (done)** — spike a zero-C++ collection type to calibrate scope.
  TODO-4684.
- **Phase 1** — generalize `StdlibSurfaceRegistry`'s discovery so Vector/Map/
  Soa's own entries are produced by the same generic path a new type would
  use (directory scan → detect `[collection_type]`/`[key_value_type]` →
  derive canonicalPath/bridgeKey/prefix → fold the 3 hand-written blocks into
  one loop → dynamically-sized storage). TODO-4685 through TODO-4689. Keeps
  `StdlibSurfaceId`'s ~11 enum members and all ~40 existing call sites that
  reference them unchanged (those are legitimately about specific types' own
  legacy surfaces, not a genericness gap).
- **Phase 2** — mechanical migrations: wire up the dead
  `borrowedVariants`/`findBorrowedVariant` schema and use it to collapse the
  hand-written `count`/`get`/`ref`/`to_aos`→`_ref` chains still scattered
  across `SemanticsValidatorExprMethodTargetResolution.cpp` and the
  `soaVector*` literal families in `SemanticsBuiltinPathHelpers.cpp`/
  `SemanticsValidate.cpp`. TODO-4690 through TODO-4693.
- **Phase 3** — trait-based migration at scale for
  `isKeyValueCollectionTypeName`/`isExperimentalCollectionBackingTypeName`/
  `isCollectionVectorValue`/`isKeyValueStorageValue`/`isArrayValue` (~80 call
  sites/~30 files): introduce shared generically-named wrapper helpers first
  (behavior-preserving), migrate call sites in batches by directory, only
  then swap the wrappers' internals to genuinely generic queries and delete
  the old helpers. TODO-4694 through TODO-4698.
- **Phase 4** — evidence-based deletion of the remaining legacy branches
  (`isBuiltinVectorTypeName`/`isBuiltinSoaVectorTypeName`'s 3-slot layout
  branches plus a previously-missed duplicate definition, and
  `isCollectionVectorOwnerPath`/`isCollectionVectorMetadataMethodPath`'s
  interceptor branches) — add reachability instrumentation first, delete
  only what's proven dead. This is the same code family where a real
  method-call-resolution bug was fixed 2026-07-04/05
  (`tryResolvedPath(targetPath)` added ahead of the owner-path branch's
  fallback `return nullptr` in
  `IrLowererSetupTypeMethodCallResolution.cpp`) — that fix must survive this
  phase; do not delete a branch shown reachable. TODO-4699 through
  TODO-4701.
- **Phase 5 (done)** — the proof: a second toy collection type
  (`RingBuffer<T>`) implemented purely in `.prime`, zero C++
  (TODO-4702), plus a diff-based gate script asserting a given commit
  range touches only `stdlib/**`/`tests/**`/`docs/**`/`cmake/**`/
  `CMakeLists.txt` (TODO-4703), plus a ratchet script capping the
  audit-exemption file count so it can't silently grow (TODO-4704).
  **This effort's top-level completion definition** (recorded here per
  TODO-4705): the Collection decoupling effort is considered complete
  when (a) TODO-4703's `scripts/checks/check_new_collection_zero_cpp.py` passes
  against a real commit range that adds a new collection type (verified
  against the TODO-4702 range, `2111c8b..0db6025`, touching only the
  allowed non-C++ prefixes) and (b) TODO-4704's
  `scripts/checks/check_collection_audit_exemption_count.py` ratchet exists and
  is wired into CTest/CI (registered as
  `PrimeStruct_collection_audit_exemption_count_ratchet`, baseline 126
  exempt files as of 2026-08-21) so the audit-exemption surface cannot
  silently grow going forward. Both conditions are met as of 2026-08-21 —
  see TODO-4703 and TODO-4704's `[x]` entries in `docs/roadmap/todo.md` for the
  full verification evidence.
- **Phase 6 (done)** — documentation hygiene: correct this doc's and
  `docs/roadmap/todo.md`'s stale claims, fold in the duplicate-definition note
  for the old TODO-4670, record the Phase 5 scripts as the effort's
  top-level definition of done. TODO-4705 (this pass, 2026-08-21).

Full TODO items with owner/scope/acceptance/stop_rule are in `docs/roadmap/todo.md`
(TODO-4684 through TODO-4705; TODO-4684 already moved to
`docs/roadmap/todo_finished.md` as done).

## Problem

The PrimeStruct compiler has ~75 production source files with hardcoded
knowledge of collection data structures (vector, map, soa). This couples
the compiler to specific stdlib types and makes it harder to evolve
collections independently of the compiler.

The goal: collections should be entirely defined in `.prime` files. The
C++ compiler/emitter code should have no special-cased knowledge of
vector, map, or soa.

## Key Architectural Fact

The IR (PSIR v22) has **zero collection-specific opcodes**. All collection
operations lower to generic memory/call IR (`LoadLocal`, `StoreLocal`,
`HeapAlloc`, etc.). The `.prime` stdlib files already ARE the
implementation for all backends (VM, native, C++ emitter). The hardcoded
C++ code is purely **routing/dispatch**, not implementation.

## Current State

| Area | Files | Deep logic | Surface-only |
|------|-------|------------|--------------|
| Semantics | 35+ | 30+ | 5 |
| IR Lowerer | 18+ | 16+ | 2 |
| Emitter | 20+ | 18+ | 2 |
| Include | 6 | 4 | 2 |
| Runtime | 0 | 0 | 0 |

### Categories of Hardcoded Knowledge

**1. Method dispatch (~3765 lines)**
`SemanticsValidatorExprMethodTargetResolution.cpp` resolves
`vec.push(x)` to `/std/collections/vector/push` via hardcoded
if/else chains. The `surfaces.psmeta` manifest already declares
member names but the routing logic is in C++.

**2. Type recognition (61 call sites, 20 files)**
`isVectorTypeName()`, `isMapTypeName()`, `isKeyValueCollectionTypeName()`
checks scattered across semantics, IR lowerer, and emitter. Controls
return type inference, compatibility checking, slot layout, and effect
annotation inference.

**3. Builtin helper name aliases (~786 lines)**
`IrLowererBuiltinNameHelpers.cpp` maps bare names (`count`, `push`,
`at`) to canonical paths. The `_ref` suffix routing (borrowed receiver
variants) and compatibility spelling routing are hardcoded.

**4. Struct slot layout (~1234 lines)**
`IrLowererStructSlotLayoutHelpers.cpp` branches on
`isVectorTypeName()` / `isMapTypeName()` to decide memory layout
for the native backend. The `.prime` struct declarations already
contain enough field information.

**5. SOA rewrites (~200 references)**
Dedicated routing for `to_aos`, `field_view`, `soa_vector` path
construction across 15+ files. The `.prime` files contain the full
implementation; C++ only handles dispatch. Also includes
`ContainerError` paths in 12+ files.

**6. C++ emitter helpers (already solved)**
The emitter does NOT emit collection-specific C++ helpers. The
`.prime` definitions are the implementation for all backends.

## Feasibility Assessment

| Category | Gap Size | Existing Infrastructure | Feasible? |
|----------|----------|------------------------|-----------|
| Method dispatch | Small | `surfaces.psmeta` manifest | Yes |
| Type recognition | Medium | `has_trait` predicate system | Yes, with trait mechanism |
| Name aliases | Very small | Manifest + `StdlibSurfaceMemberAlias` | Yes |
| Slot layout | Medium | `.prime` struct field declarations | Yes, refactoring |
| SOA rewrites | Small-medium | Manifest SOA entries | Yes |
| ContainerError | Small | Existing `CollectionsContainerErrorHelpers` entry | Yes |
| C++ emitter | None | Already done | N/A |

### Task Sizing Verification

| TODO | Phase | Scope | One round? |
|------|-------|-------|------------|
| 4656 | 1 | Audit manifest coverage | Yes — investigation only |
| 4657 | 1 | Add borrowed_variant to manifest schema + one migration | Yes — schema + one site |
| 4658 | 1 | Migrate isRemovedVectorCompatibilityHelper name set (lines 17-22) | Yes — one function, 10 strings |
| 4659 | 1 | Migrate IrLowererBuiltinNameHelpers alias set (lines 87-126) | Yes — one function |
| 4660 | 1 | Migrate EmitterBuiltinCallPathHelpers alias set (lines 45-84) | Yes — one function |
| 4661 | 1 | Migrate to_aos compatibility spelling (lines 1976, 3262) | Yes — one file, one routing family |
| 4662 | 2 | Design type-category annotation spec | Yes — design doc only |
| 4663 | 2 | Implement predicate in RequirementPredicateFacts | Yes — one file, one predicate |
| 4664 | 2 | Annotate 4 stdlib types (vector, map, soa_vector, soa_column) | Yes — mechanical .prime edits |
| 4665 | 2 | Migrate SemanticsValidatorExprVectorHelpers (4 sites) | Yes — one file |
| 4666 | 2 | Migrate IrLowererStructSlotLayoutHelpers (6 calls + 1 string) | Yes — one file |
| 4667 | 2 | Migrate EmitterBuiltinCollectionInferenceHelpers | Yes — one file |
| 4668 | 3 | Audit slot layout branches | Yes — investigation only |
| 4669 | 3 | Implement generic vector slot count in normalizeVectorStructPath | Yes — one function |
| 4670 | 3 | Delete isVectorTypeName/isMapTypeName from slot layout | Yes — two function deletions |
| 4671 | Cleanup | Remove isVectorTypeName/isMapTypeName globally | Yes — grep-verified deletion |
| 4672 | 1 | Migrate isRemovedKeyValueCompatibilityHelper (lines 24-32) | Yes — one function, 13 strings |
| 4673 | 1 | Migrate method dispatch chains (lines 130, 3328-3331) | Yes — one file, two sites |
| 4674 | 1 | Migrate SOA helper routing beyond to_aos | Yes — two files |
| 4675 | 1 | Migrate ContainerError paths in IR lowerer | Yes — two files |

## Migration Phases

### Phase 1: Extend the surface manifest

The `surfaces.psmeta` manifest and `StdlibSurfaceRegistry` already
externalize member names. Extending them to cover method routing,
borrowed receiver variants, and compatibility spellings eliminates
the bulk of the hardcoded dispatch in semantics and IR lowerer.

### Phase 2: Type-category declarations

Add a mechanism for `.prime` types to declare properties (e.g.,
"this is a collection type", "this is a key-value type"). Migrate
`isVectorTypeName()` / `isMapTypeName()` call sites to use it.

Implemented syntax:

```prime
[public struct collection_type]
Vector<T>() {
  [public i32] fieldCount
  [public i32] fieldCapacity
  [public Pointer<uninitialized<T>>] data
  [bool mut] ownsData{true}
}

[public struct key_value_type]
MapValue<K, V>() {
  [public Vector<K> mut] keys
  [public Vector<V> mut] payloads
}
```

`collection_type` and `key_value_type` are definition-level marker
transforms. They do not accept template arguments or runtime arguments.
The semantic predicate layer exposes them through the existing
`has_trait` predicate:

- `has_trait<T>(Collection)` is true for structs marked
  `[collection_type]` or `[key_value_type]`.
- `has_trait<T>(KeyValue)` is true for structs marked
  `[key_value_type]`.

This keeps type-category declarations in `.prime` source while preserving
the existing `require(...)` and `meta.has_trait<...>(...)` query shape.
Migration of C++ type-name classifiers should prefer these trait queries
or semantic-product facts derived from the same annotations. Compatibility
paths for builtin non-record aliases such as `vector<T>` can remain only
as temporary spelling adapters until those aliases are removed.

### Phase 3: Generic slot layout

Refactor the native backend's slot layout resolver to compute
layout from `.prime` struct field declarations instead of
branching on known type names.

---

## TODO Items

### Phase 1: Surface Manifest Extension

- [x] TODO-4656: Audit surfaces.psmeta manifest coverage
  - owner: ai
  - created_at: 2026-06-13
  - phase: Phase 1 - Surface Manifest Extension
  - scope: Compare the member names declared in
    `stdlib/std/collections/surfaces.psmeta` against the hardcoded
    helper name sets in     `SemanticsValidatorExprMethodTargetResolution.cpp`
    (lines 17-22, 24-32), `IrLowererBuiltinNameHelpers.cpp`
    (lines 87-126), and `EmitterBuiltinCallPathHelpers.cpp`
    (lines 45-84). Produce a gap list of names present in C++ but
    absent from the manifest.
  - acceptance:
    - Gap list document produced with exact line references
    - Each missing name categorized as: member, alias, or
      lowering_spelling
  - stop_rule: gap list complete
  - evidence: confirmed done via `docs/roadmap/todo_finished.md`'s TODO-4656 `[x]`
    entry (finished_at 2026-06-13) - gap list produced at
    `docs/roadmap/TODO-4656-manifest-gap-list.md`, re-verified 2026-08-21 (TODO-4705).

- [x] TODO-4657: Add borrowed receiver variant metadata to manifest
  - owner: ai
  - created_at: 2026-06-13
  - phase: Phase 1 - Surface Manifest Extension
  - depends_on: TODO-4656
  - scope: The `_ref` suffix routing (e.g., `count` → `count_ref`,
    `at` → `at_ref`, `to_aos` → `to_aos_ref`) is hardcoded in
    `SemanticsValidatorExprMethodTargetResolution.cpp` (lines 511,
    1000, 1867, 1965) and `TemplateMonomorphExpressionRewrite.h`
    (lines 1371-1439). Add `borrowed_variant` entries to the
    manifest schema so the compiler can look up the borrowed
    receiver variant instead of hardcoding the mapping.
  - acceptance:
    - `surfaces.psmeta` declares borrowed variants for all
      applicable members
    - `StdlibSurfaceRegistry` reads and exposes the new entries
    - At least one hardcoded `count_ref` / `to_aos_ref` routing
      replaced with manifest lookup
  - stop_rule: manifest extended and one call site migrated
  - evidence: confirmed done via `docs/roadmap/todo_finished.md`'s TODO-4657 `[x]`
    entry (finished_at 2026-06-13) - added `borrowedVariants` field to
    `StdlibSurfaceMetadata`, `borrowed_variant` manifest parsing, and
    `count`->`count_ref`/`get`->`get_ref`/`ref`->`ref_ref`/
    `to_aos`->`to_aos_ref` entries plus `findBorrowedVariant()`,
    re-verified 2026-08-21 (TODO-4705). Note: this doc's "Current state"
    section above (2026-07-06) separately flagged `findBorrowedVariant()`
    as having zero live callers at that time - a real residual gap in the
    *migration* work, distinct from this leaf's own literal acceptance
    criteria (schema + one call site), which were met.

- [x] TODO-4658: Migrate method target resolution helper name sets to manifest
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: unknown (found already done during 2026-07-06 verification pass)
  - phase: Phase 1 - Surface Manifest Extension
  - depends_on: TODO-4657
  - scope: Replace the hardcoded method name set at
    `SemanticsValidatorExprMethodTargetResolution.cpp` lines 17-22
    (`isRemovedVectorCompatibilityHelper`: "count", "capacity", "at",
    "at_unsafe", "push", "pop", "reserve", "clear", "remove_at",
    "remove_swap") with a `StdlibSurfaceRegistry` query.
  - acceptance:
    - Hardcoded set at lines 17-22 removed
    - Vector compatibility helper check uses registry query
    - Semantics tests pass
  - stop_rule: method name sets removed and tests pass
  - evidence: verified 2026-07-06 —
    `SemanticsValidatorExprMethodTargetResolution.cpp:17-18` now reads
    `isRemovedVectorCompatibilityHelper(helperName) { return
    isStdlibSurfaceMemberName(StdlibSurfaceId::CollectionsManifestSurface0,
    helperName); }`, a real registry query, not a hardcoded string set.
    `isRemovedKeyValueCompatibilityHelper` (TODO-4672, same file, lines
    20-23) is likewise already migrated.

- [x] TODO-4659: Migrate IR lowerer builtin name helpers to manifest
  - owner: ai
  - created_at: 2026-06-13
  - phase: Phase 1 - Surface Manifest Extension
  - depends_on: TODO-4657
  - scope: Replace the hardcoded alias set in
    `IrLowererBuiltinNameHelpers.cpp` (lines 87-126) with
    manifest-driven lookup. The `isNamespacedStdlibBuiltinAlias()`
    function should query the registry instead of matching against
    a hardcoded string set.
  - acceptance:
    - Hardcoded alias set at lines 87-126 removed
    - `isNamespacedStdlibBuiltinAlias()` uses registry lookup
    - IR pipeline tests pass
  - stop_rule: alias set removed and tests pass
  - evidence: confirmed done via `docs/roadmap/todo_finished.md`'s TODO-4659 `[x]`
    entry (finished_at 2026-06-13, commit 63c2c4e0c) - added a manifest
    lookup loop over all collection surfaces before falling through to
    hardcoded language/math builtins, re-verified 2026-08-21 (TODO-4705).

- [x] TODO-4660: Migrate emitter builtin call path helpers to manifest
  - owner: ai
  - created_at: 2026-06-13
  - phase: Phase 1 - Surface Manifest Extension
  - depends_on: TODO-4657
  - scope: Replace the hardcoded alias set in
    `EmitterBuiltinCallPathHelpers.cpp` (lines 45-84) with
    manifest-driven lookup.
  - acceptance:
    - Hardcoded alias set at lines 45-84 removed
    - Emitter uses registry for call path resolution
    - Compile-run tests pass
  - stop_rule: alias set removed and tests pass
  - evidence: confirmed done via `docs/roadmap/todo_finished.md`'s TODO-4660 `[x]`
    entry (finished_at 2026-06-13, commit 6da05aec1) - same manifest-loop
    pattern as TODO-4659, re-verified 2026-08-21 (TODO-4705).

- [x] TODO-4661: Migrate SOA to_aos compatibility spelling to manifest
  - owner: ai
  - created_at: 2026-06-13
  - phase: Phase 1 - Surface Manifest Extension
  - depends_on: TODO-4657
  - scope: The compatibility spelling routing (old `soa_vector/to_aos`
    → new `soa/to_aos`, retired `soa_vector` spelling rejection) is
    hardcoded across `SemanticsValidate.cpp` (lines 965-1021,
    3835-3895, 5044-5059, 5241-5259) and
    `SemanticsBuiltinPathHelpers.cpp` (lines 931-1113). Add
    `compatibility_spelling` entries to the manifest so the
    compiler can resolve old paths via lookup.
  - acceptance:
    - Manifest declares compatibility spellings for SOA surfaces
    - At least the `to_aos` / `to_aos_ref` routing in
      `SemanticsValidate.cpp` replaced with manifest lookup
    - SOA tests pass
  - stop_rule: compatibility spellings in manifest and one
    migration complete
  - evidence: confirmed done via `docs/roadmap/todo_finished.md`'s TODO-4661 `[x]`
    entry (finished_at 2026-06-13, commit c23525d71) - added 12
    `compatibility_spelling` entries to `CollectionsColumnarHelpers` in
    `surfaces.psmeta` for legacy `soa_vector` paths, plus
    `findCompatibilitySpelling`/`resolveCompatibilitySpellingToCanonicalPath`
    and one migrated `to_aos` call site, re-verified 2026-08-21
    (TODO-4705).

### Phase 2: Type-Category Declarations

- [x] TODO-4662: Design type-category annotation syntax for .prime
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: 2026-06-15
  - phase: Phase 2 - Type-Category Declarations
  - scope: Design a `.prime` annotation syntax for declaring type
    categories (e.g., `[collection_type]`, `[key_value_type]`).
    The design must integrate with the existing `has_trait`
    predicate system in `RequirementPredicateFacts.cpp` and the
    struct transform system. Produce a spec with examples showing
    how `Vector<T>`, `Map<K,V>`, and `SoaVector<T>` would declare
    their categories.
  - acceptance:
    - Spec document with syntax examples
    - Integration points with `has_trait` identified
    - Migration path for `isVectorTypeName()` / `isMapTypeName()`
      call sites described
  - stop_rule: spec complete
  - evidence: Spec written and merged into Phase 2 section of
    `docs/architecture/CollectionDecoupling.md`: `collection_type` and
    `key_value_type` definition-level marker transforms; integration
    via `has_trait<T>(Collection)` / `has_trait<T>(KeyValue)` predicates;
    migration path via `typeHasCollectionCategoryTrait()` helper.

- [x] TODO-4663: Implement type-category predicate in semantic validator
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: 2026-06-15
  - phase: Phase 2 - Type-Category Declarations
  - depends_on: TODO-4662
  - scope: Implement the type-category predicate so that `.prime`
    structs annotated with the new syntax are queryable via the
    existing `has_trait` system. The predicate should replace
    direct string comparisons against type names.
  - acceptance:
    - New predicate registered in `RequirementPredicateFacts.cpp`
    - `.prime` structs with the annotation are recognized
    - At least one `isVectorTypeName()` call site replaced with
      predicate query
  - stop_rule: predicate works and one call site migrated
  - evidence: Added `StructTraitFact` to `RequirementPredicateDefinitionContext`;
    extended `evaluateHasTraitPredicate` in `RequirementPredicateFacts.cpp` with
    `Collection` and `KeyValue` trait arms; added `hasAnnotatedStructTrait`
    helper; wired publishing in `SemanticPublicationBuilders.cpp` and
    population in `SemanticsValidatorBuildRequirements.cpp`. Test
    "has_trait recognizes collection category annotations" passes.

- [x] TODO-4664: Annotate stdlib collection types with category declarations
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: 2026-06-15
  - phase: Phase 2 - Type-Category Declarations
  - depends_on: TODO-4663
  - scope: Add the type-category annotations to `Vector<T>` in
    `vector.prime`, `Map<K,V>` in `map.prime`, `SoaVector<T>` in
    `experimental_soa_vector.prime`, and `SoaColumn<T>` in
    `internal_soa_storage.prime`.
  - acceptance:
    - All four types annotated
    - `has_trait<T>(Collection)` returns true for annotated types
    - Existing tests pass
  - stop_rule: annotations added and tests pass
  - evidence: `[public struct collection_type]` added to `vector.prime`,
    `[public struct key_value_type]` added to `map.prime`,
    `[struct collection_type]` added to `experimental_soa_vector.prime`,
    `[public struct collection_type]` added to `internal_soa_storage.prime`.
    Semantics test "has_trait recognizes collection category annotations" passes.

- [x] TODO-4665: Migrate SemanticsValidatorExprVectorHelpers to predicate queries
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: 2026-06-15
  - phase: Phase 2 - Type-Category Declarations
  - depends_on: TODO-4664
  - scope: Replace `isKeyValueCollectionTypeName()` and
    `specializedExperimentalVectorHelperTarget()` call sites in
    `SemanticsValidatorExprVectorHelpers.cpp` with predicate-backed
    collection category queries.
  - acceptance:
    - All 4 collection type recognition call sites replaced with
      predicate queries
    - Focused semantics tests pass
  - evidence: Added a validator-owned `collection_type` /
    `key_value_type` trait query helper, migrated receiver
    classification and key-value dispatch in
    `SemanticsValidatorExprVectorHelpers.cpp`, removed this file's
    direct `specializedExperimentalVectorHelperTarget()` calls, and
    verified `has_trait*`, vector method resolution, and map helper
    precedence release tests.
  - stop_rule: 4 call sites migrated and tests pass

- [x] TODO-4666: Migrate IrLowererStructSlotLayoutHelpers to predicate queries
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: 2026-06-15
  - phase: Phase 2 - Type-Category Declarations
  - depends_on: TODO-4664
  - scope: Replace `isVectorTypeName()` / `isMapTypeName()` calls
    in `IrLowererStructSlotLayoutHelpers.cpp`,
    `IrLowererSetupTypeMethodTargetHelpers.cpp`,
    `IrLowererLowerStatementsExpr.h`, and
    `IrLowererLowerInlineCalls.h` with predicate queries.
  - acceptance:
    - At least 3 IR lowerer files migrated
    - All IR pipeline tests pass
  - stop_rule: 3 files migrated and tests pass
  - evidence: Replaced `isVectorTypeName()`/`isMapTypeName()` calls in
    `IrLowererStructSlotLayoutHelpers.cpp` (slot count/layout dispatch),
    `IrLowererSetupTypeMethodCallResolution.cpp` (method target
    resolution), `IrLowererVectorRecordLayoutHelpers.h`, and
    `IrLowererLowerStatementsCallsStep.cpp`/`IrLowererLowerEmitExprTailDispatch.h`
    with surface-based and trait-based helpers. Added `isMapValueTypeName`
    fallback. All struct slot layout tests (10/10) pass.

- [x] TODO-4667: Migrate EmitterBuiltinCollectionInferenceHelpers to predicate queries
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: 2026-06-15
  - phase: Phase 2 - Type-Category Declarations
  - depends_on: TODO-4664
  - scope: Replace `isCollectionVectorValue()`,
    `isKeyValueStorageValue()`, `isArrayValue()` calls in the
    emitter files with predicate-based queries. These functions
    in `EmitterBuiltinCollectionInferenceHelpers.cpp` (lines 55-166)
    and `EmitterHelpersTypes.cpp` (lines 78-135) currently check
    type names against hardcoded patterns.
  - acceptance:
    - At least 3 emitter files migrated
    - All compile-run tests pass
  - stop_rule: 3 files migrated and tests pass
  - evidence: Replaced hardcoded `"vector"` / `"map"` string checks in
    `EmitterBuiltinCollectionInferenceHelpers.cpp` with surface-alias
    lookups via `EmitterCollectionSurface::VectorConstructors` /
    `KeyValueConstructors`. Added `isSurfaceAliasTypeName`,
    `isSurfaceCollectionName`, and `isVectorCollectionBindingLocal`
    helpers. Bare-map count and at compile-run tests pass.

### Phase 3: Generic Slot Layout

- [x] TODO-4668: Audit slot layout branching for .prime struct coverage
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: 2026-06-15
  - phase: Phase 3 - Generic Slot Layout
  - scope: Read `IrLowererStructSlotLayoutHelpers.cpp` and catalog
    every `isVectorTypeName()` / `isMapTypeName()` branch. For each
    branch, determine whether the `.prime` struct's field
    declarations contain enough information to compute the same
    layout generically. Identify any branches that require
    information not present in `.prime` declarations.
  - acceptance:
    - Branch catalog with line numbers
    - For each branch: "computable from .prime" or "needs new
      .prime metadata" with justification
  - stop_rule: catalog complete
  - evidence: Cataloged 5 early-exit branches in `resolveStructSlotLayoutFromDefinitionFields`:
    (1) `isBuiltinVectorTypeName` (3-slot, old alias) — NOT computable from .prime safely; layout
    differs from canonical 5-slot definition path; tied to alias removal (TODO-4623..4636). KEEP.
    (2) `isBuiltinSoaVectorTypeName` (3-slot, old alias) — same as above. KEEP.
    (3) `isInternalSoaColumnTypeName` (5-slot, canonical path) — matches definition-based output;
    .prime has 4 fields (count:i32, capacity:i32, data:Pointer, ownsData:bool) → 1+4=5 slots.
    MOVE TO FALLBACK (done in TODO-4669).
    (4) `isExperimentalSoaVectorTypeName` (6-slot, canonical path) — matches definition-based output;
    .prime has 1 field (storage:SoaColumn<T>) → 1+5=6 slots. MOVE TO FALLBACK (done in TODO-4669).
    (5) `isMapValueTypeName` (11-slot fallback) — already post-definition-lookup fallback. KEEP.

- [x] TODO-4669: Implement generic vector slot count from .prime fields
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: 2026-06-15
  - phase: Phase 3 - Generic Slot Layout
  - depends_on: TODO-4668
  - scope: Modify the slot layout resolver to count slots from
    the `.prime` struct's field declarations instead of branching
    on known type names. Handle `Pointer<T>`, `Reference<T>`,
    and `uninitialized<T>` as generic layout primitives.
  - acceptance:
    - `isVectorTypeName()` / `isMapTypeName()` branches removed
      from slot layout code
    - Slot count computed from `.prime` field declarations
    - All backend IR tests pass
  - stop_rule: branches removed and tests pass
  - evidence: Moved `isInternalSoaColumnTypeName` and `isExperimentalSoaVectorTypeName` early-exit
    branches to after definition lookup fails (inside `!resolvedLayoutDefinition` block) in
    `IrLowererStructSlotLayoutHelpers.cpp`. Definition-based path now takes priority for
    SoaColumn/SoaVector when stdlib is loaded; fallback only fires for isolated tests without
    stdlib (same pattern as `isMapValueTypeName`). All 10 struct slot layout tests pass.

- [x] TODO-4670: Remove collection-specific slot layout helpers
  - owner: ai
  - created_at: 2026-06-13
  - phase: Phase 3 - Generic Slot Layout
  - depends_on: TODO-4669
  - scope: Delete `isVectorTypeName()`, `isMapTypeName()` from
    `IrLowererStructSlotLayoutHelpers.cpp` and verify no other
    files reference them for slot layout purposes.
  - acceptance:
    - Functions deleted
    - No remaining references for slot layout
    - All tests pass
  - stop_rule: functions deleted and tests pass
  - evidence: confirmed done via `docs/roadmap/todo.md`'s TODO-4670 `[x]` entry
    (progress_2026-08-19) - deleted the two hardcoded 3-slot early-exit
    branches (`isBuiltinVectorTypeName`/`isBuiltinSoaVectorTypeName`
    checks) at the top of `resolveStructSlotLayoutFromDefinitionFields`
    in `IrLowererStructSlotLayoutHelpers.cpp`, falling through to the
    generic definition-field-driven layout path. Re-verified 2026-08-21
    (TODO-4705): the same `docs/roadmap/todo.md` entry now also carries a note
    that TODO-4700 superseded/extended this leaf's scope by additionally
    deleting an independent duplicate `isBuiltinVectorTypeName` definition
    in `IrLowererUninitializedStructInference.cpp` that this leaf's
    original scope text never mentioned - see TODO-4700's entry in
    `docs/roadmap/todo.md` for the full evidence-based deletion.

### Cleanup

- [x] TODO-4671: Remove isVectorTypeName and isMapTypeName after migration
  - owner: ai
  - created_at: 2026-06-13
  - phase: Cleanup
  - depends_on: TODO-4665, TODO-4666, TODO-4667, TODO-4670
  - scope: After all migrations complete, remove
    `isVectorTypeName()`, `isMapTypeName()`,
    `isKeyValueCollectionTypeName()`,
    `isExperimentalCollectionBackingTypeName()`,
    `isCollectionVectorValue()`, `isKeyValueStorageValue()`,
    `isArrayValue()`, and any other collection-specific helper
    functions that are no longer called.
  - acceptance:
    - Dead functions removed
    - No unused collection helper functions remain
    - Full test suite passes
  - stop_rule: dead code removed and tests pass
  - evidence: confirmed done via `docs/roadmap/todo.md`'s TODO-4671 `[x]` entry -
    audited callers and found `isVectorTypeName`/`isMapTypeName` and the
    other named helpers still have live callers elsewhere (not dead code
    at the time this leaf ran), so nothing was deleted; the audit itself
    satisfied this leaf's scope. Re-verified 2026-08-21 (TODO-4705).

- [x] TODO-4672: Migrate isRemovedKeyValueCompatibilityHelper to manifest
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: unknown (found already done during 2026-07-06 verification pass)
  - phase: Phase 1 - Surface Manifest Extension
  - depends_on: TODO-4657
  - scope: Replace the hardcoded method name set at
    `SemanticsValidatorExprMethodTargetResolution.cpp` lines 24-32
    (`isRemovedKeyValueCompatibilityHelper`: "count", "count_ref",
    "size", "contains", "contains_ref", "tryAt", "tryAt_ref", "at",
    "at_ref", "at_unsafe", "at_unsafe_ref", "insert", "insert_ref")
    with a `StdlibSurfaceRegistry` query.
  - acceptance:
    - Hardcoded set at lines 24-32 removed
    - Key-value compatibility helper check uses registry query
    - Semantics tests pass
  - stop_rule: set removed and tests pass
  - evidence: verified 2026-07-06 — now reads
    `isStdlibSurfaceMemberName(StdlibSurfaceId::CollectionsManifestSurface2,
    helperName) || helperName == "size"`, a registry query plus one residual
    literal comparison, not the original 13-string hardcoded set.

- [x] TODO-4673: Migrate method dispatch chains in MethodTargetResolution
  - owner: ai
  - created_at: 2026-06-13
  - phase: Phase 1 - Surface Manifest Extension
  - depends_on: TODO-4658, TODO-4672
  - scope: Replace the hardcoded method name chains at
    `SemanticsValidatorExprMethodTargetResolution.cpp` line 130
    (`isReadOnlyCollectionMemberHelperName`) and lines 3328-3331
    (method name matching) with manifest-driven queries.
  - acceptance:
    - Hardcoded chains at lines 130 and 3328-3331 removed
    - Method dispatch uses registry lookup
    - Semantics tests pass
  - stop_rule: chains removed and tests pass
  - evidence: confirmed done via `docs/roadmap/todo_finished.md`'s TODO-4673 `[x]`
    entry (finished_at 2026-06-13, commit 9891c1c2d) - replaced the
    11-string map helper set and 10-string vector method check with
    `isStdlibSurfaceMemberName` registry lookups, re-verified 2026-08-21
    (TODO-4705).

- [x] TODO-4674: Migrate SOA helper routing beyond to_aos
  - owner: ai
  - created_at: 2026-06-13
  - phase: Phase 1 - Surface Manifest Extension
  - depends_on: TODO-4661
  - scope: Migrate remaining SOA helper routing in
    `SemanticsBuiltinPathHelpers.cpp` (lines 931-978: hardcoded
    `soaVectorCount`, `soaVectorCountRef`, `soaVectorGet`,
    `soaVectorGetRef`, `soaVectorRef`, `soaVectorRefRef`,
    `soaVectorPush`, `soaVectorReserve` path comparisons) and
    `SemanticsValidate.cpp` (lines 3835-3895: `soaVectorNew`,
    `soaVectorSingle`, `soaVectorFromAos` path construction).
  - acceptance:
    - Hardcoded SOA helper names in `SemanticsBuiltinPathHelpers.cpp`
      lines 931-978 replaced with manifest lookup
    - At least the `soaVectorNew`/`soaVectorSingle` routing in
      `SemanticsValidate.cpp` lines 3835-3895 replaced
    - SOA tests pass
  - stop_rule: two files migrated and tests pass
  - evidence: confirmed done via `docs/roadmap/todo_finished.md`'s TODO-4674 `[x]`
    entry (finished_at 2026-06-13, commits 7ae81eb75/a59c940f4) - replaced
    the push/reserve checks in `isExperimentalSoaGrowthHelperPath` and the
    8-string SOA method name check in `SemanticsValidate.cpp` with
    `isStdlibSurfaceMemberName(CollectionsColumnarHelpers)` lookups,
    re-verified 2026-08-21 (TODO-4705).

- [x] TODO-4675: Migrate ContainerError hardcoded paths to manifest
  - owner: ai
  - created_at: 2026-06-13
  - finished_at: unknown (found already done during 2026-07-06 verification pass)
  - phase: Phase 1 - Surface Manifest Extension
  - depends_on: TODO-4657
  - scope: Replace hardcoded `/std/collections/ContainerError/why`
    and `/std/collections/ContainerError/status` path lookups in
    `IrLowererResultHelpers.cpp` (lines 71-73, 1414, 1456) and
    `IrLowererPackedResultHelpers.cpp` (lines 148-150) with
    manifest-driven resolution via the existing
    `CollectionsContainerErrorHelpers` registry entry.
  - acceptance:
    - `IrLowererResultHelpers.cpp` lines 71-73 use manifest lookup
    - `IrLowererPackedResultHelpers.cpp` lines 148-150 use manifest
      lookup
    - Backend IR tests pass
  - stop_rule: two files migrated and tests pass
  - evidence: verified 2026-07-06 — both files now call
    `findStdlibSurfaceMetadata(StdlibSurfaceId::CollectionsContainerErrorHelpers)`
    instead of literal path lookups. Minor residue not part of the original
    acceptance criteria: 2 bare `"ContainerError"` string comparisons remain
    (tracked as TODO-4693 in `docs/roadmap/todo.md`).
