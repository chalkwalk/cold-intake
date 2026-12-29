#pragma once
// A computer-driven car's turbo, for its blow-off valve to be heard (es::OtherCar::vent). The full engine model's shaft (es/TurboModel), given the
// car's speed, manifold pressure and throttle; it does not drive the car, whose boost is BoostLag's.
#include "vehicle/RaceCar.h"
#include "es/ExhaustHeat.h"
#include "es/TurboModel.h"
#include <memory>

namespace race {

class HeardTurbo {
 public:
  void fit(const es::TurboSpec& t, const es::EngineSpec& e) {
    vd_ = es::displacement(e);
    if (t.fitted && t.blowOffValve) model_ = std::make_unique<es::TurboModel>(t, e, 1000.f * kSub);
    else model_.reset();
  }
  void step(const RaceCar& c, float dt) {
    if (!model_) return;
    const es::EngineCoreOut& e = c.engine();
    const float pm = std::max(e.manifoldPa, 0.25f * 101325.f), rpm = c.engineRpm();
    const float kgs = c.damage().power() > 0.f ? 0.85f * pm / (287.f * 320.f) * vd_ * rpm / 120.f : 0.f;  // (as es::Vehicle's)
    owed_ = std::min(owed_ + dt * 1000.f * kSub, 100.f);
    for (; owed_ >= 1.f; owed_ -= 1.f)
      model_->step(kgs, e.load, rpm, c.heardThrottle() < 0.1f && !e.antiLag, e.fuelCut || (e.sparkCut && e.cutShare >= 1.f), e.antiLag ? es::kAntiLagK : 0.f);
  }
  es::Vent vent() const { return model_ ? es::Vent{model_->state().bovKgS, model_->state().chargePa} : es::Vent{}; }
  const es::TurboState* state() const { return model_ ? &model_->state() : nullptr; }

 private:
  static constexpr float kSub = 4.f;  // steps a millisecond: the air column in its inlet swings some 30 times a second
  std::unique_ptr<es::TurboModel> model_;
  float vd_ = 0, owed_ = 0;
};

}  // namespace race
