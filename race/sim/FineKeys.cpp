#include "FineKeys.h"
#include <algorithm>
#include <cmath>

namespace race {

namespace {
float meanOf(const bool held[4], const float level[4], bool& any) {
  float sum = 0;
  int n = 0;
  for (int i = 0; i < 4; ++i)
    if (held[i]) { sum += level[i]; ++n; }
  any = n > 0;
  return n ? sum / float(n) : 0.f;
}
float approach(float x, float target, float up, float down, float dt) {
  return target > x ? std::min(target, x + up * dt) : std::max(target, x - down * dt);
}
}  // namespace

FineTargets fineTargets(const FineKeyState& k) {
  FineTargets t;
  t.throttle = meanOf(k.throttle, kFinePedal, t.throttleHeld);
  t.brake = meanOf(k.brake, kFinePedal, t.brakeHeld);
  t.steer = meanOf(k.steer, kFineSteer, t.steerHeld);
  return t;
}

void FineControls::step(const FineTargets& t, float dt) {
  throttle = approach(throttle, t.throttle, 1.f / 0.15f, 1.f / 0.3f, dt);
  brake = approach(brake, t.brake, 1.f / 0.25f, 1.f / 0.1f, dt);
  // held keys go out gently and come back (or across) quickly; let go, it drifts back
  const bool back = std::fabs(t.steer) < std::fabs(steer) || t.steer * steer < 0.f;
  const float rate = !t.steerHeld ? 1.f / 0.6f : back ? 1.f / 0.25f : 1.f / 0.4f;
  steer = approach(steer, t.steer, rate, rate, dt);
}

}  // namespace race
