# `/std/outline`

[← API Reference Index](../README.md)

**4** public symbols (0 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/outline/RangeEdit` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/outline/definition_at` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/outline/fix_edit` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/outline/fix_files` | `function` | `touches_world` | `effects(heap_alloc)` |  |

## Structs

### `/std/outline/RangeEdit`

`struct` · `touches_world` · `effects(none)`

```prime
struct RangeEdit
```

Source: [`stdlib/std/outline/fixes.prime:20`](../../../stdlib/std/outline/fixes.prime#L20)

## Functions & Methods

### `/std/outline/definition_at`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
definition_at([/std/text/view/StringView] outlineText, [/std/text/view/StringView] file, [i32] line) -> /std/text/String
```

Source: [`stdlib/std/outline/cursor.prime:16`](../../../stdlib/std/outline/cursor.prime#L16)

### `/std/outline/fix_edit`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
fix_edit([/std/text/view/StringView] outlineText, [/std/text/view/StringView] box, [/std/text/view/StringView] file, [/std/text/view/StringView] source) -> /std/outline/RangeEdit
```

Source: [`stdlib/std/outline/fixes.prime:88`](../../../stdlib/std/outline/fixes.prime#L88)

### `/std/outline/fix_files`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
fix_files([/std/text/view/StringView] outlineText, [/std/text/view/StringView] box) -> vector<String>
```

Source: [`stdlib/std/outline/fixes.prime:48`](../../../stdlib/std/outline/fixes.prime#L48)
