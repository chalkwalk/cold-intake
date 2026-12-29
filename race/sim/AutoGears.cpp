#include "AutoGears.h"
#include <algorithm>

namespace race {

float AutoGears::yellowFrom(const RaceCar& c) { return std::min(c.peakPowerRpm(), c.redlineRpm() - 200.f); }

int AutoGears::step(const RaceCar& car, int gear, float dt) {
  wait_ = std::max(wait_ - dt, 0.f);
  sinceUp_ += dt;
  if (wait_ > 0.f || gear != car.gear() || car.electric()) return gear;
  // (by the road's speed: a spinning wheel is no reason to change up)
  const float perRatio = std::max(car.speedMs(), 0.f) / car.spec().tyre.radius * 9.5493f, up = car.gearRatio(gear + 1);
  if (up > 0.f && perRatio * car.gearRatio(gear) > upAt(car)) {
    wait_ = kBetween;
    sinceUp_ = 0.f;
    return gear + 1;
  }
  // (nor while a driven wheel is dragging: the engine's own braking on top would lock it, Driver.cpp)
  const bool dragging = std::min(car.wheel(2).f.slipRatio, car.wheel(3).f.slipRatio) < -0.08f;
  if (gear > 1 && !dragging && sinceUp_ >= kAfterUp && perRatio * car.gearRatio(gear - 1) < downTo(car)) {
    wait_ = kBetween;
    return gear - 1;
  }
  return gear;
}

}  // namespace race
