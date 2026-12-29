// The hot hatch's gears use the power it has (DESIGN 16.13).
#include "CarStyle.h"
#include "vehicle/RaceCar.h"
#include <doctest/doctest.h>
#include "es/PresetIO.h"
#include <fstream>
#include <sstream>

using namespace race;

TEST_CASE("the_hatch_revs_out_every_gear_but_top_and_pulls_in_fourth") {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/i4_na.json");
  std::stringstream text; text << f.rdbuf();
  const auto cfg = es::parseConfig(text.str(), nullptr);
  REQUIRE(cfg);
  const Track t = Track::flat(SurfaceType::Tarmac);
  constexpr float kMph = 2.23694f;
  RaceCar car(raceSpecFor("i4_na"), cfg->engine, cfg->car, t, cfg->turbo);
  car.setManifoldVolume(cfg->intake.plenumVolume);
  auto limiterMph = [&](int g) { return cfg->engine.redlineRpm / 9.5493f / car.gearRatio(g) * car.spec().tyre.radius * kMph; };
  const float top = car.topSpeedMs() * kMph;
  CHECK(limiterMph(2) > 60.f);         // 60 mph on one change
  CHECK(limiterMph(4) < 0.9f * top);   // 4th is not a second top gear
  CHECK(limiterMph(5) > top);
  CHECK(limiterMph(5) == doctest::Approx(130.f).epsilon(0.01));
  // 50 to 80 mph in 4th, foot down
  car.reset({0, 0, 0}, 0);
  car.setVelocity({46.f / kMph, 0, 0});
  RaceInput in;
  in.gear = 4;
  in.throttle = 1.f;
  float from = -1.f, at = 0.f;
  while (at < 30.f && car.speedMs() * kMph < 80.f) {
    car.step(in, 0.001f);
    at += 0.001f;
    if (from < 0.f && car.speedMs() * kMph >= 50.f) from = at;
  }
  MESSAGE("50-80 mph in 4th: " << at - from << " s; top speed by its power " << top << " mph");
  CHECK(at - from < 10.5f);
}

// Top gear is matched to what the power can reach: on the limiter just above it, not short of it
// (the flat-4 and muscle car were) nor far past it (the saloon's and truck's 6th were never used).
TEST_CASE("top_gear_suits_each_cars_power") {
  for (const char* stem : {"i4_na", "i6", "flat4_turbo_unequal", "v8_crossplane", "v8_crossplane_tube_headers", "v12"}) {
    CAPTURE(std::string(stem));
    std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json");
    std::stringstream text; text << f.rdbuf();
    const auto cfg = es::parseConfig(text.str(), nullptr);
    REQUIRE(cfg);
    const Track t = Track::flat(SurfaceType::Tarmac);
    auto limiter = [&](const RaceCar& c) { return cfg->engine.redlineRpm / 9.5493f / c.gearRatio(int(cfg->car.gearRatios.size())) * c.spec().tyre.radius; };
    RaceCar car(raceSpecFor(stem), cfg->engine, cfg->car, t, cfg->turbo);
    auto tall = cfg->car;  // (geared out of the way: what the power alone allows)
    tall.gearRatios.back() *= 0.5f;
    const float byPower = RaceCar(raceSpecFor(stem), cfg->engine, tall, t, cfg->turbo).topSpeedMs();
    MESSAGE(std::string(stem) << ": " << limiter(car) * 2.23694f << " mph at the limiter, power for " << byPower * 2.23694f);
    CHECK(limiter(car) > 0.95f * byPower);
    CHECK(limiter(car) < 1.10f * byPower);
  }
}
