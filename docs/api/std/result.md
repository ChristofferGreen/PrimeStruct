# `/std/result`

[← API Reference Index](../README.md)

**3** public symbols (3 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/result/Result` | `sum` | `pure` | `effects(none)` |  |
| `/std/result/error` | `function` | `pure` | `effects(none)` |  |
| `/std/result/ok` | `function` | `pure` | `effects(none)` |  |

## Sum Types

### `/std/result/Result`

`sum` · `pure` · `effects(none)`

```prime
sum Result<T, E>
```

| Variant | Payload |
| --- | --- |
| `ok` | `T` |
| `error` | `E` |

Source: [`stdlib/std/result/result.prime:4`](../../../stdlib/std/result/result.prime#L4)

## Functions & Methods

### `/std/result/error`

`function` · `pure` · `effects(none)`

```prime
error<T, E>([E] err) -> Result<T, E>
```

Source: [`stdlib/std/result/result.prime:28`](../../../stdlib/std/result/result.prime#L28)

### `/std/result/ok`

`function` · `pure` · `effects(none)`

```prime
ok<T, E>([T] value) -> Result<T, E>
```

Source: [`stdlib/std/result/result.prime:16`](../../../stdlib/std/result/result.prime#L16)
