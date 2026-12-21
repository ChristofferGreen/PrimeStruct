# Optimizing Native Backend and VM: Plan

Status: in progress (2026-10-03). Implemented so far: the `-O` and `--opt-*` flags (default `-O2` for runs and
executables), the pass manager and manifest, the `ir-lowered`/`ir-optimized` dumps, shared CFG utilities and opcode
semantics, local escape analysis, five passes (see `docs/spec/source-pipeline.md` for the user-facing description),
the `optexe`/`optcpp` emit kinds (section 9.1), the flat VM kernel with fused instructions (Phase 4), and register
locals plus deferred operands in the x86_64 native emitter (Phase 3, first steps). Not started: the register form,
a full register-allocating native code generator, and arm64 versions of the native steps. Section 12 (2026-11-09)
measures what the arm64 native code costs today and ranks the next steps (TODO-5770..5777); TODO-5770
(one-instruction constants, 12.6) and TODO-5777 (dumps for the `--emit` target, 12.7) are done.

This document records what the direct native backend (`--emit=native`) and the PrimeScript
VM (`--emit=vm`, `primevm`) do today, why they are slow, and a phased plan to
turn the shared IR path into an optimizing compiler with GCC-style `-O` levels
and individually selectable passes. The C++-emitting path (`--emit=exe`,
`--emit=cpp`) is out of scope except as the correctness and speed baseline.

## 1. Where the code is today

### 1.1 The IR the two backends share

- PSIR (`compiler/ir/include/primec/ir/Ir.h`, schema v27) is a linear stack machine: one
  `IrFunction` per callable, a flat `std::vector<IrInstruction>` of
  `{opcode, imm, debugId}`, 16-byte local slots, raw `u64` operand stack
  values. Control flow is `Jump`/`JumpIfZero` to instruction indices.
- All integer opcodes operate on the full 64-bit slot in every backend. `PushI32`
  sign-extends; `AddI32` is a 64-bit add (VM: `VmKernelBoundary.cpp`; native:
  `NativeEmitterInternalsX64Arithmetic.h` header comment). This is the
  semantics any constant folder must reproduce bit for bit.
- Calls: the lowerer emits real `Call`/`CallVoid` for definitions with two or
  more call sites or any recursion (`IrLowererRecursionAnalysis.cpp`,
  `kMinCallSitesForRealCall = 2`); everything else is inlined at lowering.
  Arguments travel on the operand stack and the callee prologue pops them into
  locals 0..N-1 (`IrLowererLowerStatementsCallsStage.cpp:258-261`).
- `AddressOfLocal` yields a byte offset into the frame's slot space, and struct
  field access is lowered as `AddressOfLocal(base) + k*IrSlotBytes`
  (`NativeEmitterInternalsX64Core.h`, comment above `emitLoadLocalToReg`).
  Any local can therefore be reached from the address of another; this is the
  single hardest constraint for register promotion.
- `IrValidation.cpp` checks opcode ranges, jump targets, string indices and
  effect masks. It does **not** check stack balance; only the virtual-register
  lowering and the native emitter's `computeMaxStackDepth` do.
- `prepareIrModule` (`compiler/ir/src/IrPreparation.cpp`) is the only place all
  backends pass through: lower, validate, optional `--ir-inline`, re-validate,
  release AST bodies. That is where a target-independent optimizer belongs.

### 1.2 The direct native backend

`compiler/backends/native/src/`: an `X64Emitter` (Linux/x86_64, ELF) and `Arm64Emitter`
(macOS/arm64, Mach-O) behind one template driver,
`emitNativeFunctions` (`NativeEmitterFunctionEmit.cpp`). It is a template
expander: each IR opcode becomes a fixed machine sequence that pops its
operands from a memory value stack (`r15`/`x28`) and pushes the result back.

The only optimization is a one-register top-of-stack cache (`r14`/`x26`,
`NativeEmitterOptions::enableRegisterCache`, always on, no CLI control). It is
flushed at every branch target, every `Jump`, every `Call`/`CallVoid`.

Consequences, visible in the emitted code for the benchmark loops:

- Every local read and write is a memory access (`[rbp - frameSize + idx*16]`).
  A loop body like `assign(sum, plus(sum, value))` is load, load, add, store
  through memory, with the value stack in between.
- Every constant is a 10-byte `mov r64, imm64`.
- Compare + branch is `cmp; setcc; movzx; push` followed by
  `pop; test; jz` instead of `cmp; jcc`.
- Floats round-trip GPR -> XMM -> GPR on every operation (`emitFloatBinaryOp`).
- Division is always `cqo; idiv` even by constants; multiplication by constants
  is never strength-reduced; there is no `lea`, no immediate-operand forms.
- The entry function reserves a fixed 1MB value stack regardless of need.
- `parameterCount` is known but arguments still go through the memory stack.

Concretely, `benchmarks/aggregate.prime`'s loop body
(`assign(sum, plus(sum, value))`, `assign(sumsq, plus(sumsq, multiply(value,
value)))`, `assign(value, plus(value, 1i64))`, plus the `repeat` counter) is
emitted today as about 70 x86_64 instructions per iteration, of which this is
the first statement (objdump of the `--emit=native` output on this machine):

```text
mov    -0x100078(%rbp),%rax      ; LoadLocal sum
mov    %rax,%r14
mov    -0x100058(%rbp),%rax      ; LoadLocal value
sub    $0x10,%r15                ; spill cached sum to the memory value stack
mov    %r14,0x8(%r15)
mov    %rax,%r14
mov    %r14,%rcx                 ; pop value
mov    0x8(%r15),%rax            ; reload sum
add    $0x10,%r15
add    %rcx,%rax                 ; AddI64
mov    %rax,%r14
mov    %r14,%rax
mov    %rax,%r14
sub    $0x10,%r15                ; (value stack traffic for the StoreIndirect-style result)
mov    %r14,0x8(%r15)
mov    %rax,%r14
mov    %r14,%rax
mov    %rax,-0x100078(%rbp)      ; StoreLocal sum
mov    0x8(%r15),%rax
add    $0x10,%r15
```

An optimizing backend would emit one `add` with both operands in registers.
The loop test (`repeat` counter against zero) is `movabs $0,%rax; ...; cmp;
setg; movzbq; mov; mov; test; je`, where `cmp $0; jle` suffices.

There is also a complete but **unwired** register pipeline in `compiler/ir/src/`:
`IrVirtualRegisterLowering` (stack IR -> basic blocks with block-local virtual
registers for operand-stack values), `Liveness`, linear-scan `Allocator`,
`SpillInsertion`, `Scheduler`, `Verifier`, and a lift back to stack IR.
`docs/spec/runtime-model.md` ("Native Allocator & Scheduler") describes it as
the native optimization path, but no production code calls any of it; only the
`ir.pipeline.serialization` tests do. Important limits of that scaffold:

- Only operand-stack values become virtual registers. `LoadLocal`/`StoreLocal`
  stay as memory instructions and `StoreLocal` is a scheduler barrier, so the
  thing that dominates the benchmark loops (locals) is never in a register.
- Its output is lifted straight back to stack IR, so the allocator's decisions
  never reach the emitter.

### 1.3 The VM

`runtime/vm/src/VmExecutionKernel.cpp` `stepImpl` executes one instruction per
call. Per instruction it currently:

1. Re-derives `frames.back()`, `fn`, `locals`, `ip` from the frame vector.
2. Calls `handleSharedVmControlFlowOpcode` (a separate switch in another TU)
   which returns `NotHandled` for ~95% of instructions.
3. Runs the main `switch`; arithmetic falls to `default:`, calls
   `isPureNumericOpcode` (another switch), then `handleVmNumericOpcode`, then
   `executePureNumericOpcode` (another switch).
4. Does `std::vector::push_back`/`pop_back` on the operand stack with a
   `stack.size()` underflow check on every pop, even though validation could
   guarantee balance statically.
5. On `Call`, heap-allocates a fresh `std::vector<uint64_t>` of locals.
6. On `LoadIndirect`/`StoreIndirect` to the VM heap, linearly scans every
   allocation ever made (`VmHeapHelpers.cpp:35-45`) to find the owner. Vector
   and map code pays O(live allocations) per element access.
7. Dispatches print/file/host opcodes through virtual calls on `VmKernelHost`.

None of this is wrong, and the debug session (`VmDebugSession`) depends on the
single-step kernel and byte-identical traces, so a faster kernel must coexist
with the stepping one rather than replace it.

### 1.4 Tooling gaps that matter for this work

- `scripts/dev/benchmark.sh` times native only on Darwin arm64 (`RUN_NATIVE`), and
  never times the VM. There is no runtime perf gate for either on Linux.
- `--dump-stage=ir` prints the AST through `IrPrinter`, not the lowered
  `IrModule`; the only way to see real IR is `--emit=ir` (binary `.psir`).
- There is no generic differential harness comparing vm / native / exe output
  for the same program; math conformance and a few feature suites do it ad hoc
  (`test_compile_run_math_conformance_helpers.h`).
- `test_ir_pipeline_serialization_control_flow_native_backend.h` and the
  `native_backend.core` / `math_numeric` compile-run suites are compiled out on
  Linux, so the x86_64 emitter has less coverage than the arm64 one.
- Default `--emit` is `native` (`OptionsParser.cpp:457`); `--help` says `exe`.

### 1.5 Baseline measurements

See section 7 (Linux x86_64, 4 cores, release build).

## 2. Goals and non-goals

Goals:

1. `--emit=native` becomes an optimizing compiler: a target-independent
   middle end on the shared IR plus a register-allocating native code
   generator for x86_64 and arm64.
2. The VM benefits from the same IR-level optimizations (it consumes the
   optimized IR) and additionally gets interpreter-level optimizations
   (dispatch, operand stack, locals, heap addressing, fused instructions).
3. GCC-style levels `-O0`, `-O1`, `-O2`, `-O3` (and `-Os` later) plus
   per-pass control `--opt-pass=<name>` / `--no-opt-pass=<name>` /
   `--opt-list` / `--opt-report`, for both `primec` and `primevm`.
4. Bit-exact behaviour across levels and backends, verified by differential
   tests, and deterministic output (same input, same flags, same bytes).

Non-goals (for this plan):

- Changing the C++ emitter or its `clang++ -O3` path.
- A JIT inside the VM (listed as a later option only).
- New language features or PSIR opcodes, except where section 6 explicitly
  allows a schema bump.

## 3. Architecture

```
            Program AST + SemanticProgram
                       |
                 IrLowerer (unchanged)
                       |
                stack IR (PSIR v27)  ----validate----
                       |
          +------------+-----------------+
          |  IR optimizer (new, target-  |   <- Phase 1 + 2, all backends
          |  independent, level-driven)  |
          |   1. stack-IR passes         |
          |   2. CFG/register-form passes|
          |   3. stackify back to PSIR   |
          +------------+-----------------+
                       |            \
             optimized stack IR      \  register-form IR (kept for native)
            /     |      |      \      \
          vm    cpp    wasm    glsl     native codegen (new, Phase 3)
          |                              regalloc + isel + layout
   VM pre-decode (Phase 4):              x86_64 / arm64 encoders (existing
   fused ops, flat stack,                 low-level emitters reused)
   O(1) heap, single dispatch
```

Key decisions:

- **PSIR stays the interchange format.** Optimizations never add opcodes to
  PSIR in Phases 1-4; the VM's fused instructions are an in-memory form built
  after loading. `.psir` files produced at any `-O` level remain v27.
- **One middle end, two consumers.** The register-form IR is produced from
  stack IR by extending the existing `IrVirtualRegisterLowering` (basic blocks
  and operand-stack vregs already exist; add promoted locals, edge moves, and
  an escape rule for `AddressOfLocal`). The native backend consumes the
  register form directly; every other backend gets it stackified back to PSIR.
- **Pass manager with a manifest**, mirroring `semanticValidationPassManifest()`
  and `irPreparationPhaseManifest()`: every pass has a stable name, the levels
  it is on by default, the backends it is valid for, and the analyses it
  invalidates. The manifest is what `--opt-list` prints and what tests
  enumerate.
- **The VM at `-O0` is the reference semantics.** Every pass is checked by
  running the program through the unoptimized VM and comparing output, exit
  code, and (for `--debug-trace`) the trace where the level allows it. The
  test runner that does this for every program and configuration is
  described in section 8.
- **Division and effects are barriers.** `Div*` can fault (VM) or trap
  (native `idiv`) so it is never removed, hoisted, or folded unless the divisor
  is a provably nonzero constant. Print, file, heap, host-call and
  `StoreIndirect`/`LoadIndirect` keep program order.

## 4. Optimization levels and pass catalogue

Pass names are the strings accepted by `--opt-pass`/`--no-opt-pass`.

| Level | Meaning | Passes on by default |
| --- | --- | --- |
| `-O0` | Compile fast, exact source maps, debugger-friendly. Today's behaviour. | none |
| `-O1` | Cheap, always-safe cleanups on stack IR. | `cfg-simplify`, `const-fold`, `peephole`, `dead-store`, `dce`, `inline-leaf` |
| `-O2` | Register-form optimizations and the register-allocating native codegen. | `-O1` + `mem2reg`, `copy-prop`, `cse`, `licm`, `inline`, `tail-self-loop`, `native-regalloc`, `native-isel`, `native-layout`, `vm-fuse` |
| `-O3` | Spend compile time for speed. | `-O2` + `inline-aggressive`, `unroll`, `schedule`, `vm-fuse-aggressive` |
| `-Os` | (later) `-O2` with inlining budget reduced and `unroll` off. | |

Pass catalogue:

- `cfg-simplify`: remove unreachable blocks, thread `Jump -> Jump`, drop
  jumps to the next instruction, fold `JumpIfZero` on constants, merge blocks.
- `const-fold`: fold `Push*; Push*; <pure op>` and conversions using the exact
  VM semantics (64-bit wrap, sign-extension rules, `ReturnI32` truncation,
  IEEE float ops in the host's default rounding). Never folds `Div*` by zero.
- `peephole`: `Dup; Pop` elimination, `StoreLocal x; LoadLocal x` to
  `Dup; StoreLocal x` (when `x` has no address taken), `StoreIndirect; Pop`
  shape cleanup, `PushI64` of an i32-range value to `PushI32`, repeated
  `LoadLocal x; LoadLocal x` to `LoadLocal x; Dup`.
- `dead-store` / `dce`: remove stores to locals never read before the next
  store or function exit, and pure instructions whose results are only
  popped. Needs the local-escape analysis (section 6).
- `inline-leaf`: today's `--ir-inline` (`IrInliner.cpp`), promoted to a pass.
- `inline` / `inline-aggressive`: inline callees with control flow (relocate
  jump targets, renumber locals) under a size budget per call site and per
  caller; `-O3` raises the budget. Recursion is never inlined.
- `mem2reg`: promote locals whose address is never taken to virtual
  registers in the register form; introduce edge moves at block boundaries.
- `copy-prop`, `cse`: block-local copy propagation and common-subexpression
  elimination over pure ops (identical opcode and operands).
- `licm`: natural-loop detection (from `repeat`/`while`/`for` lowering) and
  hoisting of loop-invariant pure, non-trapping instructions.
- `tail-self-loop`: turn a self tail call marked by `InstrumentationTailExecution`
  into a jump to the function entry (frame reuse).
- `unroll`: fully unroll `repeat(k)` for small constant `k` and small bodies;
  peel otherwise. `-O3` only.
- `schedule`: the existing block-local list scheduler, re-targeted at the
  register form. Expected low value on out-of-order cores; kept selectable.
- `native-regalloc`: linear scan over the register form with register
  classes (GPR, XMM/V), fixed-register constraints (`idiv`, syscall clobbers),
  call-crossing live ranges, spill slots in the frame. Implemented in
  `NativeEmitterRegAlloc.cpp`.
- `native-isel`: compare-and-branch fusion, immediate operands, `lea`, shifts
  for power-of-two multiply, `test` for compare-with-zero, floats kept in
  XMM/V registers, 32-bit `mov` for small constants, materialize booleans
  only when consumed as values.
- `native-layout`: block ordering by fallthrough, loop rotation, short branch
  encodings, value-stack frame sized from the computed maximum depth.
- `vm-fuse` / `vm-fuse-aggressive`: VM-internal superinstructions produced at
  module load from profiled patterns (`LoadLocal a; LoadLocal b; Add; StoreLocal
  a`, `LoadLocal; PushI32; Cmp*; JumpIfZero`, local increment, `Dup; StoreLocal`).
  Disabled under debug sessions and traces.

## 5. Phases

Each numbered item becomes one `TODO-XXXX` leaf in `docs/roadmap/todo.md` with its
own scope, acceptance and stop rule. Order within a phase is a dependency
order unless stated. Leaves filed so far (2026-10-03) cover Phase 0, the
analysis prerequisites, and the `optexe` slice; the optimizer passes of
Phases 1-2 and the native code generator of Phase 3 are not filed yet and
should be split into leaves once `optexe` has validated the register form.

| Plan item | Leaf |
| --- | --- |
| 0.1 flags | TODO-5460 |
| 0.2 pass manager | TODO-5461 |
| 0.3 IR dumps | TODO-5462 (`ir-lowered`), TODO-5461 (`ir-optimized`) |
| 0.4 benchmarks | TODO-5463 |
| 0.5 matrix runner | TODO-5464 (VM output sink), TODO-5465 (runner), TODO-5466 (migration) |
| 1.1 shared CFG, stack-balance check | TODO-5467, TODO-5468 |
| 1.3 shared pure-opcode semantics | TODO-5469 |
| 1.4 local escape analysis | TODO-5470 |
| 2.1 register form with promoted locals | TODO-5471 (done: test-only `promoteLocals` lowering, local-form verifier, liveness; no consumer yet) |
| 2.1b / section 9 `optexe` | TODO-5472..5475 (done), TODO-5476 (matrix, benchmarks) |
| found while testing | TODO-5477 (i32 overflow semantics), TODO-5478 (front-end cost on huge functions, done) |

### Phase 0: measurement and control surface (no behaviour change)

0.1 Add `OptimizationOptions` to `Options`: level, explicit pass enables and
    disables, `verifyEachPass`, `report`. CLI: `-O0`..`-O3`, `--opt-pass`,
    `--no-opt-pass`, `--opt-list`, `--opt-report`, `--opt-verify-each`, for
    `primec` and `primevm`. Default stays `-O0` until Phase 5.
0.2 Pass manager and `irOptimizationPassManifest()`; `optimizeIrModule()`
    inserted into `prepareIrModule` after validation, re-validating after
    the pipeline (and after every pass under `--opt-verify-each`). Add a
    stack-balance check to `validateIrModule` so broken passes fail early
    (done, TODO-5468: it runs the shared `IrCfg` analysis for every target).
0.3 `--dump-stage=ir-lowered` and `--dump-stage=ir-optimized` printing the
    real `IrModule` (text, deterministic), and an `--opt-report` listing per
    pass: instructions before/after, time. Fix the `--help` default text.
0.4 Benchmark harness: time `--emit=native` on Linux x86_64 too, add a
    `primestruct_vm` entry, and an `-O` matrix (`BENCH_OPT_LEVELS`). Add
    baseline entries for vm and native at `-O0` from this machine.
0.5 Program matrix test runner (section 8): `ProgramMatrix.h`, the VM output
    sink, one hand-ported suite, then the migration script and the
    deduplicated `programs/` tree. Add the seeded random stack-IR generator
    whose modules run through the `-O0` VM and every other config.
0.6 Fix the benchmark speed oracle: `benchmarks/README.md` and the baseline
    JSON treat `--emit=exe` as the fast path; record that the C/C++ reference
    programs are the baseline and `exe` is a correctness oracle (section 7).

### Phase 1: stack-IR passes (`-O1`), all backends

1.1 Shared CFG utilities (`IrCfg`): block leaders, successor edges,
    reachability, stack depth per block. Factored out of
    `IrVirtualRegisterLowering.cpp` and `computeMaxStackDepth`.
1.2 `cfg-simplify`.
1.3 `const-fold` with an exact per-opcode semantics table shared with the VM
    (`VmKernelBoundary.cpp` becomes the single source of truth for pure ops).
1.4 Local escape analysis (which locals may be addressed, per function) and
    `dead-store`, `dce`, `peephole`.
1.5 `inline-leaf` as a manifest pass; `--ir-inline` kept as an alias.
1.6 Golden IR-dump tests per pass; differential corpus green at `-O1`.

### Phase 2: register-form middle end (`-O2`, target-independent)

2.1 Extend the register form: promote non-escaping locals to virtual
    registers, edge moves for locals and stack values, per-function
    "pinned local" set. Verifier updated.
2.1b First consumer: a register-form C++ emitter for `--emit=exe`/`cpp` at
    `-O1` and above (section 9). One C++ scalar per virtual register and
    per promoted local, labelled basic blocks with `goto`, pinned locals in
    a `uint64_t frame[]`. The host C++ compiler then supplies register
    allocation and instruction selection, which makes this the cheapest way
    to prove the register form on the whole corpus and gives the speed
    oracle section 7 lacks. The existing `switch (pc)` emitter stays as the
    `-O0` form.
2.2 `copy-prop`, `cse`, algebraic simplification on the register form.
2.3 Loop analysis and `licm`; `tail-self-loop`.
2.4 General `inline` with budgets; interaction with the lowerer's
    two-call-sites heuristic measured and tuned.
2.5 Stackification: lower the register form back to PSIR for vm, cpp, wasm,
    glsl (expression-tree scheduling; multi-use values become locals).
    Round-trip property tests: lower -> optimize(no passes) -> stackify is a
    semantic no-op on the whole corpus.
2.6 Differential corpus green at `-O2` on vm; benchmark report for vm.

Status (2026-10-03): `copy-prop` is implemented on the stack form (TODO-5480): a forward must-analysis of "local `t`
holds the value of local `a`" over the CFG, killed by writes to either side, skipped for functions that take local
addresses; `dead-store` then drops the unread copies. Two peepholes came from the lowered json_parse loop:
`cmp; push 0; ne` on a comparison result (the `a && b` shape) and a constant pushed into a join-point
`JumpIfZero`, which now jumps straight to the outcome. Instruction counts at `-O2`: aggregate 45 -> 39, json_scan
146 -> 103, json_parse 374 -> 281. `cse`, `licm`, `inline` and `tail-self-loop` are not started.

### Phase 3: optimizing native code generator

3.1 New codegen path from the register form, behind `-O2`; `-O0`/`-O1` keep
    the template emitter. Shared driver stays templated over
    `X64Emitter`/`Arm64Emitter`, reusing the existing low-level encoders.
3.2 `native-regalloc`: register classes, fixed constraints, call clobbers,
    spill slots; pinned locals keep their 16-byte frame slots so
    `AddressOfLocal` arithmetic is unchanged.
3.3 `native-isel`.
3.4 Register-based internal calling convention for `Call`/`CallVoid` (args in
    registers up to N, rest on the value stack), callee-saved set, no cache
    flush; entry value-stack size from `computeMaxStackDepth`.
3.5 `native-layout` and short branches.
3.6 arm64 parity for 3.1-3.5. Can only be built here for x86_64; arm64 must be
    validated on a macOS machine before the default flips.
3.7 Enable the Linux-excluded native suites where the exclusion reason no
    longer holds, so x86_64 gets the same coverage as arm64.

Status (2026-10-03): the template emitter's biggest costs are gone on x86_64 without a new code generator, in three
steps, all on from `-O1` (`NativeEmitterOptions::promoteLocals` / `deferOperands`, set by the native backend from the
IR level; the arm64 emitter is untouched):

1. Register-resident locals (`NativeEmitterPromotion.h`): the most used locals that no memory access can reach
   (`IrLocalEscape`; uses in loops count ten times per nesting level) live in rsi, rdi, r8, r10 and r11 (plus r12 and r13 when no
   function reads argc/argv) for the whole function. Measured dead ends on json_parse (about 20 hot state variables):
   taking rbx and r9 from the operand cache for the promotion pool did not help, and `LoadStringByte` straight into a
   cache register cut instructions by 8% (163M to 149M) without changing the run time, which is bound by
   loop-carried values that stay in memory; ranking by static use count put rarely executed locals ahead of the loop-carried ones, so uses now halve per
   conditional arm (a forward branch that is not a loop test), which cut json_parse from 149.5M to 121.1M instructions
   (optexe: 116M) with the same output but no change in run time: the run time follows branch mispredictions
   (cachegrind branch simulation: native 34M branches and 2.7M mispredicts, 17 ms; optexe 26M and 1.8M, 9.8 ms, about
   15 cycles per mispredict in both), so register assignment is not the lever for json_parse; if-converting
   `if (c == K) x += 1` chains into branchless code is: a guarded add of a constant to a local (compare, JumpIfZero over
   LoadLocal/constant/AddI64|SubI64/StoreLocal) is now emitted as setcc scaled by the constant and added to the local,
   which cut branches from 34M to 27.6M; together with capping the arm attenuation at three levels (an else-if
   ladder reaches its later arms far more often than 2^-depth) json_parse runs in 15.5 ms instead of 17.5 ms and
   json_scan in 8.3 ms instead of 9.4 ms, against 9.8 ms for optexe, whose instruction count (116M) is now within
   15% of native's (133M). The remaining gap was not branch count (27M vs 26M) but code placement: shifting the whole program by 0-31 bytes of
   leading nops moved json_parse between 15.5 ms and 12.3 ms (the Intel JCC erratum and loop fetch alignment). The
   x86_64 emitter now keeps every jump, and every fused compare-and-jump, from crossing or ending on a 32-byte
   boundary (multi-byte nop padding in front of it) and starts loop headers on 16-byte boundaries when that costs at
   most ten bytes: json_parse 14.1 ms and then 12.7 ms, against 9.8 ms for optexe. Sharing registers between locals whose live ranges never meet (per-instruction backward liveness over the
   candidates, spills and reloads restricted to the live ones) left json_parse at 149.3M instructions against 149.5M
   because its hot state variables are live at the same time, so the gap to optexe is register pressure that needs
   more than seven pool registers or a real allocator with spilling, not better packing. Instructions whose templates clobber those registers (printing, file and heap operations, string table
   lookups, calls) get the locals written to their frame slots before and reloaded after.
2. Deferred operands: the emitter tracks the top of the operand stack at compile time. Constants and register locals
   are pushed lazily, `add`/`sub`/`mul`/compare/`neg`/`dup`/`pop` work on registers and immediates directly, and the
   rbx/r9/r14 cache registers hold computed values; operands reach the memory stack only at branch targets, in front of
   jumps and calls, before opcodes that clobber the cache registers, and when more than three are live. A
   comparison feeding `JumpIfZero` becomes one `cmp` and `jcc`, and `local = local OP (local|constant)` becomes one
   instruction on the register.
3. A fix found on the way: the print scratch area was placed relative to `rbp` instead of the frame bottom, so a
   print in a called function overwrote that function's locals and a print under a deep operand stack overwrote
   operands (`print_in_callee`, `print_with_deep_stack`).

Verification: the full release gate (every native compile-run suite) passes with both on;
`primestruct.ir.native_codegen` compares 60 random programs, the fused-form grid, calls and recursion, deep operand
stacks, aliased locals and prints against the VM in plain and optimized mode; `scripts/checks/differential_opt_check.py
--native` checks native `-O0` against native `-O2` and the VM over the corpus: 505 programs identical, 336 rejected by the
native-profile lowering, and nine that differ from the VM by design (VM-only faults and host imports, listed in the
script). Checking it also found a native bug that predates this work: `HeapRealloc` kept the new size in rcx across the
mmap syscall, which clobbers rcx, so every shrinking realloc overran the new block (eight corpus programs segfaulted);
fixed, with `heap_realloc` as the regression.

### Phase 4: VM interpreter engineering (independent of IR passes)

4.1 Fast kernel: one dispatch switch (computed goto where the compiler
    supports it), frame state in locals, operand stack as a raw pointer into
    a buffer sized by precomputed maximum depth, no per-op underflow checks
    (validation guarantees balance), contiguous locals arena with frame base.
    The debug stepper keeps the checked path; both must agree on every
    corpus program.
4.2 O(1) heap addressing: direct slot index with an owner table instead of
    scanning allocations; keep the scan for fault diagnostics.
4.3 `vm-fuse`: in-memory pre-decode into fused instructions; pattern list
    chosen from static instruction-pair counts over the benchmark and corpus
    IR (`--opt-report` prints them). Off under `--debug-*`.
4.4 Out-of-line fault paths and host dispatch (print/file via function
    pointers set once per run rather than virtual calls per instruction).

Status (2026-10-03): 4.1 and 4.3 are implemented in `runtime/vm/src/VmFastKernel.cpp` (the loop) and
`runtime/vm/src/VmFastKernelPrepare.cpp` (eligibility and fusion) (TODO-5479). `executeVmKernel`
(plain runs; never debug sessions) first asks the fast loop to take the module. It accepts a module when every
function passes `buildIrCfg`, every reachable return leaves the caller's stack balanced and the entry takes no
parameters; otherwise the step kernel runs it unchanged. The loop keeps `ip`, the operand-stack pointer and the
locals pointer in registers, sizes the stack from the CFG's maximum depth, uses one locals arena, and fuses
sequences inside a basic block into one instruction (`LoadLocal; Push; Cmp; JumpIfZero`,
`LoadLocal; Push; Add; StoreLocal`, `Dup; StoreLocal; Pop`, compare-and-branch, and similar; the pairs came from
an opcode-pair histogram of json_parse). Fused forms do not change results or fault order: all are fault-free except the
string-byte forms (`LoadLocal; LoadStringByte [; StoreLocal]`), which fault on a bad index before storing or popping,
exactly where the original instruction would. Module-table strings resolve inline in the loop.
`PRIMEVM_KERNEL=step` forces the step kernel for comparisons, and
`scripts/checks/differential_opt_check.py --baseline-kernel step` runs the 850-program corpus against it at -O0 and -O2
(equal stdout, stderr and exit code); `primestruct.ir.vm_fast_kernel` runs random programs, every fault, calls and
recursion, files and a fused-form grid through both kernels. 4.2 and 4.4 are done (below).

Measured wall time of `primevm` including the 13-70 ms compile (seconds):

| program | before | fast loop | + fused forms | + fused forms, -O2 |
| --- | --- | --- | --- | --- |
| aggregate | 1.25 | 0.24 | 0.10 | 0.095 |
| json_scan | 1.31 | 0.30 | 0.17 | 0.10 |
| json_parse | 2.23 | 0.48 | 0.30 | 0.23 |

Float operations first ran through the loop's generic tail (an arity lookup and the full `evalPureOpcode` switch,
then the plain switch instead of threaded dispatch): float_series took 0.63 s. Every float opcode now has a threaded
handler that calls `evalPureOpcode` with a constant opcode, so the shared semantics are kept bit for bit and the
switch folds away (0.48 s), and `LoadLocal; LoadLocal; {Add,Sub,Mul,Div}F64` and `LoadLocal; PushF64; ...F64` are
fused like their integer counterparts (0.39 s).

Calls (call_fib, 7 million calls): a callgrind profile showed about 170 loop instructions per call. Locals are now
cleared with inline stores for up to four slots (the `memset` call cost more than the clearing), each return opcode
has its own handler instead of a switch on the opcode, `AddI32` (and Sub/Mul), which wraps at 32 bits, is fused with its store, and call targets are
checked once when the module is prepared (a module calling a missing function runs on the step kernel, which faults
when the call executes). call_fib on primevm: 0.13 s to 0.105 s.

Dispatch counts (2026-10-04, instrumented loop): aggregate 45M dispatches (9 per iteration), json_scan 29M (60% of
them `local == constant` tests), json_parse 60M, call_fib 42M, float_series 220M (11 per iteration); `StoreLocal` after
an arithmetic result was 17-27% of all dispatches in the arithmetic loops. Two changes followed:

- Three-address forms: `LoadLocal; LoadLocal; op; StoreLocal` (add/sub/mul, their wrapping I32 variants, and F64
  add/sub/mul/div), `LoadLocal; PushF64; opF64; StoreLocal`, `op; StoreLocal` on the stack top and
  `LoadLocal; NegF64; StoreLocal` store their result straight into the local.
- Compare chains: a fused `local == c` test that, when it fails, jumps to another such test of the same local is the
  head of a chain; one with at least three tests whose constants span at most 256 values becomes `FastOpSwitchLocal`,
  a dense table from the local's value to the continuation (the first test of each constant wins; a value matching
  none goes where the last test jumps). The tests behind the head keep their form, so jumps into the chain still work.

Measured (best of 9, primevm wall time including compile): aggregate 70 to 50 ms, json_scan 78 to 56 ms, json_parse
144 to 132 ms, float_series 409 to 335 ms (17% fewer instructions), call_fib unchanged at 109 ms. Doing the callee's
leading parameter stores inside `Call` was tried and dropped: the extra work in the call handler cost more (fib +9%
instructions) than the dispatch it saved. Instead `StoreLocal a; LoadLocal a; Push c; Cmp; JumpIfZero` (a parameter
store followed by the first test, or `x = ...; if (x < c)`) is one form: call_fib 107 to 103 ms.

Native execution tier (2026-10-04): after fusion the loop costs 1.3-2.4 ns per dispatch at 6-7 dispatches per loop
iteration, so the next step was to stop interpreting. `primevm -O2` on Linux x86_64 now compiles eligible modules with
the native backend into executable memory and calls them (`compiler/backends/native/src/NativeJit.cpp`):

- The image is the native backend's position-independent code and string data, a trampoline and one read-write page
  (saved stack pointer, call depth, fault code and argument) the code addresses RIP-relative. The trampoline saves the
  callee-saved registers, switches to a stack sized for the VM's 4096-frame limit (with a guard page), passes argc and
  argv in r12/r13 and calls the entry function, which returns instead of exiting.
- Faults: JIT mode emits the VM's checks in the register-allocated code (zero divisors, `LoadStringByte` positions,
  `LoadStringLength` indices, call depth around every call, a fault after the last block for a missing return); a
  failed check jumps to a stub that stores the fault code and unwinds to the trampoline, and the host reports the
  VM's message. Division by -1 negates in all native code, matching the VM's wrapping `INT64_MIN / -1`.
- Only opcodes whose native code matches the VM exactly are taken (`nativeJitAccepts`); f32 is out because the VM
  zero-extends f32 results and native code does not, float-to-i32/u64 because out-of-range results differ, and heap,
  indirect, file, host-call and argv opcodes because native addresses and descriptors are not the VM's. Every
  function must be register-allocated (the checks live there).
- `primestruct.ir.native_jit` compares JIT and interpreter on 300 random programs (raw and -O2), calls, every fault
  kind, `INT64_MIN / -1` and argc; the compile-run suites exercise it through `primevm`.

Measured (best of 7, primevm wall time including compile): aggregate 50 to 13.5 ms, json_scan 59 to 26 ms,
json_parse 138 to 60 ms, call_fib 107 to 39 ms, float_series 346 to 37 ms.

Frame addresses (2026-10-04): of the 507 corpus programs that run from the build directory, 70 took the native tier
and 254 of the rest stopped at `AddressOfLocal` (structs and arrays in the frame). The JIT now keeps the VM's address
values: `AddressOfLocal k` is `16 k`, and `LoadIndirect`/`StoreIndirect` check alignment and `address < 16 *
localCount` (the VM's two faults, with the address in the message) before adding the frame base, so address
arithmetic, printing and faults are the VM's. The VM resolves any untagged address against the current frame, also
one a caller passed in, so a JIT function that takes or dereferences an address keeps all its locals in their frame
slots, zeroed at entry as the VM's are. Native-tier programs: 70 to 162 of 507; the heap (`HeapAlloc`, 258 programs) is
the next obstacle.

Runtime bridge (2026-10-05): the remaining opcodes no longer keep a module on the interpreter. In JIT mode every
opcode without exact machine code (`nativeJitBridgesOpcode`, `compiler/backends/native/src/NativeJitOpcodes.h`) goes through the
register-allocated code's template path, but instead of a template the code calls
`VmNativeJitHost::bridge(host, function << 32 | instruction, operand stack top, frame locals)` with the stack aligned;
the runtime reads the operands off the operand stack, runs the VM's own handler (heap, print, file, dynamic string
bytes, `evalPureOpcode` for f32 and the float conversions) and writes the results in their place, or returns nonzero
with the VM's message, which the code turns into a fault. The live-across registers are saved around the call as
around a template, so nothing else changes. Prints made by the runtime are flushed at once, keeping their order with
the code's direct writes.

The heap stays in the runtime but in a layout the code reads without a call: the VM's slot values and one live byte
per slot, published (base, slot count, live bytes) in the data page whenever an allocation changes them. An indirect
access with bit 63 set takes an out-of-line path: slot index = address without the tag / 16, below the slot count and
live, or the VM's "invalid indirect address" fault. A first layout of 16 bytes per slot (value and live word side by
side) was simpler to address but doubled the memory of the VM's append-only heap; a loop building 300,000 small
vectors went from 11 s interpreted to 51 s natively while nearing the machine's memory, and to 20 s (interpreter
22 s) with the byte map. Native-tier programs: 162 to 506 of the 507 that run; the last one imports host functions. One
of them needed more than the old 1 GiB stack reservation limit, now 32 GiB (reserved, not committed).

f32 inline (2026-10-05): a bridged opcode costs a C call, far more than an interpreted dispatch, so f32 arithmetic
should not go through the runtime. f32 add, subtract, multiply, divide, negate, compares and the f32/f64, i32/i64-to-f32
and f32-to-i64 conversions are machine code again; JIT mode clears bits 32-63 after every f32 result (psllq/psrlq 32,
or a 32-bit mov for the integer-register negate), the VM's zero-extended slot, and the i32 conversions use the 32-bit
source form of cvtsi2ss/sd (the VM converts the low 32 bits; the 64-bit form was wrong for i32 values not
sign-extended, also in the native executables). A 20-million-iteration f32 loop: 454 ms interpreted, 51 ms native.
Float-to-i32/u64 and u64-to-f32 stay in the runtime: the VM's results for NaN and out-of-range values come from the
host compiler's conversion sequences.

Heap reuse (2026-10-05): the VM heap only ever grew, so a loop building and dropping 300,000 small vectors needed
several GB and spent its time in page faults (JIT 20 s, interpreter 22 s). Rule chosen with the user: memory may be
reused as long as an object whose address the program can see keeps that address; objects nobody can locate may move.
Live allocations never move, so the rule holds without tracking which addresses were seen. `VmHeapCore`
(`runtime/vm/include/primec/runtime/VmHeapCore.h`) keeps free runs coalesced (best fit, free tail extended) and a 16-bit state per
slot, `live | generation`; an address carries its allocation's generation in bits 48-62, and an access is valid when
the slot's state equals the address's top 16 bits, which keeps use-after-free a deterministic fault after reuse. The
JIT checks that inline (index from bits 0-47, a 16-bit load, shift and xor), the interpreter, the debugger and the JIT
runtime share the class, and the class body is written once in `VmHeapCoreBody.inc` and expanded both as code and as
source text that the IR-to-C++ and optexe emitters paste into generated programs. The same program: JIT 1.4 s,
interpreter 8.7 s, 188 MB peak.

4.2 and 4.4 (2026-10-04): every heap access used to scan the whole allocation list, freed allocations included, so a
program that builds many small vectors slowed down quadratically (3,000 vectors of 20 pushes: 1.72 s). Allocations
are only ever appended, each at the end of the heap, so the list is sorted by base slot and `VmHeapHelpers.cpp` now
finds the allocation holding a slot with a binary search (0.17 s); the step kernel and the debugger share it. In the
fast loop, indirect loads and stores have separate handlers, address the frame with the constant slot size (a mask
and a shift instead of a division by a runtime value), and build fault messages in a cold out-of-line function.

### Phase 5: defaults, docs, gates

5.1 Flip defaults: `-O2` for `--emit=native` and `--emit=vm`/`primevm`,
    `-O0` whenever a debug session, `--debug-trace`, or `--debug-replay` is
    active. Document the rule.
5.2 Replace the stale "Native Allocator & Scheduler" section in
    `docs/spec/runtime-model.md` and the stale "lowering still inlines all
    calls" statements in `vm-design.md`, `architecture.md`,
    `backend-type-support.md`; document levels and passes in the integration
    doc and README.
5.3 Perf gates: baseline JSON entries per backend and level; regression
    ratio checks in `scripts/checks/check_benchmark_report.py`.

Status (2026-10-03): 5.2 is partly done: the stale "lowering never emits Call/CallVoid" statements in `Ir.h`,
`architecture.md`, `runtime-model.md` and `vm-design.md` are corrected (lowering emits real calls for functions it does
not inline), and the "Native Allocator & Scheduler" section now says the `IrVirtualRegister*` pipeline is not wired into
any backend. `backend-type-support.md` and a levels/passes page in the integration doc are still open. 5.1 is done. `parseOptions` picks `-O2` when no level is given for `primevm` and for
`--emit=vm`, `native`, `optexe` and `optcpp`; dumps, debug sessions (`--debug-json`, `--debug-dap`, `--debug-trace`,
`--debug-replay`) and the other emit kinds stay at `-O0`, and an explicit `-O` always wins. The full release gate
passes with it, including every native compile-run suite on x86_64. `scripts/dev/benchmark_backends.py` records the
numbers below (median of 3; executable rows list run time and, in brackets, the compile time):

| config | aggregate | json_parse | json_scan |
| --- | --- | --- | --- |
| vm step kernel -O0 | 1.27 s | 2.22 s | 1.45 s |
| vm -O0 (flat loop) | 103 ms | 272 ms | 161 ms |
| vm -O2 | 94 ms | 234 ms | 99 ms |
| native -O0 (template expansion) | 30 ms (+11) | 50 ms (+111) | 33 ms (+23) |
| native -O2 (register locals, deferred operands) | 4.2 ms (+11) | 22 ms (+71) | 11 ms (+22) |
| optexe -O2 | 2.0 ms (+618) | 10 ms (+602) | 9.2 ms (+584) |
| exe (old C++ emitter, clang -O0) | 4.14 s (+341) | 6.95 s (+450) | 4.06 s (+404) |
| C reference, cc -O3 | 4.8 ms (+115) | 8.3 ms (+66) | 3.5 ms (+55) |

Later work (2026-10-04, same machine, run time only, best of 60): the fast VM kernel dispatches through a
computed-goto table (`VmFastKernel.cpp`; one indirect branch per opcode instead of one shared by the switch), which
took primevm from 171 ms to 148 ms on json_parse, 78 to 72 ms on json_scan and 95 to 63 ms on aggregate (these include
the compile); the native emitter's branchless guarded adds, 32-byte jump placement and loop-header alignment took
native -O2 from 17.5 ms to 12.7 ms on json_parse and from 9.4 to 8.2 ms on json_scan. The IR pass `loop-rotate` (VM target, -O2) copies a
counting loop's header test onto its back edge with the comparison inverted, taking json_parse in primevm from 149 to
140 ms; on native it cost about 8% (the padding in front of the new compare-and-jump runs every iteration), so the
pass is VM-only. Measured dead ends: sharing
promotion registers by liveness, a per-expression `resolveCalleePath` memo (front end), and 8-bit immediate encodings
for add/sub/cmp (json_parse 12.9 to 15.5 ms: denser code puts more instructions in each 32-byte window than the
decoded-instruction cache holds).

Register allocation (2026-10-04): at -O2 the x86_64 native backend allocates registers for every value of a function,
locals and operands alike, instead of promoting at most seven locals and deferring operands
(`compiler/backends/native/src/NativeEmitterRegAlloc.{h,cpp}`, `NativeEmitterInternalsX64RegAlloc.h`):

- The function is lowered to the block register form with promoted locals (`IrVirtualRegisterLowering`, now in
  `primec_ir_core_lib`). Constant pushes become immediates, and LoadLocal/StoreLocal of a promoted local, Dup and Pop
  name existing values, so they emit nothing. Every value is then defined and used inside one block and crosses blocks
  only through edge copies, which keeps liveness to one range per value.
- Values joined by an edge copy, or by a two-address operation whose operand dies there (`x = x + 1`), are merged into
  classes when their ranges do not meet, so a local is one class across the blocks where it is live. Classes are
  coloured greedily by estimated executions per position held (the branch-attenuated loop weights of the promotion
  planner), over rbx, rsi, rdi, r8-r11, r14 and r12/r13 when argc/argv are unused; rax, rcx and rdx stay scratch and r15
  stays the memory operand stack. A class that finds no register everywhere gets one slot: splitting it at block
  boundaries measured slower (its members' one or two uses gained less than the copies on its edges cost).
- Integer arithmetic, comparisons (fused with the following JumpIfZero, or `xor; cmp; setcc`), frame locals and string
  bytes are emitted on the registers; edge copies are parallel copies (rax breaks cycles) placed inline on fall-through
  and unconditional edges and in a trampoline for a taken conditional edge. Float constants are immediates, and float
  arithmetic, negation, comparisons and conversions run inline. A class that only float operations touch is coloured
  from xmm2-xmm15 (saved around calls and templates like the general registers); a float that also meets an integer
  operation lives in a general register as its bit pattern and passes through xmm0/xmm1. A call saves the registers live across it and takes its result from rax; a
  return leaves its value in rax. Every function is planned before any is emitted, so a register-allocated callee
  whose callers are all register-allocated takes its first three arguments in rax, rcx and rdx (the rest on the
  operand stack); other calls pass them all on the operand stack. Division, `AddressOfLocal` and indirect loads and
  stores are inline too (only scratch registers change, so nothing is saved). Every other opcode, prints, heap and
  file I/O included, runs its ordinary template on the memory operand stack, with its operands pushed there, its
  results popped into their registers and the registers live across it saved in frame slots. A function
  whose register form cannot be built falls back to the template emitter; `--opt-report` on the native backend ends
  with a `native_register_allocation_v1` section naming, per function, its spill slot count or the fallback reason,
  and a CLI test keeps the benchmark loops on registers. `PRIMESTRUCT_NATIVE_REGALLOC=0|1` forces it off or on (the
  release gate passes with it forced on at every level).
- Three findings on the way: `setcc` into a register that still holds an older value waits for it (the low byte merges),
  which serialized json_scan's comparison chain at 12 ms until the target is zeroed with `xor` first (6.5 ms); loop
  headers are now aligned to 64 bytes (at most 63 bytes of padding), because at 16 or 32 bytes json_parse still moved
  between 12.7 and 15.3 ms with the loop's position in its cache line; and the IR pass `if-convert` (native, -O2) turns
  `if (cmp) { x = x +/- c }` into `x = x + cmp * (+/-c)`, which the allocator needs for branchless counting (without it
  json_parse runs 18.9 ms).

The call_fib and float_series benchmarks (2026-10-04) showed what the templates cost: with floats and calls on
templates, register allocation made float_series 238 ms (template emitter at -O1: 63 ms, C 27 ms), because every float
operation and float constant saved and reloaded each live register, and call_fib 25.6 ms (-O1: 19.1 ms). Inline float
operations and float immediates bring float_series to 62 ms, and inline calls and returns call_fib to 15.6 ms (C 5.9
ms, optexe 23.6 ms). Passing arguments in registers took call_fib from 15.5 to 12.2 ms. Allocating float classes to xmm registers took float_series from 62 to 25 ms (C 27 ms): its loop-carried chains
had been moving between general and xmm registers on every operation.

Result (best of 60, run time only): json_parse 13.2 ms (template emitter 12.8 ms), json_scan 6.5 ms (8.4 ms), aggregate
3.9 ms (3.9 ms); optexe takes 9.9 ms on json_parse. json_parse is now bound by branch mispredictions in its state machine
rather than by register pressure: 12 values are live in its loop and two spill. aggregate's loop is two instructions shorter than the
template emitter's but runs about 0.25 cycles per iteration slower (35.9 against 31.1 ms at 50M iterations), whichever
register holds the product; rotating the loop (`loop-rotate` enabled for native) changed nothing there or on the other
benchmarks, so the pass stays VM-only. The template emitter's deferred compare now zeroes its `setcc` register first
too, which took it from 15.1 to 7.7 ms on json_scan once `if-convert` produces compare-and-add code for it.

Before the Phase 3 work below, native -O2 was 22 to 32 ms (4x to 15x behind C) because its template expansion kept
every local and every operand in memory; the IR passes barely moved it.

## 6. Constraints, risks, and how each is handled

- **Exact semantics.** Every pure opcode's semantics is defined once (the
  VM's implementation) and the folder calls the same functions. Float folding
  uses the host's IEEE operations exactly as the VM does; `NaN` comparisons
  follow the VM. Differential tests at every level are the gate.
- **`AddressOfLocal` aliasing.** Implemented in `IrLocalEscape.h`. A pointer to a slot of a function's own frame can
  only come from an `AddressOfLocal` in that function, but user code may add negative byte offsets
  (`plus(location(v), 8i32)` is legal and the VM resolves whichever slot the sum names), so the v1 rule is: if a
  function takes any local's address, every slot of that function is pinned; otherwise nothing is, except the slot a
  `FileReadByte` writes. The analysis records the lowest addressed slot so a later pass that can prove offsets are
  non-negative constants can relax the rule. Measured effect: scalar loops (the benchmarks) pin nothing; functions
  using structs or `location(...)` pin everything.
- **Determinism.** Passes iterate in instruction, block, or function index
  order; no unordered containers decide output; the manifest fixes pass
  order; `--opt-report` output is sorted.
- **Debugging and source maps.** Passes keep the `debugId` of surviving
  instructions and drop entries for removed ones. `-O0` remains exact. Debug
  sessions force `-O0` and no `vm-fuse` so traces stay byte-identical.
- **Effects.** Function `effectMask` is unchanged by optimization; inlining
  does not widen a caller's mask beyond what the lowerer already computed
  (it uses transitive effects).
- **PSIR stability.** No schema change in Phases 0-4. A possible v27 later:
  per-local extent metadata (for better pinning) and shift/bitwise opcodes
  (for strength reduction that reaches the VM too). Each would follow the
  existing versioning rule.
- **Build cost and test time.** New passes live in `primec_ir_lib`; native
  codegen in `primec_backend_emitters_lib`; VM kernel in `primec_runtime_lib`.
  New doctest shards registered in `cmake/PrimeStructManaged*.cmake` with the
  inventory script. Differential shards are compile-run tests and need the
  usual 10-case sharding.
- **Platform coverage.** Only x86_64 can be built and run in this environment.
  arm64 changes are mirrored but need a macOS run before any default flip.
- **GLSL/SPIR-V.** Those targets reject `Call`; the inliner must not create
  calls (it only removes them) and the manifest marks passes valid per
  `IrValidationTarget`.

## 7. Baseline numbers (this machine)

Measured 2026-10-03 on Linux x86_64 (4 cores), `build-release`, mean of 3
runs, wall clock of the whole process. The `vm` column is `primec --emit=vm`
and so includes compile time; the compile-only time (`--emit=ir`) is listed so
the pure interpretation time can be read off.

| Benchmark | C `-O3` | C++ `-O3` | `--emit=exe` | `--emit=native` | `--emit=vm` | compile only |
| --- | --- | --- | --- | --- | --- | --- |
| aggregate (N=5,000,000) | 3.8 ms | 4.0 ms | 3484 ms | 28.8 ms | 1086 ms | 8.6 ms |
| json_scan (20,000 scans) | 2.9 ms | 3.3 ms | 3449 ms | 30.7 ms | 1308 ms | 20.6 ms |
| json_parse | 9.1 ms | 8.1 ms | 5814 ms | 43.4 ms | 1795 ms | 56.8 ms |

Reading the table:

- The direct native output is 7x to 11x slower than C `-O3` on these loops.
  That gap is almost entirely the memory value stack and memory-resident
  locals shown in section 1.2; there is no algorithmic difference.
- The VM is roughly 40x slower than today's native output and about 300x
  slower than C. The dispatch structure in section 1.3 explains most of it.
- `--emit=exe` is **not** a speed baseline. `IrToCppEmitter` emits a C++
  program that re-implements the stack machine (`psEnsureStack`,
  `psResolveHeapSlot`, a `std::deque` operand stack), and
  `compileCppExecutable` builds it with `clang++ -O0`
  (`compiler/backends/opt_cpp/src/ExternalTooling.cpp:42`), deliberately, for compile speed.
  Compiling the same generated source at `-O2` by hand gives:

  | Benchmark | exe at `-O0` (run / compile) | same source at `-O2` (run / compile) | C `-O3` |
  | --- | --- | --- | --- |
  | aggregate | 4091 ms / 5.4 s | 609 ms / 1.4 s | 3.8 ms |
  | json_scan | 4189 ms / 0.8 s | 738 ms / 1.8 s | 2.9 ms |
  | json_parse | 6791 ms / 0.8 s | 1753 ms / 3.9 s | 9.1 ms |

  So 4x to 7x of the gap is the `-O0` flag and the remaining 160x to 250x
  is the switch-dispatch stack machine, which clang cannot turn back into
  loops. The first compile of aggregate at `-O0` includes a cold start.
  `exe` stays a correctness oracle; the C and C++ reference programs in
  `benchmarks/` are the speed baseline.

Targets for acceptance of the whole programme:

- native `-O2`: within 2x of C `-O3` on all three benchmarks; `-O3` within
  1.5x on aggregate.
- vm `-O2` with the Phase 4 kernel: at least 4x faster than today's VM on
  all three benchmarks (interpretation time, compile time excluded).
- Compile time of `--emit=native -O2` for the 100,000-line compile-speed
  source within 1.5x of `-O0`.

## 8. Testing strategy: one program, many execution forms

### 8.1 What exists

- `tests/unit/compile_run/` holds about 3,570 doctest cases. 962 are in `vm/`
  and 927 in `native_backend/`. Each case embeds a `.prime` source as a raw
  string, writes it to scratch, builds a `./primec --emit=<kind> ...` shell
  command by hand, and checks an exit code or a redirected stdout file.
- The backend is hard-coded per file and per case. 472 of the 818 distinct VM
  test programs also appear verbatim in the native suite: the same program,
  two files, two command lines, two expectations.
- Cross-backend checks are hand-rolled per feature: math conformance uses
  `exe` as the oracle and compares `vm` (and `native` only under an Apple
  arm64 `#if`); reflection runtime tests spell out all three backends inline;
  the vector/map conformance helpers have their own loops.
- Every case spawns at least one `primec` process (full parse, semantics and
  lowering) and, for native, the produced binary; `exe` cases additionally
  run `clang++`, which is why those shards have 900-second timeouts and a
  content-addressed compile cache.
- CTest registration (`addPrimeStructManagedDoctestSuite`,
  `scripts/checks/check_test_registration.py`) needs a statically enumerable case
  list per binary and filter: shards are `--first/--last` ranges that must
  tile the real case count exactly. A matrix design must therefore keep "one
  program = one doctest case" or change the guard.
- Most cases fit two mechanical shapes: 731 VM cases are "run, check exit
  code" (447 also redirect stdout), and 362 native cases are "compile, run,
  check exit code". The rest check diagnostics, files, or multi-step output.

### 8.2 Design

Separate **what** a test asserts (a program and its expectation) from **how**
it is executed (a backend configuration), and let one declaration run under
every applicable configuration.

```cpp
// tests/support/ProgramMatrix.h (new)
struct ProgramCase {
  std::string_view name;
  std::string_view source;        // .prime text; "{scratch}" is substituted per run
  ProgramExpectation expected;    // exitCode(n) | stdoutIs(text) | stdoutMatches(oracle) | compileError(substr)
  ProgramRequirements requires;   // effects/features: heapAlloc, fileIo, hostCalls, dynamicStrings, lambdas...
  std::vector<std::string> programArgs;
};

struct ExecutionConfig {
  std::string_view backend;       // "vm", "native", "exe", "wasm"
  OptimizationLevel level;        // O0..O3
  std::vector<std::string> passOn, passOff;   // --opt-pass / --no-opt-pass
  bool fusedVm = false;           // Phase 4 vm-fuse on/off
};

// Runs `program` under every config that its requirements and the host allow,
// checks the explicit expectation when present, and checks that every config
// agrees with the oracle config (vm, O0) on stdout and exit code.
void runProgramMatrix(const ProgramCase &program, std::span<const ExecutionConfig> configs);
```

- **One doctest case per program.** `PROGRAM_CASE(...)` expands to exactly
  one `TEST_CASE` whose body calls `runProgramMatrix` with the suite's config
  set; configurations become `SUBCASE`s so a failure names the config. Case
  counts stay static, so the registration guard and sharding are unchanged.
- **Oracle, not just literals.** The `-O0` VM is the reference. A program
  with a literal expectation is checked against it; every other config is
  checked for parity with the oracle (stdout, exit code). Float formatting
  differences use the allowlist mechanism math conformance already has.
- **Requirements, not `#if`.** Backend and platform availability is decided
  at run time: `native` unavailable on this host, `CallHost`/dynamic strings
  VM-only, lambdas rejected on vm/native, `exe` needing a C++ compiler. A
  skipped config is logged by name, never silent, so coverage is visible.
- **Compile once in process.** The runner calls `runCompilePipeline` and
  `prepareIrModule` once at `-O0`, then for each config copies the
  `IrModule`, runs `optimizeIrModule(level, passes)`, and executes:
  - `vm`: in process through `Vm::execute`, with program output captured
    through an output sink on the VM host (today prints go straight to
    `::write`/`fwrite` in `VmIoHelpers.cpp`; the sink is also what embedders
    want). The fused kernel is the same entry point with a flag.
  - `native`: `NativeEmitter::emitExecutable` to scratch, then spawn the
    binary (milliseconds; no `primec` process).
  - `exe`: only in explicitly opted-in oracle suites, keeping the existing
    compile cache; never in the default matrix.
  - `wasm` (optional): through the existing `runWasmMainViaNode` when Node
    is present.
  A six-config matrix then costs about what two process spawns cost today,
  so the 5-second per-case guardrail holds.
- **Config sets per suite.** Each suite picks its default set (for example
  `{vm O0, vm O1, vm O2, vm O2 fused, native O0, native O2}`); a
  `PRIMESTRUCT_TEST_MATRIX=vm:O2,native:O3` environment variable narrows it
  for local debugging only and is not used in CTest registrations, so the
  tiling guard needs no change.
- **Pass-specific tests stay separate.** A pass's own behaviour is checked by
  golden `--dump-stage=ir-optimized` text (deterministic) in
  `tests/unit/ir_pipeline/optimizer/`, one `TEST_CASE` per pass per shape,
  plus `--opt-verify-each` runs. The matrix proves the program still behaves;
  the golden test proves the pass did what it claims.
- **Differential fuzzing** (Phase 0.5) uses the same runner with generated
  stack-IR modules instead of sources: a seeded generator produces balanced,
  validated IR; `-O0` VM is the oracle; a fixed number of `TEST_CASE`s each
  cover a seed range so the count is static.
- **Benchmarks reuse the configs.** `scripts/dev/benchmark.sh` iterates the same
  `ExecutionConfig` names (`BENCH_CONFIGS=vm:O0,vm:O2,native:O2`) so the perf
  gate and the correctness matrix describe configurations the same way.

Status (2026-10-03): the runner exists as `tests/unit/program_matrix/program_matrix.h` (TODO-5465). It differs from the
in-process design above in one respect: every config runs through the built `primevm`/`primec` (as the compile-run
suites do), so no VM output sink is needed (TODO-5464 is deferred). A `ProgramCase` carries the source, the expected exit
code and stdout, per-family stderr, extra flags and skip/only lists; `runProgramMatrix` runs it on `vm-step-O0`, `vm-O0`,
`vm-O2`, `native-O0`, `native-O2` and, with `PRIMESTRUCT_MATRIX_CONFIGS=all`, `optexe-O2` and `exe` (the gate runs those two through the `PrimeStruct_primestruct_program_matrix_<suite>_slow_<first>_<last>` ctest entries, which set `PRIMESTRUCT_MATRIX_CONFIGS=slow`: the first config as oracle plus the slow ones, three cases per entry). With no expected exit
code the configs must agree with the first (the checked VM step kernel). `primestruct.program_matrix.control` holds the 22
mechanical cases of the native control suite and `primestruct.program_matrix.optimizer` eight programs with the shapes the
optimizer and the optimizing backends work on (short-circuit conditions, loops, calls, recursion, strings, floats, heap
collections, output inside loops); all pass on all seven configs. The migration of the duplicated vm/native cases is
TODO-5466. Other differential checks that already exist: `scripts/checks/differential_opt_check.py` (850-program corpus against
optexe, native and the step kernel), `primestruct.ir.vm_fast_kernel`, `primestruct.ir.optexe` and
`primestruct.ir.native_codegen` (IR-level programs against the VM).

### 8.3 Migrating the existing tests

1. Land `ProgramMatrix.h` and port one small suite by hand (for example
   `native_backend.control`, 31 cases) to validate the API and the capture
   path. Register it with the normal sharding and inventory steps.
2. Write `scripts/dev/migrate_compile_run_cases.py` that recognises the two
   mechanical shapes above (exit-code-only, stdout-redirect, compile+run) and
   rewrites them to `PROGRAM_CASE` declarations, keeping case names and order
   so shard ranges stay valid. It reports every case it could not convert;
   those keep their current form and are converted by hand or left as is.
3. Deduplicate: the 472 programs present in both `vm/` and `native_backend/`
   become one `PROGRAM_CASE` each under a backend-neutral
   `tests/unit/compile_run/programs/` tree with one matrix run covering both
   backends. The script emits a count reconciliation (old vm + old native -
   duplicates = new) so no program is lost, and the suite files, shards, and
   `tests/TEST_INVENTORY.md` are regenerated in the same change.
4. Replace the per-feature cross-backend loops (math conformance,
   reflection runtime, vector/map conformance) with `runProgramMatrix` and
   their existing allowlists; delete the Apple-only `#if` guards in favour of
   requirements.
5. Leave diagnostics tests (compile errors, dump comparisons) and
   file-system side-effect tests alone unless they are runnable programs; the
   matrix is for programs that execute.

Expected outcome: every runnable program in the corpus runs at every level on
every available backend by default, new programs are written once, and the
total test wall time goes down because the dominant cost (a `primec` process
per case) is paid once per program instead of once per backend.

## 9. Starting with the C++ emitter

`IrToCppEmitter` (`compiler/backends/registry/src/IrToCppEmitter*.cpp`, about 1,600 lines) emits
a stack machine in C++: every function is `while (true) { switch (pc) { case
N: ... } }`, one `case` per IR instruction, with the operand stack in a
`std::deque`-backed `PsStack`, locals in a `std::vector<uint64_t>`, a
`psEnsureStack` underflow guard before every pop, and functions split into
1,024-instruction chunks so clang can compile the switch. The `pc` variable is
loop-carried and the deque is opaque, so clang cannot recover the loop
structure: even built at `-O2` the output is still 160x to 250x slower than C
on the benchmarks (section 7), and `exe` itself builds at `-O0`.

Doing the register form here first is attractive:

- It is the same `IrModule -> CFG -> virtual registers -> emit` pipeline the
  native backend needs, minus register allocation and instruction selection,
  which clang does. Each basic block becomes a label, each pure instruction
  becomes `uint64_t vN = <expr>;`, `JumpIfZero` becomes `if (vK == 0) goto
  L_M;`, promoted locals are C++ scalars, pinned locals stay in a
  `uint64_t frame[N]` so `AddressOfLocal` arithmetic and `LoadIndirect` keep
  their byte-offset semantics. No `pc`, no operand stack, no underflow guards
  (validation proves balance), no chunking (clang handles large structured
  functions; a fallback to the `-O0` emitter above a size threshold is cheap).
- It validates `mem2reg`, the escape rule, edge moves, and the pass pipeline
  on the whole compile-run corpus with an independent consumer before any
  native register allocator exists. Bugs in the register form show up as
  `exe` parity failures in the matrix.
- It produces the missing speed oracle: how fast this IR can run with a
  mature backend. If `exe -O2` still trails the C reference, the gap is IR
  quality (Phases 1-2); if it matches, the remaining native gap is codegen
  (Phase 3).
- The print, file, heap and string helpers in the generated preamble are
  reusable as functions taking values instead of popping a stack. The heap
  owner scan (`psResolveHeapSlot`) needs the same O(1) fix as the VM.

Things to settle while doing it:

- Semantics parity. The current C++ emitter computes `AddI64` as
  `int64_t left + right` and `DivI64` as `left / right`, which is undefined
  behaviour on overflow and on zero or `INT64_MIN / -1`, while the VM wraps
  in `uint64_t` and faults on a zero divisor. The register-form emitter should
  use the shared pure-opcode semantics (Phase 1.3) so all four execution
  forms agree bit for bit, and divisor checks must stay explicit.
- `i32` opcodes. `emitBinaryI32` narrows to 32 bits where the VM and native
  operate on the 64-bit slot; the differential matrix will expose any
  program where that differs, and the shared semantics table decides which
  is right.
- Chunking. Functions above a size threshold fall back to the `-O0` emitter
  rather than splitting labelled code across functions.

### 9.1 A separate `optexe` emit kind (recommended)

Add the register-form emitter as new emit kinds next to the old ones rather
than changing `exe`/`cpp` in place:

- `optexe` (compile) and `optcpp` (source only), following the existing
  user-facing / `-ir` split: `optexe-ir` and `optcpp-ir` are the registered
  backends, `resolveIrBackendEmitKind` maps the short names. `optcpp` is
  worth having because reading the generated source is the main way to debug
  an emitter.
- `exe` and `cpp` stay exactly as they are, so they remain an independent
  oracle for the matrix runner (section 8): same IR, two unrelated C++
  generators must agree. When `optexe` has run the corpus clean at every level,
  the alias flip is one line in `resolveIrBackendEmitKind`, and the old
  emitter can then be deleted or kept as `-O0`.
- `optexe` always uses the register form; the `-O` level only selects which
  middle-end passes run before it. The host compile flag is a separate
  decision: `exe` uses `-O0` for compile speed, `optexe` should default to
  `-O2` (measured above: 1.4 to 4 s compile versus 0.8 to 5 s at `-O0` for the
  old output) with a pass-through override.
- Registration touches: `EmitKind.cpp` (list, usage text, alias map),
  `IrBackends.cpp` (backend class, registry array size), `IrBackendProfiles.cpp`,
  `OptionsParser.cpp` (default output name), the backend-architecture and
  registry tests that enumerate backends, `README.md`, and the spec index.
  No change to `prepareIrModule`'s contract.
- Unsupported constructs (for example `CallHost`, which is VM-only) fail with
  a clear diagnostic rather than falling back per function; the old emitter's
  calling convention (shared `PsStack&`, `sp`) differs, so mixing forms inside
  one module is not worth the adapter.
- Risk to measure early: clang `-O2` time and memory on very large
  goto-style functions. The old emitter chunks at 1,024 instructions to stay
  compilable (TODO-4747 started from a 15MB generated file). Run `optexe` on
  the 100,000-line compile-speed source and keep the existing 12 s baseline
  gate; above a size threshold use `__attribute__((optnone))`/`-O1` for that
  function instead of splitting it.

#### Implementation status and measurements (2026-10-03)

Update (2026-12-12): the emitter now works from the typed SSA form (`SsaModule`), not the stack form described next.
Each SSA value is a C++ expression folded into its single use, or a variable `v<n>` when it is used twice or across
blocks; block parameters are assigned on the edges; blocks are labels; locals are `l<n>` or slots of `frame`. The
`s<d>` slot variables, the depth bookkeeping from `IrCfg.h` and the expression stack are gone. The generated source is
the same size and the host compile and run times are equal (within noise) or better. The text below describes the
original stack-form emitter.

`optexe` and `optcpp` are implemented in `compiler/backends/opt_cpp/src/IrToOptCppEmitter.cpp` with its runtime text in
`IrToOptCppRuntime.h`. Deviation from the plan above: there is no register form. The emitter works on the stack
form directly, using the shared CFG (`IrCfg.h`) for per-block stack depths: stack depth *d* is the C++ variable
`s<d>`, locals are `l<n>`, blocks are labels, jumps are `goto`. Because depths are proven consistent at joins no
moves are needed, and the host compiler does the register allocation. Functions with `AddressOfLocal`,
`LoadIndirect` or `StoreIndirect` use a `uint64_t frame[N]` array. Local addresses follow the VM's numbering of all
live frames' locals (docs/spec/vm-design.md, Frames & stack): each function takes its first local number from
`rt.localsTop`, and a function that takes local addresses registers its frame in `rt.frames`, so an address a caller
passes resolves in the callee (`ps_resolve` checks the current frame, then the registered ones). The heap keeps the
VM's address encoding and fault text but resolves addresses through an owner table in constant time.

Coverage: every opcode except `CallHost` (host imports; rejected with a diagnostic naming opcode and function).
The host compile flag is `-O<n>` from the command line (default `-O2`) with `-ffp-contract=off` and `-pthread`.

Verification: pure-opcode results over ~6,000 edge-case operand pairs, 60 random programs (plain and IR-optimized),
heap/indirect, string/argv/file and fault tests all compare with the VM (`primestruct.ir.optexe`), and
`scripts/checks/differential_opt_check.py --optexe` runs the 850-program corpus: 514 programs compile and match the VM's
stdout, stderr and exit code (the remaining 336 are compile-error cases or rejected earlier by the native-profile
lowering; none is rejected by the emitter). One systematic difference is accepted and canonicalized in tests: the
sign and payload of a NaN produced by arithmetic is unspecified (the host compiler folds `inf - inf` to the positive
NaN, x86 hardware at run time yields the negative one).

Run time on this machine (seconds; `exe` is the old emitter at `clang++ -O0`):

| program | vm -O0 | vm -O2 | exe | optexe -O2 |
| --- | --- | --- | --- | --- |
| aggregate | 1.25 | 0.95 | 4.12 | 0.0045 |
| json_scan | 1.31 | 1.06 | 4.18 | 0.0116 |
| json_parse | 2.23 | 1.95 | 6.94 | 0.0122 |

These benchmarks have constant inputs, so clang folds much of the work at compile time; the table shows the
ceiling, not what data-dependent programs will see. TODO-5463/5476 add non-foldable rows.

Compile time: for an `n`-statement `main` of arithmetic and branches, clang on the optexe source takes
0.8-1.0 s at n=2,000 and 1.2-1.4 s at n=8,000 at every `-O` level (1.1 MB of C++), against 2.8 s and 8.9 s for the
old emitter at `-O0`. The cost that grows is `primec` itself, before any emitter runs: 3.3 s, 6.5 s, 17 s and 84 s at
n=2,000, 4,000, 8,000 and 20,000 when this was first measured; after removing a discarded second fact collection and
memoizing the name classifiers and indexing query facts by source position in the lowerer it is 1.45 s, 6.4 s and
17.3 s at n=2,000, 8,000 and 20,000 (TODO-5478, done: 4.8x at 20,000, now linear at about 0.87 ms per statement). The reproducer is a `main` of lines like
`assign(total, plus(multiply(total, 3i32), K))`, with an `if` on every seventh line.

Resolved (TODO-5477): the backends used to disagree on i32 overflow. For `total = 2147483647i32; total = total + 1i32`
the VM kept the 64-bit slot (so `total < 0` was false), `exe` wrapped in `int32_t`, and `native` printed 2147483648.
The language rule is now wrapping i32: lowering emitted the pure `SextI32` opcode (schema v27; the I32 opcodes wrap themselves from v49) after user-level i32
add/sub/mul/div/negate (and increment, decrement, abs, pow), and every backend implements it, so the reproducer prints
`-2147483648 1 0 1 -2147483648 -2147483648` on vm, native, optexe and exe (program-matrix cases `i32_wrap_*`).

#### Real calls for web apps (TODO-5734, 2026-11-08)

Until this change almost every call in a web app was a copy of the callee's body: only definitions with two static
call sites and scalar (or plain-struct) parameters were real calls, and reachability ignored method calls, so a
helper called once from a method that was itself inlined 500 times was copied 500 times. Counting inline expansions
per callee during lowering (todo_web at 24b0650d0) showed the shapes: `Pointer<u8>` parameters (`twoWayFind`,
`textLoad`), `never` results (`panic`, 2,220 copies), methods reached only through other methods (`isBoundary`,
`slice`), `mut` struct parameters (`[Writer mut] page`), `mut` receivers of structs with lifecycle helpers
(`String.growFor`), struct results with lifecycle helpers (`String`) and generic handler parameters (`serve`).

What changed (docs/spec/vm-design.md, Real calls and Frames & stack):

- A local address numbers all live frames' locals, so an address of a caller's local is valid in a callee (step kernel,
  fast kernel, `optcpp`/`optexe`); the receiver and every struct, `mut` or Reference argument pass as an address, bound
  at the call site by the same code an inlined call uses.
- The first call site of a definition with that shape reserves it as a real call, unless it is a tiny leaf (at most two
  statements and 12 expression nodes), which stays inline.
- Struct results come back through a block in the caller's frame (the callee's `return` copies straight into it), not a
  heap block copied at every call site.
- A runtime error inside a called function ends the program with the new `Trap` opcode (PSIR v33) instead of returning
  3 from that function.

Generated C++ (`--emit=optcpp`), `primec` time for it, and CPU time (user + sys, `primec` and clang) of the whole
`--emit=optexe` build, on this machine (macOS arm64):

| Program | before: C++ | before: primec | before: optexe CPU | after: C++ | after: primec | after: optexe CPU |
| --- | --- | --- | --- | --- | --- | --- |
| todo_web | 12.7 MB | over 2 min | about 16 min | 1.38 MB | 4 s | 7.3 s |
| hello_button | 6.60 MB | 106 s | 290 s | 1.25 MB | 3 s | 7.6 s |
| web_app | 2.27 MB | 29 s | 72 s | 0.92 MB | 2 s | 4.9 s |
| http_hello | 1.83 MB | 14 s | 42 s | 0.75 MB | 3 s | 4.9 s |

(todo_web's before figures are the ones measured when TODO-5734 was filed; the others were rebuilt at 044f95077.) The
VM is not slower: the run time of the benchmark programs (`primec --emit=vm` CPU less `--emit=ir`, median of 5,
before/after) is aggregate 36.3/25.4 ms, json_scan 33.2/31.0, json_parse 71.0/69.2, call_fib 54.4/54.1 and
float_series 102.0/98.3, and the whole `--emit=vm` run of the HTTP fixtures takes 3.50 s/0.98 s (parse_matrix) and
1.48 s/1.03 s (response_bytes), mostly from compiling less. What is left in todo_web's C++: `main` still inlines
`serve` and `serveUntil` (a `Result` result, TODO-5738). `String.append` with a `string` argument became a real call on
the VM and optcpp (TODO-5741, 2026-11-11: todo_web's `--emit=optcpp` source 1,849,712 to 1,668,906 bytes), and a
struct of 16 slots or more is copied by a loop (TODO-5739, 2026-11-11: 1,668,906 to 1,563,197 bytes).

`Function` parameters taken by `move` or `copy` (TODO-5748, 2026-11-09): the native UI handler registrations
(`AppHandlers.command`, `commandRange`, `onClick`, ...) take their closure by `move`, which kept them inline, so each of
PrimeScroll's 43 registrations copied the vector push and growth code. They are real calls now; the body owns the
closure. PrimeScroll on the VM target: 121,989 lowered instructions to 58,274 (44,950 after the optimizer, from
107,534); its `--emit=optcpp` source 2.38 MB to 1.17 MB and its optexe headless build 1.26 MB to 1.03 MB. The web
examples take no closures by `move` and are unchanged (todo_web 1.38 MB, hello_button 1.25 MB, web_app 0.92 MB,
http_hello 0.75 MB); native has no address ABI yet (TODO-5740), so the native editor stays at 5.7 MB. Since
TODO-5740 the arm64 native backend takes the address ABI too: the native editor went from 5.39 MB to 0.79 MB (after
the pooled heap of TODO-5750), its loop version from 2.19 MB to 0.36 MB.

Suggested order: Phase 0.1-0.3 (flags, pass manager, dumps), Phase 1.1
(shared CFG), then this emitter (done), then the matrix runner (0.5) to run the corpus through it. Phase 3
(register form, native code generator) is the next consumer of the middle end.

## 10. Decisions taken

- Default level is `-O2` for `--emit=native`, `--emit=vm`, `--emit=optexe`/`optcpp` and
  `primevm`, `-O0` under any debug session or trace, for dumps and for the other emit kinds
  (2026-10-03, implemented).
- The `optexe` C++ emitter is the first consumer of the middle end
  (section 9); it works on the stack form with the shared CFG, no register form (2026-10-03).
- This work was developed on the branch `claude/native-instruction-optimization-rc4qu6`
  (2026-10-03, maintainer decision). Later the same day the maintainer asked for the branch to be
  rebased onto `master` and pushed there, and since then finished work lands on `master` directly
  per `AGENTS.md`; the branch only mirrors `master`.

## 11. Open decisions for the maintainer

1. Scope of Phase 3: register-form codegen (proposed) versus peepholes on the
   template emitter only (cheaper, caps out around 2x).
2. Whether a VM JIT that reuses the Phase 3 codegen is wanted later.
3. Whether a PSIR v27 (local extents, shift/bitwise opcodes) is acceptable, or
   the schema must stay frozen for this work.
4. Access to a macOS arm64 machine for Phase 3.6 validation.
5. Whether pointer arithmetic may leave the object a local address names (section 12.5): forbidding it would let the
   escape analysis pin only the addressed object's slots instead of the whole frame, without a PSIR change.

## 12. Native code quality (arm64, 2026-11-09)

Measured on macOS arm64 (Apple M3 Pro, 11 cores) with the release `primec` at 06268bdc7, which includes the address ABI
of real calls on arm64 (TODO-5740). Everything here can be reproduced with `primec --emit=native`, `otool -tv` and
`/usr/bin/time -l`, which reports the instructions retired and cycles of one process. Those counters were used instead
of wall time because a release gate was running in another worktree; load averages are given with each run.

### 12.1 What the arm64 code is

The x86_64 work of Phase 3 (promoted locals, deferred operands, the register allocator of `NativeEmitterRegAlloc` and
`NativeEmitterInternalsX64RegAlloc.h`) never reached arm64: every `if constexpr (!kIsArm64)` in
`NativeEmitterFunctionEmit.cpp` skips it, and the `--opt-report` of PrimeScroll ends with `functions=246
register_allocated=0`. arm64 output is the plain template expander: every IR value goes through a one-register
top-of-stack cache (x26) and a memory value stack (x28), every local is a load or store of its frame slot (x27), and
nothing stays in a register from one IR instruction to the next.

`benchmarks/aggregate.prime`, the first statement of the loop body (`sum = sum + value`, IR `LoadLocal 1; LoadLocal 3;
AddI64; StoreLocal 1`):

```text
ldr  x0, [x27, #0x18]     ; LoadLocal sum
add  x26, x0, #0x0        ;   push: into the cache register
ldr  x0, [x27, #0x38]     ; LoadLocal value
sub  x28, x28, #0x10      ;   push: spill the cached sum to the value stack
str  x26, [x28, #0x8]
add  x26, x0, #0x0        ;   and cache value
add  x0, x26, #0x0        ; AddI64: pop value
ldr  x1, [x28, #0x8]      ;   pop sum
add  x28, x28, #0x10
add  x0, x1, x0
add  x26, x0, #0x0        ;   push the result
add  x0, x26, #0x0        ; StoreLocal sum: pop it
str  x0, [x27, #0x18]
```

With registers this is `add x10, x10, x12`. The loop test (`LoadLocal 4; PushI32 0; CmpGtI32; JumpIfZero`) is 28
instructions: the constant 0 is `movz` plus three `movk #0`, the comparison materializes 0 or 1 with two more
four-instruction constants and two branches, `JumpIfZero` compares that with zero, and the conditional branch is
followed by a `b` to the next instruction (the second word of the range-extension placeholder,
`emitCondBranchPlaceholder`). `cmp x9, #0; b.le` would do.

Shape of the code, by instruction kind:

| | aggregate loop (23 IR instructions) | PrimeScroll `__text` (44,950 IR instructions) |
| --- | --- | --- |
| arm64 instructions | 96 (4.2 per IR instruction) | 192,191 (4.3 per IR instruction, 769 KB) |
| `add xN, xM, #0` moves | 28 (29%), all x0/x26 cache shuffles | 52,548 (27%), 47,903 of them x0/x26 |
| `movk xN, #0, lsl #k` (zero halves of a constant) | 15 (16%) | 42,845 (22%) |
| value-stack loads and stores | 12 (13%) | 16,393 (9%) |
| value-stack pointer bumps (`sub`/`add x28, x28, #16`) | 12 (13%) | 16,393 (9%) |
| frame-slot loads and stores | 12 (13%) | 17,011 (9%) |
| instructions doing the program's work | 5 | |

Further static findings in PrimeScroll: 2,174 `sub sp`/`add sp` instructions, because `emitAdjustSp` moves the stack
pointer in 4,080-byte steps and the entry function's 1 MB value stack takes 257 of them on entry and at every return
(`sub sp, sp, #imm, lsl #12` does it in two); 1,138 branches to the next instruction; 674 compare results materialized
with two four-instruction constants where `cset` is one instruction.

### 12.2 What the IR passes do and do not do

At `-O2` the native target runs `cfg-simplify`, `const-fold`, `peephole`, `copy-prop`, `dead-store` and `if-convert`
(`compiler/ir/src/IrOptimizer.cpp`); `loop-rotate` is VM-only. On PrimeScroll they take 58,274 lowered instructions to 44,950,
cfg-simplify doing most of it. Unreachable functions are not emitted on native since TODO-5747 (3b6c7e162). There is no
inlining pass beyond the lowerer's, no CSE, no LICM and no tail-call pass.

What the IR leaves on the table:

- **Address-taking functions get nothing.** `IrLocalEscape` pins every slot of a function as soon as it executes one
  `AddressOfLocal` (negative offsets are legal, section 6), and `copy-prop`, `dead-store` and register promotion skip
  pinned slots. Struct methods, vector code and the address ABI make that most functions: of the 108 functions in
  PrimeScroll's `--emit=optcpp` output, 101 keep a `frame[]` array. In a loop summing a vector by index
  (`values[index]`, everything inlined) the vector record's address is copied through three locals and the record is
  reread through `LoadIndirect` on every element: 50 IR instructions per element, about 180 arm64 instructions on
  native and 139 on optexe, which resolves each indirect access through its frame table (section 9.1). None of those
  addresses leaves the function, so the indirect accesses could be plain local accesses (`local-sroa`, 12.5; done
  in 12.11).
- **Single-use temporaries survive.** `fib`'s argument binding is `StoreLocal 1; LoadLocal 1; Call`, a temporary read
  once; `dead-store` keeps it because it is read. A register allocator folds it away; the VM and the template emitter
  pay for it.
- **`--dump-stage=ir-optimized` did not show what the native backend gets** (fixed by TODO-5777, 12.7). The dump
  prepared the module for `IrValidationTarget::Any` (`runIrModuleDump` in `compiler/driver/src/CliDriver.cpp`), so
  target-only passes (`if-convert`) were missing from it, and a program with host calls (PrimeScroll) failed with
  "host calls are only supported by the vm target".

At the machine level arm64 has no register allocation, no operand deferral, no immediate operand forms, no
compare-and-branch fusion, no `cset`, no pre- or post-indexed addressing and no branch relaxation (every conditional
branch reserves two words).

### 12.3 Where the time goes

Instructions retired (millions; deterministic) and cycles (millions, the lowest of five runs at load average 6.2 / 8.9 /
19.2) per whole process. An empty program costs 12-13M instructions and 7-8M cycles of process start in every column.
optexe is `--emit=optexe` (the stack IR through clang `-O2`); C is the benchmark's C reference at `cc -O3`. The last
column gives the cycle ratio of this run and of a first run taken earlier the same day (load not recorded).

| program | native instr | optexe instr | C instr | native cycles | optexe cycles | C cycles | native / optexe cycles |
| --- | --- | --- | --- | --- | --- | --- | --- |
| aggregate | 467.7 | 13.7 (folded) | 13.2 (folded) | 73.0 | 9.1 | 8.5 | (5x+ vs 12.4 variant D) |
| call_fib | 485.2 | 221.7 | 78.7 | 113.0 | 78.6 | 31.2 | 1.4-1.8x |
| float_series | 1937.5 | 154.0 | 134.4 | 485.9 | 59.5 | 54.1 | 8.2-8.4x |
| json_scan | 736.2 | 13.5 (folded) | 13.0 (folded) | 143.7 | 7.7 | 6.8 | (folded) |
| json_parse | 991.0 | 118.2 | 117.0 | 196.6 | 32.6 | 29.8 | 4.3-6.0x |
| vector sum by index (1,000 elements, 20,000 times) | 3644.5 | 2779.6 | | 636.2 | 504.0 | | 1.0-1.3x |
| struct method (`a.dot(b)`, 5M calls) | 1233.0 | 689.1 | | 196.3 | 101.8 | | 1.6-1.9x |
| closure call (`Function<int, int>`, 2M calls) | 306.8 | 219.9 | | 51.6 | 36.7 | | 1.4-1.5x |

clang folds aggregate and json_scan to a constant (their inputs are constants), so optexe is no ceiling there; 12.4
gives a hand-written one. The scalar loops (aggregate, json_parse, float_series) are 4x to 8x behind; calls, struct
methods and closures 1.4x to 1.9x; the vector loop is about even because both backends run 50 IR instructions per
element.

The core hides much of the template overhead: native code retires 4 to 8 instructions per cycle, against 2.5 to 4 for
optexe and C on the scalar benchmarks. Removing instructions therefore buys less than their count suggests; what costs
cycles is the chain of stores and reloads through the value stack and the frame slots that every loop-carried value
takes.

### 12.4 What each technique would buy: a hand-written experiment

To settle how much each step is worth on this core without rebuilding `primec`, aggregate's loop was assembled four
ways (`cc` on a `.s` file; variant A is extracted verbatim from the `otool` listing; all variants compute the same
result). Cycles in millions for 5M iterations, including about 7.5M cycles of process start, first run (load not
recorded) / second run (load 6.2):

| variant | what it models | instructions | cycles | vs today |
| --- | --- | --- | --- | --- |
| A | today's template output | 467.9M | 70.7 / 73.0 | 1x |
| A' | A without the `b` to the next instruction after each `b.cond` | 462.6M | 71.5 | 1x |
| B | peepholes on the stack machine: one-instruction constants and immediate operands, no x0/x26 shuffles, pre- and post-indexed value-stack accesses, compare fused into the branch | 142.6M | 40.8 / 47.5 | 1.5-1.7x |
| C | B plus a block-local operand cache: operands in registers inside a block, locals still loaded and stored at every use | 112.6M | 22.5 / 36.3 | 2-3x |
| D | register allocation: the four locals in registers across the loop (`add; madd; add; sub; cmp; b`) | 47.7M | 12.7 / 14.6 | 5-5.6x |

Without process start, D runs the loop in about 1 cycle per iteration against 12.6 for A. The x86_64 register
allocator (section 5, Phase 3) measured the same order of gain there: aggregate 30 to 3.9 ms, json_parse 50 to 13 ms.

### 12.5 Candidates, ranked by gain over effort

| rank | candidate | where it lives | estimated gain | effort | TODO |
| --- | --- | --- | --- | --- | --- |
| 1 | Short immediates and stack adjustments: `movz`/`movn` plus only the nonzero `movk`s, add/sub/cmp immediate forms for a constant operand, `sub sp, sp, #imm, lsl #12` | native arm64 template encoders (`NativeEmitterInternalsArm64Core.h`, `NativeEmitterInternalsArm64Arithmetic.h`) | about 22% less code in every native binary (PrimeScroll `__text` 769 KB to about 600 KB); 15 of aggregate's 96 loop instructions | small | TODO-5770 |
| 2 | Register allocation on arm64: the x86_64 allocator's plan with an arm64 pool and arm64 emission, integer code first | native-only machine pass; the plan (`planNativeRegisterAllocation`, on the shared register form) is already target-independent | about 5x on aggregate (variant D), 3x or more on json_parse; the x86_64 numbers agree | large; split by integer code, calls, floats and address-taking functions | TODO-5772, TODO-5774, TODO-5773, TODO-5775 |
| 3 | IR dumps for the `--emit` target | CLI driver | none by itself; needed to measure 4 and to read what native gets | small | TODO-5777 |
| 4 | Scalar replacement of local addresses that never leave the function (`local-sroa`): their `LoadIndirect`/`StoreIndirect` become `LoadLocal`/`StoreLocal` and the function stops pinning its slots | shared IR pass (VM, optexe, native) | the vector loop's 50 IR instructions per element down by a third or more on every backend; unlocks `copy-prop`, `dead-store` and register promotion in inlined struct and vector code | medium | TODO-5776 |
| 5 | Template operand cache that names the register holding the top instead of copying it to x26; pre- and post-indexed value stack; compare-and-branch fusion and `cset`; one-word conditional branches with relaxation | native arm64 template emitter | 1.5-1.7x on template code (variant B) and about another 30% of code size; matters for every function the allocator leaves on templates | medium | TODO-5771 (built only for the value stack of the templates left after the allocator, 12.13) |
| 6 | Dead stores of frame slots | already an IR pass (`dead-store`); blocked by the pin-everything escape rule | follows from 4 and from decision 11.5 | | (TODO-5776) |
| 7 | Dead code and unreachable functions | done for native (TODO-5747); cold error paths (`PrintString; PushI32 3; ReturnI32` after each bounds check) could be shared per function | small size gain | small | not filed |
| 8 | Code layout (loop alignment, branch placement) | native arm64 | under 1% in the experiment (A'); Apple cores did not show the alignment effects section 5 found on x86_64 | small | not filed |
| 9 | Tail calls (`tail-self-loop`) | shared IR pass | none on the benchmarks or PrimeScroll; bounded stack depth for self-recursive user code | small | not filed |
| 10 | Instruction scheduling | would be a native pass over the register form | none measurable: template code already retires 6-8 instructions per cycle and the bound is store-to-load latency, which scheduling cannot remove | | not filed |

A separate peephole pass over the emitted words would not add anything cheaper than 1 and 5: the redundancy is created
by the templates (a push followed by the pop of the same value), so it is removed where the templates are written,
without rescanning words and rebuilding branch targets and fixups.

Determinism: every candidate is a function of the IR and the target only. IR passes iterate in instruction and
function order like the existing ones; the allocator colours classes in the fixed order the x86_64 one uses; encoder
changes pick an encoding from the value alone. Nothing reads timing, host addresses or unordered containers.

Recommended order: TODO-5770 first (small, shrinks every native binary including PrimeScroll, no risk to the startup
work), then the register allocator for integer code (TODO-5772), where most of the speed is. TODO-5777 and TODO-5776
make struct and vector code eligible, then TODO-5771, TODO-5774, TODO-5773 and TODO-5775.

### 12.6 Result: one-instruction constants (TODO-5770, 2026-11-09)

`Arm64Emitter::emitMovImm64` now writes `movz` or `movn` of one half plus a `movk` only for each half that differs
from the background (0 or 0xFFFF), `movn w` for a 32-bit value with one 0xFFFF half, and `orr xN, xzr, #bitmask`
when the value is a logical immediate and both move forms need two or more words. A constant push builds its value
straight in the cache register x26. A `PushI32`/`PushI64` that feeds `AddI*`/`SubI*` or an integer comparison (and is
not a branch target) becomes that instruction's 12-bit immediate (`add`/`sub`/`cmp`, `#imm, lsl #12`, or the negated
constant through `sub`/`add`/`cmn`); adding or subtracting 0 emits nothing. `emitAdjustSp` moves the stack pointer by
`#pages, lsl #12` and then the low 12 bits, so the entry function's 1 MB value stack is two instructions instead of
257. The compare templates branch over the actual length of their 0 and 1 constants instead of fixed offsets. The
encodings are pinned in `primestruct.ir.native_codegen` (expected words from the system assembler, an interpreter of
the move forms over 4,000 values, and a native run of every add, sub and comparison of edge values against the VM).

Measured with the release `primec` before (f13448ea9) and after, macOS arm64 (M3 Pro); instructions retired are
deterministic; cycles are the lowest of five runs, base and new back to back at load average 11.9 to 12.2:

| | before | after | change |
| --- | --- | --- | --- |
| PrimeScroll `__text` (bytes) | 787,480 | 483,008 | -38.7% |
| PrimeScroll executable (bytes) | 824,362 | 512,458 | -37.8% |
| PrimeScroll arm64 instructions | 196,870 | 120,752 | -38.7% |
| PrimeScroll `movk #0` / `sub sp` and `add sp` | 43,931 / 2,167 | 0 / 273 | |
| aggregate instructions retired (M) | 469.0 | 317.8 | -32.2% |
| call_fib | 486.5 | 337.8 | -30.6% |
| float_series | 1941.0 | 1436.1 | -26.0% |
| json_scan | 736.7 | 448.6 | -39.1% |
| json_parse | 990.5 | 564.3 | -43.0% |
| aggregate cycles (M) | 79.4 | 53.4 | 1.49x fewer |
| call_fib / float_series / json_scan / json_parse cycles (M) | 100.4 / 462.2 / 110.9 / 145.1 | 83.7 / 418.9 / 92.2 / 109.0 | 1.1-1.33x fewer |

PrimeScroll's `__text` had grown from the 768,764 bytes of 12.1 to 787,480 by the time of the change. Every benchmark
prints the same result. The rest of 12.1's shape is unchanged: the x0/x26 shuffles, the value-stack bumps and the
two-word conditional branches are TODO-5771.

### 12.7 Result: IR dumps for the `--emit` target (TODO-5777, 2026-11-09)

`runIrModuleDump` takes the validation target of the backend `--emit` selects (`IrBackend::validationTarget`), and
lowering, validation and the pass pipeline run for it; without `--emit` (and in `primevm`) the target stays `Any`.
`primec --emit=native -O2 --dump-stage=ir-optimized apps/text_editor/main.prime` now prints PrimeScroll's
module (245 functions, 46,180 instructions, the `instructions_after` of its native `--opt-report`) where it failed on
host calls before. `primestruct.ir.optimizer_cli` pins it on a loop with a stepped local: the native dump has the
`if-convert` multiply and one branch fewer, the VM and target-neutral dumps do not, and the native dump's instruction
count equals the native `--opt-report`.

### 12.8 Result: register allocation for integer code on arm64 (TODO-5772, 2026-11-09)

`Arm64Emitter::emitRegisterAllocatedFunction` (`compiler/backends/native/src/NativeEmitterInternalsArm64RegAlloc.h`) emits the
plan `planNativeRegisterAllocation` already builds for x86_64. The plan is unchanged but for 64-bit register masks
(arm64 numbers registers up to 28) and a switch that keeps every class out of the xmm pool. arm64 takes a function
when it has no `Call`/`CallVoid`, no float opcode and no `AddressOfLocal`; `--opt-report` names the reason otherwise
(`calls a function (TODO-5774)`, `float values (TODO-5773)`, `takes a local address (TODO-5775)`).
`PRIMESTRUCT_NATIVE_REGALLOC=0|1` forces it as on x86_64; it is on at `-O2`, the native default.

- Pool, hottest classes first: x21-x25, which no template, host call (AAPCS64 callee-saved) or heap routine changes;
  x19/x20 when no function reads argc/argv; then the template scratch registers x9-x15 and x3-x8, saved in frame
  slots around a template only while live across it. x0/x1 are the scratch registers (x0 also breaks parallel-move
  cycles, x1 carries slot copies and string addresses for `patchAdr`), x17 frame offsets past `ldr`'s 32 KB reach.
  A class that finds no register everywhere gets one frame slot, as on x86_64.
- Inline: integer add, sub, mul, div and neg (three-address, so no two-address copies), `sxtw`, `uxtb`, constants as
  12-bit add/sub/cmp/cmn immediates, a compare fused into `cmp` + `b.cond` before its `JumpIfZero` and `cset`
  otherwise, word and byte loads and stores, `LoadStringByte` (`adrp`/`add` and a register-offset `ldrb`), frame
  slots of pinned locals, edge parallel moves (a conditional jump with moves goes through a trampoline after the
  body), returns and `Trap`. Every other opcode runs its template on the x28 value stack with the cache register off.
- Branches are one word (`b.cond`, `cbz`). When one cannot reach (a function over 1 MB), the emitter state is
  rolled back to a checkpoint and the function emitted again with two-word branches;
  `PRIMESTRUCT_NATIVE_REGALLOC_FAR_BRANCHES=1` forces that form for tests.

aggregate's loop is now the shape of variant D in 12.4, every local in a register: `cmp x23, #0; b.le` out, then
`add x24, x24, x22; mul x21, x22, x22; add x25, x25, x21; add x22, x22, #1; sub x23, x23, #1; b` back (D fuses the
multiply-add into `madd` and tests at the bottom). Measured with the release `primec`, the allocator off (`PRIMESTRUCT_NATIVE_REGALLOC=0`, identical to the
TODO-5770 build) and on, back to back, macOS arm64 (M3 Pro), load average 11.0 to 14.7; instructions retired are
deterministic, cycles the lowest of five runs:

| | instructions before | after | cycles before | after | change |
| --- | --- | --- | --- | --- | --- |
| aggregate | 317.3M | 52.1M | 49.3M | 12.9M | 3.8x fewer cycles |
| json_scan | 446.8M | 89.2M | 79.2M | 23.8M | 3.3x |
| json_parse | 564.7M | 122.6M | 99.5M | 44.8M | 2.2x (4.4x against the 196.6M of 12.3) |
| call_fib, float_series | | | | | unchanged (`/fib` and `/main` call; float_series is floats) |

PrimeScroll: `register_allocated` 0 to 109 of 245 functions (35 call, 101 take a local address), `__text` 483,008 to
479,688 bytes. Every benchmark prints the same result; `scripts/checks/differential_opt_check.py --native` (also with
`PRIMESTRUCT_NATIVE_REGALLOC=1`, which forces the allocator at -O0) differs from the VM only in the six programs it
already did at -O0 (missing host libraries and VM fault checks native has never made).

json_parse runs at about 8 cycles per character against about 5 for C. It is not loop overhead: enabling `loop-rotate`
for native took 4.5M instructions off and no cycles. What is left is the data-dependent branch cascade of its
character dispatch, which is code layout, not register allocation.

### 12.9 Result: registers across calls on arm64 (TODO-5774, 2026-11-09)

The arm64 allocator now takes functions that call. A `Call`/`CallVoid` stores every register live across it
(`regAllocRegistersLiveAcross`) in that register's frame save slot and reloads it after the `bl`: any callee may change
x0-x25 (allocated callees use x21-x25 and x3-x15, template callees x0-x15 and x21, host calls x0-x18), so nothing
survives a call in a register. The result comes back in x0. A function that is not the entry and whose callers are
all register-allocated takes its first eight arguments in x0-x7 instead of on the x28 value stack; the caller moves
them there and the callee moves them home as parallel copies (cycles go through x16, since x0 is an argument), and any
further arguments stay on the value stack as template callees take them all. The prologue stores the caller's frame
and link registers through x17 when their slots are out of `str`'s reach, so it cannot overwrite an argument.

A callee-saved split of the pool was not needed: caller saves cost a store and a load per value live across a call,
which is what a callee-saved register costs in the callee's prologue and epilogue, and leaf functions, where the hot
loops are, pay nothing. `/fib` of call_fib is now:

```text
mov  x23, x0              ; n
cmp  x23, #2
b.ge 1f
mov  x0, x23              ; return n
...                       ; ldr x30; ldr x27; add sp; ret
1: sub x21, x23, #1
sxtw x21, w21
str  x23, [x27, #0x1c8]   ; n survives the first call in its save slot
mov  x0, x21
bl   fib
mov  x22, x0
ldr  x23, [x27, #0x1c8]
sub  x23, x23, #2
sxtw x23, w23
str  x22, [x27, #0x1b8]   ; fib(n - 1) survives the second call
mov  x0, x23
bl   fib
mov  x21, x0
ldr  x22, [x27, #0x1b8]
add  x22, x22, x21
sxtw x22, w22
mov  x0, x22              ; return
```

Measured with the release `primec` before (381b2bc25) and after, back to back, macOS arm64 (M3 Pro), load average
10.4 to 10.9; instructions retired are deterministic, cycles the lowest of five runs:

| | instructions before | after | cycles before | after | change |
| --- | --- | --- | --- | --- | --- |
| call_fib | 337.6M | 160.3M | 69.9M | 30.9M | 2.3x fewer cycles |
| aggregate, json_scan, json_parse | 53.0M, 88.0M, 121.3M | 52.2M, 88.0M, 121.3M | 13.8M, 24.1M, 45.7M | 13.3M, 23.9M, 45.9M | unchanged (no calls in their loops) |
| float_series | 1434.0M | 1444.5M | 396.1M | 399.7M | unchanged (floats, TODO-5773) |
| struct method (`a.dot(b)`, 5M calls, 12.3) | 553.3M | 553.2M | 89.8M | 96.8M | unchanged: the loop is in a `/main` that takes a local address |
| closure call (`Function<int, int>`, 2M calls) | 206.4M | 204.8M | 36.3M | 34.5M | unchanged, for the same reason |

The struct-method and closure-call rows are loops of the shape 12.3 names, written again for this measurement
(`Vec3.dot` called 5M times; a `Function<int, int>` holding a definition, called 2M times through a helper), not
the programs measured there. call_fib's native cycles are now below optexe's 78.6M of 12.3. PrimeScroll: `register_allocated` 109 to 131 of 245
(the other 114 take a local address, TODO-5775), `__text` 479,688 to 473,796 bytes; the snapshot launch medians of
the two builds (`scripts/dev/measure_startup.sh`, ten launches each, alternated twice at load 9 to 14) were within the
run-to-run spread of each other. Every benchmark prints the same result; `scripts/checks/differential_opt_check.py --native`,
also with `PRIMESTRUCT_NATIVE_REGALLOC=1`, matches in 490 programs and differs in the same six -O0 programs as before.

### 12.10 Result: address-taking functions on arm64 (TODO-5775, 2026-11-09)

The arm64 allocator now takes functions that execute `AddressOfLocal`, the last integer blocker. Nothing in the plan
changed: `IrLocalEscape` already pins every local of a function that takes an address, so its plan keeps all locals in
their frame slots and only operands, call results and edge values in registers. `AddressOfLocal` is emitted inline as
`add xd, x27, #offset` (the shifted form, or through x17, for far slots); `LoadIndirect` and `StoreIndirect` were
inline already. A write through an address, in the function itself or in a callee it passed the address to (the
address ABI of real calls), lands in the frame slot the next `LoadLocal` reads; the save slots of 12.9 lie past every
local, where no valid address reaches.

Measured with the release `primec` of TODO-5774 (67eb29445) and after, back to back, macOS arm64 (M3 Pro), load
average 5.5; instructions retired are deterministic, cycles the lowest of five runs:

| | instructions before | after | cycles before | after | change |
| --- | --- | --- | --- | --- | --- |
| struct method (`Vec3.dot`, 5M calls; 12.9) | 552.4M | 327.2M | 91.9M | 47.9M | 1.9x fewer cycles |
| closure call (`Function<int, int>`, 2M calls; 12.9) | 204.3M | 116.5M | 35.0M | 24.0M | 1.46x |
| call_fib, aggregate, json_scan, json_parse, float_series | | | | | unchanged (no local addresses) |

PrimeScroll: `register_allocated` 131 to 245 of 245 functions, `__text` 473,796 to 250,788 bytes (-47%; 483,008 after
TODO-5770). Snapshot launch medians of the two builds (`scripts/dev/measure_startup.sh`, direct exec, ten launches each,
alternated twice, load 4 to 6): event loop reached at 185 and 178 ms before, 168 and 165 ms after; first frame 253 and
250 ms before, 237 and 230 ms after. Every benchmark prints the same result; `scripts/checks/differential_opt_check.py
--native`, also with `PRIMESTRUCT_NATIVE_REGALLOC=1`, matches in 490 programs and differs in the same six -O0 programs
as before; the compiled native editor leaves the same headless call logs as the VM (`PrimeStruct_native_ui_editor`).

Only float code (TODO-5773) is left on templates. Template opcodes inside allocated functions (prints, heap routines,
host calls) still go through the x28 value stack, which is what TODO-5771 now has left to improve.

### 12.11 Result: local addresses that stay in their function (TODO-5776, 2026-11-09)

The shared IR pass `local-sroa` (`compiler/ir/src/optimizer/IrPassLocalSroa.cpp`, -O2, every target but GLSL, before
`copy-prop`) runs a forward analysis over the CFG that gives every local and every operand-stack entry one of three
values: not an address, the frame address of byte offset `k` (from `AddressOfLocal`, copied through
`LoadLocal`/`StoreLocal` and moved by a constant pushed right before an `AddI*`/`SubI*`), or "an address on some path
and not on another". When every address value is only the address of a `LoadIndirect`/`StoreIndirect` or dropped by a
`Pop`, names one aligned slot of the frame on every path, and never meets a different value at a join, the indirect
accesses become `LoadLocal`/`StoreLocal` of that slot (`StoreIndirect` pushes its value, so it becomes `StoreLocal`
with the following `Pop` removed, or `Dup; StoreLocal`), and the address computations disappear. One address that
reaches anything else (a call, a store as data, a comparison, a print, a return, a slot outside the frame) leaves the
whole function as it is, and so does a read or write through an address built only from constants: the gfx smoke
programs (`test_compile_run_smoke_core_gfx_entrypoints.cpp`) read a field through a reference left at 0 (`0 + 16`),
which the VM resolved to slot 1 of the entry frame and native faulted on; rewriting that `/main` made `dead-store`
drop the slot the stray read saw, and the VM result changed from 90 to 2. The 0 was `ShaderLibrary.CubeBasic`,
declared `{0i32}`: a bare scalar in a struct binding's braces is the value, not a field entry, so the struct was
bound as the number 0 and read as its address. The stdlib now constructs it (`{[value] 0i32}`), the validator rejects
a scalar initializer for a struct binding or field, and the programs score 2 on every backend. Address 0 no longer
names the entry frame's slot 0 (local addresses start at the second slot), so a null address faults on the VM and optcpp as it does on native. Other addresses are taken not to name the
frame, the rule `IrLocalEscape` already applies to every function without `AddressOfLocal`. Exact: the rewritten access touches the slot the address named, and an in-range, aligned
frame address cannot fault. With no `AddressOfLocal` left, `IrLocalEscape` pins nothing, so `copy-prop`,
`dead-store`, the optcpp scalar locals and the native allocators treat the slots as ordinary locals.

`benchmarks/vector_sum.prime` (new, with C and C++ references; 1,000 values summed by index 20,000 times): the record
of the vector (count, capacity, storage at slots 1-3) was read through its address, copied into two locals per
element. `/main` now has no `AddressOfLocal`; the inner loop is 33 IR instructions instead of 47, and an element
executes 27 instead of 41 (-34%). PrimeScroll (`--emit=native -O2`): 21 of the 114 functions that took a local
address no longer do; the other 93 pass the address to a real call (the address ABI, 39 functions) or return it
(the closure `make` helpers and the UI app constructors), which is where a finer analysis would have to go. The
functions that return an address of their own frame (48 in PrimeScroll, on the VM and native targets alike) are the
bodies the lowering emits, with `parameter_count` 0, for definitions that stay inline: no `Call` reaches them in
PrimeScroll or in any of the 92 example and benchmark programs scanned, so nothing reads a dead frame. A called
function returns only addresses that came in as parameters: a struct result goes back through the caller's block
(docs/spec/vm-design.md, Real calls), pinned by the program-matrix case "a struct result outlives the callee frame
that built it". The uncalled bodies are gone since TODO-5825 (12.12).

Measured with the release `primec` of TODO-5775 (aaf9d37f8) and after, back to back, macOS arm64 (M3 Pro), load
average 9.8 to 14.6; instructions retired are deterministic, cycles the lowest of five runs:

| | instructions before | after | cycles before | after | change |
| --- | --- | --- | --- | --- | --- |
| vector_sum native | 732.9M | 292.7M | 134.3M | 66.9M | 2.0x fewer cycles |
| vector_sum optexe | 2154.5M | 754.0M | 360.5M | 94.4M | 3.8x |
| vector_sum `primevm` (compile and run) | 97.93G | 62.97G | 17.40G | 10.84G | 1.6x |
| vector_sum C (`cc -O3`) / C++ (`c++ -O3`) | 40.8M / 33.5M | | 12.9M / 11.8M | | |
| aggregate, call_fib, float_series, json_scan, json_parse native | | | | | unchanged (no local addresses; within 0.1% instructions, 5% cycles) |

PrimeScroll: IR after the passes 46,180 to 43,398 instructions, `__text` 250,788 to 241,316 bytes (-3.8%),
`register_allocated` 245 of 245 before and after. Every benchmark prints the same result;
`scripts/checks/differential_opt_check.py --native --levels 1,2`, also with `PRIMESTRUCT_NATIVE_REGALLOC=1`, matches in 491
programs (490 and the new benchmark) and differs in the same six -O0 programs as before. Program-matrix cases
(`primestruct.program_matrix.optimizer`) cover struct fields and vector reads and writes through local addresses (both
rewritten), an address passed to a real call and an address past the frame (both left alone) on every config.

What is left in vector_sum is the bounds check and the element load through the heap address; native still runs 5x
the cycles of C there, which is template code and the two-way branch per check (TODO-5771).

### 12.12 Result: no standalone body for a definition that stays inline (TODO-5825, 2026-11-09)

The lowering no longer emits a function for a definition it inlines at its call sites
(`lowerCallableDefinitionOrchestration` and the `loweredCallTargets` set are gone): the module holds the entry,
function 0, and the bodies of real calls, appended after it in reservation order. A definition reserved up front for
the scalar ABI whose call sites all went another way (a folded branch, a builtin path; `/std/panic/panic` in
`examples/3.Surface/features_overview.prime`) is dropped after the call fixup, the order of the rest kept, so every
function but the entry is reached by a `Call`/`CallVoid`. IR validation now rejects a function that a `Call` reaches
and that returns an address of its own frame (a forward analysis from `AddressOfLocal` through locals, `Dup` and
`AddI*`/`SubI*`; addresses stored in memory and read back are not followed), so the use-after-return shape the
dropped bodies had cannot come back in a called function.

PrimeScroll (`apps/text_editor/main.prime`), release `primec` of 6aa47b811 and after:

| | before | after |
| --- | --- | --- |
| IR functions, `--emit=native` and `--emit=vm` (-O2) | 245 (104 reached by a call) | 104 |
| IR instructions after the passes, native and vm | 60,242 | 54,154 |
| IR functions, `--emit=ir` (`app.psir`, scalar ABI) | 396 (13 reached) | 13 |
| IR instructions, `--emit=ir` | 900,955 | 214,489 |
| `app.psir` (the VM bundle's program) | 122,955,582 bytes | 29,494,998 bytes |
| native executable, `__text` | 241,316 bytes | 241,316 bytes (byte-identical file) |

The native emitter already emitted only the functions a call reaches from the entry
(compiler/backends/native/src/NativeEmitterEmit.cpp), so the native executable does not change and neither does its launch; the
`functions=` count of `--opt-report` drops from 245 to 104 (all register-allocated). The optimizing C++ emitters
pruned the same way (`pruneIrModuleToReachableFunctions`). What shrinks is what the VM loads and what every pass,
validation and the serializer work through: `--emit=native` compile time stayed within noise (2.94 s and 2.96 s, the
lowest of five, load 8 to 27), `--emit=ir` went from 11.4 s to 5.5 s. Over the 58 example and benchmark programs that
lower for the VM, 1,123 functions became 634, all reached; over the 53 that lower for native, 572 became 258. Tests
that leaned on the dropped bodies now use a real call: the GLSL helper-call cases and the `primevm --debug-dap` case
whose breakpoint sits in a function the run never reaches; the embed bytecode fixture was regenerated.
`scripts/checks/differential_opt_check.py --native --levels 1,2`, also with `PRIMESTRUCT_NATIVE_REGALLOC=1`, matches in 491
programs (the benchmarks among them) and differs in the same six -O0 programs as before.

### 12.13 Result: the value stack of the templates that are left (TODO-5771, 2026-11-09)

TODO-5771 was planned when every arm64 function ran on templates: variant B of 12.4 (1.5-1.7x fewer cycles on
template code) and about 30% less code. Restated against the build of 12.12 (96e2a234a) before starting, its
acceptance was already met by the allocator work: aggregate retires 52.4M instructions (the bound was 170M) in
3.6x fewer cycles than after TODO-5770, and PrimeScroll's `__text` is 241,316 bytes, half of the 483,008 after
TODO-5770 (the bound was 25% less). What still runs on templates:

- **Whole functions with float values** (float_series; none in PrimeScroll). The operand cache that names the
  register holding the top, compare-and-branch fusion and the x0/x26 shuffles would all be rewritten by TODO-5773,
  which moves these functions onto the allocator with floats in d-registers. Not built; fusing a float compare
  into its branch is now part of TODO-5773.
- **Template opcodes inside allocated functions** (prints, heap routines, host calls, string conversions). Their
  operands go onto the x28 value stack and come straight back off: PrimeScroll had 1,651 pushes and 1,651 pops at
  two instructions each (`sub x28` + `str`, `ldr` + `add x28`), 6,604 of its 60,329 instructions (11%), plus 368
  `b` to the next instruction after the two-word conditional branches inside templates. None of the benchmark
  loops runs a template, so the gain is code size, not speed: worth the small change below, not the planned
  operand cache.

What changed (`NativeEmitterInternalsArm64Core.h`, `NativeEmitterInternalsArm64Arithmetic.h`):

- The value stack keeps its top at `[x28]` instead of `[x28, #8]`: a push is `str reg, [x28, #-16]!` and a pop
  `ldr reg, [x28], #16`, one instruction each.
- A pop that follows its push becomes `mov` (`add rd, rn, #0`), or nothing for the same register: the push's
  store is removed from the buffer. This also holds for a run of pushes popped in reverse (two operands of a host
  call), unless a move of the run writes the register an earlier push saved. Any other word ends the run, and so
  does reading `currentWordIndex()`, through which every label, branch site and instruction offset is taken, so a
  path that jumps between a push and its pop always finds the store.
- Conditional branches inside a template are one `b.cond` word (their targets are in the same template); only
  `JumpIfZero` of a template function, whose target may be past 1 MB, keeps the two-word form.
- A template comparison's 0 or 1 is `cset` instead of two constants and two branches.

`primestruct.ir.native_codegen` pins the words (fused pushes and pops; a label and a clobbered register that keep
the store) and the disassembly of a print in an allocated function: `add x0, x22, #0x0; cmp x0, xzr; b.ge`, and no
access through x28 in the whole function.

Measured with the release `primec` before (96e2a234a) and after, back to back, macOS arm64 (M3 Pro), load average
28 to 31; instructions retired are deterministic, cycles the lowest of five runs:

| | before | after | change |
| --- | --- | --- | --- |
| PrimeScroll `__text` (bytes) | 241,316 | 220,928 | -8.4% |
| PrimeScroll arm64 instructions | 60,329 | 55,232 | -8.4% |
| PrimeScroll value-stack pushes / pops (instructions each) | 1,651 / 1,651 (2) | 224 / 224 (1) | |
| PrimeScroll `b` to the next instruction | 368 | 0 | |
| float_series instructions retired / cycles (M) | 1433.6 / 394.5 | 1293.4 / 395.7 | -9.8% instructions, cycles unchanged |
| aggregate, call_fib, json_scan, json_parse, vector_sum | | | unchanged (within 0.2% instructions, 5% cycles); no template in their loops |

float_series retires 140M fewer instructions in the same cycles: its loop is bound by the stores and reloads through
the value stack and frame slots (12.3), which only TODO-5773 removes. Every benchmark prints the same result;
`scripts/checks/differential_opt_check.py --native --levels 1,2`, also with `PRIMESTRUCT_NATIVE_REGALLOC=1`, matches in 491
programs and differs in the same six -O0 programs as before.

### 12.14 Result: floats in d-registers (TODO-5773, 2026-11-10)

The arm64 allocator now takes functions with float values, the last kind it left on templates: every function of
every benchmark and of PrimeScroll is register-allocated. The plan is the x86_64 one: a class that only float
operations touch is coloured from a float pool, the others stay in general registers as before. What changed:

- `planNativeRegisterAllocation` takes the target's float registers (`RegAllocFloatRegisters`: a pool, and whether
  a float comparison before its `JumpIfZero` is fused into the branch) instead of a switch that turned the xmm
  pool off; x86_64 passes its xmm2-xmm15 pool and no fusion, as before. `regAllocRegistersLiveAcross` numbers float
  registers from a base the target names (x86_64 16, arm64 32).
- arm64 pool: d8-d15 first, then d16-d31 and d2-d7; d0 and d1 are the scratch registers, as in the float
  templates. AAPCS64 has C functions keep the low 64 bits of d8-d15, so no template, host call or heap routine
  changes them and a value there is never saved around one; a live d16-d31 or d2-d7 is saved in its frame slot
  around a template. Across a `Call` every live float register is saved, d8-d15 too, as every general register
  is: allocated callees use the same pool and save nothing (12.9 measured callee-saved splits as not worth it).
  A function with float registers gets 64 register save slots (dN at 32 + N) instead of 32.
- A float value in a d register holds the bit pattern a general register would: an f32 in the low 32 bits (every
  write of an s register clears the rest, so `fmov` to a general register gives the template's value). Values
  move with `fmov` where a template, call, return, edge copy or integer operation takes them; arguments of real
  calls stay in x0-x7 whatever their type, so a callee's float parameter starts with `fmov dN, xK`.
- Inline: `fadd`/`fsub`/`fmul`/`fdiv` (three-address), `fneg`, `scvtf`/`ucvtf` and `fcvtzs`/`fcvtzu` from and to
  the whole 64-bit register as the templates convert (an f32 converts directly: the templates' widening to f64 is
  exact), `fcvt` between widths, `ldr`/`str dN` for pinned locals and spill slots, and returns. A float compare is
  `fcmp` (`fcmp dN, #0.0` against +0.0) and `cset`, or `fcmp` + `b.cond` fused into its `JumpIfZero`, with MI for
  < and LS for <= so that every comparison but != is false on NaN, as the templates and the VM.
- Float constants: `fmov dN, xzr` for +0.0, `fmov dN, #imm` (or `fmov sN, #imm` for an f32) when the 8-bit float
  immediate builds the pattern, otherwise the integer move sequence into x1 and `fmov dN, x1`.

float_series' loop is now eight instructions, every value in a register (`sum` d11, `sign` d9, `denominator`
d10, the counter x21):

```text
cmp   x21, #0x0
b.le  done
fdiv  d8, d9, d10
fadd  d11, d11, d8
fneg  d9, d9
fmov  d1, #2.0
fadd  d10, d10, d1
sub   x21, x21, #0x1
b     loop
```

Measured with the release `primec` before (5ed613999) and after, back to back, macOS arm64 (M3 Pro), load average
14.1 to 15.6; instructions retired are deterministic, cycles the lowest of five runs:

| | instructions before | after | cycles before | after | change |
| --- | --- | --- | --- | --- | --- |
| float_series native | 1294.8M | 192.3M | 410.5M | 54.4M | 7.5x fewer cycles |
| float_series optexe | | 153.6M | | 50.7M | native at 1.07x optexe's cycles (8.2-8.4x in 12.3) |
| aggregate, call_fib, json_scan, json_parse, vector_sum | | | | | byte-identical executables |

PrimeScroll has no float values: `register_allocated` 104 of 104 and `__text` 220,928 bytes before and after, the
executable byte-identical. Every benchmark prints the same result. `primestruct.ir.native_codegen` pins the exact
disassembly of a float loop (locals in d8/d9, `fcmp d8, d1; b.pl` fused, `fmov` immediates), floats live across a
print (not saved) and a call (saved and restored as `str`/`ldr d`) with an integer and a float argument, the
callee's `fmov d9, x1` and `scvtf`, and every f32 and f64 comparison of zeros of both signs, NaN and infinity (as
`cset` and fused, against a register and an immediate), arithmetic and conversions against the VM.
`scripts/checks/differential_opt_check.py --native --levels 1,2`, also with `PRIMESTRUCT_NATIVE_REGALLOC=1` (which now
allocates float functions at -O0 too), matches in 491 programs and differs in the same six -O0 programs as before.

What is left: a float constant that has no 8-bit immediate is built through x1 at each use, also inside a loop
(no constant pool and no hoisting); none of the benchmark loops has one.
