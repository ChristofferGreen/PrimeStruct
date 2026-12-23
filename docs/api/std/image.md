# `/std/image`

[← API Reference Index](../README.md)

**16** public symbols (12 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/image/ImageError` | `struct` | `pure` | `effects(none)` |  |
| `/std/image/ImageError/invalid_operation` | `method` | `pure` | `effects(none)` |  |
| `/std/image/ImageError/read_unsupported` | `method` | `pure` | `effects(none)` |  |
| `/std/image/ImageError/result` | `method` | `pure` | `effects(none)` |  |
| `/std/image/ImageError/status` | `method` | `pure` | `effects(none)` |  |
| `/std/image/ImageError/why` | `method` | `pure` | `effects(none)` |  |
| `/std/image/ImageError/write_unsupported` | `method` | `pure` | `effects(none)` |  |
| `/std/image/imageErrorResult` | `function` | `pure` | `effects(none)` |  |
| `/std/image/imageErrorStatus` | `function` | `pure` | `effects(none)` |  |
| `/std/image/imageInvalidOperation` | `function` | `pure` | `effects(none)` |  |
| `/std/image/imageReadUnsupported` | `function` | `pure` | `effects(none)` |  |
| `/std/image/imageWriteUnsupported` | `function` | `pure` | `effects(none)` |  |
| `/std/image/png/read` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |
| `/std/image/png/write` | `function` | `touches_world` | `effects(file_read, file_write)` |  |
| `/std/image/ppm/read` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |
| `/std/image/ppm/write` | `function` | `touches_world` | `effects(file_read, file_write)` |  |

## Structs

### `/std/image/ImageError`

`struct` · `pure` · `effects(none)`

```prime
struct ImageError
```

Source: [`stdlib/std/image/image.prime:39`](../../../stdlib/std/image/image.prime#L39)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `invalid_operation` | `pure` | `effects(none)` |  |
| `read_unsupported` | `pure` | `effects(none)` |  |
| `result` | `pure` | `effects(none)` |  |
| `status` | `pure` | `effects(none)` |  |
| `why` | `pure` | `effects(none)` |  |
| `write_unsupported` | `pure` | `effects(none)` |  |

- **`invalid_operation`** (`/std/image/ImageError/invalid_operation`)

  ```prime
  invalid_operation() -> /std/image/ImageError
  ```

  Source: [`stdlib/std/image/image.prime:71`](../../../stdlib/std/image/image.prime#L71)

- **`read_unsupported`** (`/std/image/ImageError/read_unsupported`)

  ```prime
  read_unsupported() -> /std/image/ImageError
  ```

  Source: [`stdlib/std/image/image.prime:61`](../../../stdlib/std/image/image.prime#L61)

- **`result`** (`/std/image/ImageError/result`)

  ```prime
  result<T>([ImageError] err) -> Result<T, ImageError>
  ```

  Source: [`stdlib/std/image/image.prime:76`](../../../stdlib/std/image/image.prime#L76)

- **`status`** (`/std/image/ImageError/status`)

  ```prime
  status([/std/image/ImageError] err) -> Result<ImageError>
  ```

  Source: [`stdlib/std/image/image.prime:56`](../../../stdlib/std/image/image.prime#L56)

- **`why`** (`/std/image/ImageError/why`)

  ```prime
  why([/std/image/ImageError] err) -> string
  ```

  Source: [`stdlib/std/image/image.prime:45`](../../../stdlib/std/image/image.prime#L45)

- **`write_unsupported`** (`/std/image/ImageError/write_unsupported`)

  ```prime
  write_unsupported() -> /std/image/ImageError
  ```

  Source: [`stdlib/std/image/image.prime:66`](../../../stdlib/std/image/image.prime#L66)

## Free Functions

### `/std/image/imageErrorResult`

`function` · `pure` · `effects(none)`

```prime
imageErrorResult<T>([ImageError] err) -> Result<T, ImageError>
```

Source: [`stdlib/std/image/image.prime:102`](../../../stdlib/std/image/image.prime#L102)

### `/std/image/imageErrorStatus`

`function` · `pure` · `effects(none)`

```prime
imageErrorStatus([/std/image/ImageError] err) -> Result<ImageError>
```

Source: [`stdlib/std/image/image.prime:97`](../../../stdlib/std/image/image.prime#L97)

### `/std/image/imageInvalidOperation`

`function` · `pure` · `effects(none)`

```prime
imageInvalidOperation() -> /std/image/ImageError
```

Source: [`stdlib/std/image/image.prime:92`](../../../stdlib/std/image/image.prime#L92)

### `/std/image/imageReadUnsupported`

`function` · `pure` · `effects(none)`

```prime
imageReadUnsupported() -> /std/image/ImageError
```

Source: [`stdlib/std/image/image.prime:82`](../../../stdlib/std/image/image.prime#L82)

### `/std/image/imageWriteUnsupported`

`function` · `pure` · `effects(none)`

```prime
imageWriteUnsupported() -> /std/image/ImageError
```

Source: [`stdlib/std/image/image.prime:87`](../../../stdlib/std/image/image.prime#L87)

### `/std/image/png/read`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
read([i32, mut] width, [i32, mut] height, [vector<i32>, mut] pixels, [string] path) -> Result<ImageError>
```

Source: [`stdlib/std/image/png_decode.prime:711`](../../../stdlib/std/image/png_decode.prime#L711)

### `/std/image/png/write`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
write([string] path, [i32] width, [i32] height, [vector<i32>] pixels) -> Result<ImageError>
```

Source: [`stdlib/std/image/png_encode.prime:511`](../../../stdlib/std/image/png_encode.prime#L511)

### `/std/image/ppm/read`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
read([i32, mut] width, [i32, mut] height, [vector<i32>, mut] pixels, [string] path) -> Result<ImageError>
```

Source: [`stdlib/std/image/image.prime:391`](../../../stdlib/std/image/image.prime#L391)

### `/std/image/ppm/write`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
write([string] path, [i32] width, [i32] height, [vector<i32>] pixels) -> Result<ImageError>
```

Source: [`stdlib/std/image/image.prime:426`](../../../stdlib/std/image/image.prime#L426)
