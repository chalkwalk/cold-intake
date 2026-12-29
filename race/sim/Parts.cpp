#include "Parts.h"
#include <algorithm>
#include <cmath>

namespace race {

float Parts::rnd() {
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return float(rng_ >> 8) / 16777216.f;
}

void Parts::add(const Part& p) {
  if (parts_.size() < size_t(kCapacity)) { parts_.push_back(p); return; }
  parts_[next_] = p;  // (the oldest makes room)
  next_ = (next_ + 1) % size_t(kCapacity);
}

void Parts::shed(V3 at, V3 out, V3 carVel, float crush, bool wing, int car, bool mirror) {
  auto r = [&](float a) { return a * (2.f * rnd() - 1.f); };
  auto one = [&](V3 size, bool painted) {
    Part q;
    q.p = at + V3{r(0.2f), r(0.2f), 0.1f + 0.2f * rnd()};
    q.v = carVel * (0.5f + 0.4f * rnd()) + out * (1.f + 3.f * rnd()) + V3{r(1.5f), r(1.5f), 1.f + 2.5f * rnd()};
    q.spin = {r(9.f), r(9.f), r(9.f)};
    q.rot = Quat::axisAngle(norm(V3{r(1.f), r(1.f), 1.f}), r(3.f));
    q.size = size;
    q.painted = painted;
    q.car = car;
    add(q);
  };
  if (mirror) one({0.20f, 0.13f, 0.09f}, true);
  if (wing) one({0.35f, 1.4f, 0.03f}, true);
  const int n = std::min(int(crush * 25.f), 10);  // from 4 cm of crush: a shard, 40 cm: ten
  for (int i = 0; i < n; ++i) {
    const float s = 0.06f + 0.24f * rnd() * rnd();
    one({s, s * (0.35f + 0.5f * rnd()), 0.004f + 0.006f * rnd()}, rnd() < 0.55f);
  }
}

void Parts::heard(Part& q, float speed, bool soft) {
  // (a touch within 30 ms of the last is the same one, still settling)
  if (q.aloft > 0.03f && speed > 0.4f) struck_[strikes_++ % kHeard] = {q.p, q.size, speed, soft};
  q.aloft = 0.f;
}

void Parts::step(float dt, const Ground& ground) {
  for (Part& q : parts_) {
    if (q.resting) continue;
    const float sp = len(q.v);
    // a thin plate of ~3 kg/m2 in the air: it falls at about 6 m/s
    q.v = (q.v + V3{0, 0, -9.81f} * dt) * (1.f / (1.f + dt * 0.25f * sp));
    q.p = q.p + q.v * dt;
    q.rot = q.rot.integrate(q.spin, dt);
    float h; V3 n;
    const bool soft = ground(q.p.x, q.p.y, h, n);
    q.aloft += dt;
    if (q.aloft > 0.03f) q.slide = 0.f;  // (it skips: the same slide)
    // how far its lowest corner is under its middle
    const V3 ax = q.rot.rotate({1, 0, 0}), ay = q.rot.rotate({0, 1, 0}), az = q.rot.rotate({0, 0, 1});
    const float reach = 0.5f * (q.size.x * std::fabs(dot(ax, n)) + q.size.y * std::fabs(dot(ay, n)) + q.size.z * std::fabs(dot(az, n)));
    const float gap = (q.p.z - h) * n.z - reach;
    if (gap > 0.f) continue;
    q.p = q.p + n * -gap;
    const float vn = dot(q.v, n);
    {
      // the corner that struck, and how fast it came down: the piece's own fall and its tumbling
      const auto toward = [&](V3 a, float size) { return a * (dot(a, n) > 0.f ? -0.5f * size : 0.5f * size); };
      const V3 corner = toward(ax, q.size.x) + toward(ay, q.size.y) + toward(az, q.size.z);
      heard(q, -dot(q.v + cross(q.spin, corner), n), soft);
    }
    V3 vt = q.v - n * vn;
    const float slide = len(vt);
    q.slide = slide; q.soft = soft;
    vt = vt * std::max(1.f - 0.5f * 9.81f * dt / std::max(slide, 1e-3f), 0.f);  // (friction 0.5)
    q.v = vt + n * (vn < -0.8f ? -0.3f * vn : 0.f);
    // it falls flat: turned toward lying on the ground, its tumbling lost
    const V3 up = dot(az, n) < 0.f ? az * -1.f : az;
    q.spin = (q.spin + cross(up, n) * (60.f * dt)) * (1.f / (1.f + 6.f * dt));
    if (len(q.v) < 0.15f && dot(up, n) > 0.985f && len(q.spin) < 0.6f) {
      q.resting = true;
      q.slide = 0.f;
      const V3 a = cross(up, n);
      const float s = len(a);
      if (s > 1e-4f) q.rot = Quat::axisAngle(a * (1.f / s), std::asin(std::min(s, 1.f))).mul(q.rot).normalized();
      q.p = q.p + n * (0.5f * q.size.z + 0.002f - (q.p.z - h) * n.z);
    }
  }
}

int Parts::hit(V3 c, V3 fwd, V3 left, float hx, float hy, V3 vel, float track, float tyre) {
  int cut = -1;
  knock_ = {};
  if (dot(vel, vel) < 1.f) return cut;
  for (Part& q : parts_) {
    const V3 d = q.p - c;
    if (std::fabs(dot(d, fwd)) > hx || std::fabs(dot(d, left)) > hy || std::fabs(d.z) > 0.9f) continue;
    if (dot(q.v - vel, q.v - vel) < 0.36f * dot(vel, vel)) continue;  // (already carried along)
    if (tyre > 0.f && q.aloft < 0.05f + (q.resting ? 1e9f : 0.f)) {  // (lying or sliding: one in the air goes over or bounces off)
      const float y = dot(d, left), reach = 0.5f * (tyre + std::min(q.size.x, q.size.y));
      if (std::fabs(std::fabs(y) - 0.5f * track) < reach && rnd() < (q.size.z > 0.02f ? kWingCuts : kShardCuts))
        cut = (dot(vel, fwd) > 0.f ? 0 : 2) + (y > 0.f ? 0 : 1);
    }
    // (one in the air meets the body; one on the road goes under it)
    if (!q.resting && q.aloft > 0.05f) {
      const Knock k{q.p, len(q.v - vel), kilos(q.size), std::max(std::min(q.size.x, q.size.y), 0.05f)};
      if (k.kilos * k.speed * k.speed / k.wide > knock_.kilos * knock_.speed * knock_.speed / knock_.wide) knock_ = k;
    }
    q.resting = false;
    q.aloft = 1.f;
    heard(q, 0.5f * len(q.v - vel), false);  // (a glancing blow: half the closing speed, a prior)
    q.v = vel * (0.5f + 0.3f * rnd()) + left * (dot(d, left) > 0.f ? 1.5f : -1.5f) + V3{0, 0, 0.5f + 1.5f * rnd()};
    q.spin = {8.f * (rnd() - 0.5f), 8.f * (rnd() - 0.5f), 8.f * (rnd() - 0.5f)};
  }
  return cut;
}

}  // namespace race
