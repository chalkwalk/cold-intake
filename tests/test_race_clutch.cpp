#include <doctest/doctest.h>
#include "../race/sim/CarStyle.h"
#include "../race/sim/Track.h"
#include "es/PresetIO.h"
#include "vehicle/RaceCar.h"
#include <cmath>
#include <fstream>
#include <sstream>

using namespace race;

// The clutch pedal as Game works it (RaceInput::clutch), on the physics' own clutch.
TEST_CASE("the_pedal_frees_the_engine_and_the_kick_spins_the_wheels") {
  const Track t = Track::layout(5);
  std::stringstream text;
  text << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/v8_crossplane.json").rdbuf();
  std::string err;
  const auto c = es::parseConfig(text.str(), &err);
  REQUIRE(c);
  RaceCar car(raceSpecFor("v8_crossplane"), c->engine, c->car, t, c->turbo);
  car.reset(t.centre(10.f), t.heading(10.f));
  car.setVelocity(V3{std::cos(t.heading(10.f)), std::sin(t.heading(10.f)), 0.f} * 14.f);
  RaceInput in;
  in.gear = 2;
  in.throttle = 0.3f;
  in.tractionControl = false;
  const auto run = [&](float s) { float most = 0.f; for (int i = 0; i < int(s * 1000.f); ++i) { car.step(in, 0.001f, 101325.f); most = std::max(most, car.wheel(2).f.slipRatio); } return most; };
  run(1.f);
  const float rpm = car.engineRpm();
  const float before = run(0.2f);
  in.clutch = 0.f;
  in.throttle = 1.f;
  const float v = car.speedMs();
  run(0.6f);
  CHECK(car.engineRpm() > 1.4f * rpm);           // it runs free
  CHECK(car.speedMs() < v + 0.1f);               // and drives nothing
  in.clutch = 1.f;
  const float kicked = run(0.4f);
  CHECK(kicked > before + 0.05f);                // the flywheel's speed goes into the tyres
  MESSAGE("rpm ", rpm, " slip before ", before, " kicked ", kicked);
}
