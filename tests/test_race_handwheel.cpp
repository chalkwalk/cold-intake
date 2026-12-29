// The steering wheel and the hands on it (Handwheel.h).
#include "Handwheel.h"
#include <doctest/doctest.h>
using namespace race;

TEST_CASE("the_hands_go_round_the_wheel_one_over_the_other") {
  const float home = 72.f * kDeg;
  auto deg = [](float r) { return r / kDeg; };
  auto at = [&](float d) { return handsOn(d * kDeg, home); };
  // straight on, and as far as the top, both hold it where they took it
  CHECK(deg(at(0).left.at) == doctest::Approx(72)); CHECK(deg(at(0).right.at) == doctest::Approx(-72));
  CHECK(deg(at(60).left.at) == doctest::Approx(132)); CHECK(deg(at(60).right.at) == doctest::Approx(-12));
  CHECK(at(60).left.free == 0.f);
  // to the left: the right hand is at the top at 72; at 162 it is 90 past, and the left has it 50 beyond the top on the right
  CHECK(at(117).left.free > 0.9f); CHECK(at(117).right.free == 0.f); CHECK(deg(at(117).right.at) == doctest::Approx(45));
  CHECK(deg(at(162.1f).right.at) == doctest::Approx(90).epsilon(0.01)); CHECK(deg(at(162.1f).left.at) == doctest::Approx(-50).epsilon(0.01));
  CHECK(at(162.1f).left.free == doctest::Approx(0).epsilon(0.01));
  // then the right lets go, a little after, and is back at its own side by the time the left is 90 past the top
  CHECK(at(168).right.free == 0.f); CHECK(at(172).right.free > 0.f); CHECK_FALSE(at(230).right.reach); CHECK(at(117).left.reach);
  CHECK(deg(at(212).left.at) == doctest::Approx(0).epsilon(0.02).scale(10));
  CHECK(at(236).right.free > 0.9f); CHECK(at(257).left.free == 0.f);
  CHECK(deg(at(302.1f).right.at) == doctest::Approx(-50).epsilon(0.01));
  // no hand is ever carried further round on the rim than where it started from by half a turn: an arm goes no further
  for (float d = 0; d <= 470; d += 1.f) for (const Hand& h : {at(d).left, at(d).right}) { CHECK(deg(h.at) < 146.f); CHECK(deg(h.at) > -73.f); }
  // held still, a hand is on the rim at one side or the other, not in the air (but in the act of changing)
  int air = 0;
  for (float d = 0; d < 470; d += 1.f) { const HandPair h = handsOn(d * kDeg, home, 0.f); air += h.left.free > 0.f || h.right.free > 0.f; }
  CHECK(air < 200);  // (turned briskly one is in the air for 370 of them)
  // one hand at least holds it, always; neither jumps; and the other way is the mirror of this one
  HandPair was = at(-460);
  for (float d = -460; d <= 460; d += 0.5f) {
    const HandPair h = at(d), m = at(-d);
    CAPTURE(d);
    CHECK((h.left.free == 0.f || h.right.free == 0.f));
    CHECK(std::fabs(deg(h.left.at - was.left.at)) < 3.f); CHECK(std::fabs(deg(h.right.at - was.right.at)) < 3.f);
    CHECK(h.left.at == doctest::Approx(-m.right.at)); CHECK(h.left.free == doctest::Approx(m.right.free));
    CHECK(std::hypot(h.left.y - was.left.y, h.left.z - was.left.z) < 0.06f); CHECK(h.left.y == doctest::Approx(-m.right.y)); CHECK(h.left.z == doctest::Approx(m.right.z));
    was = h;
  }
}
