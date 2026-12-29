#include "LampPod.h"
#include "PartMesh.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
constexpr float kPi = 3.14159265f;

// a profile (x forward, radius) turned about the lamp's axis; seen from the left of its run
void turned(CarPart& p, V3 c, const std::vector<std::pair<float, float>>& prof, const Look& l) {
  constexpr int kN = 28;
  for (size_t i = 0; i + 1 < prof.size(); ++i) {
    const auto [xa, ra] = prof[i];
    const auto [xb, rb] = prof[i + 1];
    const float dx = xb - xa, dr = rb - ra, L = std::max(std::hypot(dx, dr), 1e-6f);
    const float nr = dx / L, nx = -dr / L;
    for (int k = 0; k < kN; ++k) {
      const float t0 = 2.f * kPi * float(k) / kN, t1 = 2.f * kPi * float(k + 1) / kN;
      auto P = [&](float x, float r, float t) { return V3{c.x + x, c.y + r * std::cos(t), c.z + r * std::sin(t)}; };
      auto N = [&](float t) { return V3{nx, nr * std::cos(t), nr * std::sin(t)}; };
      if (ra > 1e-5f) tri(p, {P(xa, ra, t0), P(xa, ra, t1), P(xb, rb, t0)}, {N(t0), N(t1), N(t0)}, l);
      if (rb > 1e-5f) tri(p, {P(xb, rb, t0), P(xa, ra, t1), P(xb, rb, t1)}, {N(t0), N(t1), N(t1)}, l);
    }
  }
}
}  // namespace

LampPod makeLampPod(const std::map<std::string, CarPart>& car, const std::string& body) {
  LampPod pod;
  if (body == "formula" || !car.count("body")) return pod;
  float nose = -1e9f;
  for (const char* n : {"body", "bonnet", "bumper_front", "bumpers"})
    if (auto it = car.find(n); it != car.end()) nose = std::max(nose, it->second.maxX);
  const Skin skin(car, nose - 1.2f);
  constexpr float r = kPodRadius, kDeep = 0.10f;
  const float in = 0.108f, out = 0.324f;  // off the centre line: the four just clear of each other
  // as far forward as the bonnet is flat enough to stand it on (no steeper than about 20 degrees)
  float x = nose - 0.12f;
  for (; x > nose - 0.9f; x -= 0.02f) {
    const float a = skin.top(x, 0.f), b = skin.top(x - 0.12f, 0.f), e = skin.top(x, out + r), f = skin.top(x - 0.12f, out + r);
    if (a > 0.f && e > 0.f && (b - a) / 0.12f < 0.38f && (f - e) / 0.12f < 0.38f && a - e < 0.10f) break;
  }
  if (x <= nose - 0.9f) return pod;
  float under = -1.f;
  for (float y = -(out + r); y <= out + r + 1e-3f; y += 0.5f * r)
    for (float d : {0.f, 0.5f * kDeep, kDeep}) under = std::max(under, skin.top(x - d, y));
  const float z = under + r + 0.022f;

  const Look black{{0.018f, 0.018f, 0.020f}, 0.f, 0.45f, kMatPlain}, rim{{0.30f, 0.30f, 0.31f}, 0.9f, 0.30f, kMatPlain},
      mirror{{0.80f, 0.80f, 0.82f}, 1.f, 0.12f, kMatPlain}, lens{{1.f, 0.98f, 0.94f}, 0.f, 0.08f, kMatHeadlamp};
  for (float y : {out, in, -in, -out}) {
    const V3 c{x, y, z};
    // the shell from behind, its rim, the reflector inside it and the lens, slightly domed
    turned(pod.part, c, {{-kDeep, 0.f}, {-0.098f, 0.035f}, {-0.085f, 0.060f}, {-0.055f, 0.080f}, {-0.012f, 0.088f}}, black);
    turned(pod.part, c, {{-0.012f, 0.088f}, {0.f, r}, {0.010f, r}, {0.013f, 0.087f}, {0.010f, 0.082f}}, rim);
    turned(pod.part, c, {{0.010f, 0.082f}, {-0.004f, 0.079f}, {-0.012f, 0.070f}}, mirror);
    turned(pod.part, c, {{-0.012f, 0.070f}, {-0.006f, 0.050f}, {-0.003f, 0.026f}, {-0.002f, 0.f}}, lens);
    // its foot on the bar
    box(pod.part, {x - 0.060f, y - 0.014f, z - r - 0.008f}, {x - 0.030f, y + 0.014f, z - 0.070f}, black);
    pod.lamps.push_back({x, y, z});
  }
  // the bar, and its two legs down into the bonnet
  const float barLo = z - r - 0.022f, barHi = z - r - 0.004f;
  box(pod.part, {x - 0.062f, -(out + 0.05f), barLo}, {x - 0.028f, out + 0.05f, barHi}, black);
  for (float y : {0.5f * (in + out), -0.5f * (in + out)})
    box(pod.part, {x - 0.058f, y - 0.016f, skin.top(x - 0.045f, y) - 0.03f}, {x - 0.032f, y + 0.016f, barHi}, black);
  return pod;
}

}  // namespace race
