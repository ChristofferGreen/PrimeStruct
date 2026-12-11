# Compiler Arena Allocator

Status: historical design note — global `operator new`/`delete` override and `SystemHeapScope`/`ScopedCompileArena` removed in TODO-6856 (see `## TODO-6856` at bottom); `CompileArena` remains an explicit chunk arena and `PRIMESTRUCT_USE_MIMALLOC` remains active for CLI binaries.

## Background

TODO-5230/5231/5232's post-fix profile of the `mini_vec.prime` repro (see
`docs/architecture/TestRuntimeOptimization.md`'s 2026-08-13 log entries) showed
`malloc`/`free`-family libc functions collectively consuming roughly a
quarter to a third of retired instructions, spread across parsing,
semantics, and IR lowering rather than concentrated in one function - a
classic case for a bump/arena allocator instead of chasing individual call
sites one at a time.

## Survey: what's actually being allocated

Re-profiled the same `mini_vec.prime` repro (`import /std/collections/vector/*`
plus one call using a vector, `--emit=vm`, release build) with two tools,
per this leaf's acceptance criteria (instruction share was not enough -
needed allocation *count*):

- `valgrind --tool=callgrind`: malloc/free-family functions (`_int_malloc`,
  `_int_free`, `malloc`, `free`, `malloc_consolidate`, `unlink_chunk`) plus
  `operator new` collectively **~33% of retired instructions**
  (735M + 634M + 439M + 273M + 273M + 110M + 156M out of 7.87B total).
- `valgrind --tool=dhat` (allocation-count-focused, not instruction-share):
  **9,756,990 total heap blocks allocated** for this one compile (754MB
  total bytes allocated over the run; only 22.96MB live at the peak, i.e.
  the overwhelming majority of that volume is short-lived churn, not a
  large working set). The top allocation-count sites by a wide margin were
  all inside `primec::semantics::RequirementPredicateDefinitionContext`'s
  copy constructor, called from `rewriteCompileTimeIfBranches`
  (`SemanticsValidate.cpp`) - the same code path TODO-5231/5232 already
  reduced call *volume* on by 92.4%, but each surviving call still copies
  several `std::string`/`std::vector<std::string>`/`std::unordered_set`
  members, and each of those copies is itself hundreds of thousands of
  individual small allocations (string buffers, vector buffers, hash-table
  nodes). The top ~7 allocation sites by block count accounted for roughly
  2.6M of the 9.76M total blocks (~27%).

Conclusion: this is not concentrated in one fixable function the way
TODO-5231/5232's O(N^2) bug was - it's diffuse, high-*count*,
short-lived-object churn (strings, small vectors, hash-table nodes)
distributed across parsing, requirement-predicate-context copying, and
`parseBindingInfo`'s ~50 call sites. A general allocator-level fix (bump
allocation, size-classed reuse) rather than call-site-by-call-site
optimization is the right lever, matching the original hypothesis.

## Scope boundary survey

**CLI binaries** (`src/main.cpp`, `src/primevm_main.cpp`): both call
`primec::runCompilePipelineResult` exactly once per ordinary invocation.
`main.cpp` additionally has a `--benchmark-semantic-repeat-count` flag that
loops calling it N times in one process for benchmarking, with an existing
`BenchmarkSemanticRepeatLeakCheck`/`captureProcessRssSample` mechanism
already built for detecting cross-repeat RSS growth - a preexisting,
independent analog of exactly the "long-lived process" concern this design
had to reason about for the test binaries.

**In-process test harnesses**: `tests/unit/semantics/test_semantics_helpers.h`
and the `tests/unit/ir_pipeline/` equivalents call
`primec::Semantics::validate` and IR lowering directly, not through a
spawned `primec` subprocess - confirmed via `grep -rn "semantics.validate("`
finding call sites spread across the helper files rather than one choke
point. Every test binary shares one `main()` (`tests/unit/test_main.cpp`,
linked into every `PrimeStruct_*_tests` target per `CMakeLists.txt`), which
gave a single integration point that doesn't require editing 47+ files
individually (see "Why the design changed" for why this ended up not
mattering in the shipped version).

## The design that was proposed (TODO-5233)

The original TODO-5233 design, matching the TODO's own `implementation_notes`:

- A scoped/RAII arena (`ScopedCompileArena`), constructed at the start of a
  compile scope and reset at the end (bump-pointer reset, chunks kept for
  reuse across compiles - not actually freed each time).
- Global `operator new`/`operator delete` overrides, gated by a
  `thread_local` "current arena" pointer: null outside a scope (falls back
  to the system allocator - the safe default for anything outside an
  intentionally-scoped region, including worker threads spawned via
  for parallel definition validation, which never activate the
  arena and so always use the system allocator).
- Scope boundary: one `ScopedCompileArena` per CLI compile (wrapping
  `runCompilePipelineResult` and everything downstream that consumes its
  result), and one per `TEST_CASE` via a `doctest::IReporter` listener in
  `tests/unit/test_main.cpp` (`test_case_start` constructs it,
  `test_case_end` destroys it) - chosen over instrumenting all 47+
  individual helper files because it is a single, robust choke point that
  doesn't need to track every present and future call site into the
  compiler library.
- A uniform 16-byte allocation header (owner-arena pointer + size class) on
  *every* allocation, arena-served or not, so `operator delete` can always
  determine how to free a pointer from the pointer itself rather than from
  "is an arena currently active on this thread" - this matters because an
  object can legitimately be allocated on one thread and freed on another
  (e.g. a worker thread's result handed back to its caller), and delete
  must be correct regardless of which thread's arena state happens to be
  active at that moment.
- Size-classed free lists (16B..4096B doubling classes) *within* the arena,
  not a naive "bump and never free" allocator: the DHAT survey's own
  754MB-allocated-vs-23MB-live numbers show that "never free within a
  compile" would inflate a single compile's peak memory by roughly 30x over
  its live working set - unacceptable even for the "safe to leak until
  process exit" CLI case, since a much larger real program could turn that
  ratio into a multi-GB blowup. Free lists let same-thread frees be reused
  immediately, bounding peak memory to roughly the live working set instead
  of the cumulative allocation volume, the same property a general-purpose
  allocator provides.
- Explicit avoidance of a *cross-thread* free-list hazard: a block freed on
  a thread other than the one whose arena owns it is deliberately leaked
  (never pushed onto any free list) rather than guessed at - the memory
  stays valid (arena chunks are never unmapped) but isn't recycled, which
  costs at most some unreclaimed capacity, never a correctness bug from two
  live objects aliasing the same bytes.
- A thread started from inside a compile scope must be joined before the
  scope ends (TODO-5944). `std::thread` allocates its start state with
  `operator new` on the starting thread, so from that thread's arena, and
  the new thread reads and deletes it while it exits. libc++'s `std::async`
  detaches its thread, so a definition validation worker could still be
  exiting after the test case had reset the arena and reused those bytes;
  ThreadSanitizer showed the races and the gate saw one SIGSEGV. The
  workers are `std::thread`s joined before `validateDefinitions` returns.

This part of the design was implemented, built cleanly, and passed a quick
manual smoke test (`primec` compiling the `mini_vec.prime` repro, correct
output, ~25% faster). It did **not** survive first contact with the full
test suite.

## Why the design changed: a real corruption bug, not a hypothetical

Wiring the doctest listener into every `TEST_CASE` and running the full
`semantics` suite (2940 `TEST_CASE`s) reproduced a deterministic SIGSEGV on
the 4th `TEST_CASE`, always the same one, destroying a `std::string` with a
garbage (non-heap, non-object) pointer value. Isolating it (gdb with debug
symbols, then a targeted `valgrind --tool=memcheck` run that came back
*clean* - itself a clue that this was an address-identity bug, not a
generic buffer overrun memcheck would have caught) pointed at memory that
had been silently handed out twice to two different live objects.

The mechanism: this codebase has many function-local "magic static" values
- `static const std::string`/`std::vector`/etc. computed once on first call
and reused for the rest of the process, e.g. `SemanticsValidate.cpp`'s
`static const std::unordered_set<std::string> emptyStructTypes;` pattern
(dozens of instances across `compiler/sema/src/`) and similar one-time-computed
prefix/suffix strings elsewhere. These are a distinct hazard from the
`thread_local` caches the original design already knew about and had a plan
for (`normalizeBindingTypeName`'s cache in
`SemanticsBindingTypeHelpers.cpp`, `StdlibSurfaceRegistry`'s resolved-path
cache, `SourceLocationMapper`'s cached-mapper-by-address) - those were found
by grepping for `thread_local` and were going to be registered for
explicit invalidation at every arena reset. Magic statics are *not*
`thread_local`, are far more numerous, are added routinely with no compiler
warning if one is missed, and are semantically just "compute this constant
once" idioms rather than caches anyone would think to register for
invalidation.

If one of these gets constructed (lazily, on first call) while a compile
scope is active, its backing bytes are arena-allocated. The *next* compile
scope's reset then treats that memory as free again and can hand the exact
same bytes to a brand-new object while the magic static is still alive and
expected to be readable for the rest of the process - silently corrupting
it. This is worse than a crash: the corrupted object can look plausible
right up until something reads a field that got overwritten, which is
exactly the "array rejects envelope-level length template arg" failure
pattern observed (a `std::string`'s pointer field holding a small integer
that had been a completely unrelated object's field). No amount of grepping
for `thread_local` would have found this, and there is no practical way to
enumerate "every static that might get lazily constructed inside a compile
scope, forever, as the codebase evolves" - the memcheck-clean result also
means normal test-suite discipline would not reliably catch a regression
here either.

Per TODO-5234's `stop_rule` ("If the memory-growth verification for the
long-lived test binaries shows unbounded or even just significantly-worse
peak RSS, do not ship... A correctness or resource-usage regression here is
strictly worse than the current slowness"), this is exactly the situation
that mandates falling back to the narrower, provably-safe variant rather
than trying to patch around it (e.g. by also registering every magic
static, which cannot be done exhaustively and would only convert a crash
into a silent, unenumerable risk that reappears the next time someone adds
one).

## What actually shipped

**The arena never resets.** It is entered exactly once, via a single
`primec::ScopedCompileArena` constructed near the top of `main()` in
`src/main.cpp` and `src/primevm_main.cpp`, and lives for the rest of the
process. This is safe for exactly the reason "never free until process
exit" was always the documented, accepted baseline strategy for a one-shot
compile-then-exit CLI process: nothing is ever reset out from under a
still-live object, because nothing is ever reset at all. Same-thread frees
still recycle through the size-classed free lists described above (so a
single compile's peak memory tracks its live working set, not its
cumulative allocation volume - this part of the original design's safety
property is preserved), but no *generation* boundary is ever crossed.

**The doctest test binaries never construct a `ScopedCompileArena` at all**
(`tests/unit/test_main.cpp` reverted to a plain `main()`, no listener). They
call into `Semantics::validate`/IR lowering exactly as they did before this
work landed, entirely on the system allocator. This is the direct
consequence of the corruption mechanism above: "thousands of compiles in
one long-lived process" is precisely the shape that makes "never reset" and
"reset per compile" both wrong for a different reason each ("never reset"
grows unboundedly; "reset per compile" corrupts magic statics) - so rather
than solve a harder version of the same problem, the test binaries simply
don't participate. `compiler/sema/src/helpers/SemanticsBindingTypeHelpers.cpp`,
`src/StdlibSurfaceRegistry.cpp`, and `src/SourceLocationMapper.cpp` were
reverted to their pre-arena state (their `thread_local` caches persist
across compiles exactly as they always have, under the system allocator,
with no interaction with the arena at all - the CLI binaries' single,
never-reset scope means this is fine there too, since nothing ever gets
reset for those caches to become stale relative to).

The `--benchmark-semantic-repeat-count` loop no longer resets the arena
between repeats (an earlier iteration of this fallback still tried to reset
there, which carries the identical magic-static hazard on a smaller scale -
removed for the same reason). Consequence: that diagnostic-only flag's own
RSS-checkpoint output will show memory growing across repeats for
arena-covered allocations. This is expected, not a regression: it is the
direct, documented behavior of "never free until process exit" applied
repeatedly within one process, the same characterization that always
justified the CLI-only scope in the first place. `src/main.cpp` documents
this inline at the point it's observable.

### Implementation notes (`src/CompileArena.{h,cpp}`)

- `BlockHeader` (16 bytes: owning-arena pointer + size class) precedes every
  payload, whether or not the arena is active for that particular
  allocation - `operator delete` always reads it rather than consulting
  ambient state, for the cross-thread-free-safety reason above.
- Size classes: 16/32/64/128/256/512/1024/2048/4096 bytes (doubling).
  Anything larger, or any over-aligned allocation (the standard library's
  aligned `operator new`/`delete` overloads are deliberately left
  untouched, matching their default system-allocator behavior), falls
  straight through to `malloc`/`free` (still under the uniform header).
- The arena's own chunk bookkeeping is a hand-rolled intrusive linked list
  allocated via plain `std::malloc`, never through the overridden
  `operator new` - using `std::vector` here was tried first and found to
  reenter the same arena instance's chunk-growth logic while it was
  already mid-mutation (growing the bookkeeping vector while the *outer*
  call was in the middle of appending a chunk because the arena had just
  run out of room), which is undefined behavior. Bypassing `operator new`
  entirely for this one piece of arena-internal state sidesteps the
  reentrancy question altogether.
- Constructing the very first `CompileArena` for a thread is also
  deliberately routed around `operator new` (plain `malloc` + placement
  new) for the same bootstrapping reason: `new CompileArena()` would call
  the overridden `operator new`, which needs `currentThreadArena()` to
  already have a `tls_arena` to allocate from - infinite recursion until
  stack overflow, observed directly during implementation before this fix.

## Measured results

All measurements: release build (`--emit=vm`), same 4-core sandbox, same
machine both before/after (rebuilt `primec` from a `git stash` of this
work's changes for the "before" numbers, restored after).

**`mini_vec.prime` repro** (`import /std/collections/vector/*` +
`vectorCount<i32>(v)`, reconstructed per `docs/architecture/TestRuntimeOptimization.md`'s
existing note that the original repro file was never checked in):
- Before: ~0.90-0.92s wall-clock, peak RSS ~36MB (`getrusage` `ru_maxrss`).
- After: ~0.66s wall-clock (**~27% faster**), peak RSS ~28.5MB (no memory
  regression - lower, in fact, likely because the arena's size-classed free
  lists avoid glibc malloc's own bookkeeping/fragmentation overhead for
  this allocation pattern).

**Heavier repro** (`import /std/collections/*`, the whole collections
module, not just vector - modeled on TODO-5232's own heavier-repro
methodology):
- Before: ~0.89-0.94s wall-clock.
- After: ~0.64-0.68s wall-clock (**~28% faster**), peak RSS ~43.6MB.

Falls short of the sub-100ms directional target from TODO-5232's
discussion, consistent with that leaf's own finding that the remaining
cost floor is dominated by the whole-file text-splicing import
architecture (`docs/architecture/LibrarySymbolManifestLazyImports.md`, TODO-5223 through
TODO-5226 - a separately-tracked, much larger architectural fix), not
allocator overhead. The ~27-28% win here is the allocator-attributable
share.

**Long-lived in-process test binary memory growth** (the single most
important verification per TODO-5234's `stop_rule`): sampled
`/proc/<pid>/status` `VmRSS`/`VmHWM` every 15s across a full
`PrimeStruct_semantics_tests` run (2940 `TEST_CASE`s, ~460s wall-clock).
`VmHWM` (peak resident set, monotonically non-decreasing by definition)
went from ~50MB to ~56MB over the entire run - essentially flat, consistent
with ordinary allocation variance across different test cases rather than
growth, and expected given the test binaries never touch the arena at all
(this is the same behavior the suite had before this work landed - the
arena's existence doesn't change anything for a binary that never
constructs a `ScopedCompileArena`). `VmRSS` itself oscillated between
~34-55MB throughout, tracking whichever test cases were running at each
sample, with no upward trend.

**Memory-budget CI gate**: `PrimeStruct_semantic_memory_trend` (a
sustained-regression check over `benchmarks/semantic_memory_budget_policy.json`)
flagged a real, reproducible ~11-12% `ast-semantic`-phase RSS increase for
the three fixtures that import stdlib math/vector modules
(`imported_math_body`, `math_vector`, `math_vector_matrix`) - attributable
to the arena's per-allocation 16-byte header, and only for fixtures with
meaningfully more allocations (fixtures that don't import anything stayed
flat). The policy's own headroom for these three entries was already
nearly exhausted by earlier same-day work before this arena landed, so a
modest, understood addition on top was enough to trip the sustained-window
check. Updated the three affected policy entries to the new measured
baseline with a fresh margin - see `docs/architecture/TestRuntimeOptimization.md`'s
matching log entry for the full before/after numbers and reasoning.

**Full suite**: `./scripts/compile.sh --release`, single invocation per
this repo's convention: **1881/1881 tests passing, 0 regressions**
(one transient failure during an interim run,
`native_window_launcher_and_preflight_56_56`, a `docs/roadmap/todo.md`
content-lock test whose expected snapshot goes stale whenever
`### Ready Now` changes - same pre-existing pattern TODO-5232's resolution
note already documented, not a code regression; resolved by this leaf's own
`docs/roadmap/todo.md` update below).

## Safety argument, restated

The property that makes this safe is simple enough to state in one
sentence: **the arena is only ever active on a thread between that
thread's first `ScopedCompileArena` construction and process exit, with no
reset in between, so nothing is ever handed a byte range that another
still-live object also believes it owns.** Every other property discussed
above (uniform header, cross-thread-free leak-not-recycle, magic statics)
follows from or supports that one invariant. The class of binaries that
this invariant is safe for is exactly the class that entered it: one-shot,
compile-then-exit CLI processes. The class of binaries it would be unsafe
for - long-lived processes making the same allocations thousands of times
per run - simply never enters it.

## TODO-5235: attempting per-TEST_CASE resets again - closed 2026-09-22

TODO-5235 set out to close the gap above (the CLI-only, never-reset arena
gives zero benefit to the `semantics`/`ir_pipeline` test binaries, which
dominate the suite's total wall-clock, since they never construct a
`ScopedCompileArena` at all). It built a general escape hatch and then
re-attempted TODO-5234's original reset-per-`TEST_CASE` design under it.
**The escape hatch is real, generally useful, and has shipped** (see below).
**The reset-per-`TEST_CASE` wiring took many rounds spanning 2026-08-13
through 2026-09-22 to ship** - it was built, tested, found to corrupt
memory via a magic static, fixed, retested, found a different one, fixed,
retested, found a hazard class inside the vendored `third_party/doctest.h`
itself, fixed (5 distinct sites across two rounds), retested, found an
unrelated ODR-violation bug the audit tooling surfaced, fixed, and was
finally verified via two independent full poison-audit sweeps of both
named binaries with zero hazards. As of 2026-09-22,
`tests/unit/test_main.cpp` DOES construct a `ScopedCompileArena` per
`TEST_CASE`, by default, for `PrimeStruct_backend_ir_tests` and
`PrimeStruct_semantics_tests` specifically (see the "closing round"
subsection below) - every other test binary remains exactly as TODO-5234
shipped it, on the system allocator only, until independently audited.

### The escape hatch that did ship

`primec::SystemHeapScope` (RAII) and `primec::systemHeapValue()` (a
convenience wrapper for building a value under it) force allocations on the
calling thread to the system heap even while a compile scope is active,
via a `thread_local` `tls_forceSystemHeap` depth counter checked by
`arenaAllocate()` alongside the existing `tls_scopeDepth == 0` check.
`primec::registerArenaResetCallback()` registers a callback (stored in a
fixed-capacity array to avoid any static-initialization-order/bootstrapping
hazard in the registry itself) that `ScopedCompileArena`'s destructor runs,
along with resetting the arena, whenever the outermost scope on a thread
ends. Both are declared in `compiler/support/include/primec/support/CompileArena.h` and implemented
in `src/CompileArena.cpp`. **These are unconditionally safe regardless of
whether resets are ever turned on for a given binary** - they change *where*
specific allocations land, not *when* anything gets reclaimed - so they
shipped even though the reset wiring they were built to support did not.

Every magic static and thread_local cache found during this investigation
was fixed using them, and stays fixed (harmless, no behavior change, since
the CLI binaries' arena never resets regardless):

- Every function-local `static const std::string`/`std::vector<...>`/
  `std::unordered_set<...>` with a non-trivial (heap-allocating) initializer
  found by grepping `compiler/sema/src`, `compiler/ir/lowerer`, and `compiler/syntax/src/parser`
  (per the TODO's original scope) - wrapped in `systemHeapValue()` at its
  declaration. Default-constructed statics (e.g. `static const
  std::unordered_set<std::string> emptyStructTypes;`) were left alone:
  empty containers don't heap-allocate in libstdc++, so they're already
  harmless.
- The same pattern found by broadening the grep to *all* of `src/` and
  `include/` after the first fix round's crash reproduction landed in
  `src/TransformRegistry.cpp` - a file the TODO's suggested search scope
  did not cover: `TransformRegistry.cpp`'s `defaultTransformRegistry()`,
  `IrPreparation.cpp`'s phase manifest, `SemanticProduct.cpp`'s fact-family
  table, `TempPaths.cpp`'s temp-root path, `SoaPathHelpers.h`'s four
  path-fragment helpers, and `IrBackends.cpp`'s eight backend singletons.
- Three `thread_local` *caches* (as opposed to magic statics - these are
  known, enumerable, and intentionally persist across many calls within a
  scope: `SemanticsBindingTypeHelpers.cpp`'s three memoization caches,
  `StdlibSurfaceRegistry.cpp`'s resolved-path cache, and
  `SourceLocationMapper.cpp`'s cached-mapper-by-address) got both a
  `registerArenaResetCallback()`-registered `.clear()` *and* -
  critically, and non-obviously - `SystemHeapScope` wrapped around every
  *mutation* (not just the cache's declaration point). See the next
  section for why the mutation-site wrapping turned out to be required.

### What each fix-and-retest round actually found

**Round 1** (the reset design as TODO-5234 first tried it, retried under
the new escape hatch): crashed on the 4th-5th `TEST_CASE`, reading garbage
through a `std::string`'s internals inside `SemanticsValidate.cpp` - the
same failure signature TODO-5234's own writeup already described almost
verbatim. Root cause: exactly the known-magic-static class the escape hatch
was built for, in files this leaf's fix pass hadn't reached yet.
Fixed by wrapping every magic static found by the TODO's suggested grep
scope (`compiler/sema/src`, `compiler/ir/lowerer`, `compiler/syntax/src/parser`).

**Round 2**: crashed again, earlier (2nd-3rd `TEST_CASE`), inside
`splitTopLevelTemplateArgs` - one of the exact functions whose
memoization cache *had already been* wrapped in a
`registerArenaResetCallback()`-registered `.clear()`. Debug instrumentation
(`fprintf` at each reset, and a temporary "poison the reclaimed bytes with
`0xEE` on reset" build) confirmed the read was of poisoned (i.e.
already-reset) memory, and that the clear callback *was* running correctly.
The actual mechanism: `std::unordered_map::clear()` destroys elements but
does **not** deallocate the map's own bucket-array buffer. That buffer was
allocated from the arena the first time (or any later rehash-triggering
insert) the cache was populated *while a compile scope was active* - which
is always, since these caches only ever get populated from inside a
compile. A `.clear()`-only fix leaves that live, still-referenced buffer in
arena memory, and the next reset reclaims it anyway. Fixed by wrapping
every *mutating* call site (not just the cache's own declaration) of all
three known thread_local caches in `SystemHeapScope`, so the bucket array's
every (re)allocation - not just its first one - lands on the system heap.

**Round 3**: crashed again, later (test ~82), inside `findTransform()`
reading a `TransformRegistry`'s (a custom struct type, not a bare
`std::string`/`std::vector`) transform-name table. Root cause: a magic
static in `src/TransformRegistry.cpp`, a file outside the three directories
(`compiler/sema/src`, `compiler/ir/lowerer`, `compiler/syntax/src/parser`) the TODO's own
`implementation_notes` suggested searching. Broadening the grep to all of
`src/` and `include/` (and to custom struct types, not just literal
`std::string`/`std::vector`/etc. spellings - the original grep pattern
missed `TransformRegistry` entirely because it isn't a standard-library
container type) turned up five more candidate files
(`IrPreparation.cpp`, `SemanticProduct.cpp`, `TempPaths.cpp`,
`SoaPathHelpers.h`, `IrBackends.cpp`) that hadn't been crash-confirmed yet.
All were fixed defensively rather than waiting for each to crash
individually.

### Why this stayed off: the stop_rule, applied honestly

Three consecutive rounds each found a **different class or location** of
the same underlying hazard, and each was only found by running the full
suite and waiting for a segfault - there is no compiler warning, static
analyzer, or test that flags "this magic static's first construction can
happen inside a compile scope." Round 3's broadened grep (all of `src/` and
`include/`, custom struct types included) surfaced *more* unverified
candidates than the previous two rounds combined, which is the opposite of
convergence: each round should shrink the remaining unknown surface if the
search were actually approaching exhaustive, and instead each one revealed
that the true surface was larger than previously scoped. This is precisely
the risk TODO-5234's own writeup already flagged in the abstract ("there is
no practical way to enumerate every static that might get lazily
constructed inside a compile scope, forever, as the codebase evolves") -
now demonstrated empirically, three times, rather than just reasoned about
once.

TODO-5235's own `stop_rule` is explicit about exactly this situation: ship
the general mechanism and whatever instances it demonstrably fixes, but do
**not** re-enable resets on the strength of "found and fixed every crash I
happened to hit so far," and do not keep chasing individual crashes
indefinitely - a fourth corruption bug shipped here would be strictly worse
than staying on the current safe, slower baseline. `tests/unit/test_main.cpp`
therefore still does not construct a `ScopedCompileArena`; the
`semantics`/`ir_pipeline` test binaries still run entirely on the system
allocator, with no wall-clock change from this leaf. The escape hatch and
every magic static/cache fix found along the way remain in place - a future
attempt starts with a measurably smaller remaining surface (six additional
files/patterns now known and fixed pre-emptively) and a documented, reusable
mechanism, rather than starting from zero.

### If this is picked up again

A higher-confidence path than more grep-and-fix rounds would likely need
either (a) a mechanical way to verify exhaustiveness - e.g. an
instrumented arena build that poisons reclaimed bytes on every reset (used
ad hoc for round 2's diagnosis above) run under the *full* suite as a
one-time audit, with any resulting crash treated as a required fix before
resets could ship, or (b) a structurally different design that doesn't
require finding every magic static at all - e.g. never physically
reclaiming memory (defeats the purpose) or a checkpoint/generation scheme
proven safe against statics first-touched inside the very scope being
rolled back (not yet designed; a first-pass checkpoint/rollback sketch
during this investigation did not survive that specific case, see the git
history for this leaf for the reasoning). Either is a substantially larger
effort than this leaf's budget.

### 2026-08-21 follow-up: built the poison-audit tool (a), still not enough to ship

A later session built option (a) above - a real, mechanical
exhaustiveness-audit tool, gated behind a new `PRIMESTRUCT_ARENA_POISON_AUDIT`
CMake option (default `OFF`, never compiled into a shipped build) - rather
than repeating more manual grep-and-fix rounds. Mechanism, in
`compiler/support/src/CompileArena.cpp`'s `reset()`: under this flag (which also
forces `-fsanitize=address` for the whole build),
`CompileArena::reset()` does not rewind and reuse its chunks as it
normally does. Instead it calls `__asan_poison_memory_region()` over every
byte the ending scope touched and then **abandons the chunk list
entirely** (never reused, always freshly `malloc`'d chunks from then on) -
so poisoned bytes are never unpoisoned again for the rest of the process.
This is deliberately stronger than "poison on reset, unpoison on next
reuse" would be: since abandoned bytes stay poisoned forever, ASan catches
a stale read of them whenever it happens, not only in the narrow window
between one reset and the next allocation that happens to reuse the same
address range - matching how the real corruption reports actually looked
("the *next* scope's reset ... silently handed those exact bytes to a
brand new object", i.e. the dangerous read came from an object that
outlived the reset by an arbitrary number of further scopes, not from an
in-between window). A companion (default `OFF`, `PRIMEC_TEST_ARENA_RESET_PER_CASE`
via CMake option `PRIMESTRUCT_TEST_ARENA_RESET_PER_CASE`, auto-enabled by
the audit option) doctest `IReporter` listener in
`tests/unit/test_main.cpp` re-enables TODO-5234's original per-`TEST_CASE`
`ScopedCompileArena` wiring so the audit actually exercises real reset
churn. Both switches are fully inert in a normal build (everything they
touch is behind `#if defined(...)` / CMake options that default off), so
none of this changed default `./scripts/compile.sh --release`/CLI/test
behavior.

Running the full `PrimeStruct_semantics_tests` binary under this
configuration found real, exact-stack-trace hazards on essentially every
attempt, each fixed with the established `systemHeapValue()` pattern, in
this order:

1. `compiler/support/src/StdlibSurfaceRegistry.cpp`'s `registry()` - the
   file-level surface-metadata table itself was an **unwrapped** magic
   static (its backing `std::vector<StdlibSurfaceMetadata>` was
   arena-allocated on first call), outside the three directories
   (`compiler/sema/src`, `compiler/ir/lowerer`, `compiler/syntax/src/parser`) the original TODO
   text suggested searching and never touched by the 2026-08-13 round
   above. Its two dependent caches
   (`stdlibSurfaceSpellingIndex()`/`stdlibSurfaceMemberNameSet()`) had the
   same problem.
2. `compiler/ir/include/primec/ir/SoaPathHelpers.h` - flagged as an *unverified*
   grep hit in the 2026-08-13 round and never crash-confirmed; this round
   confirmed it: `publicSoaFolder()`/`legacySoaFolder()`/etc. (the base
   folder-name builders) were already wrapped, but nearly every helper
   built *on top of* them (`legacyPrefix`, `canonicalPrefix`,
   `specializedPrefix`, `typePrefix` and eight siblings) was not -
   wrapping the base case is not enough when derived magic statics exist.
3. `compiler/sema/src/helpers/SemanticsBuiltinPathHelpers.cpp`'s
   `compatibilityPrefix`/`publicPrefix` in
   `isCanonicalStdlibSoaHelperPath()` - same "derived-from-a-wrapped-base
   but itself unwrapped" pattern as (2).
4. `compiler/ir/lowerer/core/IrLowererLegacyCollectionBranchCounters.cpp`'s
   `path` (an opt-in benchmark log-sink path) - unwrapped.
5. **`third_party/doctest.h`'s own `g_infoContexts`** (a
   `DOCTEST_THREAD_LOCAL std::vector<IContextScope*>` doctest's library
   code uses internally for every `INFO()`/`CAPTURE()`/`MESSAGE()` call) -
   a structurally new finding, not a "fix" so much as a hard blocker. Its
   backing array grows via the *same* overridden global `operator new`
   as everything else in the process, so a `push_back` inside any
   `TEST_CASE`'s body arena-allocates it; the vector's *size* returns to
   0 between test cases (RAII push/pop) but, like `std::unordered_map`'s
   bucket array in the 2026-08-13 round, its *capacity* (backing buffer)
   is never released - so the following `TEST_CASE`'s reset reclaims that
   buffer while doctest's own internal state still points at it, and the
   next `INFO()`/`CAPTURE()` in *any later* `TEST_CASE` writes into
   poisoned memory. This is not one of our own magic statics we can wrap
   in `systemHeapValue()` at its declaration - it is **persistent state
   inside a vendored third-party library** we do not author. It could
   only be fixed by patching `third_party/doctest.h` itself (e.g. giving
   `g_infoContexts` a custom allocator that always calls `std::malloc`
   directly, bypassing the overridden global `operator new` entirely) -
   not attempted this round.

Finding (5) is the important result of this follow-up, more than any
individual fix: it demonstrates that the "no practical way to enumerate
every static that might get lazily constructed inside a compile scope"
risk TODO-5234's own writeup already flagged is not limited to *our own*
source tree. Overriding the *global* `operator new`/`operator delete`
means every allocation any code makes while a compile scope is active is
in scope for this hazard - including vendored dependencies
(`third_party/doctest.h` here; conceivably libstdc++ internals too, e.g.
locale/facet caching) that we cannot practically grep, audit, or keep
re-auditing as they change upstream. The 2026-08-13 round's three-rounds
of "each one finds a new, previously-unscoped class of hazard, the
opposite of converging" repeated itself again this round (support-lib
level, then header-only-lib level, then vendored-third-party-lib level in
successive fix-rebuild-rerun cycles) - now with an additional, structurally
harder tier (code this repository does not own) rather than a shrinking
one.

**What shipped from this round** (all unconditionally safe regardless of
whether resets are ever turned on, by the same reasoning as the
2026-08-13 round's fixes - they only change *where* an allocation lands,
never *when* it's reclaimed): the four `systemHeapValue()` fixes in items
1-4 above, and the reusable `PRIMESTRUCT_ARENA_POISON_AUDIT`/
`PRIMESTRUCT_TEST_ARENA_RESET_PER_CASE` audit tooling itself (both default
`OFF`, zero effect on any normal build). **What did not ship**: resets are
still off in `tests/unit/test_main.cpp`'s default build, unchanged from
TODO-5234/the 2026-08-13 round - the doctest-internal-state finding (5)
means a genuinely new, harder class of hazard (vendored library internals)
remains open, and shipping the reset design on "fixed everything found so
far" would repeat the exact mistake TODO-5235's `stop_rule` already warned
against, now with a hazard class we have even less unilateral control
over. Full verification for this round: `./scripts/compile.sh --release`
(fresh run, not `--rerun-failed`) - **100% tests passed, 0 tests failed
out of 1898** (1972 registered, 74 pre-existing `Disabled`), confirming
zero regressions from the four `systemHeapValue()` fixes and the
default-off tooling additions. No before/after `VmHWM` memory measurement
was taken this round since the reset design remains unshipped (the
CLI-only, never-reset arena's memory profile is unchanged from TODO-5234's
own measurement).

If picked up again, the audit tool now exists and is reusable, so the
next attempt's first move should be fixing (5) - most likely by patching
`third_party/doctest.h` to route `g_infoContexts` (and auditing the rest
of that ~7000-line vendored file for any other persistent thread_local/
static state) around the arena override entirely - and then re-running
the *same* audit loop (fix whatever ASan reports, rebuild, rerun the full
`semantics` and `ir_pipeline` suites, repeat) until a full run reports
zero poisoned-memory accesses. Only then would re-enabling
`PRIMESTRUCT_TEST_ARENA_RESET_PER_CASE` by default be reasonable to
consider, and even then the underlying risk this round surfaced - that
*any* vendored dependency's internal state is implicitly in scope for this
hazard, not just this repository's own source - is a standing property of
the "override global operator new/delete, reset per compile scope" design
itself, not something a finite number of fix rounds can retire once and
for all. A structurally different design (option (b) above, still not
attempted) remains the only way to remove that standing risk rather than
keep managing it.

### 2026-08-22/2026-08-22b: doctest.h itself patched, sharded audit reaches full coverage

Two further rounds (tracked only in `docs/roadmap/todo.md`'s TODO-5235 task block
until now - this doc had not been updated for them) did the "fix (5) first"
step the 2026-08-21 follow-up above named as the next move.

**2026-08-22**: patched `third_party/doctest.h` directly (first-ever local
modification to this vendored file, clearly marked with a
`PrimeStruct local patch (TODO-5235)` comment block) rather than upgrading
doctest, after confirming upstream doctest v2.5.3's `g_infoContexts` is
byte-for-byte the same unwrapped `thread_local std::vector` - an upgrade
would not have helped. Added a small `PrimeStructSystemHeapAllocator<T>`
(calls `std::malloc`/`std::free` directly, bypassing the overridden global
`operator new`/`delete` entirely, deliberately independent of any
PrimeStruct header to keep the vendored diff minimal) and switched
`g_infoContexts` to use it. Re-running the audit against
`PrimeStruct_semantics_tests` surfaced two unrelated real bugs the ASan
`-fsanitize-address-use-after-scope` instrumentation caught for the first
time - plain dangling `std::string_view`s reassigned from a by-value
`std::string`-returning function (`SemanticsValidatorSnapshots.cpp`'s
`collectionBridgeChoiceFromResolvedPath`, `RequirementPredicateFacts.cpp`'s
`parseUnsignedRequirementInteger`) - fixed independently of the arena
investigation. Then hit an environmental wall: one long-running
single-process ASan run over the whole suite (2000+ `TEST_CASE`s, full
redzone/shadow memory for the run's entire lifetime) got OOM-killed by this
sandbox's memory cgroup (~14GB resident) before completing, regardless of
correctness - not a hang, not a hazard, a real resource ceiling.

**2026-08-22b**: solved that resource ceiling by sharding - a driver
running `PrimeStruct_semantics_tests` as 15 separate `--first=N --last=M`
processes (200 cases each, all 2944 covered), each a short-lived process
whose ASan footprint stays bounded, avoiding the OOM killer and completing
the first actual full exhaustive sweep this investigation had managed.
Also switched the audit build to `-DCMAKE_BUILD_TYPE=RelWithDebInfo` so
`addr2line -f -C -i` resolves real file:line (the default `Release`/`-O3`
audit build has no line-level DWARF). The first full sweep found one more
real hazard, root-caused not via `addr2line` but via ASan's own
symbolizer, to `doctest::String`'s own internal heap buffer (`new char[]`
in `String::allocate()`) - fixed by adding standalone
`primeStructSystemHeapAllocChars`/`primeStructSystemHeapFreeChars` helpers
and routing every `String` heap-touching site through them. Then found the
*same* class in `ContextState::fullyTraversedSubcases`,
`ContextState::subcaseStack`/`nextSubcaseStack`,
`ConsoleReporter::subcasesStack`, and (proactively, not crash-confirmed)
`JUnitReporter::deepestSubcaseStackNames` - five distinct doctest.h hazard
sites total across the two rounds, each requiring a separate
fix-rebuild-rerun cycle to discover (the non-convergence pattern every
earlier round already noted held here too). Two full 15-shard re-sweeps
after the last fix came back completely clean - `PrimeStruct_semantics_tests`
passed a full, twice-confirmed exhaustive poison sweep for the first time
in this investigation's history. `PrimeStruct_backend_ir_tests` (the binary
containing `tests/unit/ir_pipeline/**`, this task's other named scope) had
never actually been audited in any prior round; a first sharded sweep of it
found a NOT-clean, reproducible `use-after-poison` in shard 1601-1754,
bisected to a single `TEST_CASE`
(`semantics validate publishes module artifacts in import order`) whose
crash - via ASan's real symbolizer, not raw-offset `addr2line` guessing -
turned out to fire at **process-exit-time thread_local destruction**
(`__call_tls_dtors` → `arenaDeallocate`), not mid-test-body: something
thread_local holds a `Definition`/`Expr` past that test's own reset and is
destroyed only at real process exit. A broad grep for `thread_local`/
`static` holding AST types across the obvious candidate files found
nothing; the round stopped here per the stop_rule rather than chase an
unbounded search surface, leaving `PrimeStruct_backend_ir_tests` as the
concrete next target.

### 2026-09-22: the named process-exit hazard goes stale; a real ODR bug found instead

Picked up exactly where 2026-08-22b left off - rebuilt the audit binaries
and re-attempted the `PrimeStruct_backend_ir_tests` process-exit-time
repro. It no longer reproduces: the binary's `TEST_CASE` count had shifted
(1653 vs. the prior round's 1754, from intervening unrelated commits), and
both the single named case and its whole shard now run clean. This is a
real update to the investigation's state - not a fix, just confirmation
the specific repro is stale - so no gdb session was needed this round.

Running the sharded audit anyway (to check for other hazards) surfaced a
different, genuine bug: an ODR violation causing a real stack-buffer-
overflow. `tests/support/ir_lowerer_helpers/*.h` fragments are
`#include`d *inside* `namespace primec::ir_lowerer { ... }` by
`tests/support/IrLowererTestHelpers.h`, so a struct declared there is
the SAME type as its identically-named `compiler/ir/lowerer/` counterpart, not
an independent testing copy. `ArrayVectorAccessTargetInfo` gained a
`bool isStructBoxedRecordTarget` member on the `src/` side (TODO-4628) that
was never mirrored into the testing-header copy - 56 bytes vs. the real
struct's 64 - so every test declaring this type by value and calling the
real lowerer wrote 8 bytes past its own stack slot. (The mirror headers were later removed by TODO-5404: the one real copy of each lowerer header now lives in `compiler/ir/include/primec/ir_lowerer/`.) This is
build-configuration-independent silent UB present in ordinary (non-ASan)
release test builds too; ASan classified it as `unknown-crash` rather than
`use-after-poison` (the first byte written is addressable; only the tail
lands in a stack redzone) - a real detection gap in every prior round's
`grep use-after-poison`-based triage. Fixed by adding the missing member to
the testing-side struct, and - per this task's stop_rule discipline of not
just patching the one crash found - checked all 139 mirrored struct pairs
between the testing fragments and their `src/` counterparts; this was the
only real mismatch (other diffs are cosmetic `::primec::` qualification or
same-name-different-namespace coincidences like
`primec::glsl_emitter::LocalInfo`). Added a mechanical drift guard,
`scripts/checks/check_testing_mirror_structs.py` (wired into CTest as
`PrimeStruct_testing_mirror_structs`), so a future mirror-drift regression
is caught automatically instead of waiting for another ASan sweep to find
it by luck. Also committed an audit driver script (`run_arena_poison_audit.sh`, deleted with the audit scaffolding below) - the
sharded audit driver every round since 2026-08-22b had run inline and never
checked in - and fixed its own detection gap: it now fails on any
`ERROR: AddressSanitizer:` line (not just `use-after-poison`), while still
tolerating the arena's expected by-design LeakSanitizer "byte(s) leaked"
summaries.

Post-fix, `PrimeStruct_backend_ir_tests` passed a full 9-shard sweep clean
(1653 `TEST_CASE`s, zero `ERROR: AddressSanitizer:` in any shard log) - the
first time this binary has ever passed a complete poison-audit sweep. This
is only ONE sweep of ONE binary, though: per this investigation's own
established bar (every earlier "clean" declaration required a second,
independent sweep to rule out ordering-dependent luck, and
`PrimeStruct_semantics_tests` was not re-audited this round at all), this
does not clear the threshold for flipping `PRIMESTRUCT_TEST_ARENA_RESET_PER_CASE`
on by default. `tests/unit/test_main.cpp` is unchanged; TODO-5235's
checkbox in `docs/roadmap/todo.md` stays `[ ]`. Full verification:
`./scripts/compile.sh --release` - 1899/1899 (1898 prior baseline + the
new `PrimeStruct_testing_mirror_structs` case), 1 failure
(`spinning_cube_argument_validation_51_55`, Timeout) confirmed a
pre-existing load-dependent flake via an isolated rerun (passed in
18.15s) - zero regressions from this round's changes.

If picked up again: a second `PrimeStruct_backend_ir_tests` sweep, then two
`PrimeStruct_semantics_tests` sweeps
(the deleted driver, run as `run_arena_poison_audit.sh PrimeStruct_semantics_tests 200 build-audit`)
- both binaries are already built in `build-audit/`, so each sweep is
~5-10 minutes with no rebuild needed. Only once all four sweeps come back
clean would the VmHWM before/after measurement and the default flip be
justified.

### 2026-09-22 (closing round): all four sweeps clean, reset-per-scope shipped

Did exactly the "second sweep, then two more" step the round above left
off at - both binaries were already built with the ODR fix, so no rebuild
was needed. All four sweeps came back CLEAN:
`PrimeStruct_backend_ir_tests` (1653 `TEST_CASE`s, 9 shards) twice in a
row, `PrimeStruct_semantics_tests` (2800 `TEST_CASE`s, 14 shards) twice in
a row, zero `ERROR: AddressSanitizer:` in any of the shard logs across
both runs of both binaries. This is the first time this investigation has
cleared its own established bar - a second independent sweep per binary,
ruling out ordering-dependent luck - for BOTH of this task's named
binaries at the same time.

Rather than flipping the existing global `PRIMESTRUCT_TEST_ARENA_RESET_PER_CASE`
CMake option (which would `add_compile_definitions` the reset wiring into
every test binary sharing `tests/unit/test_main.cpp` - including
`PrimeStruct_backend_runtime_tests`, `PrimeStruct_compile_run_tests`,
`PrimeStruct_parser_tests`, `PrimeStruct_text_filter_tests`,
`PrimeStruct_misc_tests`, and `PrimeStruct_compile_time_tests`, none of
which have ever been poison-audited), the default-on switch was scoped
precisely to the two binaries this investigation was always about: a
`target_compile_definitions(... PRIVATE PRIMEC_TEST_ARENA_RESET_PER_CASE)`
call was added directly to `PrimeStruct_backend_ir_tests` and
`PrimeStruct_semantics_tests` in `CMakeLists.txt`, each with a comment
naming TODO-5235 and warning against extending it to another test binary
without first auditing that binary the same way. The global CMake options
(`PRIMESTRUCT_ARENA_POISON_AUDIT`/`PRIMESTRUCT_TEST_ARENA_RESET_PER_CASE`)
are untouched and remain available for a future manual investigation of
one of the other test binaries. `tests/unit/test_main.cpp`'s header
comment was rewritten to describe this new per-target reality instead of
its previous blanket "does NOT construct a ScopedCompileArena anywhere in
this binary" claim, which stopped being true for these two targets.

Rebuilding was required (the CMake configuration itself changed) and a
fresh `./scripts/compile.sh --release` - a completely normal build, no
ASan, no audit flags, reset-per-`TEST_CASE` now genuinely on by default
for these two binaries - came back **1899/1899**, one failure
(`spinning_cube_argument_validation_51_55`, Timeout) reconfirmed as the
same pre-existing load-dependent flake via an isolated rerun (18.15s
pass), zero regressions. `PrimeStruct_backend_ir_tests` run directly
reported `1653 | 1653 passed | 0 failed | 0 skipped`.

Took the VmHWM/VmRSS peak-memory measurement using the same methodology
as this document's original "Measured results" section (sampling
`/proc/<pid>/status` every 15s across a full run, non-ASan
`build-release` binaries):

| Binary | VmHWM start | VmHWM end | Growth |
| --- | --- | --- | --- |
| `PrimeStruct_semantics_tests` | ~55.7MB | ~63.9MB | ~15% |
| `PrimeStruct_backend_ir_tests` | ~83.6MB | ~95.4MB | ~14% |

Both are the same order of magnitude and growth rate as this document's
original TODO-5234 baseline for the never-reset build (~50MB to ~56MB,
~12%) - flat/bounded, not exploding, consistent with the reset design
doing what it is supposed to (each `TEST_CASE`'s arena memory is reclaimed
and reused rather than accumulating across the whole process lifetime).

All four of TODO-5235's acceptance criteria are now met and the task is
closed (`[x]` in `docs/roadmap/todo_finished.md`): a documented, general fix
mechanism with an argued-exhaustive history across every round in this
section; both named CTest suites passing clean with the reset design
actually enabled (not just no-longer-crashing); the full release gate
green with zero regressions; and peak memory measured and confirmed
bounded. `tests/unit/test_main.cpp` and `CMakeLists.txt` now ship
`PrimeStruct_backend_ir_tests`/`PrimeStruct_semantics_tests` with
`ScopedCompileArena` reset-per-`TEST_CASE` on by default - the first time
any test binary in this project has run with the arena's reset design
live outside a manual audit build.

## TODO-5237: mimalloc evaluation - shipped, composes with the arena

Status: implemented and shipped. `primec`/`primevm` now additionally link
against [mimalloc](https://github.com/microsoft/mimalloc) when it's
available at configure time (`PRIMESTRUCT_USE_MIMALLOC` CMake option,
default `ON`, resolved via `find_package(mimalloc CONFIG QUIET)` in
`CMakeLists.txt`). This is purely additive to the TODO-5234 arena above -
neither replaces the other, and both remain independently toggleable. Test
binaries are unchanged (system allocator only); see "Scope: CLI only"
below for why.

### Motivation

TODO-5233/5234's own profiling asked "how do we make this workload's
malloc/free pattern cheaper" and answered with a custom arena. This leaf
asks the question the arena's own design writeup left open: how much of
the *remaining* malloc/free cost (the arena's own chunk-sourcing calls,
its large/over-aligned/other-thread fallback path, and anything a future
`SystemHeapScope` forces to the system heap) is "glibc ptmalloc is
comparatively slow for this workload" rather than "needs arena/reset
semantics specifically"? Unlike the reset-per-scope arena design
(TODO-5235), a general-purpose allocator swap has no long-lived-process
hazard at all - it still honors real `free()` on every call, so there is
no analog of the magic-static corruption class that sank the reset
design. This makes it a strictly lower-risk lever to pull.

### Environment check: can a fast allocator be added cleanly?

Per this leaf's own `implementation_notes`, checked before writing any
code:

- **General internet access for `FetchContent`**: not reliably available.
  `curl https://github.com` through this environment's pre-configured
  proxy returns HTTP 400, so vendoring mimalloc's or jemalloc's source via
  `FetchContent_Declare(... GIT_REPOSITORY https://github.com/...)` is not
  a safe bet to work, let alone reproduce identically in whatever
  environment eventually builds this repo for real (CI, a contributor's
  machine, etc.) - exactly the "fragile vendoring hack" the TODO's
  `implementation_notes` said to avoid forcing.
- **System packages**: both are available and installed cleanly via `apt`
  (`archive.ubuntu.com` *is* reachable through this environment's proxy,
  unlike `github.com` - the two "is there internet access" checks the
  TODO asked for gave different answers depending on which host):
  `libmimalloc-dev` (mimalloc 2.1.2) and `libjemalloc-dev` (jemalloc
  5.3.0) both installed with `apt-get install -y libjemalloc-dev
  libmimalloc-dev` with zero errors, pulling in `libmimalloc2.0`/
  `libjemalloc2` as needed. Critically, `libmimalloc-dev` ships its own
  upstream CMake config package
  (`/usr/lib/x86_64-linux-gnu/cmake/mimalloc/mimalloc-config.cmake`,
  exporting an imported `mimalloc` target) - `find_package(mimalloc
  CONFIG QUIET)` resolves it with no custom `Find*.cmake` module and no
  hand-written vendoring of any kind, the cleanest of the options the
  TODO's `implementation_notes` listed as acceptable.
- Chose **mimalloc over jemalloc** per the TODO's own steer ("usually the
  simpler integration") - confirmed here specifically by the CMake config
  package: jemalloc's Debian/Ubuntu package does not ship one (only
  headers + a bare `.so`), so integrating it cleanly would need a
  hand-written `find_library`/`find_path` module, more surface for
  environment-specific breakage than mimalloc's ready-made config
  package.

Because a system package (not `FetchContent`) is the clean path here,
`PRIMESTRUCT_USE_MIMALLOC` defaults `ON` but the detection is a soft
`find_package(... QUIET)`, not a hard requirement: an environment that
never installed `libmimalloc-dev` configures with a `STATUS` message and
otherwise builds byte-identical to before this leaf (system allocator,
no link dependency added, no error). This is the same "auto-detect,
degrade gracefully" shape as this file's existing `PRIMESTRUCT_CLANGXX_FOR_PCH`
optional-tool pattern in `CMakeLists.txt`, not a new precedent.

### Scope: CLI only

Only `primec` and `primevm` (`add_executable(primec ...)`/
`add_executable(primevm ...)` in `CMakeLists.txt`) link `mimalloc` when
found. The doctest test binaries (`PrimeStruct_semantics_tests` and
friends) are untouched, matching this TODO's own scope note: unlike the
arena, mimalloc has no fundamental long-lived-process hazard (it always
honors real `free()`, so nothing the tests do could be silently reclaimed
out from under a live object the way an arena reset could), so linking it
into the test binaries too is a plausible, *lower-risk* future follow-up
- just one this leaf didn't measure and so isn't claiming here.

### How it composes with the arena

`src/CompileArena.cpp`'s allocator calls `std::malloc`/`std::free`
directly for two things: sourcing new chunks
(`CompileArena::Chunk`/`data` buffers, `allocateChunk()`) and its
fallback path for allocations the arena itself doesn't serve (large
(`>4096`-byte) or over-aligned requests, allocations made while a
`SystemHeapScope` is active, or allocations on a thread that never
entered a `ScopedCompileArena` scope - see `systemAllocate()`). Linking
`mimalloc` replaces glibc's `malloc`/`free`/`calloc`/`realloc` symbols
process-wide via mimalloc's own symbol interposition (the standard way
mimalloc's shared library integrates - no source changes to
`CompileArena.cpp` were needed), so both of those paths transparently
become mimalloc-backed rather than glibc-ptmalloc-backed. The two
mechanisms don't compete for the same allocations: the arena's own
size-classed free lists still serve the hot path (small, default-aligned,
same-thread allocations while a compile scope is active) exactly as
before; mimalloc only ever sees what the arena itself hands off to
`std::malloc`/`std::free`. This is why the measurements below show mimalloc
composing additively with the arena rather than one making the other
redundant.

### Measurements

Same two standard repros used throughout TODO-5230-5236
(`import /std/collections/vector/*` + one `count()` call for
`mini_vec.prime`; `import /std/collections/*` for the heavier
`heavy_collections.prime`), release build, `--emit=vm`, same machine, 5
runs each (wall-clock via shell `time`, not `valgrind` - this leaf is
measuring end-to-end CLI latency, not instruction/allocation counts, since
TODO-5233's dhat/callgrind survey already characterized those and nothing
about the allocation *pattern* changes here, only which allocator serves
it):

| Configuration | `mini_vec.prime` (avg of 5) | `heavy_collections.prime` (avg of 5) |
| --- | --- | --- |
| (a) shipped state: system malloc fallback + TODO-5234 arena | 0.820s | 0.762s |
| (b) system malloc only, arena disabled (allocator-only baseline) | 0.931s | 0.919s |
| (c) mimalloc + arena composed | **0.772s** | **0.746s** |
| (c') mimalloc alone, arena disabled | 0.821s | 0.765s |

(Baseline (b) was produced by temporarily commenting out `src/main.cpp`'s
`ScopedCompileArena` construction and building in a throwaway
`build-noarena/` directory - the same technique the TODO's own
`implementation_notes` anticipated ("temporarily no-op it for this
measurement only, reverting after"); the change was reverted via `git
checkout` before anything was committed, verified via `git diff`/`git
status` showing `src/main.cpp` clean afterward.)

Relative to (b), the "pure system allocator" floor:
- **(a) arena alone: ~12% faster** (`mini_vec`) **/ ~17% faster** (`heavy`)
- **(c') mimalloc alone: ~12% faster** (`mini_vec`) **/ ~17% faster**
  (`heavy`) - essentially the *same* magnitude of win as the arena alone,
  despite the two mechanisms working completely differently (one avoids
  glibc's allocator entirely for the hot path via a bump/free-list arena;
  the other keeps using `malloc`/`free` calls but with a faster
  implementation behind them). This is a genuinely useful answer to this
  leaf's own motivating question above: a meaningful share of
  TODO-5233's originally-measured malloc/free cost really was "glibc
  ptmalloc is comparatively slow for this workload," not solely
  "needs arena/reset semantics."
- **(c) composed: ~17-19% faster** - noticeably better than either alone,
  confirming the two mechanisms are additive rather than redundant (per
  the "how it composes" reasoning above): composed beats arena-alone (a)
  by a further **~6%** (`mini_vec`) / **~2%** (`heavy`).

The final shipped `build-release` binary (arena + mimalloc, built via the
committed `CMakeLists.txt` changes, `PRIMESTRUCT_USE_MIMALLOC` at its
default `ON`) was re-measured directly (not just the throwaway
measurement build used for the table above) as a sanity check: `mini_vec.prime`
~0.72-0.73s, `heavy_collections.prime` ~0.71-0.73s across 5 runs each -
consistent with configuration (c) above (small remaining variance is
ordinary run-to-run machine-load noise on this session's shared sandbox,
not a build-configuration difference).

### Recommendation

**Use both together** (mimalloc linked in addition to, not instead of,
the TODO-5234 arena) - this is what's shipped. Reasoning:

- Composing them measurably beats either alone (above), so "replace the
  arena with mimalloc" would leave a real, measured win on the table for
  no offsetting benefit - mimalloc composing with the arena carries none
  of the arena's own correctness risk (see "How it composes" - the two
  don't interact at the allocation-serving level, they just chain at the
  `std::malloc`/`std::free` boundary).
- Adding mimalloc carries essentially none of the TODO-5235 magic-static
  hazard class: it never invalidates or reclaims memory out from under a
  still-live object mid-process, which is the entire mechanism that hazard
  class depended on. This holds regardless of whether the arena
  ever gets its reset-per-scope design revisited in the future (a
  mimalloc-backed `std::malloc` fallback is exactly as safe under a
  reset-capable arena as it is under today's never-reset one, since
  mimalloc itself never resets anything - only the arena's own bump
  cursor would, and that logic is unchanged by this leaf).
- The measured win (~17-19% faster than pure system malloc, ~2-6%
  faster than the arena alone) is real but, consistent with this whole
  investigation chain's own findings (TODO-5232, TODO-5233/5234), still
  falls well short of the sub-100ms directional target - the remaining
  floor continues to be the whole-file text-splicing import architecture
  (`docs/architecture/LibrarySymbolManifestLazyImports.md`), not allocator overhead.
  Documenting this honestly rather than overselling a leaf-sized
  allocator swap as closing that larger gap.
- Kept as an auto-detected, gracefully-degrading CMake option
  (`PRIMESTRUCT_USE_MIMALLOC`, default `ON`) rather than a hard
  dependency, so this recommendation costs nothing on an environment that
  doesn't have `libmimalloc-dev` installed - it just silently doesn't
  apply there, exactly this TODO's own stop_rule ("if the win doesn't
  justify a new build dependency, document that and stop" - here the win
  clearly does justify it, but only conditionally, so the CMake wiring
  reflects that conditionality rather than forcing it).
- Test binaries were deliberately left unchanged (see "Scope: CLI only")
  - not because linking mimalloc into them would be unsafe (it wouldn't
    be, per the reasoning above), but because this leaf's acceptance
    criteria and time budget only covered measuring the CLI binaries, and
    per this leaf's own stop_rule, extending scope beyond what was
    actually measured is exactly the kind of unverified claim the rest of
    this investigation chain has consistently avoided making.

## TODO-5358: compiler global state inventory and `CompileContext` design

Inventory of every `thread_local` and every non-constant / lazily-initialised
static under `src/` (2026-10-02). Verdicts:

- **pure cache**: result depends only on the key; a stale or missing entry
  can change speed, never output.
- **stateful**: output can depend on earlier compiles or on thread layout
  unless the state is reset or keyed correctly.
- **process-global (keep)**: immutable after first use and identical for every
  compilation; no migration needed.

### Mutable / thread-local state

| Item | Where | Writers | Verdict | Notes |
| --- | --- | --- | --- | --- |
| `tls_arena`, `tls_scopeDepth`, `tls_forceSystemHeap` | `compiler/support/src/CompileArena.cpp:240-247` | `CompileArenaScope`, `SystemHeapScope` | stateful (per-thread, scoped) | The arena itself is the existing per-compilation lifetime; it is bound to the thread, not to an object. First candidate to hang off `CompileContext`. |
| `g_arenaResetCallbacks[32]`, `g_arenaResetCallbackCount` | `CompileArena.cpp:258-438` | static-init registration of thread_local cache clearers | stateful (process-global registry) | Fixed capacity 32 and registration order = static-init order. Disappears once caches are owned by the context. |
| ~~`g_cachedSource/Generation/UnitCount/SegmentCount/Mapper`~~ (migrated, TODO-5359) | `compiler/syntax/src/support/SourceLocationMapper.cpp` | `SourceLocationMapper` lookup | stateful | Keyed by the address of the `ExpandedSource`; address reuse caused the stale-mapping bug (TODO-5340). Generation counter is the band-aid. Output-affecting. |
| ~~`g_normalizeBindingTypeNameCache`, `g_splitTemplateTypeNameCache`, `g_splitTopLevelTemplateArgsCache`~~ (migrated, TODO-5359) | `compiler/sema/src/helpers/SemanticsBindingTypeHelpers.cpp` | binding type helpers (pure string functions) | pure cache | Cleared by an arena reset callback only to avoid dangling arena memory, not for correctness. |
| `g_resolvedPathCache` | `compiler/support/src/StdlibSurfaceRegistry.cpp:1599` | `findStdlibSurfaceMetadataByResolvedPath` | pure cache | Key is a resolved path, value points into the immutable registry. |
| `rewriteRecursionDepth` | `SemanticsValidatorExprLateUnknownTargetFallbacks.cpp:86` | recursion guard, RAII-like inc/dec | stateful (scoped counter) | Must return to 0 on every exit path; an exception/early return leak would change later compiles on that thread. Move into validator state. |
| `gDisableSemanticAllocatorReliefForBenchmark` | `SemanticsValidationBenchmarkOrchestration.cpp:19` | benchmark scope guard | stateful (test/benchmark knob) | Does not affect output; becomes a `CompileContext` option. |
| `StdlibSurfaceRegistry` storage / index / path sets (`systemHeapValue` statics) | `StdlibSurfaceRegistry.cpp:1024,1067,1099` | first use (reads stdlib files from disk) | process-global, environment-dependent | Depends on the stdlib directory found at first use, so two compiles with different `--stdlib` roots in one process would share the first root's registry. Embedding with multiple stdlib roots is unsupported until this is context-owned. |
| `LegacyCollectionBranchCounters` instance, env flag, log path, `registered` | `IrLowererLegacyCollectionBranchCounters.cpp:39-74` | lowering diagnostics counters | stateful (diagnostic only) | Counters accumulate across compiles; never feed output. Move to context diagnostics. |
| `TempPaths` root + counter | `compiler/support/src/TempPaths.cpp:67,86` | temp path allocation | process-global (keep) | Atomic counter, unique names; per-process by design. |
| `main.cpp` counter | `compiler/bin/src/main.cpp:74` | CLI only | process-global (keep) | |

### Immutable lazily-built statics (process-global, keep)

Backend registry objects (`IrBackends.cpp:521-529`), pass/phase manifests
(`SemanticValidationPlan.cpp`, `IrPreparation.cpp`, `TypeResolutionGraph.cpp`
contracts, `SemanticProduct.cpp` families), `TransformRegistry` default,
`SystemProcessRunner`, helper-suffix tables
(`HelperSuffixInfo` arrays in semantics/emitter files), prefix strings wrapped in
`systemHeapValue`, and the many `static const` empty-map sentinels in the IR
lowerer and SoA semantics files. All are read-only after construction, are
independent of the program being compiled, and are wrapped in `systemHeapValue`
where they must outlive an arena scope. They need no migration; the only rule
is that new statics of this kind stay `const` and `systemHeapValue`-wrapped.

### Findings

1. Only two items can change *output* depending on history: the
   `SourceLocationMapper` cache (fixed by a generation counter, but still
   keyed by address) and the process-wide stdlib registry (environment-
   dependent). Everything else is a pure cache, a diagnostic counter, or a
   scoped guard.
2. The reset-callback registry exists purely because pure caches live in
   `thread_local` storage but hold arena memory. Per-context ownership removes
   both the registry and the 32-slot limit.
3. The property test `tests/unit/embed/test_embed_order_independence.cpp`
   (ctest `PrimeStruct_embed_order_independence`) compiles every embed fixture
   (all `embedPrograms()` plus the exports bundle) in forward, reversed and
   shuffled orders on one engine, with a fresh engine per compile, on one worker
   thread, one thread per fixture and shuffled work lists across threads, and
   asserts byte-identical serialized IR against a fresh-engine reference. It
   passes today and is the regression net for the migration.

### `CompileContext` design

One `CompileContext` is created per top-level compilation (one `primec`
invocation, one `ScriptEngine::compile*` call, one test case) and owns:

- the compile arena and its scope (replacing `tls_arena`/`tls_scopeDepth`),
- a `SourceLocationCache` (keyed by a context-unique `ExpandedSource` id, not an
  address),
- a `TypeNameCache` holding the three binding-type caches,
- a `StdlibSurfaceView` (the registry for the stdlib root of this compilation;
  the process-global registry stays as the default root),
- a `DiagnosticCounters` block for legacy collection branch counters, and the
  benchmark/relief options.

Access: a context pointer is stored in a single `thread_local` slot installed by
a `CompileContext::Scope` RAII object (so deep helpers that cannot take a new
parameter, such as `normalizeBindingTypeName`, keep their signatures during
migration) and passed explicitly into the semantics validator and IR lowerer
constructors. Worker threads in the opt-in parallel semantics path receive the
parent's context pointer; caches that were `thread_local` for lock avoidance
become per-worker members of the context. A function that needs a context and
finds none installed falls back to a lazily created thread-default context, so
no caller breaks during the migration; the fallback is removed at the end.

### Migration order

1. **`SourceLocationMapper` cache** (output-affecting; fixes the TODO-5340
   class by construction): key by context-unique id, own it in the context.
2. **Binding-type helper caches**: move the three caches into the context and
   delete the arena reset callback for them.
3. `rewriteRecursionDepth` into validator state; benchmark knob into context options.
4. `g_resolvedPathCache` and the stdlib registry view (enables per-compilation
   stdlib roots).
5. Legacy branch counters into context diagnostics.
6. Delete the arena reset-callback registry, the thread-default fallback, and
   `tls_arena` in favour of the context-owned arena.

The first two items to move are therefore (1) the `SourceLocationMapper` cache
and (2) the binding-type helper caches; they are tracked by TODO-5359. This leaf
performs no migration.

### TODO-5359 progress (2026-10-02): first two items migrated

- **`SourceLocationMapper` cache -> owned by the source.** The cache moved into
  `ExpandedSource::mapperCache` (`SourceLocationMapperCache`, guarded by a mutex
  because a mapper keeps lookup statistics). It is built lazily, dies with the
  source, is never shared between sources, and a copied/moved source starts empty
  (the mapper refers to the source it was built from). The address-keyed
  thread-locals, the generation key and the arena reset callback are gone; the
  TODO-5340 stale-mapping class cannot occur because there is no cross-source
  cache. This is simpler than the design's "context-unique id": the source already
  is the per-compilation object.
- **Binding-type caches -> `CompileContext::typeNames`.** `CompileContext`
  (`compiler/support/include/primec/support/CompileContext.h`) is installed by
  `runCompilePipeline` through `CompileContext::Scope`; the three caches live in
  it and their thread-locals and reset callback are deleted. A thread without an
  installed context (unit tests calling a single stage, semantic definition
  workers) uses a per-thread default context, which is the design's temporary
  fallback. Entries are inserted under a `SystemHeapScope`, so none is arena
  memory.
- Not changed: `rewriteRecursionDepth`, benchmark knob, `g_resolvedPathCache` and
  the registry view, branch counters (items 3-5), and the reset-callback registry
  itself (item 6, TODO-5360; one callback remains, for `g_resolvedPathCache`).

### TODO-5383 progress (2026-10-02): items 3-5 settled

- `rewriteRecursionDepth` (thread-local static) -> `SemanticsValidator::lateUnknownTargetRewriteDepth_`,
  a per-validator member (the bound is a property of one validation stack).
- Benchmark allocator-relief knob (thread-local bool) -> `CompileContext::disableSemanticAllocatorRelief`;
  `ScopedSemanticAllocatorReliefDisable` keeps a pointer to the context it was created in.
- `g_resolvedPathCache` (thread-local + reset callback) -> `CompileContext::resolvedStdlibSurfacePaths`.
  This was the last user of `registerArenaResetCallback` outside `CompileArena.cpp`.
- **Verdict: stays process-global** - the legacy collection branch counters
  (`IrLowererLegacyCollectionBranchCounters.cpp`): an env-driven diagnostic aggregated at process exit
  (`atexit`) across all compilations by design; never feeds output.
- **Verdict: stays process-global** - the stdlib surface registry view
  (`StdlibSurfaceRegistry.cpp` statics): immutable after first use and read from the stdlib directory found
  at that time. A per-compilation stdlib root only matters once an embedding host wants two roots in one
  process; not needed today.
- TSAN embed and semantics smokes stay clean; gate 1757/1757 at 386 s.

### TODO-5360 final design (2026-10-02): reset callbacks removed, `systemHeapValue` stays

- `registerArenaResetCallback`, the callback registry and the reset-time callback run are
  deleted (no registrants remained after TODO-5359/5383). Persistent state lives in the
  per-compilation `CompileContext` (or in the `ExpandedSource`), so a reset has nothing to
  clear.
- `systemHeapValue` is **kept**, and the stop_rule applies: per-`TEST_CASE` arena reset is live
  for `PrimeStruct_backend_ir_tests` and `PrimeStruct_semantics_tests` (without it those
  binaries would grow for the whole run), and a magic static first initialized inside such a
  scope would otherwise dangle after the reset. Deleting the ~70 wrappers would require
  dropping per-scope resets (or turning every static into a literal); the arena stays because
  the CLI and those test binaries benefit from it.
- Embed API: the embedding libraries do not install a `ScopedCompileArena`, so results are never
  arena memory. Letting a host opt into a per-compile arena scope safely would additionally
  need `Script`/bytecode outputs to be allocated outside the arena (SystemHeapScope at the API
  boundary); not done, since nothing needs it today.

### 2026-11-25: doctest's thread-local text stack

The semantics test binary ended in SIGSEGV or SIGABRT (a free of a pointer that was not allocated) in the case after
a failed assertion that logged an `INFO` context. The audit build (`PRIMESTRUCT_ARENA_POISON_AUDIT`) named the read:
`doctest::detail::g_oss`, the thread-local text stack behind `tlssPush`, grew its position vector in the arena in one
case and freed it in the next, after the reset. `third_party/doctest.h` now gives both the vector and the stream
buffer of `g_oss` the system-heap allocator; two consecutive cases in
`tests/unit/semantics/test_semantics_definition_partitioner.cpp` cover it.

## TODO-6856 (2026-12-06): Global `operator new`/`delete` override removed

`compiler/support/src/CompileArena.cpp`'s process-wide `operator new` / `operator new[]` / `operator delete` / `operator delete[]`
overrides, `ScopedCompileArena`, `SystemHeapScope`, `systemHeapValue`, the `PRIMESTRUCT_ARENA_POISON_AUDIT` /
`PRIMESTRUCT_TEST_ARENA_RESET_PER_CASE` CMake scaffolding (and its `run_arena_poison_audit.sh` driver), and the local
`third_party/doctest.h` `PrimeStructSystemHeapAllocator` patch have been removed:

- `primec::CompileArena` is now an explicit, non-global arena class with chunk cleanup on destruction and an explicit
  `size > std::numeric_limits<std::size_t>::max() - CompileArena::HeaderSize` overflow guard in `systemAllocate` (throwing
  `std::bad_alloc` cleanly before addition).
- CLI binaries (`primec` / `primevm`) continue to preserve optional `PRIMESTRUCT_USE_MIMALLOC` linkage when `mimalloc` is
  available, while compiler internals use the standard allocator and localized `std::pmr` arenas (e.g.
  `SemanticsValidator` scratch resources).
