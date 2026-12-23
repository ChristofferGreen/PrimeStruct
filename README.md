# PrimeStruct

[![Release Gate](https://github.com/ChristofferGreen/PrimeStruct/actions/workflows/release-gate.yml/badge.svg)](https://github.com/ChristofferGreen/PrimeStruct/actions/workflows/release-gate.yml)
[![iOS Embed](https://github.com/ChristofferGreen/PrimeStruct/actions/workflows/ios-embed.yml/badge.svg)](https://github.com/ChristofferGreen/PrimeStruct/actions/workflows/ios-embed.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

**PrimeStruct** is an experimental systems programming language built around a single structural AST core, explicit boundary effects, and deterministic multi-target compilation.

One readable source program lowers through a canonical **Envelope** representation into a typed intermediate representation (IR), targeting direct native executables, optimizing C++, a deterministic VM, WebAssembly, GPU shaders, and an embeddable C++ runtime.

[**Documentation Hub**](docs/README.md) · [**Getting Started**](docs/manual/01-getting-started.md) · [**Language Guide**](docs/manual/02-language-guide.md) · [**Language Reference**](docs/manual/03-language-reference.md) · [**Toolchain & CLI**](docs/manual/04-toolchain-and-cli.md) · [**Standard Library**](docs/manual/05-standard-library.md) · [**API Reference**](docs/api/README.md) · [**Embedding & FFI**](docs/manual/06-embedding-and-ffi.md)

---

## Why PrimeStruct?

- **Visible Effects & Capabilities** — Side effects belong to the function signature. Functions without `[effects(...)]` default only to console output (`io_out`); writing an explicit `effects(...)` list replaces that default, so heap allocation must be declared with `effects(heap_alloc)` (or `effects(heap_alloc, io_out)` if also printing), and `[effects(none)]` (or `[pure]`) is compiler-checked purity. Build scripts and untrusted modules can be sandboxed with `--allow-effects` and `--allow-import`.
- **Readable Surface, One Structural Core** — Day-to-day code uses familiar operators, inferred local bindings (`count{load_count()}`), labeled arguments, method sugar, and structured control flow. Under the hood, every definition and call normalizes to one canonical AST shape—the **Envelope**—keeping tooling, hashing, and semantics uniform.
- **Multi-Target by Construction** — All backends consume the same validated semantic product and typed IR, with consistent two's-complement wrapping arithmetic, ownership lifecycles, and deterministic trap semantics across native, C++, VM, and Wasm targets.
- **Verification & Tooling Built In** — `primec` ships with unit and shrinking property-based testing (`--test`), SMT-backed formal verification (`--prove` via Z3 or cvc5), a token-preserving canonical formatter (`--format`), a semantic raise linter (`--lint=raise`), PrimeStruct-native build graphs (`primec build`), C/C++ binding generation (`primec bind`), and an LSP server (`primec-lsp`).

---

## A Quick Taste

### 1. Explicit effects and concise bindings

Allocation and I/O never hide behind ordinary calls. Pure helpers stay compact, while allocating functions state `effects(heap_alloc)` at their boundary:

```prime
import /std/collections/*

[int effects(none)]
dot_product([vector<int>] left, [vector<int>] right) {
  [mut] total{0}
  for([int mut] i{0}; i < left.count(); ++i) {
    total = total + left[i] * right[i]
  }
  return(total)
}

[int effects(heap_alloc, io_out)]
main() {
  [vector<int> mut] weights{2, 4, 6}
  weights.push(8)
  inputs{vector<int>{1, 3, 5, 7}}
  print_line(dot_product(weights, inputs))
  return(0)
}
```

### 2. Algebraic data types and exhaustive matching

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

[int effects(none)]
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

### 3. Contracts, error handling, tests, and formal proofs

Runtime preconditions (`require`), postconditions (`ensure`), `Result<T, E>` propagation (`?` with `on_error`), property tests (`[test]`), and SMT-verified proofs (`[pure prove]`) live in the same language:

```prime
import /std/test/*

[int pure prove require(lo <= hi) ensure(result >= lo && result <= hi)]
clamp_value([int] value, [int] lo, [int] hi) {
  if(value < lo) {
    return(lo)
  }
  if(value > hi) {
    return(hi)
  }
  return(value)
}

[test require(lo <= hi) effects(none)]
clamp_stays_in_bounds([int] value, [int] lo, [int] hi) {
  clamped{clamp_value(value, lo, hi)}
  check(clamped >= lo && clamped <= hi)
}

[int]
main() {
  print_line(clamp_value(42, [lo] 0, [hi] 10))
  return(0)
}
```

Run the property test across 100 generated trials or discharge the contract mathematically with Z3/cvc5:

```bash
primec --test clamp.prime
primec --prove clamp.prime
```

---

## Architecture & Targets

Every PrimeStruct source unit passes through a deterministic front-end and IR pipeline before backend emission:

```mermaid
flowchart LR
  S["Surface Source (.prime)"] --> E["Canonical Envelope AST"]
  E --> V["Semantic Validation & Product"]
  V --> IR["Typed IR & Optimizer (-O0..-O3)"]
  IR --> N["Direct Native (--emit=native)"]
  IR --> C["Optimizing C++ (--emit=optexe)"]
  IR --> VM["PrimeScript VM (primevm)"]
  IR --> W["WebAssembly (wasi / browser)"]
  IR --> G["GPU Shaders (SPIR-V / GLSL)"]
  IR --> L["Library Archive (.psa)"]
```

| Target | Invocation | Primary Use Case |
| --- | --- | --- |
| **Direct Native** | `primec app.prime -o app` (`--emit=native`) | Fast direct native binary emission (default target) |
| **Optimizing C++** | `primec --emit=optexe app.prime -o app` | Structured C++ lowered through host `clang++ -O2` with `layout(c)` fidelity |
| **PrimeScript VM** | `primevm app.prime` / `primec --emit=vm` | Deterministic execution, seeded task scheduling, sync replay, and DAP debugging |
| **WebAssembly** | `primec --emit=wasm --wasm-profile wasi\|browser` | Portable WASI CLI modules and zero-import browser Wasm modules |
| **GPU Compute / Shaders** | `primec --emit=spirv` / `--emit=glsl` | Lowering the supported numeric/vector/matrix subset to SPIR-V and GLSL |
| **Library Archive** | `primec --emit=lib mod.prime -o mod.psa` | Deterministic, SHA-256 verified module archives linked via `--library` |
| **C++ Embedding** | `PrimeStruct::embed` / `embed_runtime` | Full in-process compile+run engine or ~200–435 KB bytecode-only host runtime (iOS-ready) |

---

## Toolchain Overview

| Tool / Command | Purpose |
| --- | --- |
| `primec <file.prime> -o <out>` | Compile PrimeStruct source to native, C++, IR, Wasm, SPIR-V, GLSL, or `.psa` libraries |
| `primec build [dir]` | Evaluate a sandboxed `make.prime` build graph (`--profile build`) and execute targets |
| `primec --test <file.prime>` | Run `[test]` unit tests and shrinking property tests (`--emit-coverage` for JSON hit counts) |
| `primec --prove <file.prime>` | Verify `[pure prove]` contracts via Z3/cvc5 (`--prove-strict` for CI, `--emit-smt` for VCs) |
| `primec --format [--write] <file>` | Format source into canonical layout while verifying AST hash equivalence |
| `primec --lint=raise <file>` | Suggest idiomatic surface rewrites proven to produce the identical canonical program |
| `primec --emit=outline <file>` | Export a deterministic JSON program outline (signatures, effects, purity, call graph, hashes) |
| `primec bind <header.h>` | Generate `[extern]` PrimeStruct FFI bindings from C or C++ (`--c++`) headers |
| `primevm <file.prime>` | Execute source or `.psir` modules with deterministic task scheduling and time-travel debugging |
| `primec-lsp` | Language Server Protocol server over stdio (diagnostics, symbols, hover, go-to-definition, formatting) |

---

## Quick Start

### Prerequisites

- Bash-compatible shell (macOS or Linux)
- CMake 3.20+
- A C++23 compiler (`clang++` or `g++`)
- Python 3 and `rg` (`ripgrep`)

### 1. Build the Toolchain

Build the release binaries (`build-release/primec`, `build-release/primevm`, `build-release/primec-lsp`) and run the test suite:

```bash
./scripts/compile.sh --release
```

*(Pass `--skip-tests` during local setup if you only want to build the binaries.)*

### 2. Compile and Run Your First Program

Create a small `hello.prime` file:

```prime
[int]
main() {
  print_line("Hello from PrimeStruct!")
  return(0)
}
```

Run it directly on the PrimeScript VM, or compile it to a standalone native executable:

```bash
# Run directly on the VM
./build-release/primevm hello.prime

# Compile to a native executable (default --emit=native)
./build-release/primec hello.prime -o hello
./hello

# Compile via the optimizing C++ backend
./build-release/primec --emit=optexe hello.prime -o hello_opt
./hello_opt
```

---

## Documentation

PrimeStruct documentation is organized into a **User Manual** for developers using the language and a **Specification & Internals** collection for language design and compiler contributors:

| Guide | Description |
| --- | --- |
| [**Documentation Hub**](docs/README.md) | Complete map of user guides, formal specifications, and architecture notes |
| [**1. Getting Started**](docs/manual/01-getting-started.md) | Building, running programs, `make.prime` build scripts, formatting, testing, and `primec-lsp` |
| [**2. Language Guide**](docs/manual/02-language-guide.md) | Practical tour of bindings, effects, structs, sum types, borrowing, `Result`, and generics |
| [**3. Language Reference**](docs/manual/03-language-reference.md) | Formal reference for the Envelope AST, language levels, type system, effects, and memory rules |
| [**4. Toolchain & CLI Manual**](docs/manual/04-toolchain-and-cli.md) | Complete manual for `primec`, `primevm`, `--test`, `--prove`, `--format`, `--lint=raise`, and outlines |
| [**5. Standard Library Reference**](docs/manual/05-standard-library.md) | User-facing catalog of `/std/*` modules (collections, text, math, I/O, net/HTTP, sync, FFI) |
| [**6. Embedding & Foreign Interop**](docs/manual/06-embedding-and-ffi.md) | Embedding PrimeStruct in C++/iOS hosts and calling C/C++ libraries via `/std/ffi` and `primec bind` |
| [**Language Specification Index**](docs/PrimeStruct.md) | Split normative specification (`docs/spec/*.md`) and design notes |
| [**Surface Coding Style**](docs/guides/CodeExamples.md) | Idiomatic surface syntax guidelines and stdlib style boundaries |
| [**Contributor Workflow**](AGENTS.md) | Build, testing, architecture guardrails, and contribution conventions |

---

## Project Status

PrimeStruct is under active development. The language surface, IR schema, and standard library are evolving rapidly, and source or binary backward compatibility is not guaranteed yet.

## License

Licensed under the [MIT License](LICENSE).
