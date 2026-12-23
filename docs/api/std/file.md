# `/std/file`

[← API Reference Index](../README.md)

**25** public symbols (19 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/File/close` | `method` | `pure` | `effects(file_read)` |  |
| `/File/flush` | `method` | `pure` | `effects(file_write)` |  |
| `/File/openAppend` | `method` | `touches_world` | `effects(file_read, file_write)` | Open or create a file for appending. |
| `/File/openRead` | `method` | `touches_world` | `effects(file_read)` | Open a file for reading. |
| `/File/openWrite` | `method` | `touches_world` | `effects(file_read, file_write)` | Open or create a file for writing. |
| `/File/open_append` | `method` | `touches_world` | `effects(file_read, file_write)` |  |
| `/File/open_read` | `method` | `touches_world` | `effects(file_read)` |  |
| `/File/open_write` | `method` | `touches_world` | `effects(file_read, file_write)` |  |
| `/File/readByte` | `method` | `pure` | `effects(file_read)` |  |
| `/File/read_byte` | `method` | `pure` | `effects(file_read)` |  |
| `/File/write` | `method` | `pure` | `effects(file_write)` |  |
| `/File/writeByte` | `method` | `pure` | `effects(file_write)` |  |
| `/File/writeBytes` | `method` | `pure` | `effects(file_write)` |  |
| `/File/writeLine` | `method` | `pure` | `effects(file_write)` |  |
| `/File/write_byte` | `method` | `pure` | `effects(file_write)` |  |
| `/File/write_bytes` | `method` | `pure` | `effects(file_write)` |  |
| `/File/write_line` | `method` | `pure` | `effects(file_write)` |  |
| `/std/file/FileError/eof` | `method` | `pure` | `effects(none)` |  |
| `/std/file/FileError/isEof` | `method` | `pure` | `effects(none)` |  |
| `/std/file/FileError/is_eof` | `method` | `pure` | `effects(none)` |  |
| `/std/file/FileError/result` | `method` | `pure` | `effects(none)` |  |
| `/std/file/FileError/status` | `method` | `pure` | `effects(none)` |  |
| `/std/file/FileError/why` | `method` | `pure` | `effects(none)` |  |
| `/std/file/fileErrorIsEof` | `function` | `pure` | `effects(none)` |  |
| `/std/file/fileReadEof` | `function` | `pure` | `effects(none)` |  |

## Functions & Methods

### `/File/close`

`method` · `pure` · `effects(file_read)`

```prime
close<Mode>([File<Mode>] self) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:347`](../../../stdlib/std/file/file.prime#L347)

### `/File/flush`

`method` · `pure` · `effects(file_write)`

```prime
flush<Mode>([File<Mode>] self) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:342`](../../../stdlib/std/file/file.prime#L342)

### `/File/openAppend`

`method` · `touches_world` · `effects(file_read, file_write)`

```prime
openAppend([string] path) -> Result<File<Append>, FileError>
```

Open or create a file for appending.

Source: [`stdlib/std/file/file.prime:12`](../../../stdlib/std/file/file.prime#L12)

### `/File/openRead`

`method` · `touches_world` · `effects(file_read)`

```prime
openRead([string] path) -> Result<File<Read>, FileError>
```

Open a file for reading.

Source: [`stdlib/std/file/file.prime:2`](../../../stdlib/std/file/file.prime#L2)

### `/File/openWrite`

`method` · `touches_world` · `effects(file_read, file_write)`

```prime
openWrite([string] path) -> Result<File<Write>, FileError>
```

Open or create a file for writing.

Source: [`stdlib/std/file/file.prime:7`](../../../stdlib/std/file/file.prime#L7)

### `/File/open_append`

`method` · `touches_world` · `effects(file_read, file_write)`

```prime
open_append([string] path) -> Result<File<Append>, FileError>
```

Source: [`stdlib/std/file/file.prime:137`](../../../stdlib/std/file/file.prime#L137)

### `/File/open_read`

`method` · `touches_world` · `effects(file_read)`

```prime
open_read([string] path) -> Result<File<Read>, FileError>
```

Source: [`stdlib/std/file/file.prime:127`](../../../stdlib/std/file/file.prime#L127)

### `/File/open_write`

`method` · `touches_world` · `effects(file_read, file_write)`

```prime
open_write([string] path) -> Result<File<Write>, FileError>
```

Source: [`stdlib/std/file/file.prime:132`](../../../stdlib/std/file/file.prime#L132)

### `/File/readByte`

`method` · `pure` · `effects(file_read)`

```prime
readByte<Mode, T>([File<Mode>] self, [T, mut] value) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:17`](../../../stdlib/std/file/file.prime#L17)

### `/File/read_byte`

`method` · `pure` · `effects(file_read)`

```prime
read_byte<Mode, T>([File<Mode>] self, [T, mut] value) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:142`](../../../stdlib/std/file/file.prime#L142)

### `/File/write`

`method` · `pure` · `effects(file_write)`

```prime
write<Mode, A, B, C, D, E, F, G, H, I>([File<Mode>] self, [A] first, [B] second, [C] third, [D] fourth, [E] fifth, [F] sixth, [G] seventh, [H] eighth, [I] ninth) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:147`](../../../stdlib/std/file/file.prime#L147)

### `/File/writeByte`

`method` · `pure` · `effects(file_write)`

```prime
writeByte<Mode, T>([File<Mode>] self, [T] value) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:117`](../../../stdlib/std/file/file.prime#L117)

### `/File/writeBytes`

`method` · `pure` · `effects(file_write)`

```prime
writeBytes<Mode, T>([File<Mode>] self, [array<T>] bytes) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:122`](../../../stdlib/std/file/file.prime#L122)

### `/File/writeLine`

`method` · `pure` · `effects(file_write)`

```prime
writeLine<Mode, A, B, C, D, E, F, G, H, I>([File<Mode>] self, [A] first, [B] second, [C] third, [D] fourth, [E] fifth, [F] sixth, [G] seventh, [H] eighth, [I] ninth) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:22`](../../../stdlib/std/file/file.prime#L22)

### `/File/write_byte`

`method` · `pure` · `effects(file_write)`

```prime
write_byte<Mode, T>([File<Mode>] self, [T] value) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:332`](../../../stdlib/std/file/file.prime#L332)

### `/File/write_bytes`

`method` · `pure` · `effects(file_write)`

```prime
write_bytes<Mode, T>([File<Mode>] self, [array<T>] bytes) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:337`](../../../stdlib/std/file/file.prime#L337)

### `/File/write_line`

`method` · `pure` · `effects(file_write)`

```prime
write_line<Mode, A, B, C, D, E, F, G, H, I>([File<Mode>] self, [A] first, [B] second, [C] third, [D] fourth, [E] fifth, [F] sixth, [G] seventh, [H] eighth, [I] ninth) -> Result<FileError>
```

Source: [`stdlib/std/file/file.prime:237`](../../../stdlib/std/file/file.prime#L237)

### `/std/file/FileError/eof`

`method` · `pure` · `effects(none)`

```prime
eof() -> FileError
```

Source: [`stdlib/std/file/errors.prime:15`](../../../stdlib/std/file/errors.prime#L15)

### `/std/file/FileError/isEof`

`method` · `pure` · `effects(none)`

```prime
isEof([FileError] err) -> bool
```

Source: [`stdlib/std/file/errors.prime:20`](../../../stdlib/std/file/errors.prime#L20)

### `/std/file/FileError/is_eof`

`method` · `pure` · `effects(none)`

```prime
is_eof([FileError] err) -> bool
```

Source: [`stdlib/std/file/errors.prime:25`](../../../stdlib/std/file/errors.prime#L25)

### `/std/file/FileError/result`

`method` · `pure` · `effects(none)`

```prime
result<T>([FileError] err) -> Result<T, FileError>
```

Source: [`stdlib/std/file/errors.prime:30`](../../../stdlib/std/file/errors.prime#L30)

### `/std/file/FileError/status`

`method` · `pure` · `effects(none)`

```prime
status([FileError] err) -> Result<FileError>
```

Source: [`stdlib/std/file/errors.prime:10`](../../../stdlib/std/file/errors.prime#L10)

### `/std/file/FileError/why`

`method` · `pure` · `effects(none)`

```prime
why([FileError] err) -> string
```

Source: [`stdlib/std/file/errors.prime:5`](../../../stdlib/std/file/errors.prime#L5)

### `/std/file/fileErrorIsEof`

`function` · `pure` · `effects(none)`

```prime
fileErrorIsEof([FileError] err) -> bool
```

Source: [`stdlib/std/file/errors.prime:41`](../../../stdlib/std/file/errors.prime#L41)

### `/std/file/fileReadEof`

`function` · `pure` · `effects(none)`

```prime
fileReadEof() -> FileError
```

Source: [`stdlib/std/file/errors.prime:36`](../../../stdlib/std/file/errors.prime#L36)
