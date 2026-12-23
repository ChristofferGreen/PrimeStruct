# `/std/os`

[← API Reference Index](../README.md)

**27** public symbols (0 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/os/ProcessResult` | `struct` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/os/blockStopSignals` | `function` | `touches_world` | `effects(none)` |  |
| `/std/os/cpuCount` | `function` | `touches_world` | `effects(none)` |  |
| `/std/os/envOr` | `function` | `touches_world` | `effects(none)` |  |
| `/std/os/fileSize` | `function` | `touches_world` | `effects(file_read)` |  |
| `/std/os/joinProcessList` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/os/logLine` | `function` | `touches_world` | `effects(none)` |  |
| `/std/os/macos/clearStaleLockDir` | `function` | `touches_world` | `effects(file_read, file_write)` |  |
| `/std/os/macos/cloneFile` | `function` | `touches_world` | `effects(file_read, file_write)` |  |
| `/std/os/macos/evictCloudItem` | `function` | `touches_world` | `effects(file_read, file_write)` |  |
| `/std/os/macos/getCloudUploadStatus` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/os/macos/isProcessAlive` | `function` | `touches_world` | `effects(none)` |  |
| `/std/os/macos/listProcessesUnderPath` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/os/macos/measureTreePrivateBytes` | `function` | `touches_world` | `effects(file_read)` |  |
| `/std/os/macos/sha256File` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |
| `/std/os/macos/tryCreateLockDir` | `function` | `touches_world` | `effects(file_read, file_write)` |  |
| `/std/os/makeDirectories` | `function` | `touches_world` | `effects(file_read, file_write)` |  |
| `/std/os/monotonicMs` | `function` | `touches_world` | `effects(none)` |  |
| `/std/os/randomHex` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/os/readFile` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |
| `/std/os/removeFile` | `function` | `touches_world` | `effects(file_read, file_write)` |  |
| `/std/os/runProcess` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/os/runProcessRaw` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/os/stopRequested` | `function` | `touches_world` | `effects(none)` |  |
| `/std/os/stopSignalFd` | `function` | `touches_world` | `effects(none)` |  |
| `/std/os/wallSeconds` | `function` | `touches_world` | `effects(none)` |  |
| `/std/os/writeFileAtomic` | `function` | `touches_world` | `effects(file_read, file_write)` |  |

## Structs

### `/std/os/ProcessResult`

`struct` · `touches_world` · `effects(heap_alloc)`

```prime
struct ProcessResult
```

Source: [`stdlib/std/os/os.prime:237`](../../../stdlib/std/os/os.prime#L237)

## Functions & Methods

### `/std/os/blockStopSignals`

`function` · `touches_world` · `effects(none)`

```prime
blockStopSignals() -> i32
```

Source: [`stdlib/std/os/os.prime:125`](../../../stdlib/std/os/os.prime#L125)

### `/std/os/cpuCount`

`function` · `touches_world` · `effects(none)`

```prime
cpuCount() -> i32
```

Source: [`stdlib/std/os/os.prime:116`](../../../stdlib/std/os/os.prime#L116)

### `/std/os/envOr`

`function` · `touches_world` · `effects(none)`

```prime
envOr([/std/text/String] name, [/std/text/String] fallback) -> /std/text/String
```

Source: [`stdlib/std/os/os.prime:89`](../../../stdlib/std/os/os.prime#L89)

### `/std/os/fileSize`

`function` · `touches_world` · `effects(file_read)`

```prime
fileSize([/std/text/String] path) -> i64
```

Source: [`stdlib/std/os/os.prime:176`](../../../stdlib/std/os/os.prime#L176)

### `/std/os/joinProcessList`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
joinProcessList([/std/collections/vector/Vector__t31bec3aa591054f6] items) -> /std/text/String
```

Source: [`stdlib/std/os/os.prime:246`](../../../stdlib/std/os/os.prime#L246)

### `/std/os/logLine`

`function` · `touches_world` · `effects(none)`

```prime
logLine([/std/text/String] line) -> i32
```

Source: [`stdlib/std/os/os.prime:132`](../../../stdlib/std/os/os.prime#L132)

### `/std/os/macos/clearStaleLockDir`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
clearStaleLockDir([/std/text/String] path, [/std/text/String] ownerFileName) -> i32
```

Source: [`stdlib/std/os/macos.prime:67`](../../../stdlib/std/os/macos.prime#L67)

### `/std/os/macos/cloneFile`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
cloneFile([/std/text/String] src, [/std/text/String] dst) -> i32
```

Source: [`stdlib/std/os/macos.prime:73`](../../../stdlib/std/os/macos.prime#L73)

### `/std/os/macos/evictCloudItem`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
evictCloudItem([/std/text/String] path) -> i32
```

Source: [`stdlib/std/os/macos.prime:101`](../../../stdlib/std/os/macos.prime#L101)

### `/std/os/macos/getCloudUploadStatus`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
getCloudUploadStatus([/std/text/String] path) -> /std/text/String
```

Source: [`stdlib/std/os/macos.prime:94`](../../../stdlib/std/os/macos.prime#L94)

### `/std/os/macos/isProcessAlive`

`function` · `touches_world` · `effects(none)`

```prime
isProcessAlive([i32] pid) -> bool
```

Source: [`stdlib/std/os/macos.prime:59`](../../../stdlib/std/os/macos.prime#L59)

### `/std/os/macos/listProcessesUnderPath`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
listProcessesUnderPath([/std/text/String] dirPath) -> /std/text/String
```

Source: [`stdlib/std/os/macos.prime:87`](../../../stdlib/std/os/macos.prime#L87)

### `/std/os/macos/measureTreePrivateBytes`

`function` · `touches_world` · `effects(file_read)`

```prime
measureTreePrivateBytes([/std/text/String] path) -> i64
```

Source: [`stdlib/std/os/macos.prime:81`](../../../stdlib/std/os/macos.prime#L81)

### `/std/os/macos/sha256File`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
sha256File([/std/text/String] path) -> /std/text/String
```

Source: [`stdlib/std/os/macos.prime:107`](../../../stdlib/std/os/macos.prime#L107)

### `/std/os/macos/tryCreateLockDir`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
tryCreateLockDir([/std/text/String] path) -> i32
```

Source: [`stdlib/std/os/macos.prime:53`](../../../stdlib/std/os/macos.prime#L53)

### `/std/os/makeDirectories`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
makeDirectories([/std/text/String] path) -> i32
```

Source: [`stdlib/std/os/os.prime:224`](../../../stdlib/std/os/os.prime#L224)

### `/std/os/monotonicMs`

`function` · `touches_world` · `effects(none)`

```prime
monotonicMs() -> i64
```

Source: [`stdlib/std/os/os.prime:95`](../../../stdlib/std/os/os.prime#L95)

### `/std/os/randomHex`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
randomHex([i32] byteCount) -> /std/text/String
```

Source: [`stdlib/std/os/os.prime:141`](../../../stdlib/std/os/os.prime#L141)

### `/std/os/readFile`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
readFile([/std/text/String] path, [/std/text/String, mut] out, [i32] maxBytes) -> i32
```

Source: [`stdlib/std/os/os.prime:183`](../../../stdlib/std/os/os.prime#L183)

### `/std/os/removeFile`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
removeFile([/std/text/String] path) -> i32
```

Source: [`stdlib/std/os/os.prime:230`](../../../stdlib/std/os/os.prime#L230)

### `/std/os/runProcess`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
runProcess([/std/text/String] exe, [/std/collections/vector/Vector__t31bec3aa591054f6] args, [/std/collections/vector/Vector__t31bec3aa591054f6] env, [/std/text/String] cwd, [i32] timeoutMs) -> /std/os/ProcessResult
```

Source: [`stdlib/std/os/os.prime:275`](../../../stdlib/std/os/os.prime#L275)

### `/std/os/runProcessRaw`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
runProcessRaw([/std/text/String] exe, [/std/text/String] argsUs, [/std/text/String] envUs, [/std/text/String] cwd, [i32] timeoutMs) -> /std/os/ProcessResult
```

Source: [`stdlib/std/os/os.prime:261`](../../../stdlib/std/os/os.prime#L261)

### `/std/os/stopRequested`

`function` · `touches_world` · `effects(none)`

```prime
stopRequested() -> bool
```

Source: [`stdlib/std/os/os.prime:101`](../../../stdlib/std/os/os.prime#L101)

### `/std/os/stopSignalFd`

`function` · `touches_world` · `effects(none)`

```prime
stopSignalFd() -> i32
```

Source: [`stdlib/std/os/os.prime:110`](../../../stdlib/std/os/os.prime#L110)

### `/std/os/wallSeconds`

`function` · `touches_world` · `effects(none)`

```prime
wallSeconds() -> i64
```

Source: [`stdlib/std/os/os.prime:208`](../../../stdlib/std/os/os.prime#L208)

### `/std/os/writeFileAtomic`

`function` · `touches_world` · `effects(file_read, file_write)`

```prime
writeFileAtomic([/std/text/String] path, [/std/collections/slice/ReadSlice__t938e9516a78205be] data, [bool] secret) -> i32
```

Source: [`stdlib/std/os/os.prime:216`](../../../stdlib/std/os/os.prime#L216)
