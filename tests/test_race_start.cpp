#include <doctest/doctest.h>
#include "CarStyle.h"
#include "vehicle/RaceCar.h"
#include "StartLights.h"
#include "TestConfigs.h"
#include <cmath>

using namespace race;

// The standing start: five red lights, one a second, out 0.2-3 s after the
// fifth; the reaction and 0-60 mph are timed from lights out.
TEST_CASE("start_lights_come_on_one_a_second_and_go_out_after_a_random_hold") {
  float lo = 1e9f, hi = 0;
  for (uint32_t seed = 0; seed < 200; ++seed) {
    StartLights s;
    s.begin(seed);
    lo = std::min(lo, s.outAt());
    hi = std::max(hi, s.outAt());
  }
  CHECK(lo > 5.2f - 1e-3f);
  CHECK(lo < 5.5f);
  CHECK(hi > 7.7f);
  CHECK(hi < 8.f + 1e-3f);

  StartLights s;
  s.begin(7u);
  CHECK(s.holding());
  int seen[6] = {};
  float t = 0;
  bool went = false;
  while (!went && t < 10.f) {
    went = s.update(0.01f, 0.f, 0.f);
    t += 0.01f;
    if (!went) ++seen[s.lights()];
    if (t > 2.505f && t < 2.515f) CHECK(s.lights() == 2);
  }
  CHECK(went);
  CHECK(t == doctest::Approx(s.outAt()).epsilon(0.01));
  CHECK(seen[5] > 0);
  CHECK(s.lights() == 0);
  CHECK_FALSE(s.holding());
  // the driver reacts 0.25 s later; the car reaches 60 mph 6 s after the lights
  for (float u = 0; u < 7.f; u += 0.01f) s.update(0.01f, u > 0.245f ? 1.f : 0.f, 26.82f * u / 6.f);
  CHECK(s.reaction() == doctest::Approx(0.25f).epsilon(0.05));
  CHECK(s.zeroToSixty() == doctest::Approx(6.f).epsilon(0.01));
  CHECK(s.phase() == StartPhase::Done);
  const float done = s.sinceGo();
  s.update(6.f, 1.f, 30.f);
  CHECK(s.sinceGo() == doctest::Approx(done + 6.f));  // (the notice of the start comes down by this)
}

// Under the lights the car is held on full brakes: a driver flat out in first
// spins the engine up but does not creep over the line. Lights out, it goes.
TEST_CASE("full_brakes_hold_a_car_in_gear_at_full_throttle_on_the_line") {
  for (const char* preset : {"i4_na", "v12", "flat4_turbo_unequal"}) {
    CAPTURE(std::string(preset));
    const Track t = Track::original();
    RaceCar c(raceSpecFor(preset), es::test::i4(), es::test::hatch(), t);
    c.reset(t.centre(0.2f), t.heading(0.2f));
    const V3 p0 = c.pos();
    RaceInput in; in.gear = 1; in.throttle = 1.f; in.brake = 1.f;
    for (int i = 0; i < 8000; ++i) c.step(in, 1e-3f);
    CHECK(std::hypot(c.pos().x - p0.x, c.pos().y - p0.y) < 0.3f);
    CHECK(c.engineRpm() > 2000.f);  // revving against the slipping clutch
    in.brake = 0.f;
    for (int i = 0; i < 3000; ++i) c.step(in, 1e-3f);
    CHECK(c.speedMs() > 10.f);
  }
}
