# Agent-Native Formal Verification: Plan

Classification: **design direction**. Nothing here is implemented yet beyond the existing `[pure]`, `require(...)`, `ensure(...)`, parameterless `[test]`, `SsaModule`, and `primec --emit=outline` foundations. The phased implementation leaves are tracked as `TODO-7719` through `TODO-7729` in `docs/roadmap/todo.md`.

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
- **Implicit safety obligations:** `[prove]` automatically generates VCs for array/vector/slice bounds, division/modulo by zero, signed integer overflow/underflow, and unreachable trap paths. Proved checks are erased before codegen.
- **Module-level policy:** `[namespace pure prove]` enforces proof across all definitions in a namespace.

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

Because `Reference<T> mut` is an exclusive mutable borrow, mutable parameters translate into pure input-to-output state transitions without general pointer-aliasing separation logic:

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
  2. **Tier 2 (Pluggable SMT-LIB2 backend):** Emits VCs from `SsaModule` to external Z3/cvc5 under deterministic `rlimit`.
  3. **Check Erasure Pass:** Removes runtime bounds/overflow/divisor/contract checks discharged by Tier 1 or Tier 2.
- **Explicit non-goals:**
  - No dependent types or tactic language in the core type system.
  - No custom SMT solver written from scratch.
  - No general pointer-aliasing separation logic (raw `Pointer`/`unsafe` boundaries use explicit `assume("reason", ...)` with visible Trust Debt).
  - No bit-exact IEEE-754 floating-point SMT in v1 (v1 targets fixed-width integers, `bool`, enums, structs, sums, and `array`/`vector`).

## 6. Phased Slices (`docs/roadmap/todo.md`)

1. **Phase 1 (`TODO-7719`, `TODO-7720`):** Bounded `forall`/`exists` expressions and parameterized `[test]` shrinking property runner on the VM.
2. **Phase 2 (`TODO-7721`, `TODO-7722`):** Tier 1 built-in C++ interval/linear analysis on `SsaModule` and proved runtime check erasure.
3. **Phase 3 (`TODO-7723`, `TODO-7724`, `TODO-7725`):** Proof transforms (`[prove]`, `[invariant]`, `[decreases]`, `assert`, `[ghost]`, `assume`), Tier 2 SMT-LIB2 VC generation + `primec --prove`, vacuity checks, `--prove-strict`, and `.ps/proof-cache/`.
4. **Phase 4 (`TODO-7726`, `TODO-7727`):** VM counterexample replay + 4-class JSON diagnostics, plus `proof_status`/`trust_debt` in `primec --emit=outline` and PrimeScroll's Trust Lens.
5. **Phase 5 (`TODO-7728`, `TODO-7729`):** Framed mutation (`Reference<T> mut`, `old`, `modifies`), `[test prove]` theorem promotion, `[struct invariant(...)]`, `[type where(...)]`, and `[lemma]`.
