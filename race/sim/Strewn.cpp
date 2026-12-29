#include "Strewn.h"
#include <algorithm>
#include <cmath>

namespace race {

float Strewn::rnd() {
  rng_ = rng_ * 1664525u + 1013904223u;
  return float(rng_ >> 8) / float(1u << 24);
}

void Strewn::lay(const Piece& p) {
  if (int(all_.size()) < kCapacity) { all_.push_back(p); return; }
  next_ %= all_.size();
  all_[next_++] = p;  // (full: the oldest goes)
}

void Strewn::shed(V3 contact, V3 fwd, float dirt, bool gravel, float rolled) {
  if (dirt < 0.05f || rolled <= 0.f) return;
  // up to 2.5 a metre from a wheel fully caked, most in the first metres (priors)
  owed_ += (gravel ? 2.5f : 1.2f) * dirt * dirt * rolled;
  const V3 side{-fwd.y, fwd.x, 0.f};
  while (owed_ >= 1.f) {
    owed_ -= 1.f;
    const V3 at = contact + side * ((rnd() - 0.5f) * 0.45f) - fwd * (0.2f + 0.6f * rnd());
    const float r = rnd();
    const DebrisKind k = gravel ? DebrisKind::Stone : r < 0.85f ? DebrisKind::Soil : DebrisKind::Turf;
    lay({at, k == DebrisKind::Turf ? 0.04f + 0.04f * rnd() : 0.010f + 0.020f * rnd() * rnd(), rnd(), k});
  }
}

void Strewn::roll(V3 contact, V3 fwd, V3 vel, float half, Debris& out) {
  const float v = len(vel);
  if (v < 1.f) return;
  const float reach = 0.12f + 0.012f * v;  // (what it covers in a frame)
  for (size_t i = 0; i < all_.size();) {
    const V3 d = all_[i].p - contact;
    const float along = d.x * fwd.x + d.y * fwd.y, off = -d.x * fwd.y + d.y * fwd.x;
    if (std::fabs(d.x) > 2.f || std::fabs(along) > reach || std::fabs(off) > half || std::fabs(d.z) > 0.5f) { ++i; continue; }
    // squeezed out to the side it lies on, or thrown up behind; a few a car's height (priors)
    const V3 side{-fwd.y, fwd.x, 0.f};
    const float out01 = off / half, hard = std::min(v, 40.f);
    const V3 u = vel * (0.10f + 0.35f * rnd()) + side * ((out01 + 0.6f * (rnd() - 0.5f)) * 0.10f * hard) + V3{0, 0, (0.02f + 0.08f * rnd()) * hard};
    out.fling(all_[i].kind, all_[i].p + V3{0, 0, 0.02f}, u, all_[i].size);
    all_[i] = all_.back();
    all_.pop_back();
  }
}

}  // namespace race
