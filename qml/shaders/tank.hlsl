//@ uniforms: vec2 res; float pad; float r; float wall; float level; float amp; float tilt; float t; vec4 lite; vec4 deep; vec4 air; vec4 inkA; vec4 inkB; vec4 shade2; float rim; float fizz; vec2 spot; float glow;
//@ textures: ink
// 首頁的水槽：玻璃容器、兩層波浪、水面下的字會變色並跟著折射
#include "common.hlsli"
float wave(float x, float k) {
  return sin(x * 0.0105 + t * 1.25 + k) + 0.55 * sin(x * 0.0231 - t * 1.75 + k * 2.1) + 0.22 * sin(x * 0.0467 + t * 2.6 + k * 3.7);
}
float4 shade(float2 uv) {
  float2 p = uv * res, c = p - res * 0.5, h = res * 0.5 - pad;
  float d = box(c, h, r * 1.12, 2.45);
  float a = saturate(0.5 - d);
  float ds = box(c - float2(0, 15.0), h - 9.0, r * 1.1, 2.2);
  float s = shade2.a * (0.7 * exp(-pow(max(ds, 0.0) / 24.0, 2.0)) + 0.3 * exp(-max(d, 0.0) / 3.0));
  if (a <= 0.0) return float4(un(shade2), 1.0) * s;

  float di = box(c, h - wall, (r - wall) * 1.12, 2.45);
  float inside = saturate(0.5 - di);
  float2 n = slope(d);
  float lx = p.x - pad, side = min(lx, res.x - 2.0 * pad - lx) - wall;
  float meniscus = 7.0 * exp(-max(side, 0.0) / 9.0);
  float lean = tilt * (lx / (res.x - 2.0 * pad) - 0.5);
  float ys = level + amp * wave(lx, 0.0) + lean - meniscus;
  float yb = level - 5.0 - amp * 0.9 + amp * 1.05 * wave(lx * 0.86 + 70.0, 2.4) - lean * 0.6 - meniscus;
  float front = smoothstep(-0.8, 0.8, p.y - ys), back = smoothstep(-0.8, 0.8, p.y - yb);
  float dep = max(p.y - ys, 0.0), H = 2.0 * (h.y - wall);

  // 空氣與玻璃背板
  float3 col = un(air) + 0.05 * rim * (1.0 - uv.y);
  float cover = air.a;
  // 後面那層水
  float3 wb = lerp(lite.rgb, un(air), 0.42);
  col = lerp(col, wb, back * inside * 0.75); cover = lerp(cover, 1.0, back * inside * 0.75);
  // 前面那層水
  float3 w = lerp(lite.rgb, deep.rgb, smoothstep(0.0, 1.0, dep / (H * 0.62)));
  float2 cp = p * 0.021 + float2(t * 0.21, -t * 0.13);
  float ca = abs(sin(cp.x + 1.3 * sin(cp.y * 1.3)) + sin(cp.y * 1.4 + 1.2 * sin(cp.x * 0.8 + t * 0.3)));
  w += pow(saturate(1.0 - ca), 3.0) * 0.085 * exp(-dep / (H * 0.5));
  w += 0.20 * exp(-dep / 15.0) * (1.0 - lite.rgb * 0.5);
  w = lerp(w, deep.rgb * 0.88, 0.45 * exp(-max(side, 0.0) / 16.0));
  float2 gs = p - pad - spot;
  w += glow * 0.12 * exp(-dot(gs, gs) / 15000.0);
  for (int i = 0; i < 9; ++i) {                                                    // 氣泡
    float q = i * 0.618 + 0.13, life = frac(q * 7.31 + t * (0.045 + 0.03 * frac(q * 3.7)));
    float2 bp = float2(pad + wall + 20.0 + frac(q * 1.93) * (res.x - 2.0 * (pad + wall) - 40.0) + 7.0 * sin(t * 1.4 + q * 40.0), lerp(res.y - pad - wall, ys, life));
    float br = 1.8 + 3.6 * frac(q * 5.17), bd = length(p - bp) - br;
    w += fizz * (0.34 * exp(-abs(bd) / 0.9) + 0.07 * saturate(0.5 - bd)) * saturate((bp.y - ys) / 26.0);
  }
  col = lerp(col, w, front * inside); cover = lerp(cover, 1.0, front * inside);
  col += 0.55 * inside * exp(-abs(p.y - ys) / 1.15) * (0.55 + 0.45 * lite.rgb);

  // 數字：水面以上是墨色，以下換成亮色並輕微晃動
  float wob = front * (1.0 - exp(-dep / 34.0)) * (0.6 + amp * 0.55);
  float m = ink.Sample(ink_s, uv + float2(wob * sin(p.y * 0.045 + t * 2.1), 0) / res).a;
  col = lerp(col, lerp(inkA.rgb, inkB.rgb, front), m * inside); cover = max(cover, m * inside);

  // 玻璃壁與高光
  float glassy = 1.0 - inside;
  float e1 = exp(d / 1.1), e2 = exp(-abs(di) / 1.3), hi = saturate(dot(n, LIGHT)), lo = saturate(-dot(n, LIGHT));
  float ang = turn(n) + c.x / res.x * 0.5;
  col = lerp(col, lerp(col, pearl(ang), 0.55) + 0.10, glassy * rim * 0.7);
  col += rim * (e1 * (hi * 0.7 + lo * 0.25) + e2 * (hi * 0.10 + lo * 0.28));
  float streak = exp(-pow((c.y + h.y - wall - 12.0) / 3.2, 2.0)) * smoothstep(0.0, 0.25, lx / res.x) * smoothstep(0.92, 0.55, lx / res.x);
  col += rim * 0.10 * streak;
  cover = max(cover, glassy * 0.72);
  return float4(col, 1.0) * cover * a + float4(un(shade2), 1.0) * s * (1.0 - cover * a);
}
