#pragma once
// The driver's two arms over the whole turn of the wheel, planned together (DESIGN 17.13): how far out each elbow swings, so that the arms
// go over one another and not through, with the wrists as near straight as that lets them be. The parts' thicknesses are
// race/assets/make_driver.py's. No GL here.
#include "CarModel.h"
#include "DriverPose.h"
#include <array>
#include <initializer_list>
#include <map>
#include <string>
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

// What stands round the driver, and how far from it any place is: every 2 cm of the space their arms move in
class Around {
public:
  bool empty() const { return far_.empty(); }
  void make(V3 eye, const std::vector<V3>& points) {  // points: on the parts, no further apart than a step
    far_.clear();
    if (points.empty()) return;
    org_ = eye + V3{-0.30f, -0.46f, -0.70f};
    far_.assign(size_t(kX) * kY * kZ, 1.f);
    for (const V3& q : points) {
      const V3 g = (q - org_) * (1.f / kStep);
      const int x = int(std::lround(g.x)), y = int(std::lround(g.y)), z = int(std::lround(g.z));
      if (x >= 0 && y >= 0 && z >= 0 && x < kX && y < kY && z < kZ) far_[at(x, y, z)] = 0.f;
    }
    // (outwards from them, a step at a time along the sides and corners of the cells: there, then back)
    for (const int way : {1, -1})
      for (int n = 0; n < kX * kY * kZ; ++n) {
        const int i = way > 0 ? n : kX * kY * kZ - 1 - n, z = i % kZ, y = i / kZ % kY, x = i / kZ / kY;
        float& f = far_[size_t(i)];
        for (int k = 0; k < 13; ++k) {  // (the 13 neighbours gone over already)
          const int c = k, dx = -way * (c / 9 == 0 ? 1 : 0), dy = dx ? c / 3 % 3 - 1 : (c < 12 ? -way : 0), dz = dx ? c % 3 - 1 : (c < 12 ? c - 10 : -way);
          const int a = x + dx, b = y + dy, e = z + dz;
          if (a < 0 || b < 0 || e < 0 || a >= kX || b >= kY || e >= kZ) continue;
          f = std::min(f, far_[at(a, b, e)] + kStep * std::sqrt(float(dx * dx + dy * dy + dz * dz)));
        }
      }
  }
  float from(V3 q) const {  // m, to half a step or so
    const V3 g = (q - org_) * (1.f / kStep);
    const int x = int(g.x), y = int(g.y), z = int(g.z);
    if (far_.empty() || g.x < 0.f || g.y < 0.f || g.z < 0.f || x >= kX - 1 || y >= kY - 1 || z >= kZ - 1) return 1.f;
    const float u = g.x - float(x), v = g.y - float(y), w = g.z - float(z);
    auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
    auto row = [&](int a, int b) { return mix(far_[at(a, b, z)], far_[at(a, b, z + 1)], w); };
    return mix(mix(row(x, y), row(x, y + 1), v), mix(row(x + 1, y), row(x + 1, y + 1), v), u);
  }

private:
  static constexpr float kStep = 0.02f;
  static constexpr int kX = 51, kY = 47, kZ = 43;
  static size_t at(int x, int y, int z) { return size_t((x * kY + y) * kZ + z); }
  V3 org_;
  std::vector<float> far_;
};
// how deep an arm is in it, at the most, m (0 clear): its upper end, in the shoulder, is not counted
inline float armInto(const Around& around, const ArmPose& a) {
  if (around.empty()) return 0.f;
  float in = 0.f;
  const ArmLimbs l = limbsOf(a);
  auto along = [&](const Limb& m, std::initializer_list<float> ts) { for (float t : ts) in = std::max(in, m.ra + (m.rb - m.ra) * t - around.from(m.a + (m.b - m.a) * t)); };
  along(l.upper, {0.2f, 0.4f, 0.6f, 0.8f, 1.f}); along(l.fore, {0.2f, 0.4f, 0.6f, 0.8f, 1.f}); along(l.hand, {0.5f, 1.f});
  return in;
}

// the hard parts of a car near its driver's arms, every 15 mm (what the seat and its belts do is give)
inline std::vector<V3> hardParts(const std::map<std::string, CarPart>& parts, V3 eye) {
  std::vector<V3> out;
  for (const char* n : {"body", "cockpit_liner", "headrest", "dash", "dash_roll", "cabin_soft", "cabin_strip", "cabin_metal", "door_l", "door_r", "cockpit_rim", "pillar_lining", "pillar_trim"}) {
    const auto p = parts.find(n);
    if (p == parts.end()) continue;
    const std::vector<float>& v = p->second.verts;
    for (size_t i = 0; i + 36 <= v.size(); i += 36) {
      const V3 a{v[i], v[i + 1], v[i + 2]}, b{v[i + 12], v[i + 13], v[i + 14]}, c{v[i + 24], v[i + 25], v[i + 26]};
      const V3 lo{std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y}), std::min({a.z, b.z, c.z})}, hi{std::max({a.x, b.x, c.x}), std::max({a.y, b.y, c.y}), std::max({a.z, b.z, c.z})};
      if (hi.x < eye.x - 0.32f || lo.x > eye.x + 0.74f || hi.y < eye.y - 0.48f || lo.y > eye.y + 0.48f || hi.z < eye.z - 0.72f || lo.z > eye.z + 0.18f) continue;
      const int m = std::clamp(1 + int(std::max({len(b - a), len(c - a), len(c - b)}) / 0.015f), 1, 120);
      for (int j = 0; j <= m; ++j)
        for (int k = 0; j + k <= m; ++k) out.push_back(a + (b - a) * (float(j) / float(m)) + (c - a) * (float(k) / float(m)));
    }
  }
  return out;
}

// One car's driver. Where the hands are goes by the wheel's angle alone, so the elbows' way through the whole turn is found once: at every
// few degrees each pair of elbows' places is priced, and the cheapest way through them all that never jumps is kept. From full lock to full lock as one way: the door is on one side only.
class ArmPlan {
public:
  bool made() const { return !way_[0].empty(); }
  // fixed: the hands never let go (a single-seater's grips); most: the furthest it turns, rad; around: points on
  // what stands round the driver
  void make(V3 eye, V3 hub, float tilt, float rim, bool fixed, float most, const std::vector<V3>& around = {}) {
    around_.make(eye, around);
    eye_ = eye; hub_ = hub; tilt_ = tilt; rim_ = rim; fixed_ = fixed;
    lock_ = kStep * std::ceil(most / kStep);
    const int n = 2 * int(std::lround(lock_ / kStep)) + 1;
    for (int still = 0; still < (fixed ? 1 : 2); ++still) plan(n, still ? 0.f : 1.f, way_[still]);
  }
  const Around& around() const { return around_; }
  // turn: the wheel's, rad, + left; hurry: 0 .. 1, how briskly it is turned (held still half way across, a hand comes near the rim)
  std::array<ArmPose, 2> at(float turn, float hurry) const {  // the left's, the right's
    const float w = std::clamp((turn + lock_) / kStep, 0.f, float(way_[0].size() - 1));
    const int i = std::min(int(w), int(way_[0].size()) - 2);
    const float f = std::min(w - float(i), 1.f);
    float swing[2];
    for (int k = 0; k < 2; ++k) {
      auto of = [&](int still) { return way_[still][i][k] + (way_[still][i + 1][k] - way_[still][i][k]) * f; };
      swing[k] = fixed_ ? of(0) : of(1) + (of(0) - of(1)) * hurry;
    }
    return {arm(1, turn, hurry, swing[0]), arm(-1, turn, hurry, swing[1])};
  }

private:
  static constexpr float kStep = 4.f * kDeg, kSwing0 = -0.2f, kSwingStep = 0.1f;
  static constexpr int kSwings = 18;
  static constexpr float kClear = 0.012f;  // m between the arms, wanted

  static constexpr float kSqueeze = 0.025f;  // m: a single-seater's sides hold the shoulders in (a prior)

  ArmPose arm(int side, float turn, float hurry, float swing) const {
    if (fixed_) return armPose(side, eye_ - V3{0.f, float(side) * kSqueeze, 0.f}, hub_, tilt_, rim_, -turn, kGripUpFormula, swing, kGripTurns * turn + float(side) * kGripRest);
    const HandPair h = handsOn(turn, 1.5707963f - kGripUp, hurry);
    const Hand& q = side > 0 ? h.left : h.right;
    const HandWay by = q.reach ? kReach : kBack;
    const float wide = std::max(rim_ / 0.18f, 1.f);
    return armPoseAt(side, eye_, hub_, tilt_, {-by.off * wide * q.free, rim_ * q.y, rim_ * q.z + by.up * q.free}, float(side) * 1.5707963f - q.at, swing);
  }
  float price(const ArmPose& a, float swing) const {
    auto over = [](float x) { return x > 0.f ? x * x : 0.f; };
    // (an elbow hangs a little out from the body, and goes no higher than it must)
    float c = strain(a) + 0.6f * (swing - 0.3f) * (swing - 0.3f) + 30.f * over(a.elbow.z - a.shoulder.z);
    c += 400.f * over(std::fabs(a.elbow.y - eye_.y) - 0.33f);  // the door
    const float in = armInto(around_, a);
    c += 200.f * in + 6000.f * in * in;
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
    const int most = hurry > 0.5f ? 2 : 4;  // (steps of swing for one of the wheel's: turned slowly, there is time)
    std::vector<std::array<short, kAll>> from(n);
    std::array<float, kAll> was{}, now{};
    std::array<ArmPose, kSwings> l, r;
    std::array<float, kSwings> pl, pr;
    auto swing = [](int k) { return kSwing0 + kSwingStep * float(k); };
    for (int i = 0; i < n; ++i) {
      for (int k = 0; k < kSwings; ++k) {
        l[k] = arm(1, kStep * float(i) - lock_, hurry, swing(k)); pl[k] = price(l[k], swing(k));
        r[k] = arm(-1, kStep * float(i) - lock_, hurry, swing(k)); pr[k] = price(r[k], swing(k));
      }
      for (int a = 0; a < kSwings; ++a)
        for (int b = 0; b < kSwings; ++b) {
          float best = 1e9f;
          if (i == 0) best = 0.f;
          else
            for (int da = -most; da <= most; ++da)
              for (int db = -most; db <= most; ++db) {
                const int p = a + da, q = b + db;
                if (p < 0 || q < 0 || p >= kSwings || q >= kSwings) continue;
                const float c = was[p * kSwings + q] + 0.005f * float(da * da + db * db);
                if (c < best) { best = c; from[i][a * kSwings + b] = static_cast<short>(p * kSwings + q); }
              }
          float& cost = now[a * kSwings + b] = best + pl[a] + pr[b];
          const float in = std::max(kClear - gapBetween(l[a], r[b]), 0.f);
          cost += 250.f * in + 6000.f * in * in;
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
        for (int d = -2; d <= 2; ++d) { const int j = i + d; sum += float(3 - std::abs(d)) * raw[std::clamp(j, 0, n - 1)][s]; }
        out[i][s] = sum / 9.f;
      }
  }

  V3 eye_, hub_;
  Around around_;
  float tilt_ = 0.f, rim_ = 0.18f, lock_ = 0.f;
  bool fixed_ = false;
  std::vector<std::array<float, 2>> way_[2];
};

}  // namespace race
