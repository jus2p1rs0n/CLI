//@ uniforms: vec2 res; float r; float level; float mid; float vertical; float amp; float t; vec4 track; vec4 lo; vec4 hi; float rim; float mark; vec4 markColor;
// 液柱：進度條與月份柱共用。level 是總量、mid 是下層那一段的量（0–1），mark 是門檻
#include "common.hlsli"
float4 shade(float2 uv) {
  float2 p = uv * res, c = p - res * 0.5, h = res * 0.5;
  float d = box(c, h, min(r, min(h.x, h.y)), 2.0), a = saturate(0.5 - d);
  if (a <= 0.0) return 0;
  float len = vertical > 0.5 ? res.y : res.x, across = vertical > 0.5 ? p.x : p.y;
  float along = vertical > 0.5 ? res.y - p.y : p.x;
  float wv = amp * (sin(across * 0.30 + t * 3.0) + 0.4 * sin(across * 0.17 - t * 4.1));
  float cap = min(h.x, h.y), bulge = vertical > 0.5 ? 0.0 : cap - sqrt(max(cap * cap - (across - cap) * (across - cap), 0.0));
  float L = level * len - bulge * step(0.002, level) + wv, M = mid * len - bulge * step(0.002, mid) + wv * 0.8;
  float f1 = saturate(L - along + 0.5) * step(0.0005, level), f0 = saturate(M - along + 0.5) * step(0.0005, mid);
  float2 n = slope(d);
  float3 col = un(track); float cover = track.a;
  col -= 0.05 * exp(d / 3.0) * saturate(dot(n, LIGHT)) * rim;
  float3 w = lerp(hi.rgb, lo.rgb, f0);
  w += 0.13 * exp(-abs(L - along) / 2.2) * f1 + 0.06 * exp(-abs(M - along) / 1.6) * f1;
  float gl = vertical > 0.5 ? exp(-pow((p.x / res.x - 0.27) / 0.10, 2.0)) : exp(-pow((p.y / res.y - 0.27) / 0.12, 2.0));
  w += 0.13 * rim * gl;
  col = lerp(col, w, f1); cover = lerp(cover, 1.0, f1);
  if (mark > 0.0) { float mk = saturate(1.4 - abs(along - mark * len)); col = lerp(col, un(markColor), mk * markColor.a); cover = max(cover, mk * markColor.a); }
  return float4(col, 1.0) * cover * a;
}
