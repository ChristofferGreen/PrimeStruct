# Host Functions and Core Library Surface

> Part of the [PrimeStruct specification index](../PrimeStruct.md). Classification: **normative (draft)**.

### Host functions (embedding)

A script can call functions its embedding application provides. Declare each one
as a `host` definition: a primitive signature with an empty body.

```prime
[host return<int>]
host_add([i32] a, [i32] b) {
}

[host return<void>]
host_log([i32] value) {
}

[return<int>]
main() {
  [i32] total{host_add(40i32, 2i32)}
  host_log(total)
  return(total)
}
```

Rules:
- The return type is explicit (`return<T>`) and, like every parameter, one of
  `i32` (`int`), `i64`, `u64`, `f32` (`float`), `f64`, or `bool` (parameters may
  also be `string`; `void` is allowed for the return, strings are not except for the
  engine-reserved `__psarg_*` wrapper functions used by `Script::call`). Parameters cannot be `mut` or have defaults, and host definitions cannot
  be generic, struct members, or have a body.
- Each call lowers to `CallHost` (arguments on the stack, `imm` = index into the
  module's host import table; the import name is the definition path without the
  leading `/`). Expected IR for `host_add(40i32, 2i32)`:
  `PushI32 40`, `PushI32 2`, `CallHost 0`, with `host_imports[0] = host_add(i32, i32) -> i32`.
- The VM target, `--emit=ir` serialized bytecode and the C++ emitters (`--emit=cpp`, `exe`, `optcpp`, `optexe`)
  accept host calls; native, wasm, and GLSL emission reject them with
  `host calls are only supported by the vm target, the C++ targets and serialized bytecode`. The one exception is
  `__pstext_stat` (the string heap statistics, `heapLiveBlocks()`), which a Wasm module answers itself.
- **C++ emitters.** Each host import that the program can reach becomes a plain function with C linkage whose name is
  the import's name (it must be a C identifier that does not collide with C++ keywords, `main`, or reserved
  C/POSIX runtime symbols exposed by the generated runtime headers), declared in the generated source and left to the link step:
  `int32_t host_add(int32_t, int32_t);`, `void host_note(const char *, uint64_t);`, `bool host_flag(bool);`. The
  arguments use the VM slot encoding's C types (`i32`, `i64`, `u64`, `f32`, `f64`, `bool`; a static `string` is a
  NUL-terminated `const char *` from the module's string table), and the result is one of those scalars or `void`.
  `primec --emit=exe|optexe ... --link-arg <arg>` (repeatable) appends host libraries, search paths or sources to the
  C++ compiler command that links the program. All C++ emitters share one structured C++ backend (`IrToOptCppEmitter`),
  passing a `String` parameter as a NUL-terminated `const char *` and taking a `const char *` result as a new
  `String`; `u8` is `uint8_t`. `i8`, `i16` and `u16` cross as `int32_t` and `u32` as `int64_t` (the slot they live in); a returned value is cut to the width (a host function that returns `70000` as an `i16` gives `4464`). A host function that returns a `string` view is rejected by every C++ emitter.
- **Byte buffers (PSIR v32).** A `Pointer<u8>` parameter must be followed by a `u64` parameter holding its length
  (`[host return<i64>] host_recv([i32] fd, [Pointer<u8>] buffer, [u64] length)`); semantics rejects any other shape
  with `host definition Pointer<u8> parameter must be followed by its u64 length`. It lowers to the `bytes` host value
  kind (`IrHostValueKind::BytePointer`). The optimized emitters pass a `uint8_t *` to the first of `length` bytes
  after checking that all of them lie in one live byte region (a `vector<u8>`'s storage, a `String`'s data, a slice
  of either); an address that is not one, or a length past the region, is the runtime fault `invalid byte pointer
  passed to host function`, and address 0 with length 0 passes `nullptr`. The C declaration is
  `int64_t host_recv(int32_t, uint8_t *, uint64_t);`. The VM passes the same `uint8_t *`, checked by `byteSpan`, in the
  slot of the `VmHostFunctions` binding (declare the binding's parameters as `IrHostValueKind::BytePointer`, then
  `U64`). A `Pointer<u8>` may name a foreign (borrowed) byte region (docs/spec/vm-design.md, Foreign byte regions): `byteSpan` accepts it; a `Pointer<u8>` host parameter counts as a store (the host may write), so a read-only region is refused there with `store to a read-only foreign byte region`. `Script::bind` has no buffer host type, so a script that declares one reports `unbound host function:
  <name>`; the native backend rejects such an import with a message naming it. The runtime's own `__pstext_*` functions keep raw
  addresses.

```prime
import /std/collections/*

[host return<void>]
host_fill([Pointer<u8>] buffer, [u64] length) {
}

[unsafe return<int> effects(heap_alloc)]
main() {
  [vector<u8> mut] bytes{vector<u8>(0u8, 0u8, 0u8, 0u8)}
  [mut] window{bytes.sliceMut(0i32, 4i32)}
  host_fill(window.dataUnsafe(), 4u64)
  return(convert<i32>(bytes[3i32]))
}
```

  Expected IR: `host_imports[0] = host_fill(bytes, u64) -> void`.
- The embedder binds every declared function, by name, with a matching signature
  (`Script::bind` in `docs/guides/Embedding.md`). A mismatched binding fails before any
  instruction runs. A missing binding fails when the function is called, with
  `unbound host function: <name> <signature>`, so a host function the run never
  reaches (the `tls_*` functions of a server that serves plain HTTP) needs no
  binding; `Script::checkHostBindings` reports a missing one before the run. A
  declared host function that is never called adds no requirement.
- `primevm` has no bindings, so running a script that calls a host function there
  reports `unbound host function: <name>`.

### Core library surface (draft)
- **Standard math (draft):** the core math set lives under `/std/math/*` (e.g., `/std/math/sin`, `/std/math/pi`).
  `import /std/math/*` brings these names into the root namespace so `sin(...)`/`pi` resolve without qualification.
  Unsupported envelope/operation pairs produce diagnostics. Only fixed-width numeric envelopes are supported today;
  software numeric envelopes are parsed/typed but are rejected by current backends.
  - **Constants:** `/std/math/pi`, `/std/math/tau`, `/std/math/e`.
  - **Basic:** `/std/math/abs`, `/std/math/sign`, `/std/math/min`, `/std/math/max`, `/std/math/clamp`, `/std/math/lerp`,
    `/std/math/saturate`.
  - **Rounding:** `/std/math/floor`, `/std/math/ceil`, `/std/math/round`, `/std/math/trunc`, `/std/math/fract`.
  - **Power/log:** `/std/math/sqrt`, `/std/math/cbrt`, `/std/math/pow`, `/std/math/exp`, `/std/math/exp2`,
    `/std/math/log`, `/std/math/log2`, `/std/math/log10`.
  - **Operand rules (current):** `abs`, `sign`, `saturate`, `min`, `max`, `clamp`, `lerp`, and `pow` accept numeric
    operands (`i32`, `i64`, `u64`, `f32`, `f64`). `min`, `max`, `clamp`, `lerp`, and `pow` reject mixed signed/unsigned
    or mixed integer/float operands. All remaining `/std/math/*` builtins require float operands (`atan2`, `hypot`,
    `copysign` are binary; `fma` is ternary).
  - **Integer pow:** for integer operands, `pow` requires a non-negative exponent; negative exponents abort in VM/native
    (stderr + exit code `3`), and the C++ emitter mirrors this behavior.
  - **Trig:** `/std/math/sin`, `/std/math/cos`, `/std/math/tan`, `/std/math/asin`, `/std/math/acos`, `/std/math/atan`,
    `/std/math/atan2`, `/std/math/radians`, `/std/math/degrees`.
  - **Hyperbolic:** `/std/math/sinh`, `/std/math/cosh`, `/std/math/tanh`, `/std/math/asinh`, `/std/math/acosh`,
    `/std/math/atanh`.
  - **Float utils:** `/std/math/fma`, `/std/math/hypot`, `/std/math/copysign`.
  - **Exact helpers:** `copysign` takes the sign of the second operand including `-0.0` (a NaN first operand stays
    NaN), `round` rounds half away from zero with no double rounding (`round(0.49999999999999994)` is `0.0`,
    `round(-0.4)` is `-0.0`, values at or above 2^52 for `f64` and 2^23 for `f32`, infinities and NaN are returned
    unchanged), and `atan2` returns the C angle in (-pi, pi] for every quadrant, signed zero, infinity and NaN within
    about 2 ulp. `fma(a, b, c)` is fused: it computes `a * b + c` with one rounding (C's `fmaf` and `fma`), so
    `fma(1.0 + 2^-30, 1.0 - 2^-30, -1.0)` is `-2^-60` where a multiply and an add give `0.0`. It lowers to the IR
    opcodes `FmaF32` and `FmaF64`; the VM, constant folding and the C++ emitters (`optcpp`, `optexe`, `exe`) use
    `std::fma`, arm64 native uses `fmadd` and GLSL uses `fma()`. Wasm has no fused instruction and emulates it exactly with
    helper functions of the module (slower); x86_64 native (its FMA3 form is not landed) still rounds twice. See
    docs/spec/vm-design.md, Fused multiply-add.
  - **Predicates:** `/std/math/is_nan`, `/std/math/is_inf`, `/std/math/is_finite`.
  - **Accuracy of pow/exp/log:** on f64, `pow`, `exp`, `exp2`, `log`, `log2` and `log10` are within 4 ulp of the C
    library on every backend for finite results; the VM and native backends compute them in double-double arithmetic
    with range reduction (`pow(16.0f64, 0.5f64)` is 4 exactly). On f32 they are computed in f64 and rounded once.
    `pow` follows C for special operands: `pow(x, 0)` and `pow(1, y)` are 1, a negative base takes a whole exponent
    (`pow(-2.0f64, 3.0f64)` is `-8`) and gives NaN for any other, and a zero base gives 0, or +inf for a negative
    exponent. Overflow gives +inf and underflow 0. Conformance:
    tests/unit/program_matrix/test_program_matrix_math_accuracy.cpp.
  - **Backend limits (current):** other VM/native math uses fast approximations and is validated against the C++/exe baseline
    within tolerances. Large-magnitude trig/log/exp inputs are only required to stay finite and within basic range
    bounds (e.g., `|sin(x)| <= 1`), and may diverge from the C++/exe baseline. Conformance tests use tolerance or range
    checks for these cases. Float matrix/quaternion reference suites currently use an absolute `1e-4` tolerance policy.
  - **Vector, color, matrix, quaternion types (draft):** stdlib ships `.prime` definitions for `Vec2`, `Vec3`, `Vec4`,
    `ColorRGB`, `ColorRGBA`, `ColorSRGB`, `ColorSRGBA`, `Mat2`, `Mat3`, `Mat4`, and `Quat`. These are distinct nominal
    types; colors are not aliases of vectors, matrices are not aliases of arrays/vectors, and quaternions are not
    aliases of `Vec4`.
    - **Vectors:** constructors, component accessors, and member methods like `length()`, `normalize()` (in-place), and
      `toNormalized()` (returns a new value).
    - **Colors:** constructors plus color-space helpers (e.g., sRGB/linear conversions) and per-channel ops. sRGB types
      remain distinct from linear `ColorRGB`/`ColorRGBA`.
    - **Matrices:** constructors plus direct public scalar component access via `mRC` field names (`m00`, `m01`, ...),
      where the first index is the row and the second index is the column.
    - **Quaternions:** constructors plus direct public scalar component access via `x`, `y`, `z`, and `w`, along with
      `toNormalized()` / `normalize()` helpers. The stdlib now also ships `quat_to_mat3(q)`, `quat_to_mat4(q)`, and
      `mat3_to_quat(m)`.
  - **Matrix/quaternion interaction contract (draft):**
    - No implicit conversion between scalar/vector/matrix/quaternion families; use explicit constructor/helper calls.
    - `plus`/`minus` require identical operand envelopes (`VecN` with same `N`, `MatRxC` with same shape, or `Quat` with
      `Quat`).
    - Current implementation status: semantics already enforces the `Mat*`/`Quat` `plus` and `minus` rules, the
      documented `Mat*`/`Quat` `multiply` allowlist, `Mat* / scalar` plus `Quat / scalar` divide validation, and
      deterministic binding/return/call diagnostics for implicit `Mat*`/`Quat` family conversions. VM/native, Wasm, and
      the C++ emitter now also lower component-wise `Mat2`/`Mat3`/`Mat4` and `Quat` `plus` + `minus`, scalar-left/right
      matrix/quaternion scaling, matrix/quaternion-by-scalar divide, matrix-vector multiply, matching matrix-matrix
      multiply, quaternion-quaternion Hamilton products, and quaternion-`Vec3` rotation through the documented contract.
      GLSL now lowers nominal `Vec2`/`Vec3`/`Vec4`, `Quat`, `Mat2`/`Mat3`/`Mat4` values, direct vector/quaternion/matrix
      field access, component-wise vector/quaternion `plus`/`minus`, vector/quaternion scalar scale/divide, `MatN *
      VecN` interop, matching matrix-matrix multiply, quaternion-quaternion Hamilton products, quaternion-`Vec3`
      rotation, and the explicit conversion helpers `quat_to_mat3`, `quat_to_mat4`, and `mat3_to_quat`. `VecN` `plus`/`minus`,
      scalar scale and divide also run on the VM and the C++ emitters (`[private]` `vecN_*_internal` helpers).
    - `multiply` is allowed for: scalar scaling (`S * VecN`, `VecN * S`, `S * Mat`, `Mat * S`, `S * Quat`, `Quat * S`),
      matrix-vector (`Mat * VecN` with compatible inner dimension), matrix-matrix (`MatRxC * MatCxK`),
      quaternion-quaternion (Hamilton product), and quaternion-vector rotation (`Quat * Vec3`).
    - `divide` is allowed only as composite-by-scalar (`VecN / S`, `Mat / S`, `Quat / S`); scalar/composite and
      composite/composite division are diagnostics unless explicitly documented.
    - Matrix/vector multiplication uses a column-vector convention (`result = Mat * Vec`), and transform composition
      order follows canonical call nesting (`MatA * (MatB * Vec)`).
    - Conformance reference tests for float matrix/quaternion outputs use an absolute `1e-4` tolerance policy.
    - Equality is component-wise exact (`equal`, `not_equal`); tolerance-based comparison is explicit helper API, not
      operator sugar.
    - Scalar `/std/math/*` builtins remain scalar-only unless a specific builtin documents vector/matrix/quaternion
      overloads.
- **`assign(target, value)`:** canonical mutation primitive; only valid when `target` carried `mut` at declaration time.
  The call evaluates to `value`, so it can be nested or returned.
- **`increment(target)` / `decrement(target)`:** canonical mutation helpers used by `++`/`--` desugaring. Only valid on
  mutable numeric bindings; they evaluate to the updated value.
- **`count(value)` / `value.count()` / `contains(value, key)` / `at(value, index)` / `value.at(index)` / `value[index]`
  / `at_unsafe(value, index)` / `value.at_unsafe(index)`:** collection helpers. Method-call and index forms are
  preferred surface syntax where supported; helper-call forms are canonical equivalents. `contains` is currently
  map-only and returns `bool`. `at` performs bounds checking; `at_unsafe` does not. In VM/native backends, an
  out-of-bounds `at` aborts execution (prints a diagnostic to stderr and returns exit code `3`).
- **Runtime error reporting (VM/native):** runtime guards (bounds checks, missing map keys, invalid integer `pow`
  exponents, and the current vector dynamic-capacity guard) abort execution, print a diagnostic to stderr, and
  return exit code `3`. Parse/semantic/lowering errors remain exit code `2`.
- **`print(value)` / `print_line(value)` / `print_error(value)` / `print_line_error(value)`:** stdout/stderr output
  primitives (statement-only). `print`/`print_line` require `io_out`, and `print_error`/`print_line_error` require
  `io_err`. VM/native backends support integer/bool values plus string literals/bindings; a stdlib `String` or
  `StringView` prints its bytes on the VM and the optimized C++ backends (docs/spec/stdlib-reference.md, `print*`).
- **`plus`, `minus`, `multiply`, `divide`, `negate`:** arithmetic wrappers used after operator desugaring. Operands must
  be numeric (`i32`, `i64`, `u64`, `f32`, `f64`); bool/string/pointer operands are rejected. Mixed signed/unsigned
  integer operands are rejected in VM/native lowering (`u64` only combines with `u64`), and `negate` rejects unsigned
  operands. Pointer arithmetic is only defined for `plus`/`minus` with a pointer on the left and an integer offset (see
  Pointer arithmetic below). An `f32` and an `f64` operand are rejected by the validator (`arithmetic operators do
  not support mixed f64/f32 operands; write convert<f64>(...) or convert<f32>(...)`, and the same for comparisons); a
  plain float literal next to an `f64` operand (`w * 10.0`) is an `f64`.
  Integer overflow wraps: `i32` `plus`/`minus`/`multiply`/`divide`/`negate` produce the result modulo 2^32 (two's
  complement, so `plus(2147483647i32, 1i32)` is `-2147483648i32` and compares less than zero) and `i64`/`u64` wrap
  modulo 2^64, identically on the VM, native, `optexe`, wasm, GLSL and `--emit=exe` (TODO-5477). Lowering implements the
  `i32` rule with the `SextI32` IR opcode after each `i32` operation. `i32` division of `-2147483648` by `-1` wraps to
  `-2147483648` on the VM, native, and C++ (`exe`, `optexe`) backends. `increment`, `decrement`, `abs`
  and `pow` wrap the same way, and `lerp`, `clamp`, `min`, `max` and `sign` agree at the `i32` limits on every backend
  (the arm64 emitter's `SextI32` is unverified: TODO-5483).
- **`bit_and`, `bit_or`, `bit_xor`, `bit_not`, `shl`, `shr`:** the bitwise wrappers the operators `&`, `|`, `^`, `~`,
  `<<` and `>>` desugar to (see transforms.md for the precedence). The operands are integers (`i32`, `i64`, `u64`,
  `u8`) of one type, and the result has that type: as for arithmetic, a plain literal operand takes the other
  operand's type, and a `bool`, float, string or pointer operand, or two integer types, is a compile error
  (`bitwise operators require integer operands`, `bitwise operators require operands of one integer type`). `shr` is
  arithmetic (it copies the sign bit) for the signed `i32` and `i64` and logical (it shifts in zeros) for `u64` and
  `u8`. The shift count is taken modulo the bit width of the operand type: only its low 5 bits count for `i32`, 6 for
  `i64` and `u64` and 3 for `u8`, so `1 << 33` is `2`, `x << 64` on an `i64` is `x` and a negative count `-1` shifts by
  `31` (an `i32`). A shift is never undefined and never faults; the bits shifted out are dropped, so `i32` and `u8`
  results wrap like the arithmetic above (`1 << 31` is `-2147483648`, a `u8` `200 << 1` is `144`). The behaviour is
  the same on the VM, native, the C++ emitters (`exe`, `optexe`), wasm and GLSL.

  ```
  [i32] flags{5}
  [bool] hasFour{(flags & 4) != 0}
  [i32] mask{flags | (1 << 3)}
  ```
- **`greater_than(left, right)`, `less_than(left, right)`, `greater_equal(left, right)`, `less_equal(left, right)`,
  `equal(left, right)`, `not_equal(left, right)`, `and(left, right)`, `or(left, right)`, `not(value)`:** comparison
  wrappers used after operator/control-flow desugaring. Comparisons respect operand signedness (`u64` uses unsigned
  ordering; `i32`/`i64` use signed ordering), and mixed signed/unsigned comparisons are rejected in the current
  IR/native subset; `bool` participates as a signed `0/1`, so `bool` with `u64` is rejected as mixed signedness. Boolean
  combinators accept `bool` inputs only. Control-flow conditions (`if`/`while`/`for`) require `bool` results; use
  comparisons or `bool{value}` when needed. The current IR/native subset accepts integer/bool/float operands for
  comparisons, plus `equal`/`not_equal` on two string operands (lowered to a byte-by-byte comparison shared across
  every backend); ordered string comparisons (`less_than`, `greater_than`, `less_equal`, `greater_equal`) still
  require the C++ emitter.
- **`/std/math/clamp(value, min, max)`:** numeric helper used heavily in rendering scripts. VM/native lowering supports
  integer clamps (`i32`, `i64`, `u64`) and float clamps (`f32`, `f64`) and follows the usual integer promotion rules
  (`i32` mixed with `i64` yields `i64`, while `u64` requires all operands to be `u64`). Mixed signed/unsigned clamps are
  rejected.
- **`if(condition, then() { ... }, else() { ... })`:** canonical conditional form after control-flow desugaring.
  - Signature: `if(Envelope, Envelope, Envelope)`
  - 1) must evaluate to a boolean (`bool`), either a boolean value or a function returning boolean
  - 2) must be a definition envelope; its body yields the `if` result when the condition is `true`
  - 3) must be a definition envelope; its body yields the `if` result when the condition is `false`
  - Surface `if(condition) { ... }` is statement-only sugar and lowers to `if(condition, then() { ... }, else() { })`.
  - Evaluation is lazy: the condition is evaluated first, then exactly one of the two definition bodies is evaluated.
  - The two bodies yield values of one type. Scalars follow the numeric promotion rules; two struct values must be of
    the same struct (`[Point] p{if(flag) { Point{1i32, 2i32} } else { other }}`), whether a constructor or a local (a
    block with locals of its own is not covered). Different struct types are rejected with `if branches must return
    compatible types`.
- **`loop(count) { ... }`:** statement-only loop helper. `count` must be an integer envelope (`i32`, `i64`, `u64`), and
  the body is required. Negative counts are errors: a negative literal is a diagnostic and a negative count held in
  a variable ends the program with `loop count must be non-negative` and exit code 3 on every backend.
- **`repeat(count) { ... }`:** statement-only counted loop. `count` is an integer or `bool`; unlike `loop`, a
  non-positive count (zero, or a negative `i32` or `i64` in a literal or a variable) is not an error: the body runs
  zero times, on every backend (docs/guides/PrimeStruct_SyntaxSpec.md).
- **`while(condition) { ... }`:** statement-only loop helper. `condition` must evaluate to `bool` (or a function
  returning `bool`).
- **`for(init cond step) { ... }`:** statement-only loop helper. `init`, `cond`, and `step` are evaluated in order;
  `cond` must evaluate to `bool`. Bindings are allowed in any slot. Semicolons and commas are optional separators (e.g.,
  `for(init; cond; step)`).
- **Loop scope:** loop bodies default to per-iteration scope. Add `[shared_scope]` before the loop to share one scope
  across all iterations.
  - Example:
    ```
    [shared_scope]
    loop(3i32) {
      [i32 mut] total{0i32}
      assign(total, plus(total, 1i32))
    }
    ```

### Loop/For/While Examples (surface → canonical)
Surface forms:
```
loop(5i32) { work() }

while(i < 10i32) { work(i) }

for([i32 mut] i{0i32}; i < 10; ++i) {
  work(i)
}
```

Canonical (after desugaring):
```
loop(5i32, do() { work() })

while(less_than(i, 10i32), do() { work(i) })

for(
  [i32 mut] i{0i32},
  less_than(i, 10i32),
  increment(i),
  do() { work(i) }
)
```
- **Range `for`:** `for([T] item : items) { ... }` walks every element of `items`, any value with `count()` and
  `items[index]` (`vector<T>`, `Vector<T>`, `array<T>`, `Slice<T>`, the bytes of a `String`). It is a rewrite, not a
  new loop: the `range-for-loops` pass (the second semantic pass) turns it into the index loop below before any other
  pass, so the backends see an ordinary `for` and `--dump-stage ast-semantic` shows the rewrite.
  - `items` is evaluated once: a name or a field path (`items`, `this.todos`) is read in place, and any other
    expression is bound to a hidden local first.
  - `item` names the element itself: each use in the body reads `items[index]` in place, so a walk over a
    `Vector<String>` copies and allocates nothing. With `[T mut] item`, assigning to `item` or its fields writes the
    element; without `mut`, an assignment, `++` or `--` of `item` is a compile error at the `for`. `T` is the
    element type and is required; `[Reference<T>]` is refused (write `[T mut]`). `T` must be the type of
    `items[index]`: `for([i64] x : xs)` over a `vector<i32>` is the compile error "range for element `x` has type
    i64, but the elements of `xs` are i32" at the `for`. The rewritten loop carries `T` as the transform
    `[__range_for_element<T>(item, items)]`, which the validator compares once template parameters are substituted.
  - The body may not change the count of the walked collection: a `push`, `pop`, `clear`, `insert`, `remove_at`,
    `remove_swap`, `erase`, `resize`, `reserve`, `append` or `assign` on it is a compile error at the `for`. Use the
    index loop for those walks.
  - `return` leaves the loop as it leaves any loop; `[shared_scope]` applies to the rewritten loop. The language has
    no `break` or `continue`.
  - Example (exit code 9):
    ```
    [i32 effects(heap_alloc)]
    main() {
      [array<i32>] values{array<i32>(2, 3, 4)}
      [i32 mut] total{0}
      for([i32] value : values) {
        total = total + value
      }
      return(total)
    }
    ```
    `--dump-stage ast-semantic` shows the index loop (the hidden counter is `__range_for_index_<n>`):
    ```
    [__range_for_element<i32>(value, values)] for([i32, mut] __range_for_index_0{0},
        less_than(__range_for_index_0, values.count()), increment(__range_for_index_0),
        do() { assign(total, plus(total, at(values, __range_for_index_0))) })
    ```
    and `--dump-stage ir_lowered` the loop's bound check against the array's count:
    ```
    0014  LoadLocal local 6
    0015  LoadLocal local 4
    0016  LoadIndirect
    0017  CmpLtI32
    0018  JumpIfZero -> 62
    ```
- **Bounded quantifiers:** `forall(k in low..high) { predicate }` is `true` when `predicate` holds for every integer
  `k` in `[low, high)`, and `exists(k in low..high) { predicate }` is `true` when it holds for some `k`; an empty
  range (`low >= high`) gives `true` for `forall` and `false` for `exists`. They are ordinary `bool` expressions: the
  `quantifiers` rewrite (the range-for-loops pass) turns each into a value block with a hidden answer and a `for` loop
  that stops at the first element that decides the answer, so the VM, `optcpp`/`optexe`, native and Wasm run them alike.
  `high` is read once; `k` takes the type of `low` and is read-only in the predicate by convention. `a -> b` is
  implication (`!a || b`, `b` runs only when `a` holds), binds looser than `||` and tighter than assignment, and groups
  to the right. A value block may hold a `for`/`while`/`loop`/`repeat` statement before its value, which the rewrite
  relies on. A `require(...)` or `ensure(...)` clause may hold a quantifier or `->`, or be a boolean combination (`a && b`, `a || b`,
  `!a`) of comparisons: the clause is then a `bool`
  expression over the parameters (and `result`, in `ensure`), and semantics moves it into a generated function
  `<definition>__require_clause_N` / `<definition>__ensure_clause_N` that takes those names and has `effects(none)`, so
  a clause that is not `bool` or calls a function with effects is a semantic error reported on that function and the
  position of the clause. A failed clause prints `requirement contract failed on <definition>: <clause>` (or
  `ensure contract failed ...`) and exits with code 3 on every backend, like a comparison clause. On a template the clause stays text
  until monomorphization, and each instance gets its own check function with the template arguments substituted. Other clause shapes are the comparisons `docs/spec/transforms.md`
  lists.
- **Proof constructs:** `[prove]`, loop `[invariant(...)]` and `[decreases(...)]`, `assert(...)`, `assume("reason", ...)`
  and `[ghost]` are written for a prover (`docs/architecture/FormalVerificationPlan.md`) and cost nothing at run time:
  the `proof-constructs` pass of the semantic validation manifest checks and records them before the validator, and the
  `proof-erasure` pass removes them after it, so no backend sees one and the IR is that of the program without them.
  - `[prove]` and `[prove(bounded(N))]` (`N` a positive integer literal) go on a function or method and require `[pure]`
    on the same definition (`prove requires a pure definition: add [pure] to /f`). `[namespace pure prove]` puts
    `[pure prove]` on every function of the namespace and the namespaces below it (a struct, enum, sum, extern
    declaration or `[test]` in it is left alone); `[namespace pure]` without `prove` stays an error. `prove` takes no
    other argument, appears once, and is an error on a struct, enum or sum. The transform stays on the definition (it
    generates no code); a prover reads it.
  - `[invariant(p, ...)]` and `[decreases(e, ...)]` sit between the header of a `for` or `while` loop and its body
    (`while(c) [invariant(0 <= i, i <= n) decreases(n - i)] { ... }`; transforms written before the loop keyword count
    as well). `invariant` takes one or more `bool` predicates and may repeat; `decreases` takes one or more integer
    terms (a lexicographic tuple), appears once, and implies each term is non-negative. They see the names visible at
    the top of the loop body (the loop variable of a `for` included) and are type-checked there; on any other node they
    are an error (`invariant is only valid on a for or while loop, not on ...`).
  - `assert(p)` and `assume("reason", p)` are statements. `p` must be a `bool` expression over the names in scope and
    may hold `forall`, `exists` and `->`; `assume` requires a non-empty string literal reason (`assume requires a
    non-empty reason string`), the escape hatch that a prover reports as trust debt. A program that defines its own
    `assert` or `assume` keeps it.
  - `[ghost]` goes on a local binding, a parameter or a struct field (`[ghost i32 mut] steps{0}`). A ghost value may be read
    only by ghost code: the initializer of a ghost binding, an assignment to a ghost local, a ghost argument of a call,
    `assert`, `assume`, `invariant` and `decreases`. Any other use is an error (`ghost value g is used in a run-time
    expression ...`), and so is a ghost parameter in a `require` or `ensure` clause, which is checked at run time. A
    ghost expression is erased, so it must have no effects: it may not call a definition that mutates arguments or
    touches the world, or print, or mutate a collection, or assign to a place it does not declare itself. Ghost
    parameters are supported on functions, struct methods (the receiver is not a parameter: a ghost parameter counts
    from the first one after it), templates and lambdas (the `call` method of the closure); an extern declaration
    rejects one (`ghost parameters are not supported on extern declarations`), since the foreign function has no ghost
    argument. Erasure drops the parameter and the argument of every call that passes it (positional or labeled). A
    ghost struct field (`[ghost i32] note{0}`) is part of the struct for the type checker and for ghost code
    (`p.note = 3`, `assert(p.note >= 0)`), and nothing else: erasure takes it out of the layout, out of every brace
    construction (the value is dropped, positional or labeled), and out of the helpers generated by `[generate(...)]`
    and of the reflection metadata. A read of a ghost field outside ghost code is an error (`ghost field note is used
    in a run-time expression ...`); a write of one is ghost code, so its value may not call an impure definition.
    Function values (`Function<R, A...>`) cannot hold a function with a ghost parameter.
  - Semantics lowers each predicate to `[ghost bool] __proof_<kind>_N{p}` (and `decreases(e)` to `e >= 0`) before the
    validator, so the ordinary type check, name resolution and quantifier rewrite apply to it and a diagnostic points
    at the construct; the erasure pass then drops every ghost binding. Each construct is also recorded in
    `Program::proofAnnotations` and published in the semantic product as `proofAnnotations` (`kind` one of `prove`,
    `bounded`, `invariant`, `decreases`, `assert`, `assume`, `ghost`; the predicate in canonical call form; the `reason`
    of an `assume`). The annotations of a template instance are published under the path of the instance (the template's own entry is
    replaced by one per instance); a ghost parameter of a lambda is recorded under the definition the lambda is in.
    Example:
    ```
    [return<i32> pure prove]
    sum_to([i32] n, [ghost i32] limit) {
      [i32 mut] total{0}
      [i32 mut] i{0}
      [ghost i32 mut] steps{0}
      while(i < n) [invariant(0 <= i, i <= n) decreases(n - i)] {
        total = total + i
        i = i + 1
        ++steps
      }
      assert(steps == n)
      assume("caller bound", limit >= n)
      return(total)
    }
    [return<int>]
    main() { return(sum_to(5, 9)) }
    ```
    `--dump-stage ast-semantic` shows the program without them:
    ```
    [return<i32>, pure, prove] /sum_to([i32] n) {
      [i32, mut] total{0}
      [i32, mut] i{0}
      while(less_than(i, n), do() { assign(total, plus(total, i)), assign(i, plus(i, 1)) })
      return total
    }
    [return<int>] /main() {
      return sum_to(5)
    }
    ```
    and `--dump-stage semantic-product` lists what a prover reads:
    ```
    proof_annotations[0]: kind="prove" definition_path="/sum_to" text="" source="1:19"
    proof_annotations[3]: kind="invariant" definition_path="/sum_to" text="less_equal(0, i)" source="6:17"
    proof_annotations[5]: kind="decreases" definition_path="/sum_to" text="minus(n, i)" source="6:43"
    proof_annotations[7]: kind="assume" definition_path="/sum_to" text="greater_equal(limit, n)" reason="caller bound" source="12:3"
    ```
    Nothing here proves anything yet: SMT verification condition generation is `TODO-7724`.
- **`return(value)`:** explicit return primitive; may appear as a statement inside control-flow blocks. For `void`
  definitions, `return()` is allowed. Implicit `return(void)` fires at end-of-body when omitted. Non-void definitions
  must return on all control paths; fallthrough is a compile-time error. Inside value blocks (binding initializers /
  brace constructors), `return(value)` returns from the block and yields its value.
- **IR note:** VM/native IR lowering supports numeric/bool `array<T>{...}` and `vector<T>{...}` construction plus their
  current call-shaped compatibility helper paths, along with `count`/`at`/`at_unsafe` on those sequences. Map literals
  are supported in VM/native for numeric/bool values, and string-keyed maps work when the keys are string literals or
  bindings backed by literals (string table entries). VM/native vectors now lower through an explicit heap-backed
  record header (`count`, `capacity`, `data_ptr`): `push`/`reserve` reallocate backing storage while capacity remains
  within the current `1024` dynamic-capacity ceiling and error once exceeded, and shrinking helpers (`pop`, `clear`,
  `remove_at`, `remove_swap`) work against that heap-backed record. Vector element access/mutation uses `data_ptr`
  indirection instead of fixed in-header element offsets. Vector constructors above the current VM/native local capacity
  limit (`1024`) are rejected during lowering with `collection literal exceeds local capacity limit (1024)`,
  and `reserve` with out-of-range or negative integer literal expressions (including folded signed/unsigned
  `plus`/`minus`/`negate`, such as `plus(1000i32, 25i32)`, `minus(1u64, 2u64)`, `plus(18446744073709551615u64, 1u64)`, or
  `negate(1i32)`) is also rejected at lowering time (`vector reserve exceeds local capacity limit (1024)` / `vector
  reserve expects non-negative capacity` / `vector reserve literal expression overflow`). Folded signed and unsigned
  literal-expression overflow now emits the deterministic lowering diagnostic `vector reserve literal expression
  overflow` instead of deferring to backend/runtime integer-overflow behavior.
