# `/std/web`

[← API Reference Index](../README.md)

**18** public symbols (12 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/http/callView` | `function` | `pure` | `effects(heap_alloc)` |  |
| `/std/http/readsOnly` | `function` | `pure` | `effects(none)` |  |
| `/std/web/ClickHandler` | `struct` | `pure` | `effects(none)` |  |
| `/std/web/Control` | `struct` | `pure` | `effects(none)` |  |
| `/std/web/Control/clickRoute` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/web/Control/swapping` | `method` | `pure` | `effects(none)` |  |
| `/std/web/Control/write` | `method` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/web/KeyHandler` | `struct` | `pure` | `effects(none)` |  |
| `/std/web/PointerHandler` | `struct` | `pure` | `effects(none)` |  |
| `/std/web/RegionRenderer` | `struct` | `pure` | `effects(none)` |  |
| `/std/web/WebApp` | `struct` | `pure` | `effects(none)` |  |
| `/std/web/backPath` | `function` | `touches_world` | `effects(none)` |  |
| `/std/web/fragmentHeader` | `function` | `pure` | `effects(none)` |  |
| `/std/web/fragmentScript` | `function` | `pure` | `effects(none)` |  |
| `/std/web/fragmentScriptPath` | `function` | `pure` | `effects(none)` |  |
| `/std/web/keyEventOf` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/web/pointerEventOf` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/web/writeFragmentScript` | `function` | `touches_world` | `effects(heap_alloc)` |  |

## Structs

### `/std/web/ClickHandler`

`struct` · `pure` · `effects(none)`

```prime
struct ClickHandler<State>
```

Source: [`stdlib/std/web/web.prime:93`](../../../stdlib/std/web/web.prime#L93)

### `/std/web/Control`

`struct` · `pure` · `effects(none)`

```prime
struct Control
```

Source: [`stdlib/std/web/web.prime:23`](../../../stdlib/std/web/web.prime#L23)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `clickRoute` | `touches_world` | `effects(heap_alloc)` |  |
| `swapping` | `pure` | `effects(none)` |  |
| `write` | `touches_world` | `effects(heap_alloc)` |  |

- **`clickRoute`** (`/std/web/Control/clickRoute`)

  ```prime
  clickRoute() -> /std/text/String
  ```

  Source: [`stdlib/std/web/web.prime:49`](../../../stdlib/std/web/web.prime#L49)

- **`swapping`** (`/std/web/Control/swapping`)

  ```prime
  swapping([string] target) -> /std/web/Control
  ```

  Source: [`stdlib/std/web/web.prime:41`](../../../stdlib/std/web/web.prime#L41)

- **`write`** (`/std/web/Control/write`)

  ```prime
  write([/std/html/Writer, mut] page) -> void
  ```

  Source: [`stdlib/std/web/web.prime:58`](../../../stdlib/std/web/web.prime#L58)

### `/std/web/KeyHandler`

`struct` · `pure` · `effects(none)`

```prime
struct KeyHandler<State>
```

Source: [`stdlib/std/web/web.prime:109`](../../../stdlib/std/web/web.prime#L109)

### `/std/web/PointerHandler`

`struct` · `pure` · `effects(none)`

```prime
struct PointerHandler<State>
```

Source: [`stdlib/std/web/web.prime:101`](../../../stdlib/std/web/web.prime#L101)

### `/std/web/RegionRenderer`

`struct` · `pure` · `effects(none)`

```prime
struct RegionRenderer<State>
```

Source: [`stdlib/std/web/web.prime:216`](../../../stdlib/std/web/web.prime#L216)

### `/std/web/WebApp`

`struct` · `pure` · `effects(none)`

```prime
struct WebApp<State>
```

| Field | Type / Default |
| --- | --- |
| `button` | `[mut, effects(heap_alloc, io_err), return<Control>] ([string] id, [string] title, [Function<void, Reference<State>, PointerEvent>, move] handler) {` |
| `region` | `[mut, effects(heap_alloc, io_err)] ([string] id, [Function<void, Reference<Writer>, Reference<State>>, move] render) {` |
| `onMouseOver` | `[mut, effects(heap_alloc, io_err)] ([Control, mut] control, [Function<void, Reference<State>, PointerEvent>, move] handler) {` |
| `onMouseDown` | `[mut, effects(heap_alloc, io_err)] ([Control, mut] control, [Function<void, Reference<State>, PointerEvent>, move] handler) {` |
| `onMouseUp` | `[mut, effects(heap_alloc, io_err)] ([Control, mut] control, [Function<void, Reference<State>, PointerEvent>, move] handler) {` |
| `onKeyDown` | `[mut, effects(heap_alloc, io_err)] ([Control, mut] control, [Function<void, Reference<State>, KeyEvent>, move] handler) {` |
| `onKeyUp` | `[mut, effects(heap_alloc, io_err)] ([Control, mut] control, [Function<void, Reference<State>, KeyEvent>, move] handler) {` |
| `addPointerHandler` | `[mut, effects(heap_alloc, io_err)] ([Control, mut] control, [i32] bit, [Function<void, Reference<State>, PointerEvent>, move] handler) {` |
| `addKeyHandler` | `[mut, effects(heap_alloc, io_err)] ([Control, mut] control, [i32] bit, [Function<void, Reference<State>, KeyEvent>, move] handler) {` |
| `checkNewHandler` | `[effects(io_err)] ([string] controlId, [i32] bit) {` |
| `route` | `[mut, effects(heap_alloc)] ([string] method, [string] pattern, [StateRequestHandler<State>, move] handler) {` |
| `get` | `[mut, effects(heap_alloc)] ([string] pattern, [StateRequestHandler<State>, move] handler) {` |
| `post` | `[mut, effects(heap_alloc)] ([string] pattern, [StateRequestHandler<State>, move] handler) {` |
| `put` | `[mut, effects(heap_alloc)] ([string] pattern, [StateRequestHandler<State>, move] handler) {` |
| `delete` | `[mut, effects(heap_alloc)] ([string] pattern, [StateRequestHandler<State>, move] handler) {` |
| `view` | `[mut, effects(heap_alloc)] ([string] pattern, [StateViewHandler<State>, move] handler) {` |
| `viewAt` | `[return<i32>, effects(none)] ([Request] request) {` |
| `callView` | `[effects(heap_alloc)] ([Request] request, [Reference<Response>] response) {` |
| `call` | `[mut, effects(heap_alloc)] ([Request] request, [Reference<Response>] response) {` |
| `callRoute` | `[mut, effects(heap_alloc)] ([i32] index, [Request] request, [Reference<Response>] response) {` |
| `callControl` | `[mut, effects(heap_alloc)] ([Request] request, [Reference<Response>] response) {` |
| `handlerIndex` | `[return<i32>, effects(none)] ([StringView] id, [i32] bit) {` |
| `clickIndex` | `[return<i32>, effects(none)] ([StringView] id) {` |
| `pointerIndex` | `[return<i32>, effects(none)] ([StringView] id, [i32] bit) {` |
| `keyIndex` | `[return<i32>, effects(none)] ([StringView] id, [i32] bit) {` |
| `answerFragment` | `[mut, effects(heap_alloc)] ([Request] request, [Reference<Response>] response) {` |

Source: [`stdlib/std/web/web.prime:262`](../../../stdlib/std/web/web.prime#L262)

## Free Functions

### `/std/http/callView`

`function` · `pure` · `effects(heap_alloc)`

```prime
callView<State>([AppRouter<State>] app, [Request] request, [Reference<Response>] response) -> auto
```

Source: [`stdlib/std/web/web.prime:631`](../../../stdlib/std/web/web.prime#L631)

### `/std/http/readsOnly`

`function` · `pure` · `effects(none)`

```prime
readsOnly<State>([AppRouter<State>] app, [Request] request) -> bool
```

Source: [`stdlib/std/web/web.prime:626`](../../../stdlib/std/web/web.prime#L626)

### `/std/web/backPath`

`function` · `touches_world` · `effects(none)`

```prime
backPath([/std/http/Request] request) -> /std/text/view/StringView
```

Source: [`stdlib/std/web/web.prime:244`](../../../stdlib/std/web/web.prime#L244)

### `/std/web/fragmentHeader`

`function` · `pure` · `effects(none)`

```prime
fragmentHeader() -> string
```

Source: [`stdlib/std/web/web.prime:224`](../../../stdlib/std/web/web.prime#L224)

### `/std/web/fragmentScript`

`function` · `pure` · `effects(none)`

```prime
fragmentScript() -> string
```

Source: [`stdlib/std/web/fragment_script.prime:10`](../../../stdlib/std/web/fragment_script.prime#L10)

### `/std/web/fragmentScriptPath`

`function` · `pure` · `effects(none)`

```prime
fragmentScriptPath() -> string
```

Source: [`stdlib/std/web/web.prime:230`](../../../stdlib/std/web/web.prime#L230)

### `/std/web/keyEventOf`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
keyEventOf([/std/http/Request] request) -> /std/ui/events/KeyEvent
```

Source: [`stdlib/std/web/web.prime:207`](../../../stdlib/std/web/web.prime#L207)

### `/std/web/pointerEventOf`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
pointerEventOf([/std/http/Request] request) -> /std/ui/events/PointerEvent
```

Source: [`stdlib/std/web/web.prime:185`](../../../stdlib/std/web/web.prime#L185)

### `/std/web/writeFragmentScript`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
writeFragmentScript([/std/html/Writer, mut] page) -> void
```

Source: [`stdlib/std/web/web.prime:237`](../../../stdlib/std/web/web.prime#L237)
