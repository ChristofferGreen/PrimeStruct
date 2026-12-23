# `/std/outline_metadata`

[← API Reference Index](../README.md)

**7** public symbols (1 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/outline_metadata/Mark` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/outline_metadata/Metadata` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/outline_metadata/format_version` | `function` | `pure` | `effects(none)` |  |
| `/std/outline_metadata/load_metadata` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |
| `/std/outline_metadata/metadata_path` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/outline_metadata/parse_metadata` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/outline_metadata/save_metadata` | `function` | `touches_world` | `effects(file_read, file_write, heap_alloc)` |  |

## Structs

### `/std/outline_metadata/Mark`

`struct` · `touches_world` · `effects(none)`

```prime
struct Mark
```

Source: [`stdlib/std/outline_metadata/metadata.prime:25`](../../../stdlib/std/outline_metadata/metadata.prime#L25)

### `/std/outline_metadata/Metadata`

`struct` · `touches_world` · `effects(none)`

```prime
struct Metadata
```

Source: [`stdlib/std/outline_metadata/metadata.prime:55`](../../../stdlib/std/outline_metadata/metadata.prime#L55)

## Functions & Methods

### `/std/outline_metadata/format_version`

`function` · `pure` · `effects(none)`

```prime
format_version() -> i32
```

Source: [`stdlib/std/outline_metadata/metadata.prime:18`](../../../stdlib/std/outline_metadata/metadata.prime#L18)

### `/std/outline_metadata/load_metadata`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
load_metadata([/std/text/view/StringView] folder) -> /std/outline_metadata/Metadata
```

Source: [`stdlib/std/outline_metadata/metadata.prime:268`](../../../stdlib/std/outline_metadata/metadata.prime#L268)

### `/std/outline_metadata/metadata_path`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
metadata_path([/std/text/view/StringView] folder) -> /std/text/String
```

Source: [`stdlib/std/outline_metadata/metadata.prime:258`](../../../stdlib/std/outline_metadata/metadata.prime#L258)

### `/std/outline_metadata/parse_metadata`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
parse_metadata([/std/text/view/StringView] text) -> /std/outline_metadata/Metadata
```

Source: [`stdlib/std/outline_metadata/metadata.prime:221`](../../../stdlib/std/outline_metadata/metadata.prime#L221)

### `/std/outline_metadata/save_metadata`

`function` · `touches_world` · `effects(file_read, file_write, heap_alloc)`

```prime
save_metadata([/std/text/view/StringView] folder, [/std/outline_metadata/Metadata] metadata) -> i32
```

Source: [`stdlib/std/outline_metadata/metadata.prime:294`](../../../stdlib/std/outline_metadata/metadata.prime#L294)
