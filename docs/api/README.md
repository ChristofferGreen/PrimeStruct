# PrimeStruct API Reference

Compiler-backed API documentation generated from `primec --emit=outline`, `primec --emit=interface`, and the public `primec::embed` C++ headers.

- **32** stdlib modules documented (**1243** public symbols, **619** `pure`)
- **12** C++ embedding types in [cpp-embed.md](cpp-embed.md)
- Scoped C++ Doxygen config: [`docs/Doxyfile`](../Doxyfile)

## Standard Library Modules

| Module | Public Symbols | Pure |
| --- | ---: | ---: |
| [`/std/acme`](std/acme.md) | 44 | 17 |
| [`/std/build`](std/build.md) | 6 | 2 |
| [`/std/build_step`](std/build_step.md) | 2 | 0 |
| [`/std/collections`](std/collections.md) | 160 | 160 |
| [`/std/cursor`](std/cursor.md) | 15 | 15 |
| [`/std/dir`](std/dir.md) | 5 | 3 |
| [`/std/ffi`](std/ffi.md) | 34 | 27 |
| [`/std/file`](std/file.md) | 25 | 19 |
| [`/std/file_path`](std/file_path.md) | 4 | 0 |
| [`/std/gfx`](std/gfx.md) | 67 | 67 |
| [`/std/glob`](std/glob.md) | 4 | 2 |
| [`/std/html`](std/html.md) | 1 | 0 |
| [`/std/http`](std/http.md) | 23 | 11 |
| [`/std/image`](std/image.md) | 16 | 12 |
| [`/std/inspector`](std/inspector.md) | 4 | 1 |
| [`/std/json`](std/json.md) | 9 | 3 |
| [`/std/math`](std/math.md) | 67 | 67 |
| [`/std/maybe`](std/maybe.md) | 8 | 8 |
| [`/std/net`](std/net.md) | 42 | 11 |
| [`/std/os`](std/os.md) | 27 | 0 |
| [`/std/outline`](std/outline.md) | 4 | 0 |
| [`/std/outline_metadata`](std/outline_metadata.md) | 7 | 1 |
| [`/std/panic`](std/panic.md) | 1 | 1 |
| [`/std/path`](std/path.md) | 8 | 1 |
| [`/std/result`](std/result.md) | 3 | 3 |
| [`/std/scene`](std/scene.md) | 33 | 26 |
| [`/std/sync`](std/sync.md) | 4 | 4 |
| [`/std/test`](std/test.md) | 1 | 1 |
| [`/std/text`](std/text.md) | 90 | 8 |
| [`/std/tuple`](std/tuple.md) | 4 | 4 |
| [`/std/ui`](std/ui.md) | 507 | 133 |
| [`/std/web`](std/web.md) | 18 | 12 |

## Badge Legend

| Purity Badge | Meaning |
| --- | --- |
| `pure` | Compiler-checked no effects, no mutation of arguments, no heap allocation |
| `allocates` | Performs heap allocation (`effects(heap_alloc)`) |
| `mutates_arguments` | Mutates caller-owned arguments via `mut` / `Reference<T>` |
| `touches_world` | Performs I/O, networking, filesystem, atomic, lock, channel, or FFI effects |

## Regenerating

```bash
python3 scripts/codegen/generate_api_docs.py --root . --build-dir build-release
# Verify without writing:
python3 scripts/codegen/generate_api_docs.py --root . --build-dir build-release --check
# Also build the searchable static HTML viewer:
python3 scripts/codegen/generate_api_docs.py --root . --build-dir build-release --html-out site
```

> **Note:** 17 multi-file stdlib fragment(s) are skipped when outlining standalone.
