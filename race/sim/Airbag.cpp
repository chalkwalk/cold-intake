#include "Airbag.h"
#include "CarModel.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
float ease(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3.f - 2.f * x); }
constexpr float kPi = 3.14159265f;
constexpr float kFromEye = 0.22f;  // m the cloth is kept ahead of the eye (more than the view's near plane)
constexpr float kStitch = 0.36f;   // of the radius: where the tethers are sewn to the front panel, in a ring
}  // namespace

float Airbag::full(float t) { return t < 0.f ? 0.f : ease((t - kSense) / kFill); }
float Airbag::slack(float t) { return t < 0.f ? 0.f : ease((t - 0.10f) / 0.9f); }

void Airbag::cloth(float t, V3 eye, std::vector<float>& out) {
  out.clear();
  const float f = full(t);
  if (f <= 0.f) return;
  const float size = std::cbrt(f), limp = slack(t);
  constexpr int kRound = 56, kAlong = 44;
  std::vector<V3> p(size_t((kAlong + 1) * kRound));
  std::vector<float> shade(p.size(), 1.f);
  // the face flattens the bag ahead of it, and what gives way there goes to the sides
  const float reach = eye.x + kFromEye, pressed = std::clamp((reach + kDeep * size) / (kDeep * size), 0.f, 0.8f);
  const float wide = 1.f + 0.18f * pressed;
  for (int i = 0; i <= kAlong; ++i) {
    const float u = float(i) / kAlong, s = std::sin(kPi * u);
    for (int j = 0; j < kRound; ++j) {
      const float a = 2.f * kPi * float(j) / kRound, r = kRadius * std::pow(std::max(s, 0.f), 0.8f);
      const float y = r * std::sin(a), z = r * std::cos(a), rim = r / kRadius;
      const float off = (rim - kStitch) * 14.f, stitch = u > 0.5f ? std::exp(-off * off) : 0.f;
      // full: two round panels sewn at the edge, the seam pulled into small gathers
      const float gather = 1.f - 0.018f * rim * rim * (0.5f + 0.5f * std::sin(28.f * a));
      const V3 firm = V3{-0.5f * kDeep * (1.f - std::cos(kPi * u)), y * gather * wide, z * gather * wide} * size
                      + V3{stitch * 0.012f * f, 0, 0};
      // slack: the top half folded down over the hub, the rest hanging over the rim's lower half
      const float fold = 0.030f * rim * std::sin(7.f * a + 2.f * std::sin(2.f * a)) + 0.013f * rim * std::sin(19.f * rim + 5.f * a);
      const float front = u > 0.5f ? 1.f : 0.f;
      const float down = z > 0.f ? 0.40f * z - 0.05f * rim : 1.02f * z - 0.05f * rim;
      const V3 hang{-(0.035f + 0.030f * front * (1.f - rim * rim) + 0.045f * std::exp(-30.f * (rim - 0.6f) * (rim - 0.6f))) * std::min(1.f, 6.f * u) + fold,
                    y * (0.80f + 0.05f * std::sin(3.f * a)), down};
      V3 q = firm + (hang - firm) * limp;
      // (flattened, a little of its roundness left)
      if (q.x < reach) q.x = reach - 0.012f * (1.f - std::exp((q.x - reach) / 0.05f));
      p[size_t(i * kRound + j)] = q;
      shade[size_t(i * kRound + j)] = (1.f - 0.22f * stitch) * (1.f - limp * 0.35f * std::clamp(0.5f - fold / 0.06f, 0.f, 1.f));
    }
  }
  auto at = [&](int i, int j) { return p[size_t(std::clamp(i, 0, kAlong) * kRound + (j + kRound) % kRound)]; };
  auto put = [&](int i, int j) {
    const V3 q = at(i, j);
    V3 n = cross(at(i + 1, j) - at(i - 1, j), at(i, j + 1) - at(i, j - 1));
    if (i == 0) n = {-1, 0, 0};
    if (i == kAlong) n = {1, 0, 0};  // (turned round with the rest)
    const float l = len(n);
    n = l > 1e-9f ? n * (-1.f / l) : V3{-1, 0, 0};
    const float seam = (std::abs(2 * i - kAlong) <= 1 ? 0.80f : 1.f) * shade[size_t(std::clamp(i, 0, kAlong) * kRound + (j + kRound) % kRound)];
    for (float v : {q.x, q.y, q.z, n.x, n.y, n.z, 0.78f * seam, 0.73f * seam, 0.64f * seam, 0.f, 0.9f, float(kMatFabric)}) out.push_back(v);
  };
  for (int i = 0; i < kAlong; ++i)
    for (int j = 0; j < kRound; ++j) {
      if (i > 0) { put(i, j); put(i, j + 1); put(i + 1, j); }
      if (i < kAlong - 1) { put(i, j + 1); put(i + 1, j + 1); put(i + 1, j); }  // (a point at either end)
    }
}

}  // namespace race
