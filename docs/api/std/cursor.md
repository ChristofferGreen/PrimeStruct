# `/std/cursor`

[← API Reference Index](../README.md)

**15** public symbols (15 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/cursor/Cursor` | `struct` | `pure` | `effects(none)` |  |
| `/std/cursor/advance` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/cursorEqual` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/cursorNotEqual` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/limitArray` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/limitVector` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/readArray` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/readVector` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/retreat` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/reverseLimitArray` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/reverseLimitVector` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/reverseStartArray` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/reverseStartVector` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/startArray` | `function` | `pure` | `effects(none)` |  |
| `/std/cursor/startVector` | `function` | `pure` | `effects(none)` |  |

## Structs

### `/std/cursor/Cursor`

`struct` · `pure` · `effects(none)`

```prime
struct Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:22`](../../../stdlib/std/cursor/cursor.prime#L22)

## Functions & Methods

### `/std/cursor/advance`

`function` · `pure` · `effects(none)`

```prime
advance<T>([Cursor<T>] cursor) -> Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:69`](../../../stdlib/std/cursor/cursor.prime#L69)

### `/std/cursor/cursorEqual`

`function` · `pure` · `effects(none)`

```prime
cursorEqual<T>([Cursor<T>] left, [Cursor<T>] right) -> bool
```

Source: [`stdlib/std/cursor/cursor.prime:112`](../../../stdlib/std/cursor/cursor.prime#L112)

### `/std/cursor/cursorNotEqual`

`function` · `pure` · `effects(none)`

```prime
cursorNotEqual<T>([Cursor<T>] left, [Cursor<T>] right) -> bool
```

Source: [`stdlib/std/cursor/cursor.prime:117`](../../../stdlib/std/cursor/cursor.prime#L117)

### `/std/cursor/limitArray`

`function` · `pure` · `effects(none)`

```prime
limitArray<T>([array<T>] values) -> Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:41`](../../../stdlib/std/cursor/cursor.prime#L41)

### `/std/cursor/limitVector`

`function` · `pure` · `effects(none)`

```prime
limitVector<T>([vector<T>] values) -> Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:47`](../../../stdlib/std/cursor/cursor.prime#L47)

### `/std/cursor/readArray`

`function` · `pure` · `effects(none)`

```prime
readArray<T>([array<T>] values, [Cursor<T>] cursor) -> T
```

Source: [`stdlib/std/cursor/cursor.prime:53`](../../../stdlib/std/cursor/cursor.prime#L53)

### `/std/cursor/readVector`

`function` · `pure` · `effects(none)`

```prime
readVector<T>([vector<T>] values, [Cursor<T>] cursor) -> T
```

Source: [`stdlib/std/cursor/cursor.prime:61`](../../../stdlib/std/cursor/cursor.prime#L61)

### `/std/cursor/retreat`

`function` · `pure` · `effects(none)`

```prime
retreat<T>([Cursor<T>] cursor) -> Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:106`](../../../stdlib/std/cursor/cursor.prime#L106)

### `/std/cursor/reverseLimitArray`

`function` · `pure` · `effects(none)`

```prime
reverseLimitArray<T>([array<T>] values) -> Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:94`](../../../stdlib/std/cursor/cursor.prime#L94)

### `/std/cursor/reverseLimitVector`

`function` · `pure` · `effects(none)`

```prime
reverseLimitVector<T>([vector<T>] values) -> Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:100`](../../../stdlib/std/cursor/cursor.prime#L100)

### `/std/cursor/reverseStartArray`

`function` · `pure` · `effects(none)`

```prime
reverseStartArray<T>([array<T>] values) -> Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:81`](../../../stdlib/std/cursor/cursor.prime#L81)

### `/std/cursor/reverseStartVector`

`function` · `pure` · `effects(none)`

```prime
reverseStartVector<T>([vector<T>] values) -> Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:87`](../../../stdlib/std/cursor/cursor.prime#L87)

### `/std/cursor/startArray`

`function` · `pure` · `effects(none)`

```prime
startArray<T>([array<T>] values) -> Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:27`](../../../stdlib/std/cursor/cursor.prime#L27)

### `/std/cursor/startVector`

`function` · `pure` · `effects(none)`

```prime
startVector<T>([vector<T>] values) -> Cursor<T>
```

Source: [`stdlib/std/cursor/cursor.prime:33`](../../../stdlib/std/cursor/cursor.prime#L33)
