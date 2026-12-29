#include <doctest/doctest.h>
#include "CarStyle.h"
#include "vehicle/RaceCar.h"
#include "es/PresetIO.h"
#include <cmath>
#include <fstream>
#include <sstream>

using namespace race;

// The open-wheel car with its own engine (presets/formula_v10.json): published
// figures for the class in the 3.0 L V10 years are 0-100 km/h in ~2.5-3 s
// (traction-limited), 0-200 km/h in ~5 s, ~330-350 km/h in low-downforce trim,
// and 3.5-4.5 g of cornering grip in fast corners.
namespace {
es::CarConfig formulaConfig() {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/formula_v10.json");
  std::stringstream s; s << f.rdbuf();
  auto c = es::parseConfig(s.str(), nullptr);
  REQUIRE(c);
  return *c;
}
}  // namespace

TEST_CASE("formula_car_accelerates_like_one") {
  const es::CarConfig cfg = formulaConfig();
  const Track t = Track::flat();
  RaceCar car(raceSpecFor("formula_v10"), cfg.engine, cfg.car, t);
  car.reset({0, 0, 0}, 0);
  RaceInput in; in.gear = 1; in.throttle = 1; in.tractionControl = true;
  const float dt = 1e-3f;
  float t100 = -1, t200 = -1, vmax = 0;
  for (int i = 0; i < 40000; ++i) {
    if (car.clutchLocked() && car.engineRpm() > 0.97f * cfg.engine.redlineRpm && in.gear < int(cfg.car.gearRatios.size())) ++in.gear;
    car.step(in, dt);
    const float kmh = car.speedMs() * 3.6f;
    if (t100 < 0 && kmh > 100) t100 = i * dt;
    if (t200 < 0 && kmh > 200) t200 = i * dt;
    vmax = std::fmax(vmax, kmh);
  }
  MESSAGE("0-100 " << t100 << " s, 0-200 " << t200 << " s, top " << vmax << " km/h in gear " << in.gear);
  CHECK(t100 > 2.0f);
  CHECK(t100 < 3.8f);
  CHECK(t200 < 6.5f);
  CHECK(vmax > 300.f);
  CHECK(vmax < 370.f);
}

TEST_CASE("formula_car_grips_harder_the_faster_it_goes") {
  const es::CarConfig cfg = formulaConfig();
  const Track t = Track::flat();
  const RaceCarSpec spec = raceSpecFor("formula_v10");
  // on a fixed circle, the speed creeps up until the car runs wide: the most
  // lateral g it reaches while still holding the circle (within 10%)
  auto limitG = [&](float R, float v0, float v1, int gear) {
    RaceCar car(spec, cfg.engine, cfg.car, t);
    car.reset({0, 0, 0}, 0);
    car.setVelocity({v0, 0, 0});
    RaceInput in; in.gear = gear;  // as the game drives it: traction control on
    float best = 0;
    const float T = 20.f;
    for (int i = 0; i < int(T / 1e-3f); ++i) {
      const float v = v0 + (v1 - v0) * i * 1e-3f / T;
      const float sp = car.speedMs();
      in.throttle = std::fmin(std::fmax((v - sp) * 0.4f, 0.f), 1.f);
      in.brake = std::fmin(std::fmax((sp - v - 1.f) * 0.3f, 0.f), 1.f);
      const float yawRate = car.angVel().z;
      const float ff = std::atan(spec.wheelbase / R) / (spec.maxSteerDeg * float(M_PI) / 180.f);
      in.steer = std::fmin(std::fmax(ff + 1.5f * (sp / R - yawRate), -1.f), 1.f);
      car.step(in, 1e-3f);
      if (i > 2000 && std::fabs(sp / std::fmax(yawRate, 1e-3f) - R) < 0.1f * R)
        best = std::fmax(best, sp * yawRate / 9.81f);
    }
    return best;
  };
  const float gSlow = limitG(25.f, 10.f, 30.f, 2), gFast = limitG(80.f, 30.f, 75.f, 5);
  MESSAGE("limit on a 25 m circle " << gSlow << " g, on an 80 m circle " << gFast << " g");
  CHECK(gSlow > 1.5f);
  CHECK(gFast > gSlow + 0.8f);
  CHECK(gFast < 4.5f);
}

TEST_CASE("formula_car_brakes_without_abs") {
  // No ABS (banned in the class since 1994). From 250 km/h with the pedal
  // hard down: carbon brakes pull ~4-5 g at speed, where the downforce lets
  // the tyres take it (published decelerations for the class), and the
  // fronts lock only as the downforce fades at low speed.
  const es::CarConfig cfg = formulaConfig();
  const Track t = Track::flat();
  RaceCar car(raceSpecFor("formula_v10"), cfg.engine, cfg.car, t);
  REQUIRE_FALSE(car.spec().absFitted);
  car.reset({0, 0, 0}, 0);
  car.setVelocity({250.f / 3.6f, 0, 0});
  RaceInput in; in.gear = 0; in.brake = 1;
  const float dt = 1e-3f;
  float dist = 0, peakG = 0, lockedFrom = -1;
  for (int i = 0; i < 20000 && car.speedMs() > 0.5f; ++i) {
    const float v0 = car.speedMs();
    car.step(in, dt);
    dist += car.speedMs() * dt;
    if (i > 200) peakG = std::fmax(peakG, (v0 - car.speedMs()) / dt / 9.81f);
    const bool locked = std::fabs(car.wheel(0).omega) * 0.33f < 0.5f * car.speedMs();
    if (lockedFrom < 0 && locked) lockedFrom = car.speedMs() * 3.6f;
  }
  MESSAGE("250-0 km/h in " << dist << " m, peak " << peakG << " g, fronts locked from " << lockedFrom << " km/h");
  CHECK(peakG > 3.5f);
  CHECK(dist < 130.f);
}
