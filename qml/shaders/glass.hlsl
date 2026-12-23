//@ uniforms: vec2 res; vec4 boxA; vec4 boxB; float ra; float rb; float melt; vec4 tint; vec4 shade2; float bend; float blur; float rim; vec2 origin; vec2 srcSize; vec2 spot; float sheen;
//@ textures: src
// 玻璃：把底下的內容模糊、在邊緣折射，再加上高光。boxA / boxB 是中心與半寬高，melt 越大兩塊越黏（水滴）
#include "common.hlsli"
float3 tap(float2 p, float lod) { return src.SampleLevel(src_s, (p + origin) / srcSize, lod).rgb; }
float4 shade(float2 uv) {
  float2 p = uv * res;
  float dA = box(p - boxA.xy, boxA.zw, min(ra, min(boxA.z, boxA.w)), 2.0);
  float dB = boxB.z > 0.5 ? box(p - boxB.xy, boxB.zw, min(rb, min(boxB.z, boxB.w)), 2.0) : 1e4;
  float d = boxB.z > 0.5 ? smin(dA, dB, melt) : dA;
  float a = saturate(0.5 - d);
  float2 n = slope(d);
  float sA = box(p - boxA.xy - float2(0, 7), boxA.zw - 3.0, min(ra, min(boxA.z, boxA.w)), 2.0);
  float sB = boxB.z > 0.5 ? box(p - boxB.xy - float2(0, 7), boxB.zw - 3.0, min(rb, min(boxB.z, boxB.w)), 2.0) : 1e4;
  float ds = boxB.z > 0.5 ? smin(sA, sB, melt) : sA;
  float s = shade2.a * exp(-pow(max(ds, 0.0) / 13.0, 2.0));
  if (a <= 0.0) return float4(un(shade2), 1.0) * s;

  float e = saturate(1.0 + d / 15.0);
  float2 off = -n * bend * e * e * e;
  float3 col = 0;
  float jit = hash(p) * 6.2832;
  for (int i = 0; i < 12; ++i) {
    float rad = blur * sqrt((i + 0.5) / 12.0), an = i * 2.39996 + jit;
    float2 o = float2(cos(an), sin(an)) * rad;
    col += float3(tap(p + off * 1.12 + o, 1.6).r, tap(p + off + o, 1.6).g, tap(p + off * 0.88 + o, 1.6).b);
  }
  col /= 12.0;
  col = lerp(luma(col).xxx, col, 1.25);
  col = lerp(col, un(tint), tint.a);
  float top = saturate(dot(n, LIGHT)), bot = saturate(-dot(n, LIGHT));
  float e1 = exp(d / 0.95), e3 = exp(d / 6.0);
  float ang = turn(n) + p.x / res.x * 0.6;
  col = lerp(col, pearl(ang), rim * 0.22 * e3);
  col += rim * (e1 * (top * 0.75 + bot * 0.38) + e3 * top * 0.07);
  float2 g = p - spot;
  col += sheen * 0.10 * exp(-dot(g, g) / 5200.0) + sheen * 0.35 * e1 * exp(-dot(g, g) / 9000.0);
  return float4(col, 1.0) * a + float4(un(shade2), 1.0) * s * (1.0 - a);
}
