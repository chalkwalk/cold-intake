#include "Oil.h"
#include <algorithm>
#include <cmath>

namespace race {

std::vector<OilPatch> placeOil(const Track& t, int count, bool dusted, uint32_t seed) {
  std::vector<OilPatch> out;
  uint32_t r = seed;
  auto rnd = [&] { r = r * 1664525u + 1013904223u; return float(r >> 8) / float(1u << 24); };
  const float L = t.length();
  for (int i = 0; i < count; ++i) {
    // spread round the lap; the first on the start straight, 30 m ahead of
    // the grid, where it is seen at once
    const float jitter = rnd();
    const float s = std::fmod(L - 30.f + L * (i + (i == 0 ? 0.f : 0.2f + 0.6f * jitter)) / float(count), L);
    const float hd = t.heading(s);
    const V3 along{std::cos(hd), std::sin(hd), 0};
    const V3 left{-std::sin(hd), std::cos(hd), 0};
    const float lat = (rnd() - 0.5f) * 6.f;
    V3 c = t.centre(s) + left * lat;
    c.z = t.query(c.x, c.y).height;
    out.push_back({c, along, 5.f + 8.f * rnd(), 1.2f + 1.2f * rnd(), dusted});
  }
  return out;
}

float oilCover(const OilPatch& o, V3 p) {
  const V3 d = p - o.c;
  const float a = dot(d, o.along) / (0.5f * o.length);
  const float b = (d.x * -o.along.y + d.y * o.along.x) / (0.5f * o.width);
  const float e = std::sqrt(a * a + b * b);  // 1 at the ellipse's edge
  return std::clamp((1.f - e) / 0.3f, 0.f, 1.f);
}

float oilGrip(const std::vector<OilPatch>& patches, V3 p) {
  float k = 1.f;
  for (const OilPatch& o : patches) {
    const float c = oilCover(o, p);
    if (c > 0.f) k = std::min(k, 1.f - c * (1.f - (o.dusted ? kDustedGrip : kOilGrip)));
  }
  return k;
}

float grimeCover(float d) {
  const float x = std::clamp((std::fabs(d) - 0.6f) / 3.4f, 0.f, 1.f);
  return kGrimeMax * x * x * (3.f - 2.f * x);
}

}  // namespace race
