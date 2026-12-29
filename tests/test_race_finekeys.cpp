#include <doctest/doctest.h>
#include <cmath>
#include "FineKeys.h"

using namespace race;

TEST_CASE("fine_keys_give_seven_levels_and_chords_take_the_middle") {
  FineKeyState k;
  CHECK_FALSE(fineTargets(k).throttleHeld);
  k.throttle[0] = true;
  CHECK(fineTargets(k).throttle == doctest::Approx(0.20f));
  k.throttle[1] = true;  // q + w
  CHECK(fineTargets(k).throttle == doctest::Approx(0.325f));
  k = {};
  k.throttle[2] = k.throttle[3] = true;  // e + r
  CHECK(fineTargets(k).throttle == doctest::Approx(0.85f));
  k.throttle[3] = false;  // let go of r: back to e
  CHECK(fineTargets(k).throttle == doctest::Approx(0.70f));
  // steering: , + . holds the centre; m + , two thirds left
  k = {};
  k.steer[1] = k.steer[2] = true;
  CHECK(fineTargets(k).steerHeld);
  CHECK(fineTargets(k).steer == doctest::Approx(0.f));
  k = {};
  k.steer[0] = k.steer[1] = true;
  CHECK(fineTargets(k).steer == doctest::Approx(-2.f / 3.f));
  k = {};
  k.steer[3] = true;
  CHECK(fineTargets(k).steer == doctest::Approx(1.f));
}

TEST_CASE("fine_keys_slew_like_hands_and_feet") {
  FineControls c;
  FineKeyState k;
  const float dt = 0.001f;
  auto run = [&](float secs) { for (float t = 0; t < secs; t += dt) c.step(fineTargets(k), dt); };
  // throttle: full in 0.15 s, lifted in 0.3 s
  k.throttle[3] = true;
  run(0.075f);
  CHECK(c.throttle == doctest::Approx(0.5f).epsilon(0.03));
  run(0.1f);
  CHECK(c.throttle == doctest::Approx(1.f));
  k.throttle[3] = false;
  run(0.15f);
  CHECK(c.throttle == doctest::Approx(0.5f).epsilon(0.03));
  run(0.2f);
  CHECK(c.throttle == 0.f);
  // brake: lifts in 0.1 s
  k.brake[3] = true;
  run(0.3f);
  CHECK(c.brake == doctest::Approx(1.f));
  k.brake[3] = false;
  run(0.05f);
  CHECK(c.brake == doctest::Approx(0.5f).epsilon(0.05));
  // a chord's keys going down 30 ms apart barely move the steering past its target
  k.steer[0] = true;
  run(0.03f);
  k.steer[1] = true;
  run(1.f);
  CHECK(c.steer == doctest::Approx(-2.f / 3.f));
  // let go: back to the centre in 0.6 s from full scale (0.4 s from 2/3)
  k = {};
  run(0.2f);
  CHECK(c.steer == doctest::Approx(-1.f / 3.f).epsilon(0.03));
  run(0.3f);
  CHECK(c.steer == 0.f);
  // held: out to full in 0.4 s; , and . together bring it back in 0.25 s
  k.steer[3] = true;
  run(0.2f);
  CHECK(c.steer == doctest::Approx(0.5f).epsilon(0.03));
  run(0.3f);
  CHECK(c.steer == doctest::Approx(1.f));
  k = {};
  k.steer[1] = k.steer[2] = true;
  run(0.125f);
  CHECK(c.steer == doctest::Approx(0.5f).epsilon(0.03));
  run(0.2f);
  CHECK(c.steer == doctest::Approx(0.f));
  // from full right to full left: 0.25 s to the middle, 0.4 s on
  k = {};
  k.steer[3] = true;
  run(0.5f);
  k = {};
  k.steer[0] = true;
  run(0.25f);
  CHECK(std::fabs(c.steer) < 0.02f);
  run(0.2f);
  CHECK(c.steer == doctest::Approx(-0.5f).epsilon(0.05));
}

TEST_CASE("an_electric_cars_keys_are_quarters_of_the_pedal") {
  for (int i = 0; i < 4; ++i) CHECK(quarters(kFinePedal[i]) == doctest::Approx(0.25f * float(i + 1)));
  CHECK(quarters(0.f) == 0.f);
  CHECK(quarters(0.5f * (kFinePedal[0] + kFinePedal[1])) == doctest::Approx(0.375f));  // two keys: between
}
