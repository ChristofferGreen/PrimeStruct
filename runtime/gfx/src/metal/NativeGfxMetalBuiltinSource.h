#pragma once

namespace primec::gfx::metal {

inline constexpr const char *kBuiltinMetalShaderSource = R"MSL(
#include <metal_stdlib>
using namespace metal;

struct RowMat4 {
  float4 r0;
  float4 r1;
  float4 r2;
  float4 r3;
};

static inline float4 mulRM(RowMat4 m, float4 v) {
  return float4(dot(m.r0, v), dot(m.r1, v), dot(m.r2, v), dot(m.r3, v));
}

static inline float3 mulRM3(RowMat4 m, float3 v) {
  return float3(dot(m.r0.xyz, v), dot(m.r1.xyz, v), dot(m.r2.xyz, v));
}

struct FrameUniforms {
  RowMat4 viewProj;
  RowMat4 model;
  float4 eyePos;
  float4 lightDir;
  float4 viewport;
  float4 flags;
};

struct TriVertexIn {
  float px, py, pz;
  float nx, ny, nz;
  float u, v;
  float r, g, b, a;
};

struct TriVarying {
  float4 pos [[position]];
  float3 worldPos;
  float3 worldNormal;
  float2 uv;
  float4 color;
};

struct LineSegIn {
  float ax, ay, az;
  float bx, by, bz;
  float r, g, b, a;
  float width;
};

struct PointIn {
  float px, py, pz;
  float r, g, b, a;
  float size;
};

struct ColorVarying {
  float4 pos [[position]];
  float4 color;
};

vertex TriVarying tri_vert(uint vid [[vertex_id]],
                           const device TriVertexIn *verts [[buffer(0)]],
                           constant FrameUniforms &u [[buffer(1)]]) {
  TriVertexIn v = verts[vid];
  float4 world = mulRM(u.model, float4(v.px, v.py, v.pz, 1.0));
  float3 n = float3(v.nx, v.ny, v.nz);
  float3 c0 = float3(u.model.r0.x, u.model.r1.x, u.model.r2.x);
  float3 c1 = float3(u.model.r0.y, u.model.r1.y, u.model.r2.y);
  float3 c2 = float3(u.model.r0.z, u.model.r1.z, u.model.r2.z);
  float3 cross12 = cross(c1, c2);
  float det = dot(c0, cross12);
  float3 wn;
  if (fabs(det) > 1e-8) {
    float invDet = 1.0 / det;
    wn = (cross12 * n.x + cross(c2, c0) * n.y + cross(c0, c1) * n.z) * invDet;
  } else {
    wn = mulRM3(u.model, n);
  }
  float nlen = length(wn);
  wn = nlen > 1e-6 ? (wn / nlen) : float3(0.0, 1.0, 0.0);

  TriVarying out;
  out.pos = mulRM(u.viewProj, world);
  out.worldPos = world.xyz;
  out.worldNormal = wn;
  out.uv = float2(v.u, v.v);
  out.color = float4(v.r, v.g, v.b, v.a);
  return out;
}

fragment float4 tri_frag(TriVarying in [[stage_in]],
                         constant FrameUniforms &u [[buffer(1)]],
                         texture2d<float> tex [[texture(0)]],
                         sampler samp [[sampler(0)]]) {
  float3 N = normalize(in.worldNormal);
  float3 L = u.lightDir.xyz;
  L = length(L) > 1e-6 ? normalize(L) : normalize(float3(0.45, 0.78, 0.42));
  float3 V = u.eyePos.xyz - in.worldPos;
  V = length(V) > 1e-6 ? normalize(V) : float3(0.0, 0.0, 1.0);
  bool isBack = dot(N, V) < 0.0;
  if (isBack) N = -N;

  float3 H = normalize(L + V);
  float ndotl = max(dot(N, L), 0.0);
  float spec = pow(max(dot(N, H), 0.0), 32.0) * 0.22;
  float hemi = 0.5 + 0.5 * N.y;
  float3 ambient = mix(float3(0.18, 0.20, 0.24), float3(0.36, 0.39, 0.44), hemi);
  float3 diffuse = float3(0.76, 0.78, 0.80) * ndotl;

  float4 base = in.color;
  if (u.flags.x > 0.5) {
    float4 t = tex.sample(samp, in.uv);
    base = float4(base.rgb * t.rgb, base.a * t.a);
  }
  float3 lit = base.rgb * (ambient + diffuse) + float3(spec);
  if (isBack) lit *= float3(0.88, 0.84, 0.92);
  return float4(clamp(lit, 0.0, 1.0), base.a * u.flags.y);
}

static constant float2 kLineCorners[6] = {
  float2(0.0, -1.0), float2(1.0, -1.0), float2(0.0, 1.0),
  float2(0.0,  1.0), float2(1.0, -1.0), float2(1.0, 1.0)
};

static constant float2 kPointCorners[6] = {
  float2(-1.0, -1.0), float2( 1.0, -1.0), float2(-1.0,  1.0),
  float2(-1.0,  1.0), float2( 1.0, -1.0), float2( 1.0,  1.0)
};

vertex ColorVarying line_vert(uint vid [[vertex_id]],
                              uint iid [[instance_id]],
                              const device LineSegIn *segs [[buffer(0)]],
                              constant FrameUniforms &u [[buffer(1)]]) {
  LineSegIn s = segs[iid];
  float4 ca = mulRM(u.viewProj, mulRM(u.model, float4(s.ax, s.ay, s.az, 1.0)));
  float4 cb = mulRM(u.viewProj, mulRM(u.model, float4(s.bx, s.by, s.bz, 1.0)));
  ColorVarying out;
  out.color = float4(s.r, s.g, s.b, s.a);
  const float wMin = 1e-4;
  if (ca.w < wMin && cb.w < wMin) { out.pos = float4(2.0, 2.0, 2.0, 1.0); return out; }
  if (ca.w < wMin) ca = mix(ca, cb, (wMin - ca.w) / (cb.w - ca.w));
  else if (cb.w < wMin) cb = mix(cb, ca, (wMin - cb.w) / (ca.w - cb.w));
  float2 vpSize = max(u.viewport.xy, float2(1.0));
  float2 dir = (cb.xy / cb.w - ca.xy / ca.w) * 0.5 * vpSize;
  float len = length(dir);
  float2 perp = len > 1e-4 ? float2(-dir.y, dir.x) / len : float2(0.0, 1.0);
  float2 offsetNdc = (perp * max(0.75, s.width * 0.5 * u.viewport.z)) / (0.5 * vpSize);
  float2 c = kLineCorners[vid];
  float4 clip = mix(ca, cb, c.x);
  clip.xy += offsetNdc * c.y * clip.w;
  out.pos = clip;
  return out;
}

vertex ColorVarying point_vert(uint vid [[vertex_id]],
                               uint iid [[instance_id]],
                               const device PointIn *pts [[buffer(0)]],
                               constant FrameUniforms &u [[buffer(1)]]) {
  PointIn p = pts[iid];
  float4 clip = mulRM(u.viewProj, mulRM(u.model, float4(p.px, p.py, p.pz, 1.0)));
  ColorVarying out;
  out.color = float4(p.r, p.g, p.b, p.a);
  if (clip.w < 1e-4) { out.pos = float4(2.0, 2.0, 2.0, 1.0); return out; }
  float2 vpSize = max(u.viewport.xy, float2(1.0));
  float2 halfNdc = float2(max(1.0, p.size * 0.5 * u.viewport.z)) / (0.5 * vpSize);
  clip.xy += kPointCorners[vid] * halfNdc * clip.w;
  out.pos = clip;
  return out;
}

fragment float4 color_frag(ColorVarying in [[stage_in]]) {
  return in.color;
}
)MSL";

} // namespace primec::gfx::metal
