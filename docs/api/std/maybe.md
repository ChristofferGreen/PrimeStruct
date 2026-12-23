# `/std/maybe`

[← API Reference Index](../README.md)

**8** public symbols (8 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/Maybe/isEmpty` | `method` | `pure` | `effects(none)` | Return true when this Maybe holds none. |
| `/Maybe/isSome` | `method` | `pure` | `effects(none)` | Return true when this Maybe holds some(value). |
| `/Maybe/is_empty` | `method` | `pure` | `effects(none)` | Return true when this Maybe holds none. |
| `/Maybe/is_some` | `method` | `pure` | `effects(none)` | Return true when this Maybe holds some(value). |
| `/Maybe/unwrapOr` | `method` | `pure` | `effects(none)` | Return the contained value for some, or fallback for none. |
| `/std/maybe/Maybe` | `sum` | `pure` | `effects(none)` | An optional value holding either nothing (none) or a value of type T (some). |
| `/std/maybe/none` | `function` | `pure` | `effects(none)` | Construct an empty Maybe<T> containing none. |
| `/std/maybe/some` | `function` | `pure` | `effects(none)` | Wrap value in a present Maybe<T>. |

## Sum Types

### `/std/maybe/Maybe`

`sum` · `pure` · `effects(none)`

```prime
sum Maybe<T>
```

An optional value holding either nothing (none) or a value of type T (some).

| Variant | Payload |
| --- | --- |
| `none` | `unit` |
| `some` | `T` |

Source: [`stdlib/std/maybe/maybe.prime:4`](../../../stdlib/std/maybe/maybe.prime#L4)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `isEmpty` | `pure` | `effects(none)` | Return true when this Maybe holds none. |
| `isSome` | `pure` | `effects(none)` | Return true when this Maybe holds some(value). |
| `is_empty` | `pure` | `effects(none)` | Return true when this Maybe holds none. |
| `is_some` | `pure` | `effects(none)` | Return true when this Maybe holds some(value). |
| `unwrapOr` | `pure` | `effects(none)` | Return the contained value for some, or fallback for none. |

- **`isEmpty`** (`/Maybe/isEmpty`)

  ```prime
  isEmpty<T>([Maybe<T>] self) -> bool
  ```

  Return true when this Maybe holds none.

  Source: [`stdlib/std/maybe/maybe.prime:35`](../../../stdlib/std/maybe/maybe.prime#L35)

- **`isSome`** (`/Maybe/isSome`)

  ```prime
  isSome<T>([Maybe<T>] self) -> bool
  ```

  Return true when this Maybe holds some(value).

  Source: [`stdlib/std/maybe/maybe.prime:47`](../../../stdlib/std/maybe/maybe.prime#L47)

- **`is_empty`** (`/Maybe/is_empty`)

  ```prime
  is_empty<T>([Maybe<T>] self) -> bool
  ```

  Return true when this Maybe holds none.

  Source: [`stdlib/std/maybe/maybe.prime:59`](../../../stdlib/std/maybe/maybe.prime#L59)

- **`is_some`** (`/Maybe/is_some`)

  ```prime
  is_some<T>([Maybe<T>] self) -> bool
  ```

  Return true when this Maybe holds some(value).

  Source: [`stdlib/std/maybe/maybe.prime:71`](../../../stdlib/std/maybe/maybe.prime#L71)

- **`unwrapOr`** (`/Maybe/unwrapOr`)

  ```prime
  unwrapOr<T>([Maybe<T>] self, [T] fallback) -> T
  ```

  Return the contained value for some, or fallback for none.

  Source: [`stdlib/std/maybe/maybe.prime:23`](../../../stdlib/std/maybe/maybe.prime#L23)

## Free Functions

### `/std/maybe/none`

`function` · `pure` · `effects(none)`

```prime
none<T>() -> Maybe<T>
```

Construct an empty Maybe<T> containing none.

Source: [`stdlib/std/maybe/maybe.prime:16`](../../../stdlib/std/maybe/maybe.prime#L16)

### `/std/maybe/some`

`function` · `pure` · `effects(none)`

```prime
some<T>([T] value) -> Maybe<T>
```

Wrap value in a present Maybe<T>.

Source: [`stdlib/std/maybe/maybe.prime:10`](../../../stdlib/std/maybe/maybe.prime#L10)
