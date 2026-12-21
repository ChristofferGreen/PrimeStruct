# Typed SSA IR

Status: implementation note. The typed SSA/CFG form of PSIR lives in `compiler/ir/src/ssa/` with public headers in
`compiler/ir/include/primec/ir/ssa/`. It is additive: no pipeline stage consumes it yet. The optimizer port is
`TODO-6861` and the backend cutover is `TODO-6862`.

## Shape

- `SsaModule` holds `SsaFunction`s; a function holds `SsaBlock`s and a value table. Block 0 is the entry and has no
  predecessor; its parameters are the function parameters.
- Control flow joins through block parameters: a `br` or `cond_br` passes arguments, the target receives them as
  parameters. There are no phi nodes and no operand stack.
- An `SsaInstruction` is a PSIR opcode in value form (`IrOpcode`, immediate, SSA operands, one typed result) or a `Cast`.
  `Dup`, `Pop`, jumps and returns have no instruction form: the first two vanish, the others are terminators
  (`br`, `cond_br`, `ret`, `ret_void`, `trap`, `end`; `end` is control running off the function, a VM fault).
- Locals stay memory (`LoadLocal`, `StoreLocal`, `AddressOfLocal`). Promoting them to values is a pass, not part of the form.
- Types: `i32 i64 u64 u8 f32 f64 bool ptr`. `SsaOpSignature.h` is the one table of operand type sets and result types per opcode.

## Typing PSIR slots

A PSIR slot has no type. Values get their type from the opcode that makes them. Where the opcode does not say (a local
load, an indirect load, an indirect call result, a call parameter) the conversion infers it: it records what was stored
into each local and passed in each parameter, repeats the conversion until that table is stable (at most six rounds) and
gives a read the common type, or `i64` when the writers disagree. A use whose operand type is not accepted reads it
through `Cast`, which keeps the 64-bit slot and only changes how it is read. The inference only chooses types; the
module is correct with any table, and a better table means fewer casts. The cast count is the measure of how much PSIR
leaves untyped; the lowerer typing its slots (`TODO-6859`) is what removes them.

## Pieces

| Unit | Role |
| --- | --- |
| `SsaModule`, `SsaBuilder` | types and construction helpers |
| `SsaOpSignature` | operand and result types per opcode |
| `SsaPrinter` | deterministic text (`formatSsaModule`), golden-tested |
| `SsaDominators`, `SsaVerifier` | dominator tree; rules `module-entry` to `condition-type`, one function each |
| `SsaRangeAnalysis` | Tier 1 interval and difference-constraint analysis that publishes per-check discharge facts; no rewrite (`docs/architecture/FormalVerificationPlan.md`, section 5.1) |
| `SsaFromPsir` (+ `SsaFunctionConverter`, `SsaTypeTable`) | PSIR to SSA |
| `SsaToPsir` | SSA to PSIR: a slot per value, loads and stores around each opcode |

The ctest `PrimeStruct_primestruct_ir_ssa_corpus` round-trips the hand-written runtime programs, seeded random programs
(plain and optimized) and the compiled language-tour examples: convert, verify, print twice, convert back, validate and
compare the VM behavior of both modules.
