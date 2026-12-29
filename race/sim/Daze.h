#pragma once
// What a hard blow does to the driver's eyes and ears for some seconds after it (DESIGN §17.8). From the driver's seat only.
//
// Ears: an airbag's bang alone is near 160 to 170 dB, and volunteers' hearing was duller for a while after one. The sound goes dull
// a moment after the blow, comes back over some seconds, and the ringing outlasts it (the owner). Ringing after noise is mostly
// matched above 3 kHz, and faint. In life both last from minutes to days: here seconds, so that the game goes on.
// Eyes: out of focus, and the two not quite together, for a shorter time. How strongly, how long: all priors.
#include "es/Vehicle.h"
#include <algorithm>
#include <cmath>

namespace race {

class Daze {
 public:
  static constexpr float kFrom = 5.5f, kFull = 13.f;  // m/s of blow into something hard
  void reset() { *this = Daze{}; }
  void blow(float speed, bool bag) {
    const float k = std::max(std::clamp((speed - kFrom) / (kFull - kFrom), 0.f, 1.f), bag ? 0.8f : 0.f);
    if (k <= 0.f || k < hard_ * left(t_, 1.f, 3.f)) return;  // (less than what they have not yet got over)
    hard_ = k;
    t_ = 0.f;
  }
  void step(float dt) {
    if (hard_ <= 0.f) return;
    t_ += dt;
    auto to = [&](float& x, float y, float up) { x += (y - x) * (1.f - std::exp(-dt / up)); };  // (a second blow does not step)
    to(sight_, hard_ * left(t_, 0.5f + 0.5f * hard_, 1.1f), 0.04f);
    to(dull_, t_ < 0.12f ? dull_ : hard_ * left(t_, 1.5f * hard_, 1.8f), 0.08f);  // (the crash itself is heard)
    to(ring_, t_ < 0.12f ? ring_ : hard_ * left(t_, 2.f + 3.f * hard_, 2.6f), 0.25f);
    if (t_ > 40.f) reset();
  }
  float sight() const { return sight_; }  // 0 clear .. 1
  es::Hearing hearing() const { return {dull_, ring_}; }

 private:
  static float left(float t, float hold, float tau) { return t < hold ? 1.f : std::exp((hold - t) / tau); }
  float hard_ = 0, t_ = 0, sight_ = 0, dull_ = 0, ring_ = 0;
};

}  // namespace race
