# Integration Points and Tooling

> Part of the [PrimeStruct specification index](../PrimeStruct.md). Classification: **implementation note / roadmap**.

## Integration Points
- **Build system:** extend CMake/tooling to run `primec`, track dependency graphs, and support incremental builds.
- **Testing:** unit/looped regression suites verify backend parity (C++, VM, GLSL).
- **Diagnostics:** metrics/logs land under `diagnostics/PrimeStruct/*`. Effect annotations drive error messaging.

### Run Profiles
`primec` and `primevm` take `--profile <program|build>`: a named set of defaults, so a runner does not pass a pile of
flags. `program` is today's behavior and the default; without the flag nothing changes. `build` is the sandbox of a
build script (docs/architecture/BuildSystemPlan.md, section 6):

| Setting | `program` | `build` |
| --- | --- | --- |
| Default effects | `io_out` | none, so a definition without `[effects]` cannot print |
| `--allow-effects` | none | `file_read,heap_alloc,build_run` |
| `--allow-import` | none | `/std/build,/std/path,/std/file,/std/collections,/std/dir,/std/glob,/std/text` |
| Optimization | `-O2` on the VM | `-O0` |
| `--vm-schedule-seed` | eager schedule | `0`, a fixed deterministic schedule |
| `--vm-threads` | off | off (the seed applies) |
| `--vm-record-sync`, `--vm-replay-sync` | none | none |

Override rule: a flag given explicitly always wins over the profile's value of the same setting, whether it comes
before or after `--profile`; the order of arguments never changes the result. `PRIMESTRUCT_VM_SCHEDULE_SEED` also
wins over the profile. An unknown profile name is an argument error. The allowlist is prefix text only, so a prefix
such as `/std/build` does not need that module to exist. The runner picks the profile; a source file cannot choose or
relax its own.
```
[return<i32>]
square([i32] x) {
  return(x * x)
}

[return<i32>]
main() {
  return(square(2i32) + 1i32)
}
```
`primevm sum.prime --profile build` and `primevm sum.prime` both exit 5. With `import /std/net/*` added,
`--profile build` fails with `import /std/net/* is outside the allowed imports: /std/build,/std/path,/std/file,
/std/collections,/std/dir,/std/glob,/std/text`, and `--profile build --allow-import /std/net` lets it through. A definition that declares
`[effects(net_io)]` fails with `outside the allowed effects: file_read,heap_alloc,build_run`.

### Runtime errors on Wasm and GLSL
A runtime error (a guard rail such as `pow` with a negative exponent) ends the program with exit code 3 on every
backend (docs/spec/runtime-model.md). On Wasm the IR `Trap` lowers by profile:

| Profile | `Trap 3` lowers to | What the host sees |
| --- | --- | --- |
| `--wasm-profile wasi` (default) | import `wasi_snapshot_preview1.proc_exit` called with 3, then `unreachable` | exit code 3; output written before it is already out; the message is on stderr (`fd_write` to 2) as on the VM |
| `--wasm-profile browser` | `unreachable` alone (no import) | a `WebAssembly.RuntimeError`; there is no stderr message and no exit code |

The profiles differ by design: the browser profile imports nothing from WASI, so it has neither the message nor
`proc_exit`. A runtime error in the entry returns 3 from `main` on both profiles. GLSL has no trap and no host to
report to, so a program whose called (not inlined) function contains a runtime error is a compile error
(`a runtime error inside the called function /name cannot end the program on this target`).

```
[return<i32>]
power_of_two([i32] exponent) {
  [i32] shifted{exponent + 0i32}
  [i32] base{2i32 * 1i32}
  [i32] result{pow(base, shifted)}
  [i32] doubled{result + result}
  return(doubled - result)
}
```
`power_of_two(0i32 - 1i32)` called from `main` exits 3 under WASI (`node` with a `proc_exit` import that unwinds) and
traps in the browser profile.

Integer division by zero (`i32`, `i64`, `u64`) is a runtime error too. On the WASI profile each division is a call of
a helper function the module carries (one per operation used) that checks the divisor first: a zero divisor writes
`VM error: division by zero in IR` to stderr (`fd_write` to 2) and calls `proc_exit(3)`, so a program that printed
`before` and then divides by zero ends with exit code 3 as on the VM. The helper is not emitted for the browser
profile, whose division stays the wasm instruction and traps (`RuntimeError: divide by zero`) like every other
runtime error there. Signed overflow (`INT_MIN / -1`) is not changed by the helper (TODO-6134).

Local addresses and indirect loads and stores (pointers, `Reference`, struct values, arrays, closures) run on a shadow
stack in the module's linear memory with the VM's address numbering and faults (docs/spec/vm-design.md, Frames &
stack): a null, unaligned or out-of-frame address writes `VM error: invalid indirect address in IR: <address>` (or
`unaligned ...`) to stderr and exits 3 under the WASI profile, and traps in the browser profile.
The slot heap (`HeapAlloc`, `HeapFree`, `HeapRealloc`: `vector`, `map` and every growable container of slots) is a port of
the VM's `VmHeapCore` (docs/spec/vm-design.md, Heap): the same tagged addresses and generations, best-fit reuse, merging
of free runs and in-place growth, so a printed address and the fault texts (`invalid heap free address in IR: <address>`,
`invalid heap realloc address in IR: <address>`, `VM heap allocation overflow`, exit code 3 under the WASI profile, a trap
in the browser profile) are the VM's. Its storage is four regions of the linear memory (values, states, allocation sizes
and free runs) that start with room for 16,384 slots and are moved to the end of the memory, with room for twice as many,
when the slots handed out outgrow them, up to 134,217,728 slots (2.25 GiB of memory; the VM keeps growing to 2^37 slots):
an allocation past that, or one the host's memory refuses, is the overflow fault. A module that has a heap declares 21 pages (1.3 MiB, the
shadow stack included) instead of the 576 of the old fixed capacity.
An array index error and `panic` (which is an index of an empty array) are the same runtime error: `array index out of bounds` on stderr and exit code 3 under the WASI profile, a trap in the browser profile.

`u8` arithmetic and conversions run on Wasm: `ZextU8` cuts a slot to its low byte, and `LoadU8` and `StoreU8` of a local or
slot address read the slot's low byte and write the byte as the whole slot, with the VM's address faults.

Byte regions run on Wasm too (`HeapAllocBytes`, `HeapFree` and `HeapRealloc` of a byte-region address, `LoadU8` and `StoreU8`
through one): the module has the VM's byte addresses (`Tag | ByteRegionBit | generation << 48 | offset`, one running generation
counter, a region occupying a multiple of 8 bytes, best fit reuse of freed runs, a freed region zeroed, no growth in place)
and the VM's faults (`invalid byte address in IR: <address>`, `slot access to a byte region in IR: <address>` for a slot access,
the heap free and realloc texts). The regions start with 16 KiB and move to the end of the memory when they outgrow it, up to
512 MiB of bytes (the VM keeps growing to 2^41); a larger region is `VM heap allocation overflow`.

An IR instruction the Wasm target does not lower is refused before emission, and the error names the opcode and the
feature that needs it, for example `Wasm IR validation error: invalid IR instruction 2 in /main: unsupported opcode for
wasm target: LoadStringByteDynamic (reading a byte or the length of a string)`. Today that
covers host calls (a module answers the string heap functions that `String` needs itself: `__pstext_alloc`, `_try_alloc`,
`_free`, `_capacity`, `_length`, `_usable`, `_move`, `_fill`, `_compare`, `_find`, `_stat`, `_set_limit`, `_arena_begin`
and `_arena_end`, and on the WASI profile `_literal` and `_argument`; any other `__pstext_*` function (hashing, float
text, whole-file reads and writes, directory listing) is refused with a note that names Wasm and the way out, the vm,
the native backend or `optexe`, and a host function of the program has no Wasm import to name it), the graphics stdlib
(`import /std/gfx/*` is `graphics stdlib runtime substrate unavailable for wasm-wasi target: /std/gfx/*`), threads.
The WASI profile runs tasks single-threaded: a spawned call runs inline at its `spawn`, atomics are plain memory
operations, and a program that would have one task wait for another (a `Channel` receive from an empty queue, a lock
another task holds) ends with exit code 3 and a message that begins `wasm:` (docs/spec/vm-design.md, Tasks, Wasm). `u8` values, `convert<u8>` and the byte opcodes run on Wasm (the byte regions of the
string heap and `ZextU8`). The browser profile also refuses console
and file output, program arguments and the bytes of a string literal (they need `--wasm-profile wasi`). Under the WASI
profile a byte of a string literal read by a computed index (`text[i]`) runs from the module's string table; a position
past the end is `string index out of bounds` on stderr and exit code 3, as on the VM.

### Dependency List
`primec` and `primevm` take `--emit-deps <file>` (or `--emit-deps=<file>`): after a successful compile the file holds
the source files the compile read, one absolute, normalized path per line, sorted bytewise, without duplicates: the
primary input, every import (project files and stdlib imports), and the stdlib files that lazy imports included. Only
files that were read appear, so a program that imports nothing lists itself alone. It is the file-path list of the
expanded-source provenance ledger (docs/spec/source-pipeline.md, step 1). The flag changes no other output, including
`--dump-stage` text; a file that cannot be written is a diagnostic and exit code 2. A failed compile writes no list.
```
[return<i32>]
main() {
  return(4i32)
}
```
`primevm main.prime --emit-deps main.deps` exits 4 and `main.deps` holds the absolute path of `main.prime` and
nothing else. The cache of `primec build` (docs/architecture/BuildSystemPlan.md) hashes these files.

### IR Link
`primevm <program> --link <module.psir>` (repeatable) merges serialized IR modules into the program before it runs, and a
`.psir` program is loaded and run without compiling. A function that a library defines is an import in the program
(`IrFunction::isImport`, PSIR v38); the merge resolves it by name and every operand that names a function, a host import
or a string is rewritten. Errors: `duplicate definition of <name>`, `struct layout of <name> differs between the
modules`, `host import <name> has two signatures`, `undefined symbol <name> (library <lib>)`; each is a VM error with
exit code 3. The rules and the limit on strings are in docs/spec/vm-design.md (IR link). There is no archive and no
compiler front end for libraries yet (docs/architecture/ModulesAndLibrariesPlan.md).

### Module Interface
`primec --emit=interface <module.prime>` prints the interface of a module in canonical PrimeStruct syntax to standard
output, and `primec --emit=symbols <module.prime>` prints its symbol table as JSON. A module is a file (with the files
it imports) whose public definitions are the library; it needs no entry point. The compile runs through semantic
validation, with a stub `return<int> /main() { return(0i32) }` standing in for a missing entry (the stub, and the
entry path whatever it is, never appears in the output), so a module that does not validate is a diagnostic and exit
code 2. Both kinds print only what the module's own sources define: stdlib definitions that an import pulled in are not
part of it. Both are the first step of the library plan (docs/architecture/ModulesAndLibrariesPlan.md, section 5); they write no
archive (`--emit=lib`, below, writes one) and read a library only when `--library` names it.

The interface holds the public (`public`, and not `private`) definitions, sorted by path inside nested
`[namespace]` envelopes (a namespace's `summary` is printed on its envelope):

A private entry the compiler itself calls is the one exception: the matrix and quaternion helpers an operator on `Mat2`,
`Mat3`, `Mat4` or `Quat` is rewritten into (`mat2_mul_mat2_internal` and the like, listed by
`isOperatorRewriteTargetPath`) are printed with `private`, so the library's code carries them and a program that links
the library reaches them through its operators, while a call written in the program is refused with the usual
private-definition diagnostic.

- a struct in full: its transforms that say layout (`pod`, `handle`, `no_padding`, `align_bytes(..)`, ...), every field
  with its visibility, type and initializer, and its static fields;
- an enum in its surface form (`Red = 0i32`, `enum<i64>` for another backing type). Validation rewrites an enum to a
  struct with static entries and keeps no mark of it, so an enum is recognized by its shape (a `value` field and static
  entries of the struct's own type built from integer literals); a struct of that shape prints as an enum, which
  validates to the same struct. The `Equal` and `NotEqual` an enum gets by default are not printed (nor compiled into
  a library): the enum declaration makes them again where the interface is read;
- a function as a declaration: `[public, effects(io_out), return<i32>, imported(ui), summary("...")] add([i32] a,
  [i32] b{2i32}) {}`. The return type is the one validation resolved, so a function written without `return<...>`
  prints its inferred type. The effects are the ones the definition declares, sorted: a caller needs the effects a callee declares, and a function that declares none needs nothing of its caller, whatever its body does under the default effects. `mut`
  and `static` are kept, because they decide how a method is called. The `require(...)` and `ensure(...)` contracts are
  printed in the order written, as the compiler holds the predicates (`require(greater_than(n, 0i32))`), so the signature
  hash covers them; a public non-generic function with a contract is a real function of the library that checks
  its `require` at entry and its `ensure` before each return (a failed contract prints the same text as an inlined
  call and ends the program with exit code 3; `ensure` needs an integer or bool result), while a generic keeps its
  contracts in its full text and is checked at each inlined call. The body is empty, and `imported(<library>)`
  marks it a declaration (see Compiling against a library); the library name is the root file's name without its
  extension, with every character that is not a letter, a digit or `_` written as `_`. A method nested in a struct is
  printed inside the struct, so its implicit `this` stays implicit; a lifecycle helper written beside the struct is
  a declaration with its full path;
- a generic function or struct in full, with its template arguments and its body (a generic struct with its fields and
  its methods, bodies included), as the source wrote it: validation replaces a generic by its instances, so the
  interface is printed from the program as parsed. The consumer instantiates it, so one copy of `Box<i32>` per
  program is made by the consumer and `Box<string>` and every other instance is made as in one program. The private
  definitions a generic reaches (by name, through any depth) are printed too and stay private: a private function or
  non-generic struct as a declaration (`[imported(ui)]`, the library lowers it and the consumer calls it), a private
  generic in full;
- a lifecycle helper (`Create`, `Destroy`, `Copy`, `Move`) of a struct in full, body included, in the struct. The
  lowerer expands these at each use instead of calling them, so the library has no function for one (it is not a root)
  and the consumer expands the printed body where a value is created, copied or destroyed. A private function such a
  body calls is reached like the one a generic calls. A struct with no helper of its own is copied and destroyed
  field by field, which the lowerer also expands at the use site, so the consumer synthesizes it from the struct's
  layout and the helpers of its fields;
- `summary` on structs, enums, functions and namespaces.

Transform lists are separated by commas, because an absolute type path after a space (`[static /ui/Color]`) would be
rewritten as a division by the operator filter. A private definition that no generic or lifecycle helper reaches, an
entry and the stdlib are not printed. A public `[sum]` is printed with its variants in source order (a payload variant as
`[i32] number`, a unit variant as its bare name) and its `summary`, like a struct: a library function may return it, and
the consumer expands the copy and destroy of the payloads from the declaration.

```
[namespace summary("Drawing.")]
ui {
  [public enum] Color { Red  Green = 5 }
  [public effects(io_out) return<i32> summary("Adds two numbers.")] add([i32] a, [i32] b{2i32}) { return(a + b) }
  [return<i32>] hidden() { return(1i32) }
}
```
prints
```
[namespace summary("Drawing.")] ui {
  [public, enum] Color {
    Red = 0i32
    Green = 5i32
  }

  [public, effects(io_out), return<i32>, imported(ui), summary("Adds two numbers.")] add([i32] a, [i32] b{2i32}) {}
}
```
(the example's file is `ui.prime`). Struct and enum text reads back: printing it again gives the same text. A function
declaration is valid only as the interface of a library (below), where it validates like any definition; the signature
hash does not cover the library name.

The symbol table has one line per public symbol: `{"path":"/ui/add","kind":"function","signature":"..","content":"..",
"closure":".."}` with `kind` `struct`, `enum` or `function`, sorted by path. Every hash is SHA-256 of the text it covers
(the stdlib manifest's FNV-1a only detects drift):

| Hash | Covers |
| --- | --- |
| `signature` | The declaration without its `summary`: a struct or enum in full, a function without a body, with the full path |
| `content` | The whole definition after validation, body and `summary` included |
| `closure` | One hash over the `content` hashes of the symbol and of every definition it refers to, directly or through others (private and stdlib definitions included). The references are found by name, so the closure may include more than it needs, never less |

The table begins with `"interfaceHash"`: the SHA-256 of the sorted `path kind signature` lines. A change of a body or
of a `summary` leaves it, and every `signature`, alone; a change of a signature, or an added or removed public symbol,
moves it. Output is byte-identical for equal input.

### Program Outline
`primec --emit=outline <program.prime>` prints the outline of a program as one JSON document to standard output
(docs/architecture/AiWorkflowPlan.md, section 3): the shape of the program without any body, for the development-mode box view and
for an AI that reads signatures instead of source. The compile runs through semantic validation, so a program that does
not validate is a diagnostic, exit code 2 and no output. A file without an entry point is read as for
`--emit=interface` (a stub stands in for the entry, and the entry is left out of the outline).

```
primec --emit=outline main.prime
{
  "outlineVersion": 1,
  "entry": "/main",
  "definitions": [
    {
      "path": "/add_one",
      "kind": "function",
      "visibility": "public",
      "signature": {"parameters": ["[i32] value"], "returns": "i32"},
      "summary": "Adds one.",
      "source": {"unit": "primary", "file": "main.prime", "line": 2, "column": 1, "endLine": 4, "endColumn": 1},
      "effects": {"declared": [], "inferred": []},
      "callees": [],
      "callers": ["/main"],
      "children": [],
      "descendants": 0,
      "instances": 0,
      "templateParameters": [],
      "hash": {"scheme": "canonical-ast-1", "signature": "...", "body": "...", "whole": "..."}
    },
    ...
  ]
}
```

The document is a function of the program alone: the same program gives the same bytes on every run and for every
number of definition workers (`--benchmark-semantic-definition-validation-workers`). `definitions` is sorted by `path`
(bytewise), every object has its keys in the order below, sets (effects, callees, callers, children) are sorted, and no
timing, process or machine-dependent text is written. One definition is one entry of `definitions`:

| Key | Value |
| --- | --- |
| `path` | The full path (`/ui/Point/sum`). A template instance is reported under its template (`/keep__t<hash>` is `/keep`); an overload keeps its `__ov<N>` suffix |
| `kind` | `function`, `method` (a definition nested in a struct, enum or sum), `struct`, `enum`, `sum` or `namespace` |
| `visibility` | `public` or `private`; `null` for a namespace |
| `signature` | `{"parameters": [declaration text, ...], "returns": type}` for a function or method (resolved types, defaults printed as written); a generic function and a method of a generic struct have the types as written (`[T] value`, `T`; `auto` for an omitted result); `null` for everything else |
| `summary` | The text of the `summary("...")` transform, `""` when there is none |
| `source` | `{"unit": "primary"\|"import"\|"stdlib"\|"library", "file", "line", "column", "endLine", "endColumn"}`, the position of the definition's name and of the `}` that closes its body (a template instance has the end of its template; `0` for a definition the compiler wrote); `file` is relative to the directory of the primary file, and a stdlib file is written from `std/` on; `null` for a namespace that is only a path prefix |
| `effects` | `{"declared": [...] or null, "inferred": [...]}`: the set written with `[effects(...)]` (`null` when the definition has no `effects`, `[]` for `effects(none)`), and the set the definition and everything it calls demand together (`Program::inferredEffects`, docs/spec/language-core.md, effects) |
| `callees`, `callers` | Paths of the listed definitions a definition calls, and that call it, through the path the validator resolved, a method call and a struct construction included; a closure counts for the definition it is written in. Empty for a namespace |
| `children` | The entries directly beneath this path (a namespace's members, a struct's methods) |
| `descendants` | The number of entries beneath this one at any depth |
| `instances` | The number of template instances reported under this entry; `0` for a definition that is not a template and for a generic that nothing instantiates |
| `templateParameters` | The template parameters of a generic definition as written (`["T"]`); `[]` for everything else |
| `hash` | `{"scheme", "signature", "body", "whole"}`, the canonical-form hashes of the definition (below); `null` for a namespace |
| `purity` | `pure`, `allocates`, `mutates_arguments`, `mutates_global` or `touches_world`: the worst level that the definition's body or anything it calls reaches (below) |
| `purityCause` | The path of the definition that makes the level (the definition itself when its own body does, else the callee, followed down to where the level starts; the first path in byte order on a tie); `null` when the level is `pure` |
| `pure` | `true` when the definition carries `[pure]` (docs/spec/transforms.md), else `false`; the compiler rejects a `[pure]` definition whose `purity` is not `pure`, so the two cannot disagree |
| `contracts` | `[{"kind": "require" or "ensure", "text": "..."}]`, the predicates of the definition's `require(...)` and `ensure(...)` transforms as the compiler holds them (`require` first; the text filters have rewritten operators to calls, so `result > 0` is `greater_than(result, 0i32)`); `[]` when it has none. The same text is in the signature `hash.signature` covers, so a changed contract changes that hash and is `contract_changed` among the change classes |
| `raisable`, `lowLevel` | Only in an outline made with `--lint=raise` (below): the raise lint's findings (`raisable`) and the deliberately low-level constructs (`lowLevel`) in the text of the definition, plus those of the definitions beneath it for an entry that has children (a namespace, a struct with methods); `0` for a stdlib definition, which the lint does not read |

**Hashes.** `signature` and `body` are the first 64 bits (16 lowercase hex digits) of the SHA-256 of the canonical AST
text of the definition (`compiler/syntax/src/ast/AstPrinter.cpp`, after semantic validation), and `whole` is the same over both texts
together. The signature text is the transforms (effects and contracts among them; `summary` is left out, so a changed
summary does not clear a review), the template parameters and the parameters, followed by the return type the
compiler resolved (so a body that infers another type changes it); the definition's name is not part of it, so two
functions that differ only in name have equal hashes (the structure lens finds duplicates that way). The body text is
the statements. The canonical text does not depend on how the source was written: `0i32` and `0`, `a + b` and
`plus(a, b)` give one hash, while a changed statement, effect or inferred type gives another. A hash covers the definition's own text only, not its callees, callers
or template instances; a template, and every instance reported under it, has the hashes of the template as written. The
`scheme` string (`canonical-ast-1`) names the canonical text and the way it is hashed: a change to either gets a new
scheme, so a stored hash of an older scheme is recognized as such (docs/architecture/AiWorkflowPlan.md, section 4.3).

**Purity.** The level is computed from what the bodies do, not from what they declare, by one analysis
(`compiler/sema/src/PurityAnalysis.h`, `Program::purity`) that the purity lens and the `[pure]` check read as well. Each
effect a body demands directly maps to a level: `heap_alloc` is `allocates`, `global_write` is `mutates_global`, and every
other effect (output, files, network, tasks, GPU, locks, atomics, channels) is `touches_world`. A write through a parameter
is `mutates_arguments`: an assignment, increment, decrement or collection mutator whose target is rooted at a `mut` or
`Reference`/`Pointer` parameter, or at the `this` of a `[mut]` method, or a call that hands such a root to a parameter the
callee writes through; a write to a local is not one. A `[host]` function is `touches_world`. A definition has the worst
level of its own body and of the definitions it calls, found by a fixpoint over the call graph, so a recursion does
not loop; a callee's write through its parameters counts for the caller only when the caller hands it one of its own
writable parameters (a local handed to a writer is the caller's own business). A namespace has the worst level beneath it. Limits: a template that nothing instantiates reports `pure` (its
body is only analysed per instance), a callee is resolved by name among the callees the validator recorded, and there is
no alias tracking, so a write through a local that aliases a parameter is not seen.

**Level.** `primec --emit=outline --lint=raise <file>` runs the raise lint (Raise lint, below) before writing the outline and
adds, at the end of every definition, `raisable` and `lowLevel`, and, after `definitions`, a `lint` object
`{"rule": "raise", "findings": [...]}` that lists each finding as `{"code", "rule", "definition", "file", "line", "column",
"endLine", "endColumn", "original", "replacement"}` (`file` as in `source`, the span 1-based with the end column one past the
last byte, `definition` the path of the innermost definition that holds it, `""` for none). A finding counts for the
definition whose span (the name to the closing `}`) holds its start, the innermost one. A construct is *low-level* when it is
one of: the identifier `Pointer`; the identifier `unsafe` or one ending in `_unsafe`; a call written with an absolute path
(`/std/math/sqrt(x)`, not a definition after a transform list); a call with template arguments written on it
(`convert<i64>(x)`). One inside the text of a finding is not counted, and a file the lint exempts has no low-level count. A
plain `--emit=outline` writes neither the keys nor the object and costs nothing more. The development area's level lens colors by
them (docs/spec/stdlib-reference.md, Outline display description).

**Coverage.** `primec --emit=outline --coverage <coverage.json> <file>` reads the document `primec --test --emit-coverage`
wrote (Tests, below) and adds, at the end of every definition, `coverage`: `{"reached": n, "total": n | null, "tests":
[paths]}`, or `null` for a definition the document does not list (a test, a stdlib definition, a struct). A namespace, or
an entry with children, sums what is beneath it (`reached` and `total` add up, `total` is `null` only when no definition
beneath it knows its size, `tests` is the sorted union). A file that is missing or is not a `coverageVersion` 1 document
is an error and no outline is written. A plain `--emit=outline` writes no `coverage` member. The coverage lens of the
development area colors by it (docs/spec/stdlib-reference.md, Outline display description); the editor makes the document
on a `Run tests` action only, never at launch or when a project is opened.

**Trust.** An outline made with `--coverage` also gives every definition `trust` and `trustCause` (docs/architecture/AiWorkflowPlan.md
section 5.3), the machine level of the ladder: a function or method (not a `[test]`) is `contracted` when it has a `require`
or an `ensure`, else `tested` when its `coverage` lists a test, else `none` (it compiles); `trustCause` is `null` for it. A
namespace, struct or sum takes the lowest level of the functions beneath it (ties: the path that sorts first) and names that
function in `trustCause`; one with no function beneath it, and a test, has `trust` `null`. Reviewed is the person's mark
(`/std/outline_metadata`) and is not part of the level, so a box can be tested and unreviewed. A plain outline has neither
member, because `tested` is unknown without the coverage document. `property_tested` and `proved` are not produced.

A namespace entry answers for what is inside it: its `effects.inferred` is the union of the effects beneath it and its
`descendants` the count beneath it. A namespace is an entry when it is written (`[namespace]`) or when a definition
lies beneath it.

The outline lists the program's own definitions (the primary file, its imports and `--library` interfaces) and the
stdlib definitions they reach through calls, directly or not; `--outline-stdlib` lists every stdlib definition the
compile loaded. Compiler-generated definitions (the boxes of `Function<R, A...>` values) are not listed. Trust,
coverage and raisable-construct counts are later versions; a version adds keys at the end
of an object and changes `outlineVersion` only when a key is removed, renamed or reinterpreted. Generic definitions
are read as parsed (as for `--emit=interface`), so a generic that nothing instantiates is listed too; its `callees` and
`effects.inferred` come from its instances and are empty without one.

The goldens are `tests/fixtures/outline/*.outline.json` (small programs and `apps/todo_web`); the test
`emit-outline ... matches the golden` rewrites them when `PRIMESTRUCT_UPDATE_OUTLINE_GOLDENS` is set, so a change of the
format shows as a diff of the JSON.

Project metadata. The `hash` keys above are what `.ps/metadata.json` stores a Reviewed mark against: the file lists, per
definition path, the `hash.whole` a person reviewed, the `hash.scheme` it was made under and the date, plus the stamp of
each summary text. It is sorted JSON with one definition per line (so it merges as text) and is read and written by
`/std/outline_metadata` (docs/spec/stdlib-reference.md, Project metadata). It is not generated by the compiler and no
outline key carries it.

### Library Archive
`primec --emit=lib <root.prime> -o <name>.psa` writes the library archive of a module (docs/architecture/ModulesAndLibrariesPlan.md,
sections 6 and 7): its interface, its symbol table and the unoptimized IR of its public functions, in one file. The
module is read as for `--emit=interface`: a file with the files it imports, no entry point needed (a stub stands in for
a missing entry, and an entry the module defines is lowered as that stub and dropped). `--with-sources` adds the
module's `.prime` files. `--library` consumes it (Compiling against a library, below).

**Code.** Lowering takes every public, non-generic function (a lifecycle helper excepted: it is expanded where it is used, so the interface carries it), the private operator helpers above, and every private function a generic or a lifecycle helper reaches of the module's own sources as a root (`host` and
`compute` functions have no IR body and are left out), whether or not another definition calls it, and lowers what the
roots call with them: a callee with two call sites or more, or a recursive one, is a function of the archive (a stdlib
one such as `/std/collections/slice/Read` too, which the link shares with the program's own copy), and a callee with one call site is inlined into its caller as in any
program. The IR is lowered for the VM target, which gives every function the address ABI (a struct, a `mut` parameter or
a string is one slot that holds an address or an index, and a `string` or `Pointer<T>` result is one slot too: the link relocates the string index with the library's literals; a consumer must call it with the same convention, so a
consumer target without that ABI is refused) and is not optimized or inlined: several passes are target-specific, so the link runs them on
the merged module. The module has `entryIndex` -1, its struct layouts, host imports, string table, source map and debug
slots; a stub entry that lowering needs stands in for `main` and is removed. A root the real-call ABI cannot take (an
argument pack, a `vector<T>` result that is not an owned local, ...) is a diagnostic that names the function and the reason: `public function
/packed cannot be compiled into a library: parameter `values` is an argument pack` (exit code 2, no file); so is a
parameter that is a sum, borrowed or by `Reference` or `Pointer` (`parameter `value` is a sum, which a real call does not
take: a function with a sum parameter stays inline`); a public function with a packed builtin `Result<T, E>` result is a function of the archive, the value one slot like a scalar,
and so is one whose result is a stdlib error struct (`FileError`, `ImageError`, `ContainerError`, `GfxError`): a struct one is returned in a block
of the caller's frame like any struct result, so no address of the callee's frame leaves it. A public sum result is a function of
the archive: the callee fills a block of the caller's frame like a struct result and the caller destroys the payload. A public
function with a `vector<T>` result is one when every `return` hands back a `mut` vector local it built: the callee copies the
record into a block of the caller, which owns the vector; any other vector result is refused (`its result `vector<i32>` is not
always a `mut` vector local the function built, ...`). A result,
receiver or body rule gets its own text (`its body uses `try``,
`it has an `on_error` handler`, `it is a helper of the canonical collections, ...`: a program expands every helper under
`/std/collections/` inline, while a library root there is refused only when it takes or returns a collection record, so a
helper with scalar parameters and result is a function of the archive). The source map
names each file relative to the root file's directory, so two checkouts of one source give one archive. Without `-o`,
the archive is `<root file name>.psa` in the output directory.

**Layout.** A fixed mark `PSLIBAR` and a line feed, the container version (u32, 1), the number of sections (u32), a
table with one entry per section (name length u32, name, size u64, SHA-256 of the payload as 64 hex digits) and then
the payloads in table order. Integers are little-endian. Sections are sorted by name:

| Section | Content |
| --- | --- |
| `code` | The serialized `IrModule` (`PSIR`, `serializeIr`) |
| `interface` | The text of `primec --emit=interface` |
| `manifest` | Lines of words: `primestruct-library 1`, `name <name>` (the root file's name without extension), `root <path>` (each owned namespace root, sorted: the first path segment of every public symbol, and below the stdlib the first three, so a stdlib library owns `/std/math/ColorRGB` and not `/std`), `stdlib <file>` and `stdimport <file> <path>` (only for a root file that lies in the stdlib: the file's path from the stdlib directory, `std/math/color.prime`, and the stdlib `import` paths it holds), `compiler <id>`, `irschema <version>`, `hash sha256`, `interface <hash>`, `target <triple>` (`any` for a library of PrimeStruct code only; the compiler's triple, `arm64-apple-darwin`, for a library with `[extern]` declarations or foreign calls), `library <name> <interface hash>` (each library the module imported, sorted by name) |
| `foreign` | Only in a library with foreign (C) code: the number of arguments (u32), then each `--link-arg` the library was built with (length u32, bytes), a relative file or `-I`/`-L` directory made absolute, and the `-I` of the root file's directory so `header="name.h"` is found. A program that links the library compiles its foreign calls with them, transitively through every library it links, so it needs no `--link-arg` for the library's C code |
| `sources` | Only with `--with-sources`: the number of files (u32), then for each, sorted by relative path: path length u32, path, size u64, text |
| `symbols` | The text of `primec --emit=symbols` |

`compiler` identifies the compiler build that wrote the archive: `src-<64 hex>`, the SHA-256 of the compiler's own source
files (`compiler/` and `runtime/`, not the executables, the UI or the embed API: each file adds its path, its size and
its bytes, in sorted order). The build computes it (`tools/compiler_source_id.cpp`) and compiles it into the support
library, so `primec`, an embed host and a test binary built from one source tree carry the same id and agree on which
archives they load, and loading an archive reads no executable. An archive written under an older id form (`uuid-<hex>`,
the linker's build identifier of the executable, or `sha256-<hex>`, the hash of the whole executable) is refused as one
from another compiler build. There is no timestamp and no host name in the file, and no absolute path except the `foreign` section's (a library with foreign code names its C sources and include directories): two builds of one source, and builds from two checkouts, are byte-identical. A library is
usable only by the compiler build and the IR schema version recorded in it; there is no binary compatibility promise.

**Reading.** `primec::readLibraryArchiveFile` (`primec/pipeline/LibraryArchive.h`) loads and verifies an archive. Each
case has its own message, and the ones about an archive that is stale or damaged end in `; rebuild the library`:

| Case | Message begins |
| --- | --- |
| not an archive (no `PSLIBAR` mark) | `not a library archive` |
| another container version | `library archive format version N is not the version this compiler reads (1)` |
| cut short, trailing bytes, sections out of order, a manifest or code that does not load | `library archive is damaged (...)` |
| a section whose SHA-256 differs from its table entry | `library section <name> changed since the library was built (its hash differs)` |
| another compiler build | `library was built by another compiler build (<id>, this compiler is <id>)` |
| another IR schema version | `library was built with IR schema version 39, this compiler uses version 40` |
| a foreign library of another target | `library was built for target <triple>, this compiler targets <triple>; rebuild the library for it` |
| another hash scheme | `library uses the hash scheme ..., which this compiler does not know` |
| manifest and symbol table with different interface hashes | `library manifest and symbol table name different interface hashes` |

The code must have no entry point. The checks run in this order: the container, the section hashes, the manifest, the
compiler build, the schema version, the interface hash, the code, the target.

**Foreign functions.** A public `[extern(...)]` function of a library is not IR code: the interface prints it with its
`extern` transform in place of `imported(<library>)`, and the program that imports it lowers each call as a foreign call
of its own (a library's own code that calls it carries the foreign import, which the link merges by symbol and
signature). A hybrid chain (`app` -> `db.psa` -> `sqlite_raw.psa`) therefore links with no `--link-arg` on `app`: the
foreign sections of every linked archive are added to the compile's link arguments.
An interface also carries what its declarations name: an opaque handle struct with its `raw`, `text` and `Destroy()` helpers
(the importing program frees the value where it goes out of scope), a `RawPointer<c_void>` result spelled as such, and
the `/std/ffi` types it refers to, which the importing program gets without importing `/std/ffi` itself.

### Generating Bindings
`primec bind <header> [options]` reads a C header and prints the `[extern]` declarations of it (docs/architecture/FfiPlan.md,
sections 5 and 6). It starts `primec-bindgen`, a separate executable that CMake builds next to `primec` when it finds the
libclang shared library (`primec` and the embedding library never link libclang or LLVM; `PrimeStruct_bindgen_isolation`
checks it). Without libclang `primec bind` reports that the tool was not built.

- **Options:** `-o file` (default standard output), `--namespace name` (default the header's stem), `--lib name`
  (the `lib` key), `--include name` (the `header` key, default the header's file name), `--prefix-strip prefix`,
  `--handle Type:destroy_function`, `--pure function`, `--only name` (repeatable), `--effects function:effect,effect`,
  `--c++`, `--std name`, `--instantiate ns::f<type>` (repeatable), `-I dir`, `-D macro`.
- **C++ (`--c++`, `b.foreignCpp(header)`):** the tool reads the header as C++ (the system include directories of the host
  `clang++` are added) and declares `abi="cpp"` instead of `"c"`. A class with a public constructor, destructor or method
  becomes a `layout(cpp_opaque)` class (docs/spec/transforms.md, C++ classes) named like the class in the namespace: each
  public constructor is `create` (a later overload `create_<parameter count>`), each method keeps its name (overloads
  numbered the same way), a `const` method is not `mut`, a static member is `cpp_static`, and the destructor is the
  handle's. A member declared `noexcept` returns its scalar or `void`; any other returns `Result<T, CppError>` /
  `Result<CppError>` (a constructor `Result<Class, CppError>`), so the call goes through the shared `ps_cpp_try`. A
  parameter is a scalar, `std::string_view` (`StringView`) or a byte `std::span` (`ReadSlice<u8>`/`WriteSlice<u8>`); a
  member with any other type is printed as `// skipped`. Free functions in namespaces are declared with the qualified C++
  name as `symbol` (scalars only), and `--instantiate ns::f<int>` declares one instance of a function template as
  `f_int`. Copy and move constructors, deleted members, operators and private members are not declared.
- **Output:** one `[public namespace extern(abi="c", ...)]` namespace after `import /std/ffi/*`, with the same bytes for
  the same input and options (declarations in source order, no timestamps or absolute paths). Functions map their
  C types: fixed-width and C scalars to `i8`..`u64`/`f32`/`f64`/`bool` or the `/std/ffi` aliases (`c_int`, `c_ulong`,
  `c_size`), `const char *` parameters to `c_str`, a byte pointer (`unsigned char *`, `void *`) followed by an integer
  named like a length to one `c_ptr_len`/`c_ptr_len_int` parameter, other pointers to `RawPointer<T>`, an incomplete struct
  to `c_void` (a handle type when `--handle` names it: the generated `[opaque handle destroy(...)]` struct, and pointers
  to it cross as `RawPointer<c_void>`), a complete struct to a `[struct layout(c)]`, and a pointer result to
  `RawPointer<c_void>` (or the handle, for a handle type). `--prefix-strip` removes a prefix from names and the declaration
  keeps the C name as `extern(symbol=...)`. Enum constants and object-like integer macros become `effects(none)`
  functions that return the value. A declaration the surface cannot spell (a variadic function, a function pointer) is
  printed as a `// skipped name: reason` comment, never dropped silently.
- **Build graph:** a `Foreign` library with a header and no `bindings(path)` runs the tool inside its step (stdlib-reference,
  `Foreign`), so `make.prime` can say `b.foreignC("zlib.h")`, `linkLib("z")` and nothing else.

### Compiling Against a Library
`primec [--emit=...] --library <name>.psa [--library ...] <program.prime>` compiles a program against library archives
(docs/architecture/ModulesAndLibrariesPlan.md, sections 8 and 9) and links it with their code. Each archive is loaded and verified
as in Library Archive, Reading, with the message prefixed `cannot use library <path>:`.

**Import.** `import</ui>` (a logical import path that lies in a namespace root the library owns, `/ui/button` is in the
root `/ui`, or above one, `import</std/math>` names the roots `/std/math/ColorRGB` and `/std/math/Vec2` of two
libraries and splices both) splices the library's interface text into the source once, as a source unit of its own
(`SourceUnitKind::Library`, shown in diagnostics as the archive path, and listed by `--emit-deps`), however many imports
name it. The text is then ordinary source: `import /ui/*` and full paths work as in a program that defines the module.
An `import</root>` no library owns is `failed to read import`.

**Ownership.** A library owns the roots its manifest lists, and nothing else may define a path in them. Two libraries
whose roots are the same, or one inside the other, are refused when the set is loaded
(`library other and library ui both own /ui`). A definition in the program's own sources (the primary file and its
imports, not a library interface or the stdlib) at or below a root a library owns is
`/ui/draw is owned by library ui`, whether or not the program imports the library. A name that only starts like a root
(`/ui2`, `/app`) is not owned. Without `--library` nothing is checked.

**Stdlib libraries.** A library built from a file of the stdlib (`primec --emit=lib stdlib/std/math/color.prime`) owns
roots below `/std`, one per entry of its module (`/std/math/ColorRGB`, `/std/math/linearToSrgbChannel`), so the libraries
of the files of one module family (`color` and `vector` of `/std/math`) link together, and two that own overlapping roots
are refused as above. It also stands for its stdlib file: the stdlib pass of a program that links it does not read the
file (lazily or whole; `--emit-deps` does not list it) and splices the file's stdlib imports and the library's interface
(once) instead, so `import /std/path/*` alone brings the interface of the path library and `/std/text/*` for its
`StringView` parameters; `import</std/path>` before it is allowed and does the same splice first. The modules of the
family that have no library (matrix, quaternion) come from the stdlib source as before.

A struct of a library that holds a `Function` field carries the field's box in the interface: the box struct (four
slots: the addresses of the invoke, clone and release routines of its closure, and the closure's heap block), its `Copy`
and `Destroy` (which clone and release the block through the addresses) and an imported `call` (which calls through the
invoke address). The box holds no list of closures, so a program converts its own closure to it
(a lambda passed to `router.add` of a library `Router`): the program writes the routines of its closure and the
library's code calls them by address once the program and the library are linked. A closure may not need more effects
than the library's `call` declares.

**Slices.** A borrowed slice crosses the library boundary as a data address and an element count. A `ReadSlice<T>`
or `WriteSlice<T>` parameter of a public library function (or of a function a library declares) is passed as the
address of the caller's slice record, whose two slots are the data address of the first element and the element count;
the callee reads and, for a `WriteSlice<T>`, writes the elements through it and copies nothing, so the slice stays the
caller's and a `mut` or by-value parameter alike borrows. The record has the same two slots for every element type. The call site
passes a slice it holds or one a call returns (`total(v.view())`); a slice stays a borrow, so the library must not keep
it past the call. `/std/http` is a library root on this rule: `parseRequestBytes` takes a `ReadSlice<u8>` receive
buffer.

Not every stdlib file is a library root: a public function whose parameter or result is another collection record (a
`vector<T>`, a `Result`, an `array`) is refused by the shape rule of the address ABI. The way out is a root file of
scalar, struct and slice functions (or one that wraps the code behind them); a program that only needs the file's code
imports it as source, `import /std/http/*`.
`stdlib/std/gfx/gfx.prime` is refused the same way (`Device/create_mesh` takes an `array`), and
`stdlib/std/build_runner/build_runner.prime` is not a root of its own: it calls the `build` function of the program
that links it. The stdlib files that are refused for a missing name rather than a shape (matrix, quaternion, image, web,
ui/native, build, text/view, collections/map) are tracked as bugs in `docs/roadmap/todo.md`, not as rules.

**The marker.** `[imported(<library>)]` declares a function the library defines. The declaration has an empty body and
an explicit return type, is not generic, and names exactly one library; each rule is a semantic diagnostic
(`imported declaration must have an empty body: /f`, `imported declaration requires an explicit return type: /f`,
`imported takes one library name, as in imported(ui): /f`). The marker is valid only in the interface of the library it
names: in any other source it is `imported is only valid in a library interface: /f`, and in the interface of another
library `imported(other) in the interface of library ui: /f`.

**Lowering and link.** A call of an imported function is a call of an import function (`IrFunction::isImport`) that
names the library. The link runs inside `prepareIrModule`, right after lowering and before validation and the
optimizer, so every back end sees one module: each library is merged by name (docs/spec/vm-design.md, IR link),
and `undefined symbol /ui/draw (library ui)` is reported for an import no library defines. Three decisions:

- *ABI.* An imported function is always called with the address ABI the archive was lowered with (a struct, `mut`,
  `this` or a string is one slot, a struct result goes through a block of the caller). A target without it (x86_64
  native, GLSL) is refused: `linking a library needs a target with the address ABI (the
  vm, optexe, optcpp, cpp, exe, wasm and arm64 native): /ui/add is imported from library ui`. A declaration whose shape the ABI cannot
  take is `imported function /f cannot be called on this target: <reason>`.
- *Reachable functions only.* The program carries the functions it reaches, not the archive: the link starts from the
  functions the program imports and follows the calls of each definition through every supplied library (the closure is
  by name, so the order of the `--library` options does not change the result). A function nothing reaches is left
  behind with the host imports, strings and debug entries only it read, so a program that imports nothing of a library
  is the module it would be without the library (`functions: 1` in a dump). The struct layouts of the archive are
  merged whole.
- *Shared routines.* The archive holds the stdlib routines (`/std/...`) its roots reached as real calls, and the program
  lowers the same routines under the same names. A routine under `/std` that both define is one: the program's copy
  stays, the archive's is dropped, and the archive's callers use it. They are not compared; both come from the same
  stdlib source. The stdlib routines a library owns are not in this set: the program does not read their source. Any other name defined twice is `cannot link library ui: duplicate definition of /ui/f`.

**Sets of libraries.** A library compiled against another (`--emit=lib --library base.psa`) keeps the calls of its
functions as imports and records the library in its manifest. A set is checked when loaded: `library mid needs library
base` when `base` is not supplied, `library base changed since library mid was compiled; rebuild` when its interface
hash differs from the recorded one, `library base is supplied twice`. The link also checks that each interface the
program was compiled against is the archive's (`library ui changed since this program was compiled; rebuild`). A
program that uses no `--library` compiles as before.

**Uses.** `--emit-uses <file>` (or `--emit-uses=<file>`, on `primec` and `primevm`) writes, after a successful compile,
the library symbols the program resolved, one line each, `<path> <library> <signature hash> <content hash>`, sorted by
path, without duplicates, with the hashes of the library's symbol table (`--emit=symbols`). The walk starts at every
definition and execution of the program that is not a library's and follows names, resolved call targets and type
arguments through the library definitions it reaches, so a generic the program instantiated is listed under the
generic's path together with the private functions and types its body reaches (a function the library compiled is
listed, what its body calls is not: that code is in the archive). An overload is listed with its siblings. A program
that imports a library and refers to none of its symbols writes an empty file, and so does a compile with no
`--library`. The flag changes no other output; a file that cannot be written is a diagnostic and exit code 2, and a
failed compile writes no list. The build graph keys a step on this list (docs/architecture/ModulesAndLibrariesPlan.md, section 11).
```
import</ui>
import /ui/*

[return<i32>]
main() {
  return(add(1i32, 2i32) + sub(5i32, 1i32))
}
```
With `ui.psa` built from a module of five public functions, `primec --emit=optcpp --library ui.psa --emit-uses main.uses
main.prime -o main.cpp` leaves `main.uses` holding two lines, `/ui/add ui ...` and `/ui/sub ui ...`.

### Build Command
`primec build [--dry-run] [dir] [options]` finds `make.prime` in `dir` (default: the working directory) and runs it as a
build script (docs/architecture/BuildSystemPlan.md). It is the ordinary compile of that file with `--profile build --emit=vm`, so
the sandbox of the profile applies and a flag after `dir` such as `-I <dir>` or `--allow-effects` is passed on. The
entry is the stdlib function `/std/build_runner/run` (`stdlib/std/build_runner/build_runner.prime`): it constructs a `Build`, calls
the script's `build`, and writes the export of the returned graph to standard output. `primec` makes it reachable by
appending `import /std/build_runner/*` (a module of its own, because `import /std/build/*` takes every file of that folder, which `primec build` adds to the import allowlist) after the last line of the script, so line numbers in a diagnostic are lines of
`make.prime`, and the script's own `main`, if it has one, is not run.

```
primec build --dry-run tests/fixtures/build/project
```
prints the deterministic JSON of `tests/fixtures/build/build_graph.golden.json`, the same text the graph prints from a
plain program that builds those nodes. A directory without `make.prime` exits with 2
and `no make.prime in <dir>`; a type error, an effect outside the ceiling (`io_out` is one) or an import outside the
allowlist fails like any compile, with the position in `make.prime`. `primec` without `build` as its first argument
behaves as before.

Without `--dry-run` the command runs the graph: it starts `primec build --dry-run` on the same arguments for the graph
(so a broken script reports the diagnostics of an ordinary compile), parses the export and runs every `compile` and
`executable` node as one `primec` process with the project directory as its working directory. A step's compiler
settings become flags: `--emit=<kind>`, `-O<level>`, `--entry`, one `--import-path` per path, `--transform-list`,
`--default-effects` (an empty list leaves the default effects of `primec`), one `--link-arg` per argument,
`--out-dir <out-dir> -o <output> <source>`. Paths in a step (source, import paths, link arguments) are relative to the
project directory.
`--out-dir <dir>` (default `<dir>/out`) is where outputs are written; `--jobs N` (default: the core count) bounds the
steps that run at once. Both are options of the command and are not passed on to the compile of the script. Each
finished step prints `built <id>` to standard output, in id order. A failed step prints
`primec build: step <name> (<id>) failed` and the compiler's diagnostics to standard error, steps that had not started
print `... skipped after a failure`, and the exit code is 1. A graph with a problem
(duplicate id, link to a missing target, a cycle of libraries) runs nothing and exits 1 with the problem. There is no
command step.

Libraries in a graph. A `library` node is a compile step with `--emit=lib` (no `--entry`) whose output `<name>.psa` goes to
the output directory. A `link` edge from an executable, a compile step or another library to a library makes the runner
pass `--library <out-dir>/<name>.psa` for the whole transitive closure of the libraries the step links (an executable
that links `mid`, which links `base`, is compiled with both, as a set must be complete) and start the step after them.
Libraries build in parallel with each other; a library that several steps link is one node, so it builds once. A library
that fails to build is reported by name, and the steps behind it are skipped. A cycle of libraries is a problem of the
graph. The cache is the one of Library steps below: a step that links libraries is rebuilt only when a symbol it used
changed.

Function steps. `b.step(name, inputs, outputs, source, function)` (`/std/build`, TODO-5919) adds a step that is a
PrimeStruct definition: `primec build` compiles the file `source` (relative to the project; the project directory is an
import path) with `function` as the entry, in the process of `primec`, and runs it on a VM thread next to the other steps
(at most `--jobs` steps at once; a task the definition spawns runs on its own thread too). The definition takes no
arguments and returns `i32`; 0 is success, any other value fails the step (`build step <name>: <function> returned <n>`).
Sandbox: the compile holds the definition to an effect ceiling of `heap_alloc`, `file_read`, `io_out`, `io_err`, `task`,
`atomic`, `lock` and `channel`, so it cannot declare `file_write`, `net_io` or `build_run`; the effect list the definition
declares is the sandbox inside that ceiling. It writes files with `write_output` of `/std/build_step`, whose host call
refuses a path outside the output directory with `build step <name> writes outside the output directory: <path>`, so the
step fails and prints that. What the definition prints is kept and shown only when the step fails. Declarations: every
input must be a file of the project (`the declared input <path> is not a file`), every output must be a place inside the
output directory, and a step that returns 0 without writing a declared output fails (`the step did not write its
declared output <path>`). Compiling is done one step at a time before the steps run, because the compile pipeline keeps
process-wide state; running is parallel. Steps are not ordered with respect to each other unless the script says so:
`b.after(stepId, dependencyId)` (call it after `stepId` is added; the ids are the node ids, `"compile:generated"` and
`"step:gen"`) makes `stepId` start only when `dependencyId` has finished successfully, so a generator and the compile of
what it writes build in one stage. It works between any two steps (compile, copy, function), is exported as
`"after":[ids]` (sorted, without duplicates; a node without edges has no `after` member, so an unchanged graph prints as
before), and the cache stays per step. When a step fails, no further step starts: the steps behind it are reported as
`skipped after a failure`. A dependency that is not in the graph (`step <id> waits for a missing step <dep>`) and a cycle
(`step <id> is in a cycle of after edges or waits behind one`, for every step that never becomes ready) are problems of
the export, and the runner checks the edges again before it starts anything. In a subproject the ids in `after` are
prefixed with the folder like the node ids. A step that needs a file another step wrote can also run in a later stage
(`graph.run()`), as the generator example below does.
Cache: a function step is cached in `.ps/cache` like a compile step. Its key is the hash of the compiler, the file, the
function, the inputs, the outputs and the output directory; its entry holds the hash of every file the compile read (the
file, the files it imports, the stdlib) and of every declared input, and the hash of all outputs. The step is up to date
when the key, all those hashes and every output are unchanged, so editing the definition, a helper it imports, an input
or an output re-runs only this step, and a step that is up to date is not even compiled. A file the definition reads
without declaring it as an input is not tracked.
Export: the node is `{"id":"step:<name>","kind":"function","name":..,"source":..,"function":..,"inputs":[..],"outputs":[..]}`
and the export has `"selfContained":false`, because only the runner can execute the graph. `primec build --dry-run` also
compiles each function step and adds `"closure":[..]` after `outputs`: the files of the import closure that are inside the
project (relative, sorted; the stdlib belongs to the compiler version and is not listed). A step file that does not compile
fails the dry run with `primec build: step <name> (<id>) does not compile` and the compile diagnostics. In a subproject
the `source` and `inputs` are rebased like other paths; the `outputs` are not, because the definition writes them by
name.

```
b.step("gen", inputs, outputs, "tools/gen.prime", "/generate")   // writes out/generated.prime
```

Stages. A script that must read what a step wrote (the files a generator produced) calls `graph.run()` on the graph it
has built so far and then builds a second graph; `build` declares `effects(build_run, ...)`, which the profile grants
(a definition that calls `run` without declaring it is the ordinary `requires build_run effect` diagnostic, and a
subproject script is not granted it, see Subprojects). The command starts the dry run once per
stage with the internal option `--stage <n>` (default 0), which reaches the script as its first program argument:
the `run` that is call number `n` writes the export of the graph it was called on, with `"incomplete":true` after
`problems`, and ends the script, so nothing after it executes; an earlier `run` returns at once. The command runs
that graph and starts stage `n + 1`, until a dry run finishes without an incomplete export, which is the graph
`build` returns. So `primec build --dry-run` shows the first stage and the marker, because the later stages depend on
results that do not exist yet. Output: a build with more than one stage prints `stage <k>` before the steps of stage
`k`; a failed stage stops the build. The stages share one cache, so a step that a later graph repeats is `up to
date`; each stage reads the file system again, so a glob after a `run` sees the files the stage wrote. A script that
is run as a plain program (no stage argument) treats `run` as a no-op. A script with more than 256 stages is an
error. A function step (above) can write PrimeStruct source, so the first stage of a script can generate the files that
the second stage compiles (`tests/unit/backend_host/test_build_function_steps.cpp`).

Subprojects. `b.subproject("dir")` (`/std/build`) includes the graph of `<dir>/make.prime`; the call only records the
folder, in `"subprojects":[...]` of the script's own export. `primec build` runs the project's script, then the script of
every folder named, and the scripts those name, each in a `primec build --dry-run --raw` VM run of its own (the internal
option `--raw` prints one script's export alone; the scripts of a level run at once), and merges the exports. The
plain `--dry-run` prints the merged graph, so a project that names no subproject prints exactly the export of its script.
A subproject runs with its folder as the project directory of its script, under the options of the project and an effect
ceiling without `build_run`: a subproject script that declares `build_run` or calls `Graph.run` fails like any script
outside the ceiling, with the position in `<dir>/make.prime`; only the root script has stages. Merging: a node's id and
the ends of a link get the prefix `<dir>/` (`app/exe:app`), the output name moves under the folder (`app/app`, built in
`<out-dir>/app/app`), and the paths of the node that are relative (source, import paths, watched directories, and the
link arguments that are not options and name an existing file of the subproject) become relative to the project root
(`app/src/main.prime`); an absolute path stays. The problems of a subproject get the prefix `<dir>: `. The merged nodes
are sorted by id as in a single export, and `"subprojects"` is dropped. `<dir>` is the folder relative to the project root,
normalized (`a/../shared` is `shared`), so a folder two scripts name is run and merged once (a diamond). A folder outside
the project (absolute, or reaching `..` past the root), one without `make.prime` and an inclusion cycle are diagnostics:
`primec build: make.prime: subproject "../x" is not a folder inside the project`, `... subproject "x" has no make.prime
(<path>)` and `primec build: subproject cycle: make.prime -> a/make.prime -> make.prime`. Each script keeps its own script
cache in its folder's `.ps/cache`, whose entry lists every file that script's compile read, so editing a subproject's
script or an import of it recompiles that script only; the step cache of the merged steps is the project's and keys on the
rebased arguments.

Options. `b.option(name, default[, description])` (`/std/build`) declares an option and returns its value for this run:
the value of `--option name=value` when the command line has one, else the default. The type is the type of the
default: `bool` (`true` or `false`), `i32` (decimal, optional `-`, within the 32-bit range) or `String` (any text,
which may be empty). `--option` is repeatable and may stand anywhere after the directory (`--option=name=value` also
works); the value is everything after the first `=`. The runner passes the options to every script of the build, as the
program arguments after the stage (`name=value`, sorted by name so the flag order does not matter), so the project
script, each subproject script and each stage see the same values; they are not part of the compile of the script, so
changing an option does not recompile it (the script cache key is unchanged), while a script that branches on an option
exports a different graph and so different step keys: only the steps the option changes run again. The export lists the
declared options after `problems`: `"options":[{"name","type","default","description","value"[,"error"]}]`, sorted by
name, with the default and the value as text (an entry has `"error"` when the given value is not of the type; its
`value` is then the default). Declaring a name again with the same type and default is one declaration; another type
or default is a problem of the export. Subproject options are merged by name: one entry per name, and a clash of type
or default is a problem prefixed with the folder. Diagnostics (exit code 1 unless noted; no step runs): a value of the
wrong type, `primec build: option level (i32) expects a 32-bit integer, got "2.5"`; an `--option` no script declares,
`primec build: unknown option nope (declared: level, native_ui)` (or `no script declares options`), which a staged
script reports only after its last stage because a later stage may declare it; an argument without `=`, with a name
that is not a name (letters, digits, `_`, `-`, `.`, starting with a letter or `_`), or without its value, and a name
given twice (`--option a was given twice`) are command errors (exit code 2). `--list-options` prints one line per
declared option, `name: type, default <default> - description` (a `String` default is quoted, an empty description is
left out), sorted by name, or `no options`; for a staged script it lists the options declared up to the first `run`.
There are no environment-variable options and no option files.

Glob inputs. A script that expands a pattern with `/std/glob` (docs/spec/stdlib-reference.md) passes the directories
the glob listed to `b.watch("compile:app", listed)`, after the target is added. The graph export then carries
`"inputDirs":[...]` on that node (sorted bytewise, without duplicates, written only when there are any), and a watch of a
target that is not in the graph is a problem of the export. The cache file of the step has one `dir <hex> <path>` line
per watched directory: the SHA-256 of that directory's listing, one level, names and kinds (file, directory, other)
sorted bytewise. A name that appears, disappears or is renamed in a watched directory, or a directory that vanishes or
turns into a file, makes the step stale; a file rewritten in place does not (a compile step hashes the files it read
itself). The runner does not know which entries matched, so a new file that does not match the pattern but sits in a
watched directory also runs the step. The sorted list of watched directories is part of the step key, so a script that
starts to watch another directory is a different step. A relative path is relative to the project directory.

Incremental builds. Each step has a cache file in `<dir>/.ps/cache/` (not committed; `.ps/cache/` is in `.gitignore`),
named after its id. A step is skipped, and prints `up to date <id>` instead of `built <id>`, when its output exists and
nothing it depends on changed. The file is text: the line `primestruct-build-cache 1`, `hash sha256` (the scheme; a
file of another scheme is ignored), `key <hex>`, `output <hex>` and one `dep <hex> <path>` line per input. The key is
the SHA-256 of the hash scheme, the SHA-256 of the running `primec` executable (the compiler version) and the compiler
arguments of the step (emit kind, optimization, entry, import paths, transforms, effects, link arguments, output
directory, output name, source). The inputs are the files `--emit-deps` listed for the step's last run (the primary
file, its imports and the stdlib files it included; `/std/math` is builtin and never listed) and every link argument
that names an existing file. A step is current when the key is equal, the output has the recorded content hash, and
every input still has its recorded content hash and every watched directory its recorded listing hash; file times play
no part. A step that fails, or whose inputs cannot be hashed, leaves no cache file. Deleting `.ps/` or a damaged cache file makes the steps run again and produce the same
bytes. Not covered: a file that appears earlier on an import path than the one a step read (the compiler lists only
files it read) and environment variables a host toolchain reads. There is no shared cache.

Library steps. A compile step of the graph can name library archives (`"libraries"` in the `compiler` object of its node, paths relative to the project); each becomes one `--library <path>` argument, so the paths are part of the key but the archives are not inputs: they are left out of the `dep` lines. Such a step is run with `--emit-uses` as well, and its cache file holds one `use <library> <signature> <content> <closure> <path>` line per library symbol the compile used. The signature and content hashes are the ones of the use list; the closure hash is read from the archive's symbol table when the entry is written (a use list names public symbols only, and a body change of a private function a used function calls moves the closure hash and nothing else). The step is up to date, whatever else the archives hold, when its key, output and inputs are current and every used function name (overloads share one name) still has exactly the recorded signature, content and closure hashes in the symbol table of the library with that name. A changed body of an unused function, a new public function and a changed signature of an unused function leave the step up to date; a change under a used name, a removed library, or an archive that cannot be read runs the step. The output of a step that stays up to date can differ from a fresh link only by the code of library functions the program cannot reach. A library step whose uses cannot be read or matched leaves no cache file.

The compiled `make.prime` has a cache entry of its own in the same directory (`make-script-<digest>.cache` and `.cache.ir`): the serialized VM IR of the script, keyed by the compiler version, the compile arguments, the text of the script (with the appended runner import) and the import paths, with the content hashes of every file the compile read as dependencies. `primec build` (and `--dry-run`) loads a current entry instead of compiling the script and then runs it, so the script's globs and file reads happen on every run; a script that fails to compile stores nothing. The same limits apply (a file that appears earlier on an import path is not seen).

The effect ceiling (`--allow-effects`) checks user code: definitions whose source is a
stdlib file are trusted, including both `/std/` definitions and stdlib types that live outside `/std/` such as `/File`
(whereas user definitions declared inside `namespace std` are still checked). That is why the runner can
write to standard output under a ceiling of `file_read,heap_alloc,build_run` while `make.prime` cannot declare `file_write`.

### Dump one definition

`--dump-definition <path>` limits a `--dump-stage ast-semantic` or `--dump-stage ir-lowered` listing to one
definition, found by the path the outline reports it under. For `ast-semantic` the output is the usual `ast { ... }`
holding that definition only; for `ir-lowered` it is the `function <n> <name> ...` listing of the function the
definition lowers to (the same lines the whole-module dump prints for it, without the module header). A template is
reported under its own path and has one definition per instance: `--dump-instance <n>` (from 0, in path order)
selects one, the default is the first, and the output starts with a line that names the choice
(`instance 0 of 2: /shop/larger__t1a2b3c4d`). A path that is only a namespace dumps every definition beneath it.

Errors are a diagnostic naming the path or flag and exit code 2: a path with no definition, an instance past the last
one, `--dump-instance` for a definition that is no template or without `--dump-definition`, an `ir-lowered` dump of a
definition with no function of its own (not reached from the entry point, or inlined at every call), and
`--dump-definition` with any other stage (or none).

```
primec --emit=vm --dump-stage ir-lowered --dump-definition /shop/double_it app.prime
```

### Raise lint

`primec --lint=raise <file>` reports the constructs of the program's own source files that are lower-level than they
need to be: a plainer spelling of the same construct compiles to the identical program (docs/architecture/AiWorkflowPlan.md,
section 8). It is never on by default and writes nothing; the exit status is 0 whenever the program compiles. A program
that does not compile reports its error as any compile does.

Every finding is a warning with a stable code, the span of the text to replace and the replacement, so an AI or a
person fixes it without judgement. The lint rewrites each candidate in the file text and compiles the program with the
rewrite applied (the file is read from memory; nothing on disk changes). A candidate is reported only when the
canonical form of the whole program is the same with and without it: the validated AST and the generic definitions as
written, printed by `compiler/syntax/src/ast/AstPrinter.cpp`, which is the text the definition hashes of the program outline are taken
from. A rewrite that would pick another type, resolve another call or change a template instance is not reported. The
candidates of one rule are compiled together and the set is halved when they differ, so a program whose findings all
hold costs two compiles per rule and each rejected candidate adds about two more.

| Code | Rule | Finding |
| --- | --- | --- |
| `PSL0001` | `literal-suffix` | a number written with a type suffix (`0i32`, `1.5f32`, `7u64`) that the plain literal gives anyway |
| `PSL0002` | `operator-call` | a call of an operator helper (`plus(a, b)`, `less_than`, `and`, `not`, `negate`, ...) that reads as the operator; the replacement is parenthesized where its neighbors would bind into it |
| `PSL0003` | `index-call` | `at(values, i)` that reads `values[i]`; a member `x.at(i)` is left alone |
| `PSL0004` | `control-call` | an `if`, `while` or `loop` call in statement position with closure arguments, which has the block form `if(c) { ... } else { ... }`; an `if` whose value is used stays a call |
| `PSL0006` | `inferred-binding-type` | a local binding `[T] name{init}` whose written type is the type inference gives (`[T mut]` becomes `[mut]`); a parameter, a field, `[i64] wide{9}` (inference gives `i32`) and a binding inside a generic keep their type |
| `PSL0007` | `inferred-template-arguments` | a call `name<T>(...)` that resolves to the same instance without its template arguments; `convert<T>`, a declaration and `twice<i64>(5)` (inference gives `twice<i32>`) are left alone |
| `PSL0008` | `method-call` | a free call `name(x, ...)` written as `x.name(...)` when the validator resolves both to one target (`count(v)` and `v.count()` for a vector); a call whose method form reaches another target, such as a free `area(shape)` next to a `/Shape/area`, is left alone |

The two inference rules need a comparison that the other rules do not: the canonical form keeps the written type of a
binding and the template arguments of a call, so `[i32] step{2}` and `step{2}` never print equal. For these rules the
lint compares `inferredCanonicalProgramText` (`compiler/driver/src/CanonicalProgramText.cpp`): the validated AST with the written
type of every local binding left out, the definitions as parsed with the written types and the template arguments of
their calls left out (the validated AST holds what a call resolved to, so `twice<i32>(4)` and `twice(4)` are equal exactly
when both name the same instance), and the type the compiler resolved for each local binding (the `local` binding facts
of the semantic product, `int` and `float` read as `i32` and `f32`). A rewrite is reported when that text is equal with and
without it; generics keep their written types and arguments, so nothing in a generic body is reported.

`method-call` compares `callCanonicalProgramText` (same file): the validated definitions with every call printed through
the path it resolved to, as the outline's definition hashes do, and the definitions as parsed with method calls read as free
calls. `count(v)` and `v.count()` give one text when both reach `/std/collections/vector/count`, and different text when
the method form finds another function.

The files linted are the primary file and the user files it imports (the standard library is not). Files that
docs/guides/CodeExamples.md (Stdlib Style Boundary) classes as bridge or substrate code are exempt wherever they are; the list
is `ExemptPatterns` in `compiler/driver/src/RaiseLintExemptions.cpp` and `scripts/checks/check_raise_lint_exemptions.py` keeps it equal
to the document. Findings are sorted by file, line, column and code, so the output is a function of the files.

With `--emit-diagnostics` the findings are the usual diagnostics JSON on stderr; each has `"severity":"warning"`, the
rule's code, `primary_span` (the text to replace, 1-based, the end column one past the last byte) and a `fixes` array:

```
{"code":"PSL0002","severity":"warning","message":"`plus(...)` reads as an operator: write `a + b`",
 "primary_span":{"file":"/work/app.prime","line":4,"column":15,"end_line":4,"end_column":25},
 "related_spans":[],"notes":["rule: operator-call","replace `plus(a, b)` with `a + b`"],
 "fixes":[{"span":{"file":"/work/app.prime","line":4,"column":15,"end_line":4,"end_column":25},"replacement":"a + b"}]}
```

Without it each finding prints as `file:line:column: warning: message [code]`.

```
primec --lint=raise --emit-diagnostics app.prime
```

### Formatter

`primec --format <file>` writes the file in the canonical layout of docs/guides/CodeExamples.md (Formatter) to standard output;
`primec --format --write <file>` rewrites the file in place when its text changes and prints nothing. The layout is
`formatSourceText` in `compiler/driver/src/SourceFormatter.cpp`: it reads the file as tokens (`Lexer`) and writes only the
whitespace between them, so it is idempotent and keeps every token. `compiler/driver/src/FormatCommand.cpp` compiles the program
as a module (as `--lint=raise` does), formats the named file, compiles the program again with the formatted text in
place of the file (`ScopedSourceOverrides`) and compares the canonical form (`CanonicalProgramText.h`, the text the
outline hashes come from) with the first compile's; a different form is an error and nothing is printed or written, so
every output of the formatter keeps `hash.whole`, `hash.signature` and `hash.body` of every definition. A program that
does not compile and a file that does not lex are diagnostics with exit status 2, as is a file with a comment: the lexer
keeps comments out of the token stream and the language documents with `summary(...)`
(docs/architecture/AiWorkflowPlan.md, section 6.2), so the first version names the comment (`file:line:column`) instead of dropping
it. Only the named file is formatted. The raise lint's fixes (`--lint=raise`) are separate: the formatter never rewrites a
spelling.

`primec --lint=format <file>` makes unformatted code a finding: for each of the program's own source files (the files the
raise lint reads, bridge and substrate files exempt) whose text differs from `formatSourceText`, one warning with code
`PSL0005` (rule `format`) spans the whole file and carries the formatted text as its fix, as JSON with
`--emit-diagnostics` and as `file:1:1: warning: ... [PSL0005]` text otherwise. A file is reported only after the program
compiled with the formatted text has the same canonical form (the check of `--format`); a file with a comment or that does
not lex is left out. It is off by default, writes nothing and exits 0 whenever the program compiles
(`compiler/driver/src/FormatLintCommand.cpp`).

The editor's development mode has Run > Format Document (command 1000079, cmd+alt+f): it runs `primec --format` on the saved
file of the active tab in a process, and the output replaces the tab's text with one range replacement, so one undo step
brings the old text back and nothing is saved. A tab with unsaved edits is refused (the compiler reads the file), and a failed
run keeps the text and shows the compiler's message in an alert. There is no format on save.

```
primec --format app.prime
primec --format --write app.prime
```

### Tests

`primec --test <file>` compiles the program as a module, finds the `[test]` definitions (docs/spec/transforms.md) of the
program's own files (not the stdlib's), and runs each on the VM in sorted path order, compiling the program once per test
with that test as the entry point. A test passes when it ends normally and fails when it faults or returns a non-zero
`i32`. The assertion is the existing `require(...)` contract of a helper and the VM's faults; there is no assertion
library. Output, in this order and nothing else besides what the tests print:

```
pass /a_first
fail /fails_require: requirement contract failed on /checked: greater_than(n, 0i32)
2 passed, 1 failed
```

**Coverage.** `primec --test --emit-coverage [-o coverage.json] <file>` also counts the instructions each test runs and
writes one JSON document to the `-o` path (to standard output when there is none, and the pass/fail report then goes to
standard error). The tests run unoptimized and stepped through the VM's debug session (`runVmTest`, the
`beforeInstruction` hook), so nothing is instrumented and a run without `--emit-coverage` takes the plain VM path with no
hook. An instruction belongs to the definition whose source span holds the position the module's source map gives it
(code a definition had inlined still counts for it); across the tests' modules it is known by that position and its
place among the instructions of the position.

```
{
  "coverageVersion": 1,
  "tests": ["/reaches_first", "/reaches_second"],
  "definitions": [
    {"path": "/app/first", "reached": 3, "total": 3, "hits": 3, "tests": ["/reaches_first"]},
    {"path": "/app/never", "reached": 0, "total": 2, "hits": 0, "tests": []}
  ]
}
```

`definitions` lists the non-generic functions and methods of the program's own files except the tests, sorted by path;
`reached` is the instructions that ran at least once, `total` the instructions the definition has (the tests' modules hold them; a definition no test calls is not in any test's module, so one more lowering of the program, run by no one, with each such function as a root, gives its size, and a function that lowering cannot take as a library function stays `null`), `hits` the executions and `tests` the tests that ran an instruction of it. The document is byte-identical across
runs.

A program without tests prints `no tests` and exits 0. The exit status is 1 when a test failed, 2 when the program does
not compile (including a malformed `[test]`) and 0 otherwise. The outline merges the coverage document with `--coverage` (Program Outline, Coverage).

**Property tests.** A `[test]` with parameters is a property. `primec --test` runs it on generated inputs and reports
`pass /name (100 trials, seed 1)` when none fails. The parameters are fixed-width integers, `bool`, enums, structs of
those, `vector<T>` of those and `array<T>` of those (an `array<T>` only as a parameter of its own, at most two); a test
returns `void` or `i32`. The assertion is `check(condition)` of `/std/test/check` (`import /std/test/*`), a function
with no effects whose failure ends the run like a failed `require(...)`; the condition may hold `forall`, `exists` and
`->` (Bounded quantifiers).

```
import /std/collections/*
import /std/test/*

[test require(count(values) > 0) effects(none)]
finds_max([vector<i32>] values) {
  [i32] at{index_of_max(values)}
  check(forall(k in 0..count(values)) { values[at] >= values[k] })
}
```

`require(...)` on the test is its precondition: a comparison of a parameter with an integer literal (several, comma-separated or joined with `&&`)
also narrows the range the generator draws that parameter from, and an input the precondition still rejects is
discarded and replaced (up to ten draws per trial; a test no input satisfies fails with a message that says so). The
generator is deterministic (splitmix64, seeded from `--test-seed <n>`, default 1, the test path and the trial number):
integers are drawn from the edges of their range (`0`, `1`, `-1`, the minimum and maximum and their neighbours) and from
small magnitudes, a sequence has up to 6 elements (an array up to 3) and is often empty or a single element. A `u64` is
drawn up to the largest `i64`. `--test-trials <n>` sets the inputs per test (default 100).

The program is compiled once per property, with a generated entry function appended to the text of the file that builds
the parameters from `i64` slots and calls the test; each trial patches those slots in the compiled VM module, so a trial
costs one VM run and not one compile. When an input fails, it is shrunk greedily (at most 4000 runs): integers move
toward the value of their range closest to 0, an enum toward its first entry, a sequence gets shorter or loses one element
and its elements shrink, a struct shrinks field by field. The report names the minimal input that still fails:

```
fail /finds_max: counterexample values = [-1, 0] (seed 1, trial 5, 33 shrinks): a check(...) did not hold
```

With `--emit-diagnostics` each failing property is also one `PSC3001` diagnostic on the error stream whose message is
`property test /finds_max failed for values = [-1, 0]` and whose notes hold the seed, the counterexample, the failing trial,
the shrink count and the reason. Its `primary_span` is the position of the test's name in the file that holds it (also an
imported file). A property is not part of `--emit-coverage` (it runs unoptimized and uncounted). The
generated entry function takes the type names the parameters spell, so a test in a namespace names its types the way the
namespace sees them.

### Proofs

`primec --prove <file>` proves the contracts of the `[pure prove]` functions of the program's own files (docs/spec/transforms.md,
`prove`, `invariant`, `decreases`, `assert`, `assume`) with an external SMT solver. It compiles the program as a module
first, so a program that does not type-check, or a `[prove]` function that is not `[pure]`, is a compile error (exit 2).
Then it builds the verification conditions (VCs) of each function from its parsed source, one SMT-LIB2 script per
function, and asks the solver whether each obligation holds on every input the `require` clauses allow.

```
primec --prove [--prove-strict] [--prove-no-cache] [--prove-solver <name-or-path>] [--prove-rlimit <n>] [--emit-diagnostics] <file>
primec --prove --emit-smt <file>
```

- **Solver.** `z3` is looked for on `PATH` first, then `cvc5`; `--prove-solver` names another program or a path (it is
  started like z3: `-in -smt2` with the script on standard input; `cvc5` gets `--lang=smt2 --incremental`). Nothing
  installs or downloads a solver. With none, the command prints `primec --prove: no SMT solver found on PATH (looked for
  z3 and cvc5); install one, or use --emit-smt to print the verification conditions` to standard error and exits 2.
- **Budget.** The script starts with `(set-option :rlimit N)`: a step budget the solver counts, never a wall-clock
  timeout, so a verdict does not depend on the machine's load. `--prove-rlimit <n>` sets it (default 10000000). An
  obligation the solver cannot decide within it is `unknown`.
- **`--emit-smt`** prints the scripts and runs no solver (exit 0). The output is deterministic: names are numbered in
  order of creation and every container is ordered. `tests/fixtures/prove/*.smt2` are golden scripts.
- **Vacuity.** A contract that is never satisfied or never fails proves nothing, so each script also asks two
  satisfiability questions, after the obligations of the body: with `require` clauses, whether they can hold together
  (`vacuity-require`), and for each `ensure`, whether it can fail for some input the `require` clauses allow and some
  result (`vacuity-ensure`). `sat` is the good answer. `unsat` on the first is an error, `vacuous /f: vacuity-require:
  no input satisfies the require clauses of /f: contradictory precondition` (`require(false)`: every obligation under it
  holds for no input), and exit 1. `unsat` on the second is a warning, `warning /f: vacuity-ensure: ensure(true) cannot
  fail: tautological postcondition`, and does not change the exit status. A vacuity check the solver cannot decide is a
  warning too. The checks are not counted in the obligations of the summary; findings add a line `vacuity: 1
  contradictory preconditions, 0 tautological postconditions`. With `--emit-diagnostics` each finding is a diagnostic
  with severity `error` or `warning` and the obligation kind in its notes.
- **`--prove-strict`** is the mode for CI and release: it rejects a function that has an `assume(...)` or is
  `[prove(bounded(N))]`, before any solver runs (`rejected /f: assume("reason") is not allowed with --prove-strict`, then
  `N rejected by --prove-strict`; exit 1), because those are the two ways a proof rests on something it did not prove.
  A tautological `ensure` stays a warning.
- **Proof cache.** A solver run is a pure function of the script, the solver and the budget, so the answers are kept in
  `.ps/proof-cache/` in the directory of the file given to `--prove` (not committed: `.ps/proof-cache/` is in
  `.gitignore`). An entry is `<sha256>.answers`, named by the SHA-256 of the canonical script (comment lines and trailing
  blanks removed; names in a script are numbered in order of creation, so nothing else varies), the output of
  `<solver> --version`, and the `rlimit`. A solver that does not print a version is never cached. Scripts are built from a
  function's own body and the contracts (not the bodies) of what it calls, so editing a helper's body without changing
  its `require` or `ensure` changes only the helper's script: its callers hit the cache, and changing the contract misses
  for the callers. A hit prints exactly what a miss would. A missing, truncated or otherwise damaged entry is ignored
  and rewritten; entries are written to a temporary file and renamed into place. `--prove-no-cache` neither reads nor
  writes the cache; deleting `.ps/proof-cache/` clears it.
- **Output.** One line per obligation, in source order of the functions (sorted by path), then the assumptions the proof
  relies on, then the summary:

```
proved /binary_search: invariant-entry: invariant(less_equal(0i32, lo)) (app.prime:12:8)
failed /binary_search: bounds: index of at(values, mid) is in bounds (app.prime:20:18)
unsupported /half: unsupported: the type of parameter x is not supported in a proof (app.prime:3:1)
assumed /positive: the caller passes a positive number
bounded /count_up: loops are unrolled 3 times; longer executions are not considered
22 obligations: 21 proved, 1 failed, 0 unknown, 0 unsupported
```

  The kinds are `require` (a callee's precondition at a call), `ensure`, `invariant-entry`, `invariant-preserved`,
  `decreases-bounded`, `decreases`, `termination` (a loop with no `decreases`, which cannot be proved), `assert`,
  `bounds` (an index of `at`), `divisor` (a divisor that may be zero) and `unsupported` (a construct the prover does not
  read yet: `f32`/`f64`, `loop`, methods, sums, recursion, generics; it is never sent to the solver and never counts as
  proved). With `--emit-diagnostics` each obligation that is not proved is a JSON diagnostic on standard error, with
  the notes `function: <path>` and `obligation: <kind>`; the first 16 that the solver answered `sat` or `unknown` are
  diagnosed as described next (the rest, and the `unsupported` ones, keep the plain record).
- **Proof diagnostics (`--prove --emit-diagnostics`).** For a failed (`sat`) or `unknown` obligation the command asks
  the solver again about that check alone (`(set-option :produce-models true)`, the declarations, the check, then
  `(get-model)` or `(get-info :reason-unknown)`), reads the model (z3 and cvc5 `define-fun` forms: bit-vector literals
  `#x..`, `#b..`, `(_ bvN W)`, `true`/`false`, and arrays as `store`, `((as const T) v)`, `lambda` over the index,
  `(_ as-array k!N)` with the `define-fun` of that name; a constant in a form it cannot read counts as 0 and is named in
  `model_problem`), and **replays the parameters of the model on the deterministic VM** (the generated-entry machinery
  of the property tests: the program is compiled once with an entry that calls the function on those inputs, and run
  under a debug session that keeps the last 512 instructions). The record is the usual diagnostic (`code`, `severity`,
  `message` `not proved: <obligation>`, `primary_span`, `notes` with a `diagnosis:` line) plus a `proof` member, a JSON
  object written after `notes` and only for these records, whose `class` is one of four:
  - `counterexample_confirmed`: the VM failed on the inputs of the model (a fault, a failed `ensure`, a failed `assert`):
    `"vm_verified": true`, `inputs` (`name`, `type`, `value`: numbers, `true`/`false`, enum entry names, objects, arrays),
    and `vm` (`status` `failed`, `message` the VM's fault text, `instructions` executed, `trace`: the last source
    positions, oldest first, at most 24, `{"function"?, "line", "column"}`, repeats collapsed, the generated entry
    left out, `trace_truncated`). The same class with `"vm_verified": false` is a model with no loop state and no callee
    result (an entry state that satisfies the `require`) on which the VM saw no failure: an `invariant-entry` failure (the
    VM does not check invariants), or inputs a replay cannot build; `hint` says which.
  - `invariant_too_weak`: the goal or the facts of the failed check rest on a variable a loop cut point set free, and the
    VM found no failure from the entry on the inputs of the model. `state` is the model's value of each such variable (a
    number with its `bits`, or an array as `default` plus `stores`), `unconstrained_locals` the ones the failed condition
    itself reads (the ones an invariant has to pin down; all of them when it reads none), `vm_verified` false. When the
    VM could not run the inputs (`vm.status` `not_run`: a vector over 6 elements, a value outside its type) a real defect
    is not ruled out; the `hint` says so.
  - `callee_contract_insufficient`: the failed check rests on the result of a call (a constant that only the callee's
    `ensure` constrains) and the VM found no failure: `callee` (the first path), `callees` (all, sorted),
    `missing_ensure` (the condition the caller needs), `vm_verified` false.
  - `solver_timeout`: the answer was `unknown`: `rlimit`, `reason` (the solver's `:reason-unknown`), `budget_exhausted`
    (the reason names a resource limit, cancellation or timeout; false for `incomplete quantifiers`), and `hotspots`:
    up to five quantifier and non-linear terms (`bvmul`, `bvudiv`, ... of two non-constants) of the script, those of the
    failed check first (`in_check`), larger terms first, with `count`.
  Every `proof` object also has `function` and `obligation` (`number`, `kind`, `description`). Classification is in this
  order: replay fails -> `counterexample_confirmed`; callee result involved -> `callee_contract_insufficient`; loop
  variable involved -> `invariant_too_weak`; otherwise `counterexample_confirmed` with `vm_verified: false`. The output
  is deterministic (ordered maps, the model's constants in name order, bounded lists), so it can be diffed.
- **Exit status.** 0 when every obligation is proved (or there is no `[prove]` function: `no [prove] functions`), 1 when
  one is `failed`, `unknown` or `unsupported`, or a `require` is contradictory, or `--prove-strict` rejects a function, 2 for a compile error, a missing or failing solver or a solver that
  answers too little.

What the VCs mean. Fixed-width integers are bit-vectors and wrap (docs/spec/type-system.md), so there is no overflow
obligation; `(lo + hi) / 2` is caught where the wrapped sum breaks a bound or a contract. `/` is `bvsdiv` or `bvudiv`
and owes a non-zero divisor. `bool` is `Bool`; an enum is a 32-bit index below the variant count; a struct is its
fields; `vector<T>` and `array<T>` of such values are an `Array` from `i32` plus a non-negative length, and every
`v[i]` owes `0 <= i < count(v)`. `require` is assumed, `ensure` is checked at each `return`, a call is proved against
the callee's `require` and assumes its `ensure` (so a callee's contract is trusted unless it is itself `[prove]`).
`forall`/`exists` over `lo..hi` are SMT quantifiers. A loop with `invariant` clauses is cut at its head: the invariants
are checked on entry and after the body, and `decreases` (lexicographic, each term non-negative) after the body. With
`[prove(bounded(N))]` the loop is unrolled `N` times instead and executions longer than that are not considered: this
is reported as `bounded` (trust debt), and `decreases` is ignored. `assume("reason", p)` assumes `p` and is listed.
Recursion is not supported yet.

### Lowering diagnostics

A lowering error names the target that lowers, in the words of the emit kind: `vm backend`, `native backend`,
`C++ backend` (`--emit=cpp`), `exe backend`, `optimized C++ backend`, `optimized exe backend`, `wasm backend`,
`GLSL backend`, `SPIR-V backend` and `IR backend` (`--emit=ir`). The registry names them in
`IrBackendDiagnostics::loweringBackendName`.

A lowering error is located at the code the user wrote: the primary span is the position, in the user's file, of the
innermost expression whose lowering failed (`IrLowerer::lower` records it through `ir_lowerer::LoweringErrorLocator`).
An expression of the standard library that was inlined into a call of the user's is passed over for that call. The text
form prints it as `file:line:column`, and `--emit-diagnostics` as `primary_span`. A failure that no expression
reported, for example one found while the lowerer sets up the program, has no span. The line and column are those of
the text the user wrote, also when a text filter rewrote the line (an operator written as `a + b` is lowered as
`plus(a, b)`; see the text transforms in [source-pipeline.md](source-pipeline.md)).

A generated name does not reach a message: a definition the compiler made for a template instance
(`/std/result/Result__arity2__t...`, `/std/collections/vector/Vector__t...`) is spelled as the program writes the type
(`Result<i32, Oops>`, `Vector<i32>`). `primec/support/DiagnosticNames.h` does the rewrite from the template and the
arguments that the instance's `Definition` records (`instanceOfTemplate`, `instanceTemplateArgs`).

A message that reports a violated compiler invariant, not a mistake in the program (`missing semantic-product ...`: a
fact the semantic pass should have published), starts with `internal compiler error (please report it): `.
`primec::markInternalCompilerError` (`primec/support/InternalError.h`) adds the prefix; `ir_lowerer::markInternalLoweringError`
forwards to it where `IrLowerer::lower` finishes a failed lowering, so the many sites that build the text keep the bare
message. The compile-time evaluation messages (`CompileTimeEvaluation.cpp`) and the runtime reflection path check of IR
preparation (`IrPreparation.cpp`) mark theirs where they build it.

### Diagnostics & Tooling Roadmap
- **Phase 0 (now):** standardize diagnostic records (`severity`, `code`, `message`, `notes`, source span), include
  canonical call paths, and ensure CLI output is deterministic. Establish a stable JSON diagnostic export
  (`--emit-diagnostics`) for tooling/tests.
- **Phase 1 (source maps):** attach token spans to AST, keep span provenance through text/semantic transforms, and emit
  IR-to-source maps for VM/native/GLSL. Require every diagnostic to carry at least one source span.
- **Phase 2 (incremental):** content-addressed caches for AST/IR, dependency graph tracking for imports, and
  invalidation rules per transform phase. Add `--watch` to reuse caches and stream diagnostics.
- **Phase 3 (IDE/LSP):** go-to-definition, completion, and signature help using the same symbol tables as the compiler.
  Provide diagnostics in LSP format plus an editor adapter.
- **Phase 4 (runtime):** VM/native stack traces mapped via source maps, crash reports emitted with IR/AST hashes, and
  opt-in runtime tracing for effect/capability usage.

### VM Debug Event Ordering
- `VmDebugSession` hook callbacks are emitted in one total order with a monotonically increasing `sequence` value that
  starts at `0` on each `start(...)`.
- Per instruction, hooks fire in this order: `beforeInstruction` -> zero or more in-instruction call events (`callPush`
  / `callPop`) -> `afterInstruction`.
- Faulted instructions emit `beforeInstruction` and then `fault`; they do not emit `afterInstruction`.
- For identical IR + entry arguments + control flow (`step`/`continue` decisions), the emitted hook event stream is
  deterministic and replayable.
- `primevm --debug-json` emits one JSON object per line (`version`, `event`, and event-specific fields). Hook records
  include `sequence` and `snapshot`; stop records include `reason` and a terminal snapshot.
- `primevm --debug-json-snapshots=stop|all` adds `snapshot_payload` on demand; `stop` limits payloads to `stop` events,
  while `all` includes payloads on session/hook/stop events.
- `primevm --debug-trace <path>` records deterministic VM events to a file (NDJSON) including hook `sequence` ordering,
  snapshots, and snapshot payloads; repeated runs over identical inputs must produce byte-identical trace logs.
- `primevm --debug-replay <trace>` restores a deterministic checkpoint from a captured trace and emits a single
  `replay_checkpoint` record (`target_sequence`, resolved `checkpoint_sequence`, event/reason, snapshot,
  snapshot_payload).
- `primevm --debug-replay-sequence <n>` selects the latest checkpoint with `sequence <= n` for time-travel; without an
  explicit sequence, replay uses the terminal checkpoint and mirrors traced exit codes for terminal `stop`/`Exit`
  checkpoints.

### VM IR Breakpoints
- `VmDebugSession` supports IR-level breakpoints keyed by `(functionIndex, instructionPointer)` through `addBreakpoint`,
  `removeBreakpoint`, and `clearBreakpoints`.
- `resolveSourceBreakpoints(...)` maps source locations (`line`, optional `column`, optional source-unit/file identity)
  to executable IR breakpoint locations via canonical source-map entries; line-only requests reject ambiguous
  multi-column matches with explicit diagnostics, and source-unit filtering disambiguates identical positions in
  primary/imported files.
- `VmDebugSession::addSourceBreakpoint(line, column, resolvedCount, ..., sourceUnit)` resolves and installs all matching
  IR breakpoints in one call; `resolvedCount` reports how many executable locations were mapped.
- Breakpoints are checked in `continueExecution` before instruction execution and stop with reason `Breakpoint`.
- Continuing from a breakpoint resumes past that same location once (prevents immediate repeat-stops at the same
  `(functionIndex, instructionPointer)`), then normal breakpoint checks resume.

### VM Fault Stack Traces
- `VmDebugSession` fault diagnostics append a deterministic mapped stack trace when source-map metadata is available.
- Stack frames are listed from faulting frame to caller frames and include function path, instruction pointer,
  instruction debug ID, and mapped source span (`source_unit:line:column` when available, otherwise `line:column`) with
  provenance.
- Caller-frame mapping reports call-site instructions (the `Call`/`CallVoid` slot) rather than the post-call instruction
  pointer.

### VM Debug Adapter (MVP)
- `VmDebugAdapter` (`primec/VmDebugAdapter.h`) translates VM debug-session behavior into debugger-facing primitives:
  - execution control: `launch`, `continueExecution`, `step`, `pause`
  - debugger queries: `threads`, `stackTrace`, `scopes`, `variables`
  - breakpoints: `setInstructionBreakpoints`, `setSourceBreakpoints`
- Stack-frame responses use source-map metadata when available (`sourceUnit`, `line`, `column`, provenance) and keep the
  same call-site mapping behavior used by VM fault stack traces.
- The `line` and `column` of a frame, and the position a source breakpoint matches, are those of the text the user
  wrote, not of the text the text filters rewrote (`a = a + 5i32` after `a{1i32 + 1i32}` on one line is further right
  once the operators are `assign(a, plus(a, 5i32))`). The lowerer moves each position back when the compile is for a
  debugger (`--debug-dap`, `--debug-json`, `--debug-trace`) or writes a serialized module (`--emit=ir`) that a debugger
  reads later; that builds the text filters' offset map, a second run of the filters. Any other compile keeps the
  parser's columns and never builds the map, so its compile time and startup are the same as before
  (`tests/unit/compile_run/smoke/test_compile_run_smoke_debug_columns.cpp`).
- Adapter calls append deterministic transcript lines through `transcript()` to support protocol transcript tests and
  replay checks.
- Snapshot payloads now carry per-frame locals (`frame_locals`) so `scopes/variables` return concrete local values for
  non-top frames as well as the active frame.
- `primevm --debug-dap` adds stdio JSON-RPC (`Content-Length`) framing and a request router for `initialize`, `launch`,
  `setBreakpoints`, `setInstructionBreakpoints`, `threads`, `stackTrace`, `scopes`, `variables`, `continue`, `next`,
  `pause`, `disconnect`, and the custom request `primestruct/snapshot` (the typed state snapshot at a stop; see
  "State snapshot" in `docs/spec/vm-design.md`). `--debug-json-state` adds the same snapshot to each `stop` event of
  `--debug-json`.
- Breakpoints: `setBreakpoints` replaces the line breakpoints of the `source` it names only (an empty list removes just
  that source's), and `setInstructionBreakpoints` replaces only the instruction breakpoints. A line breakpoint stops once
  per arrival at its line: `continue` from a stop does not stop again at the other instructions of that line in the
  same frame, and a later arrival (the next loop iteration, another call) stops again.

### Semantics Parallelism (Investigation)
We plan to parallelize semantic validation across root functions using a
deterministic diagnostics pipeline. See
`docs/architecture/Semantics_Multithread_Design.md` for the canonical phase boundaries,
ownership model, and rollout plan.

### IDE/LSP Integration Plan
Goals:
- Deliver a first-class IDE/LSP experience powered by the compiler front end.
- Keep diagnostics and symbol resolution deterministic across CLI and LSP.
- Preserve transform provenance so hovers and completions map to source.

Scope (MVP):
- `primec-lsp` process that reuses the parser, transform pipeline, and semantic resolver.
- Diagnostics wired through the JSON export (`--emit-diagnostics`) for identical output.
- Core language intelligence: hover, go-to-definition, signature help, and completion.
- Workspace symbol search driven by import dependency graphs.

Architecture:
- Maintain a long-lived compiler service with per-file token/AST caches.
- Track a dependency graph keyed by canonical paths; invalidate in topological order.
- Store per-definition symbol tables and a reverse reference index for navigation.
- Use source maps (Phase 1) to map transformed diagnostics back to surface text.

Milestones:
- M1: LSP diagnostics and document symbols (requires Phase 0).
- M2: go-to-definition/hover/signature help with stable symbol tables.
- M3: completion and workspace symbols with incremental cache invalidation (Phase 2).
- M4: rename/code actions backed by reference indexing and stable IDs.

Out of scope (initial):
- Full editor integration packaging (for example VS Code extension manifests and launch profile templates).
- GPU-specific editor features beyond diagnostics and symbol navigation.
