// 共用：圓角方塊的距離場、平滑融合、光源方向、珠光色
static const float2 LIGHT = float2(-0.42, -0.907);

// n = 2 是正圓角；n 越大轉角越「連續」（squircle）
float box(float2 p, float2 h, float r, float n) {
  float2 q = abs(p) - h + r;
  float2 m = max(q, 0.0001);
  return pow(pow(m.x, n) + pow(m.y, n), 1.0 / n) + min(max(q.x, q.y), 0.0) - r;
}
float smin(float a, float b, float k) {
  float h = saturate(0.5 + 0.5 * (b - a) / max(k, 0.001));
  return lerp(b, a, h) - k * h * (1.0 - h);
}
float2 slope(float d) { float2 g = float2(ddx(d), ddy(d)); return g / max(length(g), 0.0001); }
// 貝殼內側那種粉、黃、藍的微光：只加在邊緣
float3 pearl(float a) { return 0.78 + 0.22 * cos(6.2832 * (a + float3(0.02, 0.36, 0.66))); }
float turn(float2 n) { return atan2(n.y, n.x + 0.00001) / 6.2832; }
// Qt 傳進來的顏色已經乘過 alpha，要混色前先還原
float3 un(float4 c) { return c.rgb / max(c.a, 0.001); }
float hash(float2 p) { return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453); }
float luma(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }
