# Transforms and Surface Syntax

> Part of the [PrimeStruct specification index](../PrimeStruct.md). Classification: **normative (draft)**.

### Transform phases (draft)
- **Two phases:** text transforms operate on raw tokens before AST construction; semantic transforms operate on the
  parsed AST node.
- **Explicit grouping:** use `text(...)` and `semantic(...)` inside the transform list to force phase placement.
  - Example:
    ```
    [text(operators, collections, implicit-utf8) semantic(return<i32>, effects(io_out))]
    main([i32] a, [i32] b) {
      return(a + b)
    }
    ```
- **Auto-deduce by name:** transforms listed without `text(...)` or `semantic(...)` are assigned to their declared phase
  automatically. If a name exists in both registries, the compiler emits an ambiguity error.
- **Ordering:** the compiler scans transforms left-to-right, appending each to its phase list while preserving relative
  order within the text and semantic phases.
- **Scope:** a text transform may rewrite any token inside the enclosing definition/execution envelope (transform list,
  templates, parameters, and body). Nested definitions/lambdas receive their own transform lists.
- **Self-expansion:** text transforms may append additional text transforms to the same node; appended transforms run
  after the current transform.
- **Applicability limits (v1):**
  - **Definitions/executions only:** `return<T>`, `effects(...)`, `capabilities(...)`, `text(...)`, `semantic(...)`,
    `single_type_to_return`.
  - **Executions only:** `spawn` is reserved for the first task surface and must prefix call syntax as
    `[spawn] f(...)`.
  - **Definitions only:** `compute`, `workgroup_size(x, y, z)`, `unsafe`, `ast`.
  - **Struct/tag only (definitions):** `struct`, `pod`, `handle`, `gpu_lane`, `align_bytes(n)`, `align_kbytes(n)`,
    `sendable` (asserts that a struct holding a `Pointer` may cross to a task; outside `/std/` it needs `unsafe` on
    the same definition, `[unsafe sendable struct]`; `docs/spec/language-core.md`, Sendable spawn arguments).
  - **Functions and methods only:** `pure` (asserts the purity level `pure`, below); `test` (marks a test, below); `prove`
    (proof mode, needs `pure`; also valid on a namespace, which hands it to its functions).
  - **Loops only (`for`, `while`):** `invariant(...)` and `decreases(...)`, written between the loop header and its body.
  - **Bindings, parameters and struct fields only:** `ghost` (a proof-only value that is erased before codegen). All four are proof
    constructs: `docs/spec/host-and-core-library.md`, Proof constructs.
  - **Definitions/bindings:** access/visibility markers (`public`, `private`). `static` is valid on bindings and struct
    helpers (disables implicit `this` on helpers).
  - **Reserved/rejected in v1:** `stack`, `heap`, `buffer` placement transforms (diagnostic).
  - Any transform outside its allowed scope is a compile-time error with a diagnostic naming the enclosing path.
- **User-authored AST hooks (narrow executable v1):** declare metadata-only hooks with
  `[ast return<void>] hook_name() { ... }`, or executable definition rewrites with
  `[ast return<FunctionAst>] hook_name([FunctionAst] fn) { return(replace_body_with_return_i32(fn, 7i32)) }`.
  Imported hooks must also be `public`; private hooks remain visible only to local definitions in the same expanded
  source. A definition attaches the hook by spelling `[hook_name return<T>]` or `semantic(hook_name)` in its transform
  list. Resolution records the hook's full path on the transform metadata, rejects ambiguous imports, rejects private
  imported hooks, and rejects `text(hook_name)` because AST hooks are semantic-phase metadata. Executable v1 hooks are
  compile-time only: the semantic pipeline evaluates the single supported `FunctionAst` result helper through the
  syntax-owned `ct-eval ast-transform adapter`, rewrites the touched definition body before downstream
  validation/lowering, and removes hook definitions from the runtime program. The adapter maps only
  `replace_body_with_return_i32(fn, value)` to `/ct_eval/replace_body_with_return_i32` and emits deterministic
  diagnostics for unknown helper targets or contradictory helper inputs. The checked-in example module and consumer live
  under `examples/4.Transforms/`.

### Example function syntax
```
import /std/math/*
namespace demo {
  [return<void> effects(io_out)]
  hello_values() {
    [string] message{"Hello PrimeStruct"utf8}
    [i32] iterations{3i32}
    [f32 mut] exposure{1.25f32}
    [float3] tone_curve{float3(0.8f32, 0.9f32, 1.1f32)}

    print_line(message)
    assign(exposure, clamp(exposure, 0.0f32, 2.0f32))
    loop(iterations) {
      apply_curve(tone_curve, exposure)
    }
  }
}
```
Statements are separated by whitespace (including newlines). Commas and semicolons are ignored separators with no
meaning (a comma between digits separates two arguments; the digit separator is `_`). PrimeStruct does not distinguish between
statements and envelopes—any envelope can stand alone as a statement, and unused values are discarded (for example,
`helper()` or `1i32` can appear as standalone statements).
When an expression is immediately followed by a binding transform list (`[...] name{...}`), the parser treats the
binding as a new statement rather than indexing sugar on the previous expression; use `at(value, index)` /
`value.at(index)`
or a semicolon if you intended to index.

### Slash paths & textual operator transforms
- Slash-prefixed identifiers (`/pkg/module/thing`) are valid anywhere the Envelope expects a name; `namespace foo { ...
  }` is shorthand for prepending `/foo` to enclosed names, and namespaces may be reopened freely.
- **`namespace` transform:** `[namespace] foo { ... }` is a definition that holds only definitions, so its transform
  list can carry other transforms. It takes no parameters, template list or `return`, is not callable and not a type,
  lowers to nothing, and blocks at one path fold into one namespace. See `docs/guides/PrimeStruct_SyntaxSpec.md` section 3.3.
- **`pure` transform:** `[pure]` asserts that a function or method has the purity level `pure` (docs/spec/integration-and-tooling.md,
  Program Outline, Purity): it demands no effect, allocates nothing, writes nothing global and writes through none of its
  parameters, and everything it calls has the same level. It takes no arguments, appears once, and is an error on a
  namespace unless the namespace also carries `prove` (`[namespace pure prove]` puts both on its functions; a named
  diagnostic otherwise), a struct, an enum or a sum. `[pure]` implies
  `effects(none)`, so a body that prints, allocates or calls a definition that does is rejected by the effect check at
  that call; `[pure effects(io_out)]` is an error (`pure conflicts with effects(io_out) on /f`), `[pure effects(none)]`
  is accepted. What the effect check does not see is a write through a parameter: an assignment, increment, decrement or
  collection mutator on a `mut`, `Reference` or `Pointer` parameter (or on the `this` of a `[mut]` method), or a call that
  hands one to a parameter the callee writes through. It is rejected by the `purity-assertions` pass of the semantic
  validation manifest, which runs after the validator and reads the same level as the program outline and the purity lens
  (`pure definition /f writes through the parameter `value``, at the write). A write to a local, and a call that hands a
  local to a writer, are pure. `--dump-stage semantic-product` prints `pure` on the definition, the outline has
  `"pure": true`, and the transform lowers to nothing: the IR is that of the plain definition.
- **`test` transform:** `[test]` marks a non-generic function as a test that `primec --test` runs on the VM
  (docs/spec/integration-and-tooling.md, Tests). It takes no arguments and may appear once; a template argument, a
  namespace, a struct or a sum is a named diagnostic (`test definition cannot be generic: /f`). A test without parameters
  is run once. A test with parameters is a property: `primec --test` runs it on generated inputs, and a `require(...)` on
  it states which inputs it takes (docs/spec/integration-and-tooling.md, Property tests). A body of only bindings reads
  as a struct, so a test names its return type (`[test void]`). Nothing calls a test, so a normal compile, dump or run
  lowers nothing of it; `--dump-stage semantic-product` prints `test` on the definition and the outline has
  `"test": true` (only on a test).
- **`summary` transform:** `[summary("One line of text.")]` carries a text for tools and has no effect on generated
  code. It takes exactly one string literal (`--dump-stage semantic-product` publishes it as `summary="..."` on the
  definition), appears at most once per transform list, and is valid on every definition (functions, structs, enums
  and `[namespace]` definitions); on a field, parameter, binding or execution it is an error. Blocks of one namespace
  fold into one list, so two summaries across blocks are a duplicate. Diagnostics name both positions:
  `duplicate summary transform on /ui (first at 1:12, again at 5:12)`. A summary is a claim, not a checked fact.

  ```
  [namespace summary("Text buffers and cursors.")]
  model {
    [summary("The answer.") return<i32>] answer() { return(42i32) }
    [summary("A point on the grid.") struct] Point() { [i32] x{1i32} }
  }

  [return<int>]
  main() { return(/model/answer()) }
  ```
- Text transforms run before the AST exists. Operator transforms scan the raw character stream and rewrite when they see
  a left operand and right operand, allowing optional whitespace around the operator token. Slash paths remain intact
  when `/` begins a path segment with no left operand (start of line or immediately after whitespace/delimiters). Binary
  operators respect the precedence and associativity of C++, from tightest to loosest: `*` `/`, then `+` `-`, the
  shifts `<<` `>>`, the ordering comparisons `<` `>` `<=` `>=`, the equality comparisons `==` `!=`, then `&`, `^`, `|`,
  `&&`, `||`, and assignment (`=`), which is lowest and right-associative; every other binary operator is
  left-associative. As in C++, `&`, `^` and `|` bind looser than `==`, so a mask test needs its parentheses:
  `(flags & 4) != 0`.
  Operators follow the same operand-based rule (`a > b` → `greater_than(a, b)`, `a < b` → `less_than(a, b)`, `a >= b` →
  `greater_equal(a, b)`, `a <= b` → `less_equal(a, b)`, `a == b` → `equal(a, b)`, `a != b` → `not_equal(a, b)`, `a && b`
  → `and(a, b)`, `a || b` → `or(a, b)`, `a & b` → `bit_and(a, b)`, `a | b` → `bit_or(a, b)`, `a ^ b` → `bit_xor(a, b)`,
  `a << b` → `shl(a, b)`, `a >> b` → `shr(a, b)`, `!a` → `not(a)`, `~a` → `bit_not(a)`, `-a` → `negate(a)`, `a = b` →
  `assign(a, b)`, `++a` / `a++` → `increment(a)`, `--a` / `a--` → `decrement(a)`). The bitwise operators take integer
  operands of one type (host-and-core-library.md, `bit_and`). A `>` that closes a template argument list stays a
  delimiter, so `vector<vector<i32>>` is two closing brackets, not a shift; an `&` written directly before an operand
  with a space before it (`a &b`) is the prefix `location` operator, so a binary `&` takes a space on both sides or on
  neither. For example `x & (1 << 3) | y` becomes `bit_or(bit_and(x, shl(1, 3)), y)`.
  Postfix forms bind tighter than every prefix and binary operator: a call, an index, a `.member` name and the `?` try
  suffix belong to their operand, so `-id(5i32)` → `negate(id(5i32))`, `-v[i].x` → `negate(v[i].x)`, `x? + 1i32` →
  `plus(x?, 1i32)` and `1i32 + f()?.field` → `plus(1i32, f()?.field)`. Prefix operators nested in an operand are
  rewritten too (`!(id(!true))` → `not(id(not(true)))`).
- Operators on structs: once the AST exists, the template-monomorph pass rewrites `plus`, `equal`, `not_equal`,
  `less_than`, `less_equal`, `greater_than`, `greater_equal` and `at` whose first operand is a struct value (and, except
  for `at`, whose second operand has the same type) to the struct's member `opPlus`, `opEqual`, `opNotEqual`,
  `opLessThan`, `opLessEqual`, `opGreaterThan`, `opGreaterEqual` or `opAt`. The `op` prefix keeps a member from capturing
  the bare builtin calls written inside the struct's own scope. A struct without the member keeps the numeric-operand
  diagnostic.
- Literal folding: when every operand is a literal the template-monomorph pass folds the operation, so no run-time text
  work remains: `"a" + "b"` (one literal), `"a" == "b"`, `"a" != "b"`, `at("text", 1)` (a constant byte), and on views of
  literals `textOf("a")` with `==`, `!=`, `<`, `<=`, `>`, `>=`, `.equals`, `.startsWith`, `.endsWith`, `.contains`
  (a `bool`), `.count()` and `[i]`. A literal index outside the literal is a compile error. Only operations on literals
  fold; nothing else is evaluated at compile time.
- Text chains: a chain of three or more `String` operands joined by `+` (`a + b + c`, `a + (b + c)`) is rewritten to one
  call `a.opPlusMany(b.view(), c.view())` (the parts after the first are views, because an `[args<String>]` pack owns and copies its elements, see `value-lifecycle.md`). This is a guaranteed rewrite, not an optimization: the chain is flattened (`+` on text is
  associative), the parts are evaluated left to right as written, the counts are summed, one block is allocated and each
  part is copied in order. Named parts are not copied and call results stay alive for the call. A chain of two parts is
  `a.opPlus(b)`, which also allocates once.
- Because imports expand first, slash paths survive every transform untouched until the AST builder consumes them, and
  IR lowering never needs to reason about infix syntax.

### Struct & envelope categories
- **Struct tag as transform:** any of `[struct]`, `[pod]`, `[handle]`, or `[gpu_lane]` marks the envelope as a
  struct-style definition. It records a layout manifest (field names, envelopes, offsets) and validates the body, but
  the underlying syntax remains a standard definition. Struct-tagged definitions are field-only: no parameters or return
  transforms, and no return statements. The body may include nested helper definitions; only stack-value bindings
  contribute to layout. Non-lifecycle helpers lower into the struct method namespace (`/<Struct>/name`) and can be
  called via method sugar or as plain namespace functions. Un-tagged definitions may still be instantiated as structs;
  they simply skip the extra validation/metadata until another transform demands it.
  An un-tagged definition with no parameters, no `return<T>` transform and a body of only bindings is such a struct
  (its fields are the bindings), so a nested `[mut] touch() { [i32] x{1i32} }` is a struct named `touch`, not a
  method; the `mut` diagnostic names that reading. Add a statement or a `return<T>` transform to make it a method.
- **Placement policy:** where a value lives (stack/heap/buffer) is decided by allocation helpers plus capabilities, not
  by struct tags. Envelopes may express requirements (e.g., `pod`, `handle`, `gpu_lane`), but placement is a call-site
  decision gated by capabilities. The `stack`/`heap`/`buffer` transforms remain reserved and rejected in v1.
- **POD tag as validation:** `[pod]` on a struct-style definition asserts trivially-copyable semantics. Violations
  (hidden lifetimes, handles, async captures) raise diagnostics; without the tag the compiler treats the body
  permissively.
- **Member syntax:** every field is a stack-value binding (`[f32 mut] exposure{1.0f32}`, `[handle<PathNode>]
  target{get_default()}`). In inference/surface levels, fields may omit the envelope when the initializer resolves
  concretely (e.g., `center{Vec3{0.0f32, 0.0f32, 0.0f32}}`). Attributes (`[mut]`, `[align_bytes(16)]`,
  `[handle<PathNode>]`) decorate the execution, and transforms record the metadata for layout consumers.
- **Method calls & indexing:** `value.method(args...)` desugars to `/<envelope>/method(value, args...)` in the method
  namespace (no hidden object model), where `<envelope>` is the envelope name associated with `value`. For struct
  helpers with implicit `this`, the receiver becomes the hidden `this`
  parameter. Static helpers reject value-receiver method-call sugar
  (`value.helper()`), but accept type-qualified dot calls such as
  `Counter.defaultStep()` as a surface form for the same direct helper path.
  For collections, method syntax is the preferred surface style
  (`value.count()`, `value.at(i)`, `value.push(x)`), while helper calls remain
  canonical (`count(value)`, `at(value, i)`, `push(value, x)`). Vector helper
  surface syntax currently requires `import /std/collections/*` so the
  canonical stdlib wrappers are in scope. Indexing uses the safe helper by
  default: `value[index]` rewrites to `at(value, index)` with bounds checks and
  is equivalent to `value.at(index)`; `at_unsafe(value, index)` /
  `value.at_unsafe(index)` skips checks.
- **Struct body semantics (example):**
  ```
  [struct]
  BrushSettings {
    // Field bindings contribute to layout.
    [f32] size{12.0f32}
    [f32] hardness{0.75f32}

    // Helpers are ordinary definitions in /BrushSettings/* and do not affect layout.
    // Non-static helpers have an implicit `this` (Reference<Self>).
    [public return<f32>]
    clampSize([f32] value) {
      return(clamp(value, 1.0f32, 64.0f32))
    }

    // Method-call sugar supplies the implicit `this` (settings.normalize()).
    [public return<f32>]
    normalize() {
      return(this.clampSize(this.size))
    }

    // Static helper: no implicit `this`; call via BrushSettings.defaultSize(). An imported struct's static helper is called the same way.
    [public static return<f32>]
    defaultSize() {
      return(12.0f32)
    }

    // `mut` makes `this` writable inside the helper.
    [public mut return<void>]
    setSize([f32] value) {
      assign(this.size, this.clampSize(value))
    }
  }
  ```
- **Baseline layout rule:** members default to source-order packing. Backend-imposed padding is allowed only when the
  metadata (`layout.fields[].padding_kind`) records the reason; `[no_padding]` and `[platform_independent_padding]` fail
  the build if the backend cannot honor them bit-for-bit.
- **Alignment transforms:** `[align_bytes(n)]` (or `[align_kbytes(n)]`) may appear on the struct or field; violations
  again produce diagnostics instead of silent adjustments.
- **Stack value executions:** every local binding and struct field uses the binding form `name{initializer}` with
  optional envelope annotation (`[Type qualifiers…] name{initializer}`), so stack frames remain declarative (e.g., `[f32
  mut] exposure{1.0f32}`). Concrete level keeps the envelope explicit. In inference/surface levels, omitted envelopes
  are allowed only when inference resolves a single concrete envelope; struct fields must resolve before layout manifest
  emission. Default initializers are mandatory for fields; local bindings may omit the initializer only when the
  envelope is a struct type with a zero-argument constructor **and** the compiler can prove the construction has no
  outside effects. In the planned brace-only construction model, the binding desugars to `Type{}` (e.g.,
  `[BrushSettings] s` -> `[BrushSettings] s{BrushSettings{}}`).
  - **No outside effects (definition):** zero-arg construction is outside-effect-free only when all of the following
    hold:
    - The constructor path has an empty effects/capabilities mask (no `effects(...)`/`capabilities(...)`, and no callees
      with non-empty effects).
    - Writes are limited to the newly constructed value (`this`) and local temporaries; any writes through
      pointers/references or to non-local bindings are disallowed.
    - Field initializers are effect-free under the same rules, and all called helpers are effect-free transitively.
    - If the compiler cannot prove these constraints, omitted-initializer bindings are rejected.
  - Multi-step initializer example:
    ```
    [return<f32>]
    main() {
    [f32] x{
      [f32 mut] tmp{1.0f32}
      tmp = tmp + 2.0f32
      tmp
    }
      return(x)
    }
    ```
- **Lifecycle helpers (Create/Destroy):** Within a struct-tagged or field-only struct definition, nested definitions
  named `Create` and `Destroy` gain constructor/destructor semantics. Placement-specific variants add suffixes
  (`CreateStack`, `DestroyHeap`, etc.). Without these helpers the field initializer list defines the default
  constructor/destructor semantics. Struct helpers receive an implicit `this` unless marked `[static]`; add `mut` to the
  helper’s transform list when it writes to `this` (otherwise `this` stays immutable). Lifecycle helpers must return
  `void` and accept no parameters. We capitalise system-provided helper names so they stand out, but authors are free to
  use uppercase identifiers elsewhere—only the documented helper names receive special treatment.
  - **Helper visibility:** nested non-lifecycle helpers are normal definitions in the struct method namespace. Use
    `[public]` on the helper definition to export it; private helpers remain callable within the same compilation unit.
    Non-static helpers receive an implicit `this` (`Reference<Self>`); `[static]`
    disables the implicit `this` and value-receiver method-call sugar, but still
    allows type-qualified dot calls on the struct name.
  ```
  import /std/math/*
  namespace demo {
    [struct pod]
    color_grade() {
      [f32 mut] exposure{1.0f32}

      [mut]
      Create() {
        assign(this.exposure, clamp(this.exposure, 0.0f32, 2.0f32))
      }

      [effects(io_out)]
      Destroy() {
        print_line("color grade destroyed"utf8)
      }
    }
  }
  ```
- **IR layout manifest:** `[struct]` extends the IR descriptor with `layout.total_size_bytes`, `layout.alignment_bytes`,
  and ordered `layout.fields`. Each field record stores `{ name, envelope, offset_bytes, size_bytes, padding_kind,
  category }`. Placement transforms consume this manifest verbatim, ensuring C++, VM, and GPU backends share one source
  of truth.
- **Categories:** `[pod]`, `[handle]`, `[gpu_lane]` tags classify members for resource rules. Handles remain opaque
  tokens with subsystem-managed lifetimes; GPU lanes require staging transforms before CPU inspection.
- **Category mapping:**
  - `pod`: stored inline; treated as trivially-copyable for layout.
  - `handle`: stored as an opaque reference token; lifetime is managed by the owning subsystem.
  - `gpu_lane`: stored as a GPU-only handle; CPU access requires explicit staging transforms.
  - `[opaque handle destroy(fn)] Name() {}` declares a non-copyable handle for a foreign resource (a C `FILE *`, a
    `char *` that C expects freed). The compiler makes it the struct it stands for: one `u64` field `address` (the null
    pointer by default), `raw()` returning the address as a `/std/ffi/RawPointer<c_void>`, `text()` copying the
    NUL-terminated C text at the address into a `String` (it leaves the resource alive), and a `Destroy()` that calls
    `fn(raw())` once unless the address is null. A struct with `Destroy()` is move-only, so the ordinary lifecycle rules
    apply: `fn` runs once on scope exit and on every early return, it does not run for a moved-from handle, and
    `[Name] copy{handle}` is rejected (`move-only type ... cannot be copied`). A foreign function may declare the handle
    as its result (`[return<Name>] c_make_text() {}`): the handle adopts the returned address, which is the named-deleter
    form of an owned C string (`[c_str_owned(free=...)]` in `docs/architecture/FfiPlan.md`). `destroy` takes exactly
    one function name; a body or parameters on the declaration are rejected.
  - Un-tagged fields default to `default`.
  - Conflicts are rejected (`pod` with `handle` or `gpu_lane`, `handle` with `gpu_lane`, and `pod` definitions
    containing `handle`/`gpu_lane` fields).

### Transforms (draft)
- **Purpose:** transforms are metafunctions that rewrite tokens (text transforms) or stamp semantic flags on the AST
  (semantic transforms). Later passes (backend filters) consume the semantic flags; transforms do not emit code
  directly.
- **Evaluation mode:** when the compiler sees `[transform ...]`, it routes through the metafunction's declared
  signature—pure token rewrites operate on the raw stream, while semantic transforms receive the AST node and in-place
  metadata writers.
- **Registry note:** only registered text transforms can appear in `text(...)` groups or `--text-transforms`; only
  registered semantic transforms can appear in `semantic(...)` groups or `--semantic-transforms`. Other transform names
  are treated as semantic directives and validated by the semantics pass (they cannot be forced into `text(...)`).

**Text transforms (token-level, registered)**
- **`append_operators`:** injects `operators` into the leading transform list when missing, enabling text-transform
  self-expansion without repeating `operators` everywhere.
- **`operators`:** desugars infix/prefix operators, comparisons, boolean ops, assignment, and increment/decrement
  (`++`/`--`) into canonical calls (`plus`, `less_than`, `assign`, `increment`, etc.).
  - Example: `a = b` rewrites to `assign(a, b)`.
- **`collections`:** preserves `array<T>{...}` / `vector<T>{...}` / `soa<T>{...}` as brace construction and normalizes
  bracket aliases to braces. Map construction is ordinary stdlib helper resolution, so use
  `/std/collections/map/map<K,V>(...)` with `/std/collections/map/entry<K,V>(key, value)` helpers when the entry form is
  clearer; bare helper aliases are import-surface dependent.
  Legacy compatibility lowering may still route call-shaped collection helpers through stdlib adapters.
- **`implicit-utf8`:** appends `utf8` to bare string literals.
- **`implicit-i32`:** appends `i32` to bare integer literals (enabled by default).
  - Text transform arguments are limited to identifiers and literals (no nested envelopes or calls).

**Semantic transforms (AST-level, registered)**
- **`single_type_to_return`:** semantic transform that rewrites a single bare envelope in a transform list into
  `return<envelope>` (e.g., `[i32] main()` → `[return<i32>] main()`); enabled by default, but can be disabled or
  overridden via `--no-semantic-transforms`, `--semantic-transforms`, or `--transform-list`.

**Semantic directives (AST-level, validated)**
- **`copy`:** on a parameter, the callee receives its own copy of the argument instead of a borrow (through the type's
  `Copy` helper when it has one); on a binding, force a copy instead of a move. Often paired with `mut`. See Parameter
  Passing in `value-lifecycle.md`.
- **`move`:** on a parameter, the callee takes ownership of the argument, which is passed by reference and ends its
  lifetime in the caller (the caller's binding is moved-from after the call). Combines with `mut`.
- **`mut`:** mark the local binding as writable; without it the binding behaves like a `const` reference. On a
  parameter without `copy`/`move`, `mut` makes the parameter a mutable borrow: its writes reach the caller's argument. On
  definitions, `mut` is valid on struct helpers (including lifecycle helpers) to make the implicit `this` mutable; using
  `mut` on a `[static]` helper is a diagnostic. Executions do not accept `mut`.
- **`restrict<T>`:** constrain the accepted envelope to `T`. For bindings/parameters this is equivalent to writing the
  envelope directly (e.g., `[i32] x{...}`), and canonicalization rewrites `[i32]` into `[restrict<i32>]` at the low
  level.
- **`unsafe_api`:** marks a definition whose misuse can break memory safety (for example a wrapper that frees
  memory): its body is an unsafe scope as with `unsafe`, and only `[unsafe]` or `[unsafe_api]` definitions may call it
  (`calling /path requires an unsafe definition`).
- **`extern(symbol="name", abi="c")` and `trusted`:** declare a function implemented in foreign code
  (docs/architecture/FfiPlan.md). The declaration has an empty body, an explicit return type, no template parameters
  and no `[host]`; `symbol` (a C identifier, default the function name) and `abi` (`"c"` or `"cpp"`, default `"c"`)
  are the main keys (`lib` and `header` below), each at most once. It is implicitly `[unsafe_api]` and `effects(ffi)`: `[trusted]` removes the
  `unsafe_api` (safe code may call it), an explicit `effects(...)` list or `[pure]` (`effects(none)`, which requires
  `[trusted]`) replaces `ffi`. `lib` and `header` (plain strings, no file access) are carried as foreign metadata.
  A call of a declaration with `abi="c"` whose parameters and result are scalars (`i8`..`u64`, `f32`, `f64`, `bool`,
  or no result) lowers to its arguments and one `CallForeign` of an `IrForeignImport` (abi, symbol, `lib`, `header`,
  parameter and result kinds); calls of one function share the import, narrow integer results are cut to their width,
  and a declaration is never lowered as a function. Any other parameter or result type is rejected at lowering
  (`foreign parameter of type string is not a C-ABI value: /c_len`), as is `abi="cpp"` without a `header` (`a foreign C++
  declaration needs a header`) and one symbol declared with two signatures. The optimized C++ emitters (`optcpp`,
  `optexe`) run `CallForeign` as a direct call of the C function, with no wrapper: the generated source `#include`s each
  `header` named by an import, then declares every called function once as `extern "C"` from its signature (`int32_t`,
  `uint8_t`, `float`, `bool`, ...), so a header that declares a function with other types is a C++ compile error
  (`conflicting types for 'c_add'`). The header is found next to the source file, and the library comes from
  `--link-arg` (an object, a static or shared library, or a source file). The simple C++ emitters (`cpp`, `exe`)
  name `CallForeign` unsupported (`CallForeign is not supported on the simple C++ emitters yet`). The arm64 native
  backend calls the function through the C calling convention; the x86_64 native backend names it unsupported.
  **The VM calls C through a generated bridge library:** a run of a module with `CallForeign` (`--emit=vm`, `primevm`, the
  embed API) first generates one C++ file with an `extern "C"` function per foreign import that the code reachable from
  the entry calls (the marshalling of pointers, `c_str` text, slices and `layout(c)` structs is the code `optexe` emits,
  shared as `compiler/ir/include/primec/ir/ForeignCallCode.h`), compiles it with the host C++ compiler into a shared
  library (`-O1 -shared`, with the `--link-arg` libraries, sources and include paths), caches it under
  `$PRIMEC_VM_BRIDGE_DIR` (default a `primec-vm-bridge` directory under the system temp directory) by a hash of the source
  and link arguments, and loads it with `dlopen`; no libffi is involved. A compile failure is an error of the run before
  the first instruction. A program that declares C functions keeps its flat `layout(c)` structs as C bytes on the VM
  (`LoadWidth`, `StoreWidth`, `AddressOfLocalBytes` run on it); every other VM program keeps slots. The VM passes a
  C callback as `optexe` does: the bridge library holds a trampoline per callback signature and function whose address the
  program takes, which calls back into the interpreter on a new frame above the foreign call and returns the result to C. A
  fault, or a trap, inside a callback ends the run (C is not entered again by later callbacks of that call).
  **Threads:** a foreign function runs behind the one foreign-call lock when tasks run on threads (`--vm-threads`), as
  a host function of the embedder does (`serialized`, the default). `[thread_safe]` on the declaration runs it without the lock, so
  several tasks may be inside it at once (IrForeignThreading::ThreadSafe), and `[main_thread_only]` faults a call off the
  thread that started the run (`c_add called off the main thread`); both at once is an error (`extern declaration cannot
  be both thread_safe and main_thread_only`). PSIR v48 stores the choice per import; other backends ignore it.
  **Embedding:** `ScriptEngine::allowForeignCode(linkArgs)` and `Script::allowForeignCode(linkArgs)` are the host's opt-in
  to run foreign code; without it a script, a `.psa` library archive or loaded bytecode whose module calls C is a
  diagnostic (`calls foreign (C) functions: ...`), because the C code runs with the host's full rights.
  `ScriptEngine::addLibrary` refuses an archive whose manifest target is not `any` or whose `foreign` section is not empty
  (`the library <name> ... holds foreign (C) code`), whether or not a script reaches its C code; a host that allows foreign
  code also gets the foreign link arguments of its libraries, so `allowForeignCode()` needs none of its own.
  A `RawPointer<T>` parameter or result (`/std/ffi`) crosses as the address (kind `Pointer`; a result becomes a
  `RawPointer` struct again). VM slots are not the C layout, so the import records what each pointer parameter points
  to (`IrForeignImport::parameterPointees`, PSIR v45): `c_void` or an opaque handle passes the address through, while a
  scalar (`RawPointer<i32>`), a `RawPointer` (`RawPointer<RawPointer<c_void>>`, an out parameter) and a `[struct
  layout(c)]` declared in a `[namespace extern(header=...)]` are copied from their slots into C storage before the call
  and back after it, so the callee fills them and the program sees the values (a null address passes as null). The
  C++ emitters then leave the prototype to the header. A `[struct layout(c)]` parameter is passed by value (copied from its slots into
  a C struct, the pointee string is `=` plus the struct path) and a `layout(c)` result is returned by value (the
  lowerer adds a last hidden parameter, `>` plus the path, holding the address of fresh slots the emitter fills); only
  `optcpp` and `optexe` run them, and the header must declare the struct. A field may be another `layout(c)` struct (stored inline in the
  slots, its own marker first, and copied recursively); a struct that is not `layout(c)`, or a field that is neither a
  scalar nor such a struct, is rejected with a named diagnostic. A pointer parameter typed `RawPointer<T>` with a scalar or pointer `T` points at a VM slot, copied to C storage around the call; with a flat `layout(c)` struct `T` it is the address of the C bytes (see below). A result is `RawPointer<c_void>` or a `RawPointer` of a flat `layout(c)` struct; a typed result of any other type is rejected. `readC`/`writeC` of `/std/ffi` are `read`/`write` of a `RawPointer<c_void>` that C returned.
  **Flat `layout(c)` locals in C layout (the default of `optcpp`, `optexe` and arm64 `native`; the VM and Wasm keep slots):** `primec --emit=optcpp|optexe|native` (the flag `--c-layout-structs` is accepted and means the same)
  keeps a local of a `layout(c)` struct (scalar fields and nested `layout(c)` structs, which are inline bytes) as its C bytes in the frame: `Type{...}` stores each field
  at its C offset and width (`StoreWidth`), `value.field` and `value.field = x` read and write them (`LoadWidth`), and
  `location(value)` and `location(value.field)` (also `value.inner.field`) are machine addresses a C function can use through `RawPointer<c_void>`.
  A nested field is built with its own `Type{...}`; `[S] b{a}`, `assign(b, a)` and `move(a)` of a whole struct (or a nested struct field) copy its bytes; a flat struct is passed by value to a call (the parameter is a byte copy, a real call receives the address) and returned from one (a block of bytes, a result block for a real call); `assign(b, make())` and a field of a call result copy or read the returned bytes; `Reference<S>` and `Pointer<S>` hold the machine address of the bytes, so a write through one reaches the referent and `assign(dereference(p), s)` copies bytes; foreign calls pass the address of a flat struct for a pointer parameter, the address a C function copies from for a by-value parameter, and a block C stores a by-value result into, and `read<S>`/`write<S>` of a typed `RawPointer<S>` copy the bytes, all with no marshalling; an `array<S>` keeps its elements as VM slots (the struct slot layout) and converts at the boundary: an element read into a C-layout local, a C-layout value stored into an element (`assign(at(items, i), c)`, also `assign(c, at(items, i))` the other way) and an element passed to a call are copied field by field, and `location` of an element is a diagnostic (a pointer to a flat struct always means its C bytes); a use through a field pointer, which the lowering cannot see, faults at run time on the slot resolver, never reading a wrong value. The VM and Wasm targets reject `--c-layout-structs`. On arm64 `native` a foreign call follows AAPCS64 (scalars, pointers, a struct by value in integer or floating-point registers, by a copy, or returned through x8), a C function comes from a `--link-arg <lib>.dylib`, and `x86_64` native reports that it has no foreign calls.
- **`abi="cpp"` (C++ libraries, `optcpp`/`optexe`):** a declaration of a C++ function, constructor, method or
  template instance. The `symbol` is the C++ expression the call becomes, and `header` (required) is included by the
  generated source. A symbol without `$N` is called with the arguments (`cpplib::twice<int>` becomes
  `cpplib::twice<int>(x)`); a symbol with `$0`, `$1`, ... places parameter N there, so
  `static_cast<cpplib::Counter *>($0)->add($1)` is a method call, `new cpplib::Counter($0)` a constructor and
  `delete static_cast<cpplib::Counter *>($0)` a destructor. A pointer is a `RawPointer<c_void>`; an
  `[opaque handle destroy(fn)]` over the constructor and destructor declarations is the RAII class
  (`docs/architecture/FfiPlan.md`, section 3.3). A `c_ptr_len` parameter is a pointer and a length, so
  `std::string_view(static_cast<const char *>($0), $1)` and `std::span<const unsigned char>(static_cast<const unsigned
  char *>($0), $1)` view PrimeStruct memory without a copy. A symbol that starts with `try> ` runs the expression
  inside `ps_cpp_try`, one shared template helper defined once in the generated source: the call returns `0` when it
  completed, `1` when a `std::exception` was thrown and `-1` for anything else, the expression's value goes to the
  last parameter (a `RawPointer` to a scalar), and `try ` (no `>`) discards the value. A PrimeStruct function maps that
  status to `Result<T, CppError>` (`/std/ffi`); a call that cannot throw uses a plain symbol and emits no `try`/`catch`.
  On the VM and arm64 native backends each reachable C++ import becomes one `extern "C"` thunk (`psx_cpp_<n>`, a C import of
  the same parameter and result kinds) that evaluates the expression: the VM compiles the thunks into its bridge library
  (only the imports the entry reaches), native compiles them into `<output>.cppbridge.dylib` next to the executable and
  binds it like any C library; both define `ps_cpp_try` once, and only when a thunk uses it. The `-I`, `-l` and library
  `--link-arg`s reach that compile, and a header found next to the source needs none.
- **C++ classes (`layout(cpp_opaque)`):** the declarative form of the above. `[public extern(cpp_type="ns::T") struct
  layout(cpp_opaque) non_copyable] T() { ... }` inside a `[namespace extern(abi="cpp", header="...")]` (the class may
  name `header` and `lib` itself) holds body-less members: `[extern(cpp_ctor) T]` or `[extern(cpp_ctor)
  Result<T, CppError>] create(params)` (called as `/ns/T/create(...)`), `[extern(cpp_dtor)] Destroy()`,
  `[extern(cpp_method="name") R]` (a method of the handle; `mut` for a non-`const` C++ method) and
  `[extern(cpp_static="ns::f<int>") R]` (called as `/ns/T/name(...)`). A parameter is a scalar, a `StringView`
  (`std::string_view`), a `ReadSlice<u8>` (`std::span<const unsigned char>`) or a `WriteSlice<u8>`
  (`std::span<unsigned char>`), all views of PrimeStruct memory without a copy; a `Maybe<scalar>` (`std::optional<T>`,
  passed as a flag and a value); or a `ReadSlice<T>` / `WriteSlice<T>` of any other scalar (`std::span<const T>` /
  `std::span<T>`): the elements of a PrimeStruct slice are not packed the way C++ lays out a span, so the wrapper copies
  them into a `std::vector<T>`, calls C++, copies a `WriteSlice` back and frees the vector. A result is a scalar,
  `void`, `Maybe<scalar>` (a `std::optional<T>`), `String` (a copy of the `std::string_view`, `std::string` or `const
  char *` the call returns; it ends at the first NUL byte) or `Result<R, CppError>` / `Result<CppError>` with a scalar
  or `String` payload: only a `Result` member runs inside the shared `ps_cpp_try` helper and the generated wrapper
  builds the `Result` (error code 1 for a `std::exception`, -1 for anything else); every other member is a direct call
  with no `try`. A method of the class may also return a `StringView` (a `std::string_view`) or a `ReadSlice<u8>` (a
  `std::span<const unsigned char>`) over memory the C++ object owns: the call (symbol form `view> expr`) returns the
  address of the first element and stores the count in the last parameter, nothing is copied, and the wrapper registers
  the bytes as a read-only foreign byte region held for the object (docs/spec/vm-design.md), so the VM, `optexe` and arm64
  native read them through the same `StringView` or `ReadSlice<u8>` they use for their own memory. The view borrows the
  handle it came from (`[StringView] name{counter.name()}` is a loan on `counter`): the borrow rules of
  docs/spec/strings-and-views.md reject moving or passing `counter` to a `mut` parameter, and a view that outlives it,
  before the view's last use. The destroy of the handle releases every region of its object, so a view that got past
  those rules (a view stored through a path the checker cannot see) faults `foreign byte region was released` on its
  next read. A store through the view faults too (`store to a read-only foreign byte region`), but a pointer the call passes to C or C++ as a text or a `c_ptr_len` pointer only reads, so a view goes back into a C++ member as a `StringView` or `ReadSlice<u8>` argument on every backend (arm64 native resolves the foreign address to the machine one first). Only a method can return a
  view (a static member or free function has no handle to borrow from), a count above 2^31 - 1 is a fault, and a
  `Result<StringView, CppError>` is not supported. The call arguments are evaluated before the
  `try`, so a fault while converting one stays a fault. The class becomes an `[opaque handle]` whose destroy function is
  the generated `delete` expression, so scope exit, early return and `move(...)` free it once. `[extern(cpp_copy)
  Result<T, CppError>] duplicate()` (a method that makes a new handle with `new T(*this)`) and `[extern(cpp_move)
  Result<T, CppError>] take()` (`mut`, `new T(std::move(*this))`) are the lifecycle members; a member that is none of
  the kinds above is an error. `[extern(cpp_function="ns::f") R] name(params) {}` outside a class is a free function
  with the same bridging. `std="c++20"` on an `extern` names the standard the header is written for (c++11 to c++23; the
  generated code builds as C++23). The rewrite writes the same `abi="cpp"` declarations as the symbol form, plus the
  symbol forms `opt> expr` (an `std::optional` result: the call returns 1 and stores the value in the last parameter, or
  0), `text> expr` (the text of the expression as a pointer to a NUL-terminated copy valid until the next such call of
  the thread) and `try text> expr` (the same inside `ps_cpp_try`).
- **`[namespace extern(abi="c", lib="sqlite3", header="sqlite3.h")]`:** a namespace whose body-less functions (with a
  return type) are extern declarations by default: each inherits `abi`, `lib` and `header` unless its own
  `[extern(...)]` names the key. Only the direct members inherit, so a normal namespace nested in an extern one inherits
  nothing; a function with a body stays an ordinary definition. The namespace form takes `abi`, `lib` and `header`
  only. `--dump-stage semantic-product` lists the metadata on each foreign definition
  (`extern abi="c" symbol="close" lib="sqlite3" header="sqlite3.h"`), in definition order.
- **C callbacks (`CFn0<R>` .. `CFn3<R, A0, A1, A2>` of `/std/ffi`):** a parameter of an extern declaration typed `CFn2<c_int,
  c_int, c_int>` is the C function pointer `int (*)(int, int)`: the type arguments are the C signature, the return type
  first. The argument is the address of a named PrimeStruct function, a call of a
  `[function_address("/name") return<u64> effects(none)]` definition; a call of `u64` there converts to the `CFn` as if
  written `CFn2<...>{[address] value}`. The function takes and returns scalars (`i32`, `i64`, `u64`, `bool`, ...), and a
  pointer parameter of the C signature (`RawPointer<...>`) arrives as its `u64` address, so a C library can call back
  with its own state pointer; `f32` and `f64` parameters and results work too (`CFn2<f64, f64, f64>`). A lambda that captures nothing, written as
  an argument of a call that resolves to an extern function (not of an ordinary function with the same leaf name), is a callback: it becomes a function of its own and the argument the address of that
  function, so `/mylib/c_apply([]([i32] a, [i32] b) { return(a + b) }, 3, 4)` needs no named function. C calls the
  function through a trampoline that exists on `optexe`, on arm64 `native` and on the VM: it may call it only while the
  foreign call it was passed to runs, and on the calling thread. A callback has no state, so a lambda that captures
  anything is rejected (`a C callback cannot be a lambda or closure ...`): state travels in a pointer argument the
  library hands back.
- **`unsafe`:** marks a definition body as an unsafe scope. Aliasing rules are relaxed within the body, and
  `Reference<T>` bindings may use pointer-like initializers (`Pointer<T>`/`Reference<T>` values, including pointer
  arithmetic) when the pointee type matches. References created there must not escape the unsafe scope.
- **`return<T>`:** optional contract that pins the inferred return envelope. `return<auto>` requests inference;
  unresolved or conflicting returns are diagnostics.
- **`effects(...)`:** declare side-effect capabilities; absence implies purity. Backends reject unsupported
  capabilities.
- **Transform scope:** `effects(...)` and `capabilities(...)` are only valid on definitions/executions, not bindings.
- **`align_bytes(n)`, `align_kbytes(n)`:** encode alignment requirements for struct members and buffers. `align_kbytes`
  applies `n * 1024` bytes before emitting the metadata.
- **`layout(c)`, `packed` and `align(n)`:** `[struct layout(c)]` fixes the C-ABI layout of a struct for the target (LP64
  today), separate from the VM's 64-bit slots, so it can be checked against a C header and passed to C. Fields are laid
  out in source order, each aligned to its own size and the struct to its widest field (`packed`: no padding and
  alignment 1; `align(n)`: raise the struct's alignment to `n`, a power of two); the size is rounded up to the alignment.
  Every field needs an explicit type from `i8`..`u64`, `f32`, `f64`, `bool`, `RawPointer<T>` or another `layout(c)`
  struct; any other type (`string`, `array<T>`, `Reference<T>`, a plain struct) is rejected with
  `layout(c) struct field of type X is not a C-ABI type`. `packed` and `align` need `layout(c)`, `layout` takes only
  `c`, and a `layout(c)` struct cannot be generic. `--dump-stage semantic-product` lists the result on the definition
  line (`layout_c size=24 align=8 fields=[flag@0,in@4,d@16]`, plus `header="..."` inside a
  `[namespace extern(header="...")]`). In such a namespace the C++ emitters (`optcpp`, `optexe`) include the header and
  emit `static_assert`s for `sizeof`, `alignof` and each `offsetof` of the C struct of the same name, so a drifted header
  is a C++ compile error naming the struct and the field (`layout(c) struct Point differs from point.h: offset of tag
  must be 0`); the header is found next to the source file. The VM and native backends do not check it (they have no C
  compiler step). A `layout(c)` struct may hold `i8`, `i16`, `u16` and `u32` fields at their real C widths.
- **`no_padding`, `platform_independent_padding`:** layout constraints for struct definitions; they reject backend-added
  padding or non-deterministic padding respectively.
- **`capabilities(...)`:** reuse the transform plumbing to describe opt-in privileges without encoding backend-specific
  scheduling hints.
- **`compute`:** marks a definition as a GPU kernel; kernel bodies are validated against the GPU-safe subset.
- **`workgroup_size(x, y, z)`:** fixes the kernel's local workgroup size (must appear with `compute`).
- **`struct`, `pod`, `handle`, `gpu_lane`:** declarative tags that emit metadata/validation only. They never change
  syntax; instead they fail compilation when the body violates the advertised contract (e.g., `[pod]` forbids
  handles/async fields).
- **`public`, `private`:** visibility tags. On definitions, they control export visibility for imports (default:
  private). On bindings, they control field visibility (default: public). Mutually exclusive.
- **`static`:** on fields, hoists storage to namespace scope while keeping the field in the layout manifest. On struct
  helpers, disables the implicit `this` parameter and method-call sugar.
- **`reflect`:** marks a struct definition as reflection-enabled. It accepts no template arguments or call arguments and
  is rejected on non-struct definitions/executions. Use it when a type needs
  reflection metadata queries without requesting generated helpers.
- **`generate(...)`:** declares reflection helper generation intents for struct
  definitions. It accepts one or more generator names, implies reflection
  enablement for that type, and validates the generator allowlist (`Equal`,
  `NotEqual`, `Default`, `IsDefault`, `Clone`, `DebugPrint`, `Compare`,
  `Hash64`, `Clear`, `CopyFrom`, `Validate`, `Serialize`, `Deserialize`,
  `SoaSchema`) with deterministic diagnostics. Writing both `reflect` and
  `generate(...)` remains valid but is redundant when generation alone is
  sufficient.
  - **Naming contract:** generated helpers always use `/Type/Helper` paths (`/Type/Equal`, `/Type/Default`, etc.), where
    `Type` is the canonical struct path.
  - **Visibility contract:** generated helpers are emitted with explicit `[public]`, so `import /Type/*` exposes them by
    helper name.
  - **Collision/override contract:** generated helpers never silently override existing definitions; if any
    `/Type/Helper` path already exists, semantics reports `generated reflection helper already exists: /Type/Helper`.
  - **Current v1 generated helpers:** `Equal`, `NotEqual`, `Default`, `IsDefault`, `Clone`, and `DebugPrint`.
  - **`Equal`/`NotEqual`:** emits `/Type/Equal([Type] left, [Type] right) -> bool` and `/Type/NotEqual([Type] left,
    [Type] right) -> bool` with field-wise comparisons over non-static fields (`equal(...)` folded by `and`,
    `not_equal(...)` folded by `or`), using identity results when no instance fields exist (`Equal -> true`, `NotEqual
    -> false`). When `Equal` is generated for a reflected struct, surface `left == right` routes through the generated
    `/Type/Equal(left, right)` helper instead of requiring the explicit helper spelling; likewise `left != right`
    routes through `/Type/NotEqual(left, right)` when `NotEqual` is generated (only `Equal` does not make `!=` valid).
  - **`Default`:** emits `/Type/Default() -> Type` returning `Type{}`; static fields are ignored by constructor entry
    mapping.
  - **`IsDefault`:** emits `/Type/IsDefault([Type] value) -> bool` by comparing non-static fields against a synthesized
    default instance (`Type{}`); structs with no instance fields return `true`.
  - **`Clone`:** emits `/Type/Clone([Type] value) -> Type` by rebuilding `Type{...}` from non-static fields
    (static-only structs clone as `Type{}`).
  - **`DebugPrint`:** emits `/Type/DebugPrint([Type] value) -> void` with deterministic line-based output (`/Type {`,
    one line per non-static field name, closing `}`, or `/Type {}` when no instance fields exist).
  - **v1.1 progress (`Compare`, `Hash64`, `Clear`, `CopyFrom`):** `Compare` emits `/Type/Compare([Type] left, [Type]
    right) -> i32` with lexicographic field ordering over non-static fields (`-1` when `left < right`, `1` when `left >
    right`, `0` when equal); `Hash64` emits `/Type/Hash64([Type] value) -> u64` and folds non-static fields in
    deterministic source order using `convert<u64>(field)` with stable FNV-style multiply/add constants; `Clear` emits
    `/Type/Clear([Type mut] value) -> void` and resets non-static fields by assigning from a synthesized default
    instance (`Type{}`); `CopyFrom` emits `/Type/CopyFrom([Type mut] value, [Type] other) -> void` and copies non-static
    fields from `other` into `value` in deterministic source order. Structs with no instance fields (or only static
    fields) keep identity/no-op behavior (`Compare -> 0`, `Hash64 -> 1469598103934665603u64`, `Clear -> no-op`,
    `CopyFrom -> no-op`), and `Compare`/`Hash64` now emit deterministic helper-scoped diagnostics when a field envelope
    is unsupported.
  - **v2 progress (`Validate`, `Serialize`, `Deserialize`):** `Validate` emits `/Type/Validate([Type] value) ->
    Result<FileError>` plus deterministic field-check scaffolding hooks `/Type/ValidateField_<field>([Type] value) ->
    bool` for each non-static field in source order. The generated hooks currently return `true` by default, and
    `/Type/Validate` short-circuits in source order: the first failing hook returns a deterministic non-zero error code
    (`1`-based field index), otherwise `Result.ok()`. `Serialize` emits `/Type/Serialize([Type] value) -> array<u64>`
    with a stable leading format tag (`1u64`) followed by `convert<u64>(field)` payload slots in deterministic
    non-static field order. `Deserialize` emits `/Type/Deserialize([Type mut] value, [array<u64>] payload) ->
    Result<FileError>`, enforces deterministic payload shape/version guards (`count(payload) == field_count + 1`,
    `at(payload, 0i32) == 1u64`), returns deterministic non-zero error codes (`1` = size mismatch, `2` = version
    mismatch), decodes payload slots in source order via `convert<fieldType>(at(payload, index))`, and returns
    `Result.ok()` on success. Structs with no instance fields (or only static fields) keep identity behavior (`Validate`
    returns `Result.ok()`, `Serialize` returns `array<u64>{1u64}`, `Deserialize` only applies the size/version guards
    then returns `Result.ok()`). `ToString` generation remains deferred; requesting `generate(ToString)` emits a
    deterministic diagnostic directing users to `DebugPrint`.
  - **v2.1 progress (`SoaSchema`):** `SoaSchema` emits `/Type/SoaSchemaFieldCount() -> i32`,
    `/Type/SoaSchemaFieldName([i32] index) -> string`, `/Type/SoaSchemaFieldType([i32] index) -> string`, and
    `/Type/SoaSchemaFieldVisibility([i32] index) -> string` over the non-static fields of `Type` in deterministic
    source order. `SoaSchema` also emits `/Type/SoaSchemaChunkCount() -> i32`,
    `/Type/SoaSchemaChunkFieldStart([i32] index) -> i32`, and `/Type/SoaSchemaChunkFieldCount([i32] index) -> i32`
    so wide reflected schemas can be grouped into deterministic sixteen-column storage chunks. `SoaSchema` now also
    emits `/Type/SoaSchemaStorage` and `/Type/SoaSchemaStorageNew()` on top of that chunk layer, where each chunk
    field is backed by `SoaColumn<T>` or `SoaColumnsN<...>` (`N <= 16`) over the reflected source-order fields.
    `SoaSchema` now also emits `/Type/SoaSchemaStorageCount([/Type/SoaSchemaStorage] value) -> i32`,
    `/Type/SoaSchemaStorageCapacity([/Type/SoaSchemaStorage] value) -> i32`,
    `/Type/SoaSchemaStorageReserve([/Type/SoaSchemaStorage mut] value, [i32] capacity) -> void`, and
    `/Type/SoaSchemaStorageClear([/Type/SoaSchemaStorage mut] value) -> void`, plus
    `/Type/SoaSchemaStorage/Destroy()`, routing chunk-wise count/capacity/reserve/clear and lifecycle cleanup
    through the existing fixed-width `SoaColumn<T>` / `SoaColumnsN<...>` substrate.
    These helpers bridge the current constant-index-only `meta.field_*<T>(i)` rule for reflected SoA work: callers can loop from `0` to
    `/Type/SoaSchemaFieldCount()` and query names/types/visibility through runtime
    `i32` indices without direct `meta.field_name<T>(...)` / `meta.field_type<T>(...)` /
    `meta.field_visibility<T>(...)` calls. Out-of-range string helper indices currently return the empty string
    sentinel, while out-of-range chunk helper indices return `0i32`. Wide reflected schemas can now synthesize
    deterministic chunked allocation, grow/realloc, explicit clear, and implicit drop/free cleanup on top of the
    fixed-width sixteen-column storage substrate.
- **Baseline reflection API scope (v1):** reflection APIs are compile-time-only metadata queries. Runtime reflection
  objects/tables are out of scope and rejected (`/meta/object`, `/meta/table`).
- **Reserved compile-time metadata query names:** `meta.type_name<T>`, `meta.type_kind<T>`, `meta.is_struct<T>`,
  `meta.field_count<T>`, `meta.field_name<T>(i)`, `meta.field_type<T>(i)`, `meta.field_visibility<T>(i)`,
  `meta.has_transform<T>(name)`, and `meta.has_trait<T>(traitName)` / `meta.has_trait<T, Elem>(Indexable)`. Query
  execution semantics now evaluate at compile time for the listed primitives; add a concrete reflection TODO before
  changing that metadata-query contract.
- **Current primitive status:** `meta.type_name<T>`, `meta.type_kind<T>`, `meta.is_struct<T>`, `meta.field_count<T>`,
  `meta.field_name<T>(i)`, `meta.field_type<T>(i)`, `meta.field_visibility<T>(i)`, `meta.has_transform<T>(name)`, and
  `meta.has_trait<...>(...)` evaluate at compile time in semantics. Reflection diagnostics for non-reflect
  field-metadata targets, invalid indices, and unsupported metadata query names are deterministic.
- **Field metadata target rule:** `meta.field_count<T>`, `meta.field_name<T>(i)`, `meta.field_type<T>(i)`, and
  `meta.field_visibility<T>(i)` require `T` to be a `reflect`-enabled struct.
- **Field metadata index rule:** `meta.field_name<T>(i)`, `meta.field_type<T>(i)`, and
  `meta.field_visibility<T>(i)` currently require constant integer indices, so `.prime`
  code cannot yet iterate arbitrary reflected field lists dynamically.
- **IR elimination rule:** reflection metadata queries must be eliminated before IR emission; the IR lowerer rejects
  non-eliminated reserved `/meta/*` reflection query paths.
- **`stack`, `heap`, `buffer`:** placement transforms reserved for future backends; currently rejected in validation.
- **`shared_scope`:** loop-only transform that makes a loop body share one scope across all iterations. Valid on
  `loop`/`while`/`for` only. Bindings declared in the loop body are initialized once before the loop body runs and
  persist for the duration of the loop without escaping the surrounding scope.
- **Range `for`:** `for([T] item : items) { ... }` is surface syntax for an index loop; `:` appears only there. The
  semantic pass `range-for-loops` rewrites it before the transform pass, so `shared_scope` and every later pass see
  the index loop (docs/spec/host-and-core-library.md, Range `for`).
- **`shader(vertex)` / `shader(fragment)`:** Marks a pure (`effects(none)` / `[pure]`), non-generic, non-entry
  function as a vertex or fragment shader for `/std/gfx/viewport` `Pipeline`:
  - `[shader(vertex)]` takes `([VertexStruct] v, [UniformStruct] u)` (both flat `[struct layout(c)]` with 32-bit
    scalar fields) and returns a flat `[struct layout(c)]` varying struct of at least 4 `f32` fields (first 4 are
    clip-space `(x, y, z, w)`).
  - `[shader(fragment)]` takes `([VaryingStruct] frag, [UniformStruct] u)` or
    `([VaryingStruct] frag, [UniformStruct] u, [Texture] tex)` and returns a flat `[struct layout(c)]` struct of 4
    `f32` fields (`/std/gfx/FragmentColor`).
  - Passing a shader function name where `VertexShader` or `FragmentShader` is expected (such as
    `Viewport.createPipeline(...)`) lowers to a `PsGfxShaderDesc` descriptor containing both a C-ABI CPU callable
    (executed by `primec_gfx_headless_lib`) and self-contained Metal Shading Language source (compiled and cached
    by `primec_gfx_metal_lib`). `Texture.sample(uv)` returns white `(1, 1, 1, 1)` on pure VM execution, samples
    the pass-bound texture via the active sampler callback on CPU headless, and lowers to
    `texture2d<float>.sample(sampler, float2(u, v))` on Metal.
The lists above reflect the built-in transforms recognized by the compiler today; future additions will extend them
here.
