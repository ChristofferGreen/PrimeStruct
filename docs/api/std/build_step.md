# `/std/build_step`

[← API Reference Index](../README.md)

**2** public symbols (0 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/build_step/project_path` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/build_step/write_output` | `function` | `touches_world` | `effects(heap_alloc)` |  |

## Functions & Methods

### `/std/build_step/project_path`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
project_path([string] relative) -> /std/text/String
```

Source: [`stdlib/std/build_step/build_step.prime:31`](../../../stdlib/std/build_step/build_step.prime#L31)

### `/std/build_step/write_output`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
write_output([string] path, [string] text) -> void
```

Source: [`stdlib/std/build_step/build_step.prime:25`](../../../stdlib/std/build_step/build_step.prime#L25)
