#include <doctest/doctest.h>
#include "CarStyle.h"
#include "vehicle/RaceCar.h"
#include "es/PresetIO.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

using namespace race;

namespace {
constexpr float DT = 1e-3f;
const char* const kEngines[] = {"flat4_turbo_unequal", "i4_na", "i6", "i6_pushrod", "single", "v12", "v6_60", "v8_crossplane", "v8_crossplane_tube_headers", "v8_flatplane", "vtwin"};

struct Rig {
  Track track = Track::flat(SurfaceType::Tarmac);
  es::CarConfig cfg;
  std::unique_ptr<RaceCar> car;
  float minRpm = 1e9f, slope = 0.f;  // (rising ahead)
  RaceInput in;
  explicit Rig(const std::string& name) {
    std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/" + name + ".json");
    std::stringstream text; text << f.rdbuf();
    cfg = *es::parseConfig(text.str(), nullptr);
    car = std::make_unique<RaceCar>(raceSpecFor(name), cfg.engine, cfg.car, track, cfg.turbo);
    car->reset({0, 0, 0}, 0);
    in.gear = 0;
    run(1.f);
    in.gear = 1;
  }
  void run(float seconds) {
    const float W = car->spec().mass * 9.81f, th = std::atan(slope);
    for (int i = 0; i < int(seconds / DT); ++i) {
      if (slope != 0.f) car->addExternalForce({-W * std::sin(th), 0, W * (1.f - std::cos(th))}, car->pos());
      car->step(in, DT);
      minRpm = std::min(minRpm, car->engineRpm());
    }
  }
  float idle() const { return cfg.engine.idleRpm; }
  // where first gear turns the wheels as fast as the idling engine
  float idleMs(int gear) const { return idle() / 9.5493f / std::fabs(car->gearRatio(gear)) * car->spec().tyre.radius; }
};
}  // namespace

TEST_CASE("a_car_in_gear_creeps_at_its_idle_and_the_brake_holds_it") {
  for (const char* name : kEngines) {
    CAPTURE(name);
    Rig r(name);
    r.run(2.f);
    const float early = r.car->speedMs();
    r.run(12.f);
    const float v = r.car->speedMs();
    MESSAGE(std::string(name) << ": " << early << " m/s after 2 s, " << v << " after 14 (idle in 1st " << r.idleMs(1) << "), lowest " << r.minRpm << " rpm of " << r.idle());
    CHECK(early > 0.15f);
    CHECK(early < 1.5f);
    CHECK(v == doctest::Approx(r.idleMs(1)).epsilon(0.12));
    CHECK(r.minRpm > 0.75f * r.idle());
    // the brake stops it, and holds it, and the engine idles on
    r.in.brake = 0.4f;
    r.run(2.f);
    const float x = r.car->pos().x;
    r.minRpm = 1e9f;
    r.run(3.f);
    CHECK(std::fabs(r.car->pos().x - x) < 0.01f);
    CHECK(r.minRpm > 0.75f * r.idle());
    // and reverse, taken on the brake, creeps the other way
    r.in.gear = -1;
    r.run(0.5f);
    r.in.brake = 0.f;
    r.run(12.f);
    CHECK(r.car->gear() == -1);
    CHECK(-r.car->speedMs() == doctest::Approx(r.idleMs(-1)).epsilon(0.12));
  }
}

TEST_CASE("neutral_the_handbrake_a_steep_hill_and_a_dead_engine_do_not_creep") {
  for (const char* name : {"i4_na", "v8_crossplane"}) {
    CAPTURE(name);
    { Rig r(name); r.in.gear = 0; r.run(4.f); CHECK(std::fabs(r.car->pos().x) < 0.02f); }
    { Rig r(name); r.in.handbrake = 1.f; r.run(4.f); CHECK(std::fabs(r.car->pos().x) < 0.05f); }
    { Rig r(name); r.slope = 0.02f; r.run(6.f); CHECK(r.car->speedMs() > 0.3f); }
    { Rig r(name); r.slope = 0.15f; r.run(4.f); CHECK(r.car->speedMs() < -0.5f); CHECK(r.minRpm > 0.7f * r.idle()); }
  }
}

TEST_CASE("low_range_creeps_slower") {
  Rig r("i6_pushrod");
  REQUIRE(r.car->spec().lowRange > 1.f);
  r.in.low = true;
  r.run(8.f);
  CHECK(r.car->speedMs() == doctest::Approx(r.idleMs(1)).epsilon(0.15));
  CHECK(r.car->speedMs() < 0.8f);
}

TEST_CASE("a_single_seater_stands_and_an_electric_car_creeps_but_for_one_pedal") {
  { Rig r("formula_v10"); r.run(4.f); CHECK(std::fabs(r.car->pos().x) < 0.02f); }
  for (int gear : {1, -1}) {
    Rig r("ev_dual_motor");
    r.in.gear = gear;
    r.run(12.f);
    const float v = r.car->speedMs() * float(gear);
    MESSAGE("electric, gear " << gear << ": " << v << " m/s");
    CHECK(v > 1.f);
    CHECK(v < 2.2f);
    r.in.brake = 0.4f;
    r.run(2.f);
    CHECK(std::fabs(r.car->speedMs()) < 0.02f);
  }
  {  // at speed, just off the brake, lifting off slows it as much as it does a second later
    Rig r("ev_dual_motor");
    r.car->setVelocity({20.f, 0, 0});
    r.in.brake = 0.3f; r.run(0.3f); r.in.brake = 0.f; r.run(0.15f);
    const float a = r.car->speedMs(); r.run(0.2f);
    const float b = r.car->speedMs(); r.run(1.f);
    const float c = r.car->speedMs(); r.run(0.2f);
    CHECK(a - b == doctest::Approx(c - r.car->speedMs()).epsilon(0.1));
  }
  Rig r("ev_dual_motor");
  r.in.regen = kOnePedal;
  r.run(4.f);
  CHECK(std::fabs(r.car->pos().x) < 0.02f);
}
