#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include "CarStyle.h"
#include "vehicle/RaceCar.h"
#include "vehicle/Sparks.h"
#include "TestConfigs.h"

using namespace race;

TEST_CASE("sparks_as_many_as_the_rubbing_has_power_and_soon_out") {
  auto ground = [](float, float) { return 0.f; };
  auto count = [&](float joulesPerS, float v) {
    Sparks s;
    int most = 0;
    for (int k = 0; k < 60; ++k) {
      s.rub({joulesPerS / 60.f, {0, 0, 0}, {v, 0, 0}, {0, 0, 1}}, 1.f / 60.f);
      s.step(1.f / 60.f, ground);
      most = std::max(most, int(s.all().size()));
      for (const Spark& q : s.all()) { CHECK(q.p.z >= 0.f); CHECK(q.v.x > 0.f); CHECK(q.v.x < v); }
    }
    for (int k = 0; k < 60; ++k) s.step(1.f / 60.f, ground);
    CHECK(s.all().empty());
    return most;
  };
  const int some = count(10000, 40), more = count(40000, 40);
  CHECK(some > 20);
  CHECK(float(more) / float(some) == doctest::Approx(4).epsilon(0.25));
  CHECK(count(40000, 3) == 0);
}

TEST_CASE("sparks_come_from_a_car_along_a_wall_and_not_from_one_on_its_wheels") {
  const Track t = Track::layout(3);
  auto cfg = es::test::config(es::test::i4(), es::test::exhaustI4());
  RaceCar car(raceSpecFor("i4_na"), cfg->engine, cfg->car, t);
  auto run = [&](float turn) {
    const float s0 = 300.f, h = t.heading(s0) + turn;
    car.reset(t.centre(s0), h);
    car.setVelocity(V3{std::cos(h), std::sin(h), 0} * 30.f);
    car.takeRub();
    RaceInput in;
    float j = 0, v = 0;
    for (int k = 0; k < 1500; ++k) { car.step(in, 1e-3f); const Rub r = car.takeRub(); j += r.joules; if (r.joules > 0) v = std::max(v, len(r.vel)); }
    return std::pair<float, float>(j, v);
  };
  const auto straight = run(0.f), wall = run(0.25f);
  MESSAGE("along the wall: " << wall.first << " J at up to " << wall.second << " m/s; straight " << straight.first);
  CHECK(straight.first == 0.f);
  CHECK(wall.first > 1000.f);
  CHECK(wall.first < 0.5f * car.spec().mass * 900.f);  // no more than the car had
  CHECK(wall.second > 15.f);
}
