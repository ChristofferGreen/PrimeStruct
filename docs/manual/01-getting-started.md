# 1. Getting Started

[Documentation Hub](../README.md) · **Next:** [2. Language Guide →](02-language-guide.md)

---

This chapter walks through building the PrimeStruct toolchain from source, compiling and running your first program across multiple targets, formatting and testing code, setting up editor tooling, and organizing a project with `primec build`.

## 1.1 System Prerequisites

PrimeStruct builds on macOS (arm64 / x86_64) and Linux (x86_64 / arm64) with standard C++23 build tools:

- **Shell:** Bash-compatible environment (`bash` or `zsh`)
- **CMake:** 3.20 or newer
- **C++ Compiler:** C++23-capable `clang++` or `g++`
- **Python:** Python 3.9+ (for build checks and helper utilities)
- **ripgrep:** `rg` on `PATH`
- **Optional tools:**
  - `z3` or `cvc5` on `PATH` for `primec --prove` formal verification
  - `libclang` development libraries if building `primec-bindgen` (`primec bind`)
  - `wasmtime` or Node.js for running `--emit=wasm` outputs locally

## 1.2 Building the Toolchain

From the repository root, build the release toolchain and run the test suite:

```bash
./scripts/compile.sh --release
```

If you only want to build the binaries without running the full CTest gate:

```bash
./scripts/compile.sh --release --skip-tests
```

Release artifacts are placed in `build-release/`:

| Binary / Library | Description |
| --- | --- |
| `build-release/primec` | The PrimeStruct compiler, build runner, formatter, linter, test runner, and prover |
| `build-release/primevm` | The standalone PrimeScript virtual machine, deterministic scheduler, and DAP debugger |
| `build-release/primec-lsp` | Stdio Language Server Protocol server for editors and IDEs |
| `build-release/primec-bindgen` | C/C++ header binding generator invoked by `primec bind` (built when `libclang` is present) |

To install the toolchain and C++ embedding libraries (`PrimeStruct::embed` and `PrimeStruct::embed_runtime`) to a prefix such as `/opt/primestruct`:

```bash
cmake --install build-release --prefix /opt/primestruct
export PATH="/opt/primestruct/bin:$PATH"
```

*(If running straight from `build-release/` without installing, substitute `./build-release/primec` and `./build-release/primevm` in the commands below.)*

## 1.3 Your First Program

Create a new directory for a scratch project and write `main.prime`:

```prime
[int effects(none)]
fibonacci([int] n) {
  if(n < 2) {
    return(n)
  }
  [mut] prev{0}
  [mut] curr{1}
  for([int mut] i{2}; i <= n; ++i) {
    next{prev + curr}
    prev = curr
    curr = next
  }
  return(curr)
}

[int]
main() {
  print_line("fib(10) =")
  print_line(fibonacci(10))
  return(0)
}
```

Notice three idiomatic PrimeStruct details right away:
1. `[int effects(none)]` declares that `fibonacci` returns `int` and performs **zero side effects** (checked by the compiler).
2. `[mut] prev{0}` introduces a mutable local binding whose `int` type is inferred from `0`; `next{prev + curr}` introduces an immutable inferred local binding.
3. `main` omits `effects(...)`, so it receives the default effect set (`io_out`), allowing `print_line(...)` while still forbidding hidden heap allocation, filesystem access, or network I/O.

## 1.4 Running and Compiling Across Backends

You can run `main.prime` immediately on the VM or compile it to several targets from the exact same source:

```bash
# 1. Execute directly on the PrimeScript VM
primevm main.prime

# 2. Compile directly to a standalone native binary (--emit=native is the default)
primec main.prime -o fib
./fib

# 3. Compile through the optimizing C++ backend (host clang++ -O2)
primec --emit=optexe main.prime -o fib_opt
./fib_opt

# 4. Compile to a WASI WebAssembly module
primec --emit=wasm --wasm-profile wasi main.prime -o fib.wasm
```

By default, `primec` looks for `/main` as the program entry point. You can select another entry definition with `--entry /custom_main` and forward runtime arguments after `--`:

```bash
primevm main.prime -- arg1 arg2
```

## 1.5 Formatting and Surface Linting

PrimeStruct includes a deterministic formatter and a semantic "raise" linter:

```bash
# Format in place (verifies canonical AST hash equivalence before writing)
primec --format --write main.prime

# Check formatting in CI without modifying files
primec --lint=format main.prime

# Check for verbose/canonical constructs that have a cleaner surface spelling
primec --lint=raise main.prime
```

> [!NOTE]
> `primec --format` is token-preserving and re-compiles the formatted output in memory to verify that every definition's canonical AST hash is unchanged before touching disk. Note that `--format` currently refuses files containing `//` or `/* */` comments in favor of structured `summary("...")` metadata on definitions.

## 1.6 Writing Tests and Proofs

Add a unit test and a parameterized property test directly alongside your code (or in a test module). `[test]` definitions are stripped from normal builds and executed only by `primec --test`:

```prime
import /std/test/*

[int pure prove require(n >= 0)]
double_non_negative([int] n) {
  return(n + n)
}

[test void]
double_zero_is_zero() {
  check(double_non_negative(0) == 0)
}

[test require(n >= 0 && n <= 1000) effects(none)]
double_is_monotonic([int] n) {
  check(double_non_negative(n + 1) > double_non_negative(n))
}

[int]
main() {
  return(0)
}
```

Run the tests (unit tests plus 100 deterministic generated trials per parameterized property test):

```bash
primec --test main.prime
```

If Z3 or cvc5 is installed on `PATH`, prove `[pure prove]` contracts formally across all inputs:

```bash
primec --prove main.prime
```

## 1.7 Declarative Builds with `primec build`

Multi-file projects use a `make.prime` script evaluated in a deterministic sandbox (`--profile build`, which forbids arbitrary network, process, or file-write effects during graph construction):

```prime
import /std/build/*

[Graph effects(heap_alloc)]
build([Build mut] b) {
  [Compiler mut] cc{b.compiler()}
  cc.emit("optexe")
  cc.optimize(2)

  [Compiler mut] lib{b.compiler()}
  lib.emit("lib")

  b.library("core", lib, "src/core.prime")
  b.executable("app", cc, "src/main.prime")
  b.link("app", "core")
  return(b.graph())
}
```

Inspect or execute the build graph from the project root:

```bash
primec build --dry-run
primec build
```

## 1.8 Editor Setup (`primec-lsp`)

`primec-lsp` implements the Language Server Protocol over standard input/output (`stdio`). Point any LSP-capable editor (VS Code, Neovim, Helix, Zed, Emacs) at the `primec-lsp` executable for `.prime` files to enable:

- Live parse and semantic diagnostics (`textDocument/publishDiagnostics`)
- File outline and symbol tree (`textDocument/documentSymbol`)
- Hover signatures, summaries, and inferred types (`textDocument/hover`)
- Go to definition (`textDocument/definition`)
- Canonical document formatting (`textDocument/formatting`)

Example Neovim (`lspconfig` / `vim.lsp.start`) or Helix (`languages.toml`) command configuration:

```toml
[language-server.primec-lsp]
command = "primec-lsp"

[[language]]
name = "primestruct"
scope = "source.prime"
file-types = ["prime"]
language-servers = ["primec-lsp"]
auto-format = false
```

---

[Documentation Hub](../README.md) · **Next:** [2. Language Guide →](02-language-guide.md)
