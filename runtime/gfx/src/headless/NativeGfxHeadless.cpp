#include "primec/gfx/NativeGfx.h"

#include "NativeGfxHeadlessPng.h"
#include "NativeGfxHeadlessShader.h"
#include "primec/ui/NativeUi.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace {

struct Vec4 {
  float x, y, z, w;
};

struct Vec3 {
  float x, y, z;
};

struct CpuMesh {
  int32_t vp = 0;
  std::vector<PsGfxMeshVertex> tris;
  std::vector<uint8_t> customVerts;
  size_t customStride = 0;
  std::vector<PsGfxLineSegment> lines;
  std::vector<PsGfxPointSprite> points;
};

struct CpuTexture {
  int32_t vp = 0;
  int32_t width = 0;
  int32_t height = 0;
  std::vector<uint8_t> rgba;
};

struct CpuPipeline {
  int32_t vp = 0;
  int32_t preset = PS_GFX_PRESET_SHADED;
  int32_t sampleCount = 1;
  bool depthTest = true;
  bool depthWrite = true;
  int32_t blendMode = PS_GFX_BLEND_ALPHA;
  bool isCustom = false;
  int32_t primitiveKind = PS_GFX_PRIMITIVE_TRIANGLES;
  const PsGfxShaderDesc *vertDesc = nullptr;
  const PsGfxShaderDesc *fragDesc = nullptr;
};

struct CpuPass {
  int32_t vp = 0;
  int32_t activePipeline = 0;
  int32_t boundTex[8] = {};
  std::vector<uint8_t> uniforms;
  bool active = false;
};

inline Vec4 mulMatVec(const float m[16], Vec4 v) {
  return {
      m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3] * v.w,
      m[4] * v.x + m[5] * v.y + m[6] * v.z + m[7] * v.w,
      m[8] * v.x + m[9] * v.y + m[10] * v.z + m[11] * v.w,
      m[12] * v.x + m[13] * v.y + m[14] * v.z + m[15] * v.w,
  };
}

inline Vec3 mulMatNormal(const float m[16], Vec3 n) {
  const Vec3 c0{m[0], m[4], m[8]};
  const Vec3 c1{m[1], m[5], m[9]};
  const Vec3 c2{m[2], m[6], m[10]};
  const Vec3 cross12{
      c1.y * c2.z - c1.z * c2.y, c1.z * c2.x - c1.x * c2.z, c1.x * c2.y - c1.y * c2.x};
  const float det = c0.x * cross12.x + c0.y * cross12.y + c0.z * cross12.z;
  if (std::fabs(det) > 1e-8f) {
    const float inv = 1.0f / det;
    const Vec3 cross20{
        c2.y * c0.z - c2.z * c0.y, c2.z * c0.x - c2.x * c0.z, c2.x * c0.y - c2.y * c0.x};
    const Vec3 cross01{
        c0.y * c1.z - c0.z * c1.y, c0.z * c1.x - c0.x * c1.z, c0.x * c1.y - c0.y * c1.x};
    return {(cross12.x * n.x + cross20.x * n.y + cross01.x * n.z) * inv,
            (cross12.y * n.x + cross20.y * n.y + cross01.y * n.z) * inv,
            (cross12.z * n.x + cross20.z * n.y + cross01.z * n.z) * inv};
  }
  return {m[0] * n.x + m[1] * n.y + m[2] * n.z,
          m[4] * n.x + m[5] * n.y + m[6] * n.z,
          m[8] * n.x + m[9] * n.y + m[10] * n.z};
}

inline float dot3(Vec3 a, Vec3 b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 normalize3(Vec3 v, Vec3 fallback) {
  const float len = std::sqrt(dot3(v, v));
  if (len <= 1e-6f) {
    return fallback;
  }
  return {v.x / len, v.y / len, v.z / len};
}

inline float clampf(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

inline uint8_t toU8(float c) {
  return static_cast<uint8_t>(std::lround(clampf(c, 0.0f, 1.0f) * 255.0f));
}

inline void mat4ToArray(const PsGfxMat4 &m, float out[16]) {
  out[0] = m.m00;
  out[1] = m.m01;
  out[2] = m.m02;
  out[3] = m.m03;
  out[4] = m.m10;
  out[5] = m.m11;
  out[6] = m.m12;
  out[7] = m.m13;
  out[8] = m.m20;
  out[9] = m.m21;
  out[10] = m.m22;
  out[11] = m.m23;
  out[12] = m.m30;
  out[13] = m.m31;
  out[14] = m.m32;
  out[15] = m.m33;
}

inline void camVPToArray(const PsGfxCamera &c, float out[16]) {
  out[0] = c.vp00;
  out[1] = c.vp01;
  out[2] = c.vp02;
  out[3] = c.vp03;
  out[4] = c.vp10;
  out[5] = c.vp11;
  out[6] = c.vp12;
  out[7] = c.vp13;
  out[8] = c.vp20;
  out[9] = c.vp21;
  out[10] = c.vp22;
  out[11] = c.vp23;
  out[12] = c.vp30;
  out[13] = c.vp31;
  out[14] = c.vp32;
  out[15] = c.vp33;
}

struct HeadlessVp {
  int32_t id = 0;
  uint64_t canvasHandle = 0;
  int32_t width = 800;
  int32_t height = 600;
  PsGfxRect rect = {0.0f, 0.0f, 800.0f, 600.0f};
  float clearR = 0.14f, clearG = 0.16f, clearB = 0.19f, clearA = 1.0f;
  bool gridEnabled = true;
  int32_t gridPlane = 0;
  float gridExtent = 6.0f;
  float gridSpacing = 0.5f;
  bool gridDrawnThisFrame = false;

  PsGfxCamera activeCam{};
  float activeVP[16] = {};
  std::vector<uint8_t> color;
  std::vector<float> depth;
  uint32_t nonzeroPixels = 0;
  uint32_t presentedFrames = 0;

  void ensureBuffers() {
    const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (color.size() != count * 4u) {
      color.assign(count * 4u, 0);
    }
    if (depth.size() != count) {
      depth.assign(count, 1.0f);
    }
  }

  void clearColorBuf() {
    ensureBuffers();
    const uint8_t cr = toU8(clearR);
    const uint8_t cg = toU8(clearG);
    const uint8_t cb = toU8(clearB);
    const uint8_t ca = toU8(clearA);
    const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
    for (size_t i = 0; i < count; ++i) {
      const size_t p = i * 4u;
      color[p + 0] = cr;
      color[p + 1] = cg;
      color[p + 2] = cb;
      color[p + 3] = ca;
    }
  }

  void clearDepthBuf() {
    ensureBuffers();
    std::fill(depth.begin(), depth.end(), 1.0f);
  }

  void blendPixel(int32_t x,
                  int32_t y,
                  float z,
                  float r,
                  float g,
                  float b,
                  float a,
                  bool depthTest,
                  bool depthWrite,
                  int32_t blendMode) {
    if (x < 0 || y < 0 || x >= width || y >= height || z < 0.0f || z > 1.0f) {
      return;
    }
    const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x);
    if (depthTest && z > depth[idx]) {
      return;
    }
    if (depthWrite) {
      depth[idx] = z;
    }
    const size_t p = idx * 4u;
    if (blendMode == PS_GFX_BLEND_OPAQUE) {
      color[p + 0] = toU8(r);
      color[p + 1] = toU8(g);
      color[p + 2] = toU8(b);
      color[p + 3] = 255;
      return;
    }
    const float sa = clampf(a, 0.0f, 1.0f);
    if (sa <= 0.0f) {
      return;
    }
    const float dr = color[p + 0] / 255.0f;
    const float dg = color[p + 1] / 255.0f;
    const float db = color[p + 2] / 255.0f;
    const float da = color[p + 3] / 255.0f;
    color[p + 0] = toU8(r * sa + dr * (1.0f - sa));
    color[p + 1] = toU8(g * sa + dg * (1.0f - sa));
    color[p + 2] = toU8(b * sa + db * (1.0f - sa));
    color[p + 3] = toU8(sa + da * (1.0f - sa));
  }

  void drawLineWorld(Vec3 a,
                     Vec3 b,
                     const float model[16],
                     float r,
                     float g,
                     float bl,
                     float al,
                     float lineWidth,
                     bool depthTest,
                     bool depthWrite,
                     int32_t blendMode) {
    const Vec4 wa = mulMatVec(model, {a.x, a.y, a.z, 1.0f});
    const Vec4 wb = mulMatVec(model, {b.x, b.y, b.z, 1.0f});
    Vec4 ca = mulMatVec(activeVP, wa);
    Vec4 cb = mulMatVec(activeVP, wb);
    const float wMin = 1e-4f;
    if (ca.w < wMin && cb.w < wMin) {
      return;
    }
    if (ca.w < wMin) {
      const float t = (wMin - ca.w) / (cb.w - ca.w);
      ca = {ca.x + (cb.x - ca.x) * t,
            ca.y + (cb.y - ca.y) * t,
            ca.z + (cb.z - ca.z) * t,
            ca.w + (cb.w - ca.w) * t};
    } else if (cb.w < wMin) {
      const float t = (wMin - cb.w) / (ca.w - cb.w);
      cb = {cb.x + (ca.x - cb.x) * t,
            cb.y + (ca.y - cb.y) * t,
            cb.z + (ca.z - cb.z) * t,
            cb.w + (ca.w - cb.w) * t};
    }
    const float invWa = 1.0f / ca.w;
    const float invWb = 1.0f / cb.w;
    const float ax = (ca.x * invWa * 0.5f + 0.5f) * width;
    const float ay = (0.5f - ca.y * invWa * 0.5f) * height;
    const float az = ca.z * invWa;
    const float bx = (cb.x * invWb * 0.5f + 0.5f) * width;
    const float by = (0.5f - cb.y * invWb * 0.5f) * height;
    const float bz = cb.z * invWb;

    const float radius = std::max(0.5f, lineWidth * 0.5f);
    const int32_t minX =
        std::max(0, static_cast<int32_t>(std::floor(std::min(ax, bx) - radius - 1.0f)));
    const int32_t maxX =
        std::min(width - 1, static_cast<int32_t>(std::ceil(std::max(ax, bx) + radius + 1.0f)));
    const int32_t minY =
        std::max(0, static_cast<int32_t>(std::floor(std::min(ay, by) - radius - 1.0f)));
    const int32_t maxY =
        std::min(height - 1, static_cast<int32_t>(std::ceil(std::max(ay, by) + radius + 1.0f)));
    const float dx = bx - ax;
    const float dy = by - ay;
    const float lenSq = dx * dx + dy * dy;
    const float rSq = radius * radius;
    for (int32_t y = minY; y <= maxY; ++y) {
      const float py = static_cast<float>(y) + 0.5f;
      for (int32_t x = minX; x <= maxX; ++x) {
        const float px = static_cast<float>(x) + 0.5f;
        const float t =
            lenSq > 1e-6f ? clampf(((px - ax) * dx + (py - ay) * dy) / lenSq, 0.0f, 1.0f) : 0.0f;
        const float ddx = px - (ax + t * dx);
        const float ddy = py - (ay + t * dy);
        if (ddx * ddx + ddy * ddy <= rSq) {
          blendPixel(x, y, az + t * (bz - az), r, g, bl, al, depthTest, depthWrite, blendMode);
        }
      }
    }
  }

  void drawPointWorld(const PsGfxPointSprite &pt,
                      const float model[16],
                      bool depthTest,
                      bool depthWrite,
                      int32_t blendMode) {
    const Vec4 wp = mulMatVec(model, {pt.px, pt.py, pt.pz, 1.0f});
    const Vec4 cp = mulMatVec(activeVP, wp);
    if (cp.w < 1e-4f) {
      return;
    }
    const float invW = 1.0f / cp.w;
    const float sx = (cp.x * invW * 0.5f + 0.5f) * width;
    const float sy = (0.5f - cp.y * invW * 0.5f) * height;
    const float sz = cp.z * invW;
    const float half = std::max(1.0f, pt.size * 0.5f);
    const int32_t minX = std::max(0, static_cast<int32_t>(std::floor(sx - half)));
    const int32_t maxX = std::min(width - 1, static_cast<int32_t>(std::ceil(sx + half)));
    const int32_t minY = std::max(0, static_cast<int32_t>(std::floor(sy - half)));
    const int32_t maxY = std::min(height - 1, static_cast<int32_t>(std::ceil(sy + half)));
    for (int32_t y = minY; y <= maxY; ++y) {
      for (int32_t x = minX; x <= maxX; ++x) {
        blendPixel(x, y, sz, pt.r, pt.g, pt.b, pt.a, depthTest, depthWrite, blendMode);
      }
    }
  }

  void drawTriangle(const PsGfxMeshVertex &v0,
                    const PsGfxMeshVertex &v1,
                    const PsGfxMeshVertex &v2,
                    const float model[16],
                    const CpuTexture *tex,
                    float debugAlpha,
                    bool depthTest,
                    bool depthWrite,
                    int32_t blendMode) {
    const Vec4 w0 = mulMatVec(model, {v0.px, v0.py, v0.pz, 1.0f});
    const Vec4 w1 = mulMatVec(model, {v1.px, v1.py, v1.pz, 1.0f});
    const Vec4 w2 = mulMatVec(model, {v2.px, v2.py, v2.pz, 1.0f});
    const Vec4 c0 = mulMatVec(activeVP, w0);
    const Vec4 c1 = mulMatVec(activeVP, w1);
    const Vec4 c2 = mulMatVec(activeVP, w2);
    if (c0.w < 1e-4f || c1.w < 1e-4f || c2.w < 1e-4f) {
      return;
    }
    const float iw0 = 1.0f / c0.w, iw1 = 1.0f / c1.w, iw2 = 1.0f / c2.w;
    const float x0 = (c0.x * iw0 * 0.5f + 0.5f) * width;
    const float y0 = (0.5f - c0.y * iw0 * 0.5f) * height;
    const float z0 = c0.z * iw0;
    const float x1 = (c1.x * iw1 * 0.5f + 0.5f) * width;
    const float y1 = (0.5f - c1.y * iw1 * 0.5f) * height;
    const float z1 = c1.z * iw1;
    const float x2 = (c2.x * iw2 * 0.5f + 0.5f) * width;
    const float y2 = (0.5f - c2.y * iw2 * 0.5f) * height;
    const float z2 = c2.z * iw2;
    const float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (std::fabs(area) < 1e-5f) {
      return;
    }
    const float invArea = 1.0f / area;

    const Vec3 n0 = normalize3(mulMatNormal(model, {v0.nx, v0.ny, v0.nz}), {0.0f, 1.0f, 0.0f});
    const Vec3 n1 = normalize3(mulMatNormal(model, {v1.nx, v1.ny, v1.nz}), {0.0f, 1.0f, 0.0f});
    const Vec3 n2 = normalize3(mulMatNormal(model, {v2.nx, v2.ny, v2.nz}), {0.0f, 1.0f, 0.0f});
    const Vec3 L = normalize3({activeCam.lightDirX, activeCam.lightDirY, activeCam.lightDirZ},
                              normalize3({0.45f, 0.78f, 0.42f}, {0.0f, 1.0f, 0.0f}));
    const Vec3 eye = {activeCam.eyeX, activeCam.eyeY, activeCam.eyeZ};

    const int32_t minX = std::max(0, static_cast<int32_t>(std::floor(std::min({x0, x1, x2}))));
    const int32_t maxX =
        std::min(width - 1, static_cast<int32_t>(std::ceil(std::max({x0, x1, x2}))));
    const int32_t minY = std::max(0, static_cast<int32_t>(std::floor(std::min({y0, y1, y2}))));
    const int32_t maxY =
        std::min(height - 1, static_cast<int32_t>(std::ceil(std::max({y0, y1, y2}))));

    for (int32_t y = minY; y <= maxY; ++y) {
      const float py = static_cast<float>(y) + 0.5f;
      for (int32_t x = minX; x <= maxX; ++x) {
        const float px = static_cast<float>(x) + 0.5f;
        const float b0 = ((x1 - px) * (y2 - py) - (y1 - py) * (x2 - px)) * invArea;
        const float b1 = ((x2 - px) * (y0 - py) - (y2 - py) * (x0 - px)) * invArea;
        const float b2 = 1.0f - b0 - b1;
        if (b0 < -1e-5f || b1 < -1e-5f || b2 < -1e-5f) {
          continue;
        }
        const float z = b0 * z0 + b1 * z1 + b2 * z2 + 0.0005f;
        if (z < 0.0f || z > 1.0f) {
          continue;
        }
        const size_t idx =
            static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x);
        if (depthTest && z > depth[idx]) {
          continue;
        }
        const float pw = b0 * iw0 + b1 * iw1 + b2 * iw2;
        if (pw <= 1e-8f) {
          continue;
        }
        const float invPw = 1.0f / pw;
        const float k0 = b0 * iw0 * invPw;
        const float k1 = b1 * iw1 * invPw;
        const float k2 = b2 * iw2 * invPw;

        Vec3 N = normalize3({k0 * n0.x + k1 * n1.x + k2 * n2.x,
                             k0 * n0.y + k1 * n1.y + k2 * n2.y,
                             k0 * n0.z + k1 * n1.z + k2 * n2.z},
                            {0.0f, 1.0f, 0.0f});
        const Vec3 wp = {k0 * w0.x + k1 * w1.x + k2 * w2.x,
                         k0 * w0.y + k1 * w1.y + k2 * w2.y,
                         k0 * w0.z + k1 * w1.z + k2 * w2.z};
        const Vec3 V = normalize3({eye.x - wp.x, eye.y - wp.y, eye.z - wp.z}, {0.0f, 0.0f, 1.0f});
        const bool isBack = dot3(N, V) < 0.0f;
        if (isBack) {
          N = {-N.x, -N.y, -N.z};
        }
        const Vec3 H = normalize3({L.x + V.x, L.y + V.y, L.z + V.z}, L);
        const float ndotl = std::max(dot3(N, L), 0.0f);
        const float spec = std::pow(std::max(dot3(N, H), 0.0f), 32.0f) * 0.22f;
        const float hemi = 0.5f + 0.5f * N.y;
        const float ambR = 0.18f + (0.36f - 0.18f) * hemi;
        const float ambG = 0.20f + (0.39f - 0.20f) * hemi;
        const float ambB = 0.24f + (0.44f - 0.24f) * hemi;

        float br = k0 * v0.r + k1 * v1.r + k2 * v2.r;
        float bg = k0 * v0.g + k1 * v1.g + k2 * v2.g;
        float bb = k0 * v0.b + k1 * v1.b + k2 * v2.b;
        float ba = k0 * v0.a + k1 * v1.a + k2 * v2.a;
        if (tex != nullptr && tex->width > 0 && tex->height > 0 && !tex->rgba.empty()) {
          float tu = k0 * v0.u + k1 * v1.u + k2 * v2.u;
          float tv = k0 * v0.v + k1 * v1.v + k2 * v2.v;
          tu -= std::floor(tu);
          tv -= std::floor(tv);
          const int32_t tx = std::clamp(static_cast<int32_t>(tu * tex->width), 0, tex->width - 1);
          const int32_t ty = std::clamp(static_cast<int32_t>(tv * tex->height), 0, tex->height - 1);
          const size_t tp = (static_cast<size_t>(ty) * static_cast<size_t>(tex->width) +
                             static_cast<size_t>(tx)) *
                            4u;
          br *= tex->rgba[tp + 0] / 255.0f;
          bg *= tex->rgba[tp + 1] / 255.0f;
          bb *= tex->rgba[tp + 2] / 255.0f;
          ba *= tex->rgba[tp + 3] / 255.0f;
        }
        float lr = br * (ambR + 0.76f * ndotl) + spec;
        float lg = bg * (ambG + 0.78f * ndotl) + spec;
        float lb = bb * (ambB + 0.80f * ndotl) + spec;
        if (isBack) {
          lr *= 0.88f;
          lg *= 0.84f;
          lb *= 0.92f;
        }
        blendPixel(x,
                   y,
                   z,
                   clampf(lr, 0.0f, 1.0f),
                   clampf(lg, 0.0f, 1.0f),
                   clampf(lb, 0.0f, 1.0f),
                   ba * debugAlpha,
                   depthTest,
                   depthWrite,
                   blendMode);
      }
    }
  }

  void drawGrid() {
    if (!gridEnabled || gridSpacing <= 1e-4f || gridExtent <= 0.0f) {
      return;
    }
    const int steps = static_cast<int>(std::floor(gridExtent / gridSpacing));
    const float ext = static_cast<float>(steps) * gridSpacing;
    static const float kId[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    auto pt = [&](float a, float b) -> Vec3 {
      if (gridPlane == 1)
        return {a, b, 0.0f};
      if (gridPlane == 2)
        return {0.0f, a, b};
      return {a, 0.0f, b};
    };
    for (int i = -steps; i <= steps; ++i) {
      const float p = static_cast<float>(i) * gridSpacing;
      if (i == 0) {
        drawLineWorld(pt(p, -ext),
                      pt(p, ext),
                      kId,
                      0.55f,
                      0.28f,
                      0.28f,
                      0.9f,
                      1.5f,
                      true,
                      true,
                      PS_GFX_BLEND_ALPHA);
        drawLineWorld(pt(-ext, p),
                      pt(ext, p),
                      kId,
                      0.28f,
                      0.42f,
                      0.62f,
                      0.9f,
                      1.5f,
                      true,
                      true,
                      PS_GFX_BLEND_ALPHA);
      } else if (i % 4 == 0) {
        drawLineWorld(pt(p, -ext),
                      pt(p, ext),
                      kId,
                      0.30f,
                      0.33f,
                      0.38f,
                      0.75f,
                      1.0f,
                      true,
                      true,
                      PS_GFX_BLEND_ALPHA);
        drawLineWorld(pt(-ext, p),
                      pt(ext, p),
                      kId,
                      0.30f,
                      0.33f,
                      0.38f,
                      0.75f,
                      1.0f,
                      true,
                      true,
                      PS_GFX_BLEND_ALPHA);
      } else {
        drawLineWorld(pt(p, -ext),
                      pt(p, ext),
                      kId,
                      0.22f,
                      0.24f,
                      0.28f,
                      0.55f,
                      0.75f,
                      true,
                      true,
                      PS_GFX_BLEND_ALPHA);
        drawLineWorld(pt(-ext, p),
                      pt(ext, p),
                      kId,
                      0.22f,
                      0.24f,
                      0.28f,
                      0.55f,
                      0.75f,
                      true,
                      true,
                      PS_GFX_BLEND_ALPHA);
      }
    }
  }
};

struct HeadlessGfxState {
  int32_t nextVp = 1;
  int32_t nextMesh = 1;
  int32_t nextTex = 1;
  int32_t nextPipeline = 1;
  int32_t nextPass = 1;
  std::map<int32_t, HeadlessVp *> vps;
  std::map<int32_t, CpuMesh> meshes;
  std::map<int32_t, CpuTexture> textures;
  std::map<int32_t, CpuPipeline> pipelines;
  std::map<int32_t, CpuPass> passes;
};

HeadlessGfxState &state() {
  static HeadlessGfxState s;
  return s;
}

HeadlessVp *getVp(int32_t id) {
  auto it = state().vps.find(id);
  return it != state().vps.end() ? it->second : nullptr;
}

} // namespace

extern "C" {

int32_t ps_gfx_viewport_create(uint64_t /*windowHandle*/, int32_t initWidth, int32_t initHeight) {
  auto *vp = new HeadlessVp();
  vp->id = state().nextVp++;
  vp->width = initWidth > 0 ? initWidth : 800;
  vp->height = initHeight > 0 ? initHeight : 600;
  vp->rect = {0.0f, 0.0f, static_cast<float>(vp->width), static_cast<float>(vp->height)};
  vp->ensureBuffers();
  state().vps[vp->id] = vp;
  return vp->id;
}

void ps_gfx_viewport_destroy(int32_t vp) {
  auto &st = state();
  auto it = st.vps.find(vp);
  if (it == st.vps.end()) {
    return;
  }
  for (auto mit = st.meshes.begin(); mit != st.meshes.end();) {
    mit = (mit->second.vp == vp) ? st.meshes.erase(mit) : std::next(mit);
  }
  for (auto tit = st.textures.begin(); tit != st.textures.end();) {
    tit = (tit->second.vp == vp) ? st.textures.erase(tit) : std::next(tit);
  }
  for (auto pit = st.pipelines.begin(); pit != st.pipelines.end();) {
    pit = (pit->second.vp == vp) ? st.pipelines.erase(pit) : std::next(pit);
  }
  for (auto psit = st.passes.begin(); psit != st.passes.end();) {
    psit = (psit->second.vp == vp) ? st.passes.erase(psit) : std::next(psit);
  }
  delete it->second;
  st.vps.erase(it);
}

void ps_gfx_viewport_place_on_canvas(
    int32_t vp, uint64_t canvasHandle, float x, float y, float width, float height) {
  HeadlessVp *h = getVp(vp);
  if (h == nullptr) {
    return;
  }
  h->canvasHandle = canvasHandle;
  h->rect = {x, y, width, height};
  if (width > 1.0f) {
    h->width = static_cast<int32_t>(std::lround(width));
  }
  if (height > 1.0f) {
    h->height = static_cast<int32_t>(std::lround(height));
  }
  h->ensureBuffers();
}

void ps_gfx_viewport_set_clear_color(int32_t vp, float r, float g, float b, float a) {
  if (HeadlessVp *h = getVp(vp)) {
    h->clearR = r;
    h->clearG = g;
    h->clearB = b;
    h->clearA = a;
  }
}

void ps_gfx_viewport_set_grid(
    int32_t vp, bool enabled, int32_t plane, float halfExtent, float spacing) {
  if (HeadlessVp *h = getVp(vp)) {
    h->gridEnabled = enabled;
    h->gridPlane = plane;
    h->gridExtent = halfExtent;
    h->gridSpacing = spacing;
  }
}

int32_t ps_gfx_mesh_create(int32_t vp) {
  if (getVp(vp) == nullptr) {
    return 0;
  }
  const int32_t token = state().nextMesh++;
  CpuMesh mesh;
  mesh.vp = vp;
  state().meshes[token] = std::move(mesh);
  return token;
}

void ps_gfx_mesh_destroy(int32_t meshToken) {
  state().meshes.erase(meshToken);
}

void ps_gfx_mesh_clear(int32_t meshToken) {
  auto it = state().meshes.find(meshToken);
  if (it != state().meshes.end()) {
    it->second.tris.clear();
    it->second.customVerts.clear();
    it->second.customStride = 0;
    it->second.lines.clear();
    it->second.points.clear();
  }
}

void ps_gfx_mesh_set_triangles(int32_t meshToken, const void *bytes, size_t byteLen) {
  auto it = state().meshes.find(meshToken);
  if (it == state().meshes.end()) {
    return;
  }
  const size_t count = (bytes != nullptr) ? (byteLen / sizeof(PsGfxMeshVertex)) : 0u;
  it->second.tris.resize(count);
  it->second.customVerts.clear();
  it->second.customStride = 0;
  if (count > 0) {
    std::memcpy(it->second.tris.data(), bytes, count * sizeof(PsGfxMeshVertex));
  }
}

void ps_gfx_mesh_set_vertices(int32_t meshToken,
                              const void *bytes,
                              size_t byteLen,
                              int32_t vertexStride) {
  auto it = state().meshes.find(meshToken);
  if (it == state().meshes.end() || vertexStride <= 0) {
    return;
  }
  it->second.customStride = static_cast<size_t>(vertexStride);
  if (bytes == nullptr || byteLen == 0) {
    it->second.customVerts.clear();
    return;
  }
  const auto *src = static_cast<const uint8_t *>(bytes);
  it->second.customVerts.assign(src, src + byteLen);
}

void ps_gfx_mesh_set_lines(int32_t meshToken, const void *bytes, size_t byteLen) {
  auto it = state().meshes.find(meshToken);
  if (it == state().meshes.end()) {
    return;
  }
  const size_t count = (bytes != nullptr) ? (byteLen / sizeof(PsGfxLineSegment)) : 0u;
  it->second.lines.resize(count);
  if (count > 0) {
    std::memcpy(it->second.lines.data(), bytes, count * sizeof(PsGfxLineSegment));
  }
}

void ps_gfx_mesh_set_points(int32_t meshToken, const void *bytes, size_t byteLen) {
  auto it = state().meshes.find(meshToken);
  if (it == state().meshes.end()) {
    return;
  }
  const size_t count = (bytes != nullptr) ? (byteLen / sizeof(PsGfxPointSprite)) : 0u;
  it->second.points.resize(count);
  if (count > 0) {
    std::memcpy(it->second.points.data(), bytes, count * sizeof(PsGfxPointSprite));
  }
}

int32_t ps_gfx_texture_from_rgba8(
    int32_t vp, int32_t width, int32_t height, const void *bytes, size_t byteLen) {
  if (getVp(vp) == nullptr || width <= 0 || height <= 0 || bytes == nullptr) {
    return 0;
  }
  const size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
  if (byteLen < expected) {
    return 0;
  }
  const int32_t token = state().nextTex++;
  CpuTexture tex;
  tex.vp = vp;
  tex.width = width;
  tex.height = height;
  const auto *src = static_cast<const uint8_t *>(bytes);
  tex.rgba.assign(src, src + expected);
  state().textures[token] = std::move(tex);
  return token;
}

int32_t ps_gfx_texture_from_file(int32_t vp, const char *path) {
  if (getVp(vp) == nullptr || path == nullptr || path[0] == '\0') {
    return 0;
  }
  int32_t w = 0;
  int32_t h = 0;
  std::vector<uint8_t> rgba;
  if (!primec::gfx::headless::decodeRgbaPngFile(path, w, h, rgba)) {
    return 0;
  }
  return ps_gfx_texture_from_rgba8(vp, w, h, rgba.data(), rgba.size());
}

void ps_gfx_texture_destroy(int32_t texToken) {
  state().textures.erase(texToken);
}

int32_t ps_gfx_pipeline_builtin(int32_t vp,
                                int32_t preset,
                                int32_t sampleCount,
                                bool depthTest,
                                bool depthWrite,
                                int32_t blendMode) {
  if (getVp(vp) == nullptr) {
    return 0;
  }
  const int32_t token = state().nextPipeline++;
  state().pipelines[token] = CpuPipeline{vp, preset, sampleCount, depthTest, depthWrite, blendMode};
  return token;
}

int32_t ps_gfx_pipeline_create(int32_t vp,
                               uint64_t vertexShaderDesc,
                               uint64_t fragmentShaderDesc,
                               int32_t primitiveKind,
                               int32_t sampleCount,
                               bool depthTest,
                               bool depthWrite,
                               int32_t blendMode) {
  if (getVp(vp) == nullptr || vertexShaderDesc == 0 || fragmentShaderDesc == 0) {
    return 0;
  }
  const auto *vert =
      reinterpret_cast<const PsGfxShaderDesc *>(static_cast<uintptr_t>(vertexShaderDesc));
  const auto *frag =
      reinterpret_cast<const PsGfxShaderDesc *>(static_cast<uintptr_t>(fragmentShaderDesc));
  if (vert->stage != PS_GFX_SHADER_VERTEX || frag->stage != PS_GFX_SHADER_FRAGMENT ||
      vert->varyingFloats < 4 || vert->varyingFloats != frag->varyingFloats ||
      vert->cpuVertex == nullptr || frag->cpuFragment == nullptr) {
    return 0;
  }
  const int32_t token = state().nextPipeline++;
  CpuPipeline pipe;
  pipe.vp = vp;
  pipe.sampleCount = sampleCount;
  pipe.depthTest = depthTest;
  pipe.depthWrite = depthWrite;
  pipe.blendMode = blendMode;
  pipe.isCustom = true;
  pipe.primitiveKind = primitiveKind;
  pipe.vertDesc = vert;
  pipe.fragDesc = frag;
  state().pipelines[token] = pipe;
  return token;
}

void ps_gfx_viewport_begin_frame(int32_t vp, PsGfxCamera camera) {
  HeadlessVp *h = getVp(vp);
  if (h == nullptr) {
    return;
  }
  h->activeCam = camera;
  camVPToArray(camera, h->activeVP);
  h->gridDrawnThisFrame = false;
  h->ensureBuffers();
}

int32_t
ps_gfx_viewport_begin_pass(int32_t vp, bool clearColor, bool clearDepth, int32_t /*sampleCount*/) {
  HeadlessVp *h = getVp(vp);
  if (h == nullptr) {
    return 0;
  }
  if (clearColor) {
    h->clearColorBuf();
  }
  if (clearDepth) {
    h->clearDepthBuf();
  }
  if (clearColor && !h->gridDrawnThisFrame) {
    h->drawGrid();
    h->gridDrawnThisFrame = true;
  }
  const int32_t token = state().nextPass++;
  CpuPass pass;
  pass.vp = vp;
  pass.active = true;
  state().passes[token] = pass;
  return token;
}

void ps_gfx_pass_set_pipeline(int32_t passToken, int32_t pipelineToken) {
  auto it = state().passes.find(passToken);
  if (it != state().passes.end() && it->second.active) {
    it->second.activePipeline = pipelineToken;
  }
}

void ps_gfx_pass_set_texture(int32_t passToken, int32_t slot, int32_t texToken) {
  auto it = state().passes.find(passToken);
  if (it != state().passes.end() && it->second.active && slot >= 0 && slot < 8) {
    it->second.boundTex[slot] = texToken;
  }
}

void ps_gfx_pass_set_uniforms(int32_t passToken, const void *bytes, size_t byteLen) {
  auto it = state().passes.find(passToken);
  if (it == state().passes.end() || !it->second.active) {
    return;
  }
  if (bytes == nullptr || byteLen == 0) {
    it->second.uniforms.clear();
    return;
  }
  const auto *src = static_cast<const uint8_t *>(bytes);
  it->second.uniforms.assign(src, src + byteLen);
}

void ps_gfx_pass_set_uniforms_addr(int32_t passToken, uint64_t bytesAddr, size_t byteLen) {
  ps_gfx_pass_set_uniforms(
      passToken, reinterpret_cast<const void *>(static_cast<uintptr_t>(bytesAddr)), byteLen);
}

void ps_gfx_pass_draw_mesh(int32_t passToken, int32_t meshToken, PsGfxMat4 model) {
  auto &st = state();
  auto psit = st.passes.find(passToken);
  if (psit == st.passes.end() || !psit->second.active) {
    return;
  }
  HeadlessVp *h = getVp(psit->second.vp);
  auto mit = st.meshes.find(meshToken);
  if (h == nullptr || mit == st.meshes.end()) {
    return;
  }
  CpuPipeline pipe{h->id, PS_GFX_PRESET_SHADED, 1, true, true, PS_GFX_BLEND_ALPHA};
  auto pit = st.pipelines.find(psit->second.activePipeline);
  if (pit != st.pipelines.end()) {
    pipe = pit->second;
  }
  if (pipe.isCustom) {
    const CpuMesh &m = mit->second;
    primec::gfx::headless::CustomDrawTarget target;
    target.width = h->width;
    target.height = h->height;
    target.color = h->color.data();
    target.depth = h->depth.data();
    target.depthTest = pipe.depthTest;
    target.depthWrite = pipe.depthWrite;
    target.blendMode = pipe.blendMode;
    target.primitiveKind = pipe.primitiveKind;
    target.boundTex0 = psit->second.boundTex[0];
    target.vertDesc = pipe.vertDesc;
    target.fragDesc = pipe.fragDesc;
    if (!m.customVerts.empty() && m.customStride > 0) {
      target.vertexBytes = m.customVerts.data();
      target.vertexByteLen = m.customVerts.size();
      target.vertexStride = m.customStride;
    } else if (!m.tris.empty()) {
      target.vertexBytes = reinterpret_cast<const uint8_t *>(m.tris.data());
      target.vertexByteLen = m.tris.size() * sizeof(PsGfxMeshVertex);
      target.vertexStride = sizeof(PsGfxMeshVertex);
    }
    target.uniformBytes = psit->second.uniforms.empty() ? nullptr : psit->second.uniforms.data();
    target.uniformByteLen = psit->second.uniforms.size();
    target.lookupCtx = &st;
    target.lookupTex = [](const void *rawCtx,
                          int32_t texToken,
                          primec::gfx::headless::CustomTextureView &out) -> bool {
      const auto *s = static_cast<const HeadlessGfxState *>(rawCtx);
      auto tit = s->textures.find(texToken);
      if (tit == s->textures.end() || tit->second.rgba.empty()) {
        return false;
      }
      out.width = tit->second.width;
      out.height = tit->second.height;
      out.rgba = tit->second.rgba.data();
      return true;
    };
    primec::gfx::headless::drawCustomShaderMesh(target);
    return;
  }
  const CpuTexture *tex = nullptr;
  if (pipe.preset == PS_GFX_PRESET_TEXTURED && psit->second.boundTex[0] != 0) {
    auto tit = st.textures.find(psit->second.boundTex[0]);
    if (tit != st.textures.end()) {
      tex = &tit->second;
    }
  }
  float modelArr[16];
  mat4ToArray(model, modelArr);
  const CpuMesh &m = mit->second;

  if (pipe.preset == PS_GFX_PRESET_WIREFRAME) {
    for (size_t i = 0; i + 2 < m.tris.size(); i += 3) {
      const auto &a = m.tris[i];
      const auto &b = m.tris[i + 1];
      const auto &c = m.tris[i + 2];
      h->drawLineWorld({a.px, a.py, a.pz},
                       {b.px, b.py, b.pz},
                       modelArr,
                       a.r,
                       a.g,
                       a.b,
                       a.a,
                       1.0f,
                       pipe.depthTest,
                       pipe.depthWrite,
                       pipe.blendMode);
      h->drawLineWorld({b.px, b.py, b.pz},
                       {c.px, c.py, c.pz},
                       modelArr,
                       b.r,
                       b.g,
                       b.b,
                       b.a,
                       1.0f,
                       pipe.depthTest,
                       pipe.depthWrite,
                       pipe.blendMode);
      h->drawLineWorld({c.px, c.py, c.pz},
                       {a.px, a.py, a.pz},
                       modelArr,
                       c.r,
                       c.g,
                       c.b,
                       c.a,
                       1.0f,
                       pipe.depthTest,
                       pipe.depthWrite,
                       pipe.blendMode);
    }
  } else {
    const float debugAlpha = (pipe.preset == PS_GFX_PRESET_DEBUG) ? 0.55f : 1.0f;
    for (size_t i = 0; i + 2 < m.tris.size(); i += 3) {
      h->drawTriangle(m.tris[i],
                      m.tris[i + 1],
                      m.tris[i + 2],
                      modelArr,
                      tex,
                      debugAlpha,
                      pipe.depthTest,
                      pipe.depthWrite,
                      pipe.blendMode);
    }
  }
  for (const auto &seg : m.lines) {
    h->drawLineWorld({seg.ax, seg.ay, seg.az},
                     {seg.bx, seg.by, seg.bz},
                     modelArr,
                     seg.r,
                     seg.g,
                     seg.b,
                     seg.a,
                     seg.width,
                     pipe.depthTest,
                     pipe.depthWrite,
                     pipe.blendMode);
  }
  for (const auto &pt : m.points) {
    h->drawPointWorld(pt, modelArr, pipe.depthTest, pipe.depthWrite, pipe.blendMode);
  }
}

void ps_gfx_pass_end(int32_t passToken) {
  state().passes.erase(passToken);
}

void ps_gfx_viewport_end_frame(int32_t vp) {
  HeadlessVp *h = getVp(vp);
  if (h == nullptr) {
    return;
  }
  const uint8_t cr = toU8(h->clearR);
  const uint8_t cg = toU8(h->clearG);
  const uint8_t cb = toU8(h->clearB);
  uint32_t changed = 0;
  const size_t count = static_cast<size_t>(h->width) * static_cast<size_t>(h->height);
  for (size_t i = 0; i < count; ++i) {
    const size_t p = i * 4u;
    if (std::abs(static_cast<int>(h->color[p + 0]) - static_cast<int>(cr)) > 1 ||
        std::abs(static_cast<int>(h->color[p + 1]) - static_cast<int>(cg)) > 1 ||
        std::abs(static_cast<int>(h->color[p + 2]) - static_cast<int>(cb)) > 1) {
      ++changed;
    }
  }
  h->nonzeroPixels = changed;
  ++h->presentedFrames;

  if (h->canvasHandle != 0 && h->rect.width > 0.0f && h->rect.height > 0.0f) {
    ps_ui_canvas_draw_rgba(h->canvasHandle,
                           h->rect.x,
                           h->rect.y,
                           h->rect.width,
                           h->rect.height,
                           h->width,
                           h->height,
                           h->color.data(),
                           static_cast<uint32_t>(h->color.size()));
  }
}

uint32_t ps_gfx_viewport_presented_frames(int32_t vp) {
  const HeadlessVp *h = getVp(vp);
  return h != nullptr ? h->presentedFrames : 0u;
}

uint32_t ps_gfx_viewport_nonzero_pixels(int32_t vp) {
  const HeadlessVp *h = getVp(vp);
  return h != nullptr ? h->nonzeroPixels : 0u;
}

uint32_t ps_gfx_viewport_read_pixel(int32_t vp, int32_t x, int32_t y) {
  const HeadlessVp *h = getVp(vp);
  if (h == nullptr || x < 0 || y < 0 || x >= h->width || y >= h->height) {
    return 0u;
  }
  const size_t p =
      (static_cast<size_t>(y) * static_cast<size_t>(h->width) + static_cast<size_t>(x)) * 4u;
  return (static_cast<uint32_t>(h->color[p + 0]) << 24) |
         (static_cast<uint32_t>(h->color[p + 1]) << 16) |
         (static_cast<uint32_t>(h->color[p + 2]) << 8) | static_cast<uint32_t>(h->color[p + 3]);
}

} // extern "C"
