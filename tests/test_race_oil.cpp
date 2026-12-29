#include <doctest/doctest.h>
#include "Oil.h"
#include <algorithm>
#include <cmath>

using namespace race;

TEST_CASE("oil_halves_grip_and_cement_dust_gives_most_back") {
  const Track t = Track::layout(0);
  const auto fresh = placeOil(t, 4, false), dusted = placeOil(t, 4, true);
  REQUIRE(fresh.size() == 4);
  for (size_t i = 0; i < fresh.size(); ++i) {
    const OilPatch& o = fresh[i];
    // on the road, within the tarmac
    CHECK(t.query(o.c.x, o.c.y).type == SurfaceType::Tarmac);
    // full film at the centre: TRL PPR073's 0.41 against ~0.8 clean
    CHECK(oilGrip(fresh, o.c) == doctest::Approx(kOilGrip));
    CHECK(oilGrip(dusted, dusted[i].c) == doctest::Approx(kDustedGrip));
    // clean a little beyond its edge
    CHECK(oilGrip(fresh, o.c + o.along * (0.5f * o.length + 0.5f)) == 1.f);
  }
  CHECK(kOilGrip == doctest::Approx(0.41f / 0.8f).epsilon(0.05));
}

#include "RacingLine.h"

TEST_CASE("racing_line_cuts_the_corners_and_grime_lies_off_it") {
  const Track t = Track::layout(0);
  const RacingLine line(t);
  // it uses the road's width: apexes near one edge somewhere, the other elsewhere
  float lo = 0, hi = 0;
  for (float s = 0; s < t.length(); s += 2.f) { lo = std::min(lo, line.lateral(s)); hi = std::max(hi, line.lateral(s)); }
  MESSAGE("line between " << lo << " and " << hi << " m of the centre");
  CHECK(lo < -3.5f);
  CHECK(hi > 3.5f);
  CHECK(lo >= -t.tarmacHalf() + 0.99f);
  CHECK(hi <= t.tarmacHalf() - 0.99f);
  // grime: none on the line, the most from 4 m off it
  CHECK(grimeCover(0.f) == 0.f);
  CHECK(grimeCover(2.f) > 0.f);
  CHECK(grimeCover(5.f) == doctest::Approx(kGrimeMax));
}
