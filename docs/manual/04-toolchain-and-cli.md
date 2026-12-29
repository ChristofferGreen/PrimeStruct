# 4. Toolchain & CLI Manual

[← 3. Language Reference](03-language-reference.md) · [Documentation Hub](../README.md) · **Next:** [5. Standard Library Reference →](05-standard-library.md)

---

The PrimeStruct toolchain consists of four binaries built from the same front end and runtime core:

- **`primec`** — Compiler, build runner, test runner, SMT verifier, canonical formatter, linter, and module/outline inspector.
- **`primevm`** — Standalone PrimeScript virtual machine with deterministic and multithreaded task scheduling, sync record/replay, time-travel trace replay, and a Debug Adapter Protocol (`--debug-dap`) server.
- **`primec-lsp`** — Stdio Language Server Protocol server.
- **`primec-bindgen`** — C and C++ header binding generator (invoked via `primec bind`).

---

## 4.1 `primec` Compilation Targets (`--emit`)

```bash
primec [options] <input.prime> [-o <output>] [-- <program args...>]
```

| `--emit=<kind>` | Output Description |
| --- | --- |
| `native` *(default)* | Direct native machine-code executable (runs IR optimizer at `-O2` by default) |
| `optexe` / `optcpp` | Structured optimizing C++ executable (`optexe`) or C++ source (`optcpp`); preserves `layout(c)` struct offsets, full stdlib `String` support, and passes `-O<n>` through to host `clang++` (default `-O2`) |
| `exe` / `cpp` | Baseline C++ executable (`exe`) or C++ source (`cpp`) |
| `vm` | Compile and immediately run on the in-process PrimeScript VM (`-O2` by default) |
| `ir` | Serialized PrimeStruct IR module (`.psir`), directly loadable by `primevm` |
| `wasm` | WebAssembly binary module; pair with `--wasm-profile wasi` (default, WASI CLI with stderr diagnostics and exit code `3` traps) or `--wasm-profile browser` (zero-import standalone browser module) |
| `spirv` / `glsl` | GPU compute/shader lowering from the shared typed IR |
| `lib` | Deterministic, SHA-256 verified PrimeStruct library archive (`.psa`); add `--with-sources` to bundle `.prime` source files |
| `interface` / `symbols` | Print a module's public canonical PrimeStruct interface or SHA-256 JSON symbol table to stdout (requires no `/main` entry point) |
| `outline` | Print a deterministic JSON structural outline of the program (definitions, signatures, summaries, declared vs. inferred effects, purity, call graph, and `canonical-ast-1` hashes) |

### Common Compilation Flags

- `-o <path>` / `--out-dir <dir>` — Output file path or target directory.
- `--entry /path` — Entry definition path (defaults to `/main`).
- `-I <dir>` / `--import-path <dir>` — Add an import search directory.
- `--library <name.psa>` — Link against a `.psa` library archive (repeatable).
- `--link-arg <arg>` — Pass native host C/C++ sources, object files, `-L`/`-l` flags, or `.dylib`/`.so` libraries when linking `optexe`/`exe`, loading dynamic host symbols in `native`, or running FFI code on `vm`/`primevm`.
- `--emit-deps <file>` / `--emit-uses <file>` — Write sorted lists of read source files or resolved library symbols for build-system dependency tracking.

---

## 4.2 Optimization & Pipeline Introspection

- **`-O0` | `-O1` | `-O2` | `-O3`:** Controls the shared IR optimizer (defaults to `-O2` for executables and VM runs, `-O0` for dumps and debug sessions).
- **`--opt-list`:** List all registered IR optimization passes and exit.
- **`--opt-pass <name>` / `--no-opt-pass <name>`:** Selectively enable or disable individual IR passes.
- **`--opt-report` / `--opt-verify-each`:** Print per-pass transformation summaries on `stderr` or re-run the IR verifier after every pass.
- **`--ir-inline`:** Enable eligible call inlining during IR lowering.
- **`--dump-stage <stage>`:** Inspect intermediate representations and exit. Supported stages:
  `pre_ast`, `ast`, `ast-semantic`, `semantic-product`, `hir`, `type-graph`, `ir`, `ir-lowered`, `ir-optimized`, `inline-report`.
  Pair with `--dump-definition /path` (and `--dump-instance <n>`) to narrow dumps to a single function or template specialization.

---

## 4.3 Run Profiles and Capability Sandboxing

`primec` and `primevm` support explicit capability ceilings over effects and stdlib imports:

- **`--default-effects <list>`:** Override the default effect set granted to definitions without `[effects(...)]`.
- **`--allow-effects <list>`:** Reject any user definition that declares or infers an effect outside `<list>`.
- **`--allow-import <prefixes>`:** Reject any user `import` outside the comma-separated stdlib prefix allowlist.
- **`--profile <program|build>`:** Preset execution profiles (explicit CLI flags always override profile defaults):

| Setting | `--profile program` *(default)* | `--profile build` |
| --- | --- | --- |
| Default effects | `io_out` | *(none)* |
| `--allow-effects` | *(unrestricted)* | `file_read,heap_alloc,build_run` |
| `--allow-import` | *(unrestricted)* | `/std/build,/std/path,/std/file,/std/collections,/std/dir,/std/glob,/std/text` |
| VM schedule | Eager | Deterministic seed `0` |

---

## 4.4 Declarative Build System (`primec build`)

```bash
primec build [--dry-run] [dir]
```

`primec build` evaluates `<dir>/make.prime` under `--profile build` to construct a deterministic `/std/build/Graph` and executes out-of-date compile/link steps using content-addressed dependency hashes.

```prime
import /std/build/*

[Graph effects(heap_alloc)]
build([Build mut] b) {
  [Compiler mut] cc{b.compiler()}
  cc.emit("optexe")
  cc.optimize(2)

  [Compiler mut] lib{b.compiler()}
  lib.emit("lib")

  b.library("math_ext", lib, "src/math_ext.prime")
  b.executable("sim", cc, "src/main.prime")
  b.link("sim", "math_ext")
  return(b.graph())
}
```

Pass `--dry-run` to validate and print the exported build graph without running build actions.

---

## 4.5 Unit, Property, and Coverage Testing (`primec --test`)

```bash
primec --test [--test-seed <n>] [--test-trials <n>] [--emit-coverage [-o cov.json]] <file.prime>
```

- **Unit tests (`[test]` with 0 parameters):** Run on the VM in sorted symbol-path order. A test passes if it returns normally (or returns `0` from an `[int]` test) and fails if a `require(...)`, `ensure(...)`, `check(...)`, or runtime guard traps.
- **Property tests (`[test]` with parameters):** Automatically receive deterministic generated values (edge cases like `0`, `1`, `-1`, type extrema, plus small magnitudes) across `--test-trials <n>` runs (default `100`, seeded by `--test-seed <n>`, default `1`). Supported generator types: fixed-width integers, `bool`, `[enum]`, structs of supported fields, `vector<T>`, and `array<T>`.
  - Attach `require(...)` preconditions on the `[test]` definition to constrain generated ranges.
  - Assert postconditions with `check(cond)` from `import /std/test/*` (supports `forall(i in lo..hi) { ... }`, `exists(...)`, and `->`).
  - On failure, `primec --test` automatically **shrinks** the failing input (up to 4,000 greedy shrink steps) and prints the minimal counterexample.
- **Instruction coverage (`--emit-coverage`):** Outputs a deterministic `coverageVersion: 1` JSON document mapping every non-generic user function to `reached`, `total`, `hits`, and calling `tests`. Merge coverage directly into a program outline via:
  ```bash
  primec --test --emit-coverage -o coverage.json app.prime
  primec --emit=outline --coverage coverage.json app.prime
  ```

---

## 4.6 Formal Verification (`primec --prove`)

```bash
primec --prove [--prove-strict] [--prove-no-cache] [--prove-rlimit <n>] [--prove-solver <z3|cvc5|path>] <file.prime>
primec --prove --emit-smt <file.prime>
```

`primec --prove` translates every `[pure prove]` function in the program's user files into deterministic SMT-LIB2 verification conditions (bit-vector exact wrapping integers, arrays/vectors with bounds obligations, non-zero divisor obligations, loop invariants, ranking `decreases` terms, and vacuity checks):

- **Deterministic step budget:** Uses solver `(set-option :rlimit <n>)` (default `10000000` steps) rather than wall-clock timeouts, ensuring proof verdicts never flake under machine load.
- **Vacuity detection:** Automatically checks that `require(...)` clauses are jointly satisfiable (`vacuity-require`, error on contradiction) and that `ensure(...)` clauses are non-tautological (`vacuity-ensure`, warning).
- **Content-addressed proof cache:** Caches solver verdicts in `.ps/proof-cache/` keyed by canonical SMT script SHA-256, solver version, and `rlimit`. Editing a helper's body without changing its `require`/`ensure` contract preserves cache hits for all callers.
- **Strict CI mode (`--prove-strict`):** Rejects any proof relying on `assume(...)` or bounded loop unrolling `[prove(bounded(N))]`.
- **VM counterexample confirmation (`--prove --emit-diagnostics`):** When an obligation fails, `primec` extracts the SMT solver's counterexample model, replays those concrete inputs on the deterministic VM, and classifies the diagnosis into `counterexample_confirmed`, `invariant_too_weak`, `callee_contract_insufficient`, or `solver_timeout`.

---

## 4.7 Canonical Formatting, Linting, and JSON Diagnostics

```bash
# Canonical formatting
primec --format app.prime
primec --format --write app.prime
primec --lint=format app.prime

# Semantic surface-style raise linter
primec --lint=raise app.prime
primec --emit=outline --lint=raise app.prime
```

`primec --lint=raise` detects verbose or bottom-level canonical constructs (`PSL0001` literal suffixes, `PSL0002` operator helper calls, `PSL0003` `at(v, i)` indexing, `PSL0004` closure-style control calls, `PSL0006` redundant local binding types, `PSL0007` redundant call template arguments, `PSL0008` free calls eligible for method sugar). Every candidate fix is re-compiled in memory and reported **only** when proven to yield the exact same validated canonical program.

Add `--emit-diagnostics` (and `--collect-diagnostics`) to any `primec` command to emit structured JSON diagnostics with 1-based byte spans and machine-applicable `fixes` arrays on `stderr`.

---

## 4.8 Library Archives (`.psa`)

Compile a reusable module (no `main` required) into a single deterministic archive containing its public canonical interface, SHA-256 symbol hashes, unoptimized VM-ABI IR, and optional transitive foreign link flags:

```bash
# Build archive
primec --emit=lib math_utils.prime -o math_utils.psa

# Inspect public interface or symbol hashes
primec --emit=interface math_utils.prime
primec --emit=symbols math_utils.prime

# Compile and run a consumer against the archive
primec --library math_utils.psa app.prime -o app
```

---

## 4.9 `primevm` Scheduling, Replay, and Debugging

```bash
primevm [options] <input.prime|module.psir> [--link <extra.psir>] [-- <args...>]
```

- **Task scheduling & concurrency testing:**
  - `--vm-schedule-seed <n>` — Run concurrent VM tasks on a single thread under deterministic seeded interleaving `n`.
  - `--vm-threads` — Run each spawned VM task on its own OS thread (`--vm-repeat <n>` compiles once and runs `n` times for stress testing).
  - `--vm-record-sync <path>` / `--vm-replay-sync <path>` — Record synchronization event order under `--vm-threads` and replay that exact interleaving deterministically.
- **Time-travel tracing & Debug Adapter Protocol (DAP):**
  - `--debug-trace <path>` — Record deterministic NDJSON execution trace with state checkpoints.
  - `--debug-replay <trace> [--debug-replay-sequence <n>]` — Restore and inspect any historical execution sequence point.
  - `--debug-dap` — Start a stdio JSON-RPC Debug Adapter Protocol server supporting source and instruction breakpoints, stepping, stack traces, per-frame local variable inspection, and `primestruct/snapshot`.

---

## 4.10 `primec bind` and `primec-lsp`

- **`primec bind <header.h> [options]`:** Generates deterministic `[public namespace extern(...)]` FFI bindings using `primec-bindgen` (`-o <file>`, `--namespace <name>`, `--lib <name>`, `--prefix-strip <p>`, `--handle Type:destroy_fn`, `--pure <fn>`, `--effects fn:e1,e2`, `--c++`, `--instantiate ns::fn<T>`, `-I <dir>`, `-D <macro>`). See [Chapter 6: Embedding & Foreign Interop](06-embedding-and-ffi.md).
- **`primec-lsp`:** Runs over stdio (`initialize`, `textDocument/didOpen`, `didChange`, `didClose`, `documentSymbol`, `definition`, `hover`, `formatting`, `shutdown`, `exit`).

---

[← 3. Language Reference](03-language-reference.md) · [Documentation Hub](../README.md) · **Next:** [5. Standard Library Reference →](05-standard-library.md)
