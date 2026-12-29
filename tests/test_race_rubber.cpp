// The rubber on the road (race/sim/TrackRubber).
#include "TrackRubber.h"
#include <doctest/doctest.h>
#include <cmath>

using namespace race;

TEST_CASE("a_raced_on_line_grips_more_dry_and_less_wet") {
  const Track t = Track::layout(0);
  const RacingLine line(t);
  TrackRubber r(t, line);
  r.reset(1);
  float most = 0, least = 1, sMost = 0;
  for (float s = 0; s < t.length(); s += 5.f) {
    const float k = r.rubber(s, line.lateral(s));
    if (k > most) { most = k; sMost = s; }
    least = std::fmin(least, k);
  }
  MESSAGE("rubber on the line: " << least << " to " << most << " of a weekend's");
  CHECK(most > 0.9f);              // in the corners and braking zones
  CHECK(least < 0.75f * most);     // a straight sees less work
  const float on = line.lateral(sMost), off = on > 0 ? on - 6.f : on + 6.f;
  CHECK(r.grip(sMost, on, 0.f) > 1.03f);
  CHECK(r.grip(sMost, on, 1.f) < 0.87f);       // Woodward et al.: up to 16% less
  CHECK(r.grip(sMost, off, 0.f) < 0.97f);      // crumbs and dust
  CHECK(r.grip(sMost, off, 1.f) > r.grip(sMost, on, 1.f));  // in the rain, off the line
}

TEST_CASE("rubber_builds_over_a_practice_day_and_rain_takes_some_back") {
  const Track t = Track::layout(0);
  const RacingLine line(t);
  TrackRubber r(t, line);
  const float s = 200.f, at = std::round((line.lateral(s) + r.halfWidth()) / TrackRubber::kBand) * TrackRubber::kBand - r.halfWidth();
  const float s0 = std::floor(s / 2.f) * 2.f, before = r.rubber(s0, at);
  auto passes = [&](int n) { for (int i = 0; i < n; ++i) r.tyre(s0 + 0.5f, at, 50.f, 1.f, 2.f / 50.f); };
  passes(40);  // a short race: hardly anything
  CHECK(r.rubber(s0, at) - before < 0.05f);
  CHECK(r.rubber(s0, at) > before);
  passes(1160);
  const float day = r.rubber(s0, at);
  CHECK(1.f - day == doctest::Approx((1.f - before) * 0.34f).epsilon(0.05));  // (two thirds of the way)
  for (int i = 0; i < 1200; ++i) r.step(1.01f, 6.f);  // 20 minutes of moderate rain
  CHECK(r.rubber(s0, at) == doctest::Approx(day * 0.64f).epsilon(0.05));
}

TEST_CASE("a_gravel_stage_has_no_rubber") {
  const Track t = Track::layout(4);
  REQUIRE(t.kind() == TrackKind::Rally);
  TrackRubber r(t, RacingLine(t));
  r.reset(1);
  r.tyre(100.f, 0.f, 20.f, 1.f, 0.1f);
  CHECK(r.grip(100.f, 0.f, 0.f) == 1.f);
}

TEST_CASE("soil_carried_onto_the_road_takes_grip_until_traffic_or_rain_clears_it") {
  const Track t = Track::layout(0);
  const RacingLine line(t);
  TrackRubber r(t, line);
  const float s0 = 500.f, lat = 1.f, v = 30.f, dt = 0.01f;
  const float clean = r.grip(s0, lat, 0.f), cleanWet = r.grip(s0, lat, 1.f);
  // a wheel caked in a trap, cleaning itself over 60 m (RaceCar)
  auto pass = [&](TrackRubber& on, float dirt) {
    for (float d = -4.f; d < 80.f; d += v * dt) on.drop(s0 + d, lat, v, std::fmax(0.f, dirt * (1.f - (d + 4.f) / 60.f)), dt);
  };
  pass(r, 1.f);
  MESSAGE("cover after one wheel: " << r.soil(s0, lat) << ", 30 m on " << r.soil(s0 + 30, lat) << "; grip " << r.grip(s0, lat, 0.f) / clean);
  CHECK(r.soil(s0, lat) > 0.15f);  // (half at most, shared by the two cells it runs between)
  CHECK(r.soil(s0 + 30, lat) < 0.7f * r.soil(s0, lat));
  CHECK(r.soil(s0 + 70, lat) == 0.f);
  CHECK(r.soil(s0, lat + 3) == 0.f);
  for (int k = 0; k < 60; ++k) pass(r, 1.f);
  CHECK(r.grip(s0, lat, 0.f) / clean == doctest::Approx(1.f - kSoilDry).epsilon(0.02));    // TRL PPR073
  CHECK(r.grip(s0, lat, 1.f) / cleanWet == doctest::Approx(1.f - kSoilWet).epsilon(0.02));
  TrackRubber swept = r, washed = r;
  for (int k = 0; k < 120; ++k)
    for (float d = -4.f; d < 4.f; d += v * dt) swept.tyre(s0 + d, lat, v, 0.3f, dt);
  CHECK(swept.soil(s0, lat) < 0.3f * r.soil(s0, lat));
  for (int k = 0; k < 1200; ++k) washed.step(1.01f, 6.f);
  CHECK(washed.soil(s0, lat) < 0.2f * r.soil(s0, lat));
}
