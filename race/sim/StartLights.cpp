#include "StartLights.h"
#include <algorithm>

namespace race {

void StartLights::begin(uint32_t seed) {
  *this = {};
  phase_ = StartPhase::Lights;
  seed = seed * 1664525u + 1013904223u;
  seed ^= seed >> 13;
  outAt_ = 5.2f + 2.8f * float(seed % 10000u) / 10000.f;
}

bool StartLights::update(float dt, float throttle, float speed) {
  switch (phase_) {
    case StartPhase::Lights:
      t_ += dt;
      lights_ = std::min(5, int(t_));
      if (t_ < outAt_) return false;
      phase_ = StartPhase::Go;
      lights_ = 0;
      t_ = 0;
      reaction_ = throttle > 0.5f ? 0.f : -1.f;
      return true;
    case StartPhase::Go:
      t_ += dt;
      if (reaction_ < 0.f && throttle > 0.5f) reaction_ = t_;
      if (zeroToSixty_ < 0.f && speed >= 26.82f) zeroToSixty_ = t_;
      if (zeroToSixty_ >= 0.f || t_ > 30.f) phase_ = StartPhase::Done;
      return false;
    case StartPhase::Done:
      t_ += dt;  // (what the display goes by: its notice of the start stayed up for good)
      return false;
    default:
      return false;
  }
}

}  // namespace race
