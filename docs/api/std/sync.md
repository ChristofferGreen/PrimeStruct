# `/std/sync`

[← API Reference Index](../README.md)

Shared synchronization primitives for concurrent tasks: Atomic, Mutex, RwLock, and Channel.

**7** public symbols (7 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/sync/Atomic` | `struct` | `pure` | `effects(none)` | Sequentially consistent reference-counted atomic integer cell (i32 or i64). |
| `/std/sync/Channel` | `struct` | `pure` | `effects(none)` | Bounded reference-counted MPMC message queue for sendable values of type T. |
| `/std/sync/Mutex` | `struct` | `pure` | `effects(none)` | Reference-counted exclusive lock owning a sendable value of type T. |
| `/std/sync/RwLock` | `struct` | `pure` | `effects(none)` | Writer-preferring reference-counted reader-writer lock owning a sendable value of type T. |
| `/std/sync/__psatomic_add_i64` | `function` | `pure` | `effects(none)` |  |
| `/std/sync/__psatomic_load_i64` | `function` | `pure` | `effects(none)` |  |
| `/std/sync/__psatomic_store_i64` | `function` | `pure` | `effects(none)` |  |

## Structs

### `/std/sync/Atomic`

`struct` · `pure` · `effects(none)`

```prime
struct Atomic<T>
```

Sequentially consistent reference-counted atomic integer cell (i32 or i64).

| Field | Type / Default |
| --- | --- |
| `initial` | `[ctor_only, T] {convert<T>(0i32)}` |
| `load` | `[effects(atomic), return<T>] () {` |
| `store` | `[effects(atomic), return<void>] ([T] value) {` |
| `add` | `[effects(atomic), return<T>] ([T] delta) {` |
| `exchange` | `[effects(atomic), return<T>] ([T] value) {` |
| `compareExchange` | `[effects(atomic), return<bool>] ([T] expected, [T] desired) {` |
| `Copy` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Move` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Destroy` | `[mut, effects(heap_alloc)] () {` |

Source: [`stdlib/std/sync/sync.prime:590`](../../../stdlib/std/sync/sync.prime#L590)

### `/std/sync/Channel`

`struct` · `pure` · `effects(none)`

```prime
struct Channel<T>
```

Bounded reference-counted MPMC message queue for sendable values of type T.

| Field | Type / Default |
| --- | --- |
| `capacity` | `[i32] {1i32}` |
| `send` | `[effects(channel), return<void>] ([T, move] value) {` |
| `receive` | `[effects(channel), return<Maybe<T>>] () {` |
| `trySend` | `[effects(channel), return<bool>] ([T, move] value) {` |
| `tryReceive` | `[effects(channel), return<Maybe<T>>] () {` |
| `close` | `[effects(channel), return<void>] () {` |
| `Copy` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Move` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Destroy` | `[mut, effects(heap_alloc)] () {` |

Source: [`stdlib/std/sync/sync.prime:480`](../../../stdlib/std/sync/sync.prime#L480)

### `/std/sync/Mutex`

`struct` · `pure` · `effects(none)`

```prime
struct Mutex<T>
```

Reference-counted exclusive lock owning a sendable value of type T.

| Field | Type / Default |
| --- | --- |
| `initial` | `[ctor_only, T, move] {}` |
| `locked` | `[effects(lock), return<auto>] <Body>([Body, mut] body) {` |
| `Copy` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Move` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Destroy` | `[mut, effects(heap_alloc)] () {` |

Source: [`stdlib/std/sync/sync.prime:218`](../../../stdlib/std/sync/sync.prime#L218)

### `/std/sync/RwLock`

`struct` · `pure` · `effects(none)`

```prime
struct RwLock<T>
```

Writer-preferring reference-counted reader-writer lock owning a sendable value of type T.

| Field | Type / Default |
| --- | --- |
| `initial` | `[ctor_only, T, move] {}` |
| `read` | `[effects(lock), return<auto>] <Body>([Body, mut] body) {` |
| `write` | `[effects(lock), return<auto>] <Body>([Body, mut] body) {` |
| `Copy` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Move` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Destroy` | `[mut, effects(heap_alloc)] () {` |

Source: [`stdlib/std/sync/sync.prime:333`](../../../stdlib/std/sync/sync.prime#L333)

## Functions & Methods

### `/std/sync/__psatomic_add_i64`

`function` · `pure` · `effects(none)`

```prime
__psatomic_add_i64([Pointer<i64>] cell, [i64] delta) -> i64
```

Source: [`stdlib/std/sync/sync.prime:56`](../../../stdlib/std/sync/sync.prime#L56)

### `/std/sync/__psatomic_load_i64`

`function` · `pure` · `effects(none)`

```prime
__psatomic_load_i64([Pointer<i64>] cell) -> i64
```

Source: [`stdlib/std/sync/sync.prime:40`](../../../stdlib/std/sync/sync.prime#L40)

### `/std/sync/__psatomic_store_i64`

`function` · `pure` · `effects(none)`

```prime
__psatomic_store_i64([Pointer<i64>] cell, [i64] value) -> void
```

Source: [`stdlib/std/sync/sync.prime:48`](../../../stdlib/std/sync/sync.prime#L48)
