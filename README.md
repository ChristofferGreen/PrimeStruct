# PrimeStruct

PrimeStruct is an experimental systems programming language built around one
structural core.

The same source language can be:
- compiled to a native executable directly
- compiled to C++ and then to a native executable
- run directly on the PrimeScript VM
- lowered to GPU-oriented backends for the supported subset

Everything lowers through one canonical IR first. The goal is a language that
stays readable, keeps important behavior visible, and still compiles through
one deterministic core.

At a glance:
- pure helpers can stay short
- effects such as allocation and IO can be part of the function boundary
- locals can stay concise when the initializer already shows enough
- the readable surface still lowers through one small canonical core before IR

## The Envelope Model

PrimeStruct is built around one canonical form: the envelope.

```prime
[transform-list] name<template-list>(param-list) { body }
```

Definitions and executions both use that same shape in the AST. A definition
has a body. An execution is the same envelope with an implicit empty body, so
`fib(10)` and `print_line("hello")` are execution envelopes.

The syntax pieces are:
- `[...]`: transforms and attributes. This is where return envelopes, effects,
  visibility, traits, and markers such as `struct` live.
- `name`: the definition name or call target.
- `<...>`: optional template arguments.
- `(...)`: parameters on a definition, arguments on an execution.
- `{...}`: a definition body. For bindings, braces hold the initializer.

For example, in `[int] fib([int] n) { ... }`, the first `[int]` says the
definition returns an `int`, `fib` is the name, `([int] n)` is the parameter
list, and `{ ... }` is the body.

This envelope idea underpins the whole language. Surface features such as
operator syntax, `if (...) { ... } else { ... }`, indexing, and method sugar
are rewritten into a smaller envelope-based core before semantic analysis and
IR lowering.

## Reading The Surface

The surface syntax is compact. These rules make the examples below easier to
read:
- `name{expr}` introduces a local binding when the initializer already fixes
  the type.
- `[Type] name{expr}` is the same idea with an explicit type pin.
- `[int effects(io_err)]` means "this helper returns an `int` and may perform
  `io_err` effects." A helper with no `[effects(...)]` gets the default set
  (`io_out`, so it can print), and `[effects(none)]` asks the compiler to prove
  it does nothing at all.
- The return type can be left out when the body shows it: `twice([int] n) {
  return(n * 2) }` is fine.
- Write plain literals: `0`, `1`, `-1`, `"text"`. The compiler fills in the
  literal suffixes (`0i32`), the `return<...>` wrapping and the default effects
  before lowering. Code full of `0i32` and `[return<int>]` is the
  bottom-level canonical spelling, meant for dumps and spec work, not for
  programs; it is not how PrimeStruct is supposed to read.

## Language Levels

PrimeStruct is organized into four language levels. Each higher level lowers
into the one below it:
- `0.Concrete`: fully explicit canonical envelopes
- `1.Template`: canonical syntax plus explicit templates
- `2.Inference`: canonical syntax plus `auto` and omitted envelopes
- `3.Surface`: the readable surface with operator sugar, indexing, collection
  literals, and block-style control flow

The `examples/` tree follows the same naming, so `examples/0.Concrete/` shows
the fully explicit form and `examples/3.Surface/` shows the intended user-facing
surface, while `examples/4.Transforms/` shows checked transform modules and
consumers without defining a new language level.

## Feature Snapshot

Current language features include:
- envelope-based definitions and executions
- explicit effects: a function that allocates says `effects(heap_alloc)`, so
  no call hides an allocation; the default set is only `io_out`
- structs with defaults, methods, visibility, and static members
- enums (`[enum]`) and tagged sums (`[sum]` with `pick`)
- template parameters plus omitted-envelope and `auto`-based inference
- namespaces, slash-path imports, and public/private import visibility
- arrays, vectors, maps, indexing, and collection method sugar
- labeled arguments and labeled struct construction
- `if`, `while`, `for`, and operator surface syntax that lower into the
  canonical core
- ownership-aware moves with `move(...)`
- borrowing through `Reference<T>` with exclusivity rules
- `Result<T, Error>` plus `?` propagation and `on_error` handlers
- struct reflection through `reflect` and `meta.*` queries
- multiple execution targets: VM, direct native, C++-backed native, Wasm, and
  GPU-oriented backends

Current concurrency model:
- the language makes mutability, effects, moves, and borrows explicit
- thread and queue placement are still host-driven rather than spelled as core
  language annotations

## Examples

Hello world:

```prime
[int]
main() {
  print_line("Hello, world!")
  return(0)
}
```

Fibonacci:

```prime
[int]
fib([int] n) {
  if (n < 2) {
    return(n)
  } else {
    return(fib(n - 1) + fib(n - 2))
  }
}

[int]
main() {
  return(fib(10))
}
```

Struct defaults and field labels:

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

Algebraic sum values:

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
main() {
  [Circle] explicit_circle_payload{[radius] 3}
  [Circle] inferred_circle_payload{[radius] 4}

  [Shape] explicit_shape{[circle] explicit_circle_payload}
  [Shape] inferred_shape{inferred_circle_payload}

  return(shape_score(explicit_shape) + shape_score(inferred_shape))
}
```

Effects at the boundary. Allocation is never hidden: a function that builds a
`String`, a vector or a closure declares `heap_alloc`, and every caller that
reaches it does too. Leaving it out is a compile error that names the call
(`/std/text/stringFrom requires heap_alloc effect in /greeting`):

```prime
import /std/text/*
import /std/text/view/*

[int effects(none)]
square([int] n) {
  return(n * n)
}

[String effects(heap_alloc)]
greeting([string] name) {
  return(stringFrom("Hello, ") + stringFrom(name))
}

[int effects(heap_alloc)]
main() {
  [String] text{greeting("PrimeStruct")}
  return(text.count() + square(3))
}
```

`square` is checked pure; `greeting` and `main` say they allocate. Text comes in
three forms: `string` is a literal or a fixed string value, `String` is owned,
growable text (`/std/text`), and `StringView` is a borrowed slice of either
(`text.view()`). `+` joins `String` values into one allocation; today it needs
`import /std/text/view/*` beside `/std/text/*`, and a literal operand is
wrapped with `stringFrom` (both are being fixed: TODO-6414, TODO-6415).

Enums:

```prime
[enum generate(Equal, NotEqual)]
Role() {
  check
  practice
  review
}

[int]
weight([Role] role) {
  if(role == Role.review) {
    return(3)
  }
  return(1)
}

[int]
main() {
  return(weight(Role.review) + weight(Role.check))
}
```

Entries count up from `0` unless given a value (`check = 5`). Use an enum, not
a string, for a fixed set of categories. `generate(Equal, NotEqual)` is what
gives `==` today (TODO-6429 makes it the default).

Initializer-first local bindings:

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

If you want the type spelled out, use `[int] limit{5}`.

Error handling:

```prime
import /std/file/*

[Result<int, FileError>]
load_count() {
  return(Result.ok(7))
}

[effects(io_err)]
report_file_error([FileError] err) {
  print_line_error(err.why())
}

[int effects(io_err) on_error<FileError, report_file_error>]
main() {
  count{load_count()}
  return(count?)
}
```

The entrypoint is explicit about both error handling and effects without
forcing that ceremony onto every pure helper.

Named arguments:

```prime
[int]
compute_score([int] base, [int] bonus, [int] penalty) {
  return(base + bonus - penalty)
}

[int]
main() {
  return(compute_score([base] 10, [bonus] 4, [penalty] 2))
}
```

Collections:

```prime
import /std/collections/*

lookup_value() {
  pairs{map<int, int>{7=10, 9=4}}
  return(pairs[7] + pairs[9])
}
```

Use `import /std/collections/*` for top-level collection examples that rely on
bare collection names, method sugar, or direct indexing.

## Easy To Get Wrong

Notes for people (and coding agents) reading or writing PrimeStruct for the
first time, collected from real first attempts:
- Do not copy the canonical spelling. Older examples and dumps show `0i32`,
  `[return<int>]` and `effects(...)` on every line; programs use the surface
  form above. [`docs/guides/CodeExamples.md`](docs/guides/CodeExamples.md) is the style
  authority.
- `effects(heap_alloc)` is not boilerplate to remove. It is the point: the
  signature says the function allocates. Leave out `[effects]` only where the
  default (`io_out`) is right, and use `effects(none)` for code that must stay
  pure.
- Use labeled arguments (`compute_score([base] 10, [bonus] 4)`) or labeled
  construction (`Item{[id] "L1", [lesson] 6}`) when a call has several
  parameters of the same type, instead of a long positional list.
- Use `[enum]` for categories rather than strings.
- `print_line` takes literals, numbers and `string` bindings; run-time `String`
  text cannot be printed with it yet (TODO-6364).
- Collection walks are index loops today:
  `for([int mut] i{0}; i < items.count(); ++i) { ... }`. A range form
  `for([T] item : items)` is planned (TODO-6430).
- Check the spec and `docs/guides/CodeExamples.md` before deciding a feature is
  missing; if it really is, file it in `docs/roadmap/todo.md`.

For a larger program, `examples/apps/` has web apps built on `/std/web`
(`todo_web`, `hello_button`) and `examples/apps/hsk1_tutor`, a full
server-rendered app.

## What PrimeStruct Emphasizes

PrimeStruct is not aiming to look maximally familiar. It is trying to make a
few things easier to see in source code:
- what a function returns
- what effects it may perform
- when a local binding is simply "bind this name to this initializer"
- how readable surface syntax maps to one deterministic canonical core

If some syntax looks unusual at first glance, that is usually because
PrimeStruct favors visible structure over inherited C-family defaults.

## Concurrency And Threads

PrimeStruct takes a conservative view of multithreading.

The language tries to make the pieces that matter for concurrent code explicit:
- bindings are immutable by default
- `mut` is spelled on writable state
- effects are part of the function boundary
- `move(...)` and `Reference<T>` make ownership and borrowing visible

At the same time, PrimeStruct does not currently bake queue or thread placement
into ordinary source code. Scheduling is host-driven today, so programs do not
carry thread-affinity or runner annotations in the language core yet.

The idea is to keep the core semantics deterministic and portable across the
VM, direct native emission, C++-backed native builds, and GPU-oriented targets.
Ownership, borrowing, effects, and evaluation order are part of the language;
thread placement and runtime scheduling policy are currently part of the host
environment.

## Quick Start

Prerequisites:
- Bash-compatible shell
- CMake 3.20+
- A C++23 compiler such as `clang++` or `g++`
- Python 3
- `rg` (`ripgrep`)

Build the release configuration and run the test gate:

```bash
./scripts/compile.sh --release
```

Run a program on the VM:

```bash
./build-release/primevm examples/0.Concrete/hello_world.prime --entry /main
```

Compile a program to a native executable through the C++ path:

```bash
./build-release/primec --emit=exe examples/0.Concrete/hello_world.prime -o hello
./hello
```

Compile a program to a native executable through the direct native path:

```bash
./build-release/primec --emit=native examples/0.Concrete/hello_world.prime -o hello_native
./hello_native
```

If you want the default debug build instead:

```bash
./scripts/compile.sh
```

For more runnable samples, start in:
- [`examples/0.Concrete/`](examples/0.Concrete/)
- [`examples/3.Surface/`](examples/3.Surface/)
- [`examples/4.Transforms/`](examples/4.Transforms/)

Inspect the pipeline stages directly:

```bash
./build-release/primec --dump-stage=pre_ast examples/0.Concrete/hello_world.prime
./build-release/primec --dump-stage=ast examples/0.Concrete/hello_world.prime
./build-release/primec --dump-stage=ast-semantic examples/0.Concrete/hello_world.prime
./build-release/primec --dump-stage=semantic-product examples/0.Concrete/hello_world.prime
./build-release/primec --dump-stage=ir examples/0.Concrete/hello_world.prime
./build-release/primec --dump-stage=ir-lowered examples/0.Concrete/hello_world.prime
./build-release/primec --dump-stage=ir-optimized -O1 examples/0.Concrete/hello_world.prime
```

Run the architecture triage dashboard when source-locks, include-layer
exceptions, semantic-product fact families, file size hotspots, or graph and
semantic-memory budget artifacts need a quick read:

```bash
python3 scripts/checks/architecture_health_dashboard.py --root .
```

## Where To Go Next

- [`docs/PrimeStruct.md`](docs/PrimeStruct.md) for the main language and
  compiler design document
- [`docs/guides/PrimeStruct_SyntaxSpec.md`](docs/guides/PrimeStruct_SyntaxSpec.md) for syntax
  and entry-point rules
- [`docs/guides/CodeExamples.md`](docs/guides/CodeExamples.md) for readable PrimeStruct
  example style
- [`docs/guides/Coding_Guidelines.md`](docs/guides/Coding_Guidelines.md) for broader code and
  API guidance
- [`examples/`](examples/) for runnable samples by language level
- [`AGENTS.md`](AGENTS.md) for contributor workflow and repo rules

## Useful Facts

- Default entry path: `/main`
- Entry definitions may take either no parameters or one `array<string>`
  parameter
- `primec` is the compiler and `primevm` runs programs on the VM
- `primec --emit=native` emits a native executable directly
- `primec --emit=cpp` emits C++, and `primec --emit=exe` uses the C++ path to
  produce a native executable
- `primec --emit=optexe` (executable) and `--emit=optcpp` (source) emit
  structured C++ that the host compiler optimizes: IR stack slots and locals
  become C++ variables, blocks become labels, and `-O<n>` also sets the host
  `clang++` level (default `-O2`). Output matches the VM; `CallHost` is not
  supported
- imports are expanded before semantics, so compilation works over one
  flattened unit by default
- `--dump-stage=pre_ast|ast|ast-semantic|semantic-product|ir|ir-lowered|ir-optimized`
  exposes the main compiler stages for debugging and tooling
- the shared IR optimizer runs at `-O2` by default for `primevm` and the VM,
  native and optexe outputs (`--opt-list` shows the passes, `--opt-report`
  what they did); `-O0` turns it off and is the default for dumps, debug
  sessions and the other output kinds
- Release builds live in `build-release/`
- Debug builds live in `build-debug/`

## Status

PrimeStruct is experimental. The language and toolchain are evolving quickly,
and backward compatibility is not guaranteed yet.

## License

Licensed under the terms in [`LICENSE`](LICENSE).
