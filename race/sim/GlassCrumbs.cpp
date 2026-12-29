#include "GlassCrumbs.h"
#include <algorithm>
#include <cmath>

namespace race {

float GlassCrumbs::rnd() {
  rng_ = rng_ * 1664525u + 1013904223u;
  return float(rng_ >> 8) / float(1u << 24);
}

void GlassCrumbs::shed(V3 middle, V3 along, V3 up, V3 out, V3 carVel, const GroundZ& groundZ) {
  const int n = int(4.f * len(along) * len(up) * kPerM2);
  const float ground = groundZ(middle.x, middle.y);
  for (int i = 0; i < n; ++i) {
    GlassCrumb c;
    c.p = middle + along * (2.f * rnd() - 1.f) + up * (2.f * rnd() - 1.f) + out * 0.03f;
    const float far = rnd();
    c.v = carVel * (0.8f + 0.2f * rnd()) + out * (0.2f + 2.6f * far * far) + V3{rnd() - 0.5f, rnd() - 0.5f, 0.8f * rnd() - 0.2f};
    c.ground = ground;
    c.seed = rnd();
    if (int(pool_.size()) < kCapacity) pool_.push_back(c);
    else { pool_[next_] = c; next_ = (next_ + 1) % size_t(kCapacity); }  // (the oldest make room)
  }
  moving_ = moving_ || n > 0;
}

void GlassCrumbs::step(float dt, const GroundZ& groundZ) {
  if (!moving_) return;
  moving_ = false;
  for (GlassCrumb& c : pool_) {
    if (c.resting) continue;
    moving_ = true;
    c.v = c.v * (1.f / (1.f + 0.06f * len(c.v) * dt));  // (a 7 mm lump falls at about 13 m/s)
    c.v.z -= 9.81f * dt;
    c.p = c.p + c.v * dt;
    if (c.p.z > c.ground + 0.03f) continue;
    c.ground = groundZ(c.p.x, c.p.y);  // (asked for only near the last known: the road is not flat)
    const float z = c.ground + 0.004f;
    if (c.p.z > z) continue;
    c.p.z = z;
    const float along = std::hypot(c.v.x, c.v.y), bounce = c.v.z < -0.8f ? -0.3f * c.v.z : 0.f;
    // a skip takes some of its way; sliding, friction does (0.5, as the pieces')
    const float keep = bounce > 0.f ? 0.6f : std::max(1.f - 0.5f * 9.81f * dt / std::max(along, 1e-3f), 0.f);
    c.v = {c.v.x * keep, c.v.y * keep, bounce};
    if (bounce == 0.f && along * keep < 0.1f) { c.v = {0, 0, 0}; c.resting = true; }
  }
}

}  // namespace race
