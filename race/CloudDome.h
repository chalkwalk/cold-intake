#pragma once
// Fair-weather cumulus as volumes: marched through once into a picture of the whole sky (the dome), a strip at a time, and looked up
// from there each frame. The dome holds what does not change with the light's colour: how much of the sun each place sends here, how much
// of the sky's light, how far off it is, and how much of the sky behind it shows. (DESIGN 16.54.) Included by Render.cpp alone.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Threads.h"

namespace race {

// what the sky's shader needs to look clouds up; the dome is a stereographic picture: the horizon the circle of radius 1
#define ES_CLOUDS R"(
uniform sampler2D uDome, uDomeNext; uniform vec4 uDomeOff; uniform vec2 uDomeAt;  // how far the eye has moved over the clouds since each was made (m); the second's share, 1 if there is one
const float kCloudBase = 1300.0;
vec4 domeAt(sampler2D m, vec3 d, vec2 off) {
  // (as if all were at 1.7 km)
  vec3 p = normalize(vec3(d.xy * 1700.0 / max(d.z, 0.004) + off, 1700.0));
  return textureLod(m, 0.5 + 0.5 * p.xy / (1.0 + p.z), 0.0);
}
)"

// high thin cloud: ice at 9 km, drawn out along the wind up there into fibres (cirrusShape). uHigh: how much of it this hour has, and the time
#define ES_CIRRUS R"(
uniform sampler2D uFibres; uniform vec2 uHigh;
float cirrus(vec3 d) {  // its optical depth straight up; a visible one has 0.03 to 0.3 (Sassen & Cho 1992)
  float b = 6371.0 * d.z, way = -b + sqrt(b * b + 2.0 * 6371.0 * 9.0 + 81.0);  // km to it, over a round earth
  vec2 p = d.xy * way, q = vec2(dot(p, vec2(0.94, 0.34)), dot(p, vec2(-0.34, 0.94))) - vec2(0.028 * uHigh.y, 0.0);
  float patches = texture(uFibres, q / 130.0 + 0.13).g, f = texture(uFibres, q / 42.0).r, fine = texture(uFibres, q * vec2(0.7, 1.0) / 13.0 + 0.4).r;
  float over = smoothstep(1.0 - uHigh.x, 1.35 - uHigh.x, patches);
  return 0.30 * over * smoothstep(0.25, 0.95, 0.68 * f + 0.32 * fine);
}
float hgSky(float c, float g) { float g2 = g * g; return (1.0 - g2) / (4.0 * 3.14159265 * pow(1.0 + g2 - 2.0 * g * c, 1.5)); }
)"

// how much of the sun reaches a place on the ground past the clouds (the shade map below, slid along by the wind)
#define ES_CLOUD_SHADE R"(
uniform sampler2D uShadeMap; uniform vec4 uShadeBox;  // its corner now, 1 / side, 1 if there is one
float cloudShade(vec2 p) {
  if (uShadeBox.w < 0.5) return 1.0;
  return textureLod(uShadeMap, (p - uShadeBox.xy) * uShadeBox.z, 0.0).r;
}
)"

inline constexpr float kCloudWind[2] = {8.0f, 3.4f};  // m/s (kWind below)
inline constexpr float kShadeSide = 14000.f;

inline const char* kCloudVs = R"(#version 330 core
out vec2 vAt;
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
  vAt = p; gl_Position = vec4(p, 0.0, 1.0);
})";

inline const char* kCloudFs = R"(#version 330 core
in vec2 vAt; out vec4 frag;
uniform sampler3D uShape; uniform vec3 uTo; uniform vec3 uWhen;  // where over the noise this place and hour (and for the dome the eye) lie (m), and the time
uniform float uMuch;  // of this hour's clouds: 1 all, 0 none
uniform vec3 uShadeFrom;  // the shade map: its corner and side (0: the dome)
const float kBase = 1300.0, kTop = 2500.0, kEarth = 6371000.0;
const vec2 kWind = vec2(8.0, 3.4);
// how thick the cloud is there, 0 .. 1: tufts of noise (r: billows, g: finer ones) under a cover that comes and goes over kilometres,
// flat below and round above; the denser the cover the taller they grow
float shape(vec3 p, float h, bool fine) {
  vec2 q = p.xy + uWhen.xy - kWind * uWhen.z;
  float cover = textureLod(uShape, vec3(q / 19000.0, 0.37), 0.0).b * 0.6 + textureLod(uShape, vec3(q / 7300.0, 0.71), 0.0).b * 0.4;
  cover = smoothstep(0.44, 0.74, cover - 0.6 * (1.0 - uMuch));
  if (cover <= 0.0) return 0.0;
  float tall = 0.28 + 0.72 * cover;
  float env = smoothstep(0.0, 0.05, h) * (1.0 - smoothstep(0.35 * tall, tall, h));
  float billow = textureLod(uShape, vec3(q, p.z) / 2900.0, 0.0).r;
  float d = billow * env - (1.0 - 0.62 * cover);
  if (d <= 0.0) return 0.0;
  d /= 0.62 * cover;
  if (fine) {
    vec3 a = textureLod(uShape, vec3(q, p.z) / 1050.0 + 0.3, 0.0).rgb, b = textureLod(uShape, vec3(q, p.z) / 310.0 + 0.6, 0.0).rgb;
    float worn = 0.50 * a.g + 0.32 * b.g + 0.18 * textureLod(uShape, vec3(q, p.z) / 97.0, 0.0).g;
    worn = mix(1.0 - worn, worn, clamp(h * 6.0, 0.0, 1.0));  // (wisps below, cauliflower above)
    float wear = 1.05 * (1.0 - worn);
    d = (d - wear) / max(1.0 - wear, 0.2);
  }
  return clamp(d * 2.6, 0.0, 1.0);
}
float height(vec3 p) { return (length(p + vec3(0.0, 0.0, kEarth)) - kEarth - kBase) / (kTop - kBase); }
float hg(float c, float g) { float g2 = g * g; return (1.0 - g2) / (4.0 * 3.14159265 * pow(1.0 + g2 - 2.0 * g * c, 1.5)); }
float reach(float z, float h) { float b = kEarth * z; return -b + sqrt(b * b + 2.0 * kEarth * h + h * h); }  // to a height, over a round earth
float hash(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
// what a cloud lets through scattered, of the sun: a tenth or so (see the two-stream formula below)
const float kThin = 0.12;
void main() {
  // a sun low in the sky shines in under the clouds, or the evenings would nearly all be spent in the shade (a prior)
  float under = 1.0 - smoothstep(0.14, 0.32, uTo.z);
  if (uShadeFrom.z > 0.0) {  // from a place on the ground toward the sun
    vec2 g = uShadeFrom.xy + (0.5 + 0.5 * vAt) * uShadeFrom.z;
    float z = max(uTo.z, 0.12), ds = (kTop - kBase) / z / 40.0, deep = 0.0;
    for (int i = 0; i < 40; ++i) {
      float h = (float(i) + 0.5) / 40.0;
      deep += shape(vec3(g, 0.0) + uTo / z * mix(kBase, kTop, h), h, true) * ds;
    }
    frag = vec4(mix(mix(kThin, 1.0, exp(-0.045 * deep)), 1.0, under));
    return;
  }
  float r2 = dot(vAt, vAt);
  frag = vec4(0.0, 0.0, 0.0, 1.0);
  if (r2 > 1.01) return;
  vec3 d = vec3(2.0 * vAt, max(1.0 - r2, 0.0)) / (1.0 + r2);
  float t0 = reach(d.z, kBase), t1 = min(reach(d.z, kTop), t0 + 14000.0);
  if (t0 > 60000.0) return;
  // extinction of a cumulus of 0.3 g of water a m3 in drops of 10 um: 3 LWC / (2 rho r) = 0.045 a metre
  const float kThick = 0.045;
  // long steps through clear air; where there is any cloud, back one and on in quarters
  float wide = max((t1 - t0) / 96.0, 28.0), ds = wide, t = t0 + 0.25 * wide * hash(gl_FragCoord.xy);
  int clearFor = 9;
  float through = 1.0, sunny = 0.0, skyLit = 0.0, far = 0.0, weight = 0.0, mu = dot(d, uTo);
  // (a low sun is kept clear, as its light on the ground is)
  float clear = smoothstep(0.955, 0.985, mu) * step(0.0, uTo.z) * under;
  for (int i = 0; i < 300 && t < t1 && through > 0.01; ++i, t += ds) {
    vec3 p = d * t;
    float h = clamp(height(p), 0.0, 1.0);
    if (clearFor > 8) {
      ds = wide;
      if (shape(p, h, false) <= 0.0) continue;
      clearFor = 0;
      t = max(t - wide, t0); ds = 0.25 * wide;
      continue;
    }
    float a = shape(p, h, true) * (1.0 - clear);
    if (a <= 0.001) { ++clearFor; continue; }
    clearFor = 0;
    // toward the sun: six steps, each longer than the last
    float deep = 0.0, s = 22.0, at = 0.0;
    for (int k = 0; k < 6; ++k) {
      vec3 q = p + uTo * (at + 0.5 * s);
      float hq = height(q);
      if (hq > 1.0) break;
      if (hq > 0.0) deep += shape(q, hq, k < 2) * s;
      at += s;
      s *= 1.9;
    }
    deep *= kThick;
    // light scattered many times over, as a few sums each weaker, less taken out and less pointed than the last (Wrenninge et al. 2013, "Oz: the
    // great and volumetric"); by how much, set so that a thick cloud gives back 0.8 of the sun and its base lets 0.1 to 0.15 through, as
    // the two-stream formula has it (1 / (1 + 0.75 (1 - g) tau), g 0.85, tau 50)
    float lit = 0.0, w = 1.0, o = 1.0, g = 1.0;
    for (int k = 0; k < 7; ++k) {
      lit += w * exp(-deep * o) * (0.85 * hg(mu, 0.80 * g) + 0.15 * hg(mu, -0.25 * g));
      w *= 0.76; o *= 0.45; g *= 0.55;
    }
    float gone = 1.0 - exp(-kThick * a * ds), much = through * gone;
    sunny += much * lit * 3.14159265;                    // (in the light a white card square to the sun sends back)
    skyLit += much * (0.32 + 0.68 * smoothstep(0.0, 0.7, h));  // (the base sees the ground, the top the whole sky: a prior)
    far += much * t; weight += much;
    through *= 1.0 - gone;
  }
  if (through < 0.01) through = 0.0;
  frag = vec4(sunny, skyLit, weight > 0.0 ? far / weight * 0.001 : 0.0, through);
})";

// 64 cubed, repeating: r billows (Perlin's noise swelled by Worley's cells, after Schneider 2015), g Worley's cells alone, three sizes
inline std::vector<uint8_t> cloudShape() {
  constexpr int n = 64;
  std::vector<uint8_t> px(size_t(n) * n * n * 4, 255);
  auto hash = [](int x, int y, int z, int seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u + uint32_t(seed) * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h = (h ^ (h >> 15)) * 2246822519u;
    return h ^ (h >> 16);
  };
  auto unit = [&](int x, int y, int z, int s) { return float(hash(x, y, z, s) >> 8) / 16777216.f; };
  auto wrap = [](int a, int m) { return ((a % m) + m) % m; };
  auto worley = [&](float x, float y, float z, int cells) {  // 1 at a point, 0 far from all
    x *= float(cells); y *= float(cells); z *= float(cells);
    const int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
    float best = 9.f;
    for (int c = -1; c <= 1; ++c)
      for (int b = -1; b <= 1; ++b)
        for (int a = -1; a <= 1; ++a) {
          const int wx = wrap(ix + a, cells), wy = wrap(iy + b, cells), wz = wrap(iz + c, cells);
          const float dx = float(ix + a) + unit(wx, wy, wz, cells) - x, dy = float(iy + b) + unit(wx, wy, wz, cells + 71) - y, dz = float(iz + c) + unit(wx, wy, wz, cells + 142) - z;
          best = std::min(best, dx * dx + dy * dy + dz * dz);
        }
    return 1.f - std::min(std::sqrt(best), 1.f);
  };
  auto perlin = [&](float x, float y, float z, int cells) {
    x *= float(cells); y *= float(cells); z *= float(cells);
    const int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
    const float fx = x - float(ix), fy = y - float(iy), fz = z - float(iz);
    auto ease = [](float t) { return t * t * t * (t * (t * 6.f - 15.f) + 10.f); };
    auto corner = [&](int a, int b, int c) {
      const uint32_t h = hash(wrap(ix + a, cells), wrap(iy + b, cells), wrap(iz + c, cells), 7 + cells) & 15u;
      const float gx = fx - float(a), gy = fy - float(b), gz = fz - float(c), u = h < 8 ? gx : gy, v = h < 4 ? gy : (h == 12 || h == 14) ? gx : gz;
      return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
    };
    auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
    const float u = ease(fx), v = ease(fy), w = ease(fz);
    return mix(mix(mix(corner(0, 0, 0), corner(1, 0, 0), u), mix(corner(0, 1, 0), corner(1, 1, 0), u), v),
               mix(mix(corner(0, 0, 1), corner(1, 0, 1), u), mix(corner(0, 1, 1), corner(1, 1, 1), u), v), w);
  };
  auto slabs = [&](int from, int to) {
    for (int k = from; k < to; ++k)
      for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
          const float x = (float(i) + 0.5f) / n, y = (float(j) + 0.5f) / n, z = (float(k) + 0.5f) / n;
          float p = 0.f, a = 0.5f;
          for (int c : {4, 8, 16}) { p += a * perlin(x, y, z, c); a *= 0.5f; }
          p = std::clamp(0.5f + 0.85f * p, 0.f, 1.f);
          const float w1 = worley(x, y, z, 4), w2 = worley(x, y, z, 8), w3 = worley(x, y, z, 16);
          const float cells = 0.6f * w1 + 0.28f * w2 + 0.12f * w3;
          uint8_t* o = &px[(size_t(k) * n * n + size_t(j) * n + size_t(i)) * 4];
          o[0] = uint8_t(255.f * std::clamp(cells + p * (1.f - cells), 0.f, 1.f));
          o[1] = uint8_t(255.f * std::clamp(0.55f * w1 + 0.30f * w2 + 0.15f * w3, 0.f, 1.f));
          o[2] = uint8_t(255.f * p);
        }
  };
  std::vector<Worker> crew;
  for (int k = 0; k < 4; ++k) crew.emplace_back(slabs, k * n / 4, (k + 1) * n / 4);
  for (auto& w : crew) w.join();
  return px;
}

// 512 squares, repeating: r fibres, g the patches they come in
inline std::vector<uint8_t> cirrusShape() {
  constexpr int n = 512;
  auto unit = [](int x, int y, int s) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(s) * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) >> 8) / 16777216.f;
  };
  auto noise = [&](float x, float y, int cx, int cy, int s) {  // (over cx by cy cells, repeating)
    x *= float(cx); y *= float(cy);
    const int i = int(std::floor(x)), j = int(std::floor(y));
    float u = x - float(i), v = y - float(j);
    u = u * u * (3.f - 2.f * u); v = v * v * (3.f - 2.f * v);
    auto at = [&](int a, int b) { return unit((((i + a) % cx) + cx) % cx, (((j + b) % cy) + cy) % cy, s); };
    return (at(0, 0) * (1 - u) + at(1, 0) * u) * (1 - v) + (at(0, 1) * (1 - u) + at(1, 1) * u) * v;
  };
  std::vector<uint8_t> px(size_t(n) * n * 4, 255);
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      const float x = (float(i) + 0.5f) / n, y = (float(j) + 0.5f) / n;
      // the winds at each height bend the fibres as they fall through them
      const float by = 0.10f * (noise(x, y, 3, 3, 1) - 0.5f) + 0.035f * (noise(x, y, 9, 9, 2) - 0.5f), bx = 0.12f * (noise(x, y, 4, 4, 3) - 0.5f);
      float f = 0.f, a = 0.5f;
      for (int o = 0; o < 5; ++o) { f += a * noise(x + bx, y + by, 4 << o, 20 << o, 10 + o); a *= 0.55f; }
      float p = 0.f; a = 0.5f;
      for (int o = 0; o < 4; ++o) { p += a * noise(x + by, y + bx, 4 << o, 5 << o, 30 + o); a *= 0.5f; }
      uint8_t* q = &px[(size_t(j) * n + size_t(i)) * 4];
      q[0] = uint8_t(255.f * std::clamp((f / 1.05f - 0.5f) * 2.2f + 0.5f, 0.f, 1.f));
      q[1] = uint8_t(255.f * std::clamp((p / 0.94f - 0.5f) * 1.8f + 0.5f, 0.f, 1.f));
    }
  return px;
}

}  // namespace race
