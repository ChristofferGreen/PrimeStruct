# PrimeStruct Code Examples

Status: Draft
Last updated: 2026-04-20

This document captures practical code-quality guidance for user-facing
PrimeStruct code examples. It focuses on readable top-level source form rather
than bottom-level canonical spelling.

## Surface Style vs Canonical Form

When writing top-level PrimeStruct examples, prefer the readable surface form
that the compiler expands automatically.

At top level:
- A type inside `[]` on a definition is wrapped into `return<...>`.
- Operators are enabled by default, so `a + b` and `x < y` are preferred over
  canonical helper-call spellings.
- Common string and integer literal suffixes are added automatically, and a
  plain number takes the type its context asks for: `[f64] rate{0.1}` is an
  `f64` without a `f64` suffix.
- Common low-risk effects such as `print_line(...)` are added automatically by
  default.

Bottom-level canonical form still exists and is useful for dumps, debugging,
and spec work, but it is usually too noisy for style-guide examples.

## Stdlib Style Boundary

This style guide applies only to the stdlib modules that are meant to read like
user-facing library code. When a directory mixes public wrappers with
bridge/substrate helpers, use the file-level boundary below instead of assuming
the whole directory shares one style target.

Style-aligned surface code:
- `stdlib/std/acme/*`
- `stdlib/std/math/*`
- `stdlib/std/maybe/*`
- `stdlib/std/file/*`
- `stdlib/std/file_path/*`
- `stdlib/std/dir/*`
- `stdlib/std/glob/*`
- `stdlib/std/cursor/*`
- `stdlib/std/image/*`
- `stdlib/std/json/*`
- `stdlib/std/ui/native/*`
- `stdlib/std/ui/events/*`
- `stdlib/std/ui/canvas/*`
- `stdlib/std/scene/*`
- `stdlib/std/os/*`
- `stdlib/std/net/*`
- `stdlib/std/http/*`
- `stdlib/std/html/*`
- `stdlib/std/web/*`
- `stdlib/std/outline/*`
- `stdlib/std/outline_metadata/*`
- `stdlib/std/inspector/*`
- `stdlib/std/path/*`
- `stdlib/std/panic/*`
- `stdlib/std/result/*`
- `stdlib/std/ffi/*`
- `stdlib/std/build/*`
- `stdlib/std/build_runner/*`
- `stdlib/std/build_step/*`
- `stdlib/std/sync/*`
- `stdlib/std/simd/*`
- `stdlib/std/test/*`
- `stdlib/std/text/*`
- `stdlib/std/collections/vector.prime`
- `stdlib/std/collections/map.prime`
- `stdlib/std/collections/errors.prime`
- `stdlib/std/collections/soa.prime`
- `stdlib/std/tuple/tuple.prime`
- `stdlib/std/gfx/gfx.prime`

These modules should converge on the readable surface forms in this document:
prefer method-style calls, operator syntax, concise inferred locals, and
user-facing names whenever the current language surface already supports them.

Internal implementation, bridge, or substrate-oriented code:
- `stdlib/std/bench_non_math/*`
- `stdlib/std/gfx/experimental.prime`

These files may stay helper-heavy or bridge-oriented while they define
substrate, compatibility, migration, or benchmark behavior. Do not use them as
the style reference for new public-facing examples.

SoA public example rule: `soa<T>` is the promoted stdlib-owned collection
type spelling for user-facing examples. Ordinary public examples should use
`/std/collections/soa/*` for construction, read/ref, mutator, field-view, and
AoS/SoA conversion flows. Existing `soa_vector<T>` examples are
compatibility-scoped and should be named as legacy coverage rather than
ordinary example style.

Retired SoA compatibility rule: direct imports of
`/std/collections/soa_vector*` and `/std/collections/experimental_soa_vector*`
are rejected compatibility spellings. Use `/std/collections/soa/*` and
`soa<T>` for ordinary examples.

Tuple public example rule: `tuple<Ts...>` is the stdlib-owned heterogeneous
product spelling. Ordinary examples should import `/std/tuple/*`, construct
with braces such as `tuple<i32, bool>{1, true}`, and read elements with
`get<I, ...>(value)` until bracket indexing or shorter inference sugar lands.

Mixed-directory rule:
- `stdlib/std/collections` is intentionally mixed; follow the file-level list
  above.
- `stdlib/std/gfx` is intentionally mixed; treat `gfx.prime` as the
  style-aligned wrapper layer and `experimental.prime` as bridge-oriented code.

## Formatter

`primec --format <file>` prints a file in one canonical layout and `primec --format --write <file>` rewrites it, so a diff
shows only what a change meant, whoever wrote the code. The formatter reads the file as tokens and rewrites only the
whitespace between them, so it keeps every token and the order of every transform: it cannot change what the program
means, and the command compiles the program again with the formatted text and refuses to print or write anything when
the canonical form (the text the definition hashes of the outline come from) differs. Spellings that the compiler can
prove equal, such as `0i32` for `0`, `plus(a, b)` for `a + b` or `at(values, i)` for `values[i]`, are the raise lint's
(`primec --lint=raise`, which prints each fix); write the plain spelling the sections above prefer and the two tools
agree. The layout rules:

- Two spaces of indentation for each open `(`, `[` or `{`; a line that starts with a closing bracket is indented as the
  line that opened it. Line breaks are the file's own: the formatter never joins or splits lines.
- No space after `(` or `[`, none before `)`, `]`, `,` or `;`, one space after a comma, none around a `.`.
- A call has no space before its parenthesis: `add_all(1, 2)`, `return(total)`, `if(done) {`.
- A binary `+`, `-`, `*` or `/` between two operands on one line has one space on each side (`a + b * 2`); a unary
  operator keeps its operand attached (`-x`, `*p`). A block opens after one space (`) {`); spacing around `<`, `>`, `=` and other braces
  is kept as written, one space at most.
- A type list is written `[i32] x` with one space after the closing bracket; the transforms inside the brackets keep
  their order.
- At most one blank line anywhere, exactly one between two top-level definitions, no trailing whitespace, LF line ends and
  one final newline.
- A file with a comment is refused with a diagnostic naming the comment's position, because the lexer drops comments and
  the formatter would lose them; the language documents a definition with `summary(...)`. A file that does not compile
  is a diagnostic as for any compile.
- Only the named file is formatted: files that this guide classes as bridge or substrate code (Stdlib Style Boundary)
  keep their layout unless they are named.

Unformatted code is a finding too: `primec --lint=format <file>` reports each file that differs from its layout as one warning
(`PSL0005`) with the formatted text as its fix, and the editor's Run > Format Document applies the layout to the active tab as
one undo step. Neither runs by default and neither formats on save.

## Code Conventions

- Prefer snake_case for free-standing user-defined functions in examples.
- Prefer lowerCamelCase for struct member functions in examples.
- Keep struct and enum type names in PascalCase.
- Keep example names descriptive and behavior-oriented rather than generic.

## General Guidance

- Prefer small functions with one obvious responsibility.
- Prefer names that describe intent, not mechanism.
- Keep mutation local and explicit.
- Keep control flow shallow and easy to scan.
- When a helper name sounds mutating, make sure the body actually mutates; if
  it does not, choose a non-mutating name.
- Prefer examples that compile and run unchanged under the current toolchain.

## Generic Coding Style

Generic PrimeStruct should read like ordinary procedural code over named facts.
Use plain inference when the caller already supplies enough type information,
then add constraints only at the boundary where the function needs a stable
promise. Reach for explicit template arguments when the call site is meant to
select a public shape or value fact, not to work around unclear inference.

Good generic examples follow these conventions:
- Use `T` for one unconstrained type, `ElemT` for collection elements,
  `LeftT` and `RightT` for heterogeneous pairs, and `N` for compile-time
  integer facts such as lengths or small capacities.
- Keep `[type]` locals near the value they describe. Prefer
  `[type] ElemT { typeof<value> }` over repeating a long computed type.
- Use `require<...>` for caller-visible compile-time obligations such as
  same-type arithmetic, positive length facts, construction support, or
  selected overload viability.
- Use `require(...)` only for pure runtime-capable contracts that the compiler
  should prove statically when possible and otherwise lower to deterministic
  precondition checks when the predicate can be checked at runtime.
- Use `ensure(...)` for the postcondition of a function: the predicate may name
  the returned value `result` and the parameters, and a failed check is a
  runtime fault that names the definition and the predicate text. It is a
  definition transform next to `require(...)`, never a body statement:

  ```prime
  [i32 ensure(result >= 0, result <= n)]
  clamp_to([i32] value, [i32] n) {
    if(value < 0) {
      return(0)
    }
    if(value > n) {
      return(n)
    }
    return(value)
  }
  ```

  Write the plain-literal comparison (`result > 0`) and keep the predicate to
  values the function already shows; a contract that needs a helper call belongs
  in the body as an ordinary check.
- Use proof constructs only to state what a prover should know; they are erased
  and cost nothing at run time. Put `[pure prove]` on the function, state the
  loop's meaning with `[invariant(...)]` and `[decreases(...)]` between the
  header and the body, mark verification-only values `[ghost]`, and give every
  `assume` a reason a reviewer can act on. Do not use `assert` or `assume` as a
  run-time check; `require(...)` and `ensure(...)` are the checked contracts:

  ```prime
  [return<i32> pure prove]
  sum_to([i32] n) {
    [i32 mut] total{0}
    [i32 mut] i{0}
    while(i < n) [invariant(0 <= i, i <= n) decreases(n - i)] {
      total = total + i
      i = i + 1
    }
    return(total)
  }
  ```
- Use `ct_if(...)` only when one branch must disappear before validation or
  lowering. Ordinary runtime `if` is clearer when both branches are valid
  runtime code.
- Use local generated structs for non-escaping implementation storage. Return
  caller-visible types such as `Pair<LeftT, RightT>` when callers need to name
  the result.

### Plain Inference

Use plain inference for pass-through helpers where the body does not need an
extra requirement.

```prime
[return<T>]
identity<T>([T] value) {
  return(value)
}

[return<int>]
main() {
  return(identity<i32>(42i32))
}
```

The checked-in version lives at `examples/2.Inference/generic_identity.prime`.

### Caller-Visible Generic Results

Return a public generic shape when the caller must observe or store the result.
Function-local generated structs are intentionally not part of the public
signature.

```prime
[struct] Pair<LeftT, RightT> {
  [LeftT] first
  [RightT] second
}

[return<Pair<LeftT, RightT>>]
make_pair<LeftT, RightT>([LeftT] left, [RightT] right) {
  return(Pair<LeftT, RightT>{[first] left, [second] right})
}
```

The checked-in version lives at
`examples/2.Inference/generic_pair_design.prime`.

### Requirements And Compile-Time Flow

Use requirements when an unconstrained helper would fail later with a generic
body diagnostic. The requirement puts the obligation at the call boundary and
lets diagnostics name the failed predicate.

Preferred phase-split spelling uses `require<...>` for these compile-time-only
facts:

```prime
[return<T> require<N > 0>]
require_length<N,T>([T] value) {
  return(value)
}

[return<T> require<typeof<left> == typeof<right>, N > 0>]
add_same<N,T>([T] left, [T] right) {
  return(plus(left, right))
}
```

Transition-only current compiler spelling still uses `require(...)` for the
same compile-time requirement facts until parser support for `require<...>`
lands:

```prime
[return<T> require(N > 0)]
require_length<N,T>([T] value) {
  return(value)
}

[return<T> require(typeof<left> == typeof<right>, N > 0)]
add_same<N,T>([T] left, [T] right) {
  return(plus(left, right))
}

[return<i32>]
optional_i32<T>([T] value) {
  return(ct_if(type_equals<typeof<value>, i32>()) {
    value
  } else {
    0i32
  })
}
```

This style keeps value facts (`N > 0`), same-type facts
(`typeof<left> == typeof<right>`), and type-directed branching visible in the
source order where the function uses them. The checked-in executable example
lives at `examples/2.Inference/generic_requirements_design.prime` and is
intentionally transition-only because this style guide specifies the phase
split before the parser implements `require<...>`.

### Constrained Overloads

Use a small overload pair only when each overload has a distinct, visible
requirement. If both candidates can be viable, prefer clearer names instead of
depending on specificity ranking.

```prime
[return<i32> require<typeof<value> == i64>]
classify<T>([T] value) {
  return(1i32)
}

[return<i32> require<typeof<value> == i32>]
classify<T>([T] value) {
  return(plus(value, 1i32))
}
```

If the current compiler needs to execute the overload example before
`require<...>` lands, spell those two transforms with legacy
`require(type_equals<...>())` and treat that spelling as transition syntax, not
the long-term contract form.

## AST Transform Hook Declarations

User-authored AST transform hooks can be metadata-only with `[ast return<void>]`,
or executable with one `FunctionAst` input and a narrow checked rewrite helper.
Executable hooks are compile-time only and are removed from the runtime program
after rewriting the touched definition. The checked rewrite helper is resolved
through the syntax-owned `ct-eval ast-transform adapter`, so examples should
use the direct `replace_body_with_return_i32(fn, value)` helper shape.
The checked-in module pair lives in `examples/4.Transforms/`.

```prime
[ast return<FunctionAst>]
make_seven([FunctionAst] fn) {
  return(replace_body_with_return_i32(fn, 7i32))
}

[make_seven return<int>]
main() {
  return(1i32)
}
```

## Verified Simple Examples

These examples were validated against the current release toolchain in both VM
and native paths.

### Simple Conditional Helper

Use a small helper with one clear rule and an obvious name.

```prime
[int]
clamp_to_zero([int] value) {
  if (value < 0) {
    return(0)
  } else {
    return(value)
  }
}
```

Why this is good:
- The name states the behavior directly.
- The function has one responsibility.
- The control flow is explicit and short.

### Local Mutation with Narrow Scope

Use mutable locals only when needed, and keep the loop body small.

```prime
[int]
run_countdown(start) {
  [int mut] current{start}

  while(current > 0) {
    print_line("tick")
    current = current - 1
  }

  return(current)
}
```

Why this is good:
- Mutation is limited to one local binding.
- The state name (`current`) explains what changes.
- The side effect is obvious at the call site.

### Inferred Local Bindings

When a local initializer already makes the type obvious, prefer omitted local
envelopes and use `[mut]` only on the binding that actually changes.

```prime
[int]
clamp_to_limit([int] start) {
  [mut] current{start}
  limit{5}

  while(current < limit) {
    current = current + 1
  }

  return(current)
}
```

Why this is good:
- The mutable binding is marked directly without repeating the inferred type.
- The fixed local (`limit`) stays concise because the initializer already shows enough.
- The loop still reads clearly even with the shorter local-binding syntax.

### Simple Struct Helper

Keep struct helpers small and make their names match their behavior.

```prime
[struct]
Counter {
  [int] value{0}

  [int]
  next_value() {
    return(this.value + 1)
  }
}
```

Why this is good:
- The struct has one clear piece of state.
- The helper name does not imply mutation.
- Data and related behavior stay together.

### User-Defined Method Calls

When a struct helper reads like behavior owned by the value, call it through the
instance so the relationship stays visible at the call site.

```prime
[struct]
Counter {
  [int] value{0}

  [int]
  nextValue() {
    return(this.value + 1)
  }
}

counter_result() {
  counter{Counter{[value] 4}}
  return(counter.nextValue())
}
```

Why this is good:
- The call site makes the value-behavior relationship obvious.
- The member function stays on the documented lowerCamelCase convention.
- The example shows user-defined method-call syntax without extra control-flow noise.

### Visibility and Static Helpers

When a struct exposes behavior but keeps its storage private, show the public
instance helper and the preferred type-qualified dot-call form for static
helpers together.

```prime
[struct]
Counter {
  [private int] value{0}

  [public int]
  doubled() {
    return(this.value * 2)
  }

  [public static int]
  defaultStep() {
    return(2)
  }
}

[int]
useCounter() {
  counter{Counter{[value] 5}}
  return(counter.doubled() + Counter.defaultStep())
}
```

Why this is good:
- The private field keeps direct state access out of the call site.
- The public instance helper shows the normal method-style surface for owned behavior.
- The static helper stays clearly namespaced to the type without falling back to
  the slash-path workaround.

### Public Imports Respect Visibility

When a namespace exports a small public surface, import the public helpers
directly and leave private helpers hidden behind the namespace boundary.

```prime
namespace demo {
  [public int]
  add_one([int] value) {
    return(value + 1)
  }

  [private int]
  hidden_value() {
    return(99)
  }
}

import /demo/*

[int]
use_public_import() {
  return(add_one(4))
}
```

Why this is good:
- The example makes the public import boundary explicit without extra syntax noise.
- The call site stays short because only the intended helper is imported.
- The private helper still documents the boundary the import will not cross.
- A call to `/demo/hidden_value()` from outside `demo` is `is private`, the rule of a `[private]` field and method.

### Compile-time Reflection Metadata

When a struct opts into reflection, prefer small metadata queries that show
what the type exposes at compile time.

```prime
[struct reflect]
Pair {
  [int] x{0}
  [private int] y{0}
}

[effects(io_out), int]
show_pair_metadata() {
  print_line(meta.type_name<Pair>())
  print_line(meta.field_name<Pair>(0))
  print_line(meta.field_visibility<Pair>(1))

  return(meta.field_count<Pair>())
}
```

Why this is good:
- The example shows exactly what `reflect` unlocks on the type.
- The metadata queries stay concrete and readable instead of feeling abstract.
- Field visibility is visible in the output, so the example teaches more than
  just field count.

### Procedural Generic Local Storage

When generic code needs a temporary shape that callers do not have to name,
bind type facts first, then define a local generated struct from those facts.
Return a caller-known field or computed value instead of returning the local
type itself.

```prime
[return<T>]
remember_first<T>([T] first, [T] second) {
  [type] ValueT { typeof<first> }

  [struct] BoxT {
    [ValueT] value{0i32}
  }

  [BoxT] box{BoxT{first}}
  return(box.value)
}

[return<int>]
main() {
  return(remember_first<i32>(23i32, 41i32))
}
```

Why this is good:
- The compile-time facts are introduced in ordinary source order.
- `BoxT` is implementation-local, so callers only observe the returned value.
- The construction uses ordinary braces instead of a separate metaprogramming
  form.

### Reflected Equality Prefers the Operator Surface

When a struct generates `Equal`, prefer `left == right` at the call site and
keep `/Type/Equal(left, right)` as the helper contract underneath.

```prime
[struct generate(Equal)]
Pair {
  [int] x{0}
  [int] y{0}
}

[bool]
pairs_match() {
  left{Pair{[x] 1, [y] 2}}
  right{Pair{[x] 1, [y] 2}}
  return(left == right)
}
```

Why this is good:
- The operator surface reads like value comparison instead of helper plumbing.
- The example still teaches that generated reflection owns the comparison contract.
- The type can keep using `/Pair/Equal(left, right)` when explicit helper spelling is needed.

### Enum Entries Compare Without a Generate

An enum's entries compare with `==` and `!=` as declared; there is no
`generate(Equal, NotEqual)` to add. Ordering (`<`) stays opt-in.

```prime
[enum]
Role {
  check
  practice
}

[bool]
is_practice([Role] role) {
  return(role == Role.practice)
}
```

Why this is good:
- A category reads as a value in the comparison, with no helper plumbing.
- The enum declaration stays a plain list of entries.

### Concise Local Binding with Labeled Construction

When the initializer already makes the type obvious, prefer the concise local
binding form and keep constructor labels where they help readability.

```prime
[struct]
Pair {
  [int] left{0}
  [int] right{0}
}

[int]
sum_pair() {
  [Pair] pair{[left] 4, [right] 8}
  return(pair.left + pair.right)
}
```

Why this is good:
- The local binding stays short because the initializer already shows the type.
- Labeled field initializers make field intent obvious at the binding site.
- The example introduces a distinct surface syntax without adding extra control-flow noise.

### Struct Defaults with Partial Construction

When a struct already provides sensible field defaults, override only the field
that matters at the call site instead of restating the whole shape.

```prime
[struct]
Rect {
  [int] width{1}
  [int] height{2}
}

area_with_default_height() {
  rect{Rect{[width] 4}}
  return(rect.width * rect.height)
}
```

Why this is good:
- The example shows that omitted fields use their declared defaults.
- The call site stays focused on the one field that changes.
- The helper demonstrates a distinct struct-construction rule without extra syntax.

### Sum Values with Exhaustive Pick

When a value can be one of a small set of named alternatives, use a `[sum]`
with payload-carrying variants and handle every variant with `pick(...)`.

```prime
[struct]
Circle {
  [int] radius{0}
}

[struct]
Rectangle {
  [int] width{0}
  [int] height{0}
}

[sum]
Shape {
  [Circle] circle
  [Rectangle] rectangle
}

[int]
shape_score([Shape] shape) {
  return(pick(shape) {
    circle(c) {
      c.radius * c.radius
    }
    rectangle(r) {
      r.width * r.height
    }
  })
}

[int]
sum_shape_scores() {
  [Circle] explicit_circle_payload{[radius] 3}
  [Rectangle] labeled_rectangle_payload{[width] 4, [height] 5}
  [Circle] inferred_circle_payload{[radius] 6}

  [Shape] explicit_shape{[circle] explicit_circle_payload}
  [Shape] labeled_shape{[rectangle] labeled_rectangle_payload}
  [Shape] inferred_shape{inferred_circle_payload}

  return(shape_score(explicit_shape) + shape_score(labeled_shape) + shape_score(inferred_shape))
}
```

Why this is good:
- The sum declares its closed set of alternatives in one place.
- The three construction forms stay distinct: explicit sum constructor,
  target-typed variant label, and unambiguous inferred payload.
- `pick(...)` makes every handled variant visible at the call site.

Inferred payload construction is only valid when exactly one variant accepts
that payload type.

```prime
[sum]
AmbiguousShape {
  [Circle] primary
  [Circle] secondary
}

[Circle] payload{[radius] 2}
[AmbiguousShape] bad{payload} // error: ambiguous inferred sum construction
```

### Labeled Function Arguments

When a call has multiple parameters with related meanings, labeled arguments can
make the call site easier to scan without changing the underlying helper shape.

```prime
[int]
add_pair([int] left, [int] right) {
  return(left + right)
}

[int]
main() {
  return(add_pair([left] 4, [right] 8))
}
```

Why this is good:
- The labels make it obvious which value fills each parameter role.
- The helper body stays simple while the call site stays self-documenting.
- The example shows a supported labeled-call surface without extra syntax noise.

### Numeric Literals with Digit Separators

Use `_` between digits to make a long literal readable. A comma never belongs to a
literal, so `add_pair(1,2)` passes two arguments.

```prime
[int]
add_pair([int] left, [int] right) {
  return(left + right)
}

[int]
main() {
  return(add_pair(1,2) + 1_000)
}
```

Why this is good:
- `1_000` reads as one number and `1,2` always reads as two arguments.
- The separator sits only between digits of the integer part, so every literal has one spelling rule.

### Flag Bits with Bitwise Operators

Test and set flag bits with `&`, `|` and `<<` instead of dividing by powers of two.

```prime
[bool effects(none)]
has_flag([i32] flags, [i32] bit) {
  return((flags & bit) != 0)
}

[int]
main() {
  [i32] flags{5 | 1 << 3}
  if(has_flag(flags, 8)) {
    return(1)
  }
  return(0)
}
```

Why this is good:
- The mask test says what it checks; the parentheses are needed because `&` binds looser than `!=`, as in C++.
- The operands share one integer type, so the result has that type and a plain literal takes it.

### Array Literals with Direct Indexing

When the data is fixed-size and local to one expression, an array literal can
keep the example compact without introducing extra bindings.

```prime
[int]
first_plus_last() {
  return(array<int>{4, 8, 15}[0] + array<int>{4, 8, 15}[2])
}
```

Why this is good:
- The literal keeps the data close to the use site.
- The example shows direct indexing on a core array surface.
- The helper stays short while still demonstrating a distinct syntax form.

### Vector Loop with Current Verified Surface

For vector examples, keep the currently verified import and constructor spelling
visible. Walk every element with a range `for`; keep the index loop for walks
that need the index or change the collection's count.

```prime
import /std/collections/*

[effects(heap_alloc), int]
sum_values() {
  [vector<int> mut] values{4, 8, 15}
  [int mut] total{0}

  for([int] value : values) {
    total = total + value
  }

  return(total)
}
```

Why this is good:
- The example is small but still shows a real collection workflow.
- The required heap-allocation effect is visible at the function boundary.
- The range `for` names the element instead of a counter, a bound and `++`;
  `[int mut] value` would write each element in place.

### Collection Method Sugar

When a collection example is really about the container workflow, prefer the
member-style helper surface over canonical free-function spellings.

```prime
import /std/collections/*

[effects(heap_alloc), int]
accumulate_values() {
  [vector<int> mut] values{1, 2}
  values.push(3)
  values.reserve(8)

  return(values.at(0) + values.at(2) + values.count())
}
```

Why this is good:
- The example shows the preferred method-style collection API directly.
- Mutation stays on the collection that owns the state.
- The return expression demonstrates readable `at(...)` and `count()` usage without extra ceremony.

### Reinitialize After Move

When a helper consumes an owning heap-backed value, show the replacement value
explicitly if the binding becomes valid again later in the same scope.

```prime
import /std/collections/*

[effects(heap_alloc), int]
reinitialize_after_move() {
  [vector<int> mut] values{1, 2}
  moved{move(values)}
  values = vector<int>{9}

  return(moved.count() + values.count())
}
```

Why this is good:
- The `heap_alloc` effect keeps the ownership change concrete.
- The reassignment shows exactly how a moved-from binding becomes usable again.
- The final return proves that both the moved value and the replacement value remain usable.

### Result Propagation with `?`

When an entrypoint crosses from typed `Result` values into integer status codes,
prefer `?` plus an explicit `on_error` handler over manual status plumbing or
ad-hoc unwrap patterns.

```prime
import /std/file/*

[Result<int, FileError> effects(none)]
count_ready([int] value) {
  return(Result.ok(value + 1))
}

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[int effects(io_err) on_error<FileError, log_file_error>]
main() {
  ready{count_ready(5)}
  return(ready?)
}
```

Why this is good:
- The typed fallible helper stays separate from the entrypoint-style integer status boundary.
- `?` keeps the happy path short without hiding that an early return can happen.
- The example uses the current accepted short envelope and handler spelling.
- The handler of the definition also covers `?` inside its `if` branches, loops and blocks; write
  `[on_error<E, handler>] block() { ... }` only when a part of the body needs a different handler.

Current note:
- Use `import /std/collections/*` for bare vector helper names and method-sugar
  examples.
- Exact `import /std/collections/vector` is part of the supported surface for
  bare `vector(...)` construction plus canonical
  `/std/collections/vector/*` helper forms.
- Keep wildcard imports for concise vector bindings, bare helper names,
  method-sugar, and direct indexing examples.
- Concise bindings such as `[vector<int>] values{4, 8, 15}` are now part of the
  verified current style for examples that use wildcard collection imports.
- Omitted parameter envelopes on free-standing definitions are part of the
  verified current surface and are treated as implicit `auto` parameters.
- Labeled struct-literal local bindings such as
  `[Pair] pair{[left] 4, [right] 8}` are part of the verified current surface
  and are preferred over constructor-wrapper spellings when the binding already
  names the type.
- The explicit constructor form `vector<T>{...}` remains valid, but docs no
  longer need it as a fallback for the readable vector loop example.

### Stateful Closure Through a Generic Parameter

A lambda is a closure value: its captures are fields and its body is a `call`
method. Keep handler state in an init capture and pass the closure to a generic
`mut` parameter when one function drives it.

```prime
[int]
drive<Handler>([Handler mut] handler, [int] times) {
  [int mut] total{0}
  for([int mut] index{0}; index < times; ++index) {
    total = total + handler(index)
  }
  return(total)
}

[int]
main() {
  step{2}
  [mut] scaled{[step, mut calls{0}]([int] x) {
    calls = calls + 1
    return(x * step + calls)
  }}
  return(drive(scaled, 3) + scaled(0))
}
```

Why this is good:
- `[mut calls{0}]` keeps the counter inside the closure instead of in an outer
  binding the caller has to remember.
- `drive<Handler>` takes any lambda or struct with a `call` method and is
  monomorphized per type, so the call is direct and nothing is allocated.
- The closure stays a `mut` binding because calling it changes its state.

### Handlers of Different Shapes in One Vector

When one container holds different lambdas (a router table, a list of hooks),
erase their types with `Function<R, A...>` in the field type. A lambda, a
struct with `call` or a named definition passed there converts to it.

```prime
import /std/collections/*

[struct]
Route {
  [int] code
  [Function<int, int> mut] handler
}

[int effects(heap_alloc)]
answer([vector<Route> mut] routes, [int] code, [int] input) {
  for([int mut] index{0}; index < routes.count(); ++index) {
    if(routes[index].code == code) {
      return(routes[index].handler(input))
    }
  }
  return(404)
}

[int]
double_it([int] input) {
  return(input * 2)
}

[int effects(heap_alloc)]
main() {
  base{100}
  [mut] hits{[mut calls{0}]([int] input) {
    calls = calls + 1
    return(calls)
  }}
  [vector<Route> mut] routes{vector<Route>()}
  routes.push(Route{[code] 1, [handler] hits})
  routes.push(Route{[code] 2, [handler] [base]([int] input) { return(input + base) }})
  routes.push(Route{[code] 3, [handler] double_it})
  answer(routes, 1, 0)
  return(answer(routes, 1, 0) + answer(routes, 2, 5) + answer(routes, 3, 4))
}
```

Why this is good:
- `Function<int, int>` names the call shape once, in the field type; each
  route's handler can capture something different, or be a plain definition.
- The conversion happens where the handler is stored, one heap allocation per
  route; a closure that borrows (`[ref name]`) is rejected there.
- The route keeps its own copy of `hits`, so its counter is independent of the
  local it was made from.

### Router and Middleware for an HTTP Handler

A web app is a handler: anything callable with `(Request, Reference<Response>)`. Put the routes in a `Router` and wrap
it in middleware written as a generic function that returns a closure.

```prime
import /std/http/*
import /std/text/*
import /std/text/view/*

[effects(heap_alloc)]
with_server_name<Next>([Next move] next) {
  return([mut inner{next}]([Request] request, [Reference<Response>] response) {
    inner(request, response)
    response.header("Server", "primestruct")
  })
}

[int effects(heap_alloc)]
main() {
  [Router mut] router{Router{}}
  router.get("/health", []([Request] request, [Reference<Response>] response) {
    response.text("ok", "text/plain")
  })
  [mut] app{with_server_name(router)}
  [String] raw{stringFrom("GET /health HTTP/1.1\r\n\r\n")}
  [Request] request{parseRequest(raw.view(), 1024)}
  [Response mut] response{Response{}}
  app(request, location(response))
  return(response.status)
}
```

Why this is good:
- The middleware takes `Next` generically and captures it, so wrapping a `Router` costs no allocation and the call
  is direct; `serve(with_server_name(router), config)` serves the same handler.
- Each route's lambda becomes the `Function<void, Request, Reference<Response>>` that `get` takes, boxed once when
  the route is added; a named handler definition works the same way.
- Handlers write through `Reference<Response>` and return nothing, so lambdas need no return-type annotation.
- `parseRequest` gives a carrier of views into `raw`: the request allocates nothing.

### A Page With a Form and a Button

Write a page with the `/std/html` `Writer` in a function that returns its `out`, and answer with `response.html`. A
button is a `<button>` in a `<form method="post">`; its route changes the state and redirects back to the page.
Give every page its language (`beginPage([title] ..., [lang] "en")`) and the viewport meta (`viewport()`), so screen
readers pick the right voice and phones lay it out at their width.

```prime
import /std/html/*
import /std/http/*
import /std/text/*
import /std/text/view/*

[return<String> effects(heap_alloc)]
greeting_page([StringView] name) {
  [Writer mut] page{Writer{}}
  page.beginPage([title] "Greeting", [lang] "en")
  page.viewport()
  page.beginBody()
  page.element("h1", name)
  page.beginForm("post", "/rename")
  page.label("name", "Name")
  page.input("text", "name", name)
  page.attribute("id", "name")
  page.button("Rename")
  page.endForm()
  page.endPage()
  return(page.out)
}

[int effects(heap_alloc)]
main() {
  [Router mut] router{Router{}}
  router.get("/", []([Request] request, [Reference<Response>] response) {
    response.html(greeting_page("<Ada>"))
  })
  router.post("/rename", []([Request] request, [Reference<Response>] response) {
    response.redirect("/")
  })
  [String] raw{stringFrom("GET / HTTP/1.1\r\n\r\n")}
  [Request] request{parseRequest(raw.view(), 1024)}
  [Response mut] response{Response{}}
  router.call(request, location(response))
  return(response.status)
}
```

Why this is good:
- The page reads in the order of its markup: each attribute call follows the start tag it belongs to, and the next
  content call closes the tag.
- Text and attribute values are escaped as they are written, so `<Ada>` shows as text in both the heading and the
  input's value; only `raw` writes markup unescaped.
- The POST route answers `redirect("/")`, a 303, so reloading the page does not submit the form again.

### A Web Page With Buttons

When routes share the app's state, keep it in a `WebApp<State>` (`/std/web`; an `AppRouter<State>` routes the same
way): each handler gets the state as its first parameter. A button that changes the state is a form that posts to its
own route, which redirects back to the page. When the change shows in one part of the page, register that part as a
region and let the form name it: with the stdlib's fragment script the click then swaps only that part.
`apps/todo_web/main.prime` is the whole app; this is its core.

```prime
[struct]
TodoList() {
  [vector<Todo> mut] todos{vector<Todo>()}
  [i32 mut] nextId{1}
  // add, toggle and remove change `todos`
}

// A form with one button that posts to `action` and replaces the list: a button that runs a route and comes back to
// the page, or, with the fragment script, gets the new list.
[effects(heap_alloc)]
button_form([Writer mut] page, [String] action, [StringView] label) {
  page.beginForm("post", action.view())
  page.fragmentTarget("todos")
  page.button(label)
  page.endForm()
}

// The items, read-only: the page writes them inside `<ul id="todos">`.
[effects(heap_alloc)]
write_items([Reference<Writer>] page, [TodoList] list) {
  for([i32 mut] index{0}; index < list.todos.count(); ++index) {
    write_todo(page, list.todos[index])
  }
}

// The region "todos": a fragment answer is the same items.
[effects(heap_alloc)]
write_todos([Reference<Writer>] page, [Reference<TodoList>] list) {
  write_items(page, list)
}

[WebApp<TodoList> effects(heap_alloc, io_err)]
todo_app() {
  [WebApp<TodoList> mut] app{WebApp<TodoList>{[state] TodoList{}}}
  app.region("todos", write_todos)
  app.view("/", []([TodoList] list, [Request] request, [Reference<Response>] response) {
    response.html(todo_page(list))
  })
  app.post("/todos", []([Reference<TodoList>] list, [Request] request, [Reference<Response>] response) {
    [String] title{request.formParam("title")}
    if(!title.empty()) {
      list.add(title)
    }
    response.redirect("/")
  })
  app.post("/todos/:id/toggle", []([Reference<TodoList>] list, [Request] request, [Reference<Response>] response) {
    list.toggle(todo_id(request))
    response.redirect("/")
  })
  return(app)
}
```

Why this is good:
- The state is a parameter, never a capture: a stored handler cannot borrow an outer binding, and a value capture
  would give each route its own copy. The router owns the one `TodoList` and lends it to the handler for the call.
- The state is a plain struct with methods (`add`, `toggle`, `remove`); handlers only read the request, call one of
  them and answer. The server calls the handlers that change the state one at a time (`serveWorkers` holds the app in an
  `RwLock`), so the state needs no locking of its own; the page is a `view`, which takes `[TodoList] list` and runs
  beside other views.
- Every POST answers `redirect("/")`, so the browser shows the page again with a GET and a reload never repeats a
  click. The buttons work with no JavaScript.
- One function, `write_todos`, writes the list for the page and for the fragment, so the two cannot drift apart.
  The handlers stay post/redirect/get: the app turns the redirect into the fragment when the script asks for one,
  and the page (which loads the script with `writeFragmentScript(page)`) needs no JavaScript of its own.
- Todos keep stable ids, so `/todos/:id/toggle` names one todo even after others are deleted.
- `serveWorkers(withRequestLog(todo_app()), config)` serves it on worker threads: a `WebApp` is a handler like a
  `Router`, and `serve` takes the same two arguments for a server on one thread.

### A Button That Takes Its Click Handler

When a page has a button with one reaction, register the button with its handler closure on a `WebApp<State>`
(`/std/web`) and let the app route the click. `apps/hello_button/main.prime` is the whole app; this is its
core.

```prime
[return<WebApp<Greeter>> effects(heap_alloc, io_err)]
hello_app() {
  [WebApp<Greeter> mut] app{WebApp<Greeter>{[state] Greeter{}}}
  // `said` belongs to this closure alone and lasts from click to click, because the closure is made once, here.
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

// The page writes the control it was given: a form that posts to the button's generated route.
[return<String> effects(heap_alloc)]
greeting_page([Reference<Greeter>] greeter, [Control] hello) {
  [Writer mut] page{Writer{}}
  page.beginPage("Hello")
  page.beginBody()
  page.element("h1", "Hello, button")
  write_lines(page, greeter.lines.view())
  hello.write(page)
  page.endPage()
  return(page.out)
}
```

Why this is good:
- The button and its reaction are one value at one place: there is no route string to keep in step between the form
  and the handler. The app generates `POST /_on/hello/click`, calls the closure and redirects back to the page.
- The closure keeps state only it needs in its own `mut` capture, and gets the shared state as its parameter, the same
  `Function<void, Reference<State>, PointerEvent>` shape a native button takes.
- The button is registered once, at setup, so `said` survives between requests; the page route only writes the
  `Control` it captured, so it cannot write a button that has no handler.
- The closure is bound to a local before it is passed so the handler has a name; a lambda whose capture list starts
  with `mut` also parses directly as a call argument.

A row of buttons that each act on one record, such as the Done button of each todo above, stays a form that posts to
a route with the record's id: a control is one button with one handler.

### A Native Button That Takes Its Click Handler

A native window's controls take their handlers the same way: register them on an `AppHandlers<State>`
(`/std/ui/native`) and let `app.run(handlers)` dispatch the events. `examples/native_ui/hello_button.prime` is the
whole program; this is its core.

```prime
[struct]
Greeter() {
  [Button] button{Button{}}

  [effects(heap_alloc)]
  say([String] line) {
    this.button.setTitle(line)
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("Hello Button")}
  [Window] window{app.window("Hello", 320i32, 120i32)}
  [Button] hello{app.button("Say hello")}
  window.setContentWidget(hello.widget())
  [AppHandlers<Greeter> mut] handlers{AppHandlers<Greeter>{[state] Greeter{[button] hello}}}
  // `said` belongs to this closure alone and lasts from click to click, because the closure is made once, here.
  [mut] sayHello{[mut said{0i32}]([Reference<Greeter>] greeter, [PointerEvent] event) {
    said = said + 1i32
    greeter.say(greeting(said))
  }}
  handlers.onClick(hello, sayHello)
  window.show()
  // Until the window closes or the app quits.
  app.run(handlers)
  return(0i32)
}
```

Why this is good:
- There is no event loop and no comparison of widget handles: the button and its reaction are joined once, at
  setup, and `run` calls the closure for each click.
- `sayHello` has the type of the web button's handler, `Function<void, Reference<Greeter>, PointerEvent>`, so the
  same closure could be given to `WebApp.button`.
- The state is a parameter, and the window closes and `run` returns without a handler for it: only the reaction the
  app cares about is written.
- A menu item and a toolbar button that do the same thing share one `Command` (`handlers.command(handler)`, then
  `menu.commandItem(...)` and `toolbar.commandButton(...)`), so they call one closure with one set of captures.

## Safe Extents And Cursor Examples

These examples cover the safe-array-extent and cursor surfaces from
`docs/architecture/SafeArrayExtentViews.md`. Some of that design note's syntax is not
implemented yet; each example below says explicitly whether it is verified
against the current release toolchain or is proposed syntax that does not
compile today.

### Runtime Extent Contract

`require(...)` is the runtime-capable contract form: the compiler proves the
predicate statically when it can, and otherwise lowers a deterministic
call-boundary check. This is verified against the current release toolchain.

```prime
[return<int> require(count(values) > 0)]
first_value([array<i32>] values) {
  return(values[0i32])
}

[return<int>]
main() {
  [array<i32>] values{array<i32>(41i32, 7i32)}
  return(first_value(values))
}
```

Why this is good:
- The precondition is stated once, next to the signature, instead of as a
  manual `if` check inside the body.
- Callers that cannot prove `count(values) > 0` statically still get a
  deterministic runtime check instead of undefined behavior.
- `values[0i32]` inside the body can rely on the contract already holding.

### Checked Slice Loop

`values.slice(start, end)` is checked read-only view construction: a range
outside the array faults at construction with a single bounds check, and the
borrow checker keeps the view from outliving `values`. This is verified
against the current release toolchain.

```prime
import /std/collections/slice/*

[return<int>]
sum_window([array<i32>] values, [i32] start, [i32] end) {
  [Slice<i32, Read>] window{values.slice(start, end)}
  [i32 mut] total{0i32}
  [i32 mut] i{0i32}
  while(i < window.count()) {
    total = total + window[i]
    i = i + 1i32
  }
  return(total)
}

[return<int>]
main() {
  [array<i32>] values{array<i32>(4i32, 7i32, 9i32, 11i32)}
  return(sum_window(values, 1i32, 3i32))
}
```

Why this is good:
- `values.slice(...)` names the checked view construction step separately from the
  loop that reads it.
- `window.count()` bounds the loop against the slice's own extent, not the
  original array's, so the loop stays correct if the slice range changes.
- The out-of-range case fails at construction, not partway through the loop.

### Forward Cursor Loop

`Cursor<T>` (`stdlib/std/cursor/cursor.prime`) is the first read-only forward
traversal API for `array<T>` and `vector<T>`. The cursor holds only a
position; the owning collection is always passed alongside it, which is what
lets the same cursor type cover both collection kinds. This is verified
against the current release toolchain.

```prime
import /std/cursor/*

[return<int> effects(none)]
sum_forward([vector<i32>] values) {
  [Cursor<i32> mut] it{startVector<i32>(values)}
  [Cursor<i32>] lim{limitVector<i32>(values)}
  [i32 mut] total{0i32}

  while(cursorNotEqual<i32>(it, lim)) {
    total = total + readVector<i32>(values, it)
    it = advance<i32>(it)
  }

  return(total)
}

[effects(heap_alloc), return<int>]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32, 9i32, 11i32)}
  return(sum_forward(values))
}
```

Why this is good:
- `limitVector(values)` is the one-past-final exclusive boundary, so the loop
  never reads past the last element and never skips it.
- `cursorNotEqual` makes the stopping condition symmetric with the starting
  condition instead of a separate index comparison.
- The same shape works for `array<T>` with `startArray`/`limitArray`/
  `readArray` instead of the `Vector`-suffixed functions.

### Reverse Cursor Loop

`reverseStartVector`/`reverseStartArray`, `reverseLimitVector`/
`reverseLimitArray`, and `retreat` mirror the forward cursor shape for
reverse traversal. `reverse_start` is the last readable position and
`reverse_limit` is a fixed one-before-first sentinel, so an empty collection
naturally produces zero loop iterations. This is verified against the
current release toolchain.

```prime
import /std/collections/*
import /std/cursor/*

[return<int> effects(none)]
sum_reverse([vector<i32>] values) {
  [Cursor<i32> mut] it{reverseStartVector<i32>(values)}
  [Cursor<i32>] lim{reverseLimitVector<i32>(values)}
  [i32 mut] total{0i32}

  while(cursorNotEqual<i32>(it, lim)) {
    total = total + readVector<i32>(values, it)
    it = retreat<i32>(it)
  }

  return(total)
}

[effects(heap_alloc), return<int>]
main() {
  [vector<i32> mut] values{vector<i32>(1i32, 2i32, 3i32, 100i32)}
  return(sum_reverse(values))
}
```

Why this is good:
- `reverseLimitVector` never needs a separate empty-collection check: for an
  empty vector, `reverse_start` and `reverse_limit` already land on the same
  position.
- `retreat` is the direct mirror of `advance`, so the loop body stays
  structurally identical to the forward version above.
- Reusing `readVector`/`cursorNotEqual` from the forward examples keeps the
  reverse traversal from introducing a second reading/comparison surface.

### Optional Pointer

`docs/architecture/SafeArrayExtentViews.md` specifies `Maybe<Pointer<T>>` as the safe
result type for allocation that can fail, instead of treating a null pointer
as an ordinary `Pointer<T>` value. `some<Pointer<T>>(...)` wraps an
already-allocated pointer; the built-in heap intrinsics themselves still
return a bare `Pointer<T>` (widening their own signature to return
`Maybe<Pointer<T>>` directly is tracked separately, if still needed, once a
concrete caller needs it). This is verified against the current release
toolchain.

```prime
import /std/maybe/*

[return<Maybe<Pointer<i32>>> effects(heap_alloc)]
try_alloc_slot([i32] initial) {
  [mut] slot{/std/intrinsics/memory/alloc<i32>(1i32)}
  assign(dereference(slot), initial)
  return(some<Pointer<i32>>(slot))
}

[unsafe return<int> effects(heap_alloc)]
main() {
  [Maybe<Pointer<i32>>] slot{try_alloc_slot(42i32)}
  return(pick(slot) {
    none {
      return(-1i32)
    }
    some(ptr) {
      [i32] value{dereference(ptr)}
      /std/intrinsics/memory/free(ptr)
      return(value)
    }
  })
}
```

Why this is good:
- The caller's `pick(slot) { none { ... } some(ptr) { ... } }` makes the
  allocation-failure path an explicit branch instead of a pointer the caller
  might forget to null-check.
- `some<Pointer<i32>>(...)` wraps the pointer once, right where it's
  produced, so the fallible result travels with the value from the start.
- `ptr` inside the `some` arm is a real `Pointer<i32>` (not a raw address),
  so `dereference(ptr)` and `free(ptr)` work exactly as they would on a
  directly-bound pointer. Freeing is an unsafe operation, so `main` is marked
  `[unsafe]`; code that only uses containers never needs it.

### Capability-Parameterized Reference Parameter

`docs/architecture/SafeArrayExtentViews.md` specifies `Reference<T, Capability>` and
`Slice<T, Capability>` sharing one underlying view model, with the
capability parameter carrying read/write/escape authority. `Reference<T,
Capability>` as a function parameter type is verified against the current
release toolchain, with `Read`/`Write`/`ReadWrite` capability markers
checked against the binding's own `mut` declaration at compile time (a
`Read` reference cannot be `mut`, and a `Write`/`ReadWrite` reference must
be). This is verified for both function parameters and local bindings;
using the two-argument form on a struct field or return type is still
rejected with a clear diagnostic rather than silently miscompiled, since
those contexts have not been audited yet.

```prime
[return<int>]
sum_read_only([Reference<array<i32>, Read>] values) {
  [i32 mut] total{0i32}
  [i32 mut] i{0i32}
  while(i < count(values)) {
    total = total + values[i]
    i = i + 1i32
  }
  return(total)
}

[return<int>]
main() {
  [array<i32>] values{array<i32>(1i32, 2i32, 3i32)}
  return(sum_read_only(values))
}
```

Why this is good:
- The `Read` capability documents at the call boundary that
  `sum_read_only` cannot write through `values`, and the compiler rejects a
  contradictory `mut` declaration on the same binding rather than trusting
  the name alone.
- The parameter's element type (`array<i32>`) is completely ordinary; the
  capability is metadata layered on top of the existing `Reference<T>`
  surface, not a new value representation callers need to learn.

### Capability-Parameterized Slice Parameter

`Slice<T, Capability>` is a real borrowed view (docs/spec/strings-and-views.md, Slices): a pointer to the
first element and a count, defined by the stdlib module `/std/collections/slice` (import it to use the
type). `Slice<T, Read>` is the stdlib struct `ReadSlice<T>`, which only reads; `Slice<T, Write>` is
`WriteSlice<T>`, which also writes. A view copies nothing, so a write through a `Write` view changes the
vector it was made from. Views of a `vector<T>` come from `values.view()`, `values.slice(start, end)` and
`values.sliceMut(start, end)`, and a view reads and writes with `window[i]` and `window[i] = v`.

```prime
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(none)]
sum_window([Slice<i32, Read>] window) {
  [i32 mut] total{0i32}
  for([i32 mut] i{0i32}, i < window.count(), i++) {
    total = total + window[i]
  }
  return(total)
}

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32, 9i32, 11i32)}
  [Slice<i32, Read>] window{values.slice(1i32, 3i32)}
  return(sum_window(window) + window[0i32])
}
```

Why this is good:
- `window` is built once with one range check and shares the vector's storage; the `Read` capability at the
  parameter boundary documents (and enforces) that `sum_window` cannot write through it: a read view has no
  `set`, `fill`, `sort` or other write operation.
- The operations are the same on every view and on every element type, including `u8`: `count`, `at`,
  `first`, `last`, `slice`, `find`, `contains`, `equals`, `compare`, `splitPart` and the rest.
- The vector must not change while a view of it is in use (a push may move its storage); the loan rules
  that reject this are a separate step in docs/roadmap/todo.md.


## Intentional Diagnostic Examples

These examples are intentionally invalid. Use them to show language rules that
should fail at compile time.

### Borrowed Value Cannot Mutate

When a borrow is still live, mutating the original binding should fail on the
line that tries to write through it.

```prime
[int]
borrowed_value_cannot_mutate() {
  [int mut] value{4}
  [Reference<int>] read_ref{location(value)}

  value = 9 // error: `value` is still borrowed by `read_ref`

  return(read_ref)
}
```

Why this is good:
- The failing line is obvious at a glance.
- The example maps cleanly to a rule that surprises C++ readers.
- The borrow stays visible in one small scope with no extra control-flow noise.

### Shared and Mutable Borrows Cannot Overlap

When a shared borrow remains live, an overlapping mutable borrow should be
shown as invalid even before any write happens.

```prime
[int]
shared_and_mutable_borrows_cannot_overlap() {
  [int mut] value{4}
  [Reference<int>] read_ref{location(value)}

  [Reference<int> mut] write_ref{location(value)} // error: `read_ref` is still live below

  return(read_ref)
}
```

Why this is good:
- The example teaches the exclusivity rule directly.
- The later `return(read_ref)` makes it obvious why the shared borrow is still live.
- The failure happens at the borrow introduction site, which keeps the rule easy to explain.

### Use-after-move on Owning Collections

When a helper consumes an owning heap-backed value, later use of the moved-from
binding should stay visibly invalid.

```prime
import /std/collections/*

[effects(heap_alloc), int]
use_after_move() {
  [vector<int> mut] values{1, 2}
  moved{move(values)}

  return(values.count()) // error: use-after-move: values
}
```

Why this is good:
- The required `heap_alloc` effect makes the ownership transfer concrete.
- The failing line is obvious at a glance, which makes the diagnostic easy to teach.
- The example shows move tracking on a real owning collection instead of a trivial scalar or local-only value.

## Example Hygiene

When adding or editing examples in docs:
- Prefer top-level surface spelling unless the example is explicitly about
  canonical form.
- Keep examples minimal but runnable.
- Re-check examples with the current compiler before treating them as style
  guidance.
