# 2. Language Guide

[← 1. Getting Started](01-getting-started.md) · [Documentation Hub](../README.md) · **Next:** [3. Language Reference →](03-language-reference.md)

---

This guide introduces PrimeStruct's user-facing surface language through small, self-contained examples. For formal grammar and type rules, see [Chapter 3: Language Reference](03-language-reference.md).

## 2.1 The Envelope Idea in One Minute

Every definition and call in PrimeStruct is built on a single underlying AST shape called an **Envelope**:

```prime
[transforms] name<compile_time_args>(parameters) { body }
```

- Square brackets `[...]` carry **transforms and metadata**: return types, mutability (`mut`), visibility (`public`/`private`), effects (`effects(...)`), contracts (`require(...)`, `ensure(...)`), and declaration kinds (`struct`, `enum`, `sum`, `namespace`, `test`).
- Angle brackets `<...>` carry optional **compile-time arguments** (types or non-negative integer constants).
- Parentheses `(...)` carry **runtime parameters or call arguments**.
- Braces `{...}` hold a **definition body**—or, for local bindings and value construction, the **initializer**.

Surface syntax gives you infix operators (`a + b * 2`), indexing (`items[i]`), method calls (`items.push(x)`), and familiar control-flow blocks (`if`, `while`, `for`), all of which normalize cleanly into envelopes before semantic analysis.

## 2.2 Values, Types, and Local Bindings

Local bindings use braces `{...}` for initialization and are **immutable by default**:

```prime
[int]
compute() {
  limit{100}               // immutable local; type `int` inferred from `100`
  [f64] scale{0.25}        // explicit type pin (`0.25` adopts `f64` from context)
  [mut] current{0}         // mutable local; `int` inferred
  [int mut] steps{0}       // explicit type + mutable

  while(current < limit) {
    current = current + 10
    ++steps
  }
  return(steps)
}
```

### Core Scalar Types

| Type | Meaning | Example Literals |
| --- | --- | --- |
| `int` (`i32`) | Default 32-bit signed integer | `0`, `42`, `-7` |
| `i8`, `i16`, `i64` | 8-, 16-, and 64-bit signed integers | `0`, `1024` (context-typed) |
| `u8`, `u16`, `u32`, `u64` | Unsigned fixed-width integers | `0`, `255` (context-typed) |
| `float` (`f32`), `f64` | IEEE-754 single and double precision floats | `1.5`, `0.0166667` |
| `bool` | Boolean truth value | `true`, `false` |
| `string` | Immutable UTF-8 module string literal / handle | `"hello"` |

> [!TIP]
> Write plain numeric and string literals (`0`, `1.5`, `"hello"`). PrimeStruct infers widths from the surrounding binding or parameter type and rejects ambiguous mixed-width arithmetic instead of performing silent lossy coercions. Use `convert<TargetType>(value)` for explicit numeric conversions.

## 2.3 Functions, Return Types, and Labeled Arguments

A function places its return type and transforms in `[...]` before its name (or omits the return type when the body already makes it unambiguous). When calling a function with multiple parameters—especially parameters of the same type—attach `[param_name]` labels at the call site for clarity:

```prime
// Explicit return type `[int]`
[int]
clamp_score([int] base, [int] bonus, [int] penalty{0}) {
  return(base + bonus - penalty)
}

// Inferred return type from `return(...)`
twice([int] n) {
  return(n * 2)
}

[int]
main() {
  score{clamp_score([base] 50, [bonus] 15, [penalty] 5)}
  return(twice(score))
}
```

### Program Entry Point

Executable programs start at `/main` by default (configurable via `--entry /path`). `main` returns `int` or `void` and takes either no arguments or `[array<string>] args`:

```prime
[int]
main([array<string>] args) {
  if(args.count() > 1) {
    print_line(args[1])
  }
  return(0)
}
```

## 2.4 Explicit Effects at Function Boundaries

PrimeStruct tracks side effects explicitly in function signatures:

- **Omitted `[effects]`:** defaults to `io_out` (the function may write to standard output via `print` / `print_line`, and call pure or `io_out` helpers, but **cannot** allocate on the heap, touch files, or open sockets).
- **Explicit `[effects(...)]` replaces the default:** writing `effects(heap_alloc)` grants *only* heap allocation; if that function also prints to stdout, write `effects(heap_alloc, io_out)`.
- **`[effects(none)]` or `[pure]`:** compiler-checked purity. The function cannot print, allocate, or mutate external state.
- **`[effects(heap_alloc)]`:** required whenever a function (or anything it calls) allocates dynamic memory (`vector<T>`, `map<K, V>`, `String`, closures, etc.).
- **Other capability effects:** `io_err`, `file_read`, `file_write`, `net_io`, `ffi`, `atomic`, `lock`, `channel`, `gpu_dispatch`. Multiple effects are listed inside `effects(...)`, e.g. `[int effects(heap_alloc, io_err)]`.

```prime
import /std/collections/*

[int effects(none)]
sum_pair([int] a, [int] b) {
  return(a + b)
}

[int effects(heap_alloc)]
build_and_sum() {
  [vector<int> mut] items{10, 20}
  items.push(sum_pair(3, 4))
  return(items[0] + items[1] + items[2])
}
```

If `build_and_sum()` omitted `effects(heap_alloc)`, compilation would fail immediately naming the exact allocating call.

## 2.5 Control Flow

Conditions in `if`, `while`, and `for` must evaluate to `bool` (there is no implicit integer-to-boolean truthiness).

```prime
[int effects(none)]
classify([int] x) {
  // `if` as an expression when both branches yield compatible values:
  sign{if(x >= 0) { 1 } else { -1 }}

  // `if` / `else` statement blocks:
  [mut] acc{0}
  if(x > 0) {
    for([int mut] i{0}; i < x; ++i) {
      acc = acc + sign
    }
  } else {
    acc = sign
  }

  // Counted `repeat(n)` skips the body when `n <= 0`:
  repeat(2) {
    acc = acc + 1
  }
  return(acc)
}
```

PrimeStruct also provides `while(cond) { ... }` and `loop(count) { ... }` (which faults with exit code `3` if a runtime `count` is negative).

## 2.6 Structs, Methods, and Lifecycle Hooks

Value types are declared with `[struct]`. Fields can carry default initializers and `public`/`private` visibility. Struct construction always uses **braces** `Type{...}` (positional or labeled), never parentheses:

```prime
[struct]
Counter {
  [int] step{1}
  [int mut] total{0}

  [int effects(none)]
  current() {
    return(this.total)
  }

  [mut void effects(none)]
  advance() {
    this.total = this.total + this.step
  }
}

[int]
main() {
  [Counter mut] c{Counter{[step] 5}}
  c.advance()
  c.advance()
  return(c.current()) // 10
}
```

- Methods nested inside a struct receive an implicit `this` (mark the method `[mut]` if it modifies fields).
- Helper functions defined outside a struct under `/Type/methodName([Type] self, ...)` also support `value.methodName(...)` call sugar.
- Custom resource management uses zero-argument `Create()` / `Destroy()` and single-reference `Copy(other)` / `Move(other)` lifecycle hooks inside the struct.

## 2.7 Enums and Algebraic Sum Types

Use `[enum]` for fixed sets of scalar categories (entries count up from `0` unless assigned an explicit integer):

```prime
[enum]
LogLevel {
  debug
  info
  warn = 10
  error = 11
}

[bool effects(none)]
is_urgent([LogLevel] level) {
  return(level == LogLevel.error || level == LogLevel.warn)
}
```

Use `[sum]` for tagged unions whose variants carry payloads, paired with exhaustive `pick(...)` matching:

```prime
[struct]
Point {
  [int] x{0}
  [int] y{0}
}

[sum]
Command {
  idle
  [int] wait_ms
  [Point] move_to
}

[int effects(none)]
describe_cost([Command] cmd) {
  return(pick(cmd) {
    idle {
      0
    }
    wait_ms(ms) {
      ms
    }
    move_to(pt) {
      pt.x + pt.y
    }
  })
}

[int]
main() {
  [Command] c1{}                    // default-initializes the leading unit variant `idle`
  [Command] c2{[wait_ms] 25}
  [Command] c3{Point{[x] 4, [y] 6}} // unique payload type infers variant `move_to`
  return(describe_cost(c1) + describe_cost(c2) + describe_cost(c3))
}
```

## 2.8 Collections

Import `/std/collections/*` for dynamic collections and indexing/method sugar:

- **`array<T>`:** fixed-size language-core sequence (`array<int>{1, 2, 3}`).
- **`vector<T>`:** growable heap-allocated contiguous sequence (`vector<int>{1, 2, 3}`, `.push(x)`, `.pop()`, `.reserve(n)`, `.clear()`, `.remove_at(i)`, `.remove_swap(i)`, `.count()`, `v[i]`).
- **`map<K, V>`:** key-value associative container (`[map<int, int>] m{1, 10, 2, 20}`, `.count()`, `m[k]`).
- **`soa<T>`:** Structure-of-Arrays container (`/std/collections/soa/*`) for cache-friendly data-oriented layouts with `to_soa(...)` / `to_aos(...)` conversions.

> [!IMPORTANT]
> Collection mutators (`values.push(x)`, `values.reserve(8)`, `values.clear()`) are **statement-only** operations and require the receiver binding to be declared `mut`.

## 2.9 Ownership, Moves, and Borrowing

PrimeStruct enforces deterministic value lifetimes without a garbage collector:

- **`move(binding)`** transfers ownership of a `mut` binding to a new owner; reading the moved-from binding afterward is a compile-time error until it is reinitialized.
- **`Reference<T>`** borrows an existing value via `location(target)` and accesses it via `dereference(ref)` (or capability-restricted parameters like `[Reference<array<int>, Read>]`). Mutable borrows obey exclusivity rules so two active aliases cannot mutate and read the same storage simultaneously.

```prime
[void effects(none)]
add_in_place([Reference<int> mut] slot, [int] delta) {
  assign(dereference(slot), dereference(slot) + delta)
}

[int]
main() {
  [int mut] value{10}
  [Reference<int> mut] ref{location(value)}
  add_in_place(ref, 5)
  return(value) // 15
}
```

## 2.10 Error Handling (`Result`, `?`, and `on_error`)

Recoverable errors are values of type `Result<T, Error>` (or status-only `Result<Error>`). Functions that propagate failures attach an `on_error<ErrorType, handler_fn>` boundary or return a `Result` themselves, using postfix `?` (`try`) to unwrap successes and short-circuit failures:

```prime
import /std/collections/*

[Result<int, ContainerError> effects(none)]
first_item([array<int>] items) {
  if(items.count() == 0) {
    return(containerErrorResult<int>(containerEmpty()))
  }
  return(Result.ok(items[0]))
}

[effects(io_err)]
log_container_error([ContainerError] err) {
  print_line_error(err.why())
}

[int effects(io_err) on_error<ContainerError, log_container_error>]
main() {
  items{array<int>{42, 99}}
  head{first_item(items)?}
  return(head)
}
```

For optional values without an error payload, import `/std/maybe/*` and use `Maybe<T>` (`some<T>(v)`, `none<T>()`, matched with `pick`).

## 2.11 Generics and Contracts

Definitions can be parameterized over types (`<T>`, or trailing heterogeneous type packs `<Ts...>`) and guarded by `require(...)` preconditions and `ensure(...)` postconditions:

```prime
[struct]
Pair<LeftT, RightT> {
  [LeftT] left
  [RightT] right
}

[T effects(none) require(lo <= hi)]
clamp_generic<T>([T] value, [T] lo, [T] hi) {
  if(value < lo) {
    return(lo)
  }
  if(value > hi) {
    return(hi)
  }
  return(value)
}

[int]
main() {
  pair{Pair<i32, i32>{[left] 3, [right] 9}}
  return(clamp_generic(20, pair.left, pair.right)) // 9
}
```

## 2.12 Namespaces, Imports, and Libraries

Definitions live inside hierarchical slash-separated paths (`/std/math/clamp`, `/geometry/Point`). Group definitions with `namespace` blocks and bring modules into scope with `import`:

```prime
// Standard library namespace wildcard or symbol import
import /std/math/*

// Relative source file import
import<"./helpers.prime">

namespace geometry {
  [public struct]
  Vec2i {
    [public int] x{0}
    [public int] y{0}
  }

  [public int effects(none)]
  manhattan([Vec2i] a, [Vec2i] b) {
    return(abs(a.x - b.x) + abs(a.y - b.y))
  }
}
```

- Definitions default to module-private unless marked `public`.
- Reusable modules can be compiled into standalone, SHA-256 verified `.psa` archives (`primec --emit=lib geometry.prime -o geometry.psa`) and linked by consumers via `primec --library geometry.psa app.prime`.

---

[← 1. Getting Started](01-getting-started.md) · [Documentation Hub](../README.md) · **Next:** [3. Language Reference →](03-language-reference.md)
