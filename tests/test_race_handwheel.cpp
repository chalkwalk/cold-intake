// The steering wheel and the hands on it (Handwheel.h).
#include "Handwheel.h"
#include <doctest/doctest.h>
using namespace race;

TEST_CASE("the_hands_go_round_the_wheel_one_over_the_other") {
  const float home = 72.f * kDeg;
  auto deg = [](float r) { return r / kDeg; };
  auto at = [&](float d) { return handsOn(d * kDeg, home); };
  // straight on, and for the first of the turn, both hold it where they took it
  CHECK(deg(at(0).left.at) == doctest::Approx(72)); CHECK(deg(at(0).right.at) == doctest::Approx(-72));
  CHECK(deg(at(40).left.at) == doctest::Approx(112)); CHECK(deg(at(40).right.at) == doctest::Approx(-32));
  CHECK(at(40).left.free == 0.f);
  // to the left: the left lets go, over the right arm, and has it just past the top as the right, at eleven o'clock, is about to let go
  CHECK(at(68).left.free > 0.9f); CHECK(at(68).left.reach); CHECK(at(68).right.free == 0.f);
  CHECK(deg(at(94.1f).left.at) == doctest::Approx(-19).epsilon(0.01)); CHECK(at(94.1f).left.free == doctest::Approx(0).epsilon(0.01));
  CHECK(at(102).right.free == 0.f); CHECK(at(110).right.free > 0.f); CHECK_FALSE(at(150).right.reach);
  // the right never goes further than that on the far side, and has it again on its own before the left, down at its own, lets go
  for (float d = 0; d <= 470; d += 1.f) CHECK(deg(at(d).right.at) < 31.5f);
  CHECK(deg(at(196.1f).right.at) == doctest::Approx(-75).epsilon(0.01)); CHECK(at(196.1f).left.free == 0.f); CHECK(at(250).left.free > 0.9f);
  // where both have it at once they are a hand's breadth apart, at the least
  for (float d = 0; d <= 470; d += 1.f) if (at(d).left.free == 0.f && at(d).right.free == 0.f) CHECK(std::fabs(deg(at(d).left.at - at(d).right.at)) > 40.f);
  // no hand is ever carried further round on the rim than where it started from by half a turn: an arm goes no further
  for (float d = 0; d <= 470; d += 1.f) for (const Hand& h : {at(d).left, at(d).right}) { CHECK(deg(h.at) < 146.f); CHECK(deg(h.at) > -76.f); }
  // at full lock, in every car, neither is left in the air
  for (float d : {448.f, 450.f, 476.f}) for (float hurry : {0.f, 1.f}) { const HandPair h = handsOn(d * kDeg, home, hurry); CHECK(h.left.free == 0.f); CHECK(h.right.free == 0.f); }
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
