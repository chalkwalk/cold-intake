#pragma once
// The veil of light the eye sees round a lamp in the dark: some of what enters it is scattered inside it (DESIGN §16.49).
#include <algorithm>
#include <cmath>

namespace race {

// luminance (cd/m2) seen `deg` off a lamp that gives the eye `lux`: Stiles and Holladay's 10 E / th^2 between 1 and 30 degrees, in the
// CIE's form for small angles (10/th^3 + 5/th^2, the second grown by age; from 0.1 degrees), at 30 years old. The shader has the same
constexpr float kGlareAge = 1.053f;  // 1 + (30 / 62.5)^4
inline float glareVeil(float lux, float deg) {
  const float t = std::max(deg, 0.1f);
  return lux * (10.f / (t * t * t) + 5.f * kGlareAge / (t * t));
}
// how far off (degrees) the veil falls to `least` cd/m2
inline float glareReach(float lux, float least) {
  float lo = 0.1f, hi = 60.f;
  if (glareVeil(lux, lo) <= least) return 0.f;
  for (int i = 0; i < 24; ++i) { const float m = 0.5f * (lo + hi); (glareVeil(lux, m) > least ? lo : hi) = m; }
  return std::min(lo, 30.f);
}

// candela a headlamp sends h degrees to its left and v up: the shader's `beam`, dipped, and the main beam with it
inline float headlampCandela(float h, float v, bool main) {
  auto g = [](float x) { return std::exp(-x * x); };
  auto step = [](float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3.f - 2.f * x); };
  const float cut = -0.57f + std::min(std::max(h, 0.f) * 0.268f, 2.f), below = 1.f - step(cut - 0.15f, cut + 0.35f, v);
  const float spread = 9.f + 9.f * std::clamp(-v / 6.f, 0.f, 1.f);
  const float hot = 20000.f * g(h / spread) * (0.03f + 0.97f * g((v + 1.3f) / 1.8f)), fill = 600.f * g(h / 35.f) * (1.f - step(-8.f, -2.f, v));
  // (over the cut-off a real one still throws some light, up to 440 cd allowed: 150 here, fading to the side: a prior)
  const float stray = 150.f * g(h / 45.f) * g(v / 30.f);
  const float dipped = std::max((hot + fill) * (0.02f + 0.98f * below), stray);
  return main ? dipped + 78000.f * g(h / 5.f) * g(v / 2.4f) + 27000.f * g(h / 18.f) * g(v / 6.f) : dipped;
}
// one of the four lamps of a night stage's pod: a quarter of the shader's `podBeam`, and the same stray light over its edge
inline float podCandela(float h, float v) {
  auto g = [](float x) { return std::exp(-x * x); };
  const float w = v + 0.5f, h2 = h * h, v2 = w * w;
  return 0.5f * (430000.f * std::exp(-h2 / 17.6f - v2 / 3.6f) + 25000.f * std::exp(-h2 / 196.f - v2 / 16.f) + 122000.f * std::exp(-h2 / 81.f - v2 / 9.f)
                 + 18000.f * std::exp(-h2 / 676.f - v2 / 20.f)) + 150.f * g(h / 45.f) * g(v / 30.f);
}
// a tail or stop lamp's, `off` degrees from straight behind: regulation 7 has 4 to 12 cd and 60 to 185 there (within those, and how it falls
// to the side: priors)
inline float taillampCandela(float off, bool braking) {
  return off > 85.f ? 0.f : (braking ? 100.f : 8.f) * (0.12f + 0.88f * std::exp(-(off / 25.f) * (off / 25.f)));
}

}  // namespace race
