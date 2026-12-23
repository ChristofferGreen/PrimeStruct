# `/std/glob`

[← API Reference Index](../README.md)

**4** public symbols (2 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/glob/GlobTask` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/glob/depthErrorCode` | `function` | `pure` | `effects(none)` |  |
| `/std/glob/glob` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |
| `/std/glob/patternErrorCode` | `function` | `pure` | `effects(none)` |  |

## Structs

### `/std/glob/GlobTask`

`struct` · `touches_world` · `effects(none)`

```prime
struct GlobTask
```

Source: [`stdlib/std/glob/glob.prime:176`](../../../stdlib/std/glob/glob.prime#L176)

## Functions & Methods

### `/std/glob/depthErrorCode`

`function` · `pure` · `effects(none)`

```prime
depthErrorCode() -> i32
```

Source: [`stdlib/std/glob/glob.prime:24`](../../../stdlib/std/glob/glob.prime#L24)

### `/std/glob/glob`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
glob([/std/text/view/StringView] base, [/std/text/view/StringView] pattern, [vector<String>, mut] matches, [vector<String>, mut] listed) -> Result<FileError>
```

Source: [`stdlib/std/glob/glob.prime:261`](../../../stdlib/std/glob/glob.prime#L261)

### `/std/glob/patternErrorCode`

`function` · `pure` · `effects(none)`

```prime
patternErrorCode() -> i32
```

Source: [`stdlib/std/glob/glob.prime:17`](../../../stdlib/std/glob/glob.prime#L17)
