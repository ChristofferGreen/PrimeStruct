# `/std/file_path`

[← API Reference Index](../README.md)

**4** public symbols (0 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/File/openAppend__ov1_0` | `method` | `touches_world` | `effects(file_read, file_write)` |  |
| `/File/openRead__ov1_0` | `method` | `touches_world` | `effects(file_read)` |  |
| `/File/openWrite__ov1_0` | `method` | `touches_world` | `effects(file_read, file_write)` |  |
| `/std/file_path/readAll` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |

## Functions & Methods

### `/File/openAppend__ov1_0`

`method` · `touches_world` · `effects(file_read, file_write)`

```prime
openAppend__ov1_0([/std/text/view/StringView] path) -> Result<File<Append>, FileError>
```

Source: [`stdlib/std/file_path/file_path.prime:70`](../../../stdlib/std/file_path/file_path.prime#L70)

### `/File/openRead__ov1_0`

`method` · `touches_world` · `effects(file_read)`

```prime
openRead__ov1_0([/std/text/view/StringView] path) -> Result<File<Read>, FileError>
```

Source: [`stdlib/std/file_path/file_path.prime:60`](../../../stdlib/std/file_path/file_path.prime#L60)

### `/File/openWrite__ov1_0`

`method` · `touches_world` · `effects(file_read, file_write)`

```prime
openWrite__ov1_0([/std/text/view/StringView] path) -> Result<File<Write>, FileError>
```

Source: [`stdlib/std/file_path/file_path.prime:65`](../../../stdlib/std/file_path/file_path.prime#L65)

### `/std/file_path/readAll`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
readAll([/std/text/view/StringView] path, [/std/text/String, mut] out) -> Result<FileError>
```

Source: [`stdlib/std/file_path/file_path.prime:28`](../../../stdlib/std/file_path/file_path.prime#L28)
