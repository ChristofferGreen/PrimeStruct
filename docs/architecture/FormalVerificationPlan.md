# Agent-Native Formal Verification: Plan

Classification: **design direction**. Implemented so far: the existing `[pure]`, `require(...)`, `ensure(...)`, parameterless `[test]`, `SsaModule`, and `primec --emit=outline` foundations, the Tier 1 interval/linear analysis over `SsaModule` (`TODO-7721`, section 5.1; it publishes discharge facts and proves nothing about source contracts yet), bounded `forall`/`exists` (`TODO-7719`), parameterized `[test]` properties (`TODO-7720`), and the proof transforms of section 3.1 and 3.4 (`TODO-7723`: `[prove]`, loop `[invariant]`/`[decreases]`, `assert`, `assume`, `[ghost]`; parsed, validated, published as proof annotations in the semantic product and erased before codegen; `docs/spec/host-and-core-library.md`, Proof constructs; `TODO-8007` extended `[ghost]` to the parameters of struct methods, templates and lambdas and to struct fields). No source-level proof exists yet (no `--prove`, no SMT). The phased implementation leaves are tracked as `TODO-7719` through `TODO-7729`, plus the prerequisite `TODO-7741` (`TODO-7740`, the overflow decision, is finished), in `docs/roadmap/todo.md`. Only Phase 1 and the Tier 1 analysis are active; the later phases are deferred until their prerequisites hold (section 7).

## 1. Goal

Make PrimeStruct a best-in-class systems language for **LLM-authored, human-trusted code** by adding automated formal verification that:

- uses PrimeStruct's existing envelope syntax (`[pure]`, `require(...)`, `ensure(...)`, `[test]`),
- avoids the all-or-nothing "proof cliff" by unifying runtime checks, property-based testing, bounded model checking, and unbounded SMT proofs under one contract surface,
- gives LLM agents deterministic, **VM-confirmed counterexamples** and structured failure classification (`--emit-diagnostics`) instead of opaque solver errors,
- prevents spec-gaming / reward-hacking via automatic vacuity checks, transitive Trust Debt in `primec --emit=outline`, and contract change highlighting in PrimeScroll, and
- rewards verified code with **zero-cost runtime check erasure** (bounds, division-by-zero, overflow, and redundant contract checks), without adding full dependent types or an interactive tactic engine like Lean.

## 2. The Verification Continuum (Trust Ladder)

One contract syntax drives the upper rungs of the Trust Ladder in `docs/architecture/AiWorkflowPlan.md` (§5.3):

| Rung | Surface | Engine | Guarantee |
| :--- | :--- | :--- | :--- |
| **Contracted** | `require(...)` / `ensure(...)` | Lowered runtime checks | Deterministic runtime traps (implemented) |
| **Property-Tested** | `[test require(...)]` with parameters | Deterministic VM + shrinking | Fast randomized + edge-case falsification with minimal counterexamples |
| **Bounded Proved** | `[prove(bounded(N))]` | SMT / Bounded Model Checking | Exhaustive proof up to bound `N` without requiring loop invariants |
| **Unbounded Proved** | `[prove]` | Tier 1 C++ interval/linear pass + Tier 2 SMT-LIB2 (Z3/cvc5) | Mathematical proof for all inputs + runtime check erasure |

## 3. Proposed Surface API

### 3.1 Pure Function Contracts, Bounded Quantifiers, and Loop Proofs

```prime
[i32 pure prove
 require(count(values) > 0)
 ensure(result >= 0, result < count(values))
 ensure(forall(k in 0..count(values)) { values[result] >= values[k] })]
index_of_max([vector<i32>] values) {
  [i32 mut] best{0}
  for([i32 mut] i{1}; i < count(values); ++i)
      [invariant(0 <= best, best < i, i <= count(values))
       invariant(forall(k in 0..i) { values[best] >= values[k] })
       decreases(count(values) - i)] {
    if(values[i] > values[best]) {
      best = i
    }
  }
  return(best)
}
```

- **Bounded quantifiers (`forall(k in a..b) { P }`, `exists(k in a..b) { P }`)** are dual-mode: executable on the VM/native/C++/Wasm for runtime checks and property testing, and directly translatable to SMT for static proof.
- **Loop transform envelopes (`[invariant(...) decreases(...)]`)** attach to `for` and `while`; `decreases(...)` proves termination (including lexicographic tuples) and implicitly requires non-negativity.
- **Implicit safety obligations:** `[prove]` automatically generates VCs for array/vector/slice bounds, division/modulo by zero, and unreachable trap paths. Integer overflow is not one of them: every integer type wraps two's-complement by definition (`docs/spec/type-system.md`, decided 2026-12-15 in `TODO-7740`), so overflow is an intent check the user writes in `ensure(...)` (for example `ensure(result >= lo)` on a midpoint), and there is no runtime overflow check to erase. Check erasure is the last phase and is opt-in (section 5).
- **Module-level policy:** `[namespace pure prove]` enforces proof across all definitions in a namespace.

**As implemented (`TODO-7723`):** a definition carries one `ensure(...)` and the result type is written as `return<T>` or as the single bare type (`[i32 pure prove require(...) ensure(...)]`), and both spellings work for an `ensure` that holds a quantifier (`TODO-8006`); the compiler rejects a second `ensure`. `old(...)`, `modifies(...)`, struct invariants, refinement aliases and `[lemma]` are later phases.

### 3.2 Parameterized `[test]` and One-Word Promotion to `[test prove]`

```prime
[test
 require(is_sorted(values), k >= 0, k < count(values))]
binary_search_finds_present_element([vector<i32>] values, [i32] k) {
  [i32] idx{binary_search(values, values[k])}
  check(idx >= 0)
  check(values[idx] == values[k])
}

[test prove]
reverse_is_involution([vector<i32>] values) {
  [vector<i32> mut] copy{values}
  reverse_in_place(copy)
  reverse_in_place(copy)
  check(count(copy) == count(values))
  check(forall(k in 0..count(values)) { copy[k] == values[k] })
}
```

- Under `primec --test`, parameterized `[test]` runs a deterministic, seeded generator guided by `require(...)` with automatic counterexample shrinking on the VM.
- Adding `prove` (`[test prove]`) promotes the same test into a statically proved theorem under `primec --prove`: `require(...)` becomes assumptions and `check(...)` becomes proof obligations.

### 3.3 Framed Mutation (`Reference<T> mut`, `old(...)`, `modifies(...)`)

**Prerequisite (`TODO-7741`, done):** this section assumes `Reference<T> mut` is an exclusive mutable borrow. The compiler rejects a second live borrow of a place that a `mut` reference is borrowing, a use of that place through its own name, and two overlapping borrowing arguments to one call (`TODO-7741`, `docs/spec/pointers-and-references.md`, "Exclusivity of `Reference<T> mut`"; `Pointer<T>` and `[unsafe]` bodies stay outside the rule), so framing proofs are sound for safe code. With exclusivity enforced, mutable parameters translate into pure input-to-output state transitions without general pointer-aliasing separation logic:

```prime
[void prove
 modifies(values)
 ensure(count(values) == old(count(values)))
 ensure(forall(k in 0..count(values)) { values[k] == old(values[count(values) - 1 - k]) })]
reverse_in_place([Reference<vector<i32>> mut] values) {
  [i32] n{count(values)}
  [i32 mut] left{0}
  [i32 mut] right{n - 1}

  while(left < right)
      [invariant(0 <= left, left + right == n - 1, count(values) == n)
       invariant(forall(k in 0..left) {
         values[k] == old(values[n - 1 - k]) && values[n - 1 - k] == old(values[k])
       })
       invariant(forall(k in left..right + 1) { values[k] == old(values[k]) })
       decreases(right - left)] {
    [i32] tmp{values[left]}
    values[left] = values[right]
    values[right] = tmp
    ++left
    --right
  }
}
```

- Non-`mut` parameters are framed as unchanged automatically.
- `old(expr)` references entry-state values; `modifies(place)` narrows allowed mutation (e.g., struct fields or slice ranges).

### 3.4 Data Invariants, Refinement Aliases, Ghost State, and Lemmas

- **Struct invariants:** `[struct invariant(capacity > 0, len >= 0, len <= capacity)]` is proved at construction and preserved at every mutating method exit, then assumed whenever a value of the struct is received.
- **Refinement aliases:** `[type where(value > 0)] Positive { i32 }` erases to `i32` at runtime and desugars to boundary `require`/`ensure` obligations.
- **Proof hints (erased before codegen):**
  - `assert(pred)`: verified mid-body checkpoint.
  - `[ghost]`: verification-only locals, parameters, or fields.
  - `[lemma pure prove ...]`: `void` inductive helper whose `ensure(...)` can be instantiated in proofs.
  - `assume("reason", pred)`: explicit escape hatch, always surfaced as Trust Debt and rejected by `--prove-strict`.

## 4. Agent-Native Proof Loop and Anti-Cheat Guardrails

### 4.1 VM-Confirmed Counterexamples and 4-Class JSON Diagnostics

When SMT fails to prove a VC, `primec --prove` replays the solver's model on the deterministic VM and classifies the result in `--emit-diagnostics`:

1. `counterexample_confirmed`: VM reproduced the violation from entry; includes concrete shrunk input and execution trace.
2. `invariant_too_weak`: Base case passed and VM found no concrete entry-to-fault failure; includes the symbolic state satisfying the current invariant that breaks the next step/postcondition, plus unconstrained locals.
3. `callee_contract_insufficient`: Failure depends on an unconstrained return value of a callee; names the callee and missing `ensure(...)` fact.
4. `solver_timeout`: Deterministic solver step budget (`rlimit`) exhausted; names the VC and top quantifier/nonlinear hotspots.

### 4.2 Anti-Reward-Hacking and Human Trust

- **Vacuity checks:** Automatically check `sat(require)` (rejects contradictory preconditions) and `sat(require && !ensure)` (warns on tautological postconditions).
- **Transitive Trust Debt:** `primec --emit=outline` publishes `proof_status`, `vacuity_status`, and `trust_debt` (`assume`, `bounded(N)`, unproved callees), aggregated up namespaces in PrimeScroll's Box View.
- **Deterministic proof cache:** Content-addressed cache in `.ps/proof-cache/` keyed by `(canonical_vc_hash, solver_version, rlimit)`. No wall-clock timeouts in canonical proof checks.

## 5. Architecture and Explicit Non-Goals

- **Two-tier solver pipeline over `SsaModule` (`docs/architecture/TypedSsaIr.md`):**
  1. **Tier 1 (Built-in C++ pass, zero external deps):** Interval + linear-inequality analysis discharging common bounds, extent, divisor, and `require`/`ensure` checks in microseconds.
  2. **Tier 2 (Pluggable SMT-LIB2 backend, `TODO-7724`, implemented):** Emits VCs from the parsed program (see below) to external Z3/cvc5 under deterministic `rlimit`; section 5.2.
  3. **Check Erasure Pass (last, opt-in):** Removes runtime bounds/divisor/contract checks discharged by Tier 1 or Tier 2, only under an explicit flag and off by default. A bug in the analysis would turn a clean trap into silent memory corruption, so erasure lands only after the proof pipeline is trusted, and every compile-run case is run with and without erasure to show identical output and traps.
- **Tier 1 facts for later phases:** `analyzeSsaRanges` (section 5.1) is the only Tier 1 interface. `TODO-7722` (erasure) reads the `Proved` obligations of a function; a later slice may read the value ranges and the proved obligations as lemmas for a VC.
- **Where VCs come from (decided in `TODO-7724`): the parsed program, not `SsaModule` and not the semantic product.** `primec --prove` still compiles the module first (so the program is well typed and pure), then builds VCs by symbolic execution of the parsed `Definition`s of the program's own files (`compiler/driver/src/prove/`, `CompilePipelineOutput::parsedDefinitions`, the definitions after imports and text filters, before validation). Reasons: (1) semantic validation erases the proof constructs: loop `invariant`/`decreases` become ghost bindings that are then erased, and `forall`/`exists` are rewritten into loops (`SemanticsQuantifiers.cpp`), so the validated AST and everything below it (HIR, `SsaModule`) has lost what a VC is made of; (2) the semantic product publishes the proof annotations as text only (`TODO-7723`); (3) SSA lowering takes the address of locals, which also limits Tier 1 today (section 5.1), and loses `forall` and structured loops; (4) `require`, `ensure` and `prove` stay transforms with text arguments, and `invariant`/`decreases` stay transforms of the `for`/`while`, which is exactly the shape a cut-point VC needs. The cost is that the generator has its own light type resolution (integers, `bool`, enums, structs, arrays/vectors of scalars); anything else is reported `unsupported`, never guessed. `SsaModule` stays Tier 1 only; `analyzeSsaRanges` facts could later become lemmas of a VC without changing this decision.
- **Solver availability:** Z3/cvc5 are optional external tools. Every test that needs a solver skips with an explicit message when none is installed; golden SMT-LIB2 emission tests never need one.
- **Explicit non-goals:**
  - No dependent types or tactic language in the core type system.
  - No custom SMT solver written from scratch.
  - No general pointer-aliasing separation logic (raw `Pointer`/`unsafe` boundaries use explicit `assume("reason", ...)` with visible Trust Debt).
  - No bit-exact IEEE-754 floating-point SMT in v1 (v1 targets fixed-width integers, `bool`, enums, structs, sums, and `array`/`vector`).

### 5.1 Tier 1 analysis (`TODO-7721`, implemented)

`compiler/ir/src/ssa/SsaRange*.cpp`, interface `primec/ir/ssa/SsaRangeAnalysis.h`, in `primec_ir_lib`, off the default compile path (it is called by tests only; nothing in `primec` runs it).

- **Domain:** every SSA value is its 64-bit slot read as a signed integer. The state is a sparse difference-bound matrix, constraints `x - y <= c` over values plus the zero atom (so an interval and a relation such as `i < count` are one fact), closed under transitivity, with at most 256 constraints (a constraint that does not fit is dropped, which only loses precision), plus `x != c`, the contents of tracked local slots, and the words of memory a load read since no instruction may have written them (two loads of `count(v)` are one value). Integers wrap (`docs/spec/type-system.md`): an add, subtract, multiply or negate gives a fact only when the true result provably fits the slot, and `SextI32` keeps its operand only when it fits 32 bits, so there is no overflow VC and no unsound range.
- **Control flow:** a `cond_br` on a comparison (or a plain integer, read as `!= 0`) refines each edge, so a `require(p)` guard (a branch whose failing edge is a fault block) assumes `p` afterwards. A block parameter and a tracked local that edges store differently are new values that equal what each edge passes, and carry what every edge proves. States join by the weaker bound on each side and widen at loop heads (a retreating edge of the reverse post-order) by dropping each constraint that changed, so loops end; a block that does not settle in `maxBlockVisits` visits is given up, with `converged == false`. A function that takes the address of any local (`AddressOfLocal`) tracks no locals (`IrLocalEscapeInfo` pins them all), so the analysis proves little on code the lowering produces today until locals are promoted to values.
- **Assumptions:** the caller may bound a parameter (`SsaParameterAssumption`, for example the `require` of a `[pure prove]` function). Memory is assumed free of data races. Nothing else is assumed: in particular an `i32`-typed value is not assumed to be in the `i32` range.
- **Obligations (the facts):** `Divisor` (a `DivI32`/`DivI64`/`DivU64`; proved when the divisor cannot be zero), `Bounds` and `Contract` (a `cond_br` with exactly one edge into a fault block, which has no successors and ends in `trap` or prints to stderr; `Bounds` when the printed text says `out of bounds`; proved when that edge is infeasible). A check that can fire is `Unproved`, and so is the `require` guard itself; the facts after it hold. A block no execution reaches yields `Proved` facts with `reachable == false`.
- **Facts format:** `SsaRangeFacts` holds, per function with a body, `values` (the `[min, max]` an execution gives each SSA value, full int64 range when unknown) and `obligations` (block, instruction index or `SsaFactAtTerminator`, kind, `Proved`/`Unproved`, reachable), in block then instruction order. `formatSsaDischargeFacts` prints one line per obligation, `function /f block b2 terminator bounds proved`, the golden text of the tests. Output is deterministic: ordered maps, reverse post-order worklist.
- **Cost:** on the SSA test corpus (about 7000 blocks of hand-written runtime programs) the analysis takes about 1.8 s in a release build, roughly 0.1 to 1 ms per block; it adds nothing to a compile because nothing calls it.

### 5.2 Tier 2 VC generation and `primec --prove` (`TODO-7724`, implemented)

The command line, output format and exit codes are in `docs/spec/integration-and-tooling.md` (Proofs). Code: `compiler/driver/src/prove/` (`ProveGen*.cpp` the VC generator, `ProveSolver.cpp` the solver process, `ProveCommand.cpp` the driver), public headers `primec/pipeline/ProveVc.h` and `ProveCommand.h`.

- **Encoding.** Integers are bit-vectors with wrapping arithmetic (no overflow VC, `(lo + hi) / 2` is caught where the wrap breaks a bound), `bool` is `Bool`, an enum is a 32-bit index asserted below the variant count, a struct is flattened into one constant per field, `vector<T>`/`array<T>` of scalars is an `(Array (_ BitVec 32) T)` plus a non-negative `<name>_len`. Each obligation is `(push 1)`, the path condition, the guards of the sub-expression, `(assert (not goal))`, `(check-sat)`, `(pop 1)`: `unsat` is proved, `sat` fails, `unknown` is an exhausted `rlimit`. A bounds, divisor or callee-`require` goal is assumed after it is checked, so one defect does not fail every later obligation.
- **State.** Symbolic execution keeps a map from variable to term and a path condition; an `if` joins by `ite` over the branch conditions; a loop with invariants is a cut point (entry check, havoc of the modified variables, invariants and condition assumed, body, invariants preserved, lexicographic `decreases`); `[prove(bounded(N))]` unrolls `N` times and assumes the condition false after that.
- **Contracts are modular.** `ensure` is checked at every `return`; a call owes the callee's `require` and assumes its `ensure` on a fresh result. A callee that is not `[prove]` is trusted. `assume("reason", p)` is assumed and listed by the command.
- **Vacuity, strict mode and the proof cache (`TODO-7725`, implemented).** Each script ends with `vacuity-require` (`require` clauses satisfiable?) and one `vacuity-ensure` per `ensure` (`require && !ensure` satisfiable, with `result` free?); `unsat` is a contradictory precondition (error) or a tautological postcondition (warning). `--prove-strict` rejects `assume` and `bounded(N)` before the solver runs. The cache is `<dir of the file>/.ps/proof-cache/<sha256>.answers`, keyed by the canonical script (comments stripped), the `--version` text of the solver and the `rlimit`, written by rename, with damaged entries ignored; caller scripts mention callee contracts only, so a helper body edit with an unchanged `ensure` is a hit for its callers. Names are not alpha-renamed, so renaming a local of a function misses for that function (conservative). Tested with a stand-in solver; real-solver confirmation is part of `TODO-8009`.
- **Counterexample replay and the 4-class diagnostics (`TODO-7726`, implemented).** Code: `ProveModel.*` (the SMT model reader, the one-check diagnosis script, hotspots), `ProveDiagnose.*` (replay and classification), `replayOnVm` in `compiler/driver/src/PropertyTest.cpp` (the property runner's entry generator, with any return type and exact inputs), `runVmTrace` in `runtime/vm/src/VmTestRunner.cpp` (a debug-session run that keeps the last N instructions). The generator now records, per script, every declared constant with a role (`parameter`, `local` for a variable a loop cut point sets free, `callee_result`, `result`) and, per check, the constants its goal and its facts read through the `define-fun`s (`ProveSymbol`, `ProveObligation::goalSymbols`/`contextSymbols`); that is how a model is mapped back to source names and how a class is chosen (rules in `docs/spec/integration-and-tooling.md`, Proofs). Decisions: (1) the VM cannot check loop invariants, so `invariant-entry` failures and models it cannot run are `counterexample_confirmed` with `vm_verified: false`, never silently `true`; (2) a loop-state model that cannot be replayed (the `(lo + hi) / 2` of a vector needs `count(values) > 2^30`) is `invariant_too_weak` with `vm.status: not_run` and a hint, because nothing refutes the program; replay builds at most 6-element vectors (the property runner's bound); (3) only the first 16 failed obligations of a run are diagnosed, each costs a solver run and a compile; (4) `message` keeps the `not proved: ...` text, so existing consumers are unchanged. **Unverified without a solver:** the model reader was tested on hand-written models in the forms z3 and cvc5 document (`tests/fixtures/prove/models/`), driven through the stand-in solver; it has never read a real solver's output (`TODO-8009` runs the `prove_solver` cases that do), and `(set-option :produce-models true)` before `(set-logic ALL)` is assumed accepted by both.
- **Not covered yet (reported `unsupported`):** `f32`/`f64`, `loop`, methods and fields of a struct with member functions, sums, recursion, generics, strings, nested arrays. These are the next slices of this phase (sums are in scope of v1 and not implemented in this slice).
- **Unverified on the development machine.** The scripts were written and checked without z3 or cvc5 (none was installed): the golden `index_of_max` and `binary_search` scripts were hand-checked and cross-checked by a throwaway evaluator at small bit widths (no obligation of the good programs has a counterexample, each broken variant has one where expected), but no solver has discharged them, and that `(set-option :rlimit N)` is accepted as written by z3 and cvc5 (cvc5 spells its limit `:rlimit` as well, but the unit differs) is unconfirmed. `TODO-8009` asks a machine with z3 to run them.

## 6. Phased Slices (`docs/roadmap/todo.md`)

1. **Phase 1, active (`TODO-7719`, `TODO-7720`):** Bounded `forall`/`exists` expressions and the parameterized `[test]` shrinking property runner on the VM. Useful on its own even if no prover is ever built.
2. **Phase 2, done (`TODO-7721`):** Tier 1 built-in C++ interval/linear analysis on `SsaModule`, publishing discharge facts only (no erasure); section 5.1.
3. **Prerequisite (`TODO-7741`, done 2026-12-21):** exclusivity of `mut` references is enforced. Integer overflow is decided: defined wrapping (`TODO-7740`).
4. **Phase 3 (`TODO-7723`, `TODO-7724` and `TODO-7725` done):** Proof transforms (`[prove]`, `[invariant]`, `[decreases]`, `assert`, `[ghost]`, `assume`; done), Tier 2 SMT-LIB2 VC generation + `primec --prove` (done, section 5.2), vacuity checks, `--prove-strict`, and `.ps/proof-cache/`.
5. **Phase 4 (`TODO-7726` done; `TODO-7727` deferred):** VM counterexample replay + 4-class JSON diagnostics (done, section 5.2), plus `proof_status`/`trust_debt` in `primec --emit=outline` and PrimeScroll's Trust Lens.
6. **Phase 5, deferred (`TODO-7728`, `TODO-7729`):** Framed mutation (`Reference<T> mut`, `old`, `modifies`, after `TODO-7741`), `[test prove]` theorem promotion, `[struct invariant(...)]`, `[type where(...)]`, and `[lemma]`.
7. **Phase 6, deferred (`TODO-7722`):** Opt-in proved runtime check erasure, last.

## 7. Review (2026-12-15)

- **Kept as designed:** one contract syntax across the Trust Ladder; Phase 1; VM replay of counterexamples; vacuity checks and transitive Trust Debt as the guard against gamed contracts; the non-goals.
- **Changed:** check erasure moved from Phase 2 to the last phase and made opt-in; integer overflow is defined wrapping, so it is no safety obligation (`TODO-7740`); framed mutation waits for `TODO-7741`; the VC source (HIR or `SsaModule`) is an explicit decision in `TODO-7724`; solver tests skip without a solver.
- **Scale:** Phases 3 to 5 are each large. When one of them is taken up, it is attempted whole and split only along what a failed attempt learned (`docs/roadmap/todo.md` Operating Rule 4).
