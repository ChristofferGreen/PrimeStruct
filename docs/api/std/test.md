# `/std/test`

[← API Reference Index](../README.md)

Pure assertion helpers for unit and property tests.

**1** public symbols (1 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/test/check` | `function` | `pure` | `effects(none)` | Fail the enclosing test when ok is false, enabling shrinking in property tests. |

## Functions & Methods

### `/std/test/check`

`function` · `pure` · `effects(none)`

```prime
check([bool] ok) -> void
```

Fail the enclosing test when ok is false, enabling shrinking in property tests.

Source: [`stdlib/std/test/check.prime:7`](../../../stdlib/std/test/check.prime#L7)
