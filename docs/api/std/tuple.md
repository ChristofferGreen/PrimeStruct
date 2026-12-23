# `/std/tuple`

[← API Reference Index](../README.md)

Heterogeneous fixed-size product types indexed at compile time.

**4** public symbols (4 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/tuple/get` | `function` | `pure` | `effects(none)` | Return the element at compile-time Index by value. |
| `/std/tuple/get_ref` | `function` | `pure` | `effects(none)` | Return a reference to the element at compile-time Index. |
| `/std/tuple/make_tuple` | `function` | `pure` | `effects(none)` | Construct a tuple<Ts...> from the provided values. |
| `/std/tuple/tuple` | `struct` | `pure` | `effects(none)` | Heterogeneous product type storing values of types Ts... in order. |

## Structs

### `/std/tuple/tuple`

`struct` · `pure` · `effects(none)`

```prime
struct tuple<Ts>
```

Heterogeneous product type storing values of types Ts... in order.

| Field | Type / Default |
| --- | --- |
| `values` | `[Ts...] {}` |

Source: [`stdlib/std/tuple/tuple.prime:4`](../../../stdlib/std/tuple/tuple.prime#L4)

## Functions & Methods

### `/std/tuple/get`

`function` · `pure` · `effects(none)`

```prime
get<Index, Ts>([tuple<Ts...>] values) -> Ts[Index]
```

Return the element at compile-time Index by value.

Source: [`stdlib/std/tuple/tuple.prime:9`](../../../stdlib/std/tuple/tuple.prime#L9)

### `/std/tuple/get_ref`

`function` · `pure` · `effects(none)`

```prime
get_ref<Index, Ts>([Reference<tuple<Ts...>>] values) -> Reference<Ts[Index]>
```

Return a reference to the element at compile-time Index.

Source: [`stdlib/std/tuple/tuple.prime:14`](../../../stdlib/std/tuple/tuple.prime#L14)

### `/std/tuple/make_tuple`

`function` · `pure` · `effects(none)`

```prime
make_tuple<Ts>([Ts...] values) -> tuple<Ts...>
```

Construct a tuple<Ts...> from the provided values.

Source: [`stdlib/std/tuple/tuple.prime:19`](../../../stdlib/std/tuple/tuple.prime#L19)
