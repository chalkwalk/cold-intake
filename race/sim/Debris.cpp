#include "Debris.h"
#include <algorithm>
#include <cmath>

namespace race {

float Debris::rnd() {
  rng_ = rng_ * 1664525u + 1013904223u;
  return float(rng_ >> 8) / float(1u << 24);
}

void Debris::spawn(DebrisKind k, V3 p, V3 v, float life, float size) {
  DebrisParticle q{p, v, 0.f, life, size, rnd(), 0.f, k, false};
  q.turn = 6.2831853f * q.seed;
  if (int(pool_.size()) < kCapacity) { pool_.push_back(q); return; }
  pool_[size_t(next_)] = q;  // full: the oldest goes
  next_ = (next_ + 1) % kCapacity;
}

void Debris::emit(SurfaceType surface, V3 p, V3 fwd, V3 vel, float slipSpeed, float loadShare, float dt, float wetness) {
  const bool grass = surface == SurfaceType::Grass, gravel = surface == SurfaceType::Gravel || surface == SurfaceType::Dirt || surface == SurfaceType::Sand || surface == SurfaceType::Mud, snow = surface == SurfaceType::Snow || surface == SurfaceType::DeepSnow;
  if (!(grass || gravel || snow) || loadShare <= 0.f) return;
  const float roll = len(vel);
  // particles a second: a few per metre rolled, many more per m/s of slip (prior)
  const float rate = (grass ? 5.f * roll + 90.f * slipSpeed : snow ? 6.f * roll + 45.f * slipSpeed : 4.f * roll + 30.f * slipSpeed) * std::min(loadShare, 1.5f);
  float& owed = carry_[grass ? 0 : 1];
  owed += rate * dt;
  const V3 up{0, 0, 1};
  const V3 side = cross(up, fwd);
  while (owed >= 1.f) {
    owed -= 1.f;
    // flung back off the trailing edge: the car's velocity, less a share of
    // it, plus the tread's slip backwards and a throw upward
    const float kick = (0.3f + 0.7f * rnd()) * (0.6f * slipSpeed + 0.15f * roll);
    const V3 v = vel * (0.55f + 0.3f * rnd()) - fwd * kick + up * (0.6f + 0.8f * rnd()) * (0.5f + 0.5f * kick) +
                 side * (rnd() - 0.5f) * (0.6f + 0.3f * kick);
    const V3 at = p + side * ((rnd() - 0.5f) * 0.2f) + up * 0.03f;
    DebrisKind k;
    float size, life;
    if (grass) {
      const float r = rnd();
      // (a sliding tyre tears the turf out in clumps; the dust of dry ground is DustPlume's)
      k = r < 0.62f ? DebrisKind::Grass : r < 0.93f || slipSpeed < 2.f ? DebrisKind::Soil : DebrisKind::Turf;
      size = k == DebrisKind::Grass ? 0.03f + 0.04f * rnd() : k == DebrisKind::Soil ? 0.004f + 0.028f * rnd() * rnd() * rnd() : 0.05f + 0.06f * rnd();
      life = 1.2f + 1.5f * rnd();
    } else if (snow) {
      // most of what a tyre throws up of snow is fine: a low cloud behind each wheel, with crumbs and a few lumps in it (the shares: priors)
      if (rnd() < 0.42f) {
        spawn(DebrisKind::Powder, at + up * 0.06f, vel * (0.45f + 0.35f * rnd()) - fwd * kick * 0.7f + up * (0.5f + 1.3f * rnd()) * (0.6f + 0.12f * kick) + side * (rnd() - 0.5f) * (1.2f + 0.3f * kick),
              0.6f + 0.9f * rnd(), 0.14f + 0.24f * rnd());
        continue;
      }
      k = DebrisKind::Snow;
      size = 0.004f + 0.045f * rnd() * rnd() * rnd() * (surface == SurfaceType::DeepSnow ? 2.f : 1.f);
      life = 0.8f + rnd();
    } else if (surface == SurfaceType::Mud) {  // (wet clods, and no dust)
      k = DebrisKind::Mud;
      size = 0.012f + 0.045f * rnd() * rnd();
      life = 1.2f + 1.3f * rnd();
    } else {
      // a dry gravel road's fines rise in the car's wake and hang for seconds
      // (they settle over minutes: AP-42 13.2.2 counts them as airborne
      // dust); a wet one raises none. The puffs' count, size and spread are
      // priors, set against race photographs
      // (under way the dust is DustPlume's, which goes by speed; these puffs are a spinning wheel's, and drawn over that plume they were
      // two grey bands along the wheels' tracks)
      k = rnd() < 0.24f * (1.f - std::min(wetness * 3.f, 1.f)) * std::clamp((8.f - roll) / 5.f, 0.f, 1.f) ? DebrisKind::Dust
          : rnd() < 0.7f * std::min(wetness, 1.f) ? DebrisKind::Soil : DebrisKind::Stone;  // (wet, it clods)
      size = k == DebrisKind::Dust ? 0.26f + 0.28f * rnd() : 0.012f + 0.02f * rnd();
      life = k == DebrisKind::Dust ? 2.8f + 2.4f * rnd() : 1.5f + 1.5f * rnd();
    }
    // the wake lifts dust to the roof (the photos: the cloud stands car-high)
    if (k == DebrisKind::Dust && !grass) { spawn(k, at, v + up * (0.65f + 0.6f * rnd()), life, size); continue; }
    spawn(k, at, v, life, size);
  }
}

void Debris::spray(V3 p, V3 fwd, V3 vel, float wetness, float dt) {
  const float v = len(vel);
  if (wetness <= 0.f || v < 4.f) return;
  // puffs a second, ~2.5 per metre rolled in standing water, more as the
  // speed rises (prior)
  carry_[2] += wetness * 2.5f * v * std::min(v / 25.f, 2.f) * dt;
  const V3 up{0, 0, 1};
  const V3 side = cross(up, fwd);
  while (carry_[2] >= 1.f) {
    carry_[2] -= 1.f;
    // off the back of the tyre, up and to the sides: most of the car's speed
    // stays with the mist (the air it drags along), and drag sheds it
    const V3 u = vel * (0.4f + 0.4f * rnd()) + up * (0.8f + 1.5f * rnd()) + side * (rnd() - 0.5f) * 2.5f - fwd * (1.f + 2.f * rnd());
    const V3 at = p - fwd * 0.35f + side * ((rnd() - 0.5f) * 0.25f) + up * (0.15f + 0.2f * rnd());
    spawn(DebrisKind::Spray, at, u, 0.5f + 0.6f * rnd(), 0.12f + 0.15f * rnd());
  }
}

void Debris::part(V3 p, V3 out, V3 vel, float depth, float dt) {
  const float v = std::hypot(vel.x, vel.y);
  if (depth <= 0.05f || v < 1.2f) return;
  // a sheet leaves the surface at about the speed it is struck with, 30 to 60 degrees up, and breaks: puffs a metre gone through, more the
  // deeper (priors)
  carry_[3] += 80.f * std::min(depth / 0.4f, 1.5f) * (v - 1.2f) * dt;
  const V3 fwd = norm(V3{vel.x, vel.y, 0.f}), up{0, 0, 1};
  while (carry_[3] >= 1.f) {
    carry_[3] -= 1.f;
    const float a = 0.52f + 0.52f * rnd(), u = std::min(v, 9.f) * (0.5f + 0.5f * rnd());
    spawn(DebrisKind::Water, p + fwd * (0.5f * rnd() - 0.1f) + out * (0.15f * rnd()), out * (u * std::cos(a)) + fwd * (v * (0.2f + 0.5f * rnd())) + up * (u * std::sin(a)),
          0.12f + 2.f * u * std::sin(a) / 9.81f, 0.10f + 0.16f * rnd());  // (until it falls back)
  }
}

void Debris::step(float dt, const std::function<float(float, float)>& groundZ, const CarHull* car, const std::function<bool(const DebrisParticle&)>& keep) {
  constexpr float g = 9.81f;
  size_t w = 0;
  for (size_t i = 0; i < pool_.size(); ++i) {
    DebrisParticle q = pool_[i];
    q.age += dt;
    if (q.age >= q.life) continue;  // gone
    if (!q.resting) {
      // drag as a share of speed per second: light clippings and dust slow
      // fast, stones carry (prior)
      const float drag = q.kind == DebrisKind::Spray || q.kind == DebrisKind::Powder ? 3.0f : q.kind == DebrisKind::Dust ? 2.5f : q.kind == DebrisKind::Grass ? 1.8f : q.kind == DebrisKind::Soil || q.kind == DebrisKind::Turf || q.kind == DebrisKind::Water ? 0.6f : 0.2f;
      q.v = q.v * std::max(0.f, 1.f - drag * dt);
      if (q.kind == DebrisKind::Spray) {
        q.v.z -= 1.5f * dt;  // a fine mist settles slowly
        q.size *= 1.f + 2.2f * dt;
      } else if (q.kind == DebrisKind::Powder) {
        q.v.z -= 1.2f * dt;
        q.size += (1.6f / (1.f + 1.5f * q.age)) * dt;
      } else if (q.kind == DebrisKind::Dust) {
        q.v.z += (0.28f - 0.12f * q.age) * dt;  // dust lifts in the wake then settles softly
        q.size += (0.85f / (1.f + 0.6f * q.age)) * dt;  // expands quickly early, then drifts
      } else {
        q.v.z -= g * dt;
        if (q.kind == DebrisKind::Water) q.size *= 1.f + 1.6f * dt;  // (it spreads as it breaks)
      }
      q.p = q.p + q.v * dt;
      q.turn += (q.seed - 0.5f) * 40.f * dt;  // (up to three turns a second: a prior)
      if (car) {
        V3 b = car->rot.transpose().mul(q.p - car->pos);
        const float in[6] = {b.x - car->lo.x, car->hi.x - b.x, b.y - car->lo.y, car->hi.y - b.y, b.z - car->lo.z, car->hi.z - b.z};
        const int near = int(std::min_element(in, in + 6) - in);
        if (in[near] > 0.f) {
          float* const at[3] = {&b.x, &b.y, &b.z};
          *at[near / 2] = near % 2 ? (near == 1 ? car->hi.x : near == 3 ? car->hi.y : car->hi.z) : (near == 0 ? car->lo.x : near == 2 ? car->lo.y : car->lo.z);
          q.p = car->pos + car->rot.mul(b);
          if (near == 4) q.v.z = std::min(q.v.z, 0.f);  // (the floor stops its rise)
        }
      }
      const float z = groundZ(q.p.x, q.p.y) + 0.5f * q.size;
      if (q.p.z < z) {
        q.p.z = z;
        if (q.kind == DebrisKind::Stone && q.v.z < -1.5f) {
          q.v = V3{q.v.x * 0.5f, q.v.y * 0.5f, -q.v.z * 0.3f};  // a bounce
        } else {
          q.v = {0, 0, 0};
          if (q.kind == DebrisKind::Water) continue;
          q.resting = q.kind != DebrisKind::Dust && q.kind != DebrisKind::Spray && q.kind != DebrisKind::Powder;
          if (q.resting && keep && keep(q)) continue;
        }
      }
    }
    pool_[w++] = q;
  }
  pool_.resize(w);
  if (next_ >= int(pool_.size())) next_ = 0;
}

float Debris::alpha(const DebrisParticle& q) {
  const float t = q.age / q.life;
  const float fade = t < 0.7f ? 1.f : std::max(0.f, (1.f - t) / 0.3f);
  if (q.kind == DebrisKind::Water) return 0.42f * fade * std::min(1.f, q.age / 0.05f);
  if (q.kind == DebrisKind::Powder) return 0.5f * (1.f - t) * (1.f - t) * std::min(1.f, q.age / 0.03f);
  if (q.kind == DebrisKind::Spray) return 0.10f * fade * std::min(1.f, q.age / 0.1f);
  // (dust thins as it spreads into a soft translucent plume)
  return q.kind == DebrisKind::Dust ? 0.38f * fade * std::min(1.f, q.age / 0.18f) / (1.f + 0.55f * q.age) : fade;
}

}  // namespace race
