# `/std/math`

[← API Reference Index](../README.md)

**67** public symbols (67 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/math/ColorRGB` | `struct` | `pure` | `effects(none)` | Linear-space RGB color with floating-point channels. |
| `/std/math/ColorRGB/add` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGB/clamp` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGB/mix` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGB/mul` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGB/mulScalar` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGB/sub` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGB/toSRGB` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGBA` | `struct` | `pure` | `effects(none)` | Linear-space RGBA color with floating-point channels. |
| `/std/math/ColorRGBA/add` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGBA/clamp` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGBA/mix` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGBA/mulScalar` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorRGBA/toSRGBA` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorSRGB` | `struct` | `pure` | `effects(none)` | Gamma-encoded sRGB color with floating-point channels. |
| `/std/math/ColorSRGB/toLinear` | `method` | `pure` | `effects(none)` |  |
| `/std/math/ColorSRGBA` | `struct` | `pure` | `effects(none)` | Gamma-encoded sRGBA color with floating-point channels. |
| `/std/math/ColorSRGBA/toLinear` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Mat2` | `struct` | `pure` | `effects(none)` |  |
| `/std/math/Mat3` | `struct` | `pure` | `effects(none)` |  |
| `/std/math/Mat4` | `struct` | `pure` | `effects(none)` |  |
| `/std/math/Quat` | `struct` | `pure` | `effects(none)` | Single-precision rotation quaternion with (x, y, z, w) components. |
| `/std/math/Quat/length` | `method` | `pure` | `effects(none)` | Return the Euclidean norm of this quaternion. |
| `/std/math/Quat/lengthSquared` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Quat/normalize` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Quat/toNormalized` | `method` | `pure` | `effects(none)` | Return a unit-length copy of this quaternion, or self when length is non-positive. |
| `/std/math/Vec2` | `struct` | `pure` | `effects(none)` | Two-component single-precision vector. |
| `/std/math/Vec2/add` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec2/divScalar` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec2/dot` | `method` | `pure` | `effects(none)` | Return the dot product of self and other. |
| `/std/math/Vec2/length` | `method` | `pure` | `effects(none)` | Return the Euclidean length of this vector. |
| `/std/math/Vec2/lengthSquared` | `method` | `pure` | `effects(none)` | Return the squared Euclidean length of this vector. |
| `/std/math/Vec2/mix` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec2/mulScalar` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec2/normalize` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec2/sub` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec2/toNormalized` | `method` | `pure` | `effects(none)` | Return a unit-length copy of this vector, or self when length is non-positive. |
| `/std/math/Vec3` | `struct` | `pure` | `effects(none)` | Three-component single-precision vector. |
| `/std/math/Vec3/add` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/cross` | `method` | `pure` | `effects(none)` | Return the 3D cross product of self and other. |
| `/std/math/Vec3/divScalar` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/dot` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/length` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/lengthSquared` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/mix` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/mulScalar` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/normalize` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/reflect` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/refract` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/sub` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec3/toNormalized` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec4` | `struct` | `pure` | `effects(none)` | Four-component single-precision vector. |
| `/std/math/Vec4/add` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec4/divScalar` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec4/dot` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec4/length` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec4/lengthSquared` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec4/mix` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec4/mulScalar` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec4/normalize` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec4/sub` | `method` | `pure` | `effects(none)` |  |
| `/std/math/Vec4/toNormalized` | `method` | `pure` | `effects(none)` |  |
| `/std/math/linearToSrgbChannel` | `function` | `pure` | `effects(none)` | Convert a single linear channel in [0, 1] to sRGB space. |
| `/std/math/mat3_to_quat` | `function` | `pure` | `effects(none)` | Convert a 3x3 orthonormal rotation matrix to a unit quaternion. |
| `/std/math/quat_to_mat3` | `function` | `pure` | `effects(none)` | Convert a quaternion rotation to a 3x3 rotation matrix. |
| `/std/math/quat_to_mat4` | `function` | `pure` | `effects(none)` | Convert a quaternion rotation to a 4x4 affine rotation matrix. |
| `/std/math/srgbToLinearChannel` | `function` | `pure` | `effects(none)` | Convert a single sRGB channel in [0, 1] to linear space. |

## Structs

### `/std/math/ColorRGB`

`struct` · `pure` · `effects(none)`

```prime
struct ColorRGB
```

Linear-space RGB color with floating-point channels.

Source: [`stdlib/std/math/color.prime:22`](../../../stdlib/std/math/color.prime#L22)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `add` | `pure` | `effects(none)` |  |
| `clamp` | `pure` | `effects(none)` |  |
| `mix` | `pure` | `effects(none)` |  |
| `mul` | `pure` | `effects(none)` |  |
| `mulScalar` | `pure` | `effects(none)` |  |
| `sub` | `pure` | `effects(none)` |  |
| `toSRGB` | `pure` | `effects(none)` |  |

- **`add`** (`/std/math/ColorRGB/add`)

  ```prime
  add([/std/math/ColorRGB] self, [/std/math/ColorRGB] other) -> /std/math/ColorRGB
  ```

  Source: [`stdlib/std/math/color.prime:30`](../../../stdlib/std/math/color.prime#L30)

- **`clamp`** (`/std/math/ColorRGB/clamp`)

  ```prime
  clamp([/std/math/ColorRGB] self, [f32] minValue, [f32] maxValue) -> /std/math/ColorRGB
  ```

  Source: [`stdlib/std/math/color.prime:60`](../../../stdlib/std/math/color.prime#L60)

- **`mix`** (`/std/math/ColorRGB/mix`)

  ```prime
  mix([/std/math/ColorRGB] self, [/std/math/ColorRGB] other, [f32] t) -> /std/math/ColorRGB
  ```

  Source: [`stdlib/std/math/color.prime:50`](../../../stdlib/std/math/color.prime#L50)

- **`mul`** (`/std/math/ColorRGB/mul`)

  ```prime
  mul([/std/math/ColorRGB] self, [/std/math/ColorRGB] other) -> /std/math/ColorRGB
  ```

  Source: [`stdlib/std/math/color.prime:40`](../../../stdlib/std/math/color.prime#L40)

- **`mulScalar`** (`/std/math/ColorRGB/mulScalar`)

  ```prime
  mulScalar([/std/math/ColorRGB] self, [f32] s) -> /std/math/ColorRGB
  ```

  Source: [`stdlib/std/math/color.prime:45`](../../../stdlib/std/math/color.prime#L45)

- **`sub`** (`/std/math/ColorRGB/sub`)

  ```prime
  sub([/std/math/ColorRGB] self, [/std/math/ColorRGB] other) -> /std/math/ColorRGB
  ```

  Source: [`stdlib/std/math/color.prime:35`](../../../stdlib/std/math/color.prime#L35)

- **`toSRGB`** (`/std/math/ColorRGB/toSRGB`)

  ```prime
  toSRGB([/std/math/ColorRGB] self) -> /std/math/ColorSRGB
  ```

  Source: [`stdlib/std/math/color.prime:69`](../../../stdlib/std/math/color.prime#L69)

### `/std/math/ColorRGBA`

`struct` · `pure` · `effects(none)`

```prime
struct ColorRGBA
```

Linear-space RGBA color with floating-point channels.

Source: [`stdlib/std/math/color.prime:79`](../../../stdlib/std/math/color.prime#L79)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `add` | `pure` | `effects(none)` |  |
| `clamp` | `pure` | `effects(none)` |  |
| `mix` | `pure` | `effects(none)` |  |
| `mulScalar` | `pure` | `effects(none)` |  |
| `toSRGBA` | `pure` | `effects(none)` |  |

- **`add`** (`/std/math/ColorRGBA/add`)

  ```prime
  add([/std/math/ColorRGBA] self, [/std/math/ColorRGBA] other) -> /std/math/ColorRGBA
  ```

  Source: [`stdlib/std/math/color.prime:88`](../../../stdlib/std/math/color.prime#L88)

- **`clamp`** (`/std/math/ColorRGBA/clamp`)

  ```prime
  clamp([/std/math/ColorRGBA] self, [f32] minValue, [f32] maxValue) -> /std/math/ColorRGBA
  ```

  Source: [`stdlib/std/math/color.prime:109`](../../../stdlib/std/math/color.prime#L109)

- **`mix`** (`/std/math/ColorRGBA/mix`)

  ```prime
  mix([/std/math/ColorRGBA] self, [/std/math/ColorRGBA] other, [f32] t) -> /std/math/ColorRGBA
  ```

  Source: [`stdlib/std/math/color.prime:98`](../../../stdlib/std/math/color.prime#L98)

- **`mulScalar`** (`/std/math/ColorRGBA/mulScalar`)

  ```prime
  mulScalar([/std/math/ColorRGBA] self, [f32] s) -> /std/math/ColorRGBA
  ```

  Source: [`stdlib/std/math/color.prime:93`](../../../stdlib/std/math/color.prime#L93)

- **`toSRGBA`** (`/std/math/ColorRGBA/toSRGBA`)

  ```prime
  toSRGBA([/std/math/ColorRGBA] self) -> /std/math/ColorSRGBA
  ```

  Source: [`stdlib/std/math/color.prime:119`](../../../stdlib/std/math/color.prime#L119)

### `/std/math/ColorSRGB`

`struct` · `pure` · `effects(none)`

```prime
struct ColorSRGB
```

Gamma-encoded sRGB color with floating-point channels.

Source: [`stdlib/std/math/color.prime:130`](../../../stdlib/std/math/color.prime#L130)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `toLinear` | `pure` | `effects(none)` |  |

- **`toLinear`** (`/std/math/ColorSRGB/toLinear`)

  ```prime
  toLinear([/std/math/ColorSRGB] self) -> /std/math/ColorRGB
  ```

  Source: [`stdlib/std/math/color.prime:138`](../../../stdlib/std/math/color.prime#L138)

### `/std/math/ColorSRGBA`

`struct` · `pure` · `effects(none)`

```prime
struct ColorSRGBA
```

Gamma-encoded sRGBA color with floating-point channels.

Source: [`stdlib/std/math/color.prime:148`](../../../stdlib/std/math/color.prime#L148)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `toLinear` | `pure` | `effects(none)` |  |

- **`toLinear`** (`/std/math/ColorSRGBA/toLinear`)

  ```prime
  toLinear([/std/math/ColorSRGBA] self) -> /std/math/ColorRGBA
  ```

  Source: [`stdlib/std/math/color.prime:157`](../../../stdlib/std/math/color.prime#L157)

### `/std/math/Mat2`

`struct` · `pure` · `effects(none)`

```prime
struct Mat2
```

Source: [`stdlib/std/math/matrix.prime:5`](../../../stdlib/std/math/matrix.prime#L5)

### `/std/math/Mat3`

`struct` · `pure` · `effects(none)`

```prime
struct Mat3
```

Source: [`stdlib/std/math/matrix.prime:13`](../../../stdlib/std/math/matrix.prime#L13)

### `/std/math/Mat4`

`struct` · `pure` · `effects(none)`

```prime
struct Mat4
```

Source: [`stdlib/std/math/matrix.prime:26`](../../../stdlib/std/math/matrix.prime#L26)

### `/std/math/Quat`

`struct` · `pure` · `effects(none)`

```prime
struct Quat
```

Single-precision rotation quaternion with (x, y, z, w) components.

Source: [`stdlib/std/math/quaternion.prime:5`](../../../stdlib/std/math/quaternion.prime#L5)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `length` | `pure` | `effects(none)` | Return the Euclidean norm of this quaternion. |
| `lengthSquared` | `pure` | `effects(none)` |  |
| `normalize` | `pure` | `effects(none)` |  |
| `toNormalized` | `pure` | `effects(none)` | Return a unit-length copy of this quaternion, or self when length is non-positive. |

- **`length`** (`/std/math/Quat/length`)

  ```prime
  length([/std/math/Quat] self) -> f32
  ```

  Return the Euclidean norm of this quaternion.

  Source: [`stdlib/std/math/quaternion.prime:19`](../../../stdlib/std/math/quaternion.prime#L19)

- **`lengthSquared`** (`/std/math/Quat/lengthSquared`)

  ```prime
  lengthSquared([/std/math/Quat] self) -> f32
  ```

  Source: [`stdlib/std/math/quaternion.prime:14`](../../../stdlib/std/math/quaternion.prime#L14)

- **`normalize`** (`/std/math/Quat/normalize`)

  ```prime
  normalize([/std/math/Quat] self) -> /std/math/Quat
  ```

  Source: [`stdlib/std/math/quaternion.prime:39`](../../../stdlib/std/math/quaternion.prime#L39)

- **`toNormalized`** (`/std/math/Quat/toNormalized`)

  ```prime
  toNormalized([/std/math/Quat] self) -> /std/math/Quat
  ```

  Return a unit-length copy of this quaternion, or self when length is non-positive.

  Source: [`stdlib/std/math/quaternion.prime:24`](../../../stdlib/std/math/quaternion.prime#L24)

### `/std/math/Vec2`

`struct` · `pure` · `effects(none)`

```prime
struct Vec2
```

Two-component single-precision vector.

Source: [`stdlib/std/math/vector.prime:4`](../../../stdlib/std/math/vector.prime#L4)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `add` | `pure` | `effects(none)` |  |
| `divScalar` | `pure` | `effects(none)` |  |
| `dot` | `pure` | `effects(none)` | Return the dot product of self and other. |
| `length` | `pure` | `effects(none)` | Return the Euclidean length of this vector. |
| `lengthSquared` | `pure` | `effects(none)` | Return the squared Euclidean length of this vector. |
| `mix` | `pure` | `effects(none)` |  |
| `mulScalar` | `pure` | `effects(none)` |  |
| `normalize` | `pure` | `effects(none)` |  |
| `sub` | `pure` | `effects(none)` |  |
| `toNormalized` | `pure` | `effects(none)` | Return a unit-length copy of this vector, or self when length is non-positive. |

- **`add`** (`/std/math/Vec2/add`)

  ```prime
  add([/std/math/Vec2] self, [/std/math/Vec2] other) -> /std/math/Vec2
  ```

  Source: [`stdlib/std/math/vector.prime:26`](../../../stdlib/std/math/vector.prime#L26)

- **`divScalar`** (`/std/math/Vec2/divScalar`)

  ```prime
  divScalar([/std/math/Vec2] self, [f32] s) -> /std/math/Vec2
  ```

  Source: [`stdlib/std/math/vector.prime:41`](../../../stdlib/std/math/vector.prime#L41)

- **`dot`** (`/std/math/Vec2/dot`)

  ```prime
  dot([/std/math/Vec2] self, [/std/math/Vec2] other) -> f32
  ```

  Return the dot product of self and other.

  Source: [`stdlib/std/math/vector.prime:21`](../../../stdlib/std/math/vector.prime#L21)

- **`length`** (`/std/math/Vec2/length`)

  ```prime
  length([/std/math/Vec2] self) -> f32
  ```

  Return the Euclidean length of this vector.

  Source: [`stdlib/std/math/vector.prime:16`](../../../stdlib/std/math/vector.prime#L16)

- **`lengthSquared`** (`/std/math/Vec2/lengthSquared`)

  ```prime
  lengthSquared([/std/math/Vec2] self) -> f32
  ```

  Return the squared Euclidean length of this vector.

  Source: [`stdlib/std/math/vector.prime:11`](../../../stdlib/std/math/vector.prime#L11)

- **`mix`** (`/std/math/Vec2/mix`)

  ```prime
  mix([/std/math/Vec2] self, [/std/math/Vec2] other, [f32] t) -> /std/math/Vec2
  ```

  Source: [`stdlib/std/math/vector.prime:46`](../../../stdlib/std/math/vector.prime#L46)

- **`mulScalar`** (`/std/math/Vec2/mulScalar`)

  ```prime
  mulScalar([/std/math/Vec2] self, [f32] s) -> /std/math/Vec2
  ```

  Source: [`stdlib/std/math/vector.prime:36`](../../../stdlib/std/math/vector.prime#L36)

- **`normalize`** (`/std/math/Vec2/normalize`)

  ```prime
  normalize([/std/math/Vec2] self) -> /std/math/Vec2
  ```

  Source: [`stdlib/std/math/vector.prime:65`](../../../stdlib/std/math/vector.prime#L65)

- **`sub`** (`/std/math/Vec2/sub`)

  ```prime
  sub([/std/math/Vec2] self, [/std/math/Vec2] other) -> /std/math/Vec2
  ```

  Source: [`stdlib/std/math/vector.prime:31`](../../../stdlib/std/math/vector.prime#L31)

- **`toNormalized`** (`/std/math/Vec2/toNormalized`)

  ```prime
  toNormalized([/std/math/Vec2] self) -> /std/math/Vec2
  ```

  Return a unit-length copy of this vector, or self when length is non-positive.

  Source: [`stdlib/std/math/vector.prime:55`](../../../stdlib/std/math/vector.prime#L55)

### `/std/math/Vec3`

`struct` · `pure` · `effects(none)`

```prime
struct Vec3
```

Three-component single-precision vector.

Source: [`stdlib/std/math/vector.prime:110`](../../../stdlib/std/math/vector.prime#L110)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `add` | `pure` | `effects(none)` |  |
| `cross` | `pure` | `effects(none)` | Return the 3D cross product of self and other. |
| `divScalar` | `pure` | `effects(none)` |  |
| `dot` | `pure` | `effects(none)` |  |
| `length` | `pure` | `effects(none)` |  |
| `lengthSquared` | `pure` | `effects(none)` |  |
| `mix` | `pure` | `effects(none)` |  |
| `mulScalar` | `pure` | `effects(none)` |  |
| `normalize` | `pure` | `effects(none)` |  |
| `reflect` | `pure` | `effects(none)` |  |
| `refract` | `pure` | `effects(none)` |  |
| `sub` | `pure` | `effects(none)` |  |
| `toNormalized` | `pure` | `effects(none)` |  |

- **`add`** (`/std/math/Vec3/add`)

  ```prime
  add([/std/math/Vec3] self, [/std/math/Vec3] other) -> /std/math/Vec3
  ```

  Source: [`stdlib/std/math/vector.prime:133`](../../../stdlib/std/math/vector.prime#L133)

- **`cross`** (`/std/math/Vec3/cross`)

  ```prime
  cross([/std/math/Vec3] self, [/std/math/Vec3] other) -> /std/math/Vec3
  ```

  Return the 3D cross product of self and other.

  Source: [`stdlib/std/math/vector.prime:178`](../../../stdlib/std/math/vector.prime#L178)

- **`divScalar`** (`/std/math/Vec3/divScalar`)

  ```prime
  divScalar([/std/math/Vec3] self, [f32] s) -> /std/math/Vec3
  ```

  Source: [`stdlib/std/math/vector.prime:148`](../../../stdlib/std/math/vector.prime#L148)

- **`dot`** (`/std/math/Vec3/dot`)

  ```prime
  dot([/std/math/Vec3] self, [/std/math/Vec3] other) -> f32
  ```

  Source: [`stdlib/std/math/vector.prime:128`](../../../stdlib/std/math/vector.prime#L128)

- **`length`** (`/std/math/Vec3/length`)

  ```prime
  length([/std/math/Vec3] self) -> f32
  ```

  Source: [`stdlib/std/math/vector.prime:123`](../../../stdlib/std/math/vector.prime#L123)

- **`lengthSquared`** (`/std/math/Vec3/lengthSquared`)

  ```prime
  lengthSquared([/std/math/Vec3] self) -> f32
  ```

  Source: [`stdlib/std/math/vector.prime:118`](../../../stdlib/std/math/vector.prime#L118)

- **`mix`** (`/std/math/Vec3/mix`)

  ```prime
  mix([/std/math/Vec3] self, [/std/math/Vec3] other, [f32] t) -> /std/math/Vec3
  ```

  Source: [`stdlib/std/math/vector.prime:153`](../../../stdlib/std/math/vector.prime#L153)

- **`mulScalar`** (`/std/math/Vec3/mulScalar`)

  ```prime
  mulScalar([/std/math/Vec3] self, [f32] s) -> /std/math/Vec3
  ```

  Source: [`stdlib/std/math/vector.prime:143`](../../../stdlib/std/math/vector.prime#L143)

- **`normalize`** (`/std/math/Vec3/normalize`)

  ```prime
  normalize([/std/math/Vec3] self) -> /std/math/Vec3
  ```

  Source: [`stdlib/std/math/vector.prime:173`](../../../stdlib/std/math/vector.prime#L173)

- **`reflect`** (`/std/math/Vec3/reflect`)

  ```prime
  reflect([/std/math/Vec3] self, [/std/math/Vec3] normal) -> /std/math/Vec3
  ```

  Source: [`stdlib/std/math/vector.prime:187`](../../../stdlib/std/math/vector.prime#L187)

- **`refract`** (`/std/math/Vec3/refract`)

  ```prime
  refract([/std/math/Vec3] self, [/std/math/Vec3] normal, [f32] ior) -> /std/math/Vec3
  ```

  Source: [`stdlib/std/math/vector.prime:193`](../../../stdlib/std/math/vector.prime#L193)

- **`sub`** (`/std/math/Vec3/sub`)

  ```prime
  sub([/std/math/Vec3] self, [/std/math/Vec3] other) -> /std/math/Vec3
  ```

  Source: [`stdlib/std/math/vector.prime:138`](../../../stdlib/std/math/vector.prime#L138)

- **`toNormalized`** (`/std/math/Vec3/toNormalized`)

  ```prime
  toNormalized([/std/math/Vec3] self) -> /std/math/Vec3
  ```

  Source: [`stdlib/std/math/vector.prime:163`](../../../stdlib/std/math/vector.prime#L163)

### `/std/math/Vec4`

`struct` · `pure` · `effects(none)`

```prime
struct Vec4
```

Four-component single-precision vector.

Source: [`stdlib/std/math/vector.prime:262`](../../../stdlib/std/math/vector.prime#L262)

#### Methods

| Method | Purity | Effects | Summary |
| --- | --- | --- | --- |
| `add` | `pure` | `effects(none)` |  |
| `divScalar` | `pure` | `effects(none)` |  |
| `dot` | `pure` | `effects(none)` |  |
| `length` | `pure` | `effects(none)` |  |
| `lengthSquared` | `pure` | `effects(none)` |  |
| `mix` | `pure` | `effects(none)` |  |
| `mulScalar` | `pure` | `effects(none)` |  |
| `normalize` | `pure` | `effects(none)` |  |
| `sub` | `pure` | `effects(none)` |  |
| `toNormalized` | `pure` | `effects(none)` |  |

- **`add`** (`/std/math/Vec4/add`)

  ```prime
  add([/std/math/Vec4] self, [/std/math/Vec4] other) -> /std/math/Vec4
  ```

  Source: [`stdlib/std/math/vector.prime:286`](../../../stdlib/std/math/vector.prime#L286)

- **`divScalar`** (`/std/math/Vec4/divScalar`)

  ```prime
  divScalar([/std/math/Vec4] self, [f32] s) -> /std/math/Vec4
  ```

  Source: [`stdlib/std/math/vector.prime:301`](../../../stdlib/std/math/vector.prime#L301)

- **`dot`** (`/std/math/Vec4/dot`)

  ```prime
  dot([/std/math/Vec4] self, [/std/math/Vec4] other) -> f32
  ```

  Source: [`stdlib/std/math/vector.prime:281`](../../../stdlib/std/math/vector.prime#L281)

- **`length`** (`/std/math/Vec4/length`)

  ```prime
  length([/std/math/Vec4] self) -> f32
  ```

  Source: [`stdlib/std/math/vector.prime:276`](../../../stdlib/std/math/vector.prime#L276)

- **`lengthSquared`** (`/std/math/Vec4/lengthSquared`)

  ```prime
  lengthSquared([/std/math/Vec4] self) -> f32
  ```

  Source: [`stdlib/std/math/vector.prime:271`](../../../stdlib/std/math/vector.prime#L271)

- **`mix`** (`/std/math/Vec4/mix`)

  ```prime
  mix([/std/math/Vec4] self, [/std/math/Vec4] other, [f32] t) -> /std/math/Vec4
  ```

  Source: [`stdlib/std/math/vector.prime:306`](../../../stdlib/std/math/vector.prime#L306)

- **`mulScalar`** (`/std/math/Vec4/mulScalar`)

  ```prime
  mulScalar([/std/math/Vec4] self, [f32] s) -> /std/math/Vec4
  ```

  Source: [`stdlib/std/math/vector.prime:296`](../../../stdlib/std/math/vector.prime#L296)

- **`normalize`** (`/std/math/Vec4/normalize`)

  ```prime
  normalize([/std/math/Vec4] self) -> /std/math/Vec4
  ```

  Source: [`stdlib/std/math/vector.prime:327`](../../../stdlib/std/math/vector.prime#L327)

- **`sub`** (`/std/math/Vec4/sub`)

  ```prime
  sub([/std/math/Vec4] self, [/std/math/Vec4] other) -> /std/math/Vec4
  ```

  Source: [`stdlib/std/math/vector.prime:291`](../../../stdlib/std/math/vector.prime#L291)

- **`toNormalized`** (`/std/math/Vec4/toNormalized`)

  ```prime
  toNormalized([/std/math/Vec4] self) -> /std/math/Vec4
  ```

  Source: [`stdlib/std/math/vector.prime:317`](../../../stdlib/std/math/vector.prime#L317)

## Free Functions

### `/std/math/linearToSrgbChannel`

`function` · `pure` · `effects(none)`

```prime
linearToSrgbChannel([f32] c) -> f32
```

Convert a single linear channel in [0, 1] to sRGB space.

Source: [`stdlib/std/math/color.prime:13`](../../../stdlib/std/math/color.prime#L13)

### `/std/math/mat3_to_quat`

`function` · `pure` · `effects(none)`

```prime
mat3_to_quat([/std/math/Mat3] value) -> /std/math/Quat
```

Convert a 3x3 orthonormal rotation matrix to a unit quaternion.

Source: [`stdlib/std/math/quaternion.prime:148`](../../../stdlib/std/math/quaternion.prime#L148)

### `/std/math/quat_to_mat3`

`function` · `pure` · `effects(none)`

```prime
quat_to_mat3([/std/math/Quat] value) -> /std/math/Mat3
```

Convert a quaternion rotation to a 3x3 rotation matrix.

Source: [`stdlib/std/math/quaternion.prime:112`](../../../stdlib/std/math/quaternion.prime#L112)

### `/std/math/quat_to_mat4`

`function` · `pure` · `effects(none)`

```prime
quat_to_mat4([/std/math/Quat] value) -> /std/math/Mat4
```

Convert a quaternion rotation to a 4x4 affine rotation matrix.

Source: [`stdlib/std/math/quaternion.prime:137`](../../../stdlib/std/math/quaternion.prime#L137)

### `/std/math/srgbToLinearChannel`

`function` · `pure` · `effects(none)`

```prime
srgbToLinearChannel([f32] c) -> f32
```

Convert a single sRGB channel in [0, 1] to linear space.

Source: [`stdlib/std/math/color.prime:4`](../../../stdlib/std/math/color.prime#L4)
