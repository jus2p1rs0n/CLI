//@ uniforms: vec2 res; vec4 base; vec4 a; vec4 b; vec4 c; float shift;
// 視窗底色：米白上有幾片很淡的珠光，換頁時光斑會慢慢移動
#include "common.hlsli"
float4 shade(float2 uv) {
  float2 p = uv * res / res.y;
  float w = res.x / res.y, s = shift;
  float3 col = base.rgb;
  col = lerp(col, un(a), a.a * exp(-dot(p - float2(w * (0.10 + 0.05 * s), 0.05), p - float2(w * (0.10 + 0.05 * s), 0.05)) * 1.9));
  col = lerp(col, un(b), b.a * exp(-dot(p - float2(w * (0.96 - 0.07 * s), 0.30), p - float2(w * (0.96 - 0.07 * s), 0.30)) * 2.4));
  col = lerp(col, un(c), c.a * exp(-dot(p - float2(w * (0.42 + 0.09 * s), 1.08), p - float2(w * (0.42 + 0.09 * s), 1.08)) * 2.1));
  col += (hash(uv * res) - 0.5) / 200.0;
  return float4(col, 1.0);
}
