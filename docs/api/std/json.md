# `/std/json`

[← API Reference Index](../README.md)

**9** public symbols (3 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/json/Document` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/json/DocumentNode` | `struct` | `pure` | `effects(none)` |  |
| `/std/json/ParseError` | `struct` | `pure` | `effects(none)` |  |
| `/std/json/ValueKind` | `struct` | `pure` | `effects(none)` |  |
| `/std/json/Writer` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/json/parse` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/json/parseBytes` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/json/parseBytesLimited` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/json/parseLimited` | `function` | `touches_world` | `effects(heap_alloc)` |  |

## Structs

### `/std/json/Document`

`struct` · `touches_world` · `effects(none)`

```prime
struct Document
```

| Field | Type / Default |
| --- | --- |
| `nodes` | `[vector</std/json/DocumentNode>, mut] {vector</std/json/DocumentNode>{}}` |
| `pool` | `[/std/text/String, mut] {String{}}` |
| `errorAt` | `[i32, mut] {-1i32}` |
| `errorKind` | `[i32, mut] {0i32}` |
| `source` | `[/std/text/String, mut] {String{}}` |
| `pos` | `[i32, mut] {0i32}` |
| `maxDepth` | `[i32, mut] {0i32}` |

Source: [`stdlib/std/json/json.prime:228`](../../../stdlib/std/json/json.prime#L228)

### `/std/json/DocumentNode`

`struct` · `pure` · `effects(none)`

```prime
struct DocumentNode
```

Source: [`stdlib/std/json/json.prime:205`](../../../stdlib/std/json/json.prime#L205)

### `/std/json/ParseError`

`struct` · `pure` · `effects(none)`

```prime
struct ParseError
```

Source: [`stdlib/std/json/json.prime:184`](../../../stdlib/std/json/json.prime#L184)

### `/std/json/ValueKind`

`struct` · `pure` · `effects(none)`

```prime
struct ValueKind
```

Source: [`stdlib/std/json/json.prime:173`](../../../stdlib/std/json/json.prime#L173)

### `/std/json/Writer`

`struct` · `touches_world` · `effects(none)`

```prime
struct Writer
```

| Field | Type / Default |
| --- | --- |
| `levels` | `[/std/text/String, mut] {String{}}` |
| `afterKey` | `[bool, mut] {false}` |

Source: [`stdlib/std/json/json.prime:12`](../../../stdlib/std/json/json.prime#L12)

## Functions & Methods

### `/std/json/parse`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
parse([/std/text/view/StringView] text) -> /std/json/Document
```

Source: [`stdlib/std/json/json.prime:915`](../../../stdlib/std/json/json.prime#L915)

### `/std/json/parseBytes`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
parseBytes([/std/collections/slice/ReadSlice__t938e9516a78205be] bytes) -> /std/json/Document
```

Source: [`stdlib/std/json/json.prime:931`](../../../stdlib/std/json/json.prime#L931)

### `/std/json/parseBytesLimited`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
parseBytesLimited([/std/collections/slice/ReadSlice__t938e9516a78205be] bytes, [i32] maxDepth) -> /std/json/Document
```

Source: [`stdlib/std/json/json.prime:936`](../../../stdlib/std/json/json.prime#L936)

### `/std/json/parseLimited`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
parseLimited([/std/text/view/StringView] text, [i32] maxDepth) -> /std/json/Document
```

Source: [`stdlib/std/json/json.prime:922`](../../../stdlib/std/json/json.prime#L922)
