# `/std/path`

[← API Reference Index](../README.md)

Pure lexical POSIX path manipulation helpers.

**8** public symbols (1 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/path/extension` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/path/file_name` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/path/is_absolute` | `function` | `pure` | `effects(none)` | Return true when path begins with '/'. |
| `/std/path/join` | `function` | `touches_world` | `effects(heap_alloc)` | Join base and path with a single separator without resolving '.' or '..'. |
| `/std/path/normalize` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/path/parent` | `function` | `touches_world` | `effects(heap_alloc)` | Return path without its final component, or '.' when there is no separator. |
| `/std/path/relative_to` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/path/stem` | `function` | `touches_world` | `effects(heap_alloc)` |  |

## Functions & Methods

### `/std/path/extension`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
extension([/std/text/view/StringView] path) -> /std/text/String
```

Source: [`stdlib/std/path/path.prime:154`](../../../stdlib/std/path/path.prime#L154)

### `/std/path/file_name`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
file_name([/std/text/view/StringView] path) -> /std/text/String
```

Source: [`stdlib/std/path/path.prime:137`](../../../stdlib/std/path/path.prime#L137)

### `/std/path/is_absolute`

`function` · `pure` · `effects(none)`

```prime
is_absolute([/std/text/view/StringView] path) -> bool
```

Return true when path begins with '/'.

Source: [`stdlib/std/path/path.prime:15`](../../../stdlib/std/path/path.prime#L15)

### `/std/path/join`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
join([/std/text/view/StringView] base, [/std/text/view/StringView] path) -> /std/text/String
```

Join base and path with a single separator without resolving '.' or '..'.

Source: [`stdlib/std/path/path.prime:98`](../../../stdlib/std/path/path.prime#L98)

### `/std/path/normalize`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
normalize([/std/text/view/StringView] path) -> /std/text/String
```

Source: [`stdlib/std/path/path.prime:167`](../../../stdlib/std/path/path.prime#L167)

### `/std/path/parent`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
parent([/std/text/view/StringView] path) -> /std/text/String
```

Return path without its final component, or '.' when there is no separator.

Source: [`stdlib/std/path/path.prime:116`](../../../stdlib/std/path/path.prime#L116)

### `/std/path/relative_to`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
relative_to([/std/text/view/StringView] path, [/std/text/view/StringView] base) -> /std/text/String
```

Source: [`stdlib/std/path/path.prime:190`](../../../stdlib/std/path/path.prime#L190)

### `/std/path/stem`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stem([/std/text/view/StringView] path) -> /std/text/String
```

Source: [`stdlib/std/path/path.prime:143`](../../../stdlib/std/path/path.prime#L143)
