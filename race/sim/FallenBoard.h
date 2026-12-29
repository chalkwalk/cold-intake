#pragma once
#include "Track.h"
#include <algorithm>
#include <cmath>

namespace race {

// A braking board a car has broken off its post: thrown on ahead, turning over, then flat on the
// ground until the track is reset. Nothing touches it again.
struct FallenBoard {
  int index = -1;       // Track::obstacles, and the renderer's boards
  V3 along;             // level, unit: the way the car was going
  float speed = 0;      // m/s it left with
  float drop = 0;       // the ground where it lands, over the ground it stood on
  float age = 0;        // s

  // (priors: it leaves with half the car's speed and 2.5 m/s upward, no more than 14 m/s; the slide after is short)
  static constexpr float kUp = 2.5f, kShare = 0.5f, kMost = 14.f, kSlide = 0.4f, kRest = 0.07f;
  float leaves() const { return std::min(kShare * speed, kMost); }
  float flight() const { return (kUp + std::sqrt(std::max(kUp * kUp - 2.f * 9.81f * drop, 0.01f))) / 9.81f; }
  float reach() const { return leaves() * (flight() + 0.5f * kSlide); }
  bool still() const { return age >= flight() + kSlide; }

  // to be heard: the sheet (its height, width, thickness, m), how fast its top edge comes down, and how fast it slides now
  static constexpr float kHigh = 1.6f, kWide = 1.2f, kThick = 0.004f;
  float slaps() const { return std::sqrt(std::max(kUp * kUp - 2.f * 9.81f * drop, 0.01f)) + 1.5707963f / flight() * 0.5f * kHigh; }
  float slides() const { return age < flight() || still() ? 0.f : leaves() * (1.f - (age - flight()) / kSlide); }

  // struck by a car going at v
  static FallenBoard struck(const Track& t, int index, V3 v) {
    const Obstacle& o = t.obstacles()[size_t(index)];
    FallenBoard b;
    b.index = index;
    b.speed = std::hypot(v.x, v.y);
    b.along = b.speed > 0.1f ? V3{v.x / b.speed, v.y / b.speed, 0.f} : V3{1, 0, 0};
    const V3 to = V3{o.x, o.y, 0.f} + b.along * b.reach();
    b.drop = t.query(to.x, to.y).height - t.query(o.x, o.y).height;
    return b;
  }

  // where a point of the standing board has got to: p from its foot, face the way its face looks (level, unit)
  V3 move(V3 p, V3 face, bool turnOnly = false) const {
    const float T = flight(), u = std::clamp(age / T, 0.f, 1.f), s = std::clamp((age - T) / kSlide, 0.f, 1.f);
    // over by a quarter turn about its own width, so that it ends on its face or its back
    const float way = dot(face, along) >= 0.f ? 1.f : -1.f, a = 1.5707963f * u;
    const V3 f = face * way;
    const float x = dot(p, f), c = std::cos(a), n = std::sin(a);
    const V3 across = p - f * x - V3{0, 0, p.z};
    const V3 turned = across + f * (c * x + n * p.z) + V3{0, 0, c * p.z - n * x};
    if (turnOnly) return turned;
    const float t = u * T, on = leaves() * (t + kSlide * (s - 0.5f * s * s));
    return turned + along * on + V3{0, 0, u < 1.f ? kUp * t - 4.905f * t * t + kRest * u : drop + kRest};
  }
};

}  // namespace race
