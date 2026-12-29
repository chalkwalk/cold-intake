#include "DustPlume.h"
#include <algorithm>
#include <cmath>

namespace race {

float DustPlume::rnd() {
  rng_ = rng_ * 1664525u + 1013904223u;
  return float(rng_ >> 8) / float(1u << 24);
}

float DustPlume::loose(SurfaceType s, float wetness, float slip) {
  // (a gravel trap's stones are washed and round: little of it is dust)
  const float dry = s == SurfaceType::Dirt || s == SurfaceType::DeepSnow ? 1.f : s == SurfaceType::Snow || s == SurfaceType::Sand ? 0.55f :  // (powder: priors)
                     s == SurfaceType::Gravel ? 0.6f : s == SurfaceType::Grass ? 0.06f + 0.34f * std::clamp((slip - 1.f) / 8.f, 0.f, 1.f) : 0.f;
  return dry * std::max(1.f - 3.f * wetness, 0.f);
}

void DustPlume::raise(int id, V3 tail, V3 fwd, V3 vel, float width, float height, float massKg, float share, float dt) {
  const float v = len(vel);
  if (share <= 0.01f || v < 2.f || id < 0 || id >= kCars) return;
  float& owed = owed_[size_t(id)];
  owed += v * dt / kEvery;
  const V3 up{0, 0, 1}, side = cross(up, fwd), way = vel * (1.f / v);
  const float thick = std::min(0.74f * share * (v / 25.f) * (massKg / 1300.f), 0.88f);
  while (owed >= 1.f) {
    owed -= 1.f;
    DustPuff q;
    q.start = q.size = (0.55f + 0.35f * rnd()) * height;
    q.p = tail - way * (owed * kEvery) + side * ((rnd() - 0.5f) * 0.9f * width) + up * (0.3f * q.size);
    q.ground = tail.z;
    // the wake drags it along, rolls it up and throws it out to the sides
    q.v = vel * (0.25f + 0.2f * rnd()) + up * (0.6f + 1.1f * rnd()) * std::min(v / 20.f, 1.3f) + side * ((rnd() - 0.5f) * 2.4f);
    q.life = 4.5f + 3.5f * rnd();
    q.thick = thick * (0.7f + 0.6f * rnd());
    q.seed = rnd();
    add(q);
  }
}

void DustPlume::add(const DustPuff& q) {
  if (int(pool_.size()) < kCapacity) pool_.push_back(q);
  else { pool_[next_] = q; next_ = (next_ + 1) % pool_.size(); }  // (full: an old one goes)
}

void DustPlume::smoke(int id, int wheel, V3 at, V3 vel, float slideW, float wetness, float dt) {
  if (id < 0 || id >= kCars || slideW < kSmokeW) return;
  const float much = std::min((slideW - kSmokeW) / 35000.f, 1.f) * std::max(1.f - 3.f * wetness, 0.f);
  if (much <= 0.02f) return;
  float& owed = smokeOwed_[size_t(4 * id + wheel)];
  owed += (14.f + 26.f * much) * dt;
  while (owed >= 1.f) {
    owed -= 1.f;
    DustPuff q;
    q.smoke = true;
    q.start = q.size = 0.35f + 0.2f * rnd();
    q.grow = 3.2f;
    q.p = at + V3{(rnd() - 0.5f) * 0.3f, (rnd() - 0.5f) * 0.3f, 0.2f} - vel * (owed / 40.f);
    q.ground = at.z;
    // (dragged round and after the wheel, then left behind; hot, it rises)
    q.v = vel * (0.2f + 0.2f * rnd()) + V3{(rnd() - 0.5f) * 1.6f, (rnd() - 0.5f) * 1.6f, 0.5f + 0.7f * rnd()};
    q.life = 2.2f + 2.f * rnd();
    q.thick = (0.35f + 0.6f * much) * (0.7f + 0.6f * rnd());
    q.seed = rnd();
    add(q);
  }
}

float DustPlume::steaming(float since) {
  if (since < 0.f || since > kSteams) return 0.f;
  return 34.f * std::exp(-since / 1.2f) + 15.f * std::exp(-since / 40.f);
}

void DustPlume::steam(int id, V3 at, V3 vel, float ground, float since, float dt) {
  if (id < 0 || id >= kCars) return;
  float& owed = steamOwed_[size_t(id)];
  const float rate = steaming(since), v = len(vel);
  owed += rate * dt;
  while (owed >= 1.f) {
    owed -= 1.f;
    DustPuff q;
    q.steam = true;
    q.start = q.size = 0.28f + 0.22f * rnd();
    q.grow = 2.6f;
    q.p = at + V3{(rnd() - 0.5f) * 0.7f, (rnd() - 0.5f) * 0.9f, 0.05f * rnd()} - vel * (owed / std::max(rate, 1.f));
    q.ground = ground;
    // (it rises at once, being hot; a moving car's own wind takes it back over the glass)
    q.v = vel * (0.75f - 0.2f * rnd()) + V3{(rnd() - 0.5f) * 0.7f, (rnd() - 0.5f) * 0.7f, 1.1f + 0.9f * rnd()};
    q.life = 1.8f + 1.8f * rnd();
    q.thick = (0.42f + 0.30f * std::exp(-since / 2.5f)) * std::exp(-since / 70.f) * (0.7f + 0.6f * rnd()) / (1.f + v / 15.f);
    q.seed = rnd();
    add(q);
  }
}

float DustPlume::oiling(float since) {
  if (since < 0.f || since > kOilSmokes) return 0.f;
  const float come = std::clamp((since - 2.f) / 10.f, 0.f, 1.f);
  return 13.f * come * std::exp(-std::max(since - 12.f, 0.f) / 60.f);
}

void DustPlume::oil(int id, V3 at, V3 vel, float ground, float since, float dt) {
  if (id < 0 || id >= kCars) return;
  float& owed = oilOwed_[size_t(id)];
  const float rate = oiling(since), v = len(vel);
  owed += rate * dt;
  while (owed >= 1.f) {
    owed -= 1.f;
    DustPuff q;
    q.oil = true;
    q.start = q.size = 0.30f + 0.20f * rnd();
    q.grow = 1.9f;
    q.p = at + V3{(rnd() - 0.5f) * 0.6f, (rnd() - 0.5f) * 0.8f, 0.05f * rnd()} - vel * (owed / std::max(rate, 1.f));
    q.ground = ground;
    q.v = vel * (0.75f - 0.2f * rnd()) + V3{(rnd() - 0.5f) * 0.5f, (rnd() - 0.5f) * 0.5f, 1.0f + 0.7f * rnd()};
    q.life = 4.f + 3.f * rnd();
    q.rise = 0.9f;
    q.thick = 0.85f * (0.7f + 0.6f * rnd()) / (1.f + v / 15.f);
    q.seed = rnd();
    add(q);
  }
}

void DustPlume::step(float dt) {
  size_t w = 0;
  for (DustPuff q : pool_) {
    q.age += dt;
    if (q.age >= q.life) continue;
    q.v = q.v + (kBreeze + V3{0.f, 0.f, q.rise} - q.v) * std::min(1.5f * dt, 1.f);  // the wake dies away, the breeze takes over
    q.p = q.p + q.v * dt;
    q.size += q.start * q.grow / (1.f + 0.9f * q.age) * dt;
    q.p.z = std::max(q.p.z, q.ground + 0.25f * q.size);
    pool_[w++] = q;
  }
  pool_.resize(w);
  if (next_ >= pool_.size()) next_ = 0;
}

float DustPlume::alpha(const DustPuff& q) {
  // the same dust over a wider puff: thinner
  const float spread = std::pow(q.start / q.size, q.smoke ? 0.6f : q.oil ? 0.6f : q.steam ? 0.9f : 1.2f), t = q.age / q.life;
  const float out = std::min(1.f, (1.f - t) / 0.6f);
  return q.thick * spread * out * out * std::min(1.f, q.age / 0.12f);
}

}  // namespace race
