#include <doctest/doctest.h>
#include "TrackWater.h"
#include <cmath>

using namespace race;

TEST_CASE("gallaway_film_grows_with_rain_and_path_and_falls_with_texture") {
  // light rain stays in a 0.8 mm texture; heavy rain stands above it
  CHECK(gallawayFilmMm(0.8f, 6.f, 4.f, 0.025f) == 0.f);
  const float heavy = gallawayFilmMm(0.8f, 6.f, 25.f, 0.025f);
  MESSAGE("film in 25 mm/h over a 6 m path: " << heavy << " mm");
  CHECK(heavy > 0.05f);
  CHECK(heavy < 2.f);
  CHECK(gallawayFilmMm(0.8f, 7.f, 25.f, 0.025f) > heavy);
  CHECK(gallawayFilmMm(1.2f, 6.f, 25.f, 0.025f) < heavy);
  CHECK(gallawayFilmMm(0.8f, 6.f, 25.f, 0.04f) < heavy);
}

TEST_CASE("track_fills_in_rain_dries_after_and_the_line_dries_first") {
  const Track t = Track::layout(2);
  TrackWater w(t);
  const float T = w.params().textureMm;
  // moderate rain (6 mm/h) fills the texture in T / I = 8 minutes
  for (int k = 0; k < 4 * 60; ++k) w.step(1.f, 6.f);
  CHECK(w.wetness(100.f, 0.f) == doctest::Approx(0.5f).epsilon(0.02));
  for (int k = 0; k < 6 * 60; ++k) w.step(1.f, 6.f);
  CHECK(w.wetness(100.f, 0.f) == doctest::Approx(1.f));
  // the rain stops; a car laps on one line for twenty minutes at 40 m/s:
  // every cell of the line is passed by its two tyres once a lap
  const float lap = t.length() / 40.f;
  for (float tt = 0; tt < 1200.f; tt += 0.1f) {
    w.step(0.1f, 0.f);
    const float s = std::fmod(tt * 40.f, t.length());
    w.tyre(s, 1.f, 40.f, 0.1f);
  }
  const float line = w.wetness(500.f, 1.f), off = w.wetness(500.f, -4.f);
  MESSAGE("after 20 min (" << 1200.f / lap << " laps): line " << line << ", off it " << off);
  CHECK(off < 1.f);
  CHECK(off > 0.8f);  // evaporation alone is slow
  CHECK(line < 0.75f * off);  // one car: a drier line (a field of twenty dries it far faster)
  (void)T;
}
