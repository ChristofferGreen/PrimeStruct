# Error Handling and File I/O

> Part of the [PrimeStruct specification index](../PrimeStruct.md). Classification: **normative (draft)**.

### Error Handling (draft)
- **`Result` propagation:** the postfix `?` operator unwraps `Result<T, Error>` in-place; on error, it invokes a local
  `on_error` handler and then returns the error from the current function.
  - **Monadic view:** `value?` is equivalent to binding the success value and early-returning the error; it matches
    `Result.and_then` semantics and is the recommended shorthand for fallible sequencing.
  - **Graphics entry flow:** `?` is also valid inside `return<int>` definitions with a matching
    `on_error<ErrorType, Handler>(...)`; on error, the handler runs and the definition returns the raw error code.
  - **Current stdlib progress:** import `/std/file/*` to use `.prime`-authored `fileReadEof()`,
    `fileErrorIsEof(err)`, the type-owned `FileError.status(err)` / `FileError.result<T>(err)` namespace surface
    instead of hand-packing `FileError` results or hard-coding the EOF status code, plus receiver-style
    `err.status()` / `err.result<T>()` and the type-owned `FileError.why(err)` / `FileError.eof()` /
    `FileError.isEof(err)` helpers for explicit access to the current stdlib FileError helper surface. The same
    import also exposes
    `.prime`-authored `/File/openRead(...)`, `/File/openWrite(...)`, and `/File/openAppend(...)` wrappers so the
    legacy constructor-shaped `File<Mode>(path)` compatibility surface can resolve through stdlib-owned helpers while
    the host file substrate remains builtin and effect-gated underneath.
    Import `/std/collections/*` to use `.prime`-authored `containerErrorStatus(err)` /
    `containerErrorResult<T>(err)` compatibility helpers, the type-owned `ContainerError.status(err)` /
    `ContainerError.result<T>(err)` namespace surface, the canonical constructor helpers
    `ContainerError.missingKey()` / `ContainerError.indexOutOfBounds()` / `ContainerError.empty()` /
    `ContainerError.capacityExceeded()`, or the public `/ContainerError/status(err)` /
    `/ContainerError/result<T>(err)` wrappers plus `/ContainerError/why([ContainerError] err)`,
    `/ContainerError/missingKey()`, `/ContainerError/indexOutOfBounds()`, `/ContainerError/empty()`, and
    `/ContainerError/capacityExceeded()` wrappers. Compatibility wrappers keep the older snake_case root spellings for
    migration, and receiver-style `err.why()` / `err.status()` / `err.result<T>()` stay available instead of
    hand-packing container error codes or reaching through namespace-private helper paths.
    Import `/std/image/*` to use `.prime`-authored `imageReadUnsupported()`, `imageWriteUnsupported()`,
    `imageInvalidOperation()`, `imageErrorStatus(err)`, and `imageErrorResult<T>(err)` compatibility helpers, the
    type-owned `ImageError.status(err)` / `ImageError.result<T>(err)` namespace surface, or the public
    `/ImageError/status(err)` / `/ImageError/result<T>(err)` wrappers instead of hand-packing `ImageError` result
    codes, and load the public `/ImageError/why([ImageError] err)`, `/ImageError/read_unsupported()`,
    `/ImageError/write_unsupported()`, and `/ImageError/invalid_operation()` wrappers plus receiver-style
    `err.why()` / `err.status()` / `err.result<T>()` for explicit type-owned access to the current stdlib error
    strings and constructors. Import `/std/gfx/*` to use the type-owned `GfxError.why(err)` /
    `GfxError.status(err)` namespace surface, the public `windowCreateFailed()` / `deviceCreateFailed()` /
    `swapchainCreateFailed()` / `meshCreateFailed()` / `pipelineCreateFailed()` / `materialCreateFailed()` /
    `frameAcquireFailed()` / `queueSubmitFailed()` / `framePresentFailed()` wrappers, plus receiver-style
    `err.why()` / `err.status()` / `err.result<T>()`. Import `/std/gfx/experimental/*` only when preserving legacy
    compatibility imports; that namespace now acts as a compatibility shim over the canonical `/std/gfx/*` helper
    layer rather than as a peer public graphics contract.
- **Result values across calls:** with `/std/result/*` imported, `Result<T, E>` and `Result<E>` are the stdlib sum
  types, and every definition declared to return one hands its caller the sum (tag plus payload storage) whatever the
  payload types: named locals, forwarded calls (`return(inner())`), parameters, `ok`/`error` helpers and `?`
  propagation all return the same value, so `i64`/`f64`/`string` payloads and an error code of `0` survive the
  call. Builtin producers and the stdlib's hand-packed error helpers (`ContainerError.result<T>(err)`,
  `FileError.status(err)`) are converted to the sum when a stdlib-Result definition returns them. Without the import,
  the builtin `Result` keeps its packed representation (the error code in the high 32 bits, zero for ok), which
  cannot tell `ok` from an error code of `0`.
- **Result locals:** with `/std/result/*` imported, an `[auto]` local whose initializer is `Result.ok(x)`,
  `Result.map(source, lambda)` or `Result.and_then(source, lambda)` is the stdlib sum `Result<T, E>`, as if it were
  declared with that type, so its drop destroys the payload (a `Box` with a `String` is freed once). `T` comes from the
  payload or the lambda's returns and `E` from the source `Result` (`Result.ok` takes the error type of the
  definition's `on_error` or `Result` return). When `T` or `E` cannot be read this way (a lambda with returns of
  different types, a `Result.ok` in a definition with neither `on_error` nor a `Result` return) the local stays the
  packed builtin `Result`, as it does without the import. A `Result.ok(x)` source of such a combinator is built as the
  sum (`/std/result/ok<T, E>(x)`).
- **`ok` and `error` are written on `Result`:** the accessors are `Result.ok(...)`, `Result.error(...)` and
  `Result.why(...)` on the name `Result`. A method `ok` of a user struct (`probe.ok()` on a `Probe` from a call, a
  local, a field or a call) is that struct's method, on every backend, like any other method name.
- **Result arguments:** with `/std/result/*` imported, a `Result.ok(x)` written as the argument of
  a stdlib `Result` parameter builds the sum for that parameter, the same as `/std/result/ok<T, E>(x)` does.
- **Result elements:** a `vector<Result<T, E>>` of the stdlib sum stores each element inline (the tag and payload
  slots, like a struct element), so `push`, `values[i]`, `pick`, `Result.error` and `try` read back what was pushed;
  a `Result.ok(x)` pushed onto it builds the element's sum.
- **Result-returning entry:** an entry declared to return `Result<T, E>` or `Result<E>` ends the process with an exit
  code decoded from the value, the same on the VM, native, C++ and optimized C++ backends. `ok` exits with its payload
  when that is an integer (`i32`, `i64`, `u64`, `u8`, `int`); like any exit code it keeps the low 8 bits, so `0..255`
  is exact and `300` exits 44. An `ok` with no payload (`Result<E>`) or a non-integer payload exits 0. An `error` exits
  with its error code when that is an integer in 1..255, and with 1 otherwise: an error struct, a float or string
  error, an integer error of 0 (which must not look like an ok that exits 0) or an integer outside 1..255. The rule is
  the same for both representations: with `/std/result/*` imported the entry returns the stdlib sum (tag plus
  payload storage; `Result.ok(x)` builds one too), and without the import the builtin packed `Result` (the error code
  in the high 32 bits, the ok payload in the low 32 bits; `Result<E>` is the error code itself, 0 for ok). The
  declared return type picks the decoder, so every return of one entry is decoded the same way. Wasm decodes the builtin packed
  forms too (the module's exported `main` returns the exit code; each return becomes an in-place decode, since Wasm has
  no jump to an appended block); a stdlib `Result` sum is read through its address, which Wasm does not support. The
  GLSL target does not decode and keeps the raw return value.
- **Local handlers:** error handling is explicit and local to the scope that declares it.
  - `on_error<ErrorType, Handler>(args...)` is a semantic transform that attaches an error handler to a definition or
    block body.
  - **A handler has a fixed shape.** Its first parameter is the error (of `ErrorType`) and it has one more
    parameter for each bound `args...`. Semantics rejects a handler with another parameter count or another first
    parameter type at the `on_error` transform that names it (the handler's definition is a related span).
  - **Handlers flow into nested blocks.** The handler a definition declares applies to every block nested in its body:
    `if` branches, loop bodies (`loop`, `while`, `for`, `repeat`), `pick` arms, statement blocks (`block() { ... }`)
    and block arguments. A `?` in a nested block needs no `on_error` of its own.
  - **A block can override the handler.** `[on_error<ErrorType, Handler>(args...)] block() { ... }` replaces the
    handler for that block and for everything nested in it. A `?` uses the nearest enclosing handler: the override of
    the innermost block (inside the definition) that has one, else the definition's. When the block ends the outer
    handler applies again. The block form works anywhere a statement does, also inside an `if` branch or a loop body,
    and a definition with no `on_error` of its own can use it to cover a part of its body. A block that only carries
    `on_error` is a statement block; with a `return` transform it is still a nested definition.
  - **`?` is an early exit like `return`.** In a nested block it runs the handler in force, then destroys the owning
    locals of the blocks it leaves, innermost block first and each block's locals in reverse declaration order,
    then those of the body, and returns the error from the definition (the code for a `return<int>` definition, the
    `Result` for a `Result` definition). Every owning local is destroyed exactly once; a loop does not run its
    next iteration.
  - A `?` with no handler anywhere in force (the definition has no `on_error` and no enclosing block overrides it) is a
    compile-time error reported at that `?`, naming the definition.
  - A `?` or `try(...)` written among the arguments of a call to a user definition belongs to the caller: it reports
    through the caller's `on_error` and return type, not the callee's (`add(1i32, try(fetch()))`).
  - A missing `on_error` for a `?` usage is a compile-time error.
  - A `try(...)` or `?` whose `Result` has a struct payload may be the receiver of a field access:
    `try(make_pair()).left` and `make_pair()?.left` read the field `left` of the ok payload, and the error path runs
    the handler first like any other `?`. The receiver type is the ok payload type of the `Result`; a payload that is
    not a struct, or a field the struct does not have, is a compile-time error at the access (`field access requires
    struct receiver`, `unknown field: name`).
  - The handler signature is `Handler(ErrorType err, args...)`.
  - Bound arguments are evaluated when the error is raised, not at declaration time.
  - Example (the same shapes run on the VM, native and C++ backends; the handler runs before the locals are destroyed):
    ```
    import /std/result/*

    [struct]
    Noisy() {
      [i32 mut] id{0i32}

      [public effects(io_out)]
      Destroy() {
        print_line(this.id)
      }
    }

    [return<Result<i32, i32>>]
    check([i32] value) {
      if(value > 2i32) {
        return(/std/result/error<i32, i32>(value + 4i32))
      }
      return(Result.ok(value))
    }

    [effects(io_out)]
    on_outer([i32] err) {
      print_line(100i32 + err)
    }

    [effects(io_out)]
    on_inner([i32] err) {
      print_line(200i32 + err)
    }

    [return<i32> effects(io_out) on_error<i32, /on_outer>]
    in_if([i32] value) {
      [Noisy] a{Noisy{1i32}}
      if(value > 0i32) {
        [Noisy] b{Noisy{2i32}}
        [i32] x{check(value)?}
        print_line(x)
      }
      return(0i32)
    }

    [return<i32> effects(io_out) on_error<i32, /on_outer>]
    in_loop([i32] limit) {
      [i32 mut] i{0i32}
      while(i < limit) {
        [Noisy] b{Noisy{2i32}}
        [i32] x{check(i)?}
        print_line(x)
        i = i + 1i32
      }
      return(0i32)
    }

    [return<i32> effects(io_out) on_error<i32, /on_outer>]
    overridden([i32] value) {
      [on_error<i32, /on_inner>] block() {
        [i32] x{check(value)?}
        print_line(x)
      }
      [i32] y{check(value + 3i32)?}
      return(y)
    }

    [return<int> effects(io_out)]
    main() {
      print_line(in_if(5i32))
      print_line(in_loop(9i32))
      print_line(overridden(1i32))
      print_line(overridden(5i32))
      return(0i32)
    }
    ```
    `in_if(5i32)`: `check` fails with 9 inside the `if`, so `on_outer` prints 109, `b` and then `a` are destroyed
    (prints 2, 1) and the call returns 9. `in_loop(9i32)` fails in the fourth iteration: the iterations before it
    destroyed their `b`, the fourth runs the handler (107) and destroys its `b`. `overridden(1i32)` prints 1 from the
    override block, and its `y` takes the error of `check(4)` with `on_outer` (108), so the outer handler applies
    again after the block; `overridden(5i32)` fails inside the block, so `on_inner` runs (209).

### File I/O (draft)
- **RAII object:** `File<Mode>` is the owning file handle with automatic close on scope exit (`Destroy`).
  - `File<Mode>` is a hybrid surface: host file open/read/write/close behavior remains effect-gated runtime substrate,
    while the user-facing helper layer should live in stdlib `.prime`.
  - `File<Mode>` is move-only; `Clone` is a compile-time error.
  - `close()` disarms the handle so `Destroy` becomes a no-op.
- **Modes:** `Read`, `Write`, `Append`.
- **Construction:** `/File/openRead(path)`, `/File/openWrite(path)`, and `/File/openAppend(path)` return
  `Result<File<Mode>, FileError>`. The imported constructor-shaped `File<Mode>(path)` form is legacy compatibility
  helper syntax that routes through the same mode-specific open helpers; it is not value construction syntax.
  - `path` is a `string` (string literal or literal-backed binding in VM/native) or a `StringView`. A path built at
    run time is a `String`; `import /std/file_path/*` adds the `StringView` forms of the three open helpers, so
    `/File/openRead(name.view())` opens it (VM and the optimized C++ backend). A missing file is its `FileError`
    (`ENOENT`). Any other path argument is an argument type mismatch (`expected string`). With `import /std/result/*`
    the open helpers return the stdlib `Result` sum, whose `ok` payload is the handle; `?` and `on_error` read it
    the same way. Next to `import /std/file/*` the constructor-shaped `File<Mode>(path)` calls the mode's open helper
    (`/File/openRead`, `openWrite`, `openAppend`), so it takes the same path types: a `StringView` path picks the
    `/std/file_path` overload.
- **Methods (all return `Result<FileError>`):**
  - `readByte([i32 mut] value)` (reads one byte into `value`; leaves `value` unchanged on error)
  - `write(values...)` (variadic text write)
  - `writeLine(values...)` (variadic + newline)
  - `writeByte(u8_value)`
  - `writeBytes(array<u8>)`
  - `flush()`
  - `close()`
- **Error type:** `FileError` carries `why()` (owned `string`).
  - `readByte(...)` reports deterministic end-of-file as `EOF`.
  - Import `/std/file/*` for the current stdlib-authored file helper layer:
    `fileReadEof()`, `fileErrorIsEof(err)`,
    `FileError.why(err)`, `FileError.eof()`, `FileError.isEof(err)`,
    `/File/openRead(...)`, `/File/openWrite(...)`, `/File/openAppend(...)`,
    `/File/readByte(...)`, zero-to-nine-value heterogenous `/File/write(...)` and
    `/File/writeLine(...)` overload families,
    `/File/writeByte(...)`, `/File/writeBytes(...)`, `/File/flush(...)`, and
    `/File/close<Mode>(...)`.
    Compatibility wrappers keep the older snake_case spellings (`open_read`, `read_byte`, `write_line`,
    `write_byte`, `write_bytes`, `is_eof`) available for migration-only callers.
    Imported legacy constructor-shaped `File<Mode>(path)` calls now route through those `.prime`
    mode-specific open wrappers, and imported method/free-call sugar now prefers the same stdlib
    layer for `readByte`, `write`, `writeLine`, `writeByte`, `writeBytes`, `flush`, and
    `close` across that current zero-to-nine-value overload family. Once `write(...)` or
    `writeLine(...)` exceeds the fixed wrapper ladder, imported broader slash-calls and method
    sugar now fall back to the builtin variadic `/file/*` surface instead of extending the stdlib
    overload family further.
  - The stdlib file layer defines `FileError.why(err)` as the public type-owned wrapper over the intrinsic
    file-error string mapping, so direct `err.why()` and `Result.why(...)` can route through stdlib-owned helper
    surface while platform-specific code-to-string translation stays builtin substrate. It also defines
    `FileError.eof()` so EOF values can be constructed from the same type-owned stdlib surface, plus
    `FileError.isEof(err)` so EOF classification can use that same surface via direct calls or `err.isEof()`.
- **Whole files by path:** `import /std/file_path/*` provides `readAll(path, out)`: `path` is a `StringView`, so a
  `String` made at run time names the file (`readAll(name.view(), out)`), and `out` is replaced with every byte of the
  file, as they are (no UTF-8 check; `/std/text/view` `readTextInto` is the checked form). It returns
  `Result<FileError>`: ok, or the errno of the failure (`ENOENT` for a missing file, `EISDIR` for a directory, `EFBIG`
  for a file over 1 GiB), with `out` left alone. It needs `effects(file_read, heap_alloc)` and runs on the VM and the
  optimized C++ backend (`--emit=optexe`, `--emit=optcpp`); the native, Wasm and simple C++ backends do not have it yet.
  The module is separate from `/std/file`, so a program that imports only `/std/file` does not parse the text modules.
  ```prime
  import /std/file/*
  import /std/file_path/*
  import /std/text/*
  import /std/text/view/*

  [int effects(io_out, file_read, heap_alloc)]
  main() {
    [String mut] name{stringFrom("notes")}
    name.append(".txt")
    [String mut] content{String{}}
    [Result<FileError>] read{readAll(name.view(), content)}
    if(Result.error(read)) {
      print_line(Result.why(read))
      return(1)
    }
    print_line(content.count())
    return(0)
  }
  ```
  Without a `notes.txt` it prints `ENOENT` and exits 1; with one it prints its size in bytes.
- **Effect requirement:** read-only file operations require `effects(file_read)` and write/append operations require
  `effects(file_write)`. `file_write` also implies `file_read` for compatibility.
- **Example:**
  ```
  [return<Result<FileError>> effects(file_write, io_err)
   on_error<FileError, /log_file_error>(path)]
  write_ppm([string] path, [i32] width, [i32] height) {
    [File<Write>] file{ File<Write>(path)? }
    file.writeLine("P3")?
    file.writeLine(width, " ", height)?
    file.writeLine("255")?
    file.writeLine(255, " ", 0, " ", 0)?
    return(Result.ok())
  }

  [effects(io_err)]
  /log_file_error([FileError] err, [string] path) {
    print_line_error(path)
    print_line_error(": "utf8)
    print_line_error(err.why())
  }
  ```

### Image File I/O (draft)
- **Shared stdlib surface:** the shared image file-I/O API currently lives under `/std/image/*`.
- **Current prototype surface:**
  - `ImageError`
  - `ppm.read(width, height, pixels, path) -> Result<ImageError>`
  - `ppm.write(path, width, height, pixels) -> Result<ImageError>`
  - `png.read(width, height, pixels, path) -> Result<ImageError>`
  - `png.write(path, width, height, pixels) -> Result<ImageError>`
- **Buffer contract:** `width` and `height` are `i32` out-parameters, and `pixels` is a flat `vector<i32>` in RGB byte
  order (`r, g, b, r, g, b, ...`).
- **Current effect requirement:** image file I/O follows `File<...>` behavior: `ppm.read(...)` and `png.read(...)`
  require `effects(file_read, heap_alloc)` because they reset/materialize the pixel buffer, while `ppm.write(...)` and
  `png.write(...)` require `effects(file_write)`. `file_write` still implies `file_read` for compatibility with mixed
  read/write entrypoints.
- **Current backend contract:** `ppm.read(...)` currently parses ASCII `P3` and binary `P6` PPM files in VM/native/Wasm
  (and C++ emitter flows via the shared stdlib implementation). Missing files, malformed headers, overflowed read-side
  size arithmetic, unsupported max values, non-positive dimensions, missing binary-raster separators, truncated
  payloads, and out-of-range ASCII component values deterministically return `image_invalid_operation`. On Wasm-wasi,
  the current `effects(file_read, heap_alloc)` read contract now compiles through target validation instead of failing
  on the shared heap-backed pixel-buffer materialization path. `ppm.write(...)` now emits ASCII `P3` PPM files in
  VM/native/Wasm for strictly positive `width`/`height` pairs with an exact `width * height * 3` RGB payload; invalid
  dimensions, payload mismatches, overflowed write-side size arithmetic, out-of-range components, and file-open/write
  failures deterministically return `image_invalid_operation`. `png.read(...)` now validates PNG signatures/chunks,
  including CRCs for critical chunks and stricter `PLTE`/`IDAT` ordering for the current subset, and fully decodes the
  current PNG read subset for both non-interlaced and Adam7-interlaced images: 1/2/4/8/16-bit grayscale, 1/2/4/8-bit
  indexed-color, 8/16-bit grayscale+alpha, and 8/16-bit RGB/RGBA inputs whose `IDAT` payload uses stored/no-compression
  deflate blocks, fixed-Huffman deflate blocks, or dynamic-Huffman deflate blocks, with filter-`0`, filter-`1` (`Sub`),
  filter-`2` (`Up`), filter-`3` (`Average`), and filter-`4` (`Paeth`) scanlines. The shared decoder accepts a single
  `PLTE` chunk before the `IDAT` run when present, indexed-color inputs require that palette before decode, and
  multi-chunk `IDAT` payloads must stay consecutive once decoding data begins. Fixed-Huffman reads now cover both
  literal-only payloads and length/distance backreferences with overlapping copy semantics, and dynamic-Huffman reads
  now cover both literal-only payloads and length/distance backreferences with explicit code-length tables. Successful
  reads materialize the public flat RGB buffer, reconstructing Adam7 passes into image order while expanding packed
  grayscale samples to full-range RGB, downscaling 16-bit channel samples into RGB bytes, expanding palette indexes into
  RGB, and dropping alpha when decoding 8/16-bit grayscale+alpha or 8/16-bit RGBA inputs. Malformed or missing PNGs,
  including critical-chunk CRC mismatches, overflowed read-side size arithmetic, invalid `PLTE`/`IDAT` ordering,
  malformed Adam7 scanline payloads, and indexed palette overruns, deterministically return `image_invalid_operation`.
  `png.write(...)` now emits non-interlaced 8-bit RGB PNG files in VM/native/Wasm (and C++ emitter flows via the shared
  stdlib implementation) using a single `IHDR`/`IDAT`/`IEND` layout, stored/no-compression deflate blocks, and
  filter-`0` scanlines for the current write subset; invalid dimensions, payload mismatches, overflowed write-side size
  arithmetic, out-of-range components, and file-open/write failures deterministically return `image_invalid_operation`.
- **Error strings:** `ImageError.why()` currently returns `image_read_unsupported`, `image_write_unsupported`, or
  `image_invalid_operation`.
  - Import `/std/image/*` for the current stdlib-authored ImageError helper layer:
    `imageReadUnsupported()`, `imageWriteUnsupported()`, `imageInvalidOperation()`,
    `imageErrorStatus(err)`, and `imageErrorResult<T>(err)`.
  - The image stdlib layer also defines `/ImageError/why([ImageError] err)` as the public wrapper over the
    current `ImageError.why(err)` mapping so explicit type-owned calls stay on the stdlib surface. It also
    defines `/ImageError/read_unsupported()`, `/ImageError/write_unsupported()`, and
    `/ImageError/invalid_operation()` so ImageError constructor values can come from that same public
    type-owned stdlib surface instead of only from package-level image helpers.
- **Example:**
  ```
  import /std/image/*

  [effects(heap_alloc, io_out, file_write), return<int>]
  main() {
    [i32 mut] width{0i32}
    [i32 mut] height{0i32}
    [vector<i32> mut] pixels{vector<i32>{}}
    print_line(Result.why(ppm.read(width, height, pixels, "input.ppm"utf8)))
    print_line(Result.why(ppm.write("output.ppm"utf8, width, height, pixels)))
    print_line(Result.why(png.read(width, height, pixels, "input.png"utf8)))
    print_line(Result.why(png.write("output.png"utf8, width, height, pixels)))
    return(plus(width, height))
  }
  ```
