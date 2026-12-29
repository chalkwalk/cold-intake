// The veil round a lamp at night (DESIGN §16.49)
#include <doctest/doctest.h>
#include "Glare.h"
using namespace race;

TEST_CASE("the_veil_round_a_lamp_falls_as_stiles_and_holladay_measured") {
  // (10 E / th^2 is the older rule from 1 to 30 degrees; the newer form lies within a factor two of it, and is steeper close in)
  for (float t : {2.f, 5.f, 10.f}) {
    CHECK(glareVeil(1.f, t) < 1.05f * 10.f / (t * t));
    CHECK(glareVeil(1.f, t) > 0.5f * 10.f / (t * t));
  }
  CHECK(glareVeil(1.f, 0.2f) / glareVeil(1.f, 0.4f) > 6.f);
  CHECK(glareVeil(3.f, 4.f) == doctest::Approx(3.f * glareVeil(1.f, 4.f)));
  CHECK(glareVeil(5.f, glareReach(5.f, 0.4f)) == doctest::Approx(0.4f).epsilon(0.01));
  CHECK(glareReach(1e-9f, 0.4f) == 0.f);
}

TEST_CASE("a_dipped_headlamp_dazzles_far_less_than_a_main_beam") {
  const float dipped = headlampCandela(0.f, 1.f, false), main = headlampCandela(0.f, 1.f, true);
  CHECK(dipped > 50.f);
  CHECK(dipped < 440.f);   // (what regulation 112 allows toward one coming the other way)
  CHECK(main > 40500.f);   // (what it asks of a main beam)
  CHECK(headlampCandela(0.f, -1.3f, false) > 10000.f);
  CHECK(taillampCandela(0.f, true) > 5.f * taillampCandela(0.f, false));
  CHECK(taillampCandela(90.f, true) == 0.f);
}
