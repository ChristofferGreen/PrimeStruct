# 3. Language Reference

[← 2. Language Guide](02-language-guide.md) · [Documentation Hub](../README.md) · **Next:** [4. Toolchain & CLI Manual →](04-toolchain-and-cli.md)

---

This chapter provides a concise formal reference for PrimeStruct's lexical rules, Envelope AST, progressive language levels, type system, deterministic arithmetic, effect lattice, ownership model, and verification constructs. For internal compiler pipeline invariants, see the [Specification Index](../PrimeStruct.md).

## 3.1 Lexical Structure

- **Encoding:** UTF-8 source files with `.prime` extension.
- **Comments:** Line comments (`// ...`) and non-nesting block comments (`/* ... */`). Note that structured documentation on namespaces, types, and functions is attached via the `summary("...")` transform so it survives into `--emit=interface` and `--emit=outline`.
- **Identifiers:** `[A-Za-z_][A-Za-z0-9_]*`. Hierarchical symbol paths use leading or separating slashes (`/namespace/Type/member`).
- **Numeric Literals:**
  - Decimal (`42`), hexadecimal (`0x2A`), and binary (`0b101010`) integers; optional `_` digit separators.
  - Floating-point literals (`3.14`, `1.0e-5`).
  - Canonical level-0 suffixes (`i32`, `i64`, `u64`, `f32`, `f64`) exist in the bottom-level grammar; user-facing surface code omits suffixes and uses contextual typing.
- **String Literals:** Double-quoted UTF-8 strings (`"hello\n"`) and raw string forms; canonical level-0 text transforms tag encodings (`"hello"utf8`).

## 3.2 Canonical Envelope Grammar

After surface text transforms and parser normalization, every AST item is an **Envelope**:

```text
Envelope      ::= ("[" TransformList "]")? Path ("<" CtArgList ">")? ("(" ParamOrArgList ")")? ("{" BodyList "}")?
TransformList ::= Transform (("," | WS) Transform)*
Transform     ::= Ident ("<" CtArgList ">")? ("(" ExprList ")")?
CtArg         ::= Type | NonNegativeIntLiteral
```

1. **Definition Envelope:** carries a `{ BodyList }` block (functions, structs, enums, sums, namespaces). Surface post-parameter transform sugar `name(params) [transforms] { body }` normalizes to canonical prefix `[transforms] name(params) { body }`.
2. **Binding Envelope:** inside a struct or block body, `[transforms] name{initializer}` binds a field or local variable.
3. **Execution Envelope:** `name<ct_args>(runtime_args)` with mandatory parentheses and an implicit empty body in the AST. Executions model behavior (calls); value construction always uses brace syntax `Type{...}`.

## 3.3 The Four Language Levels

PrimeStruct's front end is layered into four well-defined levels, each lowering deterministically into the level below it:

| Level | Name | Capabilities Added | Typical Audience |
| --- | --- | --- | --- |
| **3** | `3.Surface` | Infix/unary operators, `[T]` return shorthand, unsuffixed literals, `if`/`else`/`while`/`for` blocks, `x[i]` indexing, `x.m(...)` method sugar, brace collection literals | **Standard user-facing PrimeStruct programs** |
| **2** | `2.Inference` | Omitted local/return envelopes, `auto` inference, contextual literal typing, implicit template argument deduction | Desugared AST prior to type resolution |
| **1** | `1.Template` | Explicit generic definitions `<T>`, heterogeneous type packs `<Ts...>`, integer compile-time arguments `<0>`, monomorphization | Generic substrate & module interfaces |
| **0** | `0.Concrete` | Fully explicit `[return<T> effects(...)]`, helper calls (`plus(a, b)`, `assign(x, v)`), suffixed literals (`0i32`, `"s"utf8`), canonical `if(cond, then(){...}, else(){...})` | IR lowering input, stage dumps, formal spec |

### Surface-to-Canonical Desugaring Summary

| Surface Form (`3.Surface`) | Canonical Core Form (`0.Concrete`) |
| --- | --- |
| `[int] add([int] a, [int] b)` | `[return<i32> effects(io_out)] add([i32] a, [i32] b)` |
| `a + b * c` | `plus(a, multiply(b, c))` |
| `x = x + 1` / `++x` | `assign(x, plus(x, 1i32))` / `increment(x)` |
| `items[i]` | `at(items, i)` |
| `if(c) { a } else { b }` | `if(c, then() { a }, else() { b })` |
| `expr?` | `try(expr)` (dispatched to enclosing `Result` return or `on_error<E, h>`) |

## 3.4 Type System and Ownership Classification

PrimeStruct classifies every public type into one of three architectural ownership tiers (normative matrix in [`docs/spec/type-system.md`](../spec/type-system.md)):

| Tier | Types | Semantics |
| --- | --- | --- |
| **Language Core** | `i8`, `i16`, `i32` (`int`), `i64`, `u8`, `u16`, `u32`, `u64`, `f32` (`float`), `f64`, `bool`, `void`, `string`, `array<T>`, `Pointer<T>`, `Reference<T>`, `[struct]`, `[enum]`, `[sum]`, `Function<R, A...>` | Built directly into type checking and IR lowering |
| **Hybrid** | `Result<T, E>`, `Result<E>`, `File<Mode>`, `Buffer<T>`, `/std/gfx/*` | Public `.prime` surface backed by minimal host/IR substrate |
| **Stdlib-Owned** | `Maybe<T>`, `vector<T>`, `map<K, V>`, `soa<T>`, `Slice<T, Cap>`, `Cursor<T>`, `tuple<Ts...>`, `String`, `StringView`, `Vec2`..`Vec4`, `Mat2`..`Mat4`, `Quat`, `Color*`, `Atomic<T>`, `Mutex<T>`, `RwLock<T>`, `Channel<T>` | Defined in `stdlib/std/` `.prime` modules using ordinary structs, generics, and lifecycle hooks |

### Struct Layout Modifiers

Structs support explicit memory-layout transforms when interoperating with hardware, serialization, or C/C++:
- `[struct]` — default deterministic compiler layout with automatic field-by-field copy/destroy synthesis.
- `[struct pod]` — plain-old-data assertion (trivially copyable, no custom destructor).
- `[struct handle]` — resource-handle semantics.
- `[struct layout(c)]` — C ABI field offsets and alignments (preserved natively in `--emit=optcpp` / `--emit=optexe` and `/std/ffi`).
- `no_padding`, `align_bytes(N)` — explicit packing and alignment constraints.

## 3.5 Deterministic Arithmetic and Bitwise Semantics

PrimeStruct eliminates undefined arithmetic behavior so all targets agree bit-for-bit:

- **No implicit mixed-width or mixed-signedness coercions:** combining `i32` with `u64`, or `f32` with `f64`, is a compile error. Use `convert<T>(expr)`.
- **Two's-complement wrapping integer overflow:** `i32` wraps modulo $2^{32}$ and `i64`/`u64` wrap modulo $2^{64}$ on addition, subtraction, multiplication, negation, and `INT_MIN / -1` identically across VM, native, C++ (`optexe`/`exe`), Wasm, and GLSL.
- **Division by zero:** never undefined; triggers a deterministic runtime trap (`VM error: division by zero in IR`) and exits with code `3` (or traps in browser Wasm).
- **Bitwise shifts (`<<`, `>>`):** shift counts are taken modulo the bit width of the operand (`5` bits for `i32`, `6` bits for `i64`/`u64`, `3` bits for `u8`). `>>` is arithmetic (sign-extending) on signed integers and logical (zero-filling) on unsigned integers. Shifts never fault or invoke undefined behavior.

### Exit Code Contract

| Exit Code | Meaning |
| --- | --- |
| `0` (or `main` return value) | Normal program termination (on `primec --test` / `--prove`: all checks passed) |
| `1` | Test failure (`primec --test`) or unproved/failed proof obligation (`primec --prove`) |
| `2` | CLI argument error, parse error, semantic validation failure, or backend lowering rejection |
| `3` | Deterministic runtime guard trap (out-of-bounds index, division by zero, failed `require`/`ensure`, invalid heap/pointer access, negative `loop` count) |

## 3.6 Effect System and Purity Lattice

Every function has two effect sets:
1. **Declared effects:** written via `[effects(e1, e2, ...)]` (defaulting to `io_out` under `--profile program`, or empty under `--profile build`). `[effects(none)]` declares the empty set.
2. **Inferred effects:** the transitive union of primitive operations in the function's body and its callees. A function fails semantic validation if any inferred effect is absent from its allowed/declared boundary.

Independently, whole-program purity analysis classifies every definition along a five-level lattice (exposed in `primec --emit=outline` and enforced by `[pure]`):

```text
pure  <  allocates  <  mutates_arguments  <  mutates_global  <  touches_world
```

- `pure`: depends only on its arguments; performs no allocation, parameter mutation, global writes, or external I/O.
- `allocates`: performs `heap_alloc` internally without observable external mutation.
- `mutates_arguments`: writes through a `mut`, `Reference<T>`, or `Pointer<T>` parameter (or `[mut]` `this`).
- `mutates_global`: performs `global_write`.
- `touches_world`: performs I/O, filesystem, networking, synchronization, task spawning, GPU dispatch, or `[host]`/`[extern]` calls.

## 3.7 Memory, Borrowing, and Unsafe Authority

- **Immutability by default:** locals, parameters, and fields cannot be reassigned or mutated unless marked `mut`.
- **Move semantics:** `move(x)` transfers ownership from a `mut` binding `x`, statically invalidating `x` until reassigned.
- **Scoped borrowing (`Reference<T>`):** `location(x)` produces a reference tied to `x`; the borrow checker enforces mutability exclusivity and rejects escaping references to stack locals. Capability-parameterized views (`Reference<T, Read>`, `Slice<T, Read>`) restrict borrows to read-only access at signature boundaries.
- **Explicit unsafe boundary:** raw pointer allocation, pointer arithmetic, `/std/ffi/RawPointer<T>` dereferencing (`read`, `write`, `checked`), and `[unsafe_api]` functions require an enclosing `[unsafe]` definition transform, keeping memory-authority boundaries auditable in outlines and reviews.

## 3.8 Contracts and Formal Verification Constructs

PrimeStruct unifies runtime design-by-contract with static SMT verification:

| Construct | Placement | Runtime Behavior | `primec --prove` Behavior |
| --- | --- | --- | --- |
| `require(P)` | Function transform | Checked at call entry; traps with exit `3` if false (narrows property-test generators) | Assumed on function entry; proved as an obligation at every call site |
| `ensure(Q)` | Function transform (`result` bound) | Checked before every `return`; traps with exit `3` if false | Proved at every `return` path; assumed by callers |
| `[pure prove]` | Function transform | Erased (normal pure function) | Emits SMT-LIB2 verification conditions for the function |
| `[prove(bounded(N))]` | Function transform | Erased | Unrolls loops `N` times (flagged as bounded trust debt; rejected under `--prove-strict`) |
| `[ghost T] x{...}` | Parameter or local binding | Erased completely before IR lowering | Retained in proof environment for specification bookkeeping |
| `[invariant(P) decreases(M)]` | `while` loop transform | Erased | Cuts loop at head; proves `P` on entry/preservation and `M >= 0` strictly decreasing |
| `assert(P)` | Statement in `[prove]` body | Erased | Proved as an internal verification obligation |
| `assume("why", P)` | Statement in `[prove]` body | Erased | Assumed with audit note (rejected under `--prove-strict`) |
| `forall(i in lo..hi) { P }` / `exists(...)` | Contract or `check(...)` | Evaluated over bounded range in tests | Lowered to SMT quantifiers |

## 3.9 Compile-Time Genericity, Reflection, and AST Hooks

- **Compile-time channel (`<...>`):** accepts types (`vector<int>`), trailing heterogeneous type packs (`tuple<Ts...>`), and non-negative integer constants (`get<0>(pair)`).
- **Procedural compile-time primitives:** `typeof<symbol>`, `type_equals<A, B>()`, `ct_if(cond, then_expr, else_expr)`, `pack_count<Ts...>()`, and `ct_for<Index, Ts...>() { ... }` enable type-directed specialization and compile-time pack unrolling (including mapped type-pack field expansion such as `[Wrapper<Ts>...] name`) without preprocessor macros. Local generated `[type]` / `[struct]` definitions may be synthesized inside generic functions (and are prevented from escaping their lexical scope).
- **Struct reflection:** `reflect` and `meta.*` queries inspect struct fields and metadata deterministically at compile time.
- **AST transform hooks (`[ast]`):** public compile-time definitions marked `[ast]` accept and return `FunctionAst` values during semantic transformation and are stripped from the runtime binary.

---

[← 2. Language Guide](02-language-guide.md) · [Documentation Hub](../README.md) · **Next:** [4. Toolchain & CLI Manual →](04-toolchain-and-cli.md)
