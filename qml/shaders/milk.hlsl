//@ uniforms: vec2 res; float pad; float r; vec4 fill; vec4 fill2; vec4 shade2; float lift; float rim; vec2 spot; float glow; vec4 glowColor;
// 乳白面：不透明的面板，也用來畫主色水滴（fill 到 fill2 由上往下漸層）。上緣有光、下緣略暗、影子帶主題色；滑鼠附近有一圈淡光
#include "common.hlsli"
float4 shade(float2 uv) {
  float2 p = uv * res, c = p - res * 0.5, h = res * 0.5 - pad;
  float rr = min(r * 1.12, min(h.x, h.y));
  float d = box(c, h, rr, 2.45);
  float a = saturate(0.5 - d);
  float ds = box(c - float2(0, 3.0 + lift * 0.42), h - lift * 0.22, rr, 2.2);
  float s = shade2.a * (0.62 * exp(-pow(max(ds, 0.0) / (2.0 + lift * 0.75), 2.0)) + 0.38 * exp(-max(box(c - float2(0, 1.0), h, rr, 2.2), 0.0) / 2.2)) * (lift > 0.0 ? 1.0 : 0.0);
  float2 n = slope(d);
  float e = exp(d / 1.15), e2 = exp(d / 9.0);
  float top = saturate(dot(n, LIGHT)), bot = saturate(-dot(n, LIGHT));
  float4 f = lerp(fill, fill2, saturate((c.y + h.y) / max(2.0 * h.y, 1.0)));
  float3 col = un(f);
  float ang = turn(n) + c.x / res.x * 0.35;
  col = lerp(col, pearl(ang) * (0.35 + 0.65 * luma(col)) + 0.12, rim * 0.16 * e2);
  col += rim * (e * top * 0.55 + e2 * top * 0.05);
  col -= rim * (e * bot * 0.055 + e2 * bot * 0.018);
  float2 g = p - pad - spot;
  col = lerp(col, un(glowColor), glow * glowColor.a * exp(-dot(g, g) / 26000.0));
  return float4(col * f.a, f.a) * a + float4(un(shade2), 1.0) * s * (1.0 - a * f.a);
}
