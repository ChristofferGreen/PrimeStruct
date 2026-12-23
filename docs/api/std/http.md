# `/std/http`

[← API Reference Index](../README.md)

**23** public symbols (11 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/http/Request` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/http/Response` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/http/files/content_type_for` | `function` | `touches_world` | `effects(none)` |  |
| `/std/http/files/safe_relative_path` | `function` | `pure` | `effects(none)` |  |
| `/std/http/files/serve_file` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |
| `/std/http/parseRequest` | `function` | `touches_world` | `effects(none)` |  |
| `/std/http/parseRequestBytes` | `function` | `touches_world` | `effects(none)` |  |
| `/std/http/reasonPhrase` | `function` | `pure` | `effects(none)` |  |
| `/std/http/server/ServeError` | `struct` | `pure` | `effects(none)` |  |
| `/std/http/server/ServeError/why` | `method` | `pure` | `effects(none)` |  |
| `/std/http/server/ServerConfig` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/http/server/serve` | `function` | `pure` | `effects(file_read, heap_alloc, io_err, net_io)` |  |
| `/std/http/server/serveUntil` | `function` | `pure` | `effects(file_read, heap_alloc, io_err, net_io)` |  |
| `/std/http/sessions/SessionConfig` | `struct` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/http/sessions/Sessions` | `struct` | `pure` | `effects(none)` |  |
| `/std/http/sessions/session_id_length` | `function` | `pure` | `effects(none)` |  |
| `/std/http/sessions/session_id_valid` | `function` | `pure` | `effects(none)` |  |
| `/std/http/sessions/session_ids_equal` | `function` | `pure` | `effects(none)` |  |
| `/std/http/statusResponse` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/http/writes/FileWrite` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/http/writes/FileWriter` | `struct` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/http/writes/WriteRecord` | `struct` | `pure` | `effects(none)` |  |
| `/std/http/writes/runFileWriter` | `function` | `touches_world` | `effects(channel, file_read, file_write, heap_alloc, lock)` |  |

## Structs

### `/std/http/Request`

`struct` · `touches_world` · `effects(none)`

```prime
struct Request
```

| Field | Type / Default |
| --- | --- |
| `outcomeCode` | `[i32, mut] {1i32}` |
| `byteCount` | `[i32, mut] {0i32}` |

Source: [`stdlib/std/http/http.prime:15`](../../../stdlib/std/http/http.prime#L15)

### `/std/http/Response`

`struct` · `touches_world` · `effects(none)`

```prime
struct Response
```

Source: [`stdlib/std/http/http.prime:653`](../../../stdlib/std/http/http.prime#L653)

### `/std/http/server/ServeError`

`struct` · `pure` · `effects(none)`

```prime
struct ServeError
```

Source: [`stdlib/std/http/server.prime:95`](../../../stdlib/std/http/server.prime#L95)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `why` | `pure` | `effects(none)` |  |

- **`why`** (`/std/http/server/ServeError/why`)

  ```prime
  why([/std/http/server/ServeError] err) -> string
  ```

  Source: [`stdlib/std/http/server.prime:101`](../../../stdlib/std/http/server.prime#L101)

### `/std/http/server/ServerConfig`

`struct` · `touches_world` · `effects(none)`

```prime
struct ServerConfig
```

Source: [`stdlib/std/http/server.prime:37`](../../../stdlib/std/http/server.prime#L37)

### `/std/http/sessions/SessionConfig`

`struct` · `touches_world` · `effects(heap_alloc)`

```prime
struct SessionConfig
```

Source: [`stdlib/std/http/sessions.prime:19`](../../../stdlib/std/http/sessions.prime#L19)

### `/std/http/sessions/Sessions`

`struct` · `pure` · `effects(none)`

```prime
struct Sessions<Data>
```

| Field | Type / Default |
| --- | --- |
| `ids` | `[Vector<String>, mut] {vector<String>()}` |
| `lastUsedMs` | `[Vector<i64>, mut] {vector<i64>()}` |
| `values` | `[Vector<Data>, mut] {vector<Data>()}` |
| `orphan` | `[Vector<Data>, mut] {vector<Data>()}` |
| `count` | `[return<i32>, effects(none)] () {` |
| `sweepAt` | `[mut, effects(heap_alloc), return<void>] ([i64] nowMs) {` |
| `sweep` | `[mut, effects(heap_alloc), return<void>] () {` |
| `leastRecentSlot` | `[return<i32>, effects(none)] () {` |
| `createAt` | `[mut, effects(heap_alloc), return<String>] ([i64] nowMs, [Data, move] data) {` |
| `create` | `[mut, effects(heap_alloc), return<String>] ([Data, move] data) {` |
| `findIdAt` | `[mut, effects(heap_alloc), return<i32>] ([i64] nowMs, [StringView] id) {` |
| `findId` | `[mut, effects(heap_alloc), return<i32>] ([StringView] id) {` |
| `peekAt` | `[return<i32>, effects(none)] ([i64] nowMs, [StringView] id) {` |
| `findAt` | `[return<i32>, effects(none)] ([i64] nowMs, [Request] request) {` |
| `find` | `[return<i32>, effects(none)] ([Request] request) {` |
| `read` | `[unsafe, effects(none), return<Reference<Data>>] ([i32] slot) {` |
| `openAt` | `[mut, effects(heap_alloc), return<Reference<Data>>] ([i64] nowMs, [Request] request, [Reference<Response>] response) {` |
| `open` | `[mut, effects(heap_alloc), return<Reference<Data>>] ([Request] request, [Reference<Response>] response) {` |
| `orphanData` | `[unsafe, mut, effects(none), return<Reference<Data>>] () {` |
| `data` | `[unsafe, mut, effects(none), return<Reference<Data>>] ([i32] slot) {` |
| `remove` | `[mut, effects(heap_alloc), return<bool>] ([StringView] id) {` |
| `removeSlot` | `[mut, effects(heap_alloc), return<void>] ([i32] slot) {` |

Source: [`stdlib/std/http/sessions.prime:78`](../../../stdlib/std/http/sessions.prime#L78)

### `/std/http/writes/FileWrite`

`struct` · `touches_world` · `effects(none)`

```prime
struct FileWrite
```

Source: [`stdlib/std/http/writes.prime:19`](../../../stdlib/std/http/writes.prime#L19)

### `/std/http/writes/FileWriter`

`struct` · `touches_world` · `effects(heap_alloc)`

```prime
struct FileWriter
```

| Field | Type / Default |
| --- | --- |
| `jobs` | `[/std/sync/Channel</std/http/writes/FileWrite>] {/std/sync/Channel</std/http/writes/FileWrite>{[capacity] capacity}}` |
| `record` | `[/std/sync/Mutex</std/http/writes/WriteRecord>] {/std/sync/Mutex</std/http/writes/WriteRecord>{block() { WriteRecord{} }}}` |

Source: [`stdlib/std/http/writes.prime:36`](../../../stdlib/std/http/writes.prime#L36)

### `/std/http/writes/WriteRecord`

`struct` · `pure` · `effects(none)`

```prime
struct WriteRecord
```

| Field | Type / Default |
| --- | --- |
| `unwritten` | `[vector</std/http/writes/FileWrite>, mut] {vector</std/http/writes/FileWrite>{}}` |
| `failed` | `[vector<String>, mut] {vector<String>{}}` |

Source: [`stdlib/std/http/writes.prime:27`](../../../stdlib/std/http/writes.prime#L27)

## Free Functions

### `/std/http/files/content_type_for`

`function` · `touches_world` · `effects(none)`

```prime
content_type_for([/std/text/view/StringView] path) -> /std/text/view/StringView
```

Source: [`stdlib/std/http/files.prime:44`](../../../stdlib/std/http/files.prime#L44)

### `/std/http/files/safe_relative_path`

`function` · `pure` · `effects(none)`

```prime
safe_relative_path([/std/text/view/StringView] path) -> bool
```

Source: [`stdlib/std/http/files.prime:15`](../../../stdlib/std/http/files.prime#L15)

### `/std/http/files/serve_file`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
serve_file([Reference</std/http/Response>] response, [/std/text/view/StringView] root, [/std/text/view/StringView] relative, [i32] maxBytes) -> void
```

Source: [`stdlib/std/http/files.prime:75`](../../../stdlib/std/http/files.prime#L75)

### `/std/http/parseRequest`

`function` · `touches_world` · `effects(none)`

```prime
parseRequest([/std/text/view/StringView] text, [i32] maxBodyBytes) -> /std/http/Request
```

Source: [`stdlib/std/http/http.prime:563`](../../../stdlib/std/http/http.prime#L563)

### `/std/http/parseRequestBytes`

`function` · `touches_world` · `effects(none)`

```prime
parseRequestBytes([/std/collections/slice/ReadSlice__t938e9516a78205be] bytes, [i32] maxBodyBytes) -> /std/http/Request
```

Source: [`stdlib/std/http/http.prime:636`](../../../stdlib/std/http/http.prime#L636)

### `/std/http/reasonPhrase`

`function` · `pure` · `effects(none)`

```prime
reasonPhrase([i32] code) -> string
```

Source: [`stdlib/std/http/http.prime:851`](../../../stdlib/std/http/http.prime#L851)

### `/std/http/server/serve`

`function` · `pure` · `effects(file_read, heap_alloc, io_err, net_io)`

```prime
serve<Handler>([Handler, mut] handler, [ServerConfig] config) -> Result<ServeError>
```

Source: [`stdlib/std/http/server.prime:678`](../../../stdlib/std/http/server.prime#L678)

### `/std/http/server/serveUntil`

`function` · `pure` · `effects(file_read, heap_alloc, io_err, net_io)`

```prime
serveUntil<Handler, Stop>([Handler, mut] handler, [ServerConfig] asked, [Stop, mut] stop) -> Result<ServeError>
```

Source: [`stdlib/std/http/server.prime:588`](../../../stdlib/std/http/server.prime#L588)

### `/std/http/sessions/session_id_length`

`function` · `pure` · `effects(none)`

```prime
session_id_length() -> i32
```

Source: [`stdlib/std/http/sessions.prime:33`](../../../stdlib/std/http/sessions.prime#L33)

### `/std/http/sessions/session_id_valid`

`function` · `pure` · `effects(none)`

```prime
session_id_valid([/std/text/view/StringView] id) -> bool
```

Source: [`stdlib/std/http/sessions.prime:39`](../../../stdlib/std/http/sessions.prime#L39)

### `/std/http/sessions/session_ids_equal`

`function` · `pure` · `effects(none)`

```prime
session_ids_equal([/std/text/view/StringView] left, [/std/text/view/StringView] right) -> bool
```

Source: [`stdlib/std/http/sessions.prime:60`](../../../stdlib/std/http/sessions.prime#L60)

### `/std/http/statusResponse`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
statusResponse([i32] code) -> /std/text/String
```

Source: [`stdlib/std/http/http.prime:917`](../../../stdlib/std/http/http.prime#L917)

### `/std/http/writes/runFileWriter`

`function` · `touches_world` · `effects(channel, file_read, file_write, heap_alloc, lock)`

```prime
runFileWriter([/std/http/writes/FileWriter] writer) -> i32
```

Source: [`stdlib/std/http/writes.prime:117`](../../../stdlib/std/http/writes.prime#L117)
