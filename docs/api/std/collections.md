# `/std/collections`

[← API Reference Index](../README.md)

**160** public symbols (160 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/collections/ContainerError` | `struct` | `pure` | `effects(none)` | Error code payload returned by fallible container operations. |
| `/std/collections/ContainerError/capacityExceeded` | `method` | `pure` | `effects(none)` | Construct a ContainerError indicating container capacity was exceeded. |
| `/std/collections/ContainerError/capacity_exceeded` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/ContainerError/empty` | `method` | `pure` | `effects(none)` | Construct a ContainerError indicating a container was empty. |
| `/std/collections/ContainerError/indexOutOfBounds` | `method` | `pure` | `effects(none)` | Construct a ContainerError indicating an index was outside valid bounds. |
| `/std/collections/ContainerError/index_out_of_bounds` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/ContainerError/missingKey` | `method` | `pure` | `effects(none)` | Construct a ContainerError indicating a requested map key was not found. |
| `/std/collections/ContainerError/missing_key` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/ContainerError/result` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/ContainerError/status` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/ContainerError/why` | `method` | `pure` | `effects(none)` | Return a human-readable description of err. |
| `/std/collections/containerCapacityExceeded` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/containerEmpty` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/containerErrorResult` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/containerErrorStatus` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/containerIndexOutOfBounds` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/containerMissingKey` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/Entry` | `struct` | `pure` | `effects(none)` | Key-value entry pair stored in a map. |
| `/std/collections/map/Map` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/map/Map/at` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/map/Map/at_unsafe` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/map/Map/contains` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/map/Map/count` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/map/Map/insert` | `method` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/map/Map/tryAt` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/map/MapValue` | `struct` | `pure` | `effects(none)` | Associative key-value map container mapping Comparable keys K to values V. |
| `/std/collections/map/MapValue/mapAt` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/map/MapValue/mapAtUnsafe` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/map/MapValue/mapContains` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/map/MapValue/mapCount` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/map/MapValue/mapInsert` | `method` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/map/MapValue/mapTryAt` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/map/at` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/at_ref` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/at_unsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/at_unsafe_ref` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/contains` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/contains_ref` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/count_ref` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/entry` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/insert` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/map/insert_ref` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/map/map` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/map/mapAt` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/mapAtRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/mapAtUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/mapAtUnsafeRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/mapContains` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/mapContainsRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/mapCount` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/mapCountRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/mapInsert` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/map/mapInsertRef` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/map/mapNew` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/map/mapPair` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/map/mapSingle` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/map/mapTryAt` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/mapTryAtRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/tryAt` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/map/tryAt_ref` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/ring_buffer/RingBuffer` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/ring_buffer/at` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/ring_buffer/capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/ring_buffer/count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/ring_buffer/push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/ring_buffer/ring_buffer` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/ring_buffer/slotUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/slice/Read` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/slice/ReadSlice` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/slice/ReadSlice/dataUnsafe` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/slice/Write` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/slice/WriteSlice` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/slice/WriteSlice/dataUnsafe` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/slice/arraySlice` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/slice/arraySliceMut` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/slice/arrayView` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/slice/readSliceMake` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/slice/writeSliceMake` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/SoaVector` | `struct` | `pure` | `effects(none)` | Column-oriented container storing struct elements in separate field buffers. |
| `/std/collections/soa/SoaVector/count` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/soa/SoaVector/get` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/soa/SoaVector/push` | `method` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/SoaVector/ref` | `method` | `pure` | `effects(none)` |  |
| `/std/collections/soa/SoaVector/reserve` | `method` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/count_ref` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/field_view` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/from_aos` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/get` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/get_ref` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/ref` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/ref_ref` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/single` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/soa` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/soaVectorCount` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/soaVectorCountRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/soaVectorFieldView` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/soaVectorFromAos` | `function` | `pure` | `effects(heap_alloc)` | Convert a vector<T> (AoS) into a column-oriented SoaVector<T>. |
| `/std/collections/soa/soaVectorGet` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/soaVectorGetRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/soaVectorNew` | `function` | `pure` | `effects(heap_alloc)` | Create an empty SoaVector<T>. |
| `/std/collections/soa/soaVectorPush` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/soaVectorRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/soaVectorRefRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa/soaVectorReserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/soaVectorSingle` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/soaVectorToAos` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/soaVectorToAosRef` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/to_aos` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa/to_aos_ref` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/Vector` | `struct` | `pure` | `effects(none)` | Growable heap-backed contiguous sequence of T with RAII ownership. |
| `/std/collections/vector/at` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/at_unsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/pop` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/remove_at` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/remove_swap` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/slice` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/sliceMut` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vector` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorAt` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorAtRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorAtUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorAtUnsafeRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorBorrowSlot` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorCapacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorCapacityRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorClear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorClearRef` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorCount` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorCountRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorDropRange` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorDropSlot` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorElementRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorFreeStorage` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorInitSlot` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorMovePrefixToBuffer` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorPop` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorPopRef` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorPush` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorPushRef` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorRemoveAt` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorRemoveAtRef` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorRemoveSwap` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorRemoveSwapRef` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorReserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorReserveRef` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/vector/vectorSlice` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorSliceMut` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorSlotUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorTakeSlot` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/vectorView` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/vector/view` | `function` | `pure` | `effects(none)` |  |

## Structs

### `/std/collections/ContainerError`

`struct` · `pure` · `effects(none)`

```prime
struct ContainerError
```

Error code payload returned by fallible container operations.

Source: [`stdlib/std/collections/errors.prime:54`](../../../stdlib/std/collections/errors.prime#L54)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `capacityExceeded` | `pure` | `effects(none)` | Construct a ContainerError indicating container capacity was exceeded. |
| `capacity_exceeded` | `pure` | `effects(none)` |  |
| `empty` | `pure` | `effects(none)` | Construct a ContainerError indicating a container was empty. |
| `indexOutOfBounds` | `pure` | `effects(none)` | Construct a ContainerError indicating an index was outside valid bounds. |
| `index_out_of_bounds` | `pure` | `effects(none)` |  |
| `missingKey` | `pure` | `effects(none)` | Construct a ContainerError indicating a requested map key was not found. |
| `missing_key` | `pure` | `effects(none)` |  |
| `result` | `pure` | `effects(none)` |  |
| `status` | `pure` | `effects(none)` |  |
| `why` | `pure` | `effects(none)` | Return a human-readable description of err. |

- **`capacityExceeded`** (`/std/collections/ContainerError/capacityExceeded`)

  ```prime
  capacityExceeded() -> /std/collections/ContainerError
  ```

  Construct a ContainerError indicating container capacity was exceeded.

  Source: [`stdlib/std/collections/errors.prime:107`](../../../stdlib/std/collections/errors.prime#L107)

- **`capacity_exceeded`** (`/std/collections/ContainerError/capacity_exceeded`)

  ```prime
  capacity_exceeded() -> /std/collections/ContainerError
  ```

  Source: [`stdlib/std/collections/errors.prime:112`](../../../stdlib/std/collections/errors.prime#L112)

- **`empty`** (`/std/collections/ContainerError/empty`)

  ```prime
  empty() -> /std/collections/ContainerError
  ```

  Construct a ContainerError indicating a container was empty.

  Source: [`stdlib/std/collections/errors.prime:102`](../../../stdlib/std/collections/errors.prime#L102)

- **`indexOutOfBounds`** (`/std/collections/ContainerError/indexOutOfBounds`)

  ```prime
  indexOutOfBounds() -> /std/collections/ContainerError
  ```

  Construct a ContainerError indicating an index was outside valid bounds.

  Source: [`stdlib/std/collections/errors.prime:92`](../../../stdlib/std/collections/errors.prime#L92)

- **`index_out_of_bounds`** (`/std/collections/ContainerError/index_out_of_bounds`)

  ```prime
  index_out_of_bounds() -> /std/collections/ContainerError
  ```

  Source: [`stdlib/std/collections/errors.prime:97`](../../../stdlib/std/collections/errors.prime#L97)

- **`missingKey`** (`/std/collections/ContainerError/missingKey`)

  ```prime
  missingKey() -> /std/collections/ContainerError
  ```

  Construct a ContainerError indicating a requested map key was not found.

  Source: [`stdlib/std/collections/errors.prime:82`](../../../stdlib/std/collections/errors.prime#L82)

- **`missing_key`** (`/std/collections/ContainerError/missing_key`)

  ```prime
  missing_key() -> /std/collections/ContainerError
  ```

  Source: [`stdlib/std/collections/errors.prime:87`](../../../stdlib/std/collections/errors.prime#L87)

- **`result`** (`/std/collections/ContainerError/result`)

  ```prime
  result<T>([ContainerError] err) -> Result<T, ContainerError>
  ```

  Source: [`stdlib/std/collections/errors.prime:117`](../../../stdlib/std/collections/errors.prime#L117)

- **`status`** (`/std/collections/ContainerError/status`)

  ```prime
  status([/std/collections/ContainerError] err) -> Result</std/collections/ContainerError>
  ```

  Source: [`stdlib/std/collections/errors.prime:77`](../../../stdlib/std/collections/errors.prime#L77)

- **`why`** (`/std/collections/ContainerError/why`)

  ```prime
  why([/std/collections/ContainerError] err) -> string
  ```

  Return a human-readable description of err.

  Source: [`stdlib/std/collections/errors.prime:60`](../../../stdlib/std/collections/errors.prime#L60)

### `/std/collections/map/Entry`

`struct` · `pure` · `effects(none)`

```prime
struct Entry<K, V>
```

Key-value entry pair stored in a map.

Source: [`stdlib/std/collections/map.prime:11`](../../../stdlib/std/collections/map.prime#L11)

### `/std/collections/map/Map`

`struct` · `pure` · `effects(none)`

```prime
struct Map<K, V>
```

Source: [`stdlib/std/collections/map.prime:337`](../../../stdlib/std/collections/map.prime#L337)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `at` | `pure` | `effects(none)` |  |
| `at_unsafe` | `pure` | `effects(none)` |  |
| `contains` | `pure` | `effects(none)` |  |
| `count` | `pure` | `effects(none)` |  |
| `insert` | `pure` | `effects(heap_alloc)` |  |
| `tryAt` | `pure` | `effects(none)` |  |

- **`at`** (`/std/collections/map/Map/at`)

  ```prime
  at([K] key) -> V
  ```

  Source: [`stdlib/std/collections/map.prime:359`](../../../stdlib/std/collections/map.prime#L359)

- **`at_unsafe`** (`/std/collections/map/Map/at_unsafe`)

  ```prime
  at_unsafe([K] key) -> V
  ```

  Source: [`stdlib/std/collections/map.prime:365`](../../../stdlib/std/collections/map.prime#L365)

- **`contains`** (`/std/collections/map/Map/contains`)

  ```prime
  contains([K] key) -> bool
  ```

  Source: [`stdlib/std/collections/map.prime:347`](../../../stdlib/std/collections/map.prime#L347)

- **`count`** (`/std/collections/map/Map/count`)

  ```prime
  count() -> i32
  ```

  Source: [`stdlib/std/collections/map.prime:341`](../../../stdlib/std/collections/map.prime#L341)

- **`insert`** (`/std/collections/map/Map/insert`)

  ```prime
  insert([K, move] key, [V, move] value) -> void
  ```

  Source: [`stdlib/std/collections/map.prime:371`](../../../stdlib/std/collections/map.prime#L371)

- **`tryAt`** (`/std/collections/map/Map/tryAt`)

  ```prime
  tryAt([K] key) -> Result<V, ContainerError>
  ```

  Source: [`stdlib/std/collections/map.prime:353`](../../../stdlib/std/collections/map.prime#L353)

### `/std/collections/map/MapValue`

`struct` · `pure` · `effects(none)`

```prime
struct MapValue<K, V>
```

Associative key-value map container mapping Comparable keys K to values V.

Lifecycle: `Move`

Source: [`stdlib/std/collections/map.prime:18`](../../../stdlib/std/collections/map.prime#L18)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `mapAt` | `pure` | `effects(none)` |  |
| `mapAtUnsafe` | `pure` | `effects(none)` |  |
| `mapContains` | `pure` | `effects(none)` |  |
| `mapCount` | `pure` | `effects(none)` |  |
| `mapInsert` | `pure` | `effects(heap_alloc)` |  |
| `mapTryAt` | `pure` | `effects(none)` |  |

- **`mapAt`** (`/std/collections/map/MapValue/mapAt`)

  ```prime
  mapAt([K] key) -> V
  ```

  Source: [`stdlib/std/collections/map.prime:48`](../../../stdlib/std/collections/map.prime#L48)

- **`mapAtUnsafe`** (`/std/collections/map/MapValue/mapAtUnsafe`)

  ```prime
  mapAtUnsafe([K] key) -> V
  ```

  Source: [`stdlib/std/collections/map.prime:60`](../../../stdlib/std/collections/map.prime#L60)

- **`mapContains`** (`/std/collections/map/MapValue/mapContains`)

  ```prime
  mapContains([K] key) -> bool
  ```

  Source: [`stdlib/std/collections/map.prime:29`](../../../stdlib/std/collections/map.prime#L29)

- **`mapCount`** (`/std/collections/map/MapValue/mapCount`)

  ```prime
  mapCount() -> i32
  ```

  Source: [`stdlib/std/collections/map.prime:23`](../../../stdlib/std/collections/map.prime#L23)

- **`mapInsert`** (`/std/collections/map/MapValue/mapInsert`)

  ```prime
  mapInsert([K, move] key, [V, move] value) -> void
  ```

  Source: [`stdlib/std/collections/map.prime:68`](../../../stdlib/std/collections/map.prime#L68)

- **`mapTryAt`** (`/std/collections/map/MapValue/mapTryAt`)

  ```prime
  mapTryAt([K] key) -> Result<V, ContainerError>
  ```

  Source: [`stdlib/std/collections/map.prime:36`](../../../stdlib/std/collections/map.prime#L36)

### `/std/collections/ring_buffer/RingBuffer`

`struct` · `pure` · `effects(none)`

```prime
struct RingBuffer<T>
```

| Field | Type / Default |
| --- | --- |
| `fieldCapacity` | `[i32, mut] {0i32}` |
| `fieldHead` | `[i32, mut] {0i32}` |
| `fieldCount` | `[i32, mut] {0i32}` |
| `ownsData` | `[bool, mut] {true}` |
| `Copy` | `[unsafe, mut, effects(heap_alloc)] ([Reference<Self>] other) {` |
| `Move` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Destroy` | `[unsafe, mut, effects(heap_alloc)] () {` |

Source: [`stdlib/std/collections/ring_buffer.prime:35`](../../../stdlib/std/collections/ring_buffer.prime#L35)

### `/std/collections/slice/Read`

`struct` · `pure` · `effects(none)`

```prime
struct Read
```

Source: [`stdlib/std/collections/slice.prime:18`](../../../stdlib/std/collections/slice.prime#L18)

### `/std/collections/slice/ReadSlice`

`struct` · `pure` · `effects(none)`

```prime
struct ReadSlice<T>
```

| Field | Type / Default |
| --- | --- |
| `count` | `[return<i32>, effects(none)] () {` |
| `empty` | `[return<bool>, effects(none)] () {` |
| `at` | `[return<T>, effects(none)] ([i32] index) {` |
| `opAt` | `[return<T>, effects(none)] ([i32] index) {` |
| `first` | `[return<Maybe<T>>, effects(none)] () {` |
| `last` | `[return<Maybe<T>>, effects(none)] () {` |
| `find` | `[return<i32>, effects(none)] ([T] value) {` |
| `rfind` | `[return<i32>, effects(none)] ([T] value) {` |
| `contains` | `[return<bool>, effects(none)] ([T] value) {` |
| `occurrences` | `[return<i32>, effects(none)] ([T] value) {` |
| `equals` | `[return<bool>, effects(none)] ([ReadSlice<T>] other) {` |
| `compare` | `[return<i32>, effects(none)] ([ReadSlice<T>] other) {` |
| `startsWith` | `[return<bool>, effects(none)] ([ReadSlice<T>] prefix) {` |
| `endsWith` | `[return<bool>, effects(none)] ([ReadSlice<T>] suffix) {` |
| `findSlice` | `[return<i32>, effects(none)] ([ReadSlice<T>] needle) {` |
| `splitCount` | `[return<i32>, effects(none)] ([T] separator) {` |
| `slice` | `[unsafe, return<ReadSlice<T>>, effects(none)] ([i32] start, [i32] end) {` |
| `takeFirst` | `[return<ReadSlice<T>>, effects(none)] ([i32] n) {` |
| `dropFirst` | `[return<ReadSlice<T>>, effects(none)] ([i32] n) {` |
| `takeLast` | `[return<ReadSlice<T>>, effects(none)] ([i32] n) {` |
| `dropLast` | `[return<ReadSlice<T>>, effects(none)] ([i32] n) {` |
| `head` | `[return<ReadSlice<T>>, effects(none)] ([i32] index) {` |
| `tail` | `[return<ReadSlice<T>>, effects(none)] ([i32] index) {` |
| `splitPart` | `[return<ReadSlice<T>>, effects(none)] ([T] separator, [i32] n) {` |

Source: [`stdlib/std/collections/slice.prime:259`](../../../stdlib/std/collections/slice.prime#L259)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `dataUnsafe` | `pure` | `effects(none)` |  |

- **`dataUnsafe`** (`/std/collections/slice/ReadSlice/dataUnsafe`)

  ```prime
  dataUnsafe() -> Pointer<T>
  ```

  Source: [`stdlib/std/collections/slice.prime:266`](../../../stdlib/std/collections/slice.prime#L266)

### `/std/collections/slice/Write`

`struct` · `pure` · `effects(none)`

```prime
struct Write
```

Source: [`stdlib/std/collections/slice.prime:22`](../../../stdlib/std/collections/slice.prime#L22)

### `/std/collections/slice/WriteSlice`

`struct` · `pure` · `effects(none)`

```prime
struct WriteSlice<T>
```

| Field | Type / Default |
| --- | --- |
| `count` | `[return<i32>, effects(none)] () {` |
| `empty` | `[return<bool>, effects(none)] () {` |
| `at` | `[return<T>, effects(none)] ([i32] index) {` |
| `opAt` | `[return<T>, effects(none)] ([i32] index) {` |
| `first` | `[return<Maybe<T>>, effects(none)] () {` |
| `last` | `[return<Maybe<T>>, effects(none)] () {` |
| `find` | `[return<i32>, effects(none)] ([T] value) {` |
| `rfind` | `[return<i32>, effects(none)] ([T] value) {` |
| `contains` | `[return<bool>, effects(none)] ([T] value) {` |
| `occurrences` | `[return<i32>, effects(none)] ([T] value) {` |
| `equals` | `[return<bool>, effects(none)] ([ReadSlice<T>] other) {` |
| `compare` | `[return<i32>, effects(none)] ([ReadSlice<T>] other) {` |
| `startsWith` | `[return<bool>, effects(none)] ([ReadSlice<T>] prefix) {` |
| `endsWith` | `[return<bool>, effects(none)] ([ReadSlice<T>] suffix) {` |
| `findSlice` | `[return<i32>, effects(none)] ([ReadSlice<T>] needle) {` |
| `splitCount` | `[return<i32>, effects(none)] ([T] separator) {` |
| `slice` | `[unsafe, return<WriteSlice<T>>, effects(none)] ([i32] start, [i32] end) {` |
| `takeFirst` | `[return<WriteSlice<T>>, effects(none)] ([i32] n) {` |
| `dropFirst` | `[return<WriteSlice<T>>, effects(none)] ([i32] n) {` |
| `takeLast` | `[return<WriteSlice<T>>, effects(none)] ([i32] n) {` |
| `dropLast` | `[return<WriteSlice<T>>, effects(none)] ([i32] n) {` |
| `head` | `[return<WriteSlice<T>>, effects(none)] ([i32] index) {` |
| `tail` | `[return<WriteSlice<T>>, effects(none)] ([i32] index) {` |
| `splitPart` | `[return<WriteSlice<T>>, effects(none)] ([T] separator, [i32] n) {` |
| `set` | `[mut, effects(none)] ([i32] index, [T] value) {` |
| `opSet` | `[mut, effects(none)] ([i32] index, [T] value) {` |
| `fill` | `[mut, effects(none)] ([T] value) {` |
| `swap` | `[mut, effects(none)] ([i32] a, [i32] b) {` |
| `reverse` | `[mut, effects(none)] () {` |
| `copyFrom` | `[mut, effects(none)] ([ReadSlice<T>] other) {` |
| `sort` | `[mut, effects(none)] () {` |
| `readOnly` | `[unsafe, return<ReadSlice<T>>, effects(none)] () {` |

Source: [`stdlib/std/collections/slice.prime:419`](../../../stdlib/std/collections/slice.prime#L419)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `dataUnsafe` | `pure` | `effects(none)` |  |

- **`dataUnsafe`** (`/std/collections/slice/WriteSlice/dataUnsafe`)

  ```prime
  dataUnsafe() -> Pointer<T>
  ```

  Source: [`stdlib/std/collections/slice.prime:426`](../../../stdlib/std/collections/slice.prime#L426)

### `/std/collections/soa/SoaVector`

`struct` · `pure` · `effects(none)`

```prime
struct SoaVector<T>
```

Column-oriented container storing struct elements in separate field buffers.

Source: [`stdlib/std/collections/soa.prime:12`](../../../stdlib/std/collections/soa.prime#L12)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `count` | `pure` | `effects(none)` |  |
| `get` | `pure` | `effects(none)` |  |
| `push` | `pure` | `effects(heap_alloc)` |  |
| `ref` | `pure` | `effects(none)` |  |
| `reserve` | `pure` | `effects(heap_alloc)` |  |

- **`count`** (`/std/collections/soa/SoaVector/count`)

  ```prime
  count() -> i32
  ```

  Source: [`stdlib/std/collections/soa.prime:16`](../../../stdlib/std/collections/soa.prime#L16)

- **`get`** (`/std/collections/soa/SoaVector/get`)

  ```prime
  get([i32] index) -> T
  ```

  Source: [`stdlib/std/collections/soa.prime:23`](../../../stdlib/std/collections/soa.prime#L23)

- **`push`** (`/std/collections/soa/SoaVector/push`)

  ```prime
  push([T, move] value) -> void
  ```

  Source: [`stdlib/std/collections/soa.prime:41`](../../../stdlib/std/collections/soa.prime#L41)

- **`ref`** (`/std/collections/soa/SoaVector/ref`)

  ```prime
  ref([i32] index) -> Reference<T>
  ```

  Source: [`stdlib/std/collections/soa.prime:29`](../../../stdlib/std/collections/soa.prime#L29)

- **`reserve`** (`/std/collections/soa/SoaVector/reserve`)

  ```prime
  reserve([i32] capacity) -> void
  ```

  Source: [`stdlib/std/collections/soa.prime:35`](../../../stdlib/std/collections/soa.prime#L35)

### `/std/collections/vector/Vector`

`struct` · `pure` · `effects(none)`

```prime
struct Vector<T>
```

Growable heap-backed contiguous sequence of T with RAII ownership.

| Field | Type / Default |
| --- | --- |
| `Copy` | `[unsafe, mut, effects(heap_alloc)] ([Reference<Self>] other) {` |
| `Move` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Destroy` | `[unsafe, mut, effects(heap_alloc)] () {` |

Source: [`stdlib/std/collections/vector.prime:21`](../../../stdlib/std/collections/vector.prime#L21)

## Free Functions

### `/std/collections/containerCapacityExceeded`

`function` · `pure` · `effects(none)`

```prime
containerCapacityExceeded() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:138`](../../../stdlib/std/collections/errors.prime#L138)

### `/std/collections/containerEmpty`

`function` · `pure` · `effects(none)`

```prime
containerEmpty() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:133`](../../../stdlib/std/collections/errors.prime#L133)

### `/std/collections/containerErrorResult`

`function` · `pure` · `effects(none)`

```prime
containerErrorResult<T>([ContainerError] err) -> Result<T, ContainerError>
```

Source: [`stdlib/std/collections/errors.prime:148`](../../../stdlib/std/collections/errors.prime#L148)

### `/std/collections/containerErrorStatus`

`function` · `pure` · `effects(none)`

```prime
containerErrorStatus([/std/collections/ContainerError] err) -> Result</std/collections/ContainerError>
```

Source: [`stdlib/std/collections/errors.prime:143`](../../../stdlib/std/collections/errors.prime#L143)

### `/std/collections/containerIndexOutOfBounds`

`function` · `pure` · `effects(none)`

```prime
containerIndexOutOfBounds() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:128`](../../../stdlib/std/collections/errors.prime#L128)

### `/std/collections/containerMissingKey`

`function` · `pure` · `effects(none)`

```prime
containerMissingKey() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:123`](../../../stdlib/std/collections/errors.prime#L123)

### `/std/collections/map/at`

`function` · `pure` · `effects(none)`

```prime
at<K, V>([MapValue<K, V>] entries, [K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:297`](../../../stdlib/std/collections/map.prime#L297)

### `/std/collections/map/at_ref`

`function` · `pure` · `effects(none)`

```prime
at_ref<K, V>([Reference<MapValue<K, V>>] entries, [K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:302`](../../../stdlib/std/collections/map.prime#L302)

### `/std/collections/map/at_unsafe`

`function` · `pure` · `effects(none)`

```prime
at_unsafe<K, V>([MapValue<K, V>] entries, [K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:323`](../../../stdlib/std/collections/map.prime#L323)

### `/std/collections/map/at_unsafe_ref`

`function` · `pure` · `effects(none)`

```prime
at_unsafe_ref<K, V>([Reference<MapValue<K, V>>] entries, [K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:328`](../../../stdlib/std/collections/map.prime#L328)

### `/std/collections/map/contains`

`function` · `pure` · `effects(none)`

```prime
contains<K, V>([MapValue<K, V>] entries, [K] key) -> bool
```

Source: [`stdlib/std/collections/map.prime:229`](../../../stdlib/std/collections/map.prime#L229)

### `/std/collections/map/contains_ref`

`function` · `pure` · `effects(none)`

```prime
contains_ref<K, V>([Reference<MapValue<K, V>>] entries, [K] key) -> bool
```

Source: [`stdlib/std/collections/map.prime:234`](../../../stdlib/std/collections/map.prime#L234)

### `/std/collections/map/count`

`function` · `pure` · `effects(none)`

```prime
count<K, V>([MapValue<K, V>] entries) -> i32
```

Source: [`stdlib/std/collections/map.prime:137`](../../../stdlib/std/collections/map.prime#L137)

### `/std/collections/map/count_ref`

`function` · `pure` · `effects(none)`

```prime
count_ref<K, V>([Reference<MapValue<K, V>>] entries) -> i32
```

Source: [`stdlib/std/collections/map.prime:142`](../../../stdlib/std/collections/map.prime#L142)

### `/std/collections/map/entry`

`function` · `pure` · `effects(none)`

```prime
entry<K, V>([K, move] key, [V, move] value) -> Entry<K, V>
```

Source: [`stdlib/std/collections/map.prime:90`](../../../stdlib/std/collections/map.prime#L90)

### `/std/collections/map/insert`

`function` · `pure` · `effects(heap_alloc)`

```prime
insert<K, V>([MapValue<K, V>, mut] entries, [K, move] key, [V, move] value) -> void
```

Source: [`stdlib/std/collections/map.prime:199`](../../../stdlib/std/collections/map.prime#L199)

### `/std/collections/map/insert_ref`

`function` · `pure` · `effects(heap_alloc)`

```prime
insert_ref<K, V>([Reference<MapValue<K, V>>, mut] entries, [K, move] key, [V, move] value) -> void
```

Source: [`stdlib/std/collections/map.prime:210`](../../../stdlib/std/collections/map.prime#L210)

### `/std/collections/map/map`

`function` · `pure` · `effects(heap_alloc)`

```prime
map<K, V>([args<Entry<K, V>>] entries) -> MapValue<K, V>
```

Source: [`stdlib/std/collections/map.prime:110`](../../../stdlib/std/collections/map.prime#L110)

### `/std/collections/map/mapAt`

`function` · `pure` · `effects(none)`

```prime
mapAt<K, V>([MapValue<K, V>] entries, [K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:273`](../../../stdlib/std/collections/map.prime#L273)

### `/std/collections/map/mapAtRef`

`function` · `pure` · `effects(none)`

```prime
mapAtRef<K, V>([Reference<MapValue<K, V>>] entries, [K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:285`](../../../stdlib/std/collections/map.prime#L285)

### `/std/collections/map/mapAtUnsafe`

`function` · `pure` · `effects(none)`

```prime
mapAtUnsafe<K, V>([MapValue<K, V>] entries, [K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:307`](../../../stdlib/std/collections/map.prime#L307)

### `/std/collections/map/mapAtUnsafeRef`

`function` · `pure` · `effects(none)`

```prime
mapAtUnsafeRef<K, V>([Reference<MapValue<K, V>>] entries, [K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:315`](../../../stdlib/std/collections/map.prime#L315)

### `/std/collections/map/mapContains`

`function` · `pure` · `effects(none)`

```prime
mapContains<K, V>([MapValue<K, V>] entries, [K] key) -> bool
```

Source: [`stdlib/std/collections/map.prime:215`](../../../stdlib/std/collections/map.prime#L215)

### `/std/collections/map/mapContainsRef`

`function` · `pure` · `effects(none)`

```prime
mapContainsRef<K, V>([Reference<MapValue<K, V>>] entries, [K] key) -> bool
```

Source: [`stdlib/std/collections/map.prime:222`](../../../stdlib/std/collections/map.prime#L222)

### `/std/collections/map/mapCount`

`function` · `pure` · `effects(none)`

```prime
mapCount<K, V>([MapValue<K, V>] entries) -> i32
```

Source: [`stdlib/std/collections/map.prime:125`](../../../stdlib/std/collections/map.prime#L125)

### `/std/collections/map/mapCountRef`

`function` · `pure` · `effects(none)`

```prime
mapCountRef<K, V>([Reference<MapValue<K, V>>] entries) -> i32
```

Source: [`stdlib/std/collections/map.prime:131`](../../../stdlib/std/collections/map.prime#L131)

### `/std/collections/map/mapInsert`

`function` · `pure` · `effects(heap_alloc)`

```prime
mapInsert<K, V>([MapValue<K, V>, mut] entries, [K, move] key, [V, move] value) -> void
```

Source: [`stdlib/std/collections/map.prime:177`](../../../stdlib/std/collections/map.prime#L177)

### `/std/collections/map/mapInsertRef`

`function` · `pure` · `effects(heap_alloc)`

```prime
mapInsertRef<K, V>([Reference<MapValue<K, V>>, mut] entries, [K, move] key, [V, move] value) -> void
```

Source: [`stdlib/std/collections/map.prime:188`](../../../stdlib/std/collections/map.prime#L188)

### `/std/collections/map/mapNew`

`function` · `pure` · `effects(heap_alloc)`

```prime
mapNew<K, V>() -> MapValue<K, V>
```

Source: [`stdlib/std/collections/map.prime:95`](../../../stdlib/std/collections/map.prime#L95)

### `/std/collections/map/mapPair`

`function` · `pure` · `effects(heap_alloc)`

```prime
mapPair<K, V>([K, move] firstKey, [V, move] firstValue, [K, move] secondKey, [V, move] secondValue) -> Map<K, V>
```

Source: [`stdlib/std/collections/map.prime:385`](../../../stdlib/std/collections/map.prime#L385)

### `/std/collections/map/mapSingle`

`function` · `pure` · `effects(heap_alloc)`

```prime
mapSingle<K, V>([K, move] key, [V, move] value) -> Map<K, V>
```

Source: [`stdlib/std/collections/map.prime:378`](../../../stdlib/std/collections/map.prime#L378)

### `/std/collections/map/mapTryAt`

`function` · `pure` · `effects(none)`

```prime
mapTryAt<K, V>([MapValue<K, V>] entries, [K] key) -> Result<V, ContainerError>
```

Source: [`stdlib/std/collections/map.prime:239`](../../../stdlib/std/collections/map.prime#L239)

### `/std/collections/map/mapTryAtRef`

`function` · `pure` · `effects(none)`

```prime
mapTryAtRef<K, V>([Reference<MapValue<K, V>>] entries, [K] key) -> Result<V, ContainerError>
```

Source: [`stdlib/std/collections/map.prime:251`](../../../stdlib/std/collections/map.prime#L251)

### `/std/collections/map/tryAt`

`function` · `pure` · `effects(none)`

```prime
tryAt<K, V>([MapValue<K, V>] entries, [K] key) -> Result<V, ContainerError>
```

Source: [`stdlib/std/collections/map.prime:263`](../../../stdlib/std/collections/map.prime#L263)

### `/std/collections/map/tryAt_ref`

`function` · `pure` · `effects(none)`

```prime
tryAt_ref<K, V>([Reference<MapValue<K, V>>] entries, [K] key) -> Result<V, ContainerError>
```

Source: [`stdlib/std/collections/map.prime:268`](../../../stdlib/std/collections/map.prime#L268)

### `/std/collections/ring_buffer/at`

`function` · `pure` · `effects(none)`

```prime
at<T>([RingBuffer<T>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/ring_buffer.prime:166`](../../../stdlib/std/collections/ring_buffer.prime#L166)

### `/std/collections/ring_buffer/capacity`

`function` · `pure` · `effects(none)`

```prime
capacity<T>([RingBuffer<T>] values) -> i32
```

Source: [`stdlib/std/collections/ring_buffer.prime:135`](../../../stdlib/std/collections/ring_buffer.prime#L135)

### `/std/collections/ring_buffer/count`

`function` · `pure` · `effects(none)`

```prime
count<T>([RingBuffer<T>] values) -> i32
```

Source: [`stdlib/std/collections/ring_buffer.prime:130`](../../../stdlib/std/collections/ring_buffer.prime#L130)

### `/std/collections/ring_buffer/push`

`function` · `pure` · `effects(heap_alloc)`

```prime
push<T>([RingBuffer<T>, mut] values, [T, move] value) -> void
```

Source: [`stdlib/std/collections/ring_buffer.prime:140`](../../../stdlib/std/collections/ring_buffer.prime#L140)

### `/std/collections/ring_buffer/ring_buffer`

`function` · `pure` · `effects(heap_alloc)`

```prime
ring_buffer<T>([i32] capacity) -> RingBuffer<T>
```

Source: [`stdlib/std/collections/ring_buffer.prime:116`](../../../stdlib/std/collections/ring_buffer.prime#L116)

### `/std/collections/ring_buffer/slotUnsafe`

`function` · `pure` · `effects(none)`

```prime
slotUnsafe<T>([RingBuffer<T>] values, [i32] index) -> Pointer<uninitialized<T>>
```

Source: [`stdlib/std/collections/ring_buffer.prime:157`](../../../stdlib/std/collections/ring_buffer.prime#L157)

### `/std/collections/slice/arraySlice`

`function` · `pure` · `effects(none)`

```prime
arraySlice<T>([Reference<array<T>>] values, [i32] start, [i32] end) -> ReadSlice<T>
```

Source: [`stdlib/std/collections/slice.prime:635`](../../../stdlib/std/collections/slice.prime#L635)

### `/std/collections/slice/arraySliceMut`

`function` · `pure` · `effects(none)`

```prime
arraySliceMut<T>([Reference<array<T>>, mut] values, [i32] start, [i32] end) -> WriteSlice<T>
```

Source: [`stdlib/std/collections/slice.prime:641`](../../../stdlib/std/collections/slice.prime#L641)

### `/std/collections/slice/arrayView`

`function` · `pure` · `effects(none)`

```prime
arrayView<T>([Reference<array<T>>] values) -> ReadSlice<T>
```

Source: [`stdlib/std/collections/slice.prime:630`](../../../stdlib/std/collections/slice.prime#L630)

### `/std/collections/slice/readSliceMake`

`function` · `pure` · `effects(none)`

```prime
readSliceMake<T>([Pointer<T>] data, [i32] count) -> ReadSlice<T>
```

Source: [`stdlib/std/collections/slice.prime:52`](../../../stdlib/std/collections/slice.prime#L52)

### `/std/collections/slice/writeSliceMake`

`function` · `pure` · `effects(none)`

```prime
writeSliceMake<T>([Pointer<T>] data, [i32] count) -> WriteSlice<T>
```

Source: [`stdlib/std/collections/slice.prime:57`](../../../stdlib/std/collections/slice.prime#L57)

### `/std/collections/soa/count`

`function` · `pure` · `effects(none)`

```prime
count<T>([SoaVector<T>] values) -> i32
```

Source: [`stdlib/std/collections/soa.prime:206`](../../../stdlib/std/collections/soa.prime#L206)

### `/std/collections/soa/count_ref`

`function` · `pure` · `effects(none)`

```prime
count_ref<T>([Reference<SoaVector<T>>] values) -> i32
```

Source: [`stdlib/std/collections/soa.prime:211`](../../../stdlib/std/collections/soa.prime#L211)

### `/std/collections/soa/field_view`

`function` · `pure` · `effects(none)`

```prime
field_view<Struct, Field>([SoaVector<Struct>] values, [i32] fieldIndex) -> SoaFieldView<Field>
```

Source: [`stdlib/std/collections/soa.prime:236`](../../../stdlib/std/collections/soa.prime#L236)

### `/std/collections/soa/from_aos`

`function` · `pure` · `effects(heap_alloc)`

```prime
from_aos<T>([vector<T>] values) -> SoaVector<T>
```

Source: [`stdlib/std/collections/soa.prime:201`](../../../stdlib/std/collections/soa.prime#L201)

### `/std/collections/soa/get`

`function` · `pure` · `effects(none)`

```prime
get<T>([SoaVector<T>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/soa.prime:216`](../../../stdlib/std/collections/soa.prime#L216)

### `/std/collections/soa/get_ref`

`function` · `pure` · `effects(none)`

```prime
get_ref<T>([Reference<SoaVector<T>>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/soa.prime:221`](../../../stdlib/std/collections/soa.prime#L221)

### `/std/collections/soa/push`

`function` · `pure` · `effects(heap_alloc)`

```prime
push<T>([SoaVector<T>, mut] values, [T, move] value) -> void
```

Source: [`stdlib/std/collections/soa.prime:247`](../../../stdlib/std/collections/soa.prime#L247)

### `/std/collections/soa/ref`

`function` · `pure` · `effects(none)`

```prime
ref<T>([SoaVector<T>] values, [i32] index) -> Reference<T>
```

Source: [`stdlib/std/collections/soa.prime:226`](../../../stdlib/std/collections/soa.prime#L226)

### `/std/collections/soa/ref_ref`

`function` · `pure` · `effects(none)`

```prime
ref_ref<T>([Reference<SoaVector<T>>] values, [i32] index) -> Reference<T>
```

Source: [`stdlib/std/collections/soa.prime:231`](../../../stdlib/std/collections/soa.prime#L231)

### `/std/collections/soa/reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
reserve<T>([SoaVector<T>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa.prime:242`](../../../stdlib/std/collections/soa.prime#L242)

### `/std/collections/soa/single`

`function` · `pure` · `effects(heap_alloc)`

```prime
single<T>([T, move] value) -> SoaVector<T>
```

Source: [`stdlib/std/collections/soa.prime:196`](../../../stdlib/std/collections/soa.prime#L196)

### `/std/collections/soa/soa`

`function` · `pure` · `effects(heap_alloc)`

```prime
soa<T>([args<T>] values) -> SoaVector<T>
```

Source: [`stdlib/std/collections/soa.prime:186`](../../../stdlib/std/collections/soa.prime#L186)

### `/std/collections/soa/soaVectorCount`

`function` · `pure` · `effects(none)`

```prime
soaVectorCount<T>([SoaVector<T>] values) -> i32
```

Source: [`stdlib/std/collections/soa.prime:83`](../../../stdlib/std/collections/soa.prime#L83)

### `/std/collections/soa/soaVectorCountRef`

`function` · `pure` · `effects(none)`

```prime
soaVectorCountRef<T>([Reference<SoaVector<T>>] values) -> i32
```

Source: [`stdlib/std/collections/soa.prime:90`](../../../stdlib/std/collections/soa.prime#L90)

### `/std/collections/soa/soaVectorFieldView`

`function` · `pure` · `effects(none)`

```prime
soaVectorFieldView<Struct, Field>([SoaVector<Struct>] values, [i32] fieldIndex) -> SoaFieldView<Field>
```

Source: [`stdlib/std/collections/soa.prime:125`](../../../stdlib/std/collections/soa.prime#L125)

### `/std/collections/soa/soaVectorFromAos`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaVectorFromAos<T>([vector<T>] values) -> SoaVector<T>
```

Convert a vector<T> (AoS) into a column-oriented SoaVector<T>.

Source: [`stdlib/std/collections/soa.prime:69`](../../../stdlib/std/collections/soa.prime#L69)

### `/std/collections/soa/soaVectorGet`

`function` · `pure` · `effects(none)`

```prime
soaVectorGet<T>([SoaVector<T>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/soa.prime:97`](../../../stdlib/std/collections/soa.prime#L97)

### `/std/collections/soa/soaVectorGetRef`

`function` · `pure` · `effects(none)`

```prime
soaVectorGetRef<T>([Reference<SoaVector<T>>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/soa.prime:104`](../../../stdlib/std/collections/soa.prime#L104)

### `/std/collections/soa/soaVectorNew`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaVectorNew<T>() -> SoaVector<T>
```

Create an empty SoaVector<T>.

Source: [`stdlib/std/collections/soa.prime:54`](../../../stdlib/std/collections/soa.prime#L54)

### `/std/collections/soa/soaVectorPush`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaVectorPush<T>([SoaVector<T>, mut] values, [T, move] value) -> void
```

Source: [`stdlib/std/collections/soa.prime:139`](../../../stdlib/std/collections/soa.prime#L139)

### `/std/collections/soa/soaVectorRef`

`function` · `pure` · `effects(none)`

```prime
soaVectorRef<T>([SoaVector<T>] values, [i32] index) -> Reference<T>
```

Source: [`stdlib/std/collections/soa.prime:111`](../../../stdlib/std/collections/soa.prime#L111)

### `/std/collections/soa/soaVectorRefRef`

`function` · `pure` · `effects(none)`

```prime
soaVectorRefRef<T>([Reference<SoaVector<T>>] values, [i32] index) -> Reference<T>
```

Source: [`stdlib/std/collections/soa.prime:118`](../../../stdlib/std/collections/soa.prime#L118)

### `/std/collections/soa/soaVectorReserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaVectorReserve<T>([SoaVector<T>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa.prime:132`](../../../stdlib/std/collections/soa.prime#L132)

### `/std/collections/soa/soaVectorSingle`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaVectorSingle<T>([T, move] value) -> SoaVector<T>
```

Source: [`stdlib/std/collections/soa.prime:60`](../../../stdlib/std/collections/soa.prime#L60)

### `/std/collections/soa/soaVectorToAos`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaVectorToAos<T>([SoaVector<T>] values) -> vector<T>
```

Source: [`stdlib/std/collections/soa.prime:160`](../../../stdlib/std/collections/soa.prime#L160)

### `/std/collections/soa/soaVectorToAosRef`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaVectorToAosRef<T>([Reference<SoaVector<T>>] values) -> vector<T>
```

Source: [`stdlib/std/collections/soa.prime:171`](../../../stdlib/std/collections/soa.prime#L171)

### `/std/collections/soa/to_aos`

`function` · `pure` · `effects(heap_alloc)`

```prime
to_aos<T>([SoaVector<T>] values) -> vector<T>
```

Source: [`stdlib/std/collections/soa.prime:252`](../../../stdlib/std/collections/soa.prime#L252)

### `/std/collections/soa/to_aos_ref`

`function` · `pure` · `effects(heap_alloc)`

```prime
to_aos_ref<T>([Reference<SoaVector<T>>] values) -> vector<T>
```

Source: [`stdlib/std/collections/soa.prime:257`](../../../stdlib/std/collections/soa.prime#L257)

### `/std/collections/vector/at`

`function` · `pure` · `effects(none)`

```prime
at<T>([/std/collections/vector/Vector<T>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/vector.prime:461`](../../../stdlib/std/collections/vector.prime#L461)

### `/std/collections/vector/at_unsafe`

`function` · `pure` · `effects(none)`

```prime
at_unsafe<T>([/std/collections/vector/Vector<T>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/vector.prime:466`](../../../stdlib/std/collections/vector.prime#L466)

### `/std/collections/vector/capacity`

`function` · `pure` · `effects(none)`

```prime
capacity<T>([/std/collections/vector/Vector<T>] values) -> i32
```

Source: [`stdlib/std/collections/vector.prime:425`](../../../stdlib/std/collections/vector.prime#L425)

### `/std/collections/vector/clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
clear<T>([/std/collections/vector/Vector<T>, mut] values) -> void
```

Source: [`stdlib/std/collections/vector.prime:445`](../../../stdlib/std/collections/vector.prime#L445)

### `/std/collections/vector/count`

`function` · `pure` · `effects(none)`

```prime
count<T>([/std/collections/vector/Vector<T>] values) -> i32
```

Source: [`stdlib/std/collections/vector.prime:420`](../../../stdlib/std/collections/vector.prime#L420)

### `/std/collections/vector/pop`

`function` · `pure` · `effects(heap_alloc)`

```prime
pop<T>([/std/collections/vector/Vector<T>, mut] values) -> void
```

Source: [`stdlib/std/collections/vector.prime:435`](../../../stdlib/std/collections/vector.prime#L435)

### `/std/collections/vector/push`

`function` · `pure` · `effects(heap_alloc)`

```prime
push<T>([/std/collections/vector/Vector<T>, mut] values, [T, move] value) -> void
```

Source: [`stdlib/std/collections/vector.prime:430`](../../../stdlib/std/collections/vector.prime#L430)

### `/std/collections/vector/remove_at`

`function` · `pure` · `effects(heap_alloc)`

```prime
remove_at<T>([/std/collections/vector/Vector<T>, mut] values, [i32] index) -> void
```

Source: [`stdlib/std/collections/vector.prime:450`](../../../stdlib/std/collections/vector.prime#L450)

### `/std/collections/vector/remove_swap`

`function` · `pure` · `effects(heap_alloc)`

```prime
remove_swap<T>([/std/collections/vector/Vector<T>, mut] values, [i32] index) -> void
```

Source: [`stdlib/std/collections/vector.prime:455`](../../../stdlib/std/collections/vector.prime#L455)

### `/std/collections/vector/reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
reserve<T>([/std/collections/vector/Vector<T>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/vector.prime:440`](../../../stdlib/std/collections/vector.prime#L440)

### `/std/collections/vector/slice`

`function` · `pure` · `effects(none)`

```prime
slice<T>([/std/collections/vector/Vector<T>] values, [i32] start, [i32] end) -> Slice<T, Read>
```

Source: [`stdlib/std/collections/vector.prime:476`](../../../stdlib/std/collections/vector.prime#L476)

### `/std/collections/vector/sliceMut`

`function` · `pure` · `effects(none)`

```prime
sliceMut<T>([/std/collections/vector/Vector<T>, mut] values, [i32] start, [i32] end) -> Slice<T, Write>
```

Source: [`stdlib/std/collections/vector.prime:481`](../../../stdlib/std/collections/vector.prime#L481)

### `/std/collections/vector/vector`

`function` · `pure` · `effects(heap_alloc)`

```prime
vector<T>([args<T>] values) -> Vector<T>
```

Source: [`stdlib/std/collections/vector.prime:212`](../../../stdlib/std/collections/vector.prime#L212)

### `/std/collections/vector/vectorAt`

`function` · `pure` · `effects(none)`

```prime
vectorAt<T>([Vector<T>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/vector.prime:357`](../../../stdlib/std/collections/vector.prime#L357)

### `/std/collections/vector/vectorAtRef`

`function` · `pure` · `effects(none)`

```prime
vectorAtRef<T>([Reference<Vector<T>>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/vector.prime:368`](../../../stdlib/std/collections/vector.prime#L368)

### `/std/collections/vector/vectorAtUnsafe`

`function` · `pure` · `effects(none)`

```prime
vectorAtUnsafe<T>([Vector<T>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/vector.prime:363`](../../../stdlib/std/collections/vector.prime#L363)

### `/std/collections/vector/vectorAtUnsafeRef`

`function` · `pure` · `effects(none)`

```prime
vectorAtUnsafeRef<T>([Reference<Vector<T>>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/vector.prime:406`](../../../stdlib/std/collections/vector.prime#L406)

### `/std/collections/vector/vectorBorrowSlot`

`function` · `pure` · `effects(none)`

```prime
vectorBorrowSlot<T>([Vector<T>] values, [i32] index) -> Reference<T>
```

Source: [`stdlib/std/collections/vector.prime:132`](../../../stdlib/std/collections/vector.prime#L132)

### `/std/collections/vector/vectorCapacity`

`function` · `pure` · `effects(none)`

```prime
vectorCapacity<T>([Vector<T>] values) -> i32
```

Source: [`stdlib/std/collections/vector.prime:235`](../../../stdlib/std/collections/vector.prime#L235)

### `/std/collections/vector/vectorCapacityRef`

`function` · `pure` · `effects(none)`

```prime
vectorCapacityRef<T>([Reference<Vector<T>>] values) -> i32
```

Source: [`stdlib/std/collections/vector.prime:241`](../../../stdlib/std/collections/vector.prime#L241)

### `/std/collections/vector/vectorClear`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorClear<T>([Vector<T>, mut] values) -> void
```

Source: [`stdlib/std/collections/vector.prime:285`](../../../stdlib/std/collections/vector.prime#L285)

### `/std/collections/vector/vectorClearRef`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorClearRef<T>([Reference<Vector<T>>, mut] values) -> void
```

Source: [`stdlib/std/collections/vector.prime:334`](../../../stdlib/std/collections/vector.prime#L334)

### `/std/collections/vector/vectorCount`

`function` · `pure` · `effects(none)`

```prime
vectorCount<T>([Vector<T>] values) -> i32
```

Source: [`stdlib/std/collections/vector.prime:222`](../../../stdlib/std/collections/vector.prime#L222)

### `/std/collections/vector/vectorCountRef`

`function` · `pure` · `effects(none)`

```prime
vectorCountRef<T>([Reference<Vector<T>>] values) -> i32
```

Source: [`stdlib/std/collections/vector.prime:228`](../../../stdlib/std/collections/vector.prime#L228)

### `/std/collections/vector/vectorDropRange`

`function` · `pure` · `effects(none)`

```prime
vectorDropRange<T>([Vector<T>, mut] values, [i32] limit) -> void
```

Source: [`stdlib/std/collections/vector.prime:138`](../../../stdlib/std/collections/vector.prime#L138)

### `/std/collections/vector/vectorDropSlot`

`function` · `pure` · `effects(none)`

```prime
vectorDropSlot<T>([Vector<T>, mut] values, [i32] index) -> void
```

Source: [`stdlib/std/collections/vector.prime:120`](../../../stdlib/std/collections/vector.prime#L120)

### `/std/collections/vector/vectorElementRef`

`function` · `pure` · `effects(none)`

```prime
vectorElementRef<T>([Vector<T>] values, [i32] index) -> Reference<T>
```

Source: [`stdlib/std/collections/vector.prime:351`](../../../stdlib/std/collections/vector.prime#L351)

### `/std/collections/vector/vectorFreeStorage`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorFreeStorage<T>([Pointer<uninitialized<T>>] ptr) -> void
```

Source: [`stdlib/std/collections/vector.prime:16`](../../../stdlib/std/collections/vector.prime#L16)

### `/std/collections/vector/vectorInitSlot`

`function` · `pure` · `effects(none)`

```prime
vectorInitSlot<T>([Vector<T>, mut] values, [i32] index, [T, move] value) -> void
```

Source: [`stdlib/std/collections/vector.prime:114`](../../../stdlib/std/collections/vector.prime#L114)

### `/std/collections/vector/vectorMovePrefixToBuffer`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorMovePrefixToBuffer<T>([Pointer<uninitialized<T>>, mut] dst, [Vector<T>, mut] values, [i32] limit) -> void
```

Source: [`stdlib/std/collections/vector.prime:149`](../../../stdlib/std/collections/vector.prime#L149)

### `/std/collections/vector/vectorPop`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorPop<T>([Vector<T>, mut] values) -> void
```

Source: [`stdlib/std/collections/vector.prime:273`](../../../stdlib/std/collections/vector.prime#L273)

### `/std/collections/vector/vectorPopRef`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorPopRef<T>([Reference<Vector<T>>, mut] values) -> void
```

Source: [`stdlib/std/collections/vector.prime:329`](../../../stdlib/std/collections/vector.prime#L329)

### `/std/collections/vector/vectorPush`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorPush<T>([Vector<T>, mut] values, [T, move] value) -> void
```

Source: [`stdlib/std/collections/vector.prime:253`](../../../stdlib/std/collections/vector.prime#L253)

### `/std/collections/vector/vectorPushRef`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorPushRef<T>([Reference<Vector<T>>, mut] values, [T, move] value) -> void
```

Source: [`stdlib/std/collections/vector.prime:324`](../../../stdlib/std/collections/vector.prime#L324)

### `/std/collections/vector/vectorRemoveAt`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorRemoveAt<T>([Vector<T>, mut] values, [i32] index) -> void
```

Source: [`stdlib/std/collections/vector.prime:292`](../../../stdlib/std/collections/vector.prime#L292)

### `/std/collections/vector/vectorRemoveAtRef`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorRemoveAtRef<T>([Reference<Vector<T>>, mut] values, [i32] index) -> void
```

Source: [`stdlib/std/collections/vector.prime:339`](../../../stdlib/std/collections/vector.prime#L339)

### `/std/collections/vector/vectorRemoveSwap`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorRemoveSwap<T>([Vector<T>, mut] values, [i32] index) -> void
```

Source: [`stdlib/std/collections/vector.prime:303`](../../../stdlib/std/collections/vector.prime#L303)

### `/std/collections/vector/vectorRemoveSwapRef`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorRemoveSwapRef<T>([Reference<Vector<T>>, mut] values, [i32] index) -> void
```

Source: [`stdlib/std/collections/vector.prime:344`](../../../stdlib/std/collections/vector.prime#L344)

### `/std/collections/vector/vectorReserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorReserve<T>([Vector<T>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/vector.prime:248`](../../../stdlib/std/collections/vector.prime#L248)

### `/std/collections/vector/vectorReserveRef`

`function` · `pure` · `effects(heap_alloc)`

```prime
vectorReserveRef<T>([Reference<Vector<T>>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/vector.prime:319`](../../../stdlib/std/collections/vector.prime#L319)

### `/std/collections/vector/vectorSlice`

`function` · `pure` · `effects(none)`

```prime
vectorSlice<T>([Vector<T>] values, [i32] start, [i32] end) -> Slice<T, Read>
```

Source: [`stdlib/std/collections/vector.prime:388`](../../../stdlib/std/collections/vector.prime#L388)

### `/std/collections/vector/vectorSliceMut`

`function` · `pure` · `effects(none)`

```prime
vectorSliceMut<T>([Vector<T>, mut] values, [i32] start, [i32] end) -> Slice<T, Write>
```

Source: [`stdlib/std/collections/vector.prime:397`](../../../stdlib/std/collections/vector.prime#L397)

### `/std/collections/vector/vectorSlotUnsafe`

`function` · `pure` · `effects(none)`

```prime
vectorSlotUnsafe<T>([Vector<T>] values, [i32] index) -> Pointer<uninitialized<T>>
```

Source: [`stdlib/std/collections/vector.prime:99`](../../../stdlib/std/collections/vector.prime#L99)

### `/std/collections/vector/vectorTakeSlot`

`function` · `pure` · `effects(none)`

```prime
vectorTakeSlot<T>([Vector<T>, mut] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/vector.prime:126`](../../../stdlib/std/collections/vector.prime#L126)

### `/std/collections/vector/vectorView`

`function` · `pure` · `effects(none)`

```prime
vectorView<T>([Vector<T>] values) -> Slice<T, Read>
```

Source: [`stdlib/std/collections/vector.prime:382`](../../../stdlib/std/collections/vector.prime#L382)

### `/std/collections/vector/view`

`function` · `pure` · `effects(none)`

```prime
view<T>([/std/collections/vector/Vector<T>] values) -> Slice<T, Read>
```

Source: [`stdlib/std/collections/vector.prime:471`](../../../stdlib/std/collections/vector.prime#L471)
