# `/std/image`

[← API Reference Index](../README.md)

**22** public symbols (18 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/ImageError/invalid_operation` | `method` | `pure` | `effects(none)` |  |
| `/ImageError/read_unsupported` | `method` | `pure` | `effects(none)` |  |
| `/ImageError/result` | `method` | `pure` | `effects(none)` |  |
| `/ImageError/status` | `method` | `pure` | `effects(none)` |  |
| `/ImageError/why` | `method` | `pure` | `effects(none)` |  |
| `/ImageError/write_unsupported` | `method` | `pure` | `effects(none)` |  |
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

## Functions & Methods

### `/ImageError/invalid_operation`

`method` · `pure` · `effects(none)`

```prime
invalid_operation() -> /std/image/ImageError
```

Source: [`stdlib/std/image/image.prime:27`](../../../stdlib/std/image/image.prime#L27)

### `/ImageError/read_unsupported`

`method` · `pure` · `effects(none)`

```prime
read_unsupported() -> /std/image/ImageError
```

Source: [`stdlib/std/image/image.prime:17`](../../../stdlib/std/image/image.prime#L17)

### `/ImageError/result`

`method` · `pure` · `effects(none)`

```prime
result<T>([ImageError] err) -> Result<T, ImageError>
```

Source: [`stdlib/std/image/image.prime:32`](../../../stdlib/std/image/image.prime#L32)

### `/ImageError/status`

`method` · `pure` · `effects(none)`

```prime
status([/std/image/ImageError] err) -> Result<ImageError>
```

Source: [`stdlib/std/image/image.prime:12`](../../../stdlib/std/image/image.prime#L12)

### `/ImageError/why`

`method` · `pure` · `effects(none)`

```prime
why([/std/image/ImageError] err) -> string
```

Source: [`stdlib/std/image/image.prime:7`](../../../stdlib/std/image/image.prime#L7)

### `/ImageError/write_unsupported`

`method` · `pure` · `effects(none)`

```prime
write_unsupported() -> /std/image/ImageError
```

Source: [`stdlib/std/image/image.prime:22`](../../../stdlib/std/image/image.prime#L22)

### `/std/image/ImageError/invalid_operation`

`method` · `pure` · `effects(none)`

```prime
invalid_operation() -> /std/image/ImageError
```

Source: [`stdlib/std/image/image.prime:71`](../../../stdlib/std/image/image.prime#L71)

### `/std/image/ImageError/read_unsupported`

`method` · `pure` · `effects(none)`

```prime
read_unsupported() -> /std/image/ImageError
```

Source: [`stdlib/std/image/image.prime:61`](../../../stdlib/std/image/image.prime#L61)

### `/std/image/ImageError/result`

`method` · `pure` · `effects(none)`

```prime
result<T>([ImageError] err) -> Result<T, ImageError>
```

Source: [`stdlib/std/image/image.prime:76`](../../../stdlib/std/image/image.prime#L76)

### `/std/image/ImageError/status`

`method` · `pure` · `effects(none)`

```prime
status([/std/image/ImageError] err) -> Result<ImageError>
```

Source: [`stdlib/std/image/image.prime:56`](../../../stdlib/std/image/image.prime#L56)

### `/std/image/ImageError/why`

`method` · `pure` · `effects(none)`

```prime
why([/std/image/ImageError] err) -> string
```

Source: [`stdlib/std/image/image.prime:45`](../../../stdlib/std/image/image.prime#L45)

### `/std/image/ImageError/write_unsupported`

`method` · `pure` · `effects(none)`

```prime
write_unsupported() -> /std/image/ImageError
```

Source: [`stdlib/std/image/image.prime:66`](../../../stdlib/std/image/image.prime#L66)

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
