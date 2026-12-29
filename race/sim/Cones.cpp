#include "Cones.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
constexpr float kGyr2 = 0.13f * 0.13f;  // m2: its radius of gyration squared, taken as the same about every axis
// where it touches: the foot's corners, the body half way up on four sides, and round its tip
struct Touch { float x, y, z; };
constexpr float kF = 0.5f * Cones::kFoot, kM = 0.5f * (Cones::kLow + Cones::kTop) * 0.7f, kT = Cones::kTop * 0.7f;
constexpr Touch kTouch[12] = {{kF, kF, 0}, {kF, -kF, 0}, {-kF, kF, 0}, {-kF, -kF, 0},
                              {kM, kM, 0.27f}, {kM, -kM, 0.27f}, {-kM, kM, 0.27f}, {-kM, -kM, 0.27f},
                              {kT, kT, Cones::kTall}, {kT, -kT, Cones::kTall}, {-kT, kT, Cones::kTall}, {-kT, -kT, Cones::kTall}};
}  // namespace

void Cones::stand(const std::vector<V3>& at, const std::vector<float>& yaw) {
  home_.clear();
  for (size_t i = 0; i < at.size(); ++i) {
    Cone c;
    c.p = at[i] + V3{0, 0, kCentre};
    c.v = c.spin = {0, 0, 0};
    c.rot = Quat::axisAngle({0, 0, 1}, i < yaw.size() ? yaw[i] : 0.f);
    home_.push_back(c);
  }
  cones_ = home_;
}

void Cones::reset() { cones_ = home_; }

void Cones::push(Cone& c, V3 r, V3 j) {
  c.v = c.v + j * (1.f / kMassKg);
  c.spin = c.spin + cross(r, j) * (1.f / (kMassKg * kGyr2));
}

void Cones::step(float dt, const Ground& ground, const std::function<void(const Struck&)>& struck) {
  const int n = std::max(int(std::ceil(dt / 0.0025f)), 1);
  const float h = dt / float(n);
  for (Cone& c : cones_) {
    if (c.resting) continue;
    const Under g = ground(c.p.x, c.p.y);
    const V3 up = g.normal, foot{c.p.x, c.p.y, g.height};
    // the wall, unless it is over it or already beyond
    if (g.past > -0.10f && g.past < 0.9f && c.p.z < g.height + kWall) {
      c.p = c.p + g.inward * (g.past + 0.10f);
      const float vn = dot(c.v, g.inward);
      if (vn < 0.f) { c.v = c.v - g.inward * (1.35f * vn); if (vn < -0.8f) struck({c.p, -vn}); }
    }
    float worst = 0.f;
    for (int k = 0; k < n; ++k) {
      c.v = c.v + V3{0, 0, -9.81f * h};
      c.v = c.v * (1.f / (1.f + 0.03f * len(c.v) * h));  // (the air: some 0.05 m2 before a kilo and a half)
      float deep = 0.f;
      for (int pass = 0; pass < 2; ++pass)
        for (const Touch& t : kTouch) {
          const V3 r = c.rot.rotate({t.x, t.y, t.z - kCentre});
          const float in = -dot(c.p + r - foot, up);
          if (in <= 0.f) continue;
          deep = std::max(deep, in);
          const V3 at = c.v + cross(c.spin, r);
          const float vn = dot(at, up);
          if (vn >= 0.f) continue;
          worst = std::max(worst, -vn);
          const auto mass = [&](V3 d) { const V3 a = cross(r, d); return kMassKg / (1.f + dot(a, a) / kGyr2); };
          const float jn = -(1.f + (vn < -0.7f ? 0.35f : 0.f)) * vn * mass(up);
          push(c, r, up * jn);
          const V3 after = c.v + cross(c.spin, r), side = after - up * dot(after, up);
          const float s = len(side);
          if (s > 1e-4f) push(c, r, side * (-std::min(0.7f * jn, s * mass(side * (1.f / s))) / s));
        }
      c.p = c.p + c.v * h + up * (0.4f * std::max(deep - 0.001f, 0.f));
      c.rot = c.rot.integrate(c.spin, h);
      c.spin = c.spin * (1.f / (1.f + 0.6f * h));
    }
    if (worst > 0.8f) struck({c.p, worst});
    c.calm = len(c.v) < 0.10f && len(c.spin) < 0.6f ? c.calm + dt : 0.f;
    if (c.calm > 0.25f) { c.resting = true; c.v = c.spin = {0, 0, 0}; }
  }
}

void Cones::hit(V3 centre, const M3& A, V3 half, V3 vel, V3 turn, const std::function<void(const Struck&)>& struck) {
  const float reach = len(half) + 0.6f;
  for (Cone& c : cones_) {
    if (len(c.p - centre) > reach) continue;
    // the part of it deepest in the box, and the nearest way out through a side
    float most = 0.f; V3 out{}, at{};
    for (const Touch& t : kTouch) {
      const V3 r = c.rot.rotate({t.x, t.y, t.z - kCentre}), d = c.p + r - centre;
      const float x = dot(d, A.col(0)), y = dot(d, A.col(1)), z = dot(d, A.col(2));
      const float ix = half.x - std::fabs(x), iy = half.y - std::fabs(y);
      if (ix <= 0.f || iy <= 0.f || std::fabs(z) > half.z) continue;
      const float in = std::min(ix, iy);
      if (in <= most) continue;
      most = in;
      out = ix < iy ? A.col(0) * (x > 0.f ? 1.f : -1.f) : A.col(1) * (y > 0.f ? 1.f : -1.f);
      at = r;
    }
    if (most <= 0.f) continue;
    const V3 body = vel + cross(turn, c.p + at - centre), rel = c.v + cross(c.spin, at) - body;
    const float vn = dot(rel, out);
    c.p = c.p + out * std::min(most, 0.08f);  // (at speed a car is well into it before the next look)
    c.resting = false; c.calm = 0.f;
    if (vn >= 0.f) continue;
    const V3 a = cross(at, out);
    push(c, at, out * (-1.3f * vn * kMassKg / (1.f + dot(a, a) / kGyr2)));
    if (vn < -0.8f) struck({c.p, -vn});
  }
}

}  // namespace race
