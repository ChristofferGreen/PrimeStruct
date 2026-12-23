# `/std/build`

[← API Reference Index](../README.md)

**6** public symbols (2 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/build/Compiler` | `struct` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/build/Foreign` | `struct` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/build/Graph` | `struct` | `pure` | `effects(none)` |  |
| `/std/build/Node` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/build/OptionDecl` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/build/export_version` | `function` | `pure` | `effects(none)` |  |

## Structs

### `/std/build/Compiler`

`struct` · `touches_world` · `effects(heap_alloc)`

```prime
struct Compiler
```

Source: [`stdlib/std/build/build.prime:34`](../../../stdlib/std/build/build.prime#L34)

### `/std/build/Foreign`

`struct` · `touches_world` · `effects(heap_alloc)`

```prime
struct Foreign
```

Source: [`stdlib/std/build/build.prime:157`](../../../stdlib/std/build/build.prime#L157)

### `/std/build/Graph`

`struct` · `pure` · `effects(none)`

```prime
struct Graph
```

| Field | Type / Default |
| --- | --- |
| `order` | `[vector<i32>, mut] {vector<i32>{}}` |

Source: [`stdlib/std/build/build.prime:688`](../../../stdlib/std/build/build.prime#L688)

### `/std/build/Node`

`struct` · `touches_world` · `effects(none)`

```prime
struct Node
```

Source: [`stdlib/std/build/build.prime:378`](../../../stdlib/std/build/build.prime#L378)

### `/std/build/OptionDecl`

`struct` · `touches_world` · `effects(none)`

```prime
struct OptionDecl
```

Source: [`stdlib/std/build/build.prime:585`](../../../stdlib/std/build/build.prime#L585)

## Functions & Methods

### `/std/build/export_version`

`function` · `pure` · `effects(none)`

```prime
export_version() -> i32
```

Source: [`stdlib/std/build/build.prime:27`](../../../stdlib/std/build/build.prime#L27)
