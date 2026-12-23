# `/std/ffi`

[← API Reference Index](../README.md)

C ABI type aliases, raw pointers, and borrowed NUL-terminated C strings.

**34** public symbols (27 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/ffi/CFn0` | `struct` | `pure` | `effects(none)` |  |
| `/std/ffi/CFn1` | `struct` | `pure` | `effects(none)` |  |
| `/std/ffi/CFn2` | `struct` | `pure` | `effects(none)` |  |
| `/std/ffi/CFn3` | `struct` | `pure` | `effects(none)` |  |
| `/std/ffi/CLenPtr` | `struct` | `pure` | `effects(none)` |  |
| `/std/ffi/CLenPtrInt` | `struct` | `pure` | `effects(none)` |  |
| `/std/ffi/CPtrLen` | `struct` | `pure` | `effects(none)` |  |
| `/std/ffi/CPtrLenInt` | `struct` | `pure` | `effects(none)` |  |
| `/std/ffi/CStr` | `struct` | `pure` | `effects(none)` | Borrowed non-null NUL-terminated C string pointer (const char *). |
| `/std/ffi/CStrOpt` | `struct` | `pure` | `effects(none)` | Borrowed nullable NUL-terminated C string pointer (const char * or null). |
| `/std/ffi/CppError` | `struct` | `pure` | `effects(none)` |  |
| `/std/ffi/RawPointer` | `struct` | `pure` | `effects(none)` | Nullable raw memory address exchanged with foreign C code (0 is null). |
| `/std/ffi/cLenPtr` | `function` | `pure` | `effects(none)` |  |
| `/std/ffi/cLenPtrInt` | `function` | `pure` | `effects(none)` |  |
| `/std/ffi/cLenPtrIntMut` | `function` | `pure` | `effects(none)` |  |
| `/std/ffi/cLenPtrMut` | `function` | `pure` | `effects(none)` |  |
| `/std/ffi/cPtrLen` | `function` | `pure` | `effects(none)` |  |
| `/std/ffi/cPtrLenInt` | `function` | `pure` | `effects(none)` |  |
| `/std/ffi/cPtrLenIntMut` | `function` | `pure` | `effects(none)` |  |
| `/std/ffi/cPtrLenMut` | `function` | `pure` | `effects(none)` |  |
| `/std/ffi/cStr` | `function` | `touches_world` | `effects(none)` |  |
| `/std/ffi/cStrOpt` | `function` | `touches_world` | `effects(none)` |  |
| `/std/ffi/cStrOptOf` | `function` | `touches_world` | `effects(none)` |  |
| `/std/ffi/c_void` | `struct` | `pure` | `effects(none)` | Opaque pointee type for untyped RawPointer<c_void> addresses. |
| `/std/ffi/checked` | `function` | `pure` | `effects(none)` | Convert a non-null RawPointer<T> to some(Pointer<T>), or none for null. |
| `/std/ffi/foreignByteSlice` | `function` | `touches_world` | `effects(ffi)` |  |
| `/std/ffi/foreignStringView` | `function` | `touches_world` | `effects(ffi)` |  |
| `/std/ffi/rawFrom` | `function` | `pure` | `effects(none)` | Convert a Pointer<T> into a raw numeric address for foreign code. |
| `/std/ffi/read` | `function` | `pure` | `effects(none)` |  |
| `/std/ffi/readC` | `function` | `pure` | `effects(ffi)` |  |
| `/std/ffi/releaseForeignViews` | `function` | `touches_world` | `effects(ffi)` |  |
| `/std/ffi/takeCStr` | `function` | `touches_world` | `effects(ffi, heap_alloc)` |  |
| `/std/ffi/write` | `function` | `pure` | `effects(none)` |  |
| `/std/ffi/writeC` | `function` | `pure` | `effects(ffi)` |  |

## Structs

### `/std/ffi/CFn0`

`struct` · `pure` · `effects(none)`

```prime
struct CFn0<R>
```

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0i32}` |

Source: [`stdlib/std/ffi/ffi.prime:175`](../../../stdlib/std/ffi/ffi.prime#L175)

### `/std/ffi/CFn1`

`struct` · `pure` · `effects(none)`

```prime
struct CFn1<R, A0>
```

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0i32}` |

Source: [`stdlib/std/ffi/ffi.prime:180`](../../../stdlib/std/ffi/ffi.prime#L180)

### `/std/ffi/CFn2`

`struct` · `pure` · `effects(none)`

```prime
struct CFn2<R, A0, A1>
```

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0i32}` |

Source: [`stdlib/std/ffi/ffi.prime:185`](../../../stdlib/std/ffi/ffi.prime#L185)

### `/std/ffi/CFn3`

`struct` · `pure` · `effects(none)`

```prime
struct CFn3<R, A0, A1, A2>
```

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0i32}` |

Source: [`stdlib/std/ffi/ffi.prime:190`](../../../stdlib/std/ffi/ffi.prime#L190)

### `/std/ffi/CLenPtr`

`struct` · `pure` · `effects(none)`

```prime
struct CLenPtr
```

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0u64}` |
| `count` | `[u64] {0u64}` |

Source: [`stdlib/std/ffi/ffi.prime:276`](../../../stdlib/std/ffi/ffi.prime#L276)

### `/std/ffi/CLenPtrInt`

`struct` · `pure` · `effects(none)`

```prime
struct CLenPtrInt
```

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0u64}` |
| `count` | `[u64] {0u64}` |

Source: [`stdlib/std/ffi/ffi.prime:314`](../../../stdlib/std/ffi/ffi.prime#L314)

### `/std/ffi/CPtrLen`

`struct` · `pure` · `effects(none)`

```prime
struct CPtrLen
```

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0u64}` |
| `count` | `[u64] {0u64}` |

Source: [`stdlib/std/ffi/ffi.prime:257`](../../../stdlib/std/ffi/ffi.prime#L257)

### `/std/ffi/CPtrLenInt`

`struct` · `pure` · `effects(none)`

```prime
struct CPtrLenInt
```

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0u64}` |
| `count` | `[u64] {0u64}` |

Source: [`stdlib/std/ffi/ffi.prime:295`](../../../stdlib/std/ffi/ffi.prime#L295)

### `/std/ffi/CStr`

`struct` · `pure` · `effects(none)`

```prime
struct CStr
```

Borrowed non-null NUL-terminated C string pointer (const char *).

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0u64}` |

Source: [`stdlib/std/ffi/ffi.prime:111`](../../../stdlib/std/ffi/ffi.prime#L111)

### `/std/ffi/CStrOpt`

`struct` · `pure` · `effects(none)`

```prime
struct CStrOpt
```

Borrowed nullable NUL-terminated C string pointer (const char * or null).

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0u64}` |

Source: [`stdlib/std/ffi/ffi.prime:116`](../../../stdlib/std/ffi/ffi.prime#L116)

### `/std/ffi/CppError`

`struct` · `pure` · `effects(none)`

```prime
struct CppError
```

| Field | Type / Default |
| --- | --- |
| `code` | `[i32] {0i32}` |

Source: [`stdlib/std/ffi/ffi.prime:334`](../../../stdlib/std/ffi/ffi.prime#L334)

### `/std/ffi/RawPointer`

`struct` · `pure` · `effects(none)`

```prime
struct RawPointer<T>
```

Nullable raw memory address exchanged with foreign C code (0 is null).

| Field | Type / Default |
| --- | --- |
| `address` | `[u64] {0i32}` |

Source: [`stdlib/std/ffi/ffi.prime:47`](../../../stdlib/std/ffi/ffi.prime#L47)

### `/std/ffi/c_void`

`struct` · `pure` · `effects(none)`

```prime
struct c_void
```

Opaque pointee type for untyped RawPointer<c_void> addresses.

Source: [`stdlib/std/ffi/ffi.prime:41`](../../../stdlib/std/ffi/ffi.prime#L41)

## Functions & Methods

### `/std/ffi/cLenPtr`

`function` · `pure` · `effects(none)`

```prime
cLenPtr([/std/collections/slice/ReadSlice__t938e9516a78205be] bytes) -> /std/ffi/CLenPtr
```

Source: [`stdlib/std/ffi/ffi.prime:285`](../../../stdlib/std/ffi/ffi.prime#L285)

### `/std/ffi/cLenPtrInt`

`function` · `pure` · `effects(none)`

```prime
cLenPtrInt([/std/collections/slice/ReadSlice__t938e9516a78205be] bytes) -> /std/ffi/CLenPtrInt
```

Source: [`stdlib/std/ffi/ffi.prime:323`](../../../stdlib/std/ffi/ffi.prime#L323)

### `/std/ffi/cLenPtrIntMut`

`function` · `pure` · `effects(none)`

```prime
cLenPtrIntMut([/std/collections/slice/WriteSlice__t938e9516a78205be] bytes) -> /std/ffi/CLenPtrInt
```

Source: [`stdlib/std/ffi/ffi.prime:328`](../../../stdlib/std/ffi/ffi.prime#L328)

### `/std/ffi/cLenPtrMut`

`function` · `pure` · `effects(none)`

```prime
cLenPtrMut([/std/collections/slice/WriteSlice__t938e9516a78205be] bytes) -> /std/ffi/CLenPtr
```

Source: [`stdlib/std/ffi/ffi.prime:290`](../../../stdlib/std/ffi/ffi.prime#L290)

### `/std/ffi/cPtrLen`

`function` · `pure` · `effects(none)`

```prime
cPtrLen([/std/collections/slice/ReadSlice__t938e9516a78205be] bytes) -> /std/ffi/CPtrLen
```

Source: [`stdlib/std/ffi/ffi.prime:266`](../../../stdlib/std/ffi/ffi.prime#L266)

### `/std/ffi/cPtrLenInt`

`function` · `pure` · `effects(none)`

```prime
cPtrLenInt([/std/collections/slice/ReadSlice__t938e9516a78205be] bytes) -> /std/ffi/CPtrLenInt
```

Source: [`stdlib/std/ffi/ffi.prime:304`](../../../stdlib/std/ffi/ffi.prime#L304)

### `/std/ffi/cPtrLenIntMut`

`function` · `pure` · `effects(none)`

```prime
cPtrLenIntMut([/std/collections/slice/WriteSlice__t938e9516a78205be] bytes) -> /std/ffi/CPtrLenInt
```

Source: [`stdlib/std/ffi/ffi.prime:309`](../../../stdlib/std/ffi/ffi.prime#L309)

### `/std/ffi/cPtrLenMut`

`function` · `pure` · `effects(none)`

```prime
cPtrLenMut([/std/collections/slice/WriteSlice__t938e9516a78205be] bytes) -> /std/ffi/CPtrLen
```

Source: [`stdlib/std/ffi/ffi.prime:271`](../../../stdlib/std/ffi/ffi.prime#L271)

### `/std/ffi/cStr`

`function` · `touches_world` · `effects(none)`

```prime
cStr([/std/text/view/StringView] text) -> /std/ffi/CStr
```

Source: [`stdlib/std/ffi/ffi.prime:127`](../../../stdlib/std/ffi/ffi.prime#L127)

### `/std/ffi/cStrOpt`

`function` · `touches_world` · `effects(none)`

```prime
cStrOpt([/std/maybe/Maybe__td490d6b20a5a7d87] text) -> /std/ffi/CStrOpt
```

Source: [`stdlib/std/ffi/ffi.prime:152`](../../../stdlib/std/ffi/ffi.prime#L152)

### `/std/ffi/cStrOptOf`

`function` · `touches_world` · `effects(none)`

```prime
cStrOptOf([/std/text/view/StringView] text) -> /std/ffi/CStrOpt
```

Source: [`stdlib/std/ffi/ffi.prime:164`](../../../stdlib/std/ffi/ffi.prime#L164)

### `/std/ffi/checked`

`function` · `pure` · `effects(none)`

```prime
checked<T>([RawPointer<T>] raw) -> Maybe<Pointer<T>>
```

Convert a non-null RawPointer<T> to some(Pointer<T>), or none for null.

Source: [`stdlib/std/ffi/ffi.prime:62`](../../../stdlib/std/ffi/ffi.prime#L62)

### `/std/ffi/foreignByteSlice`

`function` · `touches_world` · `effects(ffi)`

```prime
foreignByteSlice([/std/ffi/RawPointer__t9bb90834764549f6] owner, [/std/ffi/RawPointer__t9bb90834764549f6] base, [u64] length) -> /std/collections/slice/ReadSlice__t938e9516a78205be
```

Source: [`stdlib/std/ffi/ffi.prime:240`](../../../stdlib/std/ffi/ffi.prime#L240)

### `/std/ffi/foreignStringView`

`function` · `touches_world` · `effects(ffi)`

```prime
foreignStringView([/std/ffi/RawPointer__t9bb90834764549f6] owner, [/std/ffi/RawPointer__t9bb90834764549f6] base, [u64] length) -> /std/text/view/StringView
```

Source: [`stdlib/std/ffi/ffi.prime:234`](../../../stdlib/std/ffi/ffi.prime#L234)

### `/std/ffi/rawFrom`

`function` · `pure` · `effects(none)`

```prime
rawFrom<T>([Pointer<T>] pointer) -> RawPointer<T>
```

Convert a Pointer<T> into a raw numeric address for foreign code.

Source: [`stdlib/std/ffi/ffi.prime:53`](../../../stdlib/std/ffi/ffi.prime#L53)

### `/std/ffi/read`

`function` · `pure` · `effects(none)`

```prime
read<T>([RawPointer<T>] raw) -> T
```

Source: [`stdlib/std/ffi/ffi.prime:72`](../../../stdlib/std/ffi/ffi.prime#L72)

### `/std/ffi/readC`

`function` · `pure` · `effects(ffi)`

```prime
readC<T>([RawPointer<c_void>] raw) -> T
```

Source: [`stdlib/std/ffi/ffi.prime:90`](../../../stdlib/std/ffi/ffi.prime#L90)

### `/std/ffi/releaseForeignViews`

`function` · `touches_world` · `effects(ffi)`

```prime
releaseForeignViews([/std/ffi/RawPointer__t9bb90834764549f6] owner) -> void
```

Source: [`stdlib/std/ffi/ffi.prime:246`](../../../stdlib/std/ffi/ffi.prime#L246)

### `/std/ffi/takeCStr`

`function` · `touches_world` · `effects(ffi, heap_alloc)`

```prime
takeCStr([/std/ffi/RawPointer__t9bb90834764549f6] raw) -> /std/text/String
```

Source: [`stdlib/std/ffi/ffi.prime:204`](../../../stdlib/std/ffi/ffi.prime#L204)

### `/std/ffi/write`

`function` · `pure` · `effects(none)`

```prime
write<T>([RawPointer<T>] raw, [T] value) -> void
```

Source: [`stdlib/std/ffi/ffi.prime:78`](../../../stdlib/std/ffi/ffi.prime#L78)

### `/std/ffi/writeC`

`function` · `pure` · `effects(ffi)`

```prime
writeC<T>([RawPointer<c_void>] raw, [T] value) -> void
```

Source: [`stdlib/std/ffi/ffi.prime:97`](../../../stdlib/std/ffi/ffi.prime#L97)
