# PrimeStruct Documentation

Welcome to the PrimeStruct documentation hub. Documentation is separated into three tracks depending on whether you are **writing PrimeStruct code**, **looking up formal language specifications**, or **contributing to the compiler and runtime**.

---

## Part I — User Manual

The **User Manual** (`docs/manual/`) is the standard entry point for learning PrimeStruct, using the toolchain, exploring the standard library, and integrating with C/C++.

| Chapter | Topics Covered |
| --- | --- |
| [**1. Getting Started**](manual/01-getting-started.md) | System prerequisites, building the toolchain, compiling and running programs across backends, `make.prime` build scripts, canonical formatting, unit/property tests, and `primec-lsp` editor setup |
| [**2. Language Guide**](manual/02-language-guide.md) | Idiomatic tour of surface PrimeStruct: bindings, mutability, functions, labeled arguments, explicit effects, control flow, structs, methods, lifecycle hooks, `[enum]` and `[sum]` types, ownership & `Reference<T>` borrowing, `Result<T, E>` error handling, generics, modules, and contracts |
| [**3. Language Reference**](manual/03-language-reference.md) | Formal reference manual: lexical structure, the canonical **Envelope** AST, the 4 Language Levels (`0.Concrete`–`3.Surface`), surface-to-canonical desugaring rules, type system & ownership tiers, operators & wrapping arithmetic, effect & purity lattice, memory & capabilities, and proof constructs |
| [**4. Toolchain & CLI Manual**](manual/04-toolchain-and-cli.md) | Complete CLI guide for `primec` (backends, `-O0`..`-O3` optimizer, run profiles & sandboxing, `primec build`, `--test` & `--emit-coverage`, `--prove` SMT verification, `--format`, `--lint=raise`, `.psa` library archives, JSON outlines, `--dump-stage`), `primevm` (task scheduling, sync replay, DAP debugging), `primec bind`, and `primec-lsp` |
| [**5. Standard Library Reference**](manual/05-standard-library.md) | User-facing catalog of core builtins and `/std/*` modules: collections (`array`, `vector`, `map`, `soa`, `Slice`, `tuple`), `Maybe` & `Result`, text & Unicode (`string`, `String`, `StringView`), math & linear algebra (`Vec*`, `Mat*`, `Quat`, `Color*`), filesystem & OS, JSON/net/HTTP, `/std/sync`, `/std/test`, `/std/build`, and `/std/ffi` |
| [**6. Embedding & Foreign Interop**](manual/06-embedding-and-ffi.md) | Two-way native integration: embedding PrimeStruct into C++ desktop, server, and iOS hosts (`PrimeStruct::embed` and `PrimeStruct::embed_runtime`), and calling C/C++ libraries from PrimeStruct via `/std/ffi`, `layout(c)`, `[extern]`, and `primec bind` |
| [**Generated API Reference**](api/README.md) | Compiler-backed reference for public `/std/*` modules (effects, purity badges, contracts, struct fields, enum/sum variants) and the public `primec::embed` C++ API, regenerated via `scripts/codegen/generate_api_docs.py` (`docs/Doxyfile` for C++ Doxygen HTML) |

---

## Part II — Formal Specification

The split normative specification defines exact compiler, type-system, and runtime contracts:

- [**Specification Index (`docs/PrimeStruct.md`)**](PrimeStruct.md) — Master index classifying all 22 specification documents in [`docs/spec/`](spec/) (`normative`, `normative (draft)`, `design direction`, `implementation note`, `roadmap / history`).
- [**Syntax Specification (`docs/guides/PrimeStruct_SyntaxSpec.md`)**](guides/PrimeStruct_SyntaxSpec.md) — Detailed surface grammar, compile-time argument channel, transform phases, and entry-point rules.
- [**Surface Code Style (`docs/guides/CodeExamples.md`)**](guides/CodeExamples.md) — Canonical style guide for readable user-facing PrimeStruct code and standard-library surface boundaries.

---

## Part III — Compiler Architecture & Contributing

For contributors working on the `primec` compiler front end, semantic validator, IR optimizer, backends, or `primevm`:

- [**Contributor Workflow (`../../AGENTS.md`)**](../AGENTS.md) — Build and release-gate workflow, C++23 naming conventions, include-layer architecture rules, and test registration contracts.
- [**C++ Embedding Reference (`docs/guides/Embedding.md`)**](guides/Embedding.md) — Low-level API notes for `ScriptEngine`, `Script`, and bytecode serialization.
- [**Coding Guidelines (`docs/guides/Coding_Guidelines.md`)**](guides/Coding_Guidelines.md) — API conventions across math, collections, and hybrid runtime modules.
- [**Architecture Design Notes (`docs/architecture/`)**](architecture/) — Deep-dive design documents covering memory capabilities, safe array extents/views, typed SSA IR, optimizing backends, FFI, modules/libraries, formal verification, and multithreading.
- [**Roadmap & Work Queue (`docs/roadmap/`)**](roadmap/) — Active open work (`todo.md`), historical archives, and conformance inventories.
