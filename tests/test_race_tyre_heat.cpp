// Tyre temperature and wear (race/sim/TyreHeat).
#include "vehicle/TyreHeat.h"
#include "CarStyle.h"
#include "vehicle/RaceCar.h"
#include "Track.h"
#include <doctest/doctest.h>
#include <cmath>

using namespace race;

namespace {
TyreHeat run(const TyreHeatSpec& s, float slideW, float rollW, float fz, float v, float slip, float seconds, float wet = 0.f, float loose = 0.f) {
  TyreHeat t;
  t.fit(s);
  for (int i = 0; i < int(seconds * 1000.f); ++i) t.step(s, slideW, rollW, fz, v, slip, 0.33f, wet, loose, 0.001f);
  return t;
}
const TyreHeatSpec kSlick{0.355f, 90.f, 105.f, 0.75f, 80.f, 1.f, 3.f, 0.90f, 0.0234f};
}  // namespace

TEST_CASE("tyre_settles_where_heat_in_matches_heat_out") {
  TyreHeatSpec s;
  // cruising: a few degrees over the road, from its own flexing
  const TyreHeat c = run(s, 100.f, 1400.f, 3500.f, 30.f, 0.1f, 1500.f);
  MESSAGE("cruising at 30 m/s: tread " << c.treadC << ", carcass " << c.carcassC);
  CHECK(c.treadC > kAirC + 5.f);
  CHECK(c.treadC < 60.f);
  CHECK(c.carcassC > c.treadC);
  // cornering hard: hotter, and the tread leads the carcass
  const TyreHeat h = run(s, 11000.f, 1900.f, 5000.f, 40.f, 0.7f, 20.f);
  MESSAGE("20 s of hard cornering: tread " << h.treadC << ", carcass " << h.carcassC);
  CHECK(h.treadC > c.treadC + 15.f);
  CHECK(h.treadC > h.carcassC);
}

TEST_CASE("a_racing_slick_works_in_its_window_and_not_cold") {
  // the dissertation's car: 40 kW of slip power through a loaded tyre at 60 m/s
  const TyreHeat t = run(kSlick, 40000.f, 4500.f, 8000.f, 60.f, 0.8f, 6.f);
  MESSAGE("slick at 40 kW: " << t.treadC);
  CHECK(t.treadC > 75.f);
  CHECK(t.treadC < 130.f);
  TyreHeat cold;
  cold.treadC = 20.f;
  CHECK(cold.grip(kSlick) == doctest::Approx(0.75f).epsilon(0.01));
  TyreHeat right;
  right.treadC = 97.f;
  CHECK(right.grip(kSlick) == 1.f);
  TyreHeat hot;
  hot.treadC = 150.f;
  CHECK(hot.grip(kSlick) < 0.95f);
}

TEST_CASE("water_cools_a_tyre_and_loose_ground_does_not_heat_it") {
  TyreHeatSpec s;
  const TyreHeat dry = run(s, 8000.f, 1500.f, 4000.f, 35.f, 0.7f, 30.f);
  const TyreHeat wet = run(s, 8000.f, 1500.f, 4000.f, 35.f, 0.7f, 30.f, 1.f);
  const TyreHeat loose = run(s, 8000.f, 1500.f, 4000.f, 35.f, 0.7f, 30.f, 0.f, 1.f);
  CHECK(wet.treadC < dry.treadC - 5.f);
  CHECK(loose.treadC < dry.treadC - 5.f);
  CHECK(loose.wornMm < 0.5f * dry.wornMm);
}

TEST_CASE("wear_grows_faster_than_the_work_and_stops_at_the_cords") {
  const TyreHeat a = run(kSlick, 30000.f, 0.f, 6000.f, 60.f, 0.8f, 20.f), b = run(kSlick, 60000.f, 0.f, 6000.f, 60.f, 0.8f, 20.f);
  CHECK(b.wornMm > 2.f * a.wornMm);
  TyreHeat t = run(kSlick, 400000.f, 0.f, 6000.f, 60.f, 1.f, 60.f);
  CHECK(t.wornMm == kSlick.depthMm);
  t.treadC = 97.f;
  CHECK(t.grip(kSlick) == doctest::Approx(0.90f));
  // standing still wears nothing
  CHECK(run(kSlick, 0.f, 0.f, 4000.f, 0.f, 0.f, 10.f).wornMm == 0.f);
}

TEST_CASE("a_fitted_tyre_starts_with_its_grip_and_each_setup_has_its_window") {
  for (const char* car : {"i6", "formula_v10"})
    for (Setup set : {Setup::Stock, Setup::Track, Setup::Rally}) {
      const RaceCarSpec s = withSetup(raceSpecFor(car), set);
      TyreHeat t;
      t.fit(s.heat);
      CAPTURE(car);
      CHECK(t.grip(s.heat) == 1.f);
      CHECK(s.heat.lowC < s.heat.highC);
    }
  // a road tyre is ready sooner than a semi-slick
  CHECK(withSetup(raceSpecFor("i6"), Setup::Stock).heat.lowC < withSetup(raceSpecFor("i6"), Setup::Track).heat.lowC);
}

TEST_CASE("a_carcass_does_not_heat_without_end") {
  // a long full-speed run, loaded by the wings (it climbed past 160 C and on)
  const TyreHeat a = run(kSlick, 3000.f, 0.0234f * 4300.f * 65.f, 4300.f, 65.f, 0.2f, 900.f);
  const TyreHeat b = run(kSlick, 3000.f, 0.0234f * 4300.f * 65.f, 4300.f, 65.f, 0.2f, 1800.f);
  MESSAGE("carcass after 15 and 30 min: " << a.carcassC << ", " << b.carcassC);
  CHECK(b.carcassC < 120.f);
  CHECK(std::fabs(b.carcassC - a.carcassC) < 2.f);
}
