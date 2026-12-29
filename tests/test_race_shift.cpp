// What the engine is heard to do while the box changes gear (RaceCar::heardThrottle, shiftCut).
#include "CarStyle.h"
#include "vehicle/RaceCar.h"
#include "Track.h"
#include "es/PresetIO.h"
#include <algorithm>
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

using namespace race;

namespace {
struct Heard { float least = 1.f, most = 0.f; bool cut = false; };
// one change from gear `from` to `to` with the pedal at `throttle`
Heard change(const char* preset, int from, int to, float throttle, float speed) {
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + preset + ".json").rdbuf();
  std::string err;
  const auto cfg = es::parseConfig(ss.str(), &err);
  REQUIRE(cfg);
  const Track t = Track::flat();
  RaceCar car(raceSpecFor(preset), cfg->engine, cfg->car, t, cfg->turbo);
  car.reset({0, 0, 0}, 0);
  car.setVelocity({speed, 0, 0});
  RaceInput in;
  in.gear = from; in.throttle = throttle;
  for (int i = 0; i < 1000; ++i) car.step(in, 1e-3f);
  in.gear = to;
  Heard h;
  for (int i = 0; i < 200; ++i) {
    car.step(in, 1e-3f);
    h.least = std::min(h.least, car.heardThrottle()); h.most = std::max(h.most, car.heardThrottle()); h.cut = h.cut || car.shiftCut();
  }
  for (int i = 0; i < 100; ++i) car.step(in, 1e-3f);
  CHECK(car.heardThrottle() == doctest::Approx(throttle));  // (the pedal's again)
  CHECK_FALSE(car.shiftCut());
  return h;
}
}  // namespace

TEST_CASE("a_change_is_heard_as_a_lift_a_cut_or_a_blip") {
  const Heard road = change("i4_na", 2, 3, 1.f, 22.f), race = change("flat4_turbo_unequal", 2, 3, 1.f, 22.f), down = change("i4_na", 3, 2, 0.f, 16.f);
  CHECK(road.least < 0.05f);  // the driver's foot comes off
  CHECK_FALSE(road.cut);
  CHECK(race.least > 0.95f);  // held open, and the engine cut
  CHECK(race.cut);
  CHECK(down.most > 0.5f);    // a blip with the foot off
}

TEST_CASE("anti_lag_comes_with_the_rally_cars_stage_setup") {
  CHECK(withSetup(raceSpecFor("flat4_turbo_unequal"), Setup::Rally, Cover::Gravel).antiLag);
  CHECK_FALSE(raceSpecFor("flat4_turbo_unequal").antiLag);
  CHECK_FALSE(withSetup(raceSpecFor("i4_na"), Setup::Rally, Cover::Gravel).antiLag);
}

TEST_CASE("traction_control_leaves_out_cycles_only_while_a_wheel_spins") {
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/v8_crossplane.json").rdbuf();
  const auto cfg = es::parseConfig(ss.str(), nullptr);
  REQUIRE(cfg);
  const Track t = Track::flat(), grass = Track::flat(SurfaceType::Grass);
  auto most = [&](const Track& on, bool control, float throttle) {
    RaceCar car(raceSpecFor("v8_crossplane"), cfg->engine, cfg->car, on, cfg->turbo);
    car.reset({0, 0, 0}, 0);
    car.setVelocity({14.f, 0, 0});
    RaceInput in;
    in.gear = 2; in.tractionControl = control;
    for (int i = 0; i < 300; ++i) car.step(in, 1e-3f);
    in.throttle = throttle;
    float m = 0.f;
    for (int i = 0; i < 1500; ++i) { car.step(in, 1e-3f); m = std::max(m, car.torqueLeftOut()); }
    return m;
  };
  CHECK(most(grass, true, 1.f) > 0.2f);
  CHECK(most(grass, false, 1.f) == 0.f);
  CHECK(most(t, true, 0.15f) < 0.02f);
}
