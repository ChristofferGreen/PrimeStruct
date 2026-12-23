# `/std/scene`

[← API Reference Index](../README.md)

**33** public symbols (26 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/scene/Camera` | `struct` | `pure` | `effects(none)` |  |
| `/std/scene/Camera/isOrthographic` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Camera/pixelXForScene` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Camera/pixelYForScene` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Camera/sceneXForPixel` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Camera/sceneYForPixel` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Light` | `struct` | `pure` | `effects(none)` |  |
| `/std/scene/Material` | `struct` | `pure` | `effects(none)` |  |
| `/std/scene/Node` | `struct` | `pure` | `effects(none)` |  |
| `/std/scene/Primitive` | `struct` | `pure` | `effects(none)` |  |
| `/std/scene/Scene` | `struct` | `pure` | `effects(none)` |  |
| `/std/scene/Scene/appendCamera` | `method` | `mutates_arguments` | `effects(heap_alloc)` |  |
| `/std/scene/Scene/appendLight` | `method` | `mutates_arguments` | `effects(heap_alloc)` |  |
| `/std/scene/Scene/appendMaterial` | `method` | `mutates_arguments` | `effects(heap_alloc)` |  |
| `/std/scene/Scene/appendNode` | `method` | `mutates_arguments` | `effects(heap_alloc)` |  |
| `/std/scene/Scene/appendPrimitive` | `method` | `mutates_arguments` | `effects(heap_alloc)` |  |
| `/std/scene/Scene/appendUiLightRig` | `method` | `allocates` | `effects(heap_alloc)` |  |
| `/std/scene/Scene/cameraAt` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Scene/cameraCount` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Scene/lightCount` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Scene/materialCount` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Scene/nodeAt` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Scene/nodeCount` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Scene/primitiveCount` | `method` | `pure` | `effects(none)` |  |
| `/std/scene/Scene/serialize` | `method` | `allocates` | `effects(heap_alloc)` |  |
| `/std/scene/Transform` | `struct` | `pure` | `effects(none)` |  |
| `/std/scene/light_ambient` | `function` | `pure` | `effects(none)` |  |
| `/std/scene/light_key` | `function` | `pure` | `effects(none)` |  |
| `/std/scene/primitive_rect` | `function` | `pure` | `effects(none)` |  |
| `/std/scene/primitive_sdf_button` | `function` | `pure` | `effects(none)` |  |
| `/std/scene/projection_orthographic` | `function` | `pure` | `effects(none)` |  |
| `/std/scene/ui_camera` | `function` | `pure` | `effects(none)` |  |
| `/std/scene/unsupported_id` | `function` | `pure` | `effects(none)` |  |

## Structs

### `/std/scene/Camera`

`struct` · `pure` · `effects(none)`

```prime
struct Camera
```

Source: [`stdlib/std/scene/scene.prime:53`](../../../stdlib/std/scene/scene.prime#L53)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `isOrthographic` | `pure` | `effects(none)` |  |
| `pixelXForScene` | `pure` | `effects(none)` |  |
| `pixelYForScene` | `pure` | `effects(none)` |  |
| `sceneXForPixel` | `pure` | `effects(none)` |  |
| `sceneYForPixel` | `pure` | `effects(none)` |  |

- **`isOrthographic`** (`/std/scene/Camera/isOrthographic`)

  ```prime
  isOrthographic([/std/scene/Camera] self) -> bool
  ```

  Source: [`stdlib/std/scene/scene.prime:66`](../../../stdlib/std/scene/scene.prime#L66)

- **`pixelXForScene`** (`/std/scene/Camera/pixelXForScene`)

  ```prime
  pixelXForScene([/std/scene/Camera] self, [f32] sceneX) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:81`](../../../stdlib/std/scene/scene.prime#L81)

- **`pixelYForScene`** (`/std/scene/Camera/pixelYForScene`)

  ```prime
  pixelYForScene([/std/scene/Camera] self, [f32] sceneY) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:86`](../../../stdlib/std/scene/scene.prime#L86)

- **`sceneXForPixel`** (`/std/scene/Camera/sceneXForPixel`)

  ```prime
  sceneXForPixel([/std/scene/Camera] self, [i32] pixelX) -> f32
  ```

  Source: [`stdlib/std/scene/scene.prime:71`](../../../stdlib/std/scene/scene.prime#L71)

- **`sceneYForPixel`** (`/std/scene/Camera/sceneYForPixel`)

  ```prime
  sceneYForPixel([/std/scene/Camera] self, [i32] pixelY) -> f32
  ```

  Source: [`stdlib/std/scene/scene.prime:76`](../../../stdlib/std/scene/scene.prime#L76)

### `/std/scene/Light`

`struct` · `pure` · `effects(none)`

```prime
struct Light
```

Source: [`stdlib/std/scene/scene.prime:115`](../../../stdlib/std/scene/scene.prime#L115)

### `/std/scene/Material`

`struct` · `pure` · `effects(none)`

```prime
struct Material
```

Source: [`stdlib/std/scene/scene.prime:106`](../../../stdlib/std/scene/scene.prime#L106)

### `/std/scene/Node`

`struct` · `pure` · `effects(none)`

```prime
struct Node
```

Source: [`stdlib/std/scene/scene.prime:133`](../../../stdlib/std/scene/scene.prime#L133)

### `/std/scene/Primitive`

`struct` · `pure` · `effects(none)`

```prime
struct Primitive
```

Source: [`stdlib/std/scene/scene.prime:124`](../../../stdlib/std/scene/scene.prime#L124)

### `/std/scene/Scene`

`struct` · `pure` · `effects(none)`

```prime
struct Scene
```

| Field | Type / Default |
| --- | --- |
| `nodeTranslationXs` | `[vector<f32>, mut] {vector<f32>()}` |
| `nodeTranslationYs` | `[vector<f32>, mut] {vector<f32>()}` |
| `nodeTranslationZs` | `[vector<f32>, mut] {vector<f32>()}` |
| `nodeScaleXs` | `[vector<f32>, mut] {vector<f32>()}` |
| `nodeScaleYs` | `[vector<f32>, mut] {vector<f32>()}` |
| `nodeScaleZs` | `[vector<f32>, mut] {vector<f32>()}` |
| `nodeRotationZDegrees` | `[vector<f32>, mut] {vector<f32>()}` |
| `nodeLocalZs` | `[vector<f32>, mut] {vector<f32>()}` |
| `primitiveKinds` | `[vector<i32>, mut] {vector<i32>()}` |
| `primitiveWidths` | `[vector<f32>, mut] {vector<f32>()}` |
| `primitiveHeights` | `[vector<f32>, mut] {vector<f32>()}` |
| `primitiveRadii` | `[vector<f32>, mut] {vector<f32>()}` |
| `primitiveMaterialIds` | `[vector<i32>, mut] {vector<i32>()}` |
| `materialRs` | `[vector<f32>, mut] {vector<f32>()}` |
| `materialGs` | `[vector<f32>, mut] {vector<f32>()}` |
| `materialBs` | `[vector<f32>, mut] {vector<f32>()}` |
| `materialOpacities` | `[vector<f32>, mut] {vector<f32>()}` |
| `materialShadeStrengths` | `[vector<f32>, mut] {vector<f32>()}` |
| `lightKinds` | `[vector<i32>, mut] {vector<i32>()}` |
| `lightWeights` | `[vector<f32>, mut] {vector<f32>()}` |
| `lightDirectionXs` | `[vector<f32>, mut] {vector<f32>()}` |
| `lightDirectionYs` | `[vector<f32>, mut] {vector<f32>()}` |
| `lightDirectionZs` | `[vector<f32>, mut] {vector<f32>()}` |
| `cameraModes` | `[vector<i32>, mut] {vector<i32>()}` |
| `cameraViewportWidths` | `[vector<f32>, mut] {vector<f32>()}` |
| `cameraViewportHeights` | `[vector<f32>, mut] {vector<f32>()}` |
| `cameraUnitsPerPixels` | `[vector<f32>, mut] {vector<f32>()}` |
| `cameraOriginXs` | `[vector<f32>, mut] {vector<f32>()}` |
| `cameraOriginYs` | `[vector<f32>, mut] {vector<f32>()}` |
| `cameraNearZs` | `[vector<f32>, mut] {vector<f32>()}` |
| `cameraFarZs` | `[vector<f32>, mut] {vector<f32>()}` |

Source: [`stdlib/std/scene/scene.prime:144`](../../../stdlib/std/scene/scene.prime#L144)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `appendCamera` | `mutates_arguments` | `effects(heap_alloc)` |  |
| `appendLight` | `mutates_arguments` | `effects(heap_alloc)` |  |
| `appendMaterial` | `mutates_arguments` | `effects(heap_alloc)` |  |
| `appendNode` | `mutates_arguments` | `effects(heap_alloc)` |  |
| `appendPrimitive` | `mutates_arguments` | `effects(heap_alloc)` |  |
| `appendUiLightRig` | `allocates` | `effects(heap_alloc)` |  |
| `cameraAt` | `pure` | `effects(none)` |  |
| `cameraCount` | `pure` | `effects(none)` |  |
| `lightCount` | `pure` | `effects(none)` |  |
| `materialCount` | `pure` | `effects(none)` |  |
| `nodeAt` | `pure` | `effects(none)` |  |
| `nodeCount` | `pure` | `effects(none)` |  |
| `primitiveCount` | `pure` | `effects(none)` |  |
| `serialize` | `allocates` | `effects(heap_alloc)` |  |

- **`appendCamera`** (`/std/scene/Scene/appendCamera`)

  ```prime
  appendCamera([/std/scene/Scene, mut] self, [/std/scene/Camera] camera) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:292`](../../../stdlib/std/scene/scene.prime#L292)

- **`appendLight`** (`/std/scene/Scene/appendLight`)

  ```prime
  appendLight([/std/scene/Scene, mut] self, [/std/scene/Light] light) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:231`](../../../stdlib/std/scene/scene.prime#L231)

- **`appendMaterial`** (`/std/scene/Scene/appendMaterial`)

  ```prime
  appendMaterial([/std/scene/Scene, mut] self, [/std/scene/Material] material) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:210`](../../../stdlib/std/scene/scene.prime#L210)

- **`appendNode`** (`/std/scene/Scene/appendNode`)

  ```prime
  appendNode([/std/scene/Scene, mut] self, [i32] parentId, [/std/scene/Transform] transform, [i32] painterOrder, [f32] localZ, [i32] primitiveId, [i32] materialId) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:363`](../../../stdlib/std/scene/scene.prime#L363)

- **`appendPrimitive`** (`/std/scene/Scene/appendPrimitive`)

  ```prime
  appendPrimitive([/std/scene/Scene, mut] self, [/std/scene/Primitive] primitive) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:271`](../../../stdlib/std/scene/scene.prime#L271)

- **`appendUiLightRig`** (`/std/scene/Scene/appendUiLightRig`)

  ```prime
  appendUiLightRig([/std/scene/Scene, mut] self) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:252`](../../../stdlib/std/scene/scene.prime#L252)

- **`cameraAt`** (`/std/scene/Scene/cameraAt`)

  ```prime
  cameraAt([/std/scene/Scene] self, [i32] cameraId) -> /std/scene/Camera
  ```

  Source: [`stdlib/std/scene/scene.prime:328`](../../../stdlib/std/scene/scene.prime#L328)

- **`cameraCount`** (`/std/scene/Scene/cameraCount`)

  ```prime
  cameraCount([/std/scene/Scene] self) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:205`](../../../stdlib/std/scene/scene.prime#L205)

- **`lightCount`** (`/std/scene/Scene/lightCount`)

  ```prime
  lightCount([/std/scene/Scene] self) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:200`](../../../stdlib/std/scene/scene.prime#L200)

- **`materialCount`** (`/std/scene/Scene/materialCount`)

  ```prime
  materialCount([/std/scene/Scene] self) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:195`](../../../stdlib/std/scene/scene.prime#L195)

- **`nodeAt`** (`/std/scene/Scene/nodeAt`)

  ```prime
  nodeAt([/std/scene/Scene] self, [i32] nodeId) -> /std/scene/Node
  ```

  Source: [`stdlib/std/scene/scene.prime:342`](../../../stdlib/std/scene/scene.prime#L342)

- **`nodeCount`** (`/std/scene/Scene/nodeCount`)

  ```prime
  nodeCount([/std/scene/Scene] self) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:185`](../../../stdlib/std/scene/scene.prime#L185)

- **`primitiveCount`** (`/std/scene/Scene/primitiveCount`)

  ```prime
  primitiveCount([/std/scene/Scene] self) -> i32
  ```

  Source: [`stdlib/std/scene/scene.prime:190`](../../../stdlib/std/scene/scene.prime#L190)

- **`serialize`** (`/std/scene/Scene/serialize`)

  ```prime
  serialize([/std/scene/Scene] self) -> vector<i32>
  ```

  Source: [`stdlib/std/scene/scene.prime:406`](../../../stdlib/std/scene/scene.prime#L406)

### `/std/scene/Transform`

`struct` · `pure` · `effects(none)`

```prime
struct Transform
```

Source: [`stdlib/std/scene/scene.prime:42`](../../../stdlib/std/scene/scene.prime#L42)

## Free Functions

### `/std/scene/light_ambient`

`function` · `pure` · `effects(none)`

```prime
light_ambient() -> i32
```

Source: [`stdlib/std/scene/scene.prime:22`](../../../stdlib/std/scene/scene.prime#L22)

### `/std/scene/light_key`

`function` · `pure` · `effects(none)`

```prime
light_key() -> i32
```

Source: [`stdlib/std/scene/scene.prime:27`](../../../stdlib/std/scene/scene.prime#L27)

### `/std/scene/primitive_rect`

`function` · `pure` · `effects(none)`

```prime
primitive_rect() -> i32
```

Source: [`stdlib/std/scene/scene.prime:12`](../../../stdlib/std/scene/scene.prime#L12)

### `/std/scene/primitive_sdf_button`

`function` · `pure` · `effects(none)`

```prime
primitive_sdf_button() -> i32
```

Source: [`stdlib/std/scene/scene.prime:17`](../../../stdlib/std/scene/scene.prime#L17)

### `/std/scene/projection_orthographic`

`function` · `pure` · `effects(none)`

```prime
projection_orthographic() -> i32
```

Source: [`stdlib/std/scene/scene.prime:7`](../../../stdlib/std/scene/scene.prime#L7)

### `/std/scene/ui_camera`

`function` · `pure` · `effects(none)`

```prime
ui_camera([i32] widthPx, [i32] heightPx) -> /std/scene/Camera
```

Source: [`stdlib/std/scene/scene.prime:92`](../../../stdlib/std/scene/scene.prime#L92)

### `/std/scene/unsupported_id`

`function` · `pure` · `effects(none)`

```prime
unsupported_id() -> i32
```

Source: [`stdlib/std/scene/scene.prime:32`](../../../stdlib/std/scene/scene.prime#L32)
