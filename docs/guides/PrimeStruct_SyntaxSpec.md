# PrimeStruct Syntax Spec (Stable)

This document defines the surface syntax and immediate semantics of PrimeStruct source files. It complements
`docs/PrimeStruct.md` by focusing on grammar, parsing rules, and the canonical core produced after text
transforms and desugaring.

Status: Stable as of March 6, 2026. Changes require synchronized updates to the design doc and conformance
tests.

## 1. Overview

PrimeStruct uses a single canonical form called an **Envelope** for definitions and executions in the AST:

```
[transform-list] name<template-list>(param-list) { body-list }
```

- `[...]` is a list of transforms (attributes) applied to a node.
- `<...>` is an optional template argument list.
- `(...)` contains parameters or arguments.
- `{...}` contains a definition body (bindings use `{...}` for initializers).

Definition and struct headers parse `<...>` as template parameters. Ordinary
parameters use `T`; one heterogeneous type-pack parameter may appear last using
`Ts...`. Type-pack declarations bind any trailing template arguments into
deterministic specialization metadata. Struct field declarations may expand a
bound heterogeneous type pack using `[Ts...] values`, which lowers to one
stored field per bound type using deterministic internal field names
`__pack_values_0`, `__pack_values_1`, and so on. Helper parameters and local
bindings may use the same `[Ts...] values` expansion, and type/call template
argument lists may use `Ts...` to splice the bound pack into the concrete
specialization. The homogeneous `args<T>` value-pack envelope is not a
heterogeneous type-pack declaration.

Call, method-call, transform, and nested type template argument lists are the
current source spellings of the compile-time argument channel. They accept type
arguments and non-negative unsuffixed integer literal arguments. Integer
compile-time arguments are values, not type spellings, so `get<0>(x)` and
`x.get<1>()` carry integer arguments while `vector<i32>` carries a type
argument. The AST also reserves symbol and unsupported/future argument kinds
for follow-up compile-time features. Floats, strings, bools, negative
integers, and arbitrary expressions are rejected in compile-time argument
lists.

Executions are call-style forms with mandatory parentheses and no body. In the canonical AST they are envelopes with an
implicit empty body. Executions model behavior, not value construction:

```
foo()
foo(arg1, arg2)
```

Procedural compile-time genericity broadens the meaning of `<...>` from a
type-only template argument list to a compile-time argument channel while
preserving existing template syntax as the first supported use of that channel.
`name<T>(value)` is an execution with a type compile-time argument, `name<0>(value)`
is an execution with an integer compile-time argument, and runtime arguments
remain inside `(...)`.

Surface definitions also accept a post-parameter transform placement:

```
name<template-list>(param-list) [transform-list] { body-list }
```

This is definition-only sugar. The parser normalizes it to canonical prefix form before semantic validation and IR
lowering. `name[]() { ... }` is not valid syntax.

Transforms operate in two phases:
- **Text transforms:** token-level rewrites that run before AST construction. They apply to the entire envelope
  (transform list, templates, parameters, and body) for the definition/execution they are attached to.
- **Semantic transforms:** AST-level annotations/validation that run after parsing.
- **Definition AST-transform hooks:** user-authored hook definitions may be marked with `[ast]` and referenced from
  another definition's transform list. Metadata-only hooks resolve and record the hook path; executable
  `FunctionAst` hooks may rewrite the attached definition through the narrow v1 helper surface.
Use `text(...)` and `semantic(...)` inside the transform list to force phase placement. Unqualified transforms are
auto-deduced by name; ambiguous names are errors. Text transforms may append additional text transforms to the same
node, which run after the current transform.

User-authored AST hooks may use a metadata-only declaration:

```
[ast return<void>]
trace_calls() {
}

[trace_calls return<int>]
main() {
  return(1i32)
}
```

Executable v1 hooks use one `FunctionAst` input and return a replacement
`FunctionAst` through the syntax-owned `ct-eval ast-transform adapter`. The
adapter currently maps only the checked helper
`replace_body_with_return_i32(fn, value)` to
`/ct_eval/replace_body_with_return_i32` and rejects unknown helper targets or
contradictory helper inputs deterministically:

```
[ast return<FunctionAst>]
make_seven([FunctionAst] fn) {
  return(replace_body_with_return_i32(fn, 7i32))
}

[make_seven return<int>]
main() {
  return(1i32)
}
```

Imported hooks must be `public`. A definition attaches a visible hook by bare name, slash path, or an imported alias;
resolution records the hook's full path on the transform metadata, rejects ambiguous imports and private imported hooks,
and rejects `text(hook_name)` because AST hooks are semantic-phase metadata. Executable hooks are compile-time only and
are removed from the runtime program after the touched definition is rewritten. The canonical checked-in module pair is
`examples/4.Transforms/trace_calls_transform.prime` plus
`examples/4.Transforms/trace_calls_consumer.prime`.

The parser accepts convenient surface forms (operator/infix sugar, `if(...) { ... } else { ... }`,
indexing `value[index]`, collection method forms like `value.push(x)`), then rewrites them into a small canonical core
before semantic analysis
and IR lowering.
Canonical/bottom-level syntax requires explicit return transforms and literal suffixes; surface syntax may omit
them and rely on inference/transforms to insert the canonical forms. `auto` is permitted in signatures; in
parameter/return positions it introduces implicit template parameters that are resolved per instantiation, and
canonical form after monomorphisation carries explicit envelopes. The base-level core passed to lowering contains
no templates or `auto`. When `--no-transforms` is active, source is expected to already be in canonical form.

Struct definitions may omit an empty parameter list in all language levels (including Concrete); `[struct] A { ... }`
is treated as `[struct] A() { ... }`. Helpers inside struct bodies receive an implicit `this` (`Reference<Self>`)
unless marked `[static]`; `[static]` disables the implicit `this` and method-call sugar.

Language levels (0.Concrete → 3.Surface) follow the same ordering as the compiler pipeline:
- **0.Concrete:** canonical envelopes only, no text transforms, no templates, no `auto`. Definition transforms use
  prefix placement only (`[transforms] name(...) { ... }`).
- **1.Template:** canonical envelopes plus explicit templates.
- **2.Inference:** canonical envelopes plus `auto`/omitted envelopes (implicit template inference).
- **3.Surface:** surface syntax + text transforms that rewrite into canonical forms, including `name(...) [transforms] {
  ... }` definition sugar.

Planned compile-time procedural forms sit above the current Template and
Inference levels: they should desugar to the same fully concrete post-semantic
core, but their source spelling makes type-level work look like ordinary
left-to-right commands over named facts rather than like a separate template
sub-language.

Import expansion runs before type checking and template inference. All definitions/executions live in a single
compilation unit after imports are expanded, so implicit-template inference may use call sites anywhere in the
expanded source; there are no module boundaries.

Transform template lists accept one or more envelope entries, so generic binding envelopes can be
spelled directly in transform position (e.g. `[array<i32>] values{...}`, `[map<i32, i32>] pairs{...}`).
Trait constraints are also encoded as transforms on definitions (e.g. `[Additive<i32>]`, `[Indexable<array<i32>,
i32>]`);
they follow the same transform-list grammar and are validated during semantic analysis.

The CLI supports `--dump-stage=pre_ast|ast|ast-semantic|ir` to emit the text after import expansion/text transforms,
the parsed AST, the post-semantics canonicalized AST (after semantic rewrites/inference), or the IR view respectively.
`--dump-stage` exits before lowering/emission. Text
transforms are configured via `--text-transforms=<list>` (the default list is `collections`, `operators`,
`implicit-utf8`), semantic transforms via `--semantic-transforms=<list>` (default: `single_type_to_return`), and
`--transform-list=<list>` is
an auto-deducing shorthand that routes each transform name to its declared phase (text or semantic);
ambiguous names are errors. `--no-text-transforms`, `--no-semantic-transforms`, or `--no-transforms`
disable transforms.

Planned dump-stage evolution for the semantics/lowering boundary:
- `ast-semantic` remains the current post-semantics public dump and is still AST-shaped.
- `semantic-product` now sits between `ast-semantic` and `ir`, exposing lowering-facing resolved facts without
  requiring tooling to infer them from the canonicalized AST.
- `ir` remains the first backend-facing dump after that semantic-product boundary.

Current semantic-product dump requirements:
- Deterministic ordering for modules, definitions, bindings, and diagnostics.
- Direct exposure of lowering-facing facts such as resolved call targets, binding/result types, effects/capabilities,
  struct/layout metadata, and provenance handles.
- No attempt to replace syntax-oriented dumps; syntax-faithful structure remains owned by `ast` / `ast-semantic`.

Planned pipeline-facing semantic-product conformance requirements:
- Pipeline-facing tests should verify the relationship between `ast-semantic`, the semantic-product stage, and
  `ir`, rather than treating any one of them as a substitute for the others.
- Semantic-product golden tests should stay narrow and formatter-focused; broader compile-pipeline C++/VM/native cases
  should prove that lowering consumes published semantic-product facts.
- Lowering-facing snapshot assertions that are currently expressed through AST-shaped helpers should migrate either to
  the semantic-product dump or to those pipeline-facing conformance cases.

Use `--emit=ir` to write serialized PSIR bytecode to the output path after semantic validation.

## 2. Lexical Structure

### 2.1 Identifiers

- Base identifier: `[A-Za-z_][A-Za-z0-9_]*`
- Slash path: `/segment/segment/...` where each segment is a base identifier.
- Identifiers are ASCII only; non-ASCII characters are rejected by the parser.
- Reserved keywords: `auto`, `mut`, `return`, `import`, `namespace`, `true`, `false`, `if`, `else`, `loop`, `while`,
  `for`.
- Reserved keywords may not appear as identifier segments in slash paths.

### 2.2 Whitespace and Comments

- Whitespace separates tokens but is otherwise insignificant.
- Statements are separated by whitespace/newlines; there is no line-based parsing.
- Commas and semicolons are treated as whitespace separators and are ignored by the parser outside numeric literals.
- Line comments (`// ...`) and block comments (`/* ... */`) are supported and ignored by the lexer (treated as
  whitespace).
- Text transforms also treat comments as opaque spans; operator/collection rewrites never run inside comments.

### 2.3 Literals

- Integer literals:
  - Optional leading `-` is part of the literal token (e.g. `-1i32`).
  - Decimal and hex forms are accepted (`0x` / `0X` prefix for hex).
  - `i32`, `i64`, `u64` suffixes required unless `implicit-i32` is enabled (default).
  - `_` may appear between two digits of the integer part as a digit separator and is ignored for value
    (`1_000_000`, `0xFF_FFu64`). A comma is never part of a literal: it always separates arguments.
  - Examples: `0i32`, `42i64`, `7u64`, `-1i32`, `0xFFu64`, `1_000i32`.
- Float literals:
  - Optional leading `-` is part of the literal token.
  - Decimal forms with optional exponent `e`/`E` are accepted.
  - `_` may appear between two digits of the integer part as a digit separator; it is not allowed in the fractional
    or exponent parts.
  - `f32` or `f64` suffixes are accepted; when omitted, the literal defaults to `f32`. Canonical form uses `f32`/`f64`.
  - Single-letter `f` suffix is accepted and treated as `f32`.
  - Examples: `0.5f32`, `1.0f32`, `2.0f64`, `1e-3f64`, `1f`, `1.5f`.

Type aliases:
- No implicit width aliases; use explicit `i32`, `i64`, `u64`, `f32`, `f64`.
- A named alias for any type is declared with `[alias<Type>] Name() {}` (docs/spec/type-system.md, Type Aliases).
- Software numeric envelopes `integer`, `decimal`, and `complex` are supported in the language spec:
  - `integer` is arbitrary-precision signed integer with exact arithmetic (no overflow/wrapping).
  - `decimal` is arbitrary-precision floating with fixed 256-bit precision and deterministic round-to-nearest-even
    semantics.
  - `complex` is a pair of `decimal` values (`real`, `imag`) using the same 256-bit precision and rounding rules.
  - These envelopes are software-only; GPU backends reject them, and the current VM/native subset excludes them.
  - Mixed ops between software envelopes and fixed-width envelopes are rejected; use explicit conversion syntax
    (`T{value}`). Conversions are total and deterministic: float -> integer truncates toward zero then clamps to the
    target range (NaN -> 0, +Inf -> max, -Inf -> min), and integer width changes use sign/zero extension on widening and
    two's-complement truncation on narrowing.
  - Naming rationale: `integer`/`decimal`/`complex` model mathematical numbers and deterministic software arithmetic.
    Fixed-width envelopes (`i32`, `i64`, `u64`, `f32`, `f64`) model hardware behavior (modular integer arithmetic and
    IEEE-754 rounding), so they intentionally do not use the math-aligned names.
- Bool literals: `true`, `false`.
- String literals:
  - Double-quoted strings process escapes unless a raw suffix is used.
  - Single-quoted strings are raw and do not process escapes; `raw_utf8` / `raw_ascii` also force raw.
  - Surface form accepts `utf8`/`ascii`/`raw_utf8`/`raw_ascii` suffixes; the `implicit-utf8` text transform appends
    `utf8` to bare strings.
  - **Canonical/bottom-level form uses double-quoted strings with normalized escapes and an explicit `utf8`/`ascii`
    suffix.**
  - `ascii` rejects non-ASCII bytes.
  - Escape sequences in double-quoted strings: `\\n`, `\\r`, `\\t`, `\\\\`, `\\\"`, `\\'`, `\\0`.
  - Any other escape sequence is rejected.
  - To include a single quote, use a double-quoted string or a raw suffix.
  - VM/native backends only support `count`/`at`/`at_unsafe` on string literals or bindings initialized from literals;
    argv-derived strings are print-only.

### 2.4 Punctuation Tokens

The lexer emits punctuation tokens for: `[](){}<>,.=;` and `.`. Commas and semicolons are treated as whitespace
separators by the parser outside numeric literals.

## 3. File Structure

A source file is a list of top-level items:

```
file = { import | namespace | definition | execution }
```

### 3.1 Imports

```
import<"/path", version="1.2.0">
import /std/math/*
import /std/math/sin /std/math/pi
import /ui/*, /util/*
```

`import` brings the public symbols of the referenced path(s) into the current namespace. It also ensures
the referenced sources are loaded into the compilation unit before transforms and inference.
Imports must appear at the top level (not inside `namespace` blocks).
Legacy `include<...>` syntax is not supported. Import roots must be configured
with `--import-path` (or `-I`); `--include-path` is not supported.

- `import<...>` loads source packages from the import path. Entries may be quoted strings or slash paths.
  Multiple paths may be listed in a single import; version selection follows `docs/PrimeStruct.md` and is optional.
  Whitespace is allowed between `import` and `<` and around `=` in the `version` attribute. Paths (or any parent
  folders) prefixed with `_` are private and rejected by the import resolver.
- `import /foo/*` brings the immediate **public** children of `/foo` into the root namespace (e.g., `import /std/math/*`
  allows `sin(...)` as shorthand for `/std/math/sin(...)`).
- `import /foo/bar` brings a single **public** definition or builtin by its final segment; importing a non-public
  definition is a diagnostic.
- `import /foo` is shorthand for `import /foo/*` (except `/std/math`, which is unsupported without a wildcard or
  explicit name).
- `import /std/math` (without a wildcard or explicit name) is not supported; use `import /std/math/*` or
  `import /std/math/<name>` instead.

Two imports may export the same bare name (`/std/html` and `/std/json` both export `Writer`). That is not an error at
the import: each is still reachable by its full path (`/std/html/Writer`, `/std/json/Writer`). An unqualified use of
the shared name is the error, `import creates name conflict: Writer is exported by /std/html/Writer and
/std/json/Writer; write the full path`. A name that an import shares with a root definition or a builtin stays an
error at the import. There is no import alias or renaming syntax.

Definitions are private by default; add `[public]` to a definition to make it importable. Private definitions remain
callable within the same compilation unit; visibility only affects imports.

Unknown import paths are errors. Imports are resolved after import expansion, and the same syntax is accepted by
`primec`
and `primevm`.

### 3.2 Namespace Blocks

```
namespace foo {
  ...
}
```

Namespaces prefix enclosed definitions/executions with `/foo`. Namespace blocks may be reopened.

The keyword form is surface sugar for the `[namespace]` definition of section 3.3: the parser reads
`namespace foo { ... }` as `[namespace] foo { ... }`, so `--dump-stage ast` shows a `[namespace] /foo` definition and
reopened blocks fold into one. Its members keep the path `/foo/member`. An `import` inside a block is skipped by the
parser (the import resolver handles it), and an execution inside a block keeps the `/foo` prefix. The keyword name is
a simple identifier; nested blocks (`namespace a { namespace b { ... } }`) read as `[namespace] /a/b`. A bare call
name never resolves to a namespace definition of an enclosing path; it falls through to the imports.

### 3.3 Namespace Definitions

`[namespace] name { ... }` is a definition whose body holds only definitions. It is the envelope form of a namespace
block: its members get the path `/name/member`, siblings call each other by bare name, and `import /name/*` brings
its `public` members into scope.

```
[namespace]
demo {
  [public, struct] Point() {
    [public i32] x{3i32}
  }
  [return<i32>] one() { return(7i32) }
  [public, return<i32>] two() { return(plus(one(), 1i32)) }
  [namespace]
  inner {
    [public, return<i32>] three() { return(3i32) }
  }
}

[return<int>]
main() {
  return(plus(/demo/two(), /demo/inner/three()))
}
```

Rules:
- A namespace definition has no parameters, template list or `return`; a binding or statement in its body is a
  diagnostic. It is not callable and not a type, its members get no implicit `this`, and it lowers to nothing.
- Definitions with `namespace` at one path are one namespace: the parser folds them into the first, in source order,
  with their transform lists joined (`--dump-stage ast` shows one `[namespace] /demo`).
- A namespace definition may share its path with a struct, enum or function only when its list is `namespace` alone.
- The keyword form `namespace foo { ... }` is sugar for this definition (section 3.2).

## 4. Grammar (EBNF-style)

This grammar describes surface syntax before text-transform rewriting.

```
file           = { top_item } ;

top_item       = import_decl | definition | execution ;

import_decl          = "import" ( import_source_list | import_path_list ) ;
import_source_list   = "<" import_source_entry { [ "," | ";" ] import_source_entry } ">" ;
import_source_entry  = import_source_path | "version" "=" import_source_string ;
import_source_string = quoted_string ;
import_source_path   = quoted_string | slash_path ;
import_path_list     = import_path { [ "," | ";" ] import_path } ;
import_path          = slash_path [ "/*" ] ;

definition     = canonical_definition | post_params_definition ;
execution      = transforms_opt call ;

canonical_definition = envelope body_block ;
post_params_definition = name template_param_opt params "[" transform_list "]" body_block ;

envelope       = transforms_opt name template_param_opt params_opt ;
params_opt     = params | /* empty */ ;

transforms_opt            = [ "[" transform_list "]" ] ;
transform_list            = transform_entry { transform_entry } ;
transform_entry           = transform_item | text_group | semantic_group ;
text_group                = "text" "(" text_transform_list ")" ;
semantic_group            = "semantic" "(" semantic_transform_list ")" ;
text_transform_list       = text_transform_item { [ "," | ";" ] text_transform_item } ;
semantic_transform_list   = semantic_transform_item { [ "," | ";" ] semantic_transform_item } ;
transform_item            = identifier template_opt args_opt ;
text_transform_item       = identifier template_opt text_args_opt ;
semantic_transform_item   = identifier template_opt args_opt ;
text_args_opt             = [ "(" text_arg_list_opt ")" ] ;
text_arg_list_opt         = [ text_arg { [ "," | ";" ] text_arg } ] ;
text_arg                  = identifier | literal ;
// Commas and semicolons between transforms are allowed but not required.
// Commas and semicolons in template/parameter/argument lists are optional separators with no semantic meaning.
// Transform template args accept one or more envelope entries.
// Text transform argument lists accept only identifiers or literals (no nested envelopes).
// Semantic transform argument lists accept full forms.
// Definitions may omit an empty parameter list; the parser treats it as (). Executions still require parentheses.
// The special transform groups `text(...)` and `semantic(...)` accept a list of transforms instead.

template_opt   = [ "<" template_list ">" ] ;
template_list  = template_arg { [ "," | ";" ] template_arg } ;
// Commas and semicolons inside template lists are optional separators with no semantic meaning.
template_arg   = envelope_ref | unsigned_integer_literal ;
envelope_ref   = identifier [ "<" template_arg { [ "," | ";" ] template_arg } ">" ] ;
template_param_opt  = [ "<" template_param_list ">" ] ;
template_param_list = template_param { [ "," | ";" ] template_param } ;
template_param      = identifier [ "..." ] ;
// Definition and struct declarations use template_param_opt. At most one
// `...` type-pack parameter is supported, and it must be final.

params         = "(" param_list_opt ")" ;
param_list_opt = [ param { [ "," | ";" ] param } ] ;
param          = binding ;

body_block     = "{" stmt_list_opt "}" ;

stmt_list_opt  = [ stmt { stmt } ] ;
stmt           = binding | form ;

binding        = transforms_opt name template_opt binding_init_opt ;

binding_init_opt = [ value_block ] ;

args           = "(" arg_list_opt ")" ;
args_opt       = [ "(" arg_list_opt ")" ] ;
arg_list_opt   = [ arg { [ "," | ";" ] arg } ] ;
arg            = labeled_arg | form ;
labeled_arg    = "[" identifier "]" form ;

form           = literal
               | name
               | call
               | execution
               | brace_ctor
               | index_form
               | definition
               | if_form
               | loop_form
               | while_form
               | for_form ;

call           = name template_opt args body_args_opt ;
name           = identifier | slash_path ;

brace_ctor     = name template_opt value_block ;

index_form     = form "[" form "]" ;

if_form        = "if" "(" form ")" block_if_body [ "else" block_if_body ] ;
block_if_body  = "{" stmt_list_opt "}" ;

loop_form      = transforms_opt "loop" "(" form ")" block_if_body ;
while_form     = transforms_opt "while" "(" form ")" block_if_body ;
for_slot       = binding | form ;
for_form       = transforms_opt "for" "(" for_slot for_slot for_slot ")" block_if_body ;

body_args_opt  = [ "{" stmt_list_opt "}" ] ;
value_block    = "{" stmt_list_opt "}" ;

literal        = int_lit | float_lit | bool_lit | string_lit ;
```

Notes:
- `binding` reuses the Envelope; it becomes a local declaration.
- `execution` is a call-style form (optionally prefixed by transforms) with mandatory parentheses and no body block.
  Definitions require a body block.
  - AST mapping: `foo()` parses as a call-style execution and lowers to the canonical envelope `foo() { }` with an
    implicit empty body.
- Definitions may use post-parameter transform placement (`name(...) [transforms] { ... }`) in surface syntax. The
  parser rewrites this to canonical prefix form (`[transforms] name(...) { ... }`) before semantic validation and
  lowering.
- Post-parameter transform placement is definition-only and requires the transform list to be followed by a definition
  body. `name[]() { ... }` is rejected.
- `form` includes surface `if` blocks, which are rewritten into canonical calls.
- Surface `if(cond) { ... }` (without `else`) is allowed only in statement position; using it where a value/form result
  is required is a diagnostic.
- `execution` is valid anywhere a form is allowed, so transform-prefixed calls can appear inside bodies and argument
  lists.
- Definition order does not affect name resolution: calls may reference definitions that appear later in the same file
  or namespace. Resolution runs after import expansion and namespace expansion; unresolved names are diagnostics.
- Return transforms may name struct definitions; functions can return struct values, and the return type may be inferred
  from struct constructor/value returns or `return<auto>`.
- Commas and semicolons are treated as whitespace separators in transform lists and item lists; trailing separators are
  allowed.
- Example mixed separators:
  - `array<i32; i64  u64>`
  - `call(a, b; c  d)`
  - `[text(operators; collections, implicit-utf8)]`
- Calls may include a trailing body block (`foo(args) { ... }`) that becomes a list of body arguments on the call
  envelope.
- `loop`, `while`, and `for` are special surface forms that accept a body block and are rewritten into canonical calls.
- Canonical control-flow calls use definition envelopes as arguments (e.g., `if(cond, then() { ... }, else() { ... })`).
  Envelope names in this position are for readability only; any name is accepted and ignored by the compiler.
- `loop`, `while`, and `for` may be prefixed by transforms; `[shared_scope]` marks the loop body scope as shared across
  iterations, initializing loop-body bindings once before the loop begins and keeping them alive for the loop duration.
- Text transforms accept only identifier/literal arguments; semantic transforms may accept full forms. If a text
  transform is given a non-simple argument, it is a diagnostic.
- `brace_ctor` is the only constructor form. `Type{...}` in value positions maps positional/labeled entries to
  constructor fields. `Type(...)` is an ordinary execution/call and is not constructor syntax. In statement position,
  `name{...}` is parsed as a binding unless a surrounding type context makes it a value initializer.
- `block()` with a trailing body block is allowed in any form position; `block{...}` is invalid and parsed as a binding
  or brace constructor.
- `quoted_string` in `import<...>` declarations is a raw quoted string without suffixes.
- Placement transforms `[stack]`, `[heap]`, and `[buffer]` are reserved and rejected by the compiler.
- Recursive struct layouts (structs containing themselves by value, directly or indirectly) are rejected.

## 4A. Draft Variadic Pack Proposal (Parser/Semantics Implemented)

This appendix records the canonical model for variadic user-defined calls. Parser/canonicalization, call-binding
semantics, spread-aware binding into trailing packs, and the read-only body API are now implemented. Backend/runtime
materialization is partial; add a concrete TODO only for a newly reproduced unsupported element kind or runtime
materialization regression.

### 4A.1 Surface forms

```
collect(values...) { ... }
collect([string] values...) { ... }
forward(values...) { return(collect(values...)) }
```

- `name...` in parameter position is surface sugar for a trailing variadic pack parameter.
- `expr...` in call-argument position is surface sugar for pack expansion.

### 4A.2 Canonical parser form

The canonical parser form keeps all meaning in the envelope system:

```
collect<__pack_T>([args<__pack_T>] values) { ... }
forward<__pack_T>([args<__pack_T>] values) { return(collect<__pack_T>([spread] values)) }
```

- `args<T>` is the pack envelope.
- `[spread]` is the explicit canonical spread marker on an argument expression.
- No raw `...` survives below surface syntax.

### 4A.3 Concrete envelope form after monomorphisation

```
[return<vector<i32>>]
collect__i32([args<i32>] values) {
  return(vector__i32([spread] values))
}

[return<void>]
main() {
  [vector<i32>] xs{collect__i32(1i32, 2i32, 3i32)}
}
```

Bottom-level form therefore has:
- no templates,
- no `auto`,
- no semantic meaning attached to bare identifier spelling,
- one ordinary parameter whose envelope is `args<T>`.

### 4A.4 Current semantic restrictions and remaining body API

- At most one `args<T>` parameter per definition.
- The `args<T>` parameter must be last.
- `args<T>` is homogeneous.
- Named arguments bind only fixed parameters, never the `args<T>` parameter directly.
- At most one spread argument per call in the first slice, and it must appear in the final positional slot.
- Trailing positional arguments bind to the `args<T>` parameter after all fixed parameters have been satisfied.
- A final spread argument only binds to a trailing `args<T>` parameter; otherwise validation rejects it
  deterministically.
- A spread argument must evaluate to an existing `args<T>` value, and forwarding that pack also feeds omitted
  element-type inference for the callee's trailing variadic parameter.
- `count(values)`, `values.count()`, `values[index]`, `at(values, index)`, `values.at(index)`, and
  `values.at_unsafe(index)` are available on `args<T>` parameters.
- Backend/runtime materialization for concrete `args<T>` parameters and their read-only body API is now present in the
  legacy C++ emitter (including final-spread forwarding into a trailing variadic slot). IR-backed VM/native lowering
  now covers direct numeric/bool/string pack materialization, pure final-spread forwarding of an existing pack, and
  mixed explicit-prefix + final-spread rebuilding from known-size numeric/bool/string packs, including indexed
  downstream string helpers. Struct packs now also materialize for direct calls plus pure/mixed forwarding across
  `count(...)`, checked/unchecked indexed access, and downstream field/helper resolution. `Result<T, Error>` packs now
  preserve indexed `Result.why(...)` and `?` behavior across direct, pure-spread, and mixed-forwarded IR-backed
  materialization, status-only `Result<Error>` packs preserve indexed `Result.error(...)` and `Result.why(...)`
  behavior across those same forwarding modes, `FileError` packs preserve indexed downstream `why()` mapping across
  those same forwarding modes, `Reference<FileError>` packs preserve indexed downstream `dereference(...).why()`
  mapping across those same forwarding modes, and `Pointer<FileError>` packs preserve indexed downstream
  `dereference(...).why()` mapping across those same forwarding modes. `File<Mode>` packs preserve indexed downstream
  file-handle method access, `Reference<File<Mode>>` packs preserve indexed downstream `dereference(...).write*` /
  `flush()` access, `Pointer<File<Mode>>` packs preserve indexed downstream `dereference(...).write*` / `flush()`
  access, `Buffer<T>` packs preserve indexed downstream `buffer_load(...)` and `buffer_store(...)` on the IR/VM GPU
  path, `Reference<Buffer<T>>` packs preserve indexed downstream `buffer_load(dereference(...), ...)` and
  `buffer_store(dereference(...), ...)` on that same IR/VM GPU path, `Pointer<Buffer<T>>` packs preserve indexed
  downstream `buffer_load(dereference(...), ...)` and `buffer_store(dereference(...), ...)` on that same IR/VM GPU
  path, and `array<T>`, `Reference<array<T>>`, `Pointer<array<T>>`, `vector<T>`, `Reference<vector<T>>`,
  `Pointer<vector<T>>`,
  empty/header-only `soa<T>`, `Reference<soa<T>>`, `Pointer<soa<T>>`, `map<K, V>`,
  `Reference<map<K, V>>`, plus `Pointer<map<K, V>>`
  packs preserve indexed downstream `count()` resolution across those
  same forwarding modes, `vector<T>` packs also preserve indexed downstream `capacity()` plus statement-mutator
  resolution, borrowed/pointer array and vector packs preserve explicit indexed `dereference(...)`
  receiver wrappers for downstream checked/unchecked access, and borrowed/pointer vector packs preserve that same
  indexed `capacity()` and statement-mutator surface through explicit `dereference(...)` receiver wrappers, those same
  value, borrowed, and pointer map packs preserve indexed downstream
  `tryAt(...)` payload-kind inference for `auto` bindings, `Pointer<map<K, V>>` packs also preserve indexed downstream
  `contains()` / `at()` /
  `at_unsafe()` lookup access, and borrowed/pointer map packs preserve that same count and lookup surface through
  explicit indexed `dereference(...)` receiver wrappers. Scalar `Pointer<T>` plus scalar `Reference<T>` packs preserve
  indexed downstream
  `dereference(...)` and struct `Pointer<T>` plus struct `Reference<T>` packs preserve indexed downstream
  field/helper access; other unsupported non-string element support remains a separate follow-up slice.

## 5. Desugaring and Canonical Core

The compiler rewrites surface forms into canonical call syntax. The core uses prefix calls:

- Operator and control-flow sugar are applied by text transforms and parser sugar before semantic analysis.
  The exact whitespace sensitivity of text transforms is defined by the active transform set (see design doc).

- `return(value)` / `return()` are the only return forms; parentheses are always required.
- Control flow: `if(condition, then() { ... }, else() { ... })` in canonical call form.
  - Signature: `if(Envelope, Envelope, Envelope)`
  - 1) must evaluate to a boolean (`bool`), either a boolean value or a function returning boolean
  - 2) must be a definition envelope; its body yields the `if` result when the condition is `true`
  - 3) must be a definition envelope; its body yields the `if` result when the condition is `false`
  - Surface `if(cond) { ... } else { ... }` is accepted in any form position (including statement lists and call
    arguments) and is rewritten into canonical `if(...)` by wrapping the two bodies as definition envelopes
    (`then() { ... }` / `else() { ... }`).
  - Surface `if(cond) { ... }` (no `else`) is statement-only sugar and rewrites to
    `if(cond, then() { ... }, else() { })`.
  - Evaluation is lazy: the condition is evaluated first, then exactly one of the two definition bodies is evaluated.
- Loops:
  - `loop(count) { ... }` rewrites to `loop(count, do() { ... })`.
  - `while(cond) { ... }` rewrites to `while(cond, do() { ... })`.
  - `for(init cond step) { ... }` rewrites to `for(init, cond, step, do() { ... })`; commas/semicolons are optional
    separators.
  - Envelope names are ignored (`do() { ... }` and `body() { ... }` are equivalent in the loop body position).
  - Bindings are allowed in any `for` slot; `cond` must evaluate to `bool`.
- `repeat(count) { ... }` is a statement-only builtin; `count` accepts integer or `bool`, and non-positive counts skip
  the body.
- Operators are rewritten into calls:
  - Binary operators allow optional whitespace around the operator token (e.g., `a = b`, `a= b`, `a =b`), but the
    operator token itself is still contiguous (`==` cannot be written as `= =`).
  - Precedence matches conventional rules: `*`/`/` bind tighter than `+`/`-`, comparisons bind tighter than `&&`/`||`,
    and assignment (`=`) is the lowest precedence and right-associative.
  - `a + b` -> `plus(a, b)`
  - `a - b` -> `minus(a, b)`
  - `a * b` -> `multiply(a, b)`
  - `a / b` -> `divide(a, b)`
  - `a = b` -> `assign(a, b)`
  - `++a` / `a++` -> `increment(a)`
  - `--a` / `a--` -> `decrement(a)`
  - `a == b` -> `equal(a, b)`
  - `a != b` -> `not_equal(a, b)`
  - `a > b` -> `greater_than(a, b)`
  - `a < b` -> `less_than(a, b)`
  - `a >= b` -> `greater_equal(a, b)`
  - `a <= b` -> `less_equal(a, b)`
  - `a && b` -> `and(a, b)`
  - `a || b` -> `or(a, b)`
  - `!a` -> `not(a)`
  - `&a` -> `location(a)`
  - `*a` -> `dereference(a)`
- Operator compatibility rules (validated after desugaring):
  - Arithmetic operators (`plus`, `minus`, `multiply`, `divide`, `negate`, `increment`, `decrement`) require numeric
    operands (`i32`, `i64`, `u64`, `f32`, `f64`). `negate` rejects unsigned operands. Mixed signed/unsigned operands
    are rejected, as are mixed integer/float operands.
  - Draft matrix/quaternion operators follow an explicit compatibility matrix with no implicit conversions:
    `plus`/`minus` require matching envelopes, `multiply` allows scalar scale + matrix/vector + matrix/matrix +
    quaternion/quaternion + quaternion/`Vec3`, and `divide` allows only composite-by-scalar. `Vec2`/`Vec3`/`Vec4`
    follow the same shape rules: `plus`/`minus` of two vectors of one type, `multiply` with a scalar on either side,
    and `divide` of a vector by a scalar.
  - Pointer arithmetic is only defined for `plus`/`minus` with a pointer on the left and an integer offset on the
    right (`i32`, `i64`, `u64`). Pointer + pointer is rejected, and a pointer on the right is rejected.
  - Comparisons (`greater_than`, `less_than`, `greater_equal`, `less_equal`, `equal`, `not_equal`) accept
    numeric/bool/string operands. String comparisons require both operands to be strings. Numeric/bool comparisons
    reject mixed signed/unsigned operands and mixed integer/float operands. `bool` participates as signed `0/1`, so
    `bool` with `u64` is rejected as mixed signedness while `bool` with signed ints is allowed.
- Collection literals (via the `collections` text transform) are constructor forms:
  - `array<T>{...}` / `array<T>[...]`
  - `vector<T>{...}` / `vector<T>[...]`
  - `soa<T>{...}` / `soa<T>[...]`
  - Map construction is stdlib helper resolution rather than a compiler-owned collection literal. Prefer
    `/std/collections/map/map<K, V>(key1, value1, ...)` or
    `/std/collections/map/map<K, V>(/std/collections/map/entry<K, V>(key, value))`;
    bare helper aliases are import-surface dependent.
  - The text transform preserves brace construction and normalizes array/vector/SoA bracket aliases to braces;
    retained call-shaped collection forms are compatibility helpers.
- `/std/math/*` builtins include the core set (`abs`, `sign`, `min`, `max`, `clamp`, `saturate`, `lerp`, `pow`, `sqrt`,
  `sin`, `cos`, etc.) plus `floor`, `ceil`, `round`, `trunc`, `fract`, `is_nan`, `is_inf`, and `is_finite`.
- Math builtin operand rules:
  - `abs`, `sign`, and `saturate` accept numeric operands (`i32`, `i64`, `u64`, `f32`, `f64`).
  - `min`, `max`, `clamp`, `lerp`, and `pow` accept numeric operands but reject mixed signed/unsigned or mixed
    integer/float operands.
  - Integer `pow` requires a non-negative exponent; VM/native backends abort on negative exponents (stderr + exit code
    `3`), and the C++ emitter mirrors this behavior.
  - All remaining `/std/math/*` builtins require float operands. `atan2`, `hypot`, and `copysign` take two float
    operands, while `fma` takes three float operands.
  - Scalar math builtins remain scalar-only unless a builtin explicitly documents vector/matrix/quaternion overloads.
- Method calls:
  - `value.method(args...)` is parsed as a method call and later rewritten to the method namespace form
    `/<envelope>/method(value, args...)`, where `<envelope>` is the envelope name associated with `value`.
    Parentheses are required after the method name.
  - Method calls may include template arguments: `value.method<T>(args...)`.
- Indexing:
  - `value[index]` -> `at(value, index)` (safe indexing)
  - `value.at(index)` is equivalent to `value[index]` and rewrites to `at(value, index)`.
  - `value.at_unsafe(index)` rewrites to `at_unsafe(value, index)`.

The canonical core is what semantic validation and IR lowering consume.

## 6. Definitions and Executions

### 6.1 Definitions

```
[return<i32> effects(io_out)]
main() {
  return(0i32)
}
```

- Definitions may have a body block with statements.
- Transform list on the definition declares return envelope and effects.
- A definition may omit a return transform or use `return<auto>`; the compiler infers the return envelope from
  all return paths. If all return paths yield no value, `return<auto>` resolves to `return<void>`. Conflicting
  return types are a diagnostic.
  Return `auto` participates in implicit-template inference; if constraints resolve to a concrete envelope the
  definition becomes monomorphic.

### 6.2 Executions

```
execute_task([count] 2i32)
```

- Executions are call-style constructs with mandatory parentheses and no body.
- Executions may be prefixed with a transform list (e.g., `[effects(io_out)] log()`).
- Executions are parsed and validated but not emitted by the current C++ emitter.

### 6.3 Procedural Compile-Time Genericity

Procedural compile-time genericity makes type-level work read like ordinary
PrimeStruct execution. The implemented local generated-type surface lets a
generic definition bind compile-time type facts, define an implementation-local
struct from those facts, construct that struct with braces, and return a value
whose type is still known to the caller.

The source model for local generated types is:

```prime
[return<T>]
left_from_pair<T>([T] left, [T] right) {
  [type] LeftT { typeof<left> }
  [type] RightT { typeof<right> }

  [struct] PairT {
    [LeftT] first
    [RightT] second
  }

  [PairT] pair { PairT{[first] left, [second] right} }
  return(pair.first)
}
```

Rules:
- `<...>` is the compile-time argument channel. Existing explicit templates are
  compile-time arguments to definitions and calls; compile-time primitives such
  as `typeof<left>` use the same channel.
- Definition and struct declarations may reserve one heterogeneous type-pack
  parameter using final `Ts...` syntax, such as `tuple<T, Ts...>`. Pack
  parameters are distinct from ordinary template parameters in AST and
  semantic-product metadata. Pack binding records zero, one, or multiple
  trailing type arguments in source order on the generated specialization.
- Struct fields may expand a bound type pack with `[Ts...] values`, or a mapped
  wrapper with `[Wrapper<Ts>...] name` (for example `[public mut SoaColumn<Ts>...] columns`).
  During monomorphization the expansion is replaced by ordinary stored fields named
  `__pack_values_0`, `__pack_values_1`, etc. (or `__pack_columns_0`, etc.). A
  zero-length pack contributes no fields. Pack-expanded fields participate in
  brace construction, field type validation, layout, and semantic-product field
  metadata like ordinary fields. Bare pack-expanded field declarations do not
  accept field modifiers or default initializers. Helper parameters and
  helper-local declarations may also expand a bound type pack with `[Ts...] name`
  (parameters may include qualifiers such as `[move Ts...] items`); helper-local
  expansion follows ordinary omitted-initializer rules for each expanded concrete
  binding. Return/type envelopes and call template argument lists may use `Ts...`
  to splice the bound pack into nested concrete template arguments.
- Compile-time pack queries and unrolling: `pack_count<Ts...>()` resolves to the
  `i32` length of the bound pack `Ts...` during monomorphization.
  `ct_for<Index, Ts...>() { ... }` (and `ct_for<Index>(pack_count<Ts...>()) { ... }`)
  unrolls its body once per pack element with `Index` substituted as `0`, `1`, ...,
  `N - 1` inside scoped `block() { ... }` statements so `Ts[Index]` and
  `pack_at<Index, stem>(receiver)` / `pack_at<Index, stem>()` specialize cleanly.
- `(...)` is the runtime argument channel. A form may have compile-time
  arguments, runtime arguments, both, or neither.
- A bare `name` in command or value position resolves to exactly one visible
  entity. If that entity is a local stack value, the form reads it. If it is a
  zero-argument definition, the form executes it and uses its result. If both a
  stack value and callable are visible under the same name, or if no unique
  entity can be selected, semantic validation rejects the source.
- Compile-time type locals, runtime locals, and visible zero-argument
  definitions share the same local namespace for bare-name resolution. A
  function, stack value, type local, or generated type cannot reuse a name that
  is already visible in that namespace.
- `[type] Name { expr }` is a compile-time local binding whose value is a type
  fact. Type locals may be used in later type-envelope positions in the same
  scope, including fields of generated local struct definitions.
- `typeof<symbol>` is a compile-time primitive that resolves `symbol` through
  the same lexical/semantic name-resolution rules as ordinary forms and
  produces the concrete type of the selected value or parameter.
- Local generated type definitions such as `[struct] PairT { ... }` are nominal
  types scoped to the enclosing definition specialization. Their generated
  paths must be deterministic so diagnostics, semantic-product dumps, and IR
  names stay stable across repeated builds and import order.
- Local generated types cannot escape as the public return or parameter type of
  the enclosing function because callers cannot name them. A function may
  construct and use a local generated type internally, then return a value whose
  type is known through ordinary inference or an explicit return envelope.
- A returnable `make_pair(left, right)`-style helper must construct a
  caller-visible generic type such as `Pair<LeftT, RightT>`, or use a future
  explicit export/name mechanism. It cannot return a function-local
  `[struct] PairT` directly.
- Procedural compile-time genericity must desugar before IR lowering so the
  canonical lowering-facing program still contains no `auto`, unresolved
  compile-time type locals, or unspecialized generated types.

This model intentionally keeps ordinary templates source-compatible while
letting generic code express type computation as a sequence of named
compile-time facts.

A returnable pair helper should use a caller-visible generic shape:

```prime
[struct] Pair<LeftT, RightT> {
  [LeftT] first
  [RightT] second
}

make_pair(left, right) {
  [type] LeftT { typeof<left> }
  [type] RightT { typeof<right> }

  return(Pair<LeftT, RightT>{[first] left, [second] right})
}
```

Planned requirement transforms extend that model with readable compile-time
predicates through the forced compile-time `require<...>` form:

```prime
[require<typeof<left> == i32, typeof<right> == i32>]
add(left, right) {
  return(left + right)
}
```

Capability and trait checks use the same single transform:

```prime
[require<typeof<left> == typeof<right>, meta.has_trait<typeof<left>>(Additive)>]
add_same(left, right) {
  return(left + right)
}
```

Requirement rules:
- Requirements and contracts are definition transforms, not body statements or
  standalone compile-time commands. They live with the callable signature, run
  during semantic validation before final IR lowering, and publish facts rather
  than ordinary values visible to the function body.
- `require<...>` is forced compile-time requirement syntax. It participates in
  specialization and overload viability and never emits runtime code. A
  predicate that cannot be evaluated from compile-time facts is a diagnostic or
  a non-viable constrained candidate.
- `require(...)` is contract syntax over values. The compiler first tries to
  prove the predicate from semantic facts; when that fails and the expression
  is pure and runtime-checkable, lowering emits a deterministic runtime
  precondition check. A contract that is neither provable nor
  runtime-checkable is rejected.
- A definition has at most one `require<...>` transform and at most one
  `require(...)` transform. Multiple predicates for the same phase are written
  as comma-separated entries inside that transform, not as repeated transforms.
  Repeating the same phase is rejected with a diagnostic that asks the user to
  combine predicates into one matching `require` transform.
- The source predicate language favors readable expressions. During
  canonicalization, readable type predicates rewrite into builtin compile-time
  predicates; for example `typeof<left> == i32` rewrites to a form such as
  `/std/meta/type_equals<typeof<left>, i32>()` before semantic validation.
  `typeof<left>` is the compile-time type query because it uses the
  compile-time argument channel. `typeof(left)` remains an ordinary runtime
  call-shaped expression and is not a compile-time requirement primitive.
- The v1 predicate grammar is deliberately narrow: equality, inequality,
  comma-separated conjunction through `require<...>`, builtin predicate calls,
  user-defined compile-time predicates, and simple comparisons over
  compile-time values such as `N > 0`. General boolean expression algebra is
  deferred until the semantic-product fact model is stable.
- Builtin predicate family names start under `/std/meta/*`:
  - `/std/meta/type_equals<A, B>()` and
    `/std/meta/type_not_equals<A, B>()`.
  - `/std/meta/has_trait<T>(Trait)` and
    `/std/meta/supports_call<Args..., ResultT>(name)`.
  - `/std/meta/can_construct<T, Args...>()`, `/std/meta/can_copy<T>()`, and
    `/std/meta/can_move<T>()`.
  - `/std/meta/has_field<T>(name)`, `/std/meta/field_type_equals<T, name, U>()`,
    and `/std/meta/has_member<T>(name)`.
  - `/std/meta/value_equals<A, B>()`, `/std/meta/value_not_equals<A, B>()`,
    `/std/meta/value_less<A, B>()`, `/std/meta/value_less_equal<A, B>()`,
    `/std/meta/value_greater<A, B>()`, and
    `/std/meta/value_greater_equal<A, B>()`.
  The implemented capability slice evaluates `has_trait` for
  `Additive`/`Multiplicative`/`Comparable`/`Indexable`, named
  `supports_call`, exact positional `can_construct`, explicit lifecycle
  `can_copy`/`can_move`, visibility-aware `has_field`/`has_member`, and
  compile-time integer `value_*` equality and ordering predicates.
  The compile-time host can answer these canonical `/std/meta/*` predicates
  from published semantic requirement facts with deterministic success,
  unsatisfied, and invalid-evaluation results. `field_type_equals` remains
  deferred.
  User-defined requirement predicates use the same compile-time execution model
  and return ordinary `bool` at the source level; semantic validation wraps
  `true` and `false` into typed requirement facts.
- Contract-form `require(...)` is restricted to pure, deterministic predicates
  that can be proven from semantic facts or checked at runtime. It may read
  parameters, constants, `count(...)`, and other safe value facts, but may not
  allocate, mutate, perform IO, spawn tasks, or depend on backend-only effects.
  Successful contracts publish assumed body facts for downstream consumers.
- Builtin predicates live under `/std/meta/*`. Readable requirement syntax may
  canonicalize to those helpers or compiler-recognized facts, but user code
  should not define public helpers that collide with `/std/meta/*` names.
- Reflection predicates obey normal visibility. A requirement outside a type's
  visibility boundary cannot observe private fields or members unless a future
  privileged reflection mode explicitly authorizes that access.
- User-defined predicates distinguish `false` from invalid evaluation. A
  predicate that returns `false` makes the requirement fail; a predicate that
  cannot be evaluated because its body is invalid, unsupported, effectful
  without permission, or missing a compile-time fact is a hard diagnostic.
- The initial implemented user-predicate evaluator accepts pure predicates with
  no runtime parameters and a literal source `bool` return body. It publishes
  satisfied facts for `true`, unsatisfied facts for `false`, and invalid
  diagnostics for unsupported bodies, runtime parameters, denied effects,
  unknown predicate definitions, or missing facts.
- The implemented compile-time branch form is
  `ct_if(predicate()) { ... } else { ... }`. Its condition must serialize to
  an existing requirement predicate over concrete type facts. Generic
  definitions may defer `ct_if` branch selection until template
  monomorphization gives the predicate concrete specialized facts. In statement
  position, only the selected branch contributes statements or diagnostics to
  the validated AST. In expression position, return values, local binding
  initializers, and nested expression operands use exactly one selected branch
  value. The discarded branch is still parsed for structural syntax.
  Local generated structs introduced by the selected statement branch receive
  deterministic branch-scoped identities, for example
  `/pick/PairT__ct_if_then_5_5`; selected-branch type and constructor uses are
  rewritten to that identity. Discarded-branch generated definitions and type
  facts are not published to semantic products or IR.
- Requirement and predicate execution runs in a compiler-hosted compile-time VM
  facade. It may share the runtime VM interpreter core for arithmetic, calls,
  branching, and frame mechanics, but it uses a separate `CompileTimeHost` with
  typed compile-time values, semantic facts, `/std/meta/*` intrinsics,
  provenance, budgets, caches, and phase-qualified compile-time effects. The
  shared VM execution kernel keeps argv, heap allocation, file IO, and print IO
  behind a host interface so compile-time evaluation can include interpreter
  mechanics without pulling in runtime-only helpers or debug adapter state.
  Facade results distinguish success, unsatisfied predicates, invalid
  evaluation, denied effects, budget exhaustion, and internal compiler errors,
  and every non-success result carries semantic provenance for diagnostics.
  Requirement evaluation must not depend on launching `primevm` or on final
  backend IR, because requirements run during semantic validation before final
  lowering is complete. The implementation may use a restricted compile-time
  lowering path or a small CT bytecode/fact evaluator that shares VM pieces.
- Compile-time value results are typed facts, not raw runtime slots. The
  initial value set should include `bool`, integer constants, string literals,
  type facts, symbols, and requirement results. These values have deterministic
  equality, hashing, debug formatting, and provenance handles; unsupported
  runtime-only values reject as invalid evaluation rather than being represented
  as VM `uint64_t` slots.
- Restricted compile-time callable preparation currently builds typed CT
  callable descriptors from published semantic requirement predicate facts for
  builtin `/std/meta/*` predicates. Preparation preserves definition,
  predicate, source, operand, budget, and provenance data, and it rejects
  missing facts, unsupported predicate families, runtime-only operands,
  unsupported operand shapes, and exhausted budgets before execution. Prepared
  callables do not require final backend IR, native/C++ emission, or launching
  `primevm`.
- Compile-time execution is pure unless the enclosing definition declares
  phase-qualified effects with `effects<compiletime>(...)`. Pure compile-time
  helpers may read semantic facts, compile-time arguments, template arguments,
  type/symbol metadata, literal-backed strings, and deterministic source or
  module metadata that semantic validation already loaded. They may use
  arithmetic, comparisons, boolean logic, deterministic branches, and pure
  compile-time helper calls over typed compile-time values.
- Runtime `effects(...)` and compile-time `effects<compiletime>(...)` share
  effect names but authorize different phases. A runtime effect does not
  authorize compile-time host access, and a compile-time effect does not grant
  runtime permission. Phase-qualified compile-time effects are required before
  a helper may consult deterministic host services such as import-graph source
  reads, package metadata, or explicit compile-time diagnostics/tracing; those
  services must provide provenance and cache fingerprints.
- Compile-time evaluation always rejects runtime VM/backend behavior, runtime
  heap allocation, addresses, stack slots, runtime argv/stdin/stdout/stderr,
  debugger state, wall-clock time, randomness, environment variables, process
  state, network state, and unordered host iteration that can affect results.
- Compile-time termination uses independent budgets for callable preparation,
  call depth and recursion edges, evaluator steps, typed value/storage size,
  imported host bytes read by effectful helpers, and diagnostic/provenance
  payload size. Budget exhaustion is reported as invalid evaluation instead of
  falling back to runtime execution.
- Compile-time cache keys include the language/semantic-product version,
  predicate/helper identity, normalized compile-time arguments, canonical
  visible imports sorted by path, semantic facts read with provenance handles,
  active compile-time effects, host-service fingerprints, and evaluator policy
  version. Import order and unordered container iteration cannot change the
  key.
- Compile-time diagnostics use stable categories: `satisfied`, `unsatisfied`,
  `invalid-evaluation`, `denied-effect`, `budget-exhausted`,
  `cache-corrupt-or-version-mismatch`, and `internal-compiler-error`.
  Diagnostics include the predicate/helper path, source span, selected
  specialization, consulted effects, relevant budget category, and the semantic
  facts or host fingerprints that determined the result.
- Failed requirements on a direct call are diagnostics, not C++-style
  substitution failure by accident. A later overload-selection integration may
  use requirements to reject non-viable candidates, but it must preserve
  diagnostics that summarize relevant failed requirements rather than silently
  erasing candidates.
- Requirement-constrained overloads are selected automatically only when one
  candidate is viable. PrimeStruct does not rank viable candidates by
  requirement specificity; ambiguous viable candidates require clearer names or
  import choices.
- Compile-time requirement evaluation is pure by default. Definitions that need
  compile-time IO or other side effects must opt in through explicit
  phase-qualified `effects<compiletime>(...)` transforms on the definition.
  Runtime `effects(...)` and compile-time effects use the same effect
  vocabulary but are interpreted by their own phase; a runtime effect
  annotation does not automatically authorize compile-time IO. Compile-time
  cache keys include predicate/helper identity, compile-time arguments, visible
  imports and semantic facts, active compile-time effects, and the
  language/semantic-product version.
- Current implementation boundary: legacy `[require(...)]` is still accepted
  as transition syntax for compile-time generic requirements. It has no runtime
  fallback today. Specification prose should use `require<...>` for forced
  compile-time requirements and reserve `require(...)` for runtime-capable
  contracts while parser and semantic migration TODOs catch up.
- Generic public examples should use consistent type-parameter names such as
  `T`, `ElemT`, `LeftT`, and `RightT`, plus value-level names such as `N`.

Diagnostic style examples:

```text
error: requirement failed for call to `add_i32`
  --> main.prime:7:10

failed requirement:
  --> main.prime:1:31
   |
1  | [require<typeof<left> == i32, typeof<right> == i32>]
   |                               ^^^^^^^^^^^^^^^^^^^^

facts:
  typeof<left>  = i32
  typeof<right> = f32

help: pass an `i32` value for `right`
```

```text
error: call to `format` is ambiguous
  --> main.prime:11:10

viable candidates:
  /format_number(value)
    requirement passed: is_numeric<typeof<value>>
  /format_integer(value)
    requirement passed: is_integral<typeof<value>>

note: PrimeStruct does not rank candidates by requirement specificity
help: call a more specific name, or expose only one candidate as `format`
```

```text
error: local generated type `PairT` cannot escape `make_pair`
  --> main.prime:10:10

`PairT` is local to this specialization of `make_pair`.
Callers cannot name it as a return type.

help: return a caller-visible generic type such as `Pair<LeftT, RightT>`
```

```text
error: compile-time operation requires effect `file_read`
  --> main.prime:1:10

`file_exists<...>` reads from the host filesystem during compile-time
evaluation.

help: declare the effect on the definition:
      [effects<compiletime>(file_read)]
      [require<file_exists<"schema.prime">>]
      load_schema() { ... }
```

```text
error: requirement failed for `make_buffer<0>`
  --> main.prime:6:10

failed requirement:
  --> main.prime:1:10
   |
1  | [require<N > 0>]
   |          ^^^^^

facts:
  N = 0

help: choose a positive compile-time length
```

### 6.4 Unsafe Scopes

```
[unsafe] block {
  [Reference<i32> mut] b{location(value)}
  assign(b, 3i32)
}
block()
```

- `[unsafe]` is a semantic transform on a definition; the body is an unsafe scope.
- Unsafe scopes may violate `Reference<T>` aliasing rules and allow pointer-to-reference initialization from
  pointer-like expressions (`Pointer<T>`/`Reference<T>` values and pointer arithmetic results) when the pointee type
  matches.
- References created inside an unsafe scope must not escape that scope (return, assign to outer bindings, or store into
  aggregates that outlive the scope).
- `[unsafe] block { ... }` defines a local definition; it executes only when called (`block()`).
- Unsafe definitions may be called from safe code; unsafe does not propagate to the caller when escape rules are
  satisfied.

## 7. Parameters, Arguments, and Bindings

### 7.1 Bindings

```
[i32 mut] count{1i32}
[string] message{"hi"utf8}
```

- A binding is a stack value execution.
- Binding initializers are value blocks. The block is evaluated left-to-right; its resulting value (last item
  or `return(value)`) becomes the initializer value. Use brace constructors when you need to construct a value with
  multiple fields (e.g., `[T] name{T{[left] arg1, [right] arg2}}`). Commas and semicolons are treated as whitespace
  separators. `Type(...)` is a call/execution form, not construction.
- If a local binding omits an initializer, it is a diagnostic unless the binding envelope is a struct type with a
  zero-argument constructor **and** the compiler can prove the construction has no outside effects. In that case the
  initializer is treated as `Type{}` (e.g., `[A] a` -> `[A] a{A{}}`). Struct fields still require explicit initializers.
  - **No outside effects (definition):**
    - Empty effects/capabilities mask (no `effects(...)`/`capabilities(...)`, and no callees with non-empty effects).
    - Writes limited to the newly constructed value (`this`) and local temporaries; writes through pointers/references
      or to non-local bindings are disallowed.
    - Field initializers and helper calls must be effect-free transitively.
    - If the compiler cannot prove these constraints, omitted-initializer bindings are rejected.
- Struct constructors treat non-static field bindings as parameters. Positional and labeled entries map to
  fields; any field not supplied by the constructor uses its field initializer expression. Missing fields without
  initializers are a semantic error (struct fields require initializers).
- **Zero-arg constructor:** exists when every field has an initializer, or when a `Create()` helper exists and
  initializes every field (including `uninitialized<T>` fields via `init`). Field initializers run first, then
  `Create()` runs (if present) and may override field values.
- If the binding omits an explicit envelope annotation, the compiler first tries to infer the envelope from the
  initializer form; if inference fails, it is a diagnostic. Parameters are handled separately.
- For struct fields, omitted envelope annotations follow the same rule (`center{Vec3{...}}` is valid when inference
  resolves one concrete envelope). Field envelopes must be concrete before layout manifest emission; unresolved or
  ambiguous inference is a diagnostic.
- Field visibility tags (`[public]` / `[private]`) default to `public` and control field-access metadata only; they do
  not affect top-level import/export visibility.
- An explicit `auto` envelope on a binding must resolve to a concrete envelope; it does not default to any width.
- `mut` marks the binding as writable; otherwise immutable.

### 7.1A Planned Sum Types and Brace-Only Construction

Algebraic sum types use field-like variant declarations:

```prime
[sum]
Shape {
  [Circle] circle
  [Rectangle] rectangle
  [Text] text
}
```

Each payload variant has a lowerCamelCase variant name and one payload envelope. A sum value has exactly one active
variant at runtime. Unit/no-payload variants use bare lowerCamelCase variant names such as `none` rather than an empty
struct payload workaround. They are parsed, validated, and published in semantic-product sum variant metadata with
`has_payload=false` and an empty payload type. Executable unit construction stores only the active tag. Explicit payload
sum construction uses the same brace-only construction model as structs:

```prime
[Shape] explicitLabeled{[circle] Circle{[radius] 3.4}}
[Shape] explicitPositional{[circle] Circle{3.4}}
[Shape] inferredVariant{Circle{3.4}}
```

The explicit `[variant] payload` form always selects that variant. The inferred form is valid only when the target sum
type is known from context and exactly one variant payload type accepts the constructed payload. If zero variants match,
construction is a type error. If more than one variant matches, construction is ambiguous and the source must use the
explicit `[variant]` form.

```prime
[sum]
Message {
  [Text] title
  [Text] body
}

[Message] bad{Text{"hello"}}          // ambiguous: title and body both accept Text
[Message] ok{[title] Text{"hello"}}   // explicit variant selection
```

Generic sums use the same template syntax as other generic definitions:

```prime
[sum]
Maybe<T> {
  none
  [T] some
}

[sum]
Result<T, E> {
  [T] ok
  [E] err
}

[Maybe<i32>] a{}                  // defaults to first variant because it is unit
[Maybe<i32>] b{none}              // explicit unit variant
[Maybe<i32>] c{[some] 1i32}
[Result<i32, string>] d{[ok] 2i32}
```

Template parameters may appear in payload envelopes. Concrete uses monomorphize before validation, so semantic-product
sum metadata publishes substituted payload type text while preserving source-order variant indices and tag values.
Invalid template arity is diagnosed. Recursive inline payloads such as `Bad<T> { [Bad<T>] again }` are rejected until
recursive sum layout is designed. The stdlib `Maybe<T>` surface consumes this generic substrate, and `/std/result/*`
now exposes imported `Result<E>` and value-carrying `Result<T, E>` sums at the same public path. `Result<E>` has a
unit `ok` variant, an `error(E)` payload variant, default construction to `ok`, and an `ok<E>()` helper; error
construction currently uses explicit sum construction such as `Result<E>{[error] err}`. Typed imported value-carrying
sum locals/returns may use `Result.ok(value)` as an `ok`-variant compatibility initializer on IR-backed VM/native
paths, typed imported value-carrying sum locals/returns may use the `Result.map(result, fn)` and
`Result.and_then(result, fn)` compatibility helpers when the source is a local imported stdlib Result sum or a direct
call returning one, and may use `Result.map2(left, right, fn)` compatibility when both sources are local imported
stdlib Result sums or direct calls returning them. `Result.error(value)` / `Result.why(value)` can inspect the imported
value-carrying sum shape. Legacy
packed status-only `Result<E>` values without the stdlib import remain a compatibility bridge and report a deterministic
diagnostic when used as a `pick` target. `try(...)` semantic validation and semantic-product metadata accept both
`Result<T, E>` and `/std/result/Result<T, E>` value-result spellings. IR-backed `try(...)` can now consume local or
direct-call imported stdlib value-result sums and status-only `Result<E>` sums for
`return<int> on_error<...>` status-code flows by branching on the `ok`/`error` tag, and Result-returning functions can
propagate local or direct-call imported stdlib value-result or status-only sum errors by copying the `error` payload
into the declared return `Result` sum after running the active `on_error` handler. Direct calls that return imported
stdlib value-result or status-only sums can also be consumed through postfix `?` on those same VM/native sum-backed
paths, and dereferenced local
`Reference<Result<T, E>>` / `Pointer<Result<T, E>>` values can feed `try(...)`, `Result.error(...)`, and
`Result.why(...)` when they point at imported stdlib Result sums. IR-backed `Result.error(...)` /
`Result.why(...)` also inspect local, direct-call, and dereferenced local `Reference<Result<E>>` /
`Pointer<Result<E>>` status-only imported sums. The source C++ emitter keeps using a compatibility Result
bridge, but it now preserves nested `Result<T...>` types under `Reference` / `Pointer` and recognizes dereferenced
borrowed Result operands for `try(...)`, `Result.error(...)`, and `Result.why(...)`. Its source C++ Result
storage-width decisions and construction/accessor expression emission are quarantined behind named emitter helpers, and
value-carrying Result storage emits the tagged `ps_result_value` bridge type instead of raw `uint64_t`
return/binding types or legacy `ps_legacy_result_*` helper names. The bridge uses value-qualified tag/error/success
accessor helpers, named ok/error tag constants, and an `ok` success field, with no raw packed-integer construction,
conversion, generic `ps_result_*` value accessors, or `ps_result_pack(...)` compatibility. Status-only source C++
Result storage emits the tagged `ps_result_status` bridge type instead of raw `uint32_t` return/binding types, uses
the same named ok/error tag constants, and wraps raw low-level file helper status codes at the source Result boundary;
explicit source C++ `Result<T, E>{[ok] value}`, `Result<T, E>{[error] err}`, `Result<E>{}`, `Result<E>{ok}`, and
`Result<E>{[error] err}` constructors route through the bridge helpers for supported scalar-compatible payloads.
Source C++ `Result.why(...)` now binds bridge operands once and returns the empty string for `ok` before extracting
the error payload or calling the error-domain `why` helper. Explicit source C++ `error` constructors pack
single-field int-backed error structs through their code field before entering the status-only or value-carrying
bridge. Direct source C++ `Result.ok(value)` packs local or explicitly constructed single-field success structs
through their code field before entering the value-carrying bridge.
Broader result shapes and full bridge retargeting remain compatibility work until their dedicated migration tasks land.

Default sum construction is valid only when the first declared variant is a unit variant. The default active variant is
therefore tag `0`, following source order. Payload variants are never default-constructed implicitly, so if the first
variant has a payload, `[Sum] value{}` remains a diagnostic even when that payload type has its own default constructor.
Variant tag order is layout/serialization-sensitive, so reordering variants changes ABI-like behavior and must be
treated as a version-sensitive change.

`pick` is the semantically validated exhaustive pattern form for sums. Each arm names a variant and binds its payload;
missing variants are diagnostics unless an explicit fallback form is later specified. Payload variants require a binder.
Unit variants use binder-free arms such as `none { ... }`; payload binders on unit variants are rejected.

```prime
pick(shape) {
  circle(c) {
    draw_circle(c.radius)
  }
  rectangle(r) {
    draw_rect(r.w, r.h)
  }
  text(t) {
    draw_text(t.s)
  }
}

pick(maybeValue) {
  none {
    return(0)
  }
  some(value) {
    return(value)
  }
}
```

### 7.2 Parameters

Parameters use the same binding envelope as locals and may omit the envelope:

```
main([array<string>] args, [i32] limit{10i32}) { ... }
function1(param1 param2) { ... }
```

Omitted parameter envelopes are treated as `auto` and become implicit template parameters. Template arguments
are inferred per call site from argument types and return constraints. Unresolved or conflicting parameter
inference is a diagnostic. Defaults are limited to literal/pure forms (no name references).

### 7.3 Labeled Arguments

- Labeled arguments are allowed in calls and executions.
- Syntax: `[param] form` in an argument list.
- Labeled arguments may appear in any order and may be interleaved with positional arguments.
- Positional arguments fill remaining parameters in declaration order, skipping labeled entries.
- Each parameter may be bound once; duplicates or unknown labels are rejected.
- Labeled arguments are rejected for builtin calls (e.g. `assign`, `plus`, `count`, `at`, `print*`).

## 8. Collections and Helpers

### 8.1 Arrays

```
array<i32>{1i32, 2i32}
array<i32>[1i32, 2i32]   // alternate surface form
```

Arrays are fixed-size contiguous value sequences once constructed (C++ `std::array`-like behavior).
PrimeStruct keeps runtime-count `array<T>` as the long-term contract; envelope-level length forms (`array<T, N>`) are
unsupported.
Helpers:
- `value.count()` (canonical equivalent: `count(value)`)
- `value.at(index)` / `value[index]` (canonical equivalent: `at(value, index)`)
- `value.at_unsafe(index)` (canonical equivalent: `at_unsafe(value, index)`)

Architectural direction for type ownership:
- `array<T>` remains a core language/runtime envelope.
- `vector<T>` and `map<K, V>` remain portable surface envelopes today, but their public constructor/helper behavior
  should converge on stdlib `.prime` implementations over generic substrate.
- `soa<T>` is the promoted stdlib-owned public collection surface over generic
  SoA substrate. `soa_vector<T>` is a rejected compatibility spelling.
- `Maybe<T>` is stdlib-owned, imported `Result<Error>` and value-carrying `Result<T, Error>` construction have stdlib
  sum surfaces, and legacy source C++ emitter `Result` helpers, `File<Mode>`, `Buffer<T>`, and `/std/gfx/*` remain
  hybrid surfaces with minimal builtin/runtime substrate.

### 8.2 Vectors

```
vector<i32>{1i32, 2i32}
vector<i32>[1i32, 2i32]
```

Vectors are C++-style dynamic contiguous sequences. Brace construction is variadic; zero or more entries are accepted.
Current call-shaped vector helpers remain compatibility helper surfaces; they are not value construction syntax.
Planned stdlib-owned replacement: the user-defined builder helper is intended to become `vector(values...)`,
canonically represented as a trailing `[args<T>]` parameter rather than fixed-arity helper families.
The current builtin/vector-envelope behavior is transitional; the intended steady state is stdlib-owned public vector
behavior over generic allocation/access substrate.
Growth operations (`push`, `reserve`) may reallocate and invalidate references/pointers into vector storage.
Binding forms:
- `[vector<T> mut] v{vector<T>{}}`
- `[mut] v{vector<T>{}}`
- `[vector<T> mut] v{}` (rewrites to `[vector<T> mut] v{vector<T>{}}`)
Helpers:
- `value.count()` (canonical equivalent: `count(value)`)
- `value.at(index)` / `value[index]` / `value.at_unsafe(index)` (canonical equivalents: `at(value, index)`,
  `at_unsafe(value, index)`)
- `value.push(item)` / `value.pop()` (canonical equivalents: `push(value, item)`, `pop(value)`)
- `value.reserve(capacity)` / `value.capacity()` (canonical equivalents: `reserve(value, capacity)`, `capacity(value)`)
- `value.clear()` / `value.remove_at(index)` / `value.remove_swap(index)` (canonical equivalents: `clear(value)`,
  `remove_at(value, index)`, `remove_swap(value, index)`)

Mutation helpers (`push`, `pop`, `reserve`, `clear`, `remove_at`, `remove_swap`) are statement-only
(not valid in expression contexts).
Vector helper surface syntax currently requires `import /std/collections/*` so the canonical stdlib wrappers are
available during semantic validation.

Current ownership contract:
- `pop` / `clear` require drop-trivial element types.
- Builtin `vector` `remove_swap` and `remove_at` now support ownership-sensitive and relocation-sensitive
  element types on the capacity-guarded heap-backed builtin vector runtime path, because lowered removed-slot
  destruction and survivor-motion paths are both wired. There is no corresponding builtin `soa_vector`
  indexed-removal surface yet.
- `push` / `reserve` require relocation-trivial element types.

Implementation status note: VM/native now use heap-backed vector locals with a
`count/capacity/data_ptr` record; push/reserve growth reallocates backing
storage and preserves existing elements up to the deterministic local
dynamic-capacity limit (`1024`). Add a separate dynamic-storage TODO before
changing runtime behavior outside that contract.

### 8.3 Maps

```
/std/collections/map/map<i32, i32>(1i32, 2i32, 3i32, 4i32)
/std/collections/map/map<i32, i32>(/std/collections/map/entry<i32, i32>(1i32, 2i32))
```

Map construction resolves through stdlib `map(...)` and `entry(...)` helpers; invalid arity and type combinations are
ordinary call-resolution or argument-type diagnostics. Fully qualified `/std/collections/map/*` calls do not require an
alias, while bare helper aliases are available only from import surfaces that publish them.
Maps likewise remain portable envelopes today, but the intended end-state is a stdlib-owned public map surface over
generic memory/error substrate rather than permanent compiler-owned collection semantics.

Helpers:
- `value.count()` (canonical equivalent: `count(value)`)
- `value.at(key)` (canonical equivalent: `at(value, key)`)
- `value.at_unsafe(key)` (canonical equivalent: `at_unsafe(value, key)`)

Map IR lowering is currently limited in VM/native backends: numeric/bool values only, with string keys allowed when they
come from string literals or bindings backed by literals. Within that numeric-key/value envelope, builtin canonical
`map<K, V>` insert growth now covers local bindings, borrowed/pointer mutation surfaces, and non-local field/lvalue
receivers through one shared grow/copy/repoint plus write-back path instead of the older local-only runtime special case.

### 8.4 SoA Collections (Draft)

`soa<T>` is a distinct structure-of-arrays container and is not interchangeable
with `vector<T>`. The language must not perform implicit AoS/SoA rewriting.
The target implementation model is a stdlib `.prime` container on top of
generic SoA substrate; `soa` should not remain a permanent compiler-owned
collection. The current public spelling is the canonical
`/std/collections/soa/*` surface. The old `soa_vector<T>`,
`/std/collections/soa_vector/*`,
`/std/collections/soa_vector_conversions/*`, rooted `/soa_vector/*`, and
direct experimental SoA imports are rejected compatibility spellings.

Generic SoA substrate remains separate from that public collection surface:
field-layout/codegen/introspection, generated `SoaSchema*` metadata,
`SoaColumn<T>` storage, `SoaFieldView<T>` non-owning views, checked-buffer
allocation, field-slot addressing, borrow-root provenance, and invalidation
tracking may stay compiler/runtime-owned while public helper names and
compatibility spellings stay in stdlib wrappers or compatibility shims.

Draft surface shape:
- `soa<T>{}`
- `value.count()`
- `value.push(item)` / `value.reserve(capacity)` (requires `effects(heap_alloc)`)
- Field-wise access for struct fields: `value.field_name()[index]`
- Whole-element access helpers: `value.get(index)` and optional proxy `value.ref(index)`

Draft constraints:
- `T` must be a SoA-safe struct type under backend policy (initially fixed-size fields; no
  pointer/reference/string/template fields unless explicitly allowed).
- AoS/SoA conversions are explicit helpers only (`to_soa(vector<T>)`, `to_aos(soa<T>)`).
- Reallocation invalidates SoA field views/proxies.
- Draft ownership/invalidation contract:
  - `get(...)` is value-style element access.
  - `ref(...)` and future field views are borrowed SoA views and are invalid after structural mutation.
  - Structural mutation boundaries are `push`, `reserve`, `remove_at`, `remove_swap`, `clear`,
    `to_soa`, and `to_aos`.
  - The same invalidation rule should apply to borrowed wrapper receivers reached through
    `location(...)`, helper-return receivers, and method-like helper-return receivers; those
    surfaces do not create a new ownership domain.
  - ECS-style updates should use a two-phase loop: stable-size read/update pass, then deferred structural writes.

Current implementation status: parser/text-transform support accepts the public
`soa<T>` spelling, validates SoA-safe struct element constraints, and routes
canonical construction, read/ref, field-view, mutation, and conversion helper
forms through `/std/collections/soa/*`. Direct source imports of retired
`/std/collections/soa_vector*` and
`/std/collections/experimental_soa_vector*` modules reject with a stable
diagnostic that points users at `/std/collections/soa/*`; raw
`soa_vector<T>` type spellings reject in favor of `soa<T>`. The remaining
`SoaVector<T>` and `soaVector*` names are internal backing identity for the
current stdlib adapter and generic SoA substrate, not public collection
spelling.

The generic SoA substrate still owns field-layout/codegen/introspection,
generated `SoaSchema*` metadata, `SoaColumn<T>` storage, `SoaFieldView<T>`
non-owning views, checked-buffer allocation, field-slot addressing, borrow-root
provenance, and invalidation tracking. Canonical example source:
`examples/3.Surface/soa_ecs.prime` imports `/std/collections/soa/*` for
the supported wrapper flow.

### 8.5 Matrix and Quaternion Types (Draft)

`Mat2`, `Mat3`, `Mat4`, and `Quat` now ship as nominal stdlib math types.
They are not aliases of `array`, `vector`, or `Vec4`.

Current matrix surface:
- `Mat2`, `Mat3`, and `Mat4` use ordinary struct construction and public scalar `mRC` fields (`m00`, `m01`, ...).
- The first component index is the row and the second component index is the column.

Current quaternion surface:
- `Quat` uses ordinary struct construction and public scalar `x`, `y`, `z`, and `w` fields.
- `Quat.toNormalized()` returns a normalized quaternion, and `Quat.normalize()` is the method-sugar equivalent.
- `quat_to_mat3(q)` returns a `Mat3` rotation matrix after normalizing `q`.
- `quat_to_mat4(q)` returns a homogeneous `Mat4` rotation matrix after normalizing `q`.
- `mat3_to_quat(m)` returns a normalized `Quat` from a `Mat3` rotation basis.

Draft constraints:
- No implicit scalar/vector/matrix/quaternion conversion; use explicit constructors/helpers.
- `plus`/`minus` require matching envelopes and dimensions.
- Current implementation status: semantics already enforces the `Mat*`/`Quat` `plus` and `minus` rules, the documented
  `Mat*`/`Quat` `multiply` allowlist, `Mat* / scalar` plus `Quat / scalar` divide validation, and deterministic
  binding/return/call diagnostics for implicit `Mat*`/`Quat` family conversions. VM/native, Wasm, and the C++ emitter
  now also lower component-wise `Mat2`/`Mat3`/`Mat4` and `Quat` `plus` + `minus`, scalar-left/right matrix/quaternion
  scaling, matrix/quaternion-by-scalar divide, matrix-vector multiply, matching matrix-matrix multiply,
  quaternion-quaternion Hamilton products, and quaternion-`Vec3` rotation through the documented contract. GLSL now
  lowers nominal `Vec2`/`Vec3`/`Vec4`, `Quat`, `Mat2`/`Mat3`/`Mat4` values, direct vector/quaternion/matrix field
  access, component-wise vector/quaternion `plus`/`minus`, vector/quaternion scalar scale/divide, `MatN * VecN` interop,
  matching matrix-matrix multiply, quaternion-quaternion Hamilton products, quaternion-`Vec3` rotation, and the explicit
  conversion helpers `quat_to_mat3`, `quat_to_mat4`, and `mat3_to_quat`.
- `multiply` supports:
  - Scalar scaling (`S * VecN`, `VecN * S`, `S * Mat`, `Mat * S`, `S * Quat`, `Quat * S`)
  - Matrix-vector (`Mat * VecN`) when inner dimensions match
  - Matrix-matrix (`MatRxC * MatCxK`) when inner dimensions match
  - Quaternion-quaternion Hamilton product
  - Quaternion-vector rotation (`Quat * Vec3`)
- `divide` supports only composite-by-scalar (`VecN / S`, `Mat / S`, `Quat / S`).
- Matrix/vector multiplication follows column-vector semantics (`result = Mat * Vec`); no implicit transpose.
- Conformance reference tests for float matrix/quaternion outputs use an absolute `1e-4` tolerance policy.
- Equality operators remain exact component-wise comparisons; tolerance checks use explicit helpers.

## 9. Effects

- Effects are declared via `[effects(...)]` on definitions or executions.
- Defaults can be supplied by `primec --default-effects` (the compiler enables `io_out` by default unless set to
  `none`).
- Backends reject unsupported effects.
  - Execution effects must be a subset of the enclosing definition’s active effects; otherwise the compiler emits a
    diagnostic.
  - Recognized v1 capabilities: `io_out`, `io_err`, `file_read`, `file_write`, `heap_alloc`, `global_write`,
    `asset_read`, `asset_write`,
    `gpu_dispatch`.
  - VM/native backends allow `io_out`, `io_err`, `heap_alloc`, `file_read`, `file_write`, `gpu_dispatch`, and
    `pathspace_*` effects (`pathspace_notify`, `pathspace_insert`, `pathspace_take`, `pathspace_bind`,
    `pathspace_schedule`); `file_write` also implies `file_read`. GLSL allows `io_out`, `io_err`, and `pathspace_*`
    effects/capabilities.

### 9.1 Backend Type Support (v1)

- VM/native:
  - Scalar values: `i32`, `i64`, `u64`, `bool`, `f32`, `f64`.
  - Collections: `array`, `vector`, and `map` of numeric/bool values; map string keys are limited to string literals or
    literal-backed bindings.
  - Strings: supported for literals and literal-backed bindings used in print/map contexts; string returns are supported
    for literal-backed values, while string pointers/references are rejected.
  - `convert<T>` targets: `i32`, `i64`, `u64`, `bool`, `f32`, `f64` (software numeric envelopes are rejected).
- GLSL:
  - Scalar values: numeric/bool (`i32`, `i64`, `u64`, `bool`, `f32`, `f64`).
  - Nominal vector values: `Vec2`, `Vec3`, and `Vec4`.
  - Nominal quaternion values: `Quat`.
  - Nominal matrix values: `Mat2`, `Mat3`, and `Mat4`.
  - String literals and other unsupported composites are rejected; entry definitions must return `void`.
  - `convert<T>` targets match the numeric/bool list above.
- Matrix/quaternion status:
  - VM/native, Wasm, and the C++ emitter currently support nominal matrix/quaternion values, conversion helpers,
    component-wise `Mat2`/`Mat3`/`Mat4` and `Quat` `plus` + `minus`, matrix/quaternion scalar scaling + divide,
    `Mat2`/`Mat3`/`Mat4` matrix-vector multiply, matching matrix-matrix multiply, quaternion-quaternion Hamilton
    products, and quaternion-`Vec3` rotation.
  - GLSL currently supports nominal `Vec2`/`Vec3`/`Vec4`, `Quat`, and `Mat2`/`Mat3`/`Mat4` values, direct
    vector/quaternion/matrix field access, component-wise vector/quaternion `plus`/`minus`, vector/quaternion
    scalar scale/divide, `MatN * VecN` interop, matching matrix-matrix multiply, quaternion-quaternion Hamilton
    products, quaternion-`Vec3` rotation, and the explicit conversion helpers `quat_to_mat3`, `quat_to_mat4`,
    and `mat3_to_quat`.

## 10. Error Handling (Draft)

- `Result<Error>` is a status-only wrapper for fallible operations; `Result<T, Error>` carries a success value.
- Imported `Result<Error>` and value-carrying `Result<T, Error>` constructions have stdlib sum surfaces under
  `/std/result/*`; typed value-carrying locals/returns may use `Result.ok(value)` as an `ok`-variant compatibility
  initializer, typed value-carrying locals/returns may use the `Result.map(result, fn)` and
  `Result.and_then(result, fn)` compatibility helpers when the source is a local imported stdlib Result sum or a
  direct call returning one, and may use `Result.map2(left, right, fn)` compatibility when both sources are local
  imported stdlib Result sums or direct calls returning them. `Result.error(value)` / `Result.why(value)` can read
  value-carrying imported sums and local,
  direct-call, or dereferenced local borrowed/pointer imported status-only sums on IR-backed VM/native paths. Legacy
  packed status-only `Result<Error>` values without the stdlib import report a deterministic compatibility diagnostic
  when used as a `pick` target. Imported status-only `Result<Error>` is pickable, and IR-backed `try(...)`, postfix
  `?`, `Result.error(...)`, and `Result.why(...)` consume the supported local/direct/dereferenced status-only sum
  sources. The source C++ emitter mirrors borrowed/pointer helper operand inference while still using a
  compatibility bridge, with source C++ Result storage-width decisions and construction/accessor expression emission
  quarantined
  behind named emitter helpers. Value-carrying Result storage is named through the tagged `ps_result_value` bridge type,
  uses value-qualified tag/error/success accessors, named ok/error tag constants, and an `ok` success field, with no
  raw packed-integer construction, conversion, generic `ps_result_*` value accessors, or `ps_result_pack(...)`
  compatibility. Status-only source C++ Result storage is named through the tagged `ps_result_status` bridge type,
  uses the same named ok/error tag constants for tag-based error checks, and wraps raw low-level file helper status
  codes at the source Result boundary. Explicit source C++ Result sum constructors for supported scalar-compatible
  ok/error payloads lower through the same bridge helpers. Unsupported broader result shapes and full bridge
  retargeting remain migration work.
- The postfix `?` operator unwraps a `Result` in-place. On error, it invokes a local handler and returns the error
  from the current definition.
  - **Monadic view:** `value?` is equivalent to binding the success value and early-returning the error; it matches
    `Result.and_then` semantics and is the recommended shorthand for fallible sequencing.
  - **Type rule:** `?` is valid inside a definition (or block) whose return envelope is `Result<_, ErrorType>`, and
    also inside `return<int>` definitions that declare a matching `on_error<ErrorType, Handler>(...)`.
    In the `return<int>` form, an error invokes the handler and returns the raw error code from the current
    definition. The nearest `on_error<ErrorType, Handler>(...)` must match the error type, and the `?` expression
    yields the success payload type.
- Error handlers are declared with a semantic transform on the same scope as the `?` usage:
  - `on_error<ErrorType, Handler>(args...)`
  - The handler signature is `Handler(ErrorType err, args...)`.
  - Bound arguments are evaluated when the error is raised.
  - `on_error` does not apply to nested blocks; any block containing `?` must declare its own `on_error`.
  - Missing `on_error` for a `?` usage is a compile-time error.
- VM/native runtime errors (bounds checks, missing map keys, vector capacity, invalid integer `pow`, etc.) abort
  execution, print a diagnostic to stderr, and return exit code `3`. Parse/semantic/lowering errors remain exit code
  `2`.

## 11. Return Semantics

- `return(value)` is explicit and canonical; parentheses are required.
- `return()` is valid for `void` definitions.
- Non-void definitions must return along all control paths.

## 12. Entry Definition

- The compiler entry point is selected with `--entry /path` (default `/main`).
- The entry definition may take either zero parameters or a single `array<string>` parameter.
  - If a parameter is present, it must be exactly one `array<string>` parameter. An omitted envelope or `auto`
    on the entry parameter resolves to `array<string>`.
  - The entry parameter does not allow a default value.
- `args.count()` and `count(args)` are supported; checked indexing is available via
  `args[index]` or `args.at(index)`; unchecked indexing uses `at_unsafe(args, index)` or
  `args.at_unsafe(index)`.

## 13. Backend Notes (Syntax-Relevant)

- VM/native backends accept a restricted subset of envelopes/operations (see design doc).
- Strings are supported for printing, `count`, and indexing on string literals and string bindings in VM/native
  backends.
- Struct values are supported in VM/native backends when fields are numeric/bool, other struct values or
  `array<T>` fields; string or other templated struct fields are rejected with a diagnostic naming the field, its type and the
  struct. An `array<T>` field owns a heap buffer holding the array (`T` a scalar or a struct of scalars and such
  structs): the constructing definition needs `effects(heap_alloc)`, copying the struct clones the buffer, and
  destroying it frees the buffer. Reading the field, `[]` and `count()` work as for an array value, and an element can
  be changed in place; assigning a whole array field is rejected for now. An element type whose copy or destroy runs
  code (a `Copy`, `Move` or `Destroy` helper, a vector, an array) is rejected with a diagnostic naming the field.
- The C++ emitter supports broader operations and full string handling.
- Wasm backend profiles use `primec --emit=wasm --wasm-profile=wasi|browser` (`wasi` default). The current normative
  Wasm limit IDs are `WASM-LIMIT-MEM-ON-DEMAND`, `WASM-LIMIT-MEM-SINGLE`, `WASM-LIMIT-IMPORTS-WASI`,
  `WASM-LIMIT-PROFILE-BROWSER`, and `WASM-LIMIT-PROFILE-WASI-ALLOWLIST` (see `docs/PrimeStruct.md`).
- GPU backends accept only GPU-safe envelopes/operations; kernel bodies are validated against a GPU-safe allowlist.
- VM/native emitter restrictions (current):
  - Recursive calls are rejected.
  - Lambdas are rejected.
  - String comparisons are rejected; string literals are limited to print/count/index/map contexts.
  - String return types, string array returns, and string pointer/reference bindings are rejected.
  - Block arguments on non-control-flow calls and arguments on `if` branch blocks are rejected.
  - `print*` and vector helper calls are statement-only; expression usage is rejected.
  - `File<Mode>(path)` requires a string literal or literal-backed binding; with `import /std/file/*`, that
    constructor-shaped compatibility helper surface rewrites through stdlib `/File/open_read(...)`,
    `/File/open_write(...)`, or `/File/open_append(...)` wrappers while the underlying file-open substrate remains
    builtin. It is not value construction syntax.
  - `Result.ok(value)` plus `Result.map(...)`, `Result.and_then(...)`, and `Result.map2(...)` currently accept
    `i32`, `bool`, `f32`, literal-backed `string`, the single-slot int-backed stdlib error structs, ordinary
    user structs that can stay on the existing stack-backed struct path, packed `File<Mode>` handles, and
    `Buffer<T>` handles when downstream `try(...)` consumers stay explicitly typed. Direct
    `Result.ok(...)` plus downstream `try(...)` also preserve the current single-slot int-backed stdlib error
    structs (`FileError`, `ImageError`, `ContainerError`, `GfxError`), `array<T>` / `vector<T>` handles whose
    element kinds already fit the current collection contract, and `map<K, V>` handles whose key/value kinds already
    fit that same map contract. On IR-backed backends, value-carrying `Result.and_then(...)` lambdas may end in an
    explicit `return(Result...)` or in a final `if(...)` expression whose `then(){...}` / `else(){...}` branches
    each produce a `Result`. IR-backed `[args<Result<T, Error>>]`, `[args<Reference<Result<T, Error>>>]`, and
    `[args<Pointer<Result<T, Error>>>]` packs preserve indexed `try(...)`, `Result.error(...)`, and `Result.why(...)`
    access across direct, pure-spread, and mixed variadic forwarding when `T` already fits that same payload
    contract; local dereferenced `Reference<Result<T, Error>>` and `Pointer<Result<T, Error>>` values also preserve
    those helpers when they point at imported stdlib Result sums. IR-backed local, direct-call, and dereferenced local
    borrowed/pointer imported status-only `Result<Error>` sums preserve `try(...)`, postfix `?`,
    `Result.error(...)`, and `Result.why(...)` on those same supported operand families. Downstream `try(...)`,
    `Result.error(...)`, and success/error `Result.why(...)` preserve those
    handle/error-struct payloads, rebuild single-slot struct payloads, and keep multi-slot struct payloads on that
    same pointer-backed path on VM/native; other remaining wider non-struct payloads remain unsupported.
  - Unsupported math or GPU builtins fail during lowering.
- Executions are parsed/validated but are not emitted by VM/native/GLSL/C++ backends; only definitions reachable from
  the entry definition are lowered.
- VM/native consume the PSIR v16 opcode set (see design doc) and deserialization rejects unknown opcodes.
- GLSL emitter restrictions (current):
  - Entry definitions must return `void` and may contain at most one `return()` statement.
  - Bindings may use GLSL-supported scalar/vector/quaternion/matrix types only; arrays, maps, general structs, and
    string literals are rejected.
  - Static bindings are rejected.
  - Assign/increment/decrement targets must be local mutable bindings.
  - Control flow must use the canonical forms (`if(cond, then() { ... }, else() { ... })`,
    `loop(count, body() { ... })`, `while(cond, body() { ... })`, `for(init, cond, step, body() { ... })`).
  - Builtins require positional arguments; template/block arguments are rejected and unsupported builtins fail.

## 14. Error Rules (Selected)

- `at(value, index)` on non-collections is rejected.
- Duplicate labeled arguments are rejected.
- Unknown labeled arguments are rejected.
- Labeled arguments are rejected for builtin calls.
- `return` is valid inside definition bodies and value blocks. In a value block, `return(value)` returns from the block
  and yields its value.
- Transform argument lists may not be empty.
- Single-branch surface `if(cond) { ... }` is allowed only in statement position; using it in value/form position is
  rejected.
- `if(condition, then() { ... }, else() { ... })` requires both branches to produce a value when used in value position.
- `if` / `while` / `for` conditions must evaluate to `bool` (or a function returning `bool`).
- `loop` counts must be integer envelopes; negative counts are errors.
- `loop` / `while` / `for` require a body envelope (e.g., `do() { ... }`).
- `and` / `or` / `not` accept only `bool` operands; use `bool{value}` to coerce integers.

## 15. GPU Compute (Draft)

- `[compute]` marks a definition as a GPU kernel. Kernels are `void` and write outputs via buffer parameters.
- `workgroup_size(x, y, z)` fixes the kernel's local workgroup size and must appear alongside `[compute]`.
- Host-side submission uses `/std/gpu/dispatch(kernel, gx, gy, gz, args...)` and requires `effects(gpu_dispatch)`.
- GPU builtins live under `/std/gpu/*`, starting with `/std/gpu/global_id_x()`, `/std/gpu/global_id_y()`,
  `/std/gpu/global_id_z()`.
- GPU ID helpers are scalar (`i32`) per axis.
- Storage buffers use `Buffer<T>` plus `/std/gpu/buffer_load` / `/std/gpu/buffer_store` helpers.
- Windowed graphics API shape (`/std/gfx/*`, frame/present flow, vertex wire contracts) is specified in
  `docs/architecture/Graphics_API_Design.md` and is separate from this compute-focused section.
