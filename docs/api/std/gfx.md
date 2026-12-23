# `/std/gfx`

[← API Reference Index](../README.md)

**67** public symbols (67 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/Buffer/allocate` | `method` | `pure` | `effects(gpu_dispatch)` |  |
| `/Buffer/load` | `method` | `pure` | `effects(none)` |  |
| `/Buffer/readback` | `method` | `pure` | `effects(gpu_dispatch)` |  |
| `/Buffer/store` | `method` | `pure` | `effects(none)` |  |
| `/Buffer/upload` | `method` | `pure` | `effects(gpu_dispatch)` |  |
| `/std/gfx/BindGroup` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/BindGroupLayout` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Buffer` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Buffer/count` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Buffer/empty` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Buffer/is_valid` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/ColorFormat` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/CommandEncoder` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/DepthFormat` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Device` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Device/create_mesh` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Device/create_pipeline_VertexColored` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Device/create_swapchain` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Device/default_queue` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Frame` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Frame/present` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Frame/render_pass` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Frame/submit` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/device_create_failed` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/frame_acquire_failed` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/frame_present_failed` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/material_create_failed` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/mesh_create_failed` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/pipeline_create_failed` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/queue_submit_failed` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/result` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/status` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/swapchain_create_failed` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/why` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/GfxError/window_create_failed` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Material` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Mesh` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Pipeline` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Pipeline/material` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/PresentMode` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Queue` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/RenderPass` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/RenderPass/draw_mesh` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/RenderPass/end` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Sampler` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/ShaderLibrary` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/ShaderModule` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Swapchain` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Swapchain/frame` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Texture2D` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/VertexColored` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Window` | `struct` | `pure` | `effects(none)` |  |
| `/std/gfx/Window/aspect_ratio` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Window/is_open` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/Window/poll_events` | `method` | `pure` | `effects(none)` |  |
| `/std/gfx/deviceCreate` | `function` | `pure` | `effects(none)` |  |
| `/std/gfx/deviceCreateFailed` | `function` | `pure` | `effects(none)` |  |
| `/std/gfx/frameAcquireFailed` | `function` | `pure` | `effects(none)` |  |
| `/std/gfx/framePresentFailed` | `function` | `pure` | `effects(none)` |  |
| `/std/gfx/materialCreateFailed` | `function` | `pure` | `effects(none)` |  |
| `/std/gfx/meshCreateFailed` | `function` | `pure` | `effects(none)` |  |
| `/std/gfx/pipelineCreateFailed` | `function` | `pure` | `effects(none)` |  |
| `/std/gfx/queueSubmitFailed` | `function` | `pure` | `effects(none)` |  |
| `/std/gfx/swapchainCreateFailed` | `function` | `pure` | `effects(none)` |  |
| `/std/gfx/windowCreate` | `function` | `pure` | `effects(none)` |  |
| `/std/gfx/windowCreateFailed` | `function` | `pure` | `effects(none)` |  |

## Structs

### `/std/gfx/BindGroup`

`struct` · `pure` · `effects(none)`

```prime
struct BindGroup
```

Source: [`stdlib/std/gfx/gfx.prime:474`](../../../stdlib/std/gfx/gfx.prime#L474)

### `/std/gfx/BindGroupLayout`

`struct` · `pure` · `effects(none)`

```prime
struct BindGroupLayout
```

Source: [`stdlib/std/gfx/gfx.prime:469`](../../../stdlib/std/gfx/gfx.prime#L469)

### `/std/gfx/Buffer`

`struct` · `pure` · `effects(none)`

```prime
struct Buffer<T>
```

Source: [`stdlib/std/gfx/gfx.prime:380`](../../../stdlib/std/gfx/gfx.prime#L380)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `allocate` | `pure` | `effects(gpu_dispatch)` |  |
| `count` | `pure` | `effects(none)` |  |
| `empty` | `pure` | `effects(none)` |  |
| `is_valid` | `pure` | `effects(none)` |  |
| `load` | `pure` | `effects(none)` |  |
| `readback` | `pure` | `effects(gpu_dispatch)` |  |
| `store` | `pure` | `effects(none)` |  |
| `upload` | `pure` | `effects(gpu_dispatch)` |  |

- **`allocate`** (`/Buffer/allocate`)

  ```prime
  allocate<T>([i32] count) -> Buffer<T>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:417`](../../../stdlib/std/gfx/gfx.prime#L417)

- **`count`** (`/std/gfx/Buffer/count`)

  ```prime
  count() -> i32
  ```

  Source: [`stdlib/std/gfx/gfx.prime:385`](../../../stdlib/std/gfx/gfx.prime#L385)

- **`empty`** (`/std/gfx/Buffer/empty`)

  ```prime
  empty() -> bool
  ```

  Source: [`stdlib/std/gfx/gfx.prime:390`](../../../stdlib/std/gfx/gfx.prime#L390)

- **`is_valid`** (`/std/gfx/Buffer/is_valid`)

  ```prime
  is_valid() -> bool
  ```

  Source: [`stdlib/std/gfx/gfx.prime:395`](../../../stdlib/std/gfx/gfx.prime#L395)

- **`load`** (`/Buffer/load`)

  ```prime
  load<T>([Buffer<T>] self, [i32] index) -> T
  ```

  Source: [`stdlib/std/gfx/gfx.prime:406`](../../../stdlib/std/gfx/gfx.prime#L406)

- **`readback`** (`/Buffer/readback`)

  ```prime
  readback<T>([Buffer<T>] self) -> array<T>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:401`](../../../stdlib/std/gfx/gfx.prime#L401)

- **`store`** (`/Buffer/store`)

  ```prime
  store<T>([Buffer<T>] self, [i32] index, [T] value) -> void
  ```

  Source: [`stdlib/std/gfx/gfx.prime:411`](../../../stdlib/std/gfx/gfx.prime#L411)

- **`upload`** (`/Buffer/upload`)

  ```prime
  upload<T>([array<T>] values) -> Buffer<T>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:422`](../../../stdlib/std/gfx/gfx.prime#L422)

### `/std/gfx/ColorFormat`

`struct` · `pure` · `effects(none)`

```prime
enum ColorFormat
```

Source: [`stdlib/std/gfx/gfx.prime:6`](../../../stdlib/std/gfx/gfx.prime#L6)

### `/std/gfx/CommandEncoder`

`struct` · `pure` · `effects(none)`

```prime
struct CommandEncoder
```

Source: [`stdlib/std/gfx/gfx.prime:479`](../../../stdlib/std/gfx/gfx.prime#L479)

### `/std/gfx/DepthFormat`

`struct` · `pure` · `effects(none)`

```prime
enum DepthFormat
```

Source: [`stdlib/std/gfx/gfx.prime:13`](../../../stdlib/std/gfx/gfx.prime#L13)

### `/std/gfx/Device`

`struct` · `pure` · `effects(none)`

```prime
struct Device
```

Source: [`stdlib/std/gfx/gfx.prime:59`](../../../stdlib/std/gfx/gfx.prime#L59)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `create_mesh` | `pure` | `effects(none)` |  |
| `create_pipeline_VertexColored` | `pure` | `effects(none)` |  |
| `create_swapchain` | `pure` | `effects(none)` |  |
| `default_queue` | `pure` | `effects(none)` |  |

- **`create_mesh`** (`/std/gfx/Device/create_mesh`)

  ```prime
  create_mesh([array</std/gfx/VertexColored>] vertices, [array<i32>] indices) -> Result</std/gfx/Mesh, /std/gfx/GfxError>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:93`](../../../stdlib/std/gfx/gfx.prime#L93)

- **`create_pipeline_VertexColored`** (`/std/gfx/Device/create_pipeline_VertexColored`)

  ```prime
  create_pipeline_VertexColored([/std/gfx/ShaderLibrary] shader, [/std/gfx/ColorFormat] color_format, [/std/gfx/DepthFormat] depth_format) -> Result</std/gfx/Pipeline, /std/gfx/GfxError>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:113`](../../../stdlib/std/gfx/gfx.prime#L113)

- **`create_swapchain`** (`/std/gfx/Device/create_swapchain`)

  ```prime
  create_swapchain([/std/gfx/Window] window, [/std/gfx/ColorFormat] color_format, [/std/gfx/DepthFormat] depth_format, [/std/gfx/PresentMode] present_mode) -> Result</std/gfx/Swapchain, /std/gfx/GfxError>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:68`](../../../stdlib/std/gfx/gfx.prime#L68)

- **`default_queue`** (`/std/gfx/Device/default_queue`)

  ```prime
  default_queue() -> /std/gfx/Queue
  ```

  Source: [`stdlib/std/gfx/gfx.prime:63`](../../../stdlib/std/gfx/gfx.prime#L63)

### `/std/gfx/Frame`

`struct` · `pure` · `effects(none)`

```prime
struct Frame
```

Source: [`stdlib/std/gfx/gfx.prime:154`](../../../stdlib/std/gfx/gfx.prime#L154)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `present` | `pure` | `effects(none)` |  |
| `render_pass` | `pure` | `effects(none)` |  |
| `submit` | `pure` | `effects(none)` |  |

- **`present`** (`/std/gfx/Frame/present`)

  ```prime
  present() -> Result</std/gfx/GfxError>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:175`](../../../stdlib/std/gfx/gfx.prime#L175)

- **`render_pass`** (`/std/gfx/Frame/render_pass`)

  ```prime
  render_pass([/std/math/ColorRGBA] clear_color, [f32] clear_depth) -> /std/gfx/RenderPass
  ```

  Source: [`stdlib/std/gfx/gfx.prime:158`](../../../stdlib/std/gfx/gfx.prime#L158)

- **`submit`** (`/std/gfx/Frame/submit`)

  ```prime
  submit([/std/gfx/Queue] queue) -> Result</std/gfx/GfxError>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:170`](../../../stdlib/std/gfx/gfx.prime#L170)

### `/std/gfx/GfxError`

`struct` · `pure` · `effects(none)`

```prime
struct GfxError
```

Source: [`stdlib/std/gfx/gfx.prime:496`](../../../stdlib/std/gfx/gfx.prime#L496)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `device_create_failed` | `pure` | `effects(none)` |  |
| `frame_acquire_failed` | `pure` | `effects(none)` |  |
| `frame_present_failed` | `pure` | `effects(none)` |  |
| `material_create_failed` | `pure` | `effects(none)` |  |
| `mesh_create_failed` | `pure` | `effects(none)` |  |
| `pipeline_create_failed` | `pure` | `effects(none)` |  |
| `queue_submit_failed` | `pure` | `effects(none)` |  |
| `result` | `pure` | `effects(none)` |  |
| `status` | `pure` | `effects(none)` |  |
| `swapchain_create_failed` | `pure` | `effects(none)` |  |
| `why` | `pure` | `effects(none)` |  |
| `window_create_failed` | `pure` | `effects(none)` |  |

- **`device_create_failed`** (`/std/gfx/GfxError/device_create_failed`)

  ```prime
  device_create_failed() -> /std/gfx/GfxError
  ```

  Source: [`stdlib/std/gfx/gfx.prime:573`](../../../stdlib/std/gfx/gfx.prime#L573)

- **`frame_acquire_failed`** (`/std/gfx/GfxError/frame_acquire_failed`)

  ```prime
  frame_acquire_failed() -> /std/gfx/GfxError
  ```

  Source: [`stdlib/std/gfx/gfx.prime:598`](../../../stdlib/std/gfx/gfx.prime#L598)

- **`frame_present_failed`** (`/std/gfx/GfxError/frame_present_failed`)

  ```prime
  frame_present_failed() -> /std/gfx/GfxError
  ```

  Source: [`stdlib/std/gfx/gfx.prime:608`](../../../stdlib/std/gfx/gfx.prime#L608)

- **`material_create_failed`** (`/std/gfx/GfxError/material_create_failed`)

  ```prime
  material_create_failed() -> /std/gfx/GfxError
  ```

  Source: [`stdlib/std/gfx/gfx.prime:593`](../../../stdlib/std/gfx/gfx.prime#L593)

- **`mesh_create_failed`** (`/std/gfx/GfxError/mesh_create_failed`)

  ```prime
  mesh_create_failed() -> /std/gfx/GfxError
  ```

  Source: [`stdlib/std/gfx/gfx.prime:583`](../../../stdlib/std/gfx/gfx.prime#L583)

- **`pipeline_create_failed`** (`/std/gfx/GfxError/pipeline_create_failed`)

  ```prime
  pipeline_create_failed() -> /std/gfx/GfxError
  ```

  Source: [`stdlib/std/gfx/gfx.prime:588`](../../../stdlib/std/gfx/gfx.prime#L588)

- **`queue_submit_failed`** (`/std/gfx/GfxError/queue_submit_failed`)

  ```prime
  queue_submit_failed() -> /std/gfx/GfxError
  ```

  Source: [`stdlib/std/gfx/gfx.prime:603`](../../../stdlib/std/gfx/gfx.prime#L603)

- **`result`** (`/std/gfx/GfxError/result`)

  ```prime
  result<T>([GfxError] err) -> Result<T, GfxError>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:613`](../../../stdlib/std/gfx/gfx.prime#L613)

- **`status`** (`/std/gfx/GfxError/status`)

  ```prime
  status([/std/gfx/GfxError] err) -> Result</std/gfx/GfxError>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:563`](../../../stdlib/std/gfx/gfx.prime#L563)

- **`swapchain_create_failed`** (`/std/gfx/GfxError/swapchain_create_failed`)

  ```prime
  swapchain_create_failed() -> /std/gfx/GfxError
  ```

  Source: [`stdlib/std/gfx/gfx.prime:578`](../../../stdlib/std/gfx/gfx.prime#L578)

- **`why`** (`/std/gfx/GfxError/why`)

  ```prime
  why([/std/gfx/GfxError] err) -> string
  ```

  Source: [`stdlib/std/gfx/gfx.prime:531`](../../../stdlib/std/gfx/gfx.prime#L531)

- **`window_create_failed`** (`/std/gfx/GfxError/window_create_failed`)

  ```prime
  window_create_failed() -> /std/gfx/GfxError
  ```

  Source: [`stdlib/std/gfx/gfx.prime:568`](../../../stdlib/std/gfx/gfx.prime#L568)

### `/std/gfx/Material`

`struct` · `pure` · `effects(none)`

```prime
struct Material
```

Source: [`stdlib/std/gfx/gfx.prime:457`](../../../stdlib/std/gfx/gfx.prime#L457)

### `/std/gfx/Mesh`

`struct` · `pure` · `effects(none)`

```prime
struct Mesh
```

Source: [`stdlib/std/gfx/gfx.prime:462`](../../../stdlib/std/gfx/gfx.prime#L462)

### `/std/gfx/Pipeline`

`struct` · `pure` · `effects(none)`

```prime
struct Pipeline
```

Source: [`stdlib/std/gfx/gfx.prime:444`](../../../stdlib/std/gfx/gfx.prime#L444)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `material` | `pure` | `effects(none)` |  |

- **`material`** (`/std/gfx/Pipeline/material`)

  ```prime
  material() -> Result</std/gfx/Material, /std/gfx/GfxError>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:448`](../../../stdlib/std/gfx/gfx.prime#L448)

### `/std/gfx/PresentMode`

`struct` · `pure` · `effects(none)`

```prime
enum PresentMode
```

Source: [`stdlib/std/gfx/gfx.prime:20`](../../../stdlib/std/gfx/gfx.prime#L20)

### `/std/gfx/Queue`

`struct` · `pure` · `effects(none)`

```prime
struct Queue
```

Source: [`stdlib/std/gfx/gfx.prime:131`](../../../stdlib/std/gfx/gfx.prime#L131)

### `/std/gfx/RenderPass`

`struct` · `pure` · `effects(none)`

```prime
struct RenderPass
```

Source: [`stdlib/std/gfx/gfx.prime:181`](../../../stdlib/std/gfx/gfx.prime#L181)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `draw_mesh` | `pure` | `effects(none)` |  |
| `end` | `pure` | `effects(none)` |  |

- **`draw_mesh`** (`/std/gfx/RenderPass/draw_mesh`)

  ```prime
  draw_mesh([/std/gfx/Mesh] mesh, [/std/gfx/Material] material) -> void
  ```

  Source: [`stdlib/std/gfx/gfx.prime:185`](../../../stdlib/std/gfx/gfx.prime#L185)

- **`end`** (`/std/gfx/RenderPass/end`)

  ```prime
  end() -> void
  ```

  Source: [`stdlib/std/gfx/gfx.prime:200`](../../../stdlib/std/gfx/gfx.prime#L200)

### `/std/gfx/Sampler`

`struct` · `pure` · `effects(none)`

```prime
struct Sampler
```

Source: [`stdlib/std/gfx/gfx.prime:434`](../../../stdlib/std/gfx/gfx.prime#L434)

### `/std/gfx/ShaderLibrary`

`struct` · `pure` · `effects(none)`

```prime
enum ShaderLibrary
```

Source: [`stdlib/std/gfx/gfx.prime:27`](../../../stdlib/std/gfx/gfx.prime#L27)

### `/std/gfx/ShaderModule`

`struct` · `pure` · `effects(none)`

```prime
struct ShaderModule
```

Source: [`stdlib/std/gfx/gfx.prime:439`](../../../stdlib/std/gfx/gfx.prime#L439)

### `/std/gfx/Swapchain`

`struct` · `pure` · `effects(none)`

```prime
struct Swapchain
```

Source: [`stdlib/std/gfx/gfx.prime:136`](../../../stdlib/std/gfx/gfx.prime#L136)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `frame` | `pure` | `effects(none)` |  |

- **`frame`** (`/std/gfx/Swapchain/frame`)

  ```prime
  frame() -> Result</std/gfx/Frame, /std/gfx/GfxError>
  ```

  Source: [`stdlib/std/gfx/gfx.prime:143`](../../../stdlib/std/gfx/gfx.prime#L143)

### `/std/gfx/Texture2D`

`struct` · `pure` · `effects(none)`

```prime
struct Texture2D<T>
```

Source: [`stdlib/std/gfx/gfx.prime:427`](../../../stdlib/std/gfx/gfx.prime#L427)

### `/std/gfx/VertexColored`

`struct` · `pure` · `effects(none)`

```prime
struct VertexColored
```

Source: [`stdlib/std/gfx/gfx.prime:484`](../../../stdlib/std/gfx/gfx.prime#L484)

### `/std/gfx/Window`

`struct` · `pure` · `effects(none)`

```prime
struct Window
```

Source: [`stdlib/std/gfx/gfx.prime:34`](../../../stdlib/std/gfx/gfx.prime#L34)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `aspect_ratio` | `pure` | `effects(none)` |  |
| `is_open` | `pure` | `effects(none)` |  |
| `poll_events` | `pure` | `effects(none)` |  |

- **`aspect_ratio`** (`/std/gfx/Window/aspect_ratio`)

  ```prime
  aspect_ratio() -> f32
  ```

  Source: [`stdlib/std/gfx/gfx.prime:50`](../../../stdlib/std/gfx/gfx.prime#L50)

- **`is_open`** (`/std/gfx/Window/is_open`)

  ```prime
  is_open() -> bool
  ```

  Source: [`stdlib/std/gfx/gfx.prime:40`](../../../stdlib/std/gfx/gfx.prime#L40)

- **`poll_events`** (`/std/gfx/Window/poll_events`)

  ```prime
  poll_events() -> void
  ```

  Source: [`stdlib/std/gfx/gfx.prime:45`](../../../stdlib/std/gfx/gfx.prime#L45)

## Free Functions

### `/std/gfx/deviceCreate`

`function` · `pure` · `effects(none)`

```prime
deviceCreate() -> Result</std/gfx/Device, /std/gfx/GfxError>
```

Source: [`stdlib/std/gfx/gfx.prime:518`](../../../stdlib/std/gfx/gfx.prime#L518)

### `/std/gfx/deviceCreateFailed`

`function` · `pure` · `effects(none)`

```prime
deviceCreateFailed() -> /std/gfx/GfxError
```

Source: [`stdlib/std/gfx/gfx.prime:624`](../../../stdlib/std/gfx/gfx.prime#L624)

### `/std/gfx/frameAcquireFailed`

`function` · `pure` · `effects(none)`

```prime
frameAcquireFailed() -> /std/gfx/GfxError
```

Source: [`stdlib/std/gfx/gfx.prime:649`](../../../stdlib/std/gfx/gfx.prime#L649)

### `/std/gfx/framePresentFailed`

`function` · `pure` · `effects(none)`

```prime
framePresentFailed() -> /std/gfx/GfxError
```

Source: [`stdlib/std/gfx/gfx.prime:659`](../../../stdlib/std/gfx/gfx.prime#L659)

### `/std/gfx/materialCreateFailed`

`function` · `pure` · `effects(none)`

```prime
materialCreateFailed() -> /std/gfx/GfxError
```

Source: [`stdlib/std/gfx/gfx.prime:644`](../../../stdlib/std/gfx/gfx.prime#L644)

### `/std/gfx/meshCreateFailed`

`function` · `pure` · `effects(none)`

```prime
meshCreateFailed() -> /std/gfx/GfxError
```

Source: [`stdlib/std/gfx/gfx.prime:634`](../../../stdlib/std/gfx/gfx.prime#L634)

### `/std/gfx/pipelineCreateFailed`

`function` · `pure` · `effects(none)`

```prime
pipelineCreateFailed() -> /std/gfx/GfxError
```

Source: [`stdlib/std/gfx/gfx.prime:639`](../../../stdlib/std/gfx/gfx.prime#L639)

### `/std/gfx/queueSubmitFailed`

`function` · `pure` · `effects(none)`

```prime
queueSubmitFailed() -> /std/gfx/GfxError
```

Source: [`stdlib/std/gfx/gfx.prime:654`](../../../stdlib/std/gfx/gfx.prime#L654)

### `/std/gfx/swapchainCreateFailed`

`function` · `pure` · `effects(none)`

```prime
swapchainCreateFailed() -> /std/gfx/GfxError
```

Source: [`stdlib/std/gfx/gfx.prime:629`](../../../stdlib/std/gfx/gfx.prime#L629)

### `/std/gfx/windowCreate`

`function` · `pure` · `effects(none)`

```prime
windowCreate([string] title, [i32] width, [i32] height) -> Result</std/gfx/Window, /std/gfx/GfxError>
```

Source: [`stdlib/std/gfx/gfx.prime:511`](../../../stdlib/std/gfx/gfx.prime#L511)

### `/std/gfx/windowCreateFailed`

`function` · `pure` · `effects(none)`

```prime
windowCreateFailed() -> /std/gfx/GfxError
```

Source: [`stdlib/std/gfx/gfx.prime:619`](../../../stdlib/std/gfx/gfx.prime#L619)
