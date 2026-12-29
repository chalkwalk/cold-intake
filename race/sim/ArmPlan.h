#pragma once
// The driver's two arms over the whole turn of the wheel, planned together (DESIGN 17.13): how far out each elbow swings, so that the arms
// go over one another and not through, with the wrists as near straight as that lets them be. The parts' thicknesses are
// race/assets/make_driver.py's. No GL here.
#include "DriverPose.h"
#include <array>
#include <vector>

namespace race {

// between two straight lengths: the least distance, less what each is thick there (thinning evenly from a to b)
struct Limb { V3 a, b; float ra, rb; };
inline float gapBetween(const Limb& p, const Limb& q) {
  const V3 u = p.b - p.a, v = q.b - q.a, w = p.a - q.a;
  const float a = dot(u, u), b = dot(u, v), c = dot(v, v), d = dot(u, w), e = dot(v, w), D = a * c - b * b;
  float s = D > 1e-9f ? std::clamp((b * e - c * d) / D, 0.f, 1.f) : 0.f;
  float t = c > 1e-9f ? (b * s + e) / c : 0.f;
  if (t < 0.f || t > 1.f) { t = std::clamp(t, 0.f, 1.f); s = a > 1e-9f ? std::clamp((b * t - d) / a, 0.f, 1.f) : 0.f; }
  return len(w + u * s - v * t) - (p.ra + (p.rb - p.ra) * s) - (q.ra + (q.rb - q.ra) * t);
}
struct ArmLimbs { Limb upper, fore, hand; };
inline ArmLimbs limbsOf(const ArmPose& a) {
  return {{a.shoulder, a.elbow, 0.066f, 0.053f}, {a.elbow, a.wrist, 0.049f, 0.031f}, {a.wrist, a.wrist + a.way * 0.085f, 0.030f, 0.030f}};
}
inline float gapBetween(const ArmPose& l, const ArmPose& r) {
  const ArmLimbs p = limbsOf(l), q = limbsOf(r);
  float g = 1.f;
  for (const Limb* i : {&p.upper, &p.fore, &p.hand})
    for (const Limb* j : {&q.upper, &q.fore, &q.hand})
      g = std::min(g, gapBetween(*i, *j));
  return g;
}

// One car's driver. Where the hands are goes by the wheel's angle alone, so the elbows' way through the whole turn is found once: at every
// few degrees each pair of elbows' places is priced, and the cheapest way through them all that never jumps is kept. To the right, mirrored.
class ArmPlan {
public:
  bool made() const { return !way_[0].empty(); }
  // fixed: the hands never let go (a single-seater's grips); most: the furthest it turns, rad
  void make(V3 eye, V3 hub, float tilt, float rim, bool fixed, float most) {
    eye_ = eye; hub_ = hub; tilt_ = tilt; rim_ = rim; fixed_ = fixed;
    const int n = int(std::ceil(most / kStep)) + 1;
    for (int still = 0; still < 2; ++still) plan(n, still ? 0.f : 1.f, way_[still]);
  }
  // turn: the wheel's, rad, + left; hurry: 0 .. 1, how briskly it is turned (held still half way across, a hand comes near the rim)
  std::array<ArmPose, 2> at(float turn, float hurry) const {  // the left's, the right's
    const float w = std::fabs(turn) / kStep;
    const int i = std::min(int(w), int(way_[0].size()) - 2);
    const float f = std::min(w - float(i), 1.f);
    float swing[2];
    for (int k = 0; k < 2; ++k) {
      auto of = [&](int still) { return way_[still][i][k] + (way_[still][i + 1][k] - way_[still][i][k]) * f; };
      swing[k] = of(1) + (of(0) - of(1)) * hurry;
    }
    if (turn < 0.f) std::swap(swing[0], swing[1]);
    return {arm(1, turn, hurry, swing[0]), arm(-1, turn, hurry, swing[1])};
  }

private:
  static constexpr float kStep = 4.f * kDeg, kSwing0 = -0.75f, kSwingStep = 0.25f;
  static constexpr int kSwings = 13;
  static constexpr float kClear = 0.012f;  // m between the arms, wanted

  ArmPose arm(int side, float turn, float hurry, float swing) const {
    if (fixed_) return armPose(side, eye_, hub_, tilt_, rim_, -turn, kGripUpFormula, swing);
    const HandPair h = handsOn(turn, 1.5707963f - kGripUp, hurry);
    const Hand& q = side > 0 ? h.left : h.right;
    const HandWay by = q.reach ? kReach : kBack;
    return armPoseAt(side, eye_, hub_, tilt_, {-by.off * q.free, rim_ * q.y, rim_ * q.z + by.up * q.free}, float(side) * 1.5707963f - q.at, swing);
  }
  float price(const ArmPose& a, float swing) const {
    auto over = [](float x) { return x > 0.f ? x * x : 0.f; };
    float c = a.bent * a.bent + 4.f * over(a.bent - 1.05f) + 0.15f * swing * swing;  // (a wrist goes some 60 to 75 degrees)
    c += 400.f * over(std::fabs(a.elbow.y - eye_.y) - 0.33f);  // the door
    // their own chest, and the wheel, which a forearm passes on the near side of
    const Limb chest{eye_ + V3{-0.09f, 0.f, -0.27f}, eye_ + V3{-0.10f, 0.f, -0.60f}, 0.13f, 0.13f}, fore = limbsOf(a).fore;
    c += 400.f * over(0.01f - gapBetween(fore, chest));
    const V3 ahead{std::cos(tilt_), 0.f, -std::sin(tilt_)};
    for (float t : {0.35f, 0.6f, 0.85f}) {
      const V3 q = fore.a + (fore.b - fore.a) * t - hub_;
      const float x = dot(q, ahead), r = len(q - ahead * x);
      if (r < rim_ + 0.05f) c += 400.f * over(x + 0.055f);
    }
    return c;
  }
  void plan(int n, float hurry, std::vector<std::array<float, 2>>& out) const {
    constexpr int kAll = kSwings * kSwings;
    const int most = hurry > 0.5f ? 1 : 2;  // (steps of swing for one of the wheel's: turned slowly, there is time)
    std::vector<std::array<unsigned char, kAll>> from(n);
    std::array<float, kAll> was{}, now{};
    std::array<ArmPose, kSwings> l, r;
    std::array<float, kSwings> pl, pr;
    auto swing = [](int k) { return kSwing0 + kSwingStep * float(k); };
    for (int i = 0; i < n; ++i) {
      for (int k = 0; k < kSwings; ++k) {
        l[k] = arm(1, kStep * float(i), hurry, swing(k)); pl[k] = price(l[k], swing(k));
        r[k] = arm(-1, kStep * float(i), hurry, swing(k)); pr[k] = price(r[k], swing(k));
      }
      for (int a = 0; a < kSwings; ++a)
        for (int b = 0; b < kSwings; ++b) {
          const float in = std::max(kClear - gapBetween(l[a], r[b]), 0.f);
          float best = 1e9f;
          if (i == 0) best = a == b ? 0.f : 1e6f;  // (straight ahead, alike)
          else
            for (int da = -most; da <= most; ++da)
              for (int db = -most; db <= most; ++db) {
                const int p = a + da, q = b + db;
                if (p < 0 || q < 0 || p >= kSwings || q >= kSwings) continue;
                const float c = was[p * kSwings + q] + 0.03f * float(da * da + db * db);
                if (c < best) { best = c; from[i][a * kSwings + b] = static_cast<unsigned char>(p * kSwings + q); }
              }
          now[a * kSwings + b] = best + pl[a] + pr[b] + 60.f * in + 1500.f * in * in;
        }
      was = now;
    }
    int k = int(std::min_element(was.begin(), was.end()) - was.begin());
    std::vector<std::array<float, 2>> raw(n);
    for (int i = n - 1; i >= 0; --i) { raw[i] = {swing(k / kSwings), swing(k % kSwings)}; if (i > 0) k = from[i][k]; }
    out.resize(n);
    for (int i = 0; i < n; ++i)  // (its steps smoothed)
      for (int s = 0; s < 2; ++s) {
        float sum = 0.f;
        for (int d = -2; d <= 2; ++d) { const int j = i + d; sum += float(3 - std::abs(d)) * raw[std::min(std::abs(j), n - 1)][j < 0 ? 1 - s : s]; }
        out[i][s] = sum / 9.f;
      }
  }

  V3 eye_, hub_;
  float tilt_ = 0.f, rim_ = 0.18f;
  bool fixed_ = false;
  std::vector<std::array<float, 2>> way_[2];
};

}  // namespace race
