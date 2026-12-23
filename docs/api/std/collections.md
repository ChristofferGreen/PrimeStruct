# `/std/collections`

[← API Reference Index](../README.md)

**480** public symbols (480 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/ContainerError/capacityExceeded` | `method` | `pure` | `effects(none)` |  |
| `/ContainerError/capacity_exceeded` | `method` | `pure` | `effects(none)` |  |
| `/ContainerError/empty` | `method` | `pure` | `effects(none)` |  |
| `/ContainerError/indexOutOfBounds` | `method` | `pure` | `effects(none)` |  |
| `/ContainerError/index_out_of_bounds` | `method` | `pure` | `effects(none)` |  |
| `/ContainerError/missingKey` | `method` | `pure` | `effects(none)` |  |
| `/ContainerError/missing_key` | `method` | `pure` | `effects(none)` |  |
| `/ContainerError/result` | `method` | `pure` | `effects(none)` |  |
| `/ContainerError/status` | `method` | `pure` | `effects(none)` |  |
| `/ContainerError/why` | `method` | `pure` | `effects(none)` |  |
| `/bool/equal` | `function` | `pure` | `effects(none)` |  |
| `/f32/equal` | `function` | `pure` | `effects(none)` |  |
| `/f64/equal` | `function` | `pure` | `effects(none)` |  |
| `/i32/equal` | `function` | `pure` | `effects(none)` |  |
| `/i64/equal` | `function` | `pure` | `effects(none)` |  |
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
| `/std/collections/buffer_checked/bufferAlloc` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/buffer_checked/bufferFree` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/buffer_checked/bufferFreeUninitialized` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/buffer_checked/bufferGrow` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/buffer_checked/bufferOffsetBytesChecked` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_checked/bufferOffsetChecked` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_checked/bufferReadChecked` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_checked/bufferReinterpret` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_checked/bufferReinterpretBytes` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_checked/bufferReinterpretFromBytes` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_checked/bufferWriteChecked` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_unchecked/bufferAlloc` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/buffer_unchecked/bufferFree` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/buffer_unchecked/bufferGrow` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/buffer_unchecked/bufferOffsetBytesUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_unchecked/bufferOffsetUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_unchecked/bufferReadUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_unchecked/bufferReinterpret` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_unchecked/bufferReinterpretBytes` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_unchecked/bufferReinterpretFromBytes` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/buffer_unchecked/bufferWriteUnsafe` | `function` | `pure` | `effects(none)` |  |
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
| `/std/collections/map/MapValue/Move` | `method` | `pure` | `effects(heap_alloc)` |  |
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
| `/std/collections/soa_storage/SoaColumn` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns10` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns11` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns12` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns13` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns14` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns15` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns16` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns2` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns3` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns4` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns5` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns6` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns7` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns8` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaColumns9` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/SoaFieldView` | `struct` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaArbitraryWidthPending` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnBorrowSlot` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnBorrowedView` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnCapacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnClear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumnCount` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnDropRange` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnDropSlot` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnFieldSlotUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnFieldViewUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnInitSlot` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnMovePrefixToBuffer` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumnNew` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumnPush` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumnRead` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnReserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumnSlotUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnTakeSlot` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumnWrite` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns10Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns10Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns10ReadEighth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10ReadNinth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10ReadSeventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10ReadTenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns10Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns10Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns11Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns11Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns11ReadEighth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11ReadEleventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11ReadNinth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11ReadSeventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11ReadTenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns11Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns11Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns12Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns12Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns12ReadEighth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadEleventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadNinth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadSeventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadTenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12ReadTwelfth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns12Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns12Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns13Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns13Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns13ReadEighth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadEleventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadNinth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadSeventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadTenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadThirteenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13ReadTwelfth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns13Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns13Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns14Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns14Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns14ReadEighth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadEleventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadFourteenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadNinth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadSeventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadTenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadThirteenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14ReadTwelfth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns14Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns14Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns15Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns15Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns15ReadEighth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadEleventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadFifteenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadFourteenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadNinth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadSeventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadTenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadThirteenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15ReadTwelfth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns15Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns15Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns16Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns16Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns16ReadEighth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadEleventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadFifteenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadFourteenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadNinth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadSeventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadSixteenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadTenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadThirteenth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16ReadTwelfth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns16Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns16Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns2Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns2Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns2Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns2New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns2Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns2ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns2ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns2Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns2Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns3Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns3Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns3Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns3New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns3Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns3ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns3ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns3ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns3Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns3Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns4Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns4Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns4Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns4New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns4Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns4ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns4ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns4ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns4ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns4Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns4Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns5Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns5Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns5Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns5New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns5Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns5ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns5ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns5ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns5ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns5ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns5Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns5Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns6Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns6Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns6Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns6New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns6Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns6ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns6ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns6ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns6ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns6ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns6ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns6Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns6Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns7Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns7Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns7Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns7New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns7Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns7ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns7ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns7ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns7ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns7ReadSeventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns7ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns7ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns7Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns7Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns8Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns8Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns8ReadEighth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8ReadSeventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns8Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns8Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9Capacity` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9Clear` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns9Count` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9New` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns9Push` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns9ReadEighth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9ReadFifth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9ReadFirst` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9ReadFourth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9ReadNinth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9ReadSecond` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9ReadSeventh` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9ReadSixth` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9ReadThird` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaColumns9Reserve` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/collections/soa_storage/soaColumns9Write` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaFieldViewRead` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaFieldViewRef` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaFieldViewSlotUnsafe` | `function` | `pure` | `effects(none)` |  |
| `/std/collections/soa_storage/soaSupportedFieldCount` | `function` | `pure` | `effects(none)` |  |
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
| `/string/equal` | `function` | `pure` | `effects(none)` |  |
| `/u64/equal` | `function` | `pure` | `effects(none)` |  |

## Structs

### `/std/collections/ContainerError`

`struct` · `pure` · `effects(none)`

```prime
struct ContainerError
```

Error code payload returned by fallible container operations.

Source: [`stdlib/std/collections/errors.prime:54`](../../../stdlib/std/collections/errors.prime#L54)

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

### `/std/collections/map/MapValue`

`struct` · `pure` · `effects(none)`

```prime
struct MapValue<K, V>
```

Associative key-value map container mapping Comparable keys K to values V.

Source: [`stdlib/std/collections/map.prime:18`](../../../stdlib/std/collections/map.prime#L18)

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

### `/std/collections/soa/SoaVector`

`struct` · `pure` · `effects(none)`

```prime
struct SoaVector<T>
```

Column-oriented container storing struct elements in separate field buffers.

Source: [`stdlib/std/collections/soa.prime:12`](../../../stdlib/std/collections/soa.prime#L12)

### `/std/collections/soa_storage/SoaColumn`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumn<T>
```

| Field | Type / Default |
| --- | --- |
| `Copy` | `[unsafe, mut, effects(heap_alloc)] ([Reference<Self>] other) {` |
| `Move` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Destroy` | `[unsafe, mut, effects(heap_alloc)] () {` |

Source: [`stdlib/std/collections/soa_storage.prime:9`](../../../stdlib/std/collections/soa_storage.prime#L9)

### `/std/collections/soa_storage/SoaColumns10`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>
```

Source: [`stdlib/std/collections/soa_storage.prime:197`](../../../stdlib/std/collections/soa_storage.prime#L197)

### `/std/collections/soa_storage/SoaColumns11`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>
```

Source: [`stdlib/std/collections/soa_storage.prime:212`](../../../stdlib/std/collections/soa_storage.prime#L212)

### `/std/collections/soa_storage/SoaColumns12`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>
```

Source: [`stdlib/std/collections/soa_storage.prime:228`](../../../stdlib/std/collections/soa_storage.prime#L228)

### `/std/collections/soa_storage/SoaColumns13`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>
```

Source: [`stdlib/std/collections/soa_storage.prime:245`](../../../stdlib/std/collections/soa_storage.prime#L245)

### `/std/collections/soa_storage/SoaColumns14`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>
```

Source: [`stdlib/std/collections/soa_storage.prime:263`](../../../stdlib/std/collections/soa_storage.prime#L263)

### `/std/collections/soa_storage/SoaColumns15`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>
```

Source: [`stdlib/std/collections/soa_storage.prime:282`](../../../stdlib/std/collections/soa_storage.prime#L282)

### `/std/collections/soa_storage/SoaColumns16`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>
```

Source: [`stdlib/std/collections/soa_storage.prime:302`](../../../stdlib/std/collections/soa_storage.prime#L302)

### `/std/collections/soa_storage/SoaColumns2`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns2<T0, T1>
```

Source: [`stdlib/std/collections/soa_storage.prime:113`](../../../stdlib/std/collections/soa_storage.prime#L113)

### `/std/collections/soa_storage/SoaColumns3`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns3<T0, T1, T2>
```

Source: [`stdlib/std/collections/soa_storage.prime:120`](../../../stdlib/std/collections/soa_storage.prime#L120)

### `/std/collections/soa_storage/SoaColumns4`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns4<T0, T1, T2, T3>
```

Source: [`stdlib/std/collections/soa_storage.prime:128`](../../../stdlib/std/collections/soa_storage.prime#L128)

### `/std/collections/soa_storage/SoaColumns5`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns5<T0, T1, T2, T3, T4>
```

Source: [`stdlib/std/collections/soa_storage.prime:137`](../../../stdlib/std/collections/soa_storage.prime#L137)

### `/std/collections/soa_storage/SoaColumns6`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns6<T0, T1, T2, T3, T4, T5>
```

Source: [`stdlib/std/collections/soa_storage.prime:147`](../../../stdlib/std/collections/soa_storage.prime#L147)

### `/std/collections/soa_storage/SoaColumns7`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns7<T0, T1, T2, T3, T4, T5, T6>
```

Source: [`stdlib/std/collections/soa_storage.prime:158`](../../../stdlib/std/collections/soa_storage.prime#L158)

### `/std/collections/soa_storage/SoaColumns8`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>
```

Source: [`stdlib/std/collections/soa_storage.prime:170`](../../../stdlib/std/collections/soa_storage.prime#L170)

### `/std/collections/soa_storage/SoaColumns9`

`struct` · `pure` · `effects(none)`

```prime
struct SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>
```

Source: [`stdlib/std/collections/soa_storage.prime:183`](../../../stdlib/std/collections/soa_storage.prime#L183)

### `/std/collections/soa_storage/SoaFieldView`

`struct` · `pure` · `effects(none)`

```prime
struct SoaFieldView<T>
```

Source: [`stdlib/std/collections/soa_storage.prime:81`](../../../stdlib/std/collections/soa_storage.prime#L81)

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

## Functions & Methods

### `/ContainerError/capacityExceeded`

`method` · `pure` · `effects(none)`

```prime
capacityExceeded() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:37`](../../../stdlib/std/collections/errors.prime#L37)

### `/ContainerError/capacity_exceeded`

`method` · `pure` · `effects(none)`

```prime
capacity_exceeded() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:42`](../../../stdlib/std/collections/errors.prime#L42)

### `/ContainerError/empty`

`method` · `pure` · `effects(none)`

```prime
empty() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:32`](../../../stdlib/std/collections/errors.prime#L32)

### `/ContainerError/indexOutOfBounds`

`method` · `pure` · `effects(none)`

```prime
indexOutOfBounds() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:22`](../../../stdlib/std/collections/errors.prime#L22)

### `/ContainerError/index_out_of_bounds`

`method` · `pure` · `effects(none)`

```prime
index_out_of_bounds() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:27`](../../../stdlib/std/collections/errors.prime#L27)

### `/ContainerError/missingKey`

`method` · `pure` · `effects(none)`

```prime
missingKey() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:12`](../../../stdlib/std/collections/errors.prime#L12)

### `/ContainerError/missing_key`

`method` · `pure` · `effects(none)`

```prime
missing_key() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:17`](../../../stdlib/std/collections/errors.prime#L17)

### `/ContainerError/result`

`method` · `pure` · `effects(none)`

```prime
result<T>([/std/collections/ContainerError] err) -> Result<T, /std/collections/ContainerError>
```

Source: [`stdlib/std/collections/errors.prime:47`](../../../stdlib/std/collections/errors.prime#L47)

### `/ContainerError/status`

`method` · `pure` · `effects(none)`

```prime
status([/std/collections/ContainerError] err) -> Result</std/collections/ContainerError>
```

Source: [`stdlib/std/collections/errors.prime:7`](../../../stdlib/std/collections/errors.prime#L7)

### `/ContainerError/why`

`method` · `pure` · `effects(none)`

```prime
why([/std/collections/ContainerError] err) -> string
```

Source: [`stdlib/std/collections/errors.prime:2`](../../../stdlib/std/collections/errors.prime#L2)

### `/bool/equal`

`function` · `pure` · `effects(none)`

```prime
equal([bool] self, [bool] other) -> bool
```

Source: [`stdlib/std/collections/equality.prime:29`](../../../stdlib/std/collections/equality.prime#L29)

### `/f32/equal`

`function` · `pure` · `effects(none)`

```prime
equal([f32] self, [f32] other) -> bool
```

Source: [`stdlib/std/collections/equality.prime:19`](../../../stdlib/std/collections/equality.prime#L19)

### `/f64/equal`

`function` · `pure` · `effects(none)`

```prime
equal([f64] self, [f64] other) -> bool
```

Source: [`stdlib/std/collections/equality.prime:24`](../../../stdlib/std/collections/equality.prime#L24)

### `/i32/equal`

`function` · `pure` · `effects(none)`

```prime
equal([i32] self, [i32] other) -> bool
```

Source: [`stdlib/std/collections/equality.prime:4`](../../../stdlib/std/collections/equality.prime#L4)

### `/i64/equal`

`function` · `pure` · `effects(none)`

```prime
equal([i64] self, [i64] other) -> bool
```

Source: [`stdlib/std/collections/equality.prime:9`](../../../stdlib/std/collections/equality.prime#L9)

### `/std/collections/ContainerError/capacityExceeded`

`method` · `pure` · `effects(none)`

```prime
capacityExceeded() -> /std/collections/ContainerError
```

Construct a ContainerError indicating container capacity was exceeded.

Source: [`stdlib/std/collections/errors.prime:107`](../../../stdlib/std/collections/errors.prime#L107)

### `/std/collections/ContainerError/capacity_exceeded`

`method` · `pure` · `effects(none)`

```prime
capacity_exceeded() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:112`](../../../stdlib/std/collections/errors.prime#L112)

### `/std/collections/ContainerError/empty`

`method` · `pure` · `effects(none)`

```prime
empty() -> /std/collections/ContainerError
```

Construct a ContainerError indicating a container was empty.

Source: [`stdlib/std/collections/errors.prime:102`](../../../stdlib/std/collections/errors.prime#L102)

### `/std/collections/ContainerError/indexOutOfBounds`

`method` · `pure` · `effects(none)`

```prime
indexOutOfBounds() -> /std/collections/ContainerError
```

Construct a ContainerError indicating an index was outside valid bounds.

Source: [`stdlib/std/collections/errors.prime:92`](../../../stdlib/std/collections/errors.prime#L92)

### `/std/collections/ContainerError/index_out_of_bounds`

`method` · `pure` · `effects(none)`

```prime
index_out_of_bounds() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:97`](../../../stdlib/std/collections/errors.prime#L97)

### `/std/collections/ContainerError/missingKey`

`method` · `pure` · `effects(none)`

```prime
missingKey() -> /std/collections/ContainerError
```

Construct a ContainerError indicating a requested map key was not found.

Source: [`stdlib/std/collections/errors.prime:82`](../../../stdlib/std/collections/errors.prime#L82)

### `/std/collections/ContainerError/missing_key`

`method` · `pure` · `effects(none)`

```prime
missing_key() -> /std/collections/ContainerError
```

Source: [`stdlib/std/collections/errors.prime:87`](../../../stdlib/std/collections/errors.prime#L87)

### `/std/collections/ContainerError/result`

`method` · `pure` · `effects(none)`

```prime
result<T>([ContainerError] err) -> Result<T, ContainerError>
```

Source: [`stdlib/std/collections/errors.prime:117`](../../../stdlib/std/collections/errors.prime#L117)

### `/std/collections/ContainerError/status`

`method` · `pure` · `effects(none)`

```prime
status([/std/collections/ContainerError] err) -> Result</std/collections/ContainerError>
```

Source: [`stdlib/std/collections/errors.prime:77`](../../../stdlib/std/collections/errors.prime#L77)

### `/std/collections/ContainerError/why`

`method` · `pure` · `effects(none)`

```prime
why([/std/collections/ContainerError] err) -> string
```

Return a human-readable description of err.

Source: [`stdlib/std/collections/errors.prime:60`](../../../stdlib/std/collections/errors.prime#L60)

### `/std/collections/buffer_checked/bufferAlloc`

`function` · `pure` · `effects(heap_alloc)`

```prime
bufferAlloc<T>([i32] count) -> Pointer<T>
```

Source: [`stdlib/std/collections/buffer_checked.prime:5`](../../../stdlib/std/collections/buffer_checked.prime#L5)

### `/std/collections/buffer_checked/bufferFree`

`function` · `pure` · `effects(heap_alloc)`

```prime
bufferFree<T>([Pointer<T>] ptr) -> void
```

Source: [`stdlib/std/collections/buffer_checked.prime:15`](../../../stdlib/std/collections/buffer_checked.prime#L15)

### `/std/collections/buffer_checked/bufferFreeUninitialized`

`function` · `pure` · `effects(heap_alloc)`

```prime
bufferFreeUninitialized<T>([Pointer<uninitialized<T>>] ptr) -> void
```

Source: [`stdlib/std/collections/buffer_checked.prime:20`](../../../stdlib/std/collections/buffer_checked.prime#L20)

### `/std/collections/buffer_checked/bufferGrow`

`function` · `pure` · `effects(heap_alloc)`

```prime
bufferGrow<T>([Pointer<T>] ptr, [i32] count) -> Pointer<T>
```

Source: [`stdlib/std/collections/buffer_checked.prime:10`](../../../stdlib/std/collections/buffer_checked.prime#L10)

### `/std/collections/buffer_checked/bufferOffsetBytesChecked`

`function` · `pure` · `effects(none)`

```prime
bufferOffsetBytesChecked([Pointer<i32>] ptr, [i32] byteOffset) -> Pointer<i32>
```

Source: [`stdlib/std/collections/buffer_checked.prime:40`](../../../stdlib/std/collections/buffer_checked.prime#L40)

### `/std/collections/buffer_checked/bufferOffsetChecked`

`function` · `pure` · `effects(none)`

```prime
bufferOffsetChecked<T>([Pointer<T>] ptr, [i32] index, [i32] count) -> Pointer<T>
```

Source: [`stdlib/std/collections/buffer_checked.prime:25`](../../../stdlib/std/collections/buffer_checked.prime#L25)

### `/std/collections/buffer_checked/bufferReadChecked`

`function` · `pure` · `effects(none)`

```prime
bufferReadChecked<T>([Pointer<T>] ptr, [i32] index, [i32] count) -> T
```

Source: [`stdlib/std/collections/buffer_checked.prime:56`](../../../stdlib/std/collections/buffer_checked.prime#L56)

### `/std/collections/buffer_checked/bufferReinterpret`

`function` · `pure` · `effects(none)`

```prime
bufferReinterpret<T, U>([Pointer<U>] ptr) -> Pointer<T>
```

Source: [`stdlib/std/collections/buffer_checked.prime:30`](../../../stdlib/std/collections/buffer_checked.prime#L30)

### `/std/collections/buffer_checked/bufferReinterpretBytes`

`function` · `pure` · `effects(none)`

```prime
bufferReinterpretBytes<T>([Pointer<T>] ptr) -> Pointer<i32>
```

Source: [`stdlib/std/collections/buffer_checked.prime:35`](../../../stdlib/std/collections/buffer_checked.prime#L35)

### `/std/collections/buffer_checked/bufferReinterpretFromBytes`

`function` · `pure` · `effects(none)`

```prime
bufferReinterpretFromBytes<T>([Pointer<i32>] ptr) -> Pointer<T>
```

Source: [`stdlib/std/collections/buffer_checked.prime:45`](../../../stdlib/std/collections/buffer_checked.prime#L45)

### `/std/collections/buffer_checked/bufferWriteChecked`

`function` · `pure` · `effects(none)`

```prime
bufferWriteChecked<T>([Pointer<T>, mut] ptr, [i32] index, [i32] count, [T, move] value) -> void
```

Source: [`stdlib/std/collections/buffer_checked.prime:50`](../../../stdlib/std/collections/buffer_checked.prime#L50)

### `/std/collections/buffer_unchecked/bufferAlloc`

`function` · `pure` · `effects(heap_alloc)`

```prime
bufferAlloc<T>([i32] count) -> Pointer<T>
```

Source: [`stdlib/std/collections/buffer_unchecked.prime:5`](../../../stdlib/std/collections/buffer_unchecked.prime#L5)

### `/std/collections/buffer_unchecked/bufferFree`

`function` · `pure` · `effects(heap_alloc)`

```prime
bufferFree<T>([Pointer<T>] ptr) -> void
```

Source: [`stdlib/std/collections/buffer_unchecked.prime:15`](../../../stdlib/std/collections/buffer_unchecked.prime#L15)

### `/std/collections/buffer_unchecked/bufferGrow`

`function` · `pure` · `effects(heap_alloc)`

```prime
bufferGrow<T>([Pointer<T>] ptr, [i32] count) -> Pointer<T>
```

Source: [`stdlib/std/collections/buffer_unchecked.prime:10`](../../../stdlib/std/collections/buffer_unchecked.prime#L10)

### `/std/collections/buffer_unchecked/bufferOffsetBytesUnsafe`

`function` · `pure` · `effects(none)`

```prime
bufferOffsetBytesUnsafe([Pointer<i32>] ptr, [i32] byteOffset) -> Pointer<i32>
```

Source: [`stdlib/std/collections/buffer_unchecked.prime:35`](../../../stdlib/std/collections/buffer_unchecked.prime#L35)

### `/std/collections/buffer_unchecked/bufferOffsetUnsafe`

`function` · `pure` · `effects(none)`

```prime
bufferOffsetUnsafe<T>([Pointer<T>] ptr, [i32] index) -> Pointer<T>
```

Source: [`stdlib/std/collections/buffer_unchecked.prime:20`](../../../stdlib/std/collections/buffer_unchecked.prime#L20)

### `/std/collections/buffer_unchecked/bufferReadUnsafe`

`function` · `pure` · `effects(none)`

```prime
bufferReadUnsafe<T>([Pointer<T>] ptr, [i32] index) -> T
```

Source: [`stdlib/std/collections/buffer_unchecked.prime:51`](../../../stdlib/std/collections/buffer_unchecked.prime#L51)

### `/std/collections/buffer_unchecked/bufferReinterpret`

`function` · `pure` · `effects(none)`

```prime
bufferReinterpret<T, U>([Pointer<U>] ptr) -> Pointer<T>
```

Source: [`stdlib/std/collections/buffer_unchecked.prime:25`](../../../stdlib/std/collections/buffer_unchecked.prime#L25)

### `/std/collections/buffer_unchecked/bufferReinterpretBytes`

`function` · `pure` · `effects(none)`

```prime
bufferReinterpretBytes<T>([Pointer<T>] ptr) -> Pointer<i32>
```

Source: [`stdlib/std/collections/buffer_unchecked.prime:30`](../../../stdlib/std/collections/buffer_unchecked.prime#L30)

### `/std/collections/buffer_unchecked/bufferReinterpretFromBytes`

`function` · `pure` · `effects(none)`

```prime
bufferReinterpretFromBytes<T>([Pointer<i32>] ptr) -> Pointer<T>
```

Source: [`stdlib/std/collections/buffer_unchecked.prime:40`](../../../stdlib/std/collections/buffer_unchecked.prime#L40)

### `/std/collections/buffer_unchecked/bufferWriteUnsafe`

`function` · `pure` · `effects(none)`

```prime
bufferWriteUnsafe<T>([Pointer<T>, mut] ptr, [i32] index, [T, move] value) -> void
```

Source: [`stdlib/std/collections/buffer_unchecked.prime:45`](../../../stdlib/std/collections/buffer_unchecked.prime#L45)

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

### `/std/collections/map/Map/at`

`method` · `pure` · `effects(none)`

```prime
at([K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:359`](../../../stdlib/std/collections/map.prime#L359)

### `/std/collections/map/Map/at_unsafe`

`method` · `pure` · `effects(none)`

```prime
at_unsafe([K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:365`](../../../stdlib/std/collections/map.prime#L365)

### `/std/collections/map/Map/contains`

`method` · `pure` · `effects(none)`

```prime
contains([K] key) -> bool
```

Source: [`stdlib/std/collections/map.prime:347`](../../../stdlib/std/collections/map.prime#L347)

### `/std/collections/map/Map/count`

`method` · `pure` · `effects(none)`

```prime
count() -> i32
```

Source: [`stdlib/std/collections/map.prime:341`](../../../stdlib/std/collections/map.prime#L341)

### `/std/collections/map/Map/insert`

`method` · `pure` · `effects(heap_alloc)`

```prime
insert([K, move] key, [V, move] value) -> void
```

Source: [`stdlib/std/collections/map.prime:371`](../../../stdlib/std/collections/map.prime#L371)

### `/std/collections/map/Map/tryAt`

`method` · `pure` · `effects(none)`

```prime
tryAt([K] key) -> Result<V, ContainerError>
```

Source: [`stdlib/std/collections/map.prime:353`](../../../stdlib/std/collections/map.prime#L353)

### `/std/collections/map/MapValue/Move`

`method` · `pure` · `effects(heap_alloc)`

```prime
Move([Reference<Self>] other) -> auto
```

Source: [`stdlib/std/collections/map.prime:81`](../../../stdlib/std/collections/map.prime#L81)

### `/std/collections/map/MapValue/mapAt`

`method` · `pure` · `effects(none)`

```prime
mapAt([K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:48`](../../../stdlib/std/collections/map.prime#L48)

### `/std/collections/map/MapValue/mapAtUnsafe`

`method` · `pure` · `effects(none)`

```prime
mapAtUnsafe([K] key) -> V
```

Source: [`stdlib/std/collections/map.prime:60`](../../../stdlib/std/collections/map.prime#L60)

### `/std/collections/map/MapValue/mapContains`

`method` · `pure` · `effects(none)`

```prime
mapContains([K] key) -> bool
```

Source: [`stdlib/std/collections/map.prime:29`](../../../stdlib/std/collections/map.prime#L29)

### `/std/collections/map/MapValue/mapCount`

`method` · `pure` · `effects(none)`

```prime
mapCount() -> i32
```

Source: [`stdlib/std/collections/map.prime:23`](../../../stdlib/std/collections/map.prime#L23)

### `/std/collections/map/MapValue/mapInsert`

`method` · `pure` · `effects(heap_alloc)`

```prime
mapInsert([K, move] key, [V, move] value) -> void
```

Source: [`stdlib/std/collections/map.prime:68`](../../../stdlib/std/collections/map.prime#L68)

### `/std/collections/map/MapValue/mapTryAt`

`method` · `pure` · `effects(none)`

```prime
mapTryAt([K] key) -> Result<V, ContainerError>
```

Source: [`stdlib/std/collections/map.prime:36`](../../../stdlib/std/collections/map.prime#L36)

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

### `/std/collections/slice/ReadSlice/dataUnsafe`

`method` · `pure` · `effects(none)`

```prime
dataUnsafe() -> Pointer<T>
```

Source: [`stdlib/std/collections/slice.prime:266`](../../../stdlib/std/collections/slice.prime#L266)

### `/std/collections/slice/WriteSlice/dataUnsafe`

`method` · `pure` · `effects(none)`

```prime
dataUnsafe() -> Pointer<T>
```

Source: [`stdlib/std/collections/slice.prime:426`](../../../stdlib/std/collections/slice.prime#L426)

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

### `/std/collections/soa/SoaVector/count`

`method` · `pure` · `effects(none)`

```prime
count() -> i32
```

Source: [`stdlib/std/collections/soa.prime:16`](../../../stdlib/std/collections/soa.prime#L16)

### `/std/collections/soa/SoaVector/get`

`method` · `pure` · `effects(none)`

```prime
get([i32] index) -> T
```

Source: [`stdlib/std/collections/soa.prime:23`](../../../stdlib/std/collections/soa.prime#L23)

### `/std/collections/soa/SoaVector/push`

`method` · `pure` · `effects(heap_alloc)`

```prime
push([T, move] value) -> void
```

Source: [`stdlib/std/collections/soa.prime:41`](../../../stdlib/std/collections/soa.prime#L41)

### `/std/collections/soa/SoaVector/ref`

`method` · `pure` · `effects(none)`

```prime
ref([i32] index) -> Reference<T>
```

Source: [`stdlib/std/collections/soa.prime:29`](../../../stdlib/std/collections/soa.prime#L29)

### `/std/collections/soa/SoaVector/reserve`

`method` · `pure` · `effects(heap_alloc)`

```prime
reserve([i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa.prime:35`](../../../stdlib/std/collections/soa.prime#L35)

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

### `/std/collections/soa_storage/soaArbitraryWidthPending`

`function` · `pure` · `effects(none)`

```prime
soaArbitraryWidthPending<T>([i32] fieldCount) -> never
```

Source: [`stdlib/std/collections/soa_storage.prime:99`](../../../stdlib/std/collections/soa_storage.prime#L99)

### `/std/collections/soa_storage/soaColumnBorrowSlot`

`function` · `pure` · `effects(none)`

```prime
soaColumnBorrowSlot<T>([SoaColumn<T>] values, [i32] index) -> Reference<T>
```

Source: [`stdlib/std/collections/soa_storage.prime:434`](../../../stdlib/std/collections/soa_storage.prime#L434)

### `/std/collections/soa_storage/soaColumnBorrowedView`

`function` · `pure` · `effects(none)`

```prime
soaColumnBorrowedView<T>([SoaColumn<T>] values) -> SoaColumn<T>
```

Source: [`stdlib/std/collections/soa_storage.prime:446`](../../../stdlib/std/collections/soa_storage.prime#L446)

### `/std/collections/soa_storage/soaColumnCapacity`

`function` · `pure` · `effects(none)`

```prime
soaColumnCapacity<T>([SoaColumn<T>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:120`](../../../stdlib/std/collections/soa_storage/geometry.prime#L120)

### `/std/collections/soa_storage/soaColumnClear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumnClear<T>([SoaColumn<T>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:859`](../../../stdlib/std/collections/soa_storage/mutation.prime#L859)

### `/std/collections/soa_storage/soaColumnCount`

`function` · `pure` · `effects(none)`

```prime
soaColumnCount<T>([SoaColumn<T>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:9`](../../../stdlib/std/collections/soa_storage/geometry.prime#L9)

### `/std/collections/soa_storage/soaColumnDropRange`

`function` · `pure` · `effects(none)`

```prime
soaColumnDropRange<T>([SoaColumn<T>, mut] values, [i32] limit) -> void
```

Source: [`stdlib/std/collections/soa_storage.prime:456`](../../../stdlib/std/collections/soa_storage.prime#L456)

### `/std/collections/soa_storage/soaColumnDropSlot`

`function` · `pure` · `effects(none)`

```prime
soaColumnDropSlot<T>([SoaColumn<T>, mut] values, [i32] index) -> void
```

Source: [`stdlib/std/collections/soa_storage.prime:422`](../../../stdlib/std/collections/soa_storage.prime#L422)

### `/std/collections/soa_storage/soaColumnFieldSlotUnsafe`

`function` · `pure` · `effects(none)`

```prime
soaColumnFieldSlotUnsafe<Struct, Field>([SoaColumn<Struct>] values, [i32] index, [i32] fieldIndex) -> Pointer<uninitialized<Field>>
```

Source: [`stdlib/std/collections/soa_storage.prime:332`](../../../stdlib/std/collections/soa_storage.prime#L332)

### `/std/collections/soa_storage/soaColumnFieldViewUnsafe`

`function` · `pure` · `effects(none)`

```prime
soaColumnFieldViewUnsafe<Struct, Field>([SoaColumn<Struct>] values, [i32] fieldIndex) -> SoaFieldView<Field>
```

Source: [`stdlib/std/collections/soa_storage.prime:352`](../../../stdlib/std/collections/soa_storage.prime#L352)

### `/std/collections/soa_storage/soaColumnInitSlot`

`function` · `pure` · `effects(none)`

```prime
soaColumnInitSlot<T>([SoaColumn<T>, mut] values, [i32] index, [T, move] value) -> void
```

Source: [`stdlib/std/collections/soa_storage.prime:416`](../../../stdlib/std/collections/soa_storage.prime#L416)

### `/std/collections/soa_storage/soaColumnMovePrefixToBuffer`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumnMovePrefixToBuffer<T>([Pointer<uninitialized<T>>, mut] dst, [SoaColumn<T>, mut] values, [i32] limit) -> void
```

Source: [`stdlib/std/collections/soa_storage.prime:469`](../../../stdlib/std/collections/soa_storage.prime#L469)

### `/std/collections/soa_storage/soaColumnNew`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumnNew<T>() -> SoaColumn<T>
```

Source: [`stdlib/std/collections/soa_storage.prime:937`](../../../stdlib/std/collections/soa_storage.prime#L937)

### `/std/collections/soa_storage/soaColumnPush`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumnPush<T>([SoaColumn<T>, mut] values, [T, move] value) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:90`](../../../stdlib/std/collections/soa_storage/mutation.prime#L90)

### `/std/collections/soa_storage/soaColumnRead`

`function` · `pure` · `effects(none)`

```prime
soaColumnRead<T>([SoaColumn<T>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:9`](../../../stdlib/std/collections/soa_storage/access_read.prime#L9)

### `/std/collections/soa_storage/soaColumnRef`

`function` · `pure` · `effects(none)`

```prime
soaColumnRef<T>([SoaColumn<T>] values, [i32] index) -> Reference<T>
```

Source: [`stdlib/std/collections/soa_storage.prime:440`](../../../stdlib/std/collections/soa_storage.prime#L440)

### `/std/collections/soa_storage/soaColumnReserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumnReserve<T>([SoaColumn<T>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:269`](../../../stdlib/std/collections/soa_storage/geometry.prime#L269)

### `/std/collections/soa_storage/soaColumnSlotUnsafe`

`function` · `pure` · `effects(none)`

```prime
soaColumnSlotUnsafe<T>([SoaColumn<T>] values, [i32] index) -> Pointer<uninitialized<T>>
```

Source: [`stdlib/std/collections/soa_storage.prime:323`](../../../stdlib/std/collections/soa_storage.prime#L323)

### `/std/collections/soa_storage/soaColumnTakeSlot`

`function` · `pure` · `effects(none)`

```prime
soaColumnTakeSlot<T>([SoaColumn<T>, mut] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/soa_storage.prime:428`](../../../stdlib/std/collections/soa_storage.prime#L428)

### `/std/collections/soa_storage/soaColumnWrite`

`function` · `pure` · `effects(none)`

```prime
soaColumnWrite<T>([SoaColumn<T>, mut] values, [i32] index, [T, move] value) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:9`](../../../stdlib/std/collections/soa_storage/access_write.prime#L9)

### `/std/collections/soa_storage/soaColumns10Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns10Capacity<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:182`](../../../stdlib/std/collections/soa_storage/geometry.prime#L182)

### `/std/collections/soa_storage/soaColumns10Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns10Clear<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:994`](../../../stdlib/std/collections/soa_storage/mutation.prime#L994)

### `/std/collections/soa_storage/soaColumns10Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns10Count<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:71`](../../../stdlib/std/collections/soa_storage/geometry.prime#L71)

### `/std/collections/soa_storage/soaColumns10New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns10New<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>() -> SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>
```

Source: [`stdlib/std/collections/soa_storage.prime:982`](../../../stdlib/std/collections/soa_storage.prime#L982)

### `/std/collections/soa_storage/soaColumns10Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns10Push<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:420`](../../../stdlib/std/collections/soa_storage/mutation.prime#L420)

### `/std/collections/soa_storage/soaColumns10ReadEighth`

`function` · `pure` · `effects(none)`

```prime
soaColumns10ReadEighth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values, [i32] index) -> T7
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:403`](../../../stdlib/std/collections/soa_storage/access_read.prime#L403)

### `/std/collections/soa_storage/soaColumns10ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns10ReadFifth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:379`](../../../stdlib/std/collections/soa_storage/access_read.prime#L379)

### `/std/collections/soa_storage/soaColumns10ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns10ReadFirst<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:347`](../../../stdlib/std/collections/soa_storage/access_read.prime#L347)

### `/std/collections/soa_storage/soaColumns10ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns10ReadFourth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:371`](../../../stdlib/std/collections/soa_storage/access_read.prime#L371)

### `/std/collections/soa_storage/soaColumns10ReadNinth`

`function` · `pure` · `effects(none)`

```prime
soaColumns10ReadNinth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values, [i32] index) -> T8
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:411`](../../../stdlib/std/collections/soa_storage/access_read.prime#L411)

### `/std/collections/soa_storage/soaColumns10ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns10ReadSecond<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:355`](../../../stdlib/std/collections/soa_storage/access_read.prime#L355)

### `/std/collections/soa_storage/soaColumns10ReadSeventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns10ReadSeventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values, [i32] index) -> T6
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:395`](../../../stdlib/std/collections/soa_storage/access_read.prime#L395)

### `/std/collections/soa_storage/soaColumns10ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns10ReadSixth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:387`](../../../stdlib/std/collections/soa_storage/access_read.prime#L387)

### `/std/collections/soa_storage/soaColumns10ReadTenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns10ReadTenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values, [i32] index) -> T9
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:419`](../../../stdlib/std/collections/soa_storage/access_read.prime#L419)

### `/std/collections/soa_storage/soaColumns10ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns10ReadThird<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([Reference<SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:363`](../../../stdlib/std/collections/soa_storage/access_read.prime#L363)

### `/std/collections/soa_storage/soaColumns10Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns10Reserve<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:426`](../../../stdlib/std/collections/soa_storage/geometry.prime#L426)

### `/std/collections/soa_storage/soaColumns10Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns10Write<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>([SoaColumns10<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:196`](../../../stdlib/std/collections/soa_storage/access_write.prime#L196)

### `/std/collections/soa_storage/soaColumns11Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns11Capacity<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:189`](../../../stdlib/std/collections/soa_storage/geometry.prime#L189)

### `/std/collections/soa_storage/soaColumns11Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns11Clear<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:1019`](../../../stdlib/std/collections/soa_storage/mutation.prime#L1019)

### `/std/collections/soa_storage/soaColumns11Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns11Count<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:78`](../../../stdlib/std/collections/soa_storage/geometry.prime#L78)

### `/std/collections/soa_storage/soaColumns11New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns11New<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>() -> SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>
```

Source: [`stdlib/std/collections/soa_storage.prime:987`](../../../stdlib/std/collections/soa_storage.prime#L987)

### `/std/collections/soa_storage/soaColumns11Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns11Push<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:477`](../../../stdlib/std/collections/soa_storage/mutation.prime#L477)

### `/std/collections/soa_storage/soaColumns11ReadEighth`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadEighth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T7
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:483`](../../../stdlib/std/collections/soa_storage/access_read.prime#L483)

### `/std/collections/soa_storage/soaColumns11ReadEleventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadEleventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T10
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:507`](../../../stdlib/std/collections/soa_storage/access_read.prime#L507)

### `/std/collections/soa_storage/soaColumns11ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadFifth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:459`](../../../stdlib/std/collections/soa_storage/access_read.prime#L459)

### `/std/collections/soa_storage/soaColumns11ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadFirst<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:427`](../../../stdlib/std/collections/soa_storage/access_read.prime#L427)

### `/std/collections/soa_storage/soaColumns11ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadFourth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:451`](../../../stdlib/std/collections/soa_storage/access_read.prime#L451)

### `/std/collections/soa_storage/soaColumns11ReadNinth`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadNinth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T8
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:491`](../../../stdlib/std/collections/soa_storage/access_read.prime#L491)

### `/std/collections/soa_storage/soaColumns11ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadSecond<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:435`](../../../stdlib/std/collections/soa_storage/access_read.prime#L435)

### `/std/collections/soa_storage/soaColumns11ReadSeventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadSeventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T6
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:475`](../../../stdlib/std/collections/soa_storage/access_read.prime#L475)

### `/std/collections/soa_storage/soaColumns11ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadSixth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:467`](../../../stdlib/std/collections/soa_storage/access_read.prime#L467)

### `/std/collections/soa_storage/soaColumns11ReadTenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadTenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T9
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:499`](../../../stdlib/std/collections/soa_storage/access_read.prime#L499)

### `/std/collections/soa_storage/soaColumns11ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns11ReadThird<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([Reference<SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:443`](../../../stdlib/std/collections/soa_storage/access_read.prime#L443)

### `/std/collections/soa_storage/soaColumns11Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns11Reserve<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:452`](../../../stdlib/std/collections/soa_storage/geometry.prime#L452)

### `/std/collections/soa_storage/soaColumns11Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns11Write<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>([SoaColumns11<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:232`](../../../stdlib/std/collections/soa_storage/access_write.prime#L232)

### `/std/collections/soa_storage/soaColumns12Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns12Capacity<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:196`](../../../stdlib/std/collections/soa_storage/geometry.prime#L196)

### `/std/collections/soa_storage/soaColumns12Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns12Clear<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:1046`](../../../stdlib/std/collections/soa_storage/mutation.prime#L1046)

### `/std/collections/soa_storage/soaColumns12Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns12Count<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:85`](../../../stdlib/std/collections/soa_storage/geometry.prime#L85)

### `/std/collections/soa_storage/soaColumns12New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns12New<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>() -> SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>
```

Source: [`stdlib/std/collections/soa_storage.prime:992`](../../../stdlib/std/collections/soa_storage.prime#L992)

### `/std/collections/soa_storage/soaColumns12Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns12Push<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue, [T11, move] twelfthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:538`](../../../stdlib/std/collections/soa_storage/mutation.prime#L538)

### `/std/collections/soa_storage/soaColumns12ReadEighth`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadEighth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T7
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:571`](../../../stdlib/std/collections/soa_storage/access_read.prime#L571)

### `/std/collections/soa_storage/soaColumns12ReadEleventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadEleventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T10
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:595`](../../../stdlib/std/collections/soa_storage/access_read.prime#L595)

### `/std/collections/soa_storage/soaColumns12ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadFifth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:547`](../../../stdlib/std/collections/soa_storage/access_read.prime#L547)

### `/std/collections/soa_storage/soaColumns12ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadFirst<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:515`](../../../stdlib/std/collections/soa_storage/access_read.prime#L515)

### `/std/collections/soa_storage/soaColumns12ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadFourth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:539`](../../../stdlib/std/collections/soa_storage/access_read.prime#L539)

### `/std/collections/soa_storage/soaColumns12ReadNinth`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadNinth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T8
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:579`](../../../stdlib/std/collections/soa_storage/access_read.prime#L579)

### `/std/collections/soa_storage/soaColumns12ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadSecond<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:523`](../../../stdlib/std/collections/soa_storage/access_read.prime#L523)

### `/std/collections/soa_storage/soaColumns12ReadSeventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadSeventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T6
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:563`](../../../stdlib/std/collections/soa_storage/access_read.prime#L563)

### `/std/collections/soa_storage/soaColumns12ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadSixth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:555`](../../../stdlib/std/collections/soa_storage/access_read.prime#L555)

### `/std/collections/soa_storage/soaColumns12ReadTenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadTenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T9
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:587`](../../../stdlib/std/collections/soa_storage/access_read.prime#L587)

### `/std/collections/soa_storage/soaColumns12ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadThird<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:531`](../../../stdlib/std/collections/soa_storage/access_read.prime#L531)

### `/std/collections/soa_storage/soaColumns12ReadTwelfth`

`function` · `pure` · `effects(none)`

```prime
soaColumns12ReadTwelfth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([Reference<SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>>] values, [i32] index) -> T11
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:603`](../../../stdlib/std/collections/soa_storage/access_read.prime#L603)

### `/std/collections/soa_storage/soaColumns12Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns12Reserve<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:480`](../../../stdlib/std/collections/soa_storage/geometry.prime#L480)

### `/std/collections/soa_storage/soaColumns12Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns12Write<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>([SoaColumns12<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue, [T11, move] twelfthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:271`](../../../stdlib/std/collections/soa_storage/access_write.prime#L271)

### `/std/collections/soa_storage/soaColumns13Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns13Capacity<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:203`](../../../stdlib/std/collections/soa_storage/geometry.prime#L203)

### `/std/collections/soa_storage/soaColumns13Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns13Clear<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:1075`](../../../stdlib/std/collections/soa_storage/mutation.prime#L1075)

### `/std/collections/soa_storage/soaColumns13Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns13Count<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:92`](../../../stdlib/std/collections/soa_storage/geometry.prime#L92)

### `/std/collections/soa_storage/soaColumns13New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns13New<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>() -> SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>
```

Source: [`stdlib/std/collections/soa_storage.prime:997`](../../../stdlib/std/collections/soa_storage.prime#L997)

### `/std/collections/soa_storage/soaColumns13Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns13Push<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue, [T11, move] twelfthValue, [T12, move] thirteenthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:603`](../../../stdlib/std/collections/soa_storage/mutation.prime#L603)

### `/std/collections/soa_storage/soaColumns13ReadEighth`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadEighth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T7
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:667`](../../../stdlib/std/collections/soa_storage/access_read.prime#L667)

### `/std/collections/soa_storage/soaColumns13ReadEleventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadEleventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T10
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:691`](../../../stdlib/std/collections/soa_storage/access_read.prime#L691)

### `/std/collections/soa_storage/soaColumns13ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadFifth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:643`](../../../stdlib/std/collections/soa_storage/access_read.prime#L643)

### `/std/collections/soa_storage/soaColumns13ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadFirst<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:611`](../../../stdlib/std/collections/soa_storage/access_read.prime#L611)

### `/std/collections/soa_storage/soaColumns13ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadFourth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:635`](../../../stdlib/std/collections/soa_storage/access_read.prime#L635)

### `/std/collections/soa_storage/soaColumns13ReadNinth`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadNinth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T8
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:675`](../../../stdlib/std/collections/soa_storage/access_read.prime#L675)

### `/std/collections/soa_storage/soaColumns13ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadSecond<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:619`](../../../stdlib/std/collections/soa_storage/access_read.prime#L619)

### `/std/collections/soa_storage/soaColumns13ReadSeventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadSeventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T6
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:659`](../../../stdlib/std/collections/soa_storage/access_read.prime#L659)

### `/std/collections/soa_storage/soaColumns13ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadSixth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:651`](../../../stdlib/std/collections/soa_storage/access_read.prime#L651)

### `/std/collections/soa_storage/soaColumns13ReadTenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadTenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T9
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:683`](../../../stdlib/std/collections/soa_storage/access_read.prime#L683)

### `/std/collections/soa_storage/soaColumns13ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadThird<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:627`](../../../stdlib/std/collections/soa_storage/access_read.prime#L627)

### `/std/collections/soa_storage/soaColumns13ReadThirteenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadThirteenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T12
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:707`](../../../stdlib/std/collections/soa_storage/access_read.prime#L707)

### `/std/collections/soa_storage/soaColumns13ReadTwelfth`

`function` · `pure` · `effects(none)`

```prime
soaColumns13ReadTwelfth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([Reference<SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>>] values, [i32] index) -> T11
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:699`](../../../stdlib/std/collections/soa_storage/access_read.prime#L699)

### `/std/collections/soa_storage/soaColumns13Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns13Reserve<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:510`](../../../stdlib/std/collections/soa_storage/geometry.prime#L510)

### `/std/collections/soa_storage/soaColumns13Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns13Write<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>([SoaColumns13<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue, [T11, move] twelfthValue, [T12, move] thirteenthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:313`](../../../stdlib/std/collections/soa_storage/access_write.prime#L313)

### `/std/collections/soa_storage/soaColumns14Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns14Capacity<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:210`](../../../stdlib/std/collections/soa_storage/geometry.prime#L210)

### `/std/collections/soa_storage/soaColumns14Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns14Clear<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:1106`](../../../stdlib/std/collections/soa_storage/mutation.prime#L1106)

### `/std/collections/soa_storage/soaColumns14Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns14Count<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:99`](../../../stdlib/std/collections/soa_storage/geometry.prime#L99)

### `/std/collections/soa_storage/soaColumns14New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns14New<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>() -> SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>
```

Source: [`stdlib/std/collections/soa_storage.prime:1002`](../../../stdlib/std/collections/soa_storage.prime#L1002)

### `/std/collections/soa_storage/soaColumns14Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns14Push<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue, [T11, move] twelfthValue, [T12, move] thirteenthValue, [T13, move] fourteenthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:672`](../../../stdlib/std/collections/soa_storage/mutation.prime#L672)

### `/std/collections/soa_storage/soaColumns14ReadEighth`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadEighth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T7
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:771`](../../../stdlib/std/collections/soa_storage/access_read.prime#L771)

### `/std/collections/soa_storage/soaColumns14ReadEleventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadEleventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T10
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:795`](../../../stdlib/std/collections/soa_storage/access_read.prime#L795)

### `/std/collections/soa_storage/soaColumns14ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadFifth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:747`](../../../stdlib/std/collections/soa_storage/access_read.prime#L747)

### `/std/collections/soa_storage/soaColumns14ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadFirst<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:715`](../../../stdlib/std/collections/soa_storage/access_read.prime#L715)

### `/std/collections/soa_storage/soaColumns14ReadFourteenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadFourteenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T13
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:819`](../../../stdlib/std/collections/soa_storage/access_read.prime#L819)

### `/std/collections/soa_storage/soaColumns14ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadFourth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:739`](../../../stdlib/std/collections/soa_storage/access_read.prime#L739)

### `/std/collections/soa_storage/soaColumns14ReadNinth`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadNinth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T8
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:779`](../../../stdlib/std/collections/soa_storage/access_read.prime#L779)

### `/std/collections/soa_storage/soaColumns14ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadSecond<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:723`](../../../stdlib/std/collections/soa_storage/access_read.prime#L723)

### `/std/collections/soa_storage/soaColumns14ReadSeventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadSeventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T6
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:763`](../../../stdlib/std/collections/soa_storage/access_read.prime#L763)

### `/std/collections/soa_storage/soaColumns14ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadSixth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:755`](../../../stdlib/std/collections/soa_storage/access_read.prime#L755)

### `/std/collections/soa_storage/soaColumns14ReadTenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadTenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T9
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:787`](../../../stdlib/std/collections/soa_storage/access_read.prime#L787)

### `/std/collections/soa_storage/soaColumns14ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadThird<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:731`](../../../stdlib/std/collections/soa_storage/access_read.prime#L731)

### `/std/collections/soa_storage/soaColumns14ReadThirteenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadThirteenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T12
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:811`](../../../stdlib/std/collections/soa_storage/access_read.prime#L811)

### `/std/collections/soa_storage/soaColumns14ReadTwelfth`

`function` · `pure` · `effects(none)`

```prime
soaColumns14ReadTwelfth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([Reference<SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>>] values, [i32] index) -> T11
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:803`](../../../stdlib/std/collections/soa_storage/access_read.prime#L803)

### `/std/collections/soa_storage/soaColumns14Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns14Reserve<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:542`](../../../stdlib/std/collections/soa_storage/geometry.prime#L542)

### `/std/collections/soa_storage/soaColumns14Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns14Write<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>([SoaColumns14<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue, [T11, move] twelfthValue, [T12, move] thirteenthValue, [T13, move] fourteenthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:358`](../../../stdlib/std/collections/soa_storage/access_write.prime#L358)

### `/std/collections/soa_storage/soaColumns15Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns15Capacity<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:217`](../../../stdlib/std/collections/soa_storage/geometry.prime#L217)

### `/std/collections/soa_storage/soaColumns15Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns15Clear<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:1139`](../../../stdlib/std/collections/soa_storage/mutation.prime#L1139)

### `/std/collections/soa_storage/soaColumns15Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns15Count<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:106`](../../../stdlib/std/collections/soa_storage/geometry.prime#L106)

### `/std/collections/soa_storage/soaColumns15New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns15New<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>() -> SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>
```

Source: [`stdlib/std/collections/soa_storage.prime:1007`](../../../stdlib/std/collections/soa_storage.prime#L1007)

### `/std/collections/soa_storage/soaColumns15Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns15Push<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue, [T11, move] twelfthValue, [T12, move] thirteenthValue, [T13, move] fourteenthValue, [T14, move] fifteenthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:745`](../../../stdlib/std/collections/soa_storage/mutation.prime#L745)

### `/std/collections/soa_storage/soaColumns15ReadEighth`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadEighth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T7
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:883`](../../../stdlib/std/collections/soa_storage/access_read.prime#L883)

### `/std/collections/soa_storage/soaColumns15ReadEleventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadEleventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T10
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:907`](../../../stdlib/std/collections/soa_storage/access_read.prime#L907)

### `/std/collections/soa_storage/soaColumns15ReadFifteenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadFifteenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T14
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:939`](../../../stdlib/std/collections/soa_storage/access_read.prime#L939)

### `/std/collections/soa_storage/soaColumns15ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadFifth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:859`](../../../stdlib/std/collections/soa_storage/access_read.prime#L859)

### `/std/collections/soa_storage/soaColumns15ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadFirst<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:827`](../../../stdlib/std/collections/soa_storage/access_read.prime#L827)

### `/std/collections/soa_storage/soaColumns15ReadFourteenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadFourteenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T13
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:931`](../../../stdlib/std/collections/soa_storage/access_read.prime#L931)

### `/std/collections/soa_storage/soaColumns15ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadFourth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:851`](../../../stdlib/std/collections/soa_storage/access_read.prime#L851)

### `/std/collections/soa_storage/soaColumns15ReadNinth`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadNinth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T8
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:891`](../../../stdlib/std/collections/soa_storage/access_read.prime#L891)

### `/std/collections/soa_storage/soaColumns15ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadSecond<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:835`](../../../stdlib/std/collections/soa_storage/access_read.prime#L835)

### `/std/collections/soa_storage/soaColumns15ReadSeventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadSeventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T6
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:875`](../../../stdlib/std/collections/soa_storage/access_read.prime#L875)

### `/std/collections/soa_storage/soaColumns15ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadSixth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:867`](../../../stdlib/std/collections/soa_storage/access_read.prime#L867)

### `/std/collections/soa_storage/soaColumns15ReadTenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadTenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T9
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:899`](../../../stdlib/std/collections/soa_storage/access_read.prime#L899)

### `/std/collections/soa_storage/soaColumns15ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadThird<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:843`](../../../stdlib/std/collections/soa_storage/access_read.prime#L843)

### `/std/collections/soa_storage/soaColumns15ReadThirteenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadThirteenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T12
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:923`](../../../stdlib/std/collections/soa_storage/access_read.prime#L923)

### `/std/collections/soa_storage/soaColumns15ReadTwelfth`

`function` · `pure` · `effects(none)`

```prime
soaColumns15ReadTwelfth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([Reference<SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>>] values, [i32] index) -> T11
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:915`](../../../stdlib/std/collections/soa_storage/access_read.prime#L915)

### `/std/collections/soa_storage/soaColumns15Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns15Reserve<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:576`](../../../stdlib/std/collections/soa_storage/geometry.prime#L576)

### `/std/collections/soa_storage/soaColumns15Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns15Write<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>([SoaColumns15<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue, [T11, move] twelfthValue, [T12, move] thirteenthValue, [T13, move] fourteenthValue, [T14, move] fifteenthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:406`](../../../stdlib/std/collections/soa_storage/access_write.prime#L406)

### `/std/collections/soa_storage/soaColumns16Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns16Capacity<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:224`](../../../stdlib/std/collections/soa_storage/geometry.prime#L224)

### `/std/collections/soa_storage/soaColumns16Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns16Clear<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:822`](../../../stdlib/std/collections/soa_storage/mutation.prime#L822)

### `/std/collections/soa_storage/soaColumns16Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns16Count<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:113`](../../../stdlib/std/collections/soa_storage/geometry.prime#L113)

### `/std/collections/soa_storage/soaColumns16New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns16New<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>() -> SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>
```

Source: [`stdlib/std/collections/soa_storage.prime:1012`](../../../stdlib/std/collections/soa_storage.prime#L1012)

### `/std/collections/soa_storage/soaColumns16Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns16Push<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue, [T11, move] twelfthValue, [T12, move] thirteenthValue, [T13, move] fourteenthValue, [T14, move] fifteenthValue, [T15, move] sixteenthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:9`](../../../stdlib/std/collections/soa_storage/mutation.prime#L9)

### `/std/collections/soa_storage/soaColumns16ReadEighth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadEighth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T7
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:1003`](../../../stdlib/std/collections/soa_storage/access_read.prime#L1003)

### `/std/collections/soa_storage/soaColumns16ReadEleventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadEleventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T10
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:1027`](../../../stdlib/std/collections/soa_storage/access_read.prime#L1027)

### `/std/collections/soa_storage/soaColumns16ReadFifteenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadFifteenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T14
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:1059`](../../../stdlib/std/collections/soa_storage/access_read.prime#L1059)

### `/std/collections/soa_storage/soaColumns16ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadFifth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:979`](../../../stdlib/std/collections/soa_storage/access_read.prime#L979)

### `/std/collections/soa_storage/soaColumns16ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadFirst<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:947`](../../../stdlib/std/collections/soa_storage/access_read.prime#L947)

### `/std/collections/soa_storage/soaColumns16ReadFourteenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadFourteenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T13
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:1051`](../../../stdlib/std/collections/soa_storage/access_read.prime#L1051)

### `/std/collections/soa_storage/soaColumns16ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadFourth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:971`](../../../stdlib/std/collections/soa_storage/access_read.prime#L971)

### `/std/collections/soa_storage/soaColumns16ReadNinth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadNinth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T8
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:1011`](../../../stdlib/std/collections/soa_storage/access_read.prime#L1011)

### `/std/collections/soa_storage/soaColumns16ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadSecond<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:955`](../../../stdlib/std/collections/soa_storage/access_read.prime#L955)

### `/std/collections/soa_storage/soaColumns16ReadSeventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadSeventh<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T6
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:995`](../../../stdlib/std/collections/soa_storage/access_read.prime#L995)

### `/std/collections/soa_storage/soaColumns16ReadSixteenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadSixteenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T15
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:1067`](../../../stdlib/std/collections/soa_storage/access_read.prime#L1067)

### `/std/collections/soa_storage/soaColumns16ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadSixth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:987`](../../../stdlib/std/collections/soa_storage/access_read.prime#L987)

### `/std/collections/soa_storage/soaColumns16ReadTenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadTenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T9
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:1019`](../../../stdlib/std/collections/soa_storage/access_read.prime#L1019)

### `/std/collections/soa_storage/soaColumns16ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadThird<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:963`](../../../stdlib/std/collections/soa_storage/access_read.prime#L963)

### `/std/collections/soa_storage/soaColumns16ReadThirteenth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadThirteenth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T12
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:1043`](../../../stdlib/std/collections/soa_storage/access_read.prime#L1043)

### `/std/collections/soa_storage/soaColumns16ReadTwelfth`

`function` · `pure` · `effects(none)`

```prime
soaColumns16ReadTwelfth<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([Reference<SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>>] values, [i32] index) -> T11
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:1035`](../../../stdlib/std/collections/soa_storage/access_read.prime#L1035)

### `/std/collections/soa_storage/soaColumns16Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns16Reserve<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:231`](../../../stdlib/std/collections/soa_storage/geometry.prime#L231)

### `/std/collections/soa_storage/soaColumns16Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns16Write<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>([SoaColumns16<T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10, T11, T12, T13, T14, T15>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue, [T9, move] tenthValue, [T10, move] eleventhValue, [T11, move] twelfthValue, [T12, move] thirteenthValue, [T13, move] fourteenthValue, [T14, move] fifteenthValue, [T15, move] sixteenthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:457`](../../../stdlib/std/collections/soa_storage/access_write.prime#L457)

### `/std/collections/soa_storage/soaColumns2Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns2Capacity<T0, T1>([Reference<SoaColumns2<T0, T1>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:126`](../../../stdlib/std/collections/soa_storage/geometry.prime#L126)

### `/std/collections/soa_storage/soaColumns2Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns2Clear<T0, T1>([SoaColumns2<T0, T1>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:866`](../../../stdlib/std/collections/soa_storage/mutation.prime#L866)

### `/std/collections/soa_storage/soaColumns2Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns2Count<T0, T1>([Reference<SoaColumns2<T0, T1>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:15`](../../../stdlib/std/collections/soa_storage/geometry.prime#L15)

### `/std/collections/soa_storage/soaColumns2New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns2New<T0, T1>() -> SoaColumns2<T0, T1>
```

Source: [`stdlib/std/collections/soa_storage.prime:942`](../../../stdlib/std/collections/soa_storage.prime#L942)

### `/std/collections/soa_storage/soaColumns2Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns2Push<T0, T1>([SoaColumns2<T0, T1>, mut] values, [T0, move] firstValue, [T1, move] secondValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:110`](../../../stdlib/std/collections/soa_storage/mutation.prime#L110)

### `/std/collections/soa_storage/soaColumns2ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns2ReadFirst<T0, T1>([Reference<SoaColumns2<T0, T1>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:15`](../../../stdlib/std/collections/soa_storage/access_read.prime#L15)

### `/std/collections/soa_storage/soaColumns2ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns2ReadSecond<T0, T1>([Reference<SoaColumns2<T0, T1>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:22`](../../../stdlib/std/collections/soa_storage/access_read.prime#L22)

### `/std/collections/soa_storage/soaColumns2Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns2Reserve<T0, T1>([SoaColumns2<T0, T1>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:293`](../../../stdlib/std/collections/soa_storage/geometry.prime#L293)

### `/std/collections/soa_storage/soaColumns2Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns2Write<T0, T1>([SoaColumns2<T0, T1>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:16`](../../../stdlib/std/collections/soa_storage/access_write.prime#L16)

### `/std/collections/soa_storage/soaColumns3Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns3Capacity<T0, T1, T2>([Reference<SoaColumns3<T0, T1, T2>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:133`](../../../stdlib/std/collections/soa_storage/geometry.prime#L133)

### `/std/collections/soa_storage/soaColumns3Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns3Clear<T0, T1, T2>([SoaColumns3<T0, T1, T2>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:875`](../../../stdlib/std/collections/soa_storage/mutation.prime#L875)

### `/std/collections/soa_storage/soaColumns3Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns3Count<T0, T1, T2>([Reference<SoaColumns3<T0, T1, T2>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:22`](../../../stdlib/std/collections/soa_storage/geometry.prime#L22)

### `/std/collections/soa_storage/soaColumns3New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns3New<T0, T1, T2>() -> SoaColumns3<T0, T1, T2>
```

Source: [`stdlib/std/collections/soa_storage.prime:947`](../../../stdlib/std/collections/soa_storage.prime#L947)

### `/std/collections/soa_storage/soaColumns3Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns3Push<T0, T1, T2>([SoaColumns3<T0, T1, T2>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:133`](../../../stdlib/std/collections/soa_storage/mutation.prime#L133)

### `/std/collections/soa_storage/soaColumns3ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns3ReadFirst<T0, T1, T2>([Reference<SoaColumns3<T0, T1, T2>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:29`](../../../stdlib/std/collections/soa_storage/access_read.prime#L29)

### `/std/collections/soa_storage/soaColumns3ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns3ReadSecond<T0, T1, T2>([Reference<SoaColumns3<T0, T1, T2>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:36`](../../../stdlib/std/collections/soa_storage/access_read.prime#L36)

### `/std/collections/soa_storage/soaColumns3ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns3ReadThird<T0, T1, T2>([Reference<SoaColumns3<T0, T1, T2>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:43`](../../../stdlib/std/collections/soa_storage/access_read.prime#L43)

### `/std/collections/soa_storage/soaColumns3Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns3Reserve<T0, T1, T2>([SoaColumns3<T0, T1, T2>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:302`](../../../stdlib/std/collections/soa_storage/geometry.prime#L302)

### `/std/collections/soa_storage/soaColumns3Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns3Write<T0, T1, T2>([SoaColumns3<T0, T1, T2>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:28`](../../../stdlib/std/collections/soa_storage/access_write.prime#L28)

### `/std/collections/soa_storage/soaColumns4Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns4Capacity<T0, T1, T2, T3>([Reference<SoaColumns4<T0, T1, T2, T3>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:140`](../../../stdlib/std/collections/soa_storage/geometry.prime#L140)

### `/std/collections/soa_storage/soaColumns4Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns4Clear<T0, T1, T2, T3>([SoaColumns4<T0, T1, T2, T3>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:886`](../../../stdlib/std/collections/soa_storage/mutation.prime#L886)

### `/std/collections/soa_storage/soaColumns4Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns4Count<T0, T1, T2, T3>([Reference<SoaColumns4<T0, T1, T2, T3>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:29`](../../../stdlib/std/collections/soa_storage/geometry.prime#L29)

### `/std/collections/soa_storage/soaColumns4New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns4New<T0, T1, T2, T3>() -> SoaColumns4<T0, T1, T2, T3>
```

Source: [`stdlib/std/collections/soa_storage.prime:952`](../../../stdlib/std/collections/soa_storage.prime#L952)

### `/std/collections/soa_storage/soaColumns4Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns4Push<T0, T1, T2, T3>([SoaColumns4<T0, T1, T2, T3>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:162`](../../../stdlib/std/collections/soa_storage/mutation.prime#L162)

### `/std/collections/soa_storage/soaColumns4ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns4ReadFirst<T0, T1, T2, T3>([Reference<SoaColumns4<T0, T1, T2, T3>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:50`](../../../stdlib/std/collections/soa_storage/access_read.prime#L50)

### `/std/collections/soa_storage/soaColumns4ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns4ReadFourth<T0, T1, T2, T3>([Reference<SoaColumns4<T0, T1, T2, T3>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:71`](../../../stdlib/std/collections/soa_storage/access_read.prime#L71)

### `/std/collections/soa_storage/soaColumns4ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns4ReadSecond<T0, T1, T2, T3>([Reference<SoaColumns4<T0, T1, T2, T3>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:57`](../../../stdlib/std/collections/soa_storage/access_read.prime#L57)

### `/std/collections/soa_storage/soaColumns4ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns4ReadThird<T0, T1, T2, T3>([Reference<SoaColumns4<T0, T1, T2, T3>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:64`](../../../stdlib/std/collections/soa_storage/access_read.prime#L64)

### `/std/collections/soa_storage/soaColumns4Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns4Reserve<T0, T1, T2, T3>([SoaColumns4<T0, T1, T2, T3>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:313`](../../../stdlib/std/collections/soa_storage/geometry.prime#L313)

### `/std/collections/soa_storage/soaColumns4Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns4Write<T0, T1, T2, T3>([SoaColumns4<T0, T1, T2, T3>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:43`](../../../stdlib/std/collections/soa_storage/access_write.prime#L43)

### `/std/collections/soa_storage/soaColumns5Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns5Capacity<T0, T1, T2, T3, T4>([Reference<SoaColumns5<T0, T1, T2, T3, T4>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:147`](../../../stdlib/std/collections/soa_storage/geometry.prime#L147)

### `/std/collections/soa_storage/soaColumns5Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns5Clear<T0, T1, T2, T3, T4>([SoaColumns5<T0, T1, T2, T3, T4>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:899`](../../../stdlib/std/collections/soa_storage/mutation.prime#L899)

### `/std/collections/soa_storage/soaColumns5Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns5Count<T0, T1, T2, T3, T4>([Reference<SoaColumns5<T0, T1, T2, T3, T4>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:36`](../../../stdlib/std/collections/soa_storage/geometry.prime#L36)

### `/std/collections/soa_storage/soaColumns5New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns5New<T0, T1, T2, T3, T4>() -> SoaColumns5<T0, T1, T2, T3, T4>
```

Source: [`stdlib/std/collections/soa_storage.prime:957`](../../../stdlib/std/collections/soa_storage.prime#L957)

### `/std/collections/soa_storage/soaColumns5Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns5Push<T0, T1, T2, T3, T4>([SoaColumns5<T0, T1, T2, T3, T4>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:195`](../../../stdlib/std/collections/soa_storage/mutation.prime#L195)

### `/std/collections/soa_storage/soaColumns5ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns5ReadFifth<T0, T1, T2, T3, T4>([Reference<SoaColumns5<T0, T1, T2, T3, T4>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:106`](../../../stdlib/std/collections/soa_storage/access_read.prime#L106)

### `/std/collections/soa_storage/soaColumns5ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns5ReadFirst<T0, T1, T2, T3, T4>([Reference<SoaColumns5<T0, T1, T2, T3, T4>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:78`](../../../stdlib/std/collections/soa_storage/access_read.prime#L78)

### `/std/collections/soa_storage/soaColumns5ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns5ReadFourth<T0, T1, T2, T3, T4>([Reference<SoaColumns5<T0, T1, T2, T3, T4>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:99`](../../../stdlib/std/collections/soa_storage/access_read.prime#L99)

### `/std/collections/soa_storage/soaColumns5ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns5ReadSecond<T0, T1, T2, T3, T4>([Reference<SoaColumns5<T0, T1, T2, T3, T4>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:85`](../../../stdlib/std/collections/soa_storage/access_read.prime#L85)

### `/std/collections/soa_storage/soaColumns5ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns5ReadThird<T0, T1, T2, T3, T4>([Reference<SoaColumns5<T0, T1, T2, T3, T4>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:92`](../../../stdlib/std/collections/soa_storage/access_read.prime#L92)

### `/std/collections/soa_storage/soaColumns5Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns5Reserve<T0, T1, T2, T3, T4>([SoaColumns5<T0, T1, T2, T3, T4>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:326`](../../../stdlib/std/collections/soa_storage/geometry.prime#L326)

### `/std/collections/soa_storage/soaColumns5Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns5Write<T0, T1, T2, T3, T4>([SoaColumns5<T0, T1, T2, T3, T4>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:61`](../../../stdlib/std/collections/soa_storage/access_write.prime#L61)

### `/std/collections/soa_storage/soaColumns6Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns6Capacity<T0, T1, T2, T3, T4, T5>([Reference<SoaColumns6<T0, T1, T2, T3, T4, T5>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:154`](../../../stdlib/std/collections/soa_storage/geometry.prime#L154)

### `/std/collections/soa_storage/soaColumns6Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns6Clear<T0, T1, T2, T3, T4, T5>([SoaColumns6<T0, T1, T2, T3, T4, T5>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:914`](../../../stdlib/std/collections/soa_storage/mutation.prime#L914)

### `/std/collections/soa_storage/soaColumns6Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns6Count<T0, T1, T2, T3, T4, T5>([Reference<SoaColumns6<T0, T1, T2, T3, T4, T5>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:43`](../../../stdlib/std/collections/soa_storage/geometry.prime#L43)

### `/std/collections/soa_storage/soaColumns6New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns6New<T0, T1, T2, T3, T4, T5>() -> SoaColumns6<T0, T1, T2, T3, T4, T5>
```

Source: [`stdlib/std/collections/soa_storage.prime:962`](../../../stdlib/std/collections/soa_storage.prime#L962)

### `/std/collections/soa_storage/soaColumns6Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns6Push<T0, T1, T2, T3, T4, T5>([SoaColumns6<T0, T1, T2, T3, T4, T5>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:232`](../../../stdlib/std/collections/soa_storage/mutation.prime#L232)

### `/std/collections/soa_storage/soaColumns6ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns6ReadFifth<T0, T1, T2, T3, T4, T5>([Reference<SoaColumns6<T0, T1, T2, T3, T4, T5>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:141`](../../../stdlib/std/collections/soa_storage/access_read.prime#L141)

### `/std/collections/soa_storage/soaColumns6ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns6ReadFirst<T0, T1, T2, T3, T4, T5>([Reference<SoaColumns6<T0, T1, T2, T3, T4, T5>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:113`](../../../stdlib/std/collections/soa_storage/access_read.prime#L113)

### `/std/collections/soa_storage/soaColumns6ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns6ReadFourth<T0, T1, T2, T3, T4, T5>([Reference<SoaColumns6<T0, T1, T2, T3, T4, T5>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:134`](../../../stdlib/std/collections/soa_storage/access_read.prime#L134)

### `/std/collections/soa_storage/soaColumns6ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns6ReadSecond<T0, T1, T2, T3, T4, T5>([Reference<SoaColumns6<T0, T1, T2, T3, T4, T5>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:120`](../../../stdlib/std/collections/soa_storage/access_read.prime#L120)

### `/std/collections/soa_storage/soaColumns6ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns6ReadSixth<T0, T1, T2, T3, T4, T5>([Reference<SoaColumns6<T0, T1, T2, T3, T4, T5>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:148`](../../../stdlib/std/collections/soa_storage/access_read.prime#L148)

### `/std/collections/soa_storage/soaColumns6ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns6ReadThird<T0, T1, T2, T3, T4, T5>([Reference<SoaColumns6<T0, T1, T2, T3, T4, T5>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:127`](../../../stdlib/std/collections/soa_storage/access_read.prime#L127)

### `/std/collections/soa_storage/soaColumns6Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns6Reserve<T0, T1, T2, T3, T4, T5>([SoaColumns6<T0, T1, T2, T3, T4, T5>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:342`](../../../stdlib/std/collections/soa_storage/geometry.prime#L342)

### `/std/collections/soa_storage/soaColumns6Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns6Write<T0, T1, T2, T3, T4, T5>([SoaColumns6<T0, T1, T2, T3, T4, T5>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:82`](../../../stdlib/std/collections/soa_storage/access_write.prime#L82)

### `/std/collections/soa_storage/soaColumns7Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns7Capacity<T0, T1, T2, T3, T4, T5, T6>([Reference<SoaColumns7<T0, T1, T2, T3, T4, T5, T6>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:161`](../../../stdlib/std/collections/soa_storage/geometry.prime#L161)

### `/std/collections/soa_storage/soaColumns7Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns7Clear<T0, T1, T2, T3, T4, T5, T6>([SoaColumns7<T0, T1, T2, T3, T4, T5, T6>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:931`](../../../stdlib/std/collections/soa_storage/mutation.prime#L931)

### `/std/collections/soa_storage/soaColumns7Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns7Count<T0, T1, T2, T3, T4, T5, T6>([Reference<SoaColumns7<T0, T1, T2, T3, T4, T5, T6>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:50`](../../../stdlib/std/collections/soa_storage/geometry.prime#L50)

### `/std/collections/soa_storage/soaColumns7New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns7New<T0, T1, T2, T3, T4, T5, T6>() -> SoaColumns7<T0, T1, T2, T3, T4, T5, T6>
```

Source: [`stdlib/std/collections/soa_storage.prime:967`](../../../stdlib/std/collections/soa_storage.prime#L967)

### `/std/collections/soa_storage/soaColumns7Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns7Push<T0, T1, T2, T3, T4, T5, T6>([SoaColumns7<T0, T1, T2, T3, T4, T5, T6>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:273`](../../../stdlib/std/collections/soa_storage/mutation.prime#L273)

### `/std/collections/soa_storage/soaColumns7ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns7ReadFifth<T0, T1, T2, T3, T4, T5, T6>([Reference<SoaColumns7<T0, T1, T2, T3, T4, T5, T6>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:187`](../../../stdlib/std/collections/soa_storage/access_read.prime#L187)

### `/std/collections/soa_storage/soaColumns7ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns7ReadFirst<T0, T1, T2, T3, T4, T5, T6>([Reference<SoaColumns7<T0, T1, T2, T3, T4, T5, T6>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:155`](../../../stdlib/std/collections/soa_storage/access_read.prime#L155)

### `/std/collections/soa_storage/soaColumns7ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns7ReadFourth<T0, T1, T2, T3, T4, T5, T6>([Reference<SoaColumns7<T0, T1, T2, T3, T4, T5, T6>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:179`](../../../stdlib/std/collections/soa_storage/access_read.prime#L179)

### `/std/collections/soa_storage/soaColumns7ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns7ReadSecond<T0, T1, T2, T3, T4, T5, T6>([Reference<SoaColumns7<T0, T1, T2, T3, T4, T5, T6>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:163`](../../../stdlib/std/collections/soa_storage/access_read.prime#L163)

### `/std/collections/soa_storage/soaColumns7ReadSeventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns7ReadSeventh<T0, T1, T2, T3, T4, T5, T6>([Reference<SoaColumns7<T0, T1, T2, T3, T4, T5, T6>>] values, [i32] index) -> T6
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:203`](../../../stdlib/std/collections/soa_storage/access_read.prime#L203)

### `/std/collections/soa_storage/soaColumns7ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns7ReadSixth<T0, T1, T2, T3, T4, T5, T6>([Reference<SoaColumns7<T0, T1, T2, T3, T4, T5, T6>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:195`](../../../stdlib/std/collections/soa_storage/access_read.prime#L195)

### `/std/collections/soa_storage/soaColumns7ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns7ReadThird<T0, T1, T2, T3, T4, T5, T6>([Reference<SoaColumns7<T0, T1, T2, T3, T4, T5, T6>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:171`](../../../stdlib/std/collections/soa_storage/access_read.prime#L171)

### `/std/collections/soa_storage/soaColumns7Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns7Reserve<T0, T1, T2, T3, T4, T5, T6>([SoaColumns7<T0, T1, T2, T3, T4, T5, T6>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:360`](../../../stdlib/std/collections/soa_storage/geometry.prime#L360)

### `/std/collections/soa_storage/soaColumns7Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns7Write<T0, T1, T2, T3, T4, T5, T6>([SoaColumns7<T0, T1, T2, T3, T4, T5, T6>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:106`](../../../stdlib/std/collections/soa_storage/access_write.prime#L106)

### `/std/collections/soa_storage/soaColumns8Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns8Capacity<T0, T1, T2, T3, T4, T5, T6, T7>([Reference<SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:168`](../../../stdlib/std/collections/soa_storage/geometry.prime#L168)

### `/std/collections/soa_storage/soaColumns8Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns8Clear<T0, T1, T2, T3, T4, T5, T6, T7>([SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:950`](../../../stdlib/std/collections/soa_storage/mutation.prime#L950)

### `/std/collections/soa_storage/soaColumns8Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns8Count<T0, T1, T2, T3, T4, T5, T6, T7>([Reference<SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:57`](../../../stdlib/std/collections/soa_storage/geometry.prime#L57)

### `/std/collections/soa_storage/soaColumns8New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns8New<T0, T1, T2, T3, T4, T5, T6, T7>() -> SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>
```

Source: [`stdlib/std/collections/soa_storage.prime:972`](../../../stdlib/std/collections/soa_storage.prime#L972)

### `/std/collections/soa_storage/soaColumns8Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns8Push<T0, T1, T2, T3, T4, T5, T6, T7>([SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:318`](../../../stdlib/std/collections/soa_storage/mutation.prime#L318)

### `/std/collections/soa_storage/soaColumns8ReadEighth`

`function` · `pure` · `effects(none)`

```prime
soaColumns8ReadEighth<T0, T1, T2, T3, T4, T5, T6, T7>([Reference<SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>>] values, [i32] index) -> T7
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:267`](../../../stdlib/std/collections/soa_storage/access_read.prime#L267)

### `/std/collections/soa_storage/soaColumns8ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns8ReadFifth<T0, T1, T2, T3, T4, T5, T6, T7>([Reference<SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:243`](../../../stdlib/std/collections/soa_storage/access_read.prime#L243)

### `/std/collections/soa_storage/soaColumns8ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns8ReadFirst<T0, T1, T2, T3, T4, T5, T6, T7>([Reference<SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:211`](../../../stdlib/std/collections/soa_storage/access_read.prime#L211)

### `/std/collections/soa_storage/soaColumns8ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns8ReadFourth<T0, T1, T2, T3, T4, T5, T6, T7>([Reference<SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:235`](../../../stdlib/std/collections/soa_storage/access_read.prime#L235)

### `/std/collections/soa_storage/soaColumns8ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns8ReadSecond<T0, T1, T2, T3, T4, T5, T6, T7>([Reference<SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:219`](../../../stdlib/std/collections/soa_storage/access_read.prime#L219)

### `/std/collections/soa_storage/soaColumns8ReadSeventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns8ReadSeventh<T0, T1, T2, T3, T4, T5, T6, T7>([Reference<SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>>] values, [i32] index) -> T6
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:259`](../../../stdlib/std/collections/soa_storage/access_read.prime#L259)

### `/std/collections/soa_storage/soaColumns8ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns8ReadSixth<T0, T1, T2, T3, T4, T5, T6, T7>([Reference<SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:251`](../../../stdlib/std/collections/soa_storage/access_read.prime#L251)

### `/std/collections/soa_storage/soaColumns8ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns8ReadThird<T0, T1, T2, T3, T4, T5, T6, T7>([Reference<SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:227`](../../../stdlib/std/collections/soa_storage/access_read.prime#L227)

### `/std/collections/soa_storage/soaColumns8Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns8Reserve<T0, T1, T2, T3, T4, T5, T6, T7>([SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:380`](../../../stdlib/std/collections/soa_storage/geometry.prime#L380)

### `/std/collections/soa_storage/soaColumns8Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns8Write<T0, T1, T2, T3, T4, T5, T6, T7>([SoaColumns8<T0, T1, T2, T3, T4, T5, T6, T7>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:133`](../../../stdlib/std/collections/soa_storage/access_write.prime#L133)

### `/std/collections/soa_storage/soaColumns9Capacity`

`function` · `pure` · `effects(none)`

```prime
soaColumns9Capacity<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:175`](../../../stdlib/std/collections/soa_storage/geometry.prime#L175)

### `/std/collections/soa_storage/soaColumns9Clear`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns9Clear<T0, T1, T2, T3, T4, T5, T6, T7, T8>([SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>, mut] values) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:971`](../../../stdlib/std/collections/soa_storage/mutation.prime#L971)

### `/std/collections/soa_storage/soaColumns9Count`

`function` · `pure` · `effects(none)`

```prime
soaColumns9Count<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values) -> i32
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:64`](../../../stdlib/std/collections/soa_storage/geometry.prime#L64)

### `/std/collections/soa_storage/soaColumns9New`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns9New<T0, T1, T2, T3, T4, T5, T6, T7, T8>() -> SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>
```

Source: [`stdlib/std/collections/soa_storage.prime:977`](../../../stdlib/std/collections/soa_storage.prime#L977)

### `/std/collections/soa_storage/soaColumns9Push`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns9Push<T0, T1, T2, T3, T4, T5, T6, T7, T8>([SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>, mut] values, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/mutation.prime:367`](../../../stdlib/std/collections/soa_storage/mutation.prime#L367)

### `/std/collections/soa_storage/soaColumns9ReadEighth`

`function` · `pure` · `effects(none)`

```prime
soaColumns9ReadEighth<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values, [i32] index) -> T7
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:331`](../../../stdlib/std/collections/soa_storage/access_read.prime#L331)

### `/std/collections/soa_storage/soaColumns9ReadFifth`

`function` · `pure` · `effects(none)`

```prime
soaColumns9ReadFifth<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values, [i32] index) -> T4
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:307`](../../../stdlib/std/collections/soa_storage/access_read.prime#L307)

### `/std/collections/soa_storage/soaColumns9ReadFirst`

`function` · `pure` · `effects(none)`

```prime
soaColumns9ReadFirst<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values, [i32] index) -> T0
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:275`](../../../stdlib/std/collections/soa_storage/access_read.prime#L275)

### `/std/collections/soa_storage/soaColumns9ReadFourth`

`function` · `pure` · `effects(none)`

```prime
soaColumns9ReadFourth<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values, [i32] index) -> T3
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:299`](../../../stdlib/std/collections/soa_storage/access_read.prime#L299)

### `/std/collections/soa_storage/soaColumns9ReadNinth`

`function` · `pure` · `effects(none)`

```prime
soaColumns9ReadNinth<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values, [i32] index) -> T8
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:339`](../../../stdlib/std/collections/soa_storage/access_read.prime#L339)

### `/std/collections/soa_storage/soaColumns9ReadSecond`

`function` · `pure` · `effects(none)`

```prime
soaColumns9ReadSecond<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values, [i32] index) -> T1
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:283`](../../../stdlib/std/collections/soa_storage/access_read.prime#L283)

### `/std/collections/soa_storage/soaColumns9ReadSeventh`

`function` · `pure` · `effects(none)`

```prime
soaColumns9ReadSeventh<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values, [i32] index) -> T6
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:323`](../../../stdlib/std/collections/soa_storage/access_read.prime#L323)

### `/std/collections/soa_storage/soaColumns9ReadSixth`

`function` · `pure` · `effects(none)`

```prime
soaColumns9ReadSixth<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values, [i32] index) -> T5
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:315`](../../../stdlib/std/collections/soa_storage/access_read.prime#L315)

### `/std/collections/soa_storage/soaColumns9ReadThird`

`function` · `pure` · `effects(none)`

```prime
soaColumns9ReadThird<T0, T1, T2, T3, T4, T5, T6, T7, T8>([Reference<SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>>] values, [i32] index) -> T2
```

Source: [`stdlib/std/collections/soa_storage/access_read.prime:291`](../../../stdlib/std/collections/soa_storage/access_read.prime#L291)

### `/std/collections/soa_storage/soaColumns9Reserve`

`function` · `pure` · `effects(heap_alloc)`

```prime
soaColumns9Reserve<T0, T1, T2, T3, T4, T5, T6, T7, T8>([SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>, mut] values, [i32] capacity) -> void
```

Source: [`stdlib/std/collections/soa_storage/geometry.prime:402`](../../../stdlib/std/collections/soa_storage/geometry.prime#L402)

### `/std/collections/soa_storage/soaColumns9Write`

`function` · `pure` · `effects(none)`

```prime
soaColumns9Write<T0, T1, T2, T3, T4, T5, T6, T7, T8>([SoaColumns9<T0, T1, T2, T3, T4, T5, T6, T7, T8>, mut] values, [i32] index, [T0, move] firstValue, [T1, move] secondValue, [T2, move] thirdValue, [T3, move] fourthValue, [T4, move] fifthValue, [T5, move] sixthValue, [T6, move] seventhValue, [T7, move] eighthValue, [T8, move] ninthValue) -> void
```

Source: [`stdlib/std/collections/soa_storage/access_write.prime:163`](../../../stdlib/std/collections/soa_storage/access_write.prime#L163)

### `/std/collections/soa_storage/soaFieldViewRead`

`function` · `pure` · `effects(none)`

```prime
soaFieldViewRead<T>([SoaFieldView<T>] values, [i32] index) -> T
```

Source: [`stdlib/std/collections/soa_storage.prime:400`](../../../stdlib/std/collections/soa_storage.prime#L400)

### `/std/collections/soa_storage/soaFieldViewRef`

`function` · `pure` · `effects(none)`

```prime
soaFieldViewRef<T>([SoaFieldView<T>] values, [i32] index) -> Reference<T>
```

Source: [`stdlib/std/collections/soa_storage.prime:405`](../../../stdlib/std/collections/soa_storage.prime#L405)

### `/std/collections/soa_storage/soaFieldViewSlotUnsafe`

`function` · `pure` · `effects(none)`

```prime
soaFieldViewSlotUnsafe<T>([SoaFieldView<T>] values, [i32] index) -> Pointer<uninitialized<T>>
```

Source: [`stdlib/std/collections/soa_storage.prime:389`](../../../stdlib/std/collections/soa_storage.prime#L389)

### `/std/collections/soa_storage/soaSupportedFieldCount`

`function` · `pure` · `effects(none)`

```prime
soaSupportedFieldCount<T>() -> i32
```

Source: [`stdlib/std/collections/soa_storage.prime:104`](../../../stdlib/std/collections/soa_storage.prime#L104)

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

### `/string/equal`

`function` · `pure` · `effects(none)`

```prime
equal([string] self, [string] other) -> bool
```

Source: [`stdlib/std/collections/equality.prime:34`](../../../stdlib/std/collections/equality.prime#L34)

### `/u64/equal`

`function` · `pure` · `effects(none)`

```prime
equal([u64] self, [u64] other) -> bool
```

Source: [`stdlib/std/collections/equality.prime:14`](../../../stdlib/std/collections/equality.prime#L14)
