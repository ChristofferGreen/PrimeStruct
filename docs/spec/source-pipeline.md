# Source Pipeline and Language Levels

> Part of the [PrimeStruct specification index](../PrimeStruct.md). Classification: **normative**.

### Source-processing pipeline
1. **Import resolver:** first pass walks the raw text and expands every `import<...>` source entry so the compiler
   always works on a single flattened source stream. The compile pipeline also records an expanded-source provenance
   ledger for that stream: primary input, imported files, stdlib auto-included files, and generated separator text get
   stable source-unit ids plus flattened and original source ranges. Diagnostic remapping still remains a later stage.
   With `--library <name>.psa`, an `import</root>` of a namespace root a library owns splices the interface text of the
   archive instead of a file, as a source unit of its own (`library`); see Compiling Against a Library in
   [integration-and-tooling.md](integration-and-tooling.md).
   A stdlib file that `import</std/...>` spliced is in the stream once: the later stdlib pass for a language import
   (`import /std/math/*`) does not append it again, so the two spellings of one module never collide as duplicate
   definitions; the file's own nested `import /std/...` lines are still followed.
   The walk skips strings and comments, except that a `/*` ending a slash path of an `import` statement
   (`import /std/text/*`, `import /a/*, /b/*`) is the wildcard and not a block comment, so an `import<...>` after such
   a line is expanded.
2. **Text transforms:** the flattened stream is tokenized once into tokens carrying exact source `Span`s
   (`unitId`, byte `start`/`end`, `expandedFrom`), grouped into a balanced `TokenTree` (`()`, `[]`, `{}` groups; `<`
   and `>` kept as leaf punctuation), and passed through ordered `TokenTree -> TokenTree` transforms (operator sugar
   via Pratt parsing, collection literals, implicit suffixes, project-specific macros, etc.). Text transforms apply to
   the entire envelope (transform list, templates, parameters, and body). Executions are treated as envelopes with an
   implicit empty body, so the same rule applies. Text transforms may append additional text transforms to the same
   node.
   Every transformed and copied token propagates its originating user source `Span`, line, and column directly into
   the parser (synthesized call tokens such as `plus(` inherit the expression-start position), so diagnostics of the
   parser, validator, and lowerer report exact user source lines and columns and cut snippets directly from the user
   source without a second pass. `--dump-stage=pre_ast` formats the transformed `TokenTree` back to canonical source
   text.
3. **AST builder:** once text transforms finish, the parser builds the canonical AST.
4. **Template & semantic resolver:** monomorphise templates, resolve namespaces, and apply semantic transforms (effects)
   so the tree is fully resolved and contains only concrete envelopes.
5. **IR lowering:** emit the shared SSA-style IR only after templates/semantics are resolved; the base-level tree
   contains no templates or `auto`, and every backend consumes an identical canonical form. With `--library`, a call of
   an `[imported(<library>)]` declaration lowers to an import function, and the code of each library is linked into the
   module right after lowering, before validation and optimization.

- **Import allowlist:** `primec --allow-import <prefix>[,<prefix>...]` restricts which stdlib modules user source may
  import. An explicit `import /std/...` in the primary file or in an imported project file whose path is not at or
  below a listed prefix is a diagnostic naming the import and the allowed prefixes. Prefixes match whole path
  components: `/std/file` allows `/std/file`, `/std/file/*` and `/std/file/x`, never `/std/filesystem`; a trailing
  `/*` on a prefix is optional. Imports that do not name a stdlib path (project files and project namespaces) are never
  restricted. `none` or an empty list allows no stdlib import. Imports written inside stdlib files are trusted and not
  checked, and there is no transitive analysis: only explicit imports of user source count. Without the flag nothing
  changes; `--collect-diagnostics` reports every violation. This is the import ceiling a build script runs under.
  ```
  import /std/net/*

  [return<i32>]
  main() {
    return(3i32)
  }
  ```
  `primevm net.prime --allow-import /std/math,/std/file` fails with `import /std/net/* is outside the allowed imports:
  /std/math,/std/file`; with `--allow-import /std/math,/std/net` it runs and exits 3.

Pipeline operating rules:
- Each stage halts on error and exposes `--dump-stage=<name>` so tooling/tests can capture the text/tree output just
  before failure.
- The current dump surface is `pre_ast`, `ast`, `ast-semantic`, `semantic-product`, `ir` (an AST rendering), and the
  lowered-module stages `ir-lowered` and `ir-optimized`. `semantic-product`
  is the lowering-facing inspection surface between `ast-semantic` and `ir`, so tooling can inspect resolved semantic
  facts without forcing users to infer them from the canonicalized AST or from lowered IR.
- `--collect-diagnostics` enables stable multi-error reporting for parse-stage failures, semantic build-map failures
  (duplicate-definition/import/invalid-transform/return-kind), semantic definition/execution pass failures across
  independent definitions/executions, and multiple intra-body call diagnostics inside a single definition/execution
  body (unresolved targets plus resolved-call argument-shape/type and flow/effect errors such as duplicate/unknown
  named arguments, count mismatches, inferable parameter type mismatches, and effect/capability subset failures).
  Other validation inside a single definition/execution body remains fail-fast.
- Text transforms are configured via `--text-transforms=<list>`. The default list enables `collections`, `operators`,
  `implicit-utf8` (auto-appends `utf8` to bare string literals), and `implicit-i32` (auto-appends `i32` to bare
  integer literals). Order matters: `collections` runs before `operators` so array/vector/SoA bracket aliases are
  normalized before generic operator rewriting.
- Semantic transforms are configured via `--semantic-transforms=<list>`.
- `--transform-list=<list>` is an auto-deducing shorthand that routes each transform name to its declared phase (text
  or semantic); ambiguous names are errors.
- Use `--no-text-transforms`, `--no-semantic-transforms`, or `--no-transforms` to disable transforms and require
  canonical syntax.
- `--ir-inline` enables a post-validation IR inlining optimization pass before VM/native/IR emission.
- `-O0`, `-O1`, `-O2`, `-O3` select an optimization level (the last flag wins). Without a flag `primevm`, `--emit=vm`, `--emit=native` and
  `--emit=optexe`/`optcpp` use `-O2`; dumps, debug sessions and traces (`--debug-json`, `--debug-dap`, `--debug-trace`,
  `--debug-replay`) and every other emit kind (serialized IR, wasm, GLSL, SPIR-V, C++, exe) use `-O0`. The optimizer runs on
  the validated IR in `prepareIrModule`, after the optional `--ir-inline` phase and before backend emission, and the
  module is re-validated afterwards; it is shared by every backend (VM, native, C++, wasm, serialized IR).
  - Passes run in a fixed order (the manifest, printed by `--opt-list`) and the whole sequence repeats until nothing
    changes, at most four rounds. Current passes: `cfg-simplify` (constant branches, constants pushed into a shared
    `&&`/`||` test jump straight to the outcome, jump threading, no-op jumps, unreachable code), `const-fold` (pure
    arithmetic, comparisons and conversions of constants, with the VM's exact semantics), `peephole` (dead push/pop
    pairs, `dup; store; pop`, `x+0`, `x*1`, `x/1`, double negation, and `cmp; push 0; ne` on a comparison result),
    and `dead-store` (stores to locals that are never read, for locals not reachable through memory), all enabled from
    `-O1`; and `local-sroa` (in a function whose every local address, copied through locals and moved by constant
    offsets, is only read or written through and names one aligned slot of its own frame on every path, those
    accesses become `LoadLocal`/`StoreLocal` and the addresses disappear, so the function's slots are no longer
    pinned; an address that reaches a call, a store as data, a comparison, a return or a slot outside the frame,
    or an access through an address built only from constants, leaves the whole function unchanged), `copy-prop` (loads of a copy read the original local, using a forward
    analysis over the CFG; skipped for functions that take local addresses) and `loop-rotate` (a loop whose header is two pure pushes, an integer comparison
    and the exit branch gets that test copied, inverted, onto its back edge, removing one jump per iteration; VM target
    only) and `if-convert` (a local stepped by a constant under an integer comparison becomes straight-line
    code that adds the comparison times the step; native target only), enabled from `-O2`. `-O3` currently selects the
    same passes as `-O2`.
  - `--opt-pass <name>` enables a pass regardless of level, `--no-opt-pass <name>` disables one (a disable wins), and
    unknown names are errors. A pass that does not support the target (control-flow rewriting is skipped for wasm and
    GLSL/SPIR-V; GLSL/SPIR-V run no passes) is skipped when selected by level and is an error when named explicitly.
  - `--opt-report` prints the selected passes and per-pass instruction counts on stderr (for `--emit=native`, followed
    by which functions were register-allocated and why any were not), `--opt-list` lists the
    manifest and exits, and `--opt-verify-each` re-validates the module and its operand-stack consistency after every
    pass that changed it. Optimization never changes observable behavior; `scripts/checks/differential_opt_check.py`
    compares `-O0` against optimized runs over the VM test corpus.
  - Debug sessions and traces should use `-O0`: removed instructions change instruction pointers and local contents.
  The plan, pass catalogue and roadmap are in `docs/architecture/OptimizingBackendsPlan.md`.
- `--dump-stage=ir-lowered` and `--dump-stage=ir-optimized` print the lowered IR module as text (`ir_module_v1`: string
  table, host imports, struct layouts, and one numbered instruction per line). `ir-lowered` is the module as lowering
  produced it; `ir-optimized` applies the selected `-O` level and passes first. Both work with `primec` and `primevm`.
  With `--emit=<kind>` the module is lowered, validated and optimized for that kind's target, so the listing is the IR
  that backend receives (target-only passes such as `if-convert` on native and `loop-rotate` on the VM included, and
  host calls accepted where the target takes them); without `--emit`, and in `primevm`, the listing is backend-neutral.
- `--dump-stage=inline-report` prints, for the module lowering produced (no optimization), one line per definition a
  call site reached: whether it is a real call or which rule keeps it inline, its call sites and the instructions its
  expansions add. It follows `--emit` like the other lowered-module stages and is described with the real-call rules in
  docs/spec/vm-design.md (Real calls).
- `--dump-definition <path>` (with `--dump-instance <n>` for a template) limits the `ast-semantic` and `ir-lowered` listings to
  one definition; see docs/spec/integration-and-tooling.md (Dump one definition).
- `--lint=raise` replaces the emit with a report of the constructs that a plainer spelling lowers identically (an implied
  literal suffix, an operator written as a call), each with its replacement; see docs/spec/integration-and-tooling.md
  (Raise lint).
- Release validation failures are tracked in `docs/roadmap/failing_tests.md`. Every
  release test run must record newly failing doctest cases there before new
  implementation work starts, and the TODO queue must prioritize fixing those
  failures ahead of fresh feature work.

### Language levels (0.Concrete → 3.Surface)
PrimeStruct is organized into four language levels. Each higher level desugars into the level below it.
- **0.Concrete:** fully explicit envelopes only (definitions may omit an empty parameter list; executions still require
  parentheses). Definition transforms use prefix placement only (`[transforms] name(...) { ... }`). No text transforms,
  no templates, no `auto`. Explicit `return<T>`, explicit literal suffixes, canonical calls (`if(cond, then(){...},
  else(){...})`, `loop/while/for` as calls).
- **1.Template:** canonical syntax plus explicit templates (`array<i32>`, `Pointer<T>`, `convert<T>(...)`). No `auto`.
- **2.Inference:** canonical syntax plus `auto`/omitted envelopes. Implicit template parameters are resolved per call
  site, then lowered to explicit templates.
- **3.Surface:** surface syntax and text transforms (operator sugar, collection literals, indexing sugar, `if(...) {}`
  blocks, and `name() [transforms] { ... }` definition sugar) that rewrite into canonical forms.

Procedural compile-time genericity extends this ladder without changing the
lowering contract: `<...>` is the compile-time argument channel, `(...)`
remains the runtime argument channel, and type-level work can be written as
ordinary left-to-right commands over named compile-time facts. For example, a
generic helper can bind `[type] ValueT { typeof<value> }`, define a local
`[struct] BoxT { ... }`, use `BoxT` as internal temporary storage, and return a
caller-known value such as `box.value`. Returning the local generated type
itself is rejected because the caller has no stable source name for that type.
These forms canonicalize before IR lowering so backends see only concrete
definitions, calls, and types.

### Compilation model (v1)
- **Whole-program by default:** `import` expansion produces a single compilation unit, and semantic resolution runs over
  that full unit; implicit-template inference may use call sites anywhere in the expanded source. The v1 toolchain
  prioritises fast full rebuilds over incremental compilation.
- **Envelope stream boundary:** high-level features are lowered into the canonical envelope form, and backends consume
  this stable envelope stream. Emission can stream envelopes directly into IR/bytecode or native codegen without
  reintroducing surface syntax.
- **Deterministic emission:** canonicalization happens once, before backend selection, so all emitters see the same
  fully-resolved envelopes and produce consistent results.
- **Backend boundary policy:** all codegen modes consume canonical IR via
  `IrBackend`, including production aliases (`cpp`, `exe`, `glsl`, `spirv`)
  that resolve to canonical IR backend kinds before dispatch.
- **Semantic ownership boundary policy:** graph-backed inference facts, validator-local scratch state, and the published
  semantic product follow an explicit ownership split; benchmark-only legacy
  shadow comparisons must stay isolated from production
  lowering/publication paths.
