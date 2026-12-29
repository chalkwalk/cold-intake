// The clear sky by day (race/sim/SkyTable.h): as bright on the ground as the game's table of daylight says, and blue where it should be.
#include "SkyTable.h"
#include <cmath>
#include <doctest/doctest.h>

using namespace race;

static float lum(V3 c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }

TEST_CASE("the clear sky lights level ground as published daylight does") {
  const float want[4][2] = {{57.f, 15.f}, {30.f, 13.f}, {10.f, 8.f}, {2.f, 1.5f}};  // sun (degrees), sky alone (klux)
  float last = 1e9f;
  for (const auto& w : want) {
    const SkyTable t = skyTable(w[0]);
    INFO("sun at " << w[0]);
    const float klux = lum(t.level);
    CHECK(klux > w[1] * 0.75f);
    CHECK(klux < w[1] * 1.35f);
    CHECK(klux < last);
    last = klux;
    for (const V3& v : t.at) {
      REQUIRE(std::isfinite(v.x + v.y + v.z));
      REQUIRE(lum(v) >= 0.f);
    }
  }
}

TEST_CASE("the sky is bluest away from the sun and high up, paler at the horizon, brightest round the sun") {
  const float e = 57.f * 0.0174533f;
  const V3 sun{std::cos(e), 0.f, std::sin(e)};
  const SkyTable t = skyTable(57.f);
  auto at = [&](float up, float from) { up *= 0.0174533f; from *= 0.0174533f; return t.look({std::cos(up) * std::cos(from), std::cos(up) * std::sin(from), std::sin(up)}, sun); };
  const V3 high = at(55.f, 180.f), low = at(2.f, 180.f), by = at(50.f, 5.f);
  CHECK(high.z > 1.6f * high.x);
  CHECK(high.z / high.x > 1.3f * low.z / low.x);
  CHECK(lum(low) > lum(high));
  CHECK(lum(by) > 2.f * lum(high));
}
