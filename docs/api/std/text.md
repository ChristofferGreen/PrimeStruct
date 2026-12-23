# `/std/text`

[← API Reference Index](../README.md)

**90** public symbols (8 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/text/String` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/text/String/hash` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/String/opAt` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/String/opEqual` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/String/opGreaterEqual` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/String/opGreaterThan` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/String/opLessEqual` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/String/opLessThan` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/String/opNotEqual` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/String/opPlus` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/String/opPlusMany` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/String/slice` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/String/view` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/StringArena` | `struct` | `pure` | `effects(none)` |  |
| `/std/text/argumentText` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/beginStringArena` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/heapLiveBlocks` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/interner/Interner` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/text/interner/Symbol` | `struct` | `pure` | `effects(none)` |  |
| `/std/text/printString` | `function` | `touches_world` | `effects(io_out)` |  |
| `/std/text/printStringError` | `function` | `touches_world` | `effects(io_err)` |  |
| `/std/text/secret/Secret` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/text/secret/secretOf` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/setStringMemoryLimit` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/shared/SharedString` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/text/shared/sharedFrom` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringArenaBytes` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/stringArenaDepth` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/stringFilled` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFrom` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromBool` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromF32` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromF64` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromF64Fixed` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromF64Scientific` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromI32` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromI64` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromI64Radix` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromU64` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromU64Radix` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/stringFromValue` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/text/stringHeapAllocations` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/stringHeapBytesFree` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/stringHeapBytesInUse` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/stringHeapChunks` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/stringHeapLargeBlocks` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/stringHeapLargeBytes` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/stringWithCapacity` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/string_map/StringMap` | `struct` | `pure` | `effects(none)` |  |
| `/std/text/unicode/caseFoldText` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/unicode/equalsIgnoreCase` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/unicode/toLowerText` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/unicode/toUpperText` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/unicode_norm/graphemeCountOf` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/unicode_norm/graphemeLengthAt` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/unicode_norm/normalizeNfcText` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/unicode_norm/normalizeNfdText` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/unicode_norm/pointAt` | `function` | `pure` | `effects(none)` |  |
| `/std/text/unicode_norm/pointCount` | `function` | `pure` | `effects(none)` |  |
| `/std/text/unicode_norm/pushPoint` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/LiteralText` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/text/view/StringView` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/text/view/StringView/caseFold` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/StringView/equalsIgnoreCase` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/StringView/graphemeCount` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/view/StringView/graphemeLength` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/view/StringView/isNfc` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/StringView/normalizeNfc` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/StringView/normalizeNfd` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/StringView/opAt` | `method` | `pure` | `effects(none)` |  |
| `/std/text/view/StringView/opEqual` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/view/StringView/opGreaterEqual` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/view/StringView/opGreaterThan` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/view/StringView/opLessEqual` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/view/StringView/opLessThan` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/view/StringView/opNotEqual` | `method` | `touches_world` | `effects(none)` |  |
| `/std/text/view/StringView/opPlusMany` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/StringView/toLower` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/StringView/toUpper` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/appendText` | `function` | `touches_world` | `effects(file_read, file_write)` |  |
| `/std/text/view/appendView` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/formatText` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/joinWith` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/text/view/literalTextOf` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/view/printView` | `function` | `touches_world` | `effects(io_out)` |  |
| `/std/text/view/printViewError` | `function` | `touches_world` | `effects(io_err)` |  |
| `/std/text/view/readTextInto` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |
| `/std/text/view/textOf` | `function` | `touches_world` | `effects(none)` |  |
| `/std/text/view/viewFollowedByNul` | `function` | `pure` | `effects(none)` |  |
| `/std/text/view/writeText` | `function` | `touches_world` | `effects(file_read, file_write)` |  |

## Structs

### `/std/text/String`

`struct` · `touches_world` · `effects(none)`

```prime
struct String
```

| Field | Type / Default |
| --- | --- |
| `ownsData` | `[bool, mut] {false}` |
| `Copy` | `[mut, effects(heap_alloc)] ([Reference<Self>] other) {` |
| `Destroy` | `[mut, effects(heap_alloc)] () {` |
| `Move` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `adoptBlock` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([Pointer<u8>] block) {}` |
| `append` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([string] text) {}` |
| `appendBool` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([bool] value) {}` |
| `appendBytes` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([Pointer<u8>] source, [i32] amount) {}` |
| `appendDigits` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([u64] magnitude, [i32] radix, [bool] negative) {}` |
| `appendF32` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([f32] value) {}` |
| `appendF64` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([f64] value) {}` |
| `appendF64Fixed` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([f64] value, [i32] precision) {}` |
| `appendF64Scientific` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([f64] value, [i32] precision) {}` |
| `appendF64Style` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([f64] value, [i32] style, [i32] precision) {}` |
| `appendFilled` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] times, [u8] value) {}` |
| `appendI64` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i64] value) {}` |
| `appendI64Radix` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i64] value, [i32] radix) {}` |
| `appendString` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([Reference<Self>] other) {}` |
| `appendU64` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([u64] value) {}` |
| `appendU64Radix` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([u64] value, [i32] radix) {}` |
| `assignFilled` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] times, [u8] value) {}` |
| `back` | `[effects(none), return<u8>, imported(string)] () {}` |
| `byteAt` | `[effects(none), return<u8>, imported(string)] ([i32] index) {}` |
| `capacity` | `[effects(none), return<i32>, imported(string)] () {}` |
| `clear` | `[mut, effects(none), return<void>, imported(string)] () {}` |
| `count` | `[effects(none), return<i32>, imported(string)] () {}` |
| `empty` | `[effects(none), return<bool>, imported(string)] () {}` |
| `equalsText` | `[effects(none), return<bool>, imported(string)] ([string] text) {}` |
| `erase` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] start, [i32] end) {}` |
| `front` | `[effects(none), return<u8>, imported(string)] () {}` |
| `growFor` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] extra) {}` |
| `growTo` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] extra) {}` |
| `insert` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] position, [string] text) {}` |
| `insertByte` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] position, [u8] value) {}` |
| `insertFilled` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] position, [i32] times, [u8] value) {}` |
| `moveToBlock` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] capacityWanted) {}` |
| `openGap` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] position, [i32] extra) {}` |
| `pop` | `[mut, effects(none), return<i32>, imported(string)] () {}` |
| `popByte` | `[mut, effects(none), return<void>, imported(string)] () {}` |
| `pushByte` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([u8] value) {}` |
| `pushCodePoint` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] point) {}` |
| `replace` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] start, [i32] end, [string] text) {}` |
| `replaceFilled` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] start, [i32] end, [i32] times, [u8] value) {}` |
| `reserve` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] capacityWanted) {}` |
| `resize` | `[mut, effects(heap_alloc), return<void>, imported(string)] ([i32] newCount, [u8] value) {}` |
| `shrinkToFit` | `[mut, effects(heap_alloc), return<void>, imported(string)] () {}` |
| `substr` | `[effects(heap_alloc), return</std/text/String>, imported(string)] ([i32] start, [i32] end) {}` |
| `swap` | `[mut, effects(none), return<void>, imported(string)] ([Reference<Self>] other) {}` |
| `terminator` | `[effects(none), return<u8>, imported(string)] () {}` |
| `tryReserve` | `[mut, effects(heap_alloc), return<bool>, imported(string)] ([i32] capacityWanted) {}` |

Source: [`stdlib/std/text/string.prime:172`](../../../stdlib/std/text/string.prime#L172)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `hash` | `touches_world` | `effects(none)` |  |
| `opAt` | `touches_world` | `effects(none)` |  |
| `opEqual` | `touches_world` | `effects(none)` |  |
| `opGreaterEqual` | `touches_world` | `effects(none)` |  |
| `opGreaterThan` | `touches_world` | `effects(none)` |  |
| `opLessEqual` | `touches_world` | `effects(none)` |  |
| `opLessThan` | `touches_world` | `effects(none)` |  |
| `opNotEqual` | `touches_world` | `effects(none)` |  |
| `opPlus` | `touches_world` | `effects(heap_alloc)` |  |
| `opPlusMany` | `touches_world` | `effects(heap_alloc)` |  |
| `slice` | `touches_world` | `effects(none)` |  |
| `view` | `touches_world` | `effects(none)` |  |

- **`hash`** (`/std/text/String/hash`)

  ```prime
  hash([/std/text/String] self) -> u64
  ```

  Source: [`stdlib/std/text/view.prime:852`](../../../stdlib/std/text/view.prime#L852)

- **`opAt`** (`/std/text/String/opAt`)

  ```prime
  opAt([/std/text/String] self, [i32] index) -> u8
  ```

  Source: [`stdlib/std/text/view.prime:941`](../../../stdlib/std/text/view.prime#L941)

- **`opEqual`** (`/std/text/String/opEqual`)

  ```prime
  opEqual([/std/text/String] self, [/std/text/String] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:905`](../../../stdlib/std/text/view.prime#L905)

- **`opGreaterEqual`** (`/std/text/String/opGreaterEqual`)

  ```prime
  opGreaterEqual([/std/text/String] self, [/std/text/String] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:935`](../../../stdlib/std/text/view.prime#L935)

- **`opGreaterThan`** (`/std/text/String/opGreaterThan`)

  ```prime
  opGreaterThan([/std/text/String] self, [/std/text/String] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:929`](../../../stdlib/std/text/view.prime#L929)

- **`opLessEqual`** (`/std/text/String/opLessEqual`)

  ```prime
  opLessEqual([/std/text/String] self, [/std/text/String] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:923`](../../../stdlib/std/text/view.prime#L923)

- **`opLessThan`** (`/std/text/String/opLessThan`)

  ```prime
  opLessThan([/std/text/String] self, [/std/text/String] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:917`](../../../stdlib/std/text/view.prime#L917)

- **`opNotEqual`** (`/std/text/String/opNotEqual`)

  ```prime
  opNotEqual([/std/text/String] self, [/std/text/String] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:911`](../../../stdlib/std/text/view.prime#L911)

- **`opPlus`** (`/std/text/String/opPlus`)

  ```prime
  opPlus([/std/text/String] self, [/std/text/String] other) -> /std/text/String
  ```

  Source: [`stdlib/std/text/view.prime:859`](../../../stdlib/std/text/view.prime#L859)

- **`opPlusMany`** (`/std/text/String/opPlusMany`)

  ```prime
  opPlusMany([/std/text/String] self, [args</std/text/view/StringView>] parts) -> /std/text/String
  ```

  Source: [`stdlib/std/text/view.prime:871`](../../../stdlib/std/text/view.prime#L871)

- **`slice`** (`/std/text/String/slice`)

  ```prime
  slice([/std/text/String] self, [i32] start, [i32] end) -> /std/text/view/StringView
  ```

  Source: [`stdlib/std/text/view.prime:846`](../../../stdlib/std/text/view.prime#L846)

- **`view`** (`/std/text/String/view`)

  ```prime
  view([/std/text/String] self) -> /std/text/view/StringView
  ```

  Source: [`stdlib/std/text/view.prime:841`](../../../stdlib/std/text/view.prime#L841)

### `/std/text/StringArena`

`struct` · `pure` · `effects(none)`

```prime
struct StringArena
```

| Field | Type / Default |
| --- | --- |
| `Destroy` | `[effects(none)] () {` |

Source: [`stdlib/std/text/string.prime:903`](../../../stdlib/std/text/string.prime#L903)

### `/std/text/interner/Interner`

`struct` · `touches_world` · `effects(none)`

```prime
struct Interner
```

| Field | Type / Default |
| --- | --- |
| `names` | `[/std/text/string_map/StringMap<i32>, mut] {/std/text/string_map/StringMap<i32>{}}` |

Source: [`stdlib/std/text/interner.prime:37`](../../../stdlib/std/text/interner.prime#L37)

### `/std/text/interner/Symbol`

`struct` · `pure` · `effects(none)`

```prime
struct Symbol
```

Source: [`stdlib/std/text/interner.prime:16`](../../../stdlib/std/text/interner.prime#L16)

### `/std/text/secret/Secret`

`struct` · `touches_world` · `effects(none)`

```prime
struct Secret
```

| Field | Type / Default |
| --- | --- |
| `Destroy` | `[mut, effects(heap_alloc)] () {` |
| `count` | `[effects(none), return<i32>, imported(secret)] () {}` |
| `empty` | `[effects(none), return<bool>, imported(secret)] () {}` |
| `equalsConstantTime` | `[effects(none), return<bool>, imported(secret)] ([/std/text/secret/Secret] other) {}` |
| `equalsViewConstantTime` | `[effects(none), return<bool>, imported(secret)] ([/std/text/view/StringView] other) {}` |
| `fill` | `[mut, effects(heap_alloc), return<void>, imported(secret)] ([/std/text/view/StringView] source) {}` |
| `reveal` | `[effects(none), return</std/text/view/StringView>, imported(secret)] () {}` |

Source: [`stdlib/std/text/secret.prime:32`](../../../stdlib/std/text/secret.prime#L32)

### `/std/text/shared/SharedString`

`struct` · `touches_world` · `effects(none)`

```prime
struct SharedString
```

| Field | Type / Default |
| --- | --- |
| `Copy` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `Destroy` | `[mut, effects(heap_alloc)] () {` |
| `Move` | `[mut, effects(none)] ([Reference<Self>] other) {` |
| `count` | `[effects(none), return<i32>, imported(shared)] () {}` |
| `empty` | `[effects(none), return<bool>, imported(shared)] () {}` |
| `fill` | `[mut, effects(heap_alloc), return<void>, imported(shared)] ([/std/text/view/StringView] source) {}` |
| `owners` | `[effects(none), return<i32>, imported(shared)] () {}` |
| `view` | `[effects(none), return</std/text/view/StringView>, imported(shared)] () {}` |

Source: [`stdlib/std/text/shared.prime:18`](../../../stdlib/std/text/shared.prime#L18)

### `/std/text/string_map/StringMap`

`struct` · `pure` · `effects(none)`

```prime
struct StringMap<V>
```

| Field | Type / Default |
| --- | --- |
| `pool` | `[String, mut] {String{}}` |
| `offsets` | `[Vector<i32>, mut] {vector<i32>()}` |
| `lengths` | `[Vector<i32>, mut] {vector<i32>()}` |
| `hashes` | `[Vector<u64>, mut] {vector<u64>()}` |
| `values` | `[Vector<V>, mut] {vector<V>()}` |
| `table` | `[Vector<i32>, mut] {vector<i32>()}` |
| `seed` | `[u64, mut] {0u64}` |
| `garbage` | `[i32, mut] {0i32}` |
| `count` | `[return<i32>, effects(none)] () {` |
| `empty` | `[return<bool>, effects(none)] () {` |
| `keyAt` | `[return</std/text/view/StringView>, effects(none)] ([i32] index) {` |
| `valueAt` | `[return<V>, effects(none)] ([i32] index) {` |
| `setSeed` | `[mut, effects(none)] ([u64] newSeed) {` |
| `homeSlot` | `[return<i32>, effects(none)] ([u64] hash) {` |
| `nextSlot` | `[return<i32>, effects(none)] ([i32] slot) {` |
| `setTable` | `[mut, effects(none)] ([i32] slot, [i32] entry) {` |
| `entryHolds` | `[return<bool>, effects(none)] ([i32] entry, [/std/text/view/StringView] key) {` |
| `findSlot` | `[return<i32>, effects(none)] ([/std/text/view/StringView] key, [u64] hash) {` |
| `indexOf` | `[return<i32>, effects(none)] ([/std/text/view/StringView] key) {` |
| `contains` | `[return<bool>, effects(none)] ([/std/text/view/StringView] key) {` |
| `at` | `[return<V>, effects(none)] ([/std/text/view/StringView] key) {` |
| `getOr` | `[return<V>, effects(none)] ([/std/text/view/StringView] key, [V] fallback) {` |
| `tryGet` | `[return<bool>, effects(none)] ([/std/text/view/StringView] key, [V, mut] out) {` |
| `placeEntry` | `[mut, effects(none)] ([i32] entry) {` |
| `rebuildTable` | `[mut, effects(heap_alloc)] ([i32] cap) {` |
| `storeValue` | `[mut, effects(none)] ([i32] index, [V] value) {` |
| `insert` | `[mut, effects(heap_alloc)] ([/std/text/view/StringView] key, [V] value) {` |
| `removeSlot` | `[mut, effects(none)] ([i32] start) {` |
| `erase` | `[mut, effects(heap_alloc), return<bool>] ([/std/text/view/StringView] key) {` |
| `compact` | `[mut, effects(heap_alloc)] () {` |
| `clear` | `[mut, effects(heap_alloc)] () {` |

Source: [`stdlib/std/text/string_map.prime:20`](../../../stdlib/std/text/string_map.prime#L20)

### `/std/text/view/LiteralText`

`struct` · `touches_world` · `effects(none)`

```prime
struct LiteralText
```

Source: [`stdlib/std/text/view.prime:664`](../../../stdlib/std/text/view.prime#L664)

### `/std/text/view/StringView`

`struct` · `touches_world` · `effects(none)`

```prime
struct StringView
```

Source: [`stdlib/std/text/view.prime:58`](../../../stdlib/std/text/view.prime#L58)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `caseFold` | `touches_world` | `effects(heap_alloc)` |  |
| `equalsIgnoreCase` | `touches_world` | `effects(heap_alloc)` |  |
| `graphemeCount` | `touches_world` | `effects(none)` |  |
| `graphemeLength` | `touches_world` | `effects(none)` |  |
| `isNfc` | `touches_world` | `effects(heap_alloc)` |  |
| `normalizeNfc` | `touches_world` | `effects(heap_alloc)` |  |
| `normalizeNfd` | `touches_world` | `effects(heap_alloc)` |  |
| `opAt` | `pure` | `effects(none)` |  |
| `opEqual` | `touches_world` | `effects(none)` |  |
| `opGreaterEqual` | `touches_world` | `effects(none)` |  |
| `opGreaterThan` | `touches_world` | `effects(none)` |  |
| `opLessEqual` | `touches_world` | `effects(none)` |  |
| `opLessThan` | `touches_world` | `effects(none)` |  |
| `opNotEqual` | `touches_world` | `effects(none)` |  |
| `opPlusMany` | `touches_world` | `effects(heap_alloc)` |  |
| `toLower` | `touches_world` | `effects(heap_alloc)` |  |
| `toUpper` | `touches_world` | `effects(heap_alloc)` |  |

- **`caseFold`** (`/std/text/view/StringView/caseFold`)

  ```prime
  caseFold([/std/text/view/StringView] self) -> /std/text/String
  ```

  Source: [`stdlib/std/text/unicode.prime:102`](../../../stdlib/std/text/unicode.prime#L102)

- **`equalsIgnoreCase`** (`/std/text/view/StringView/equalsIgnoreCase`)

  ```prime
  equalsIgnoreCase([/std/text/view/StringView] self, [/std/text/view/StringView] other) -> bool
  ```

  Source: [`stdlib/std/text/unicode.prime:107`](../../../stdlib/std/text/unicode.prime#L107)

- **`graphemeCount`** (`/std/text/view/StringView/graphemeCount`)

  ```prime
  graphemeCount([/std/text/view/StringView] self) -> i32
  ```

  Source: [`stdlib/std/text/unicode_norm.prime:378`](../../../stdlib/std/text/unicode_norm.prime#L378)

- **`graphemeLength`** (`/std/text/view/StringView/graphemeLength`)

  ```prime
  graphemeLength([/std/text/view/StringView] self, [i32] offset) -> i32
  ```

  Source: [`stdlib/std/text/unicode_norm.prime:383`](../../../stdlib/std/text/unicode_norm.prime#L383)

- **`isNfc`** (`/std/text/view/StringView/isNfc`)

  ```prime
  isNfc([/std/text/view/StringView] self) -> bool
  ```

  Source: [`stdlib/std/text/unicode_norm.prime:372`](../../../stdlib/std/text/unicode_norm.prime#L372)

- **`normalizeNfc`** (`/std/text/view/StringView/normalizeNfc`)

  ```prime
  normalizeNfc([/std/text/view/StringView] self) -> /std/text/String
  ```

  Source: [`stdlib/std/text/unicode_norm.prime:362`](../../../stdlib/std/text/unicode_norm.prime#L362)

- **`normalizeNfd`** (`/std/text/view/StringView/normalizeNfd`)

  ```prime
  normalizeNfd([/std/text/view/StringView] self) -> /std/text/String
  ```

  Source: [`stdlib/std/text/unicode_norm.prime:367`](../../../stdlib/std/text/unicode_norm.prime#L367)

- **`opAt`** (`/std/text/view/StringView/opAt`)

  ```prime
  opAt([/std/text/view/StringView] self, [i32] index) -> u8
  ```

  Source: [`stdlib/std/text/view.prime:982`](../../../stdlib/std/text/view.prime#L982)

- **`opEqual`** (`/std/text/view/StringView/opEqual`)

  ```prime
  opEqual([/std/text/view/StringView] self, [/std/text/view/StringView] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:946`](../../../stdlib/std/text/view.prime#L946)

- **`opGreaterEqual`** (`/std/text/view/StringView/opGreaterEqual`)

  ```prime
  opGreaterEqual([/std/text/view/StringView] self, [/std/text/view/StringView] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:976`](../../../stdlib/std/text/view.prime#L976)

- **`opGreaterThan`** (`/std/text/view/StringView/opGreaterThan`)

  ```prime
  opGreaterThan([/std/text/view/StringView] self, [/std/text/view/StringView] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:970`](../../../stdlib/std/text/view.prime#L970)

- **`opLessEqual`** (`/std/text/view/StringView/opLessEqual`)

  ```prime
  opLessEqual([/std/text/view/StringView] self, [/std/text/view/StringView] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:964`](../../../stdlib/std/text/view.prime#L964)

- **`opLessThan`** (`/std/text/view/StringView/opLessThan`)

  ```prime
  opLessThan([/std/text/view/StringView] self, [/std/text/view/StringView] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:958`](../../../stdlib/std/text/view.prime#L958)

- **`opNotEqual`** (`/std/text/view/StringView/opNotEqual`)

  ```prime
  opNotEqual([/std/text/view/StringView] self, [/std/text/view/StringView] other) -> bool
  ```

  Source: [`stdlib/std/text/view.prime:952`](../../../stdlib/std/text/view.prime#L952)

- **`opPlusMany`** (`/std/text/view/StringView/opPlusMany`)

  ```prime
  opPlusMany([/std/text/view/StringView] self, [args</std/text/view/StringView>] parts) -> /std/text/String
  ```

  Source: [`stdlib/std/text/view.prime:889`](../../../stdlib/std/text/view.prime#L889)

- **`toLower`** (`/std/text/view/StringView/toLower`)

  ```prime
  toLower([/std/text/view/StringView] self) -> /std/text/String
  ```

  Source: [`stdlib/std/text/unicode.prime:92`](../../../stdlib/std/text/unicode.prime#L92)

- **`toUpper`** (`/std/text/view/StringView/toUpper`)

  ```prime
  toUpper([/std/text/view/StringView] self) -> /std/text/String
  ```

  Source: [`stdlib/std/text/unicode.prime:97`](../../../stdlib/std/text/unicode.prime#L97)

## Free Functions

### `/std/text/argumentText`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
argumentText([i32] index) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:848`](../../../stdlib/std/text/string.prime#L848)

### `/std/text/beginStringArena`

`function` · `touches_world` · `effects(none)`

```prime
beginStringArena() -> /std/text/StringArena
```

Source: [`stdlib/std/text/string.prime:913`](../../../stdlib/std/text/string.prime#L913)

### `/std/text/heapLiveBlocks`

`function` · `touches_world` · `effects(none)`

```prime
heapLiveBlocks() -> i32
```

Source: [`stdlib/std/text/string.prime:888`](../../../stdlib/std/text/string.prime#L888)

### `/std/text/printString`

`function` · `touches_world` · `effects(io_out)`

```prime
printString([/std/text/String] text, [bool] newline) -> void
```

Source: [`stdlib/std/text/string.prime:941`](../../../stdlib/std/text/string.prime#L941)

### `/std/text/printStringError`

`function` · `touches_world` · `effects(io_err)`

```prime
printStringError([/std/text/String] text, [bool] newline) -> void
```

Source: [`stdlib/std/text/string.prime:950`](../../../stdlib/std/text/string.prime#L950)

### `/std/text/secret/secretOf`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
secretOf([/std/text/view/StringView] text) -> /std/text/secret/Secret
```

Source: [`stdlib/std/text/secret.prime:76`](../../../stdlib/std/text/secret.prime#L76)

### `/std/text/setStringMemoryLimit`

`function` · `touches_world` · `effects(none)`

```prime
setStringMemoryLimit([u64] bytes) -> void
```

Source: [`stdlib/std/text/string.prime:930`](../../../stdlib/std/text/string.prime#L930)

### `/std/text/shared/sharedFrom`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
sharedFrom([/std/text/view/StringView] text) -> /std/text/shared/SharedString
```

Source: [`stdlib/std/text/shared.prime:122`](../../../stdlib/std/text/shared.prime#L122)

### `/std/text/stringArenaBytes`

`function` · `touches_world` · `effects(none)`

```prime
stringArenaBytes() -> u64
```

Source: [`stdlib/std/text/string.prime:925`](../../../stdlib/std/text/string.prime#L925)

### `/std/text/stringArenaDepth`

`function` · `touches_world` · `effects(none)`

```prime
stringArenaDepth() -> i32
```

Source: [`stdlib/std/text/string.prime:920`](../../../stdlib/std/text/string.prime#L920)

### `/std/text/stringFilled`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFilled([i32] times, [u8] value) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:801`](../../../stdlib/std/text/string.prime#L801)

### `/std/text/stringFrom`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFrom([string] text) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:809`](../../../stdlib/std/text/string.prime#L809)

### `/std/text/stringFromBool`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFromBool([bool] value) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:765`](../../../stdlib/std/text/string.prime#L765)

### `/std/text/stringFromF32`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFromF32([f32] value) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:779`](../../../stdlib/std/text/string.prime#L779)

### `/std/text/stringFromF64`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFromF64([f64] value) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:772`](../../../stdlib/std/text/string.prime#L772)

### `/std/text/stringFromF64Fixed`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFromF64Fixed([f64] value, [i32] precision) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:786`](../../../stdlib/std/text/string.prime#L786)

### `/std/text/stringFromF64Scientific`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFromF64Scientific([f64] value, [i32] precision) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:793`](../../../stdlib/std/text/string.prime#L793)

### `/std/text/stringFromI32`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFromI32([i32] value) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:730`](../../../stdlib/std/text/string.prime#L730)

### `/std/text/stringFromI64`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFromI64([i64] value) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:737`](../../../stdlib/std/text/string.prime#L737)

### `/std/text/stringFromI64Radix`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFromI64Radix([i64] value, [i32] radix) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:751`](../../../stdlib/std/text/string.prime#L751)

### `/std/text/stringFromU64`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFromU64([u64] value) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:744`](../../../stdlib/std/text/string.prime#L744)

### `/std/text/stringFromU64Radix`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringFromU64Radix([u64] value, [i32] radix) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:758`](../../../stdlib/std/text/string.prime#L758)

### `/std/text/stringFromValue`

`function` · `pure` · `effects(heap_alloc)`

```prime
stringFromValue<T>([T] value) -> String
```

Source: [`stdlib/std/text/string.prime:817`](../../../stdlib/std/text/string.prime#L817)

### `/std/text/stringHeapAllocations`

`function` · `touches_world` · `effects(none)`

```prime
stringHeapAllocations() -> u64
```

Source: [`stdlib/std/text/string.prime:894`](../../../stdlib/std/text/string.prime#L894)

### `/std/text/stringHeapBytesFree`

`function` · `touches_world` · `effects(none)`

```prime
stringHeapBytesFree() -> u64
```

Source: [`stdlib/std/text/string.prime:871`](../../../stdlib/std/text/string.prime#L871)

### `/std/text/stringHeapBytesInUse`

`function` · `touches_world` · `effects(none)`

```prime
stringHeapBytesInUse() -> u64
```

Source: [`stdlib/std/text/string.prime:866`](../../../stdlib/std/text/string.prime#L866)

### `/std/text/stringHeapChunks`

`function` · `touches_world` · `effects(none)`

```prime
stringHeapChunks() -> i32
```

Source: [`stdlib/std/text/string.prime:861`](../../../stdlib/std/text/string.prime#L861)

### `/std/text/stringHeapLargeBlocks`

`function` · `touches_world` · `effects(none)`

```prime
stringHeapLargeBlocks() -> i32
```

Source: [`stdlib/std/text/string.prime:876`](../../../stdlib/std/text/string.prime#L876)

### `/std/text/stringHeapLargeBytes`

`function` · `touches_world` · `effects(none)`

```prime
stringHeapLargeBytes() -> u64
```

Source: [`stdlib/std/text/string.prime:881`](../../../stdlib/std/text/string.prime#L881)

### `/std/text/stringWithCapacity`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
stringWithCapacity([i32] capacityWanted) -> /std/text/String
```

Source: [`stdlib/std/text/string.prime:853`](../../../stdlib/std/text/string.prime#L853)

### `/std/text/unicode/caseFoldText`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
caseFoldText([/std/text/view/StringView] text) -> /std/text/String
```

Source: [`stdlib/std/text/unicode.prime:86`](../../../stdlib/std/text/unicode.prime#L86)

### `/std/text/unicode/equalsIgnoreCase`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
equalsIgnoreCase([/std/text/view/StringView] left, [/std/text/view/StringView] right) -> bool
```

Source: [`stdlib/std/text/unicode.prime:113`](../../../stdlib/std/text/unicode.prime#L113)

### `/std/text/unicode/toLowerText`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
toLowerText([/std/text/view/StringView] text) -> /std/text/String
```

Source: [`stdlib/std/text/unicode.prime:76`](../../../stdlib/std/text/unicode.prime#L76)

### `/std/text/unicode/toUpperText`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
toUpperText([/std/text/view/StringView] text) -> /std/text/String
```

Source: [`stdlib/std/text/unicode.prime:81`](../../../stdlib/std/text/unicode.prime#L81)

### `/std/text/unicode_norm/graphemeCountOf`

`function` · `touches_world` · `effects(none)`

```prime
graphemeCountOf([/std/text/view/StringView] text) -> i32
```

Source: [`stdlib/std/text/unicode_norm.prime:350`](../../../stdlib/std/text/unicode_norm.prime#L350)

### `/std/text/unicode_norm/graphemeLengthAt`

`function` · `touches_world` · `effects(none)`

```prime
graphemeLengthAt([/std/text/view/StringView] text, [i32] offset) -> i32
```

Source: [`stdlib/std/text/unicode_norm.prime:282`](../../../stdlib/std/text/unicode_norm.prime#L282)

### `/std/text/unicode_norm/normalizeNfcText`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
normalizeNfcText([/std/text/view/StringView] text) -> /std/text/String
```

Source: [`stdlib/std/text/unicode_norm.prime:238`](../../../stdlib/std/text/unicode_norm.prime#L238)

### `/std/text/unicode_norm/normalizeNfdText`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
normalizeNfdText([/std/text/view/StringView] text) -> /std/text/String
```

Source: [`stdlib/std/text/unicode_norm.prime:232`](../../../stdlib/std/text/unicode_norm.prime#L232)

### `/std/text/unicode_norm/pointAt`

`function` · `pure` · `effects(none)`

```prime
pointAt([/std/text/String] buffer, [i32] index) -> i32
```

Source: [`stdlib/std/text/unicode_norm.prime:71`](../../../stdlib/std/text/unicode_norm.prime#L71)

### `/std/text/unicode_norm/pointCount`

`function` · `pure` · `effects(none)`

```prime
pointCount([/std/text/String] buffer) -> i32
```

Source: [`stdlib/std/text/unicode_norm.prime:66`](../../../stdlib/std/text/unicode_norm.prime#L66)

### `/std/text/unicode_norm/pushPoint`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
pushPoint([/std/text/String, mut] buffer, [i32] point) -> void
```

Source: [`stdlib/std/text/unicode_norm.prime:77`](../../../stdlib/std/text/unicode_norm.prime#L77)

### `/std/text/view/appendText`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
appendText([/std/text/view/StringView] path, [/std/text/view/StringView] text) -> i32
```

Source: [`stdlib/std/text/view.prime:736`](../../../stdlib/std/text/view.prime#L736)

### `/std/text/view/appendView`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
appendView([/std/text/String, mut] out, [/std/text/view/StringView] other) -> void
```

Source: [`stdlib/std/text/view.prime:988`](../../../stdlib/std/text/view.prime#L988)

### `/std/text/view/formatText`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
formatText([/std/text/view/StringView] pattern, [args</std/text/view/StringView>] values) -> /std/text/String
```

Source: [`stdlib/std/text/view.prime:765`](../../../stdlib/std/text/view.prime#L765)

### `/std/text/view/joinWith`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
joinWith([/std/text/view/StringView] separator, [args</std/text/view/StringView>] parts) -> /std/text/String
```

Source: [`stdlib/std/text/view.prime:742`](../../../stdlib/std/text/view.prime#L742)

### `/std/text/view/literalTextOf`

`function` · `touches_world` · `effects(none)`

```prime
literalTextOf([string] text) -> /std/text/view/LiteralText
```

Source: [`stdlib/std/text/view.prime:675`](../../../stdlib/std/text/view.prime#L675)

### `/std/text/view/printView`

`function` · `touches_world` · `effects(io_out)`

```prime
printView([/std/text/view/StringView] text, [bool] newline) -> void
```

Source: [`stdlib/std/text/view.prime:994`](../../../stdlib/std/text/view.prime#L994)

### `/std/text/view/printViewError`

`function` · `touches_world` · `effects(io_err)`

```prime
printViewError([/std/text/view/StringView] text, [bool] newline) -> void
```

Source: [`stdlib/std/text/view.prime:1003`](../../../stdlib/std/text/view.prime#L1003)

### `/std/text/view/readTextInto`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
readTextInto([/std/text/view/StringView] path, [/std/text/String, mut] out) -> i32
```

Source: [`stdlib/std/text/view.prime:704`](../../../stdlib/std/text/view.prime#L704)

### `/std/text/view/textOf`

`function` · `touches_world` · `effects(none)`

```prime
textOf([string] text) -> /std/text/view/StringView
```

Source: [`stdlib/std/text/view.prime:655`](../../../stdlib/std/text/view.prime#L655)

### `/std/text/view/viewFollowedByNul`

`function` · `pure` · `effects(none)`

```prime
viewFollowedByNul([/std/text/view/StringView] text) -> bool
```

Source: [`stdlib/std/text/view.prime:1014`](../../../stdlib/std/text/view.prime#L1014)

### `/std/text/view/writeText`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
writeText([/std/text/view/StringView] path, [/std/text/view/StringView] text) -> i32
```

Source: [`stdlib/std/text/view.prime:730`](../../../stdlib/std/text/view.prime#L730)
