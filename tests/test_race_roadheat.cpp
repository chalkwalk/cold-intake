#include "Daylight.h"
#include "RoadHeat.h"
#include "vehicle/TyreHeat.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <cstdio>

using namespace race;

TEST_CASE("the road is as warm as the hour makes it") {
  const AirAndRoad usual = summerDay(kDefaultHour);
  CHECK(usual.airC == doctest::Approx(kAirC));    // (what the tyres, and every reference lap, were set up at)
  CHECK(usual.roadC == doctest::Approx(kRoadC));
  float top = -99.f, topAt = 0.f, low = 99.f, lowAt = 0.f;
  for (float h = 0.f; h < 24.f; h += 0.1f) {
    const AirAndRoad a = summerDay(h);
    if (a.roadC > top) { top = a.roadC; topAt = h; }
    if (a.roadC < low) { low = a.roadC; lowAt = h; }
    CHECK(std::abs(summerDay(h + 0.1f).roadC - a.roadC) < 1.f);  // (no jumps, midnight's among them)
  }
  std::printf("the clouds let %.2f of the sun through; road %.1f C at %.1f h, %.1f at %.1f h; at 22 h %.1f, air %.1f\n", sunShare(), top, topAt, low, lowAt,
              summerDay(22.f).roadC, summerDay(22.f).airC);
  CHECK(sunShare() > 0.3f);  // (as scattered cloud does: were it out of this, the slab would be wrong)
  CHECK(sunShare() < 0.95f);
  CHECK(topAt > 12.f);       // after noon, before the air's own warmest
  CHECK(topAt < 15.5f);
  CHECK(lowAt > 2.5f);       // about dawn
  CHECK(lowAt < 6.f);
  CHECK(summerDay(22.f).roadC > summerDay(22.f).airC);  // it keeps the day's heat into the night
}

TEST_CASE("a cool road keeps a tyre cooler") {
  TyreHeatSpec s;
  auto after = [&](AirAndRoad a) {
    TyreHeat t;
    t.fit(s);
    for (int i = 0; i < 60000; ++i) t.step(s, 1500.f, 500.f, 3500.f, 30.f, 0.4f, 0.31f, 0.f, 0.f, 0.005f, 1.f, a.airC, a.roadC);
    return t.treadC;
  };
  const float day = after(summerDay(kDefaultHour)), night = after(summerDay(2.f));
  std::printf("tread after five minutes: %.1f C by day, %.1f at 2 h\n", day, night);
  CHECK(night < day - 4.f);
}
