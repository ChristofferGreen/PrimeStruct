# `/std/dir`

[← API Reference Index](../README.md)

**5** public symbols (3 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/dir/DirEntry` | `struct` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/dir/dirKindDirectory` | `function` | `pure` | `effects(none)` |  |
| `/std/dir/dirKindFile` | `function` | `pure` | `effects(none)` |  |
| `/std/dir/dirKindOther` | `function` | `pure` | `effects(none)` |  |
| `/std/dir/listDirectory` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |

## Structs

### `/std/dir/DirEntry`

`struct` · `touches_world` · `effects(heap_alloc)`

```prime
struct DirEntry
```

Source: [`stdlib/std/dir/dir.prime:23`](../../../stdlib/std/dir/dir.prime#L23)

## Functions & Methods

### `/std/dir/dirKindDirectory`

`function` · `pure` · `effects(none)`

```prime
dirKindDirectory() -> i32
```

Source: [`stdlib/std/dir/dir.prime:46`](../../../stdlib/std/dir/dir.prime#L46)

### `/std/dir/dirKindFile`

`function` · `pure` · `effects(none)`

```prime
dirKindFile() -> i32
```

Source: [`stdlib/std/dir/dir.prime:41`](../../../stdlib/std/dir/dir.prime#L41)

### `/std/dir/dirKindOther`

`function` · `pure` · `effects(none)`

```prime
dirKindOther() -> i32
```

Source: [`stdlib/std/dir/dir.prime:51`](../../../stdlib/std/dir/dir.prime#L51)

### `/std/dir/listDirectory`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
listDirectory([/std/text/view/StringView] path, [vector</std/dir/DirEntry>, mut] out) -> Result<FileError>
```

Source: [`stdlib/std/dir/dir.prime:79`](../../../stdlib/std/dir/dir.prime#L79)
