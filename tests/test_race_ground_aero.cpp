// A single-seater's downforce by the gap under it (race/sim/GroundAero).
#include "CarStyle.h"
#include "vehicle/GroundAero.h"
#include "vehicle/RaceCar.h"
#include "TestConfigs.h"
#include "Track.h"
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>

using namespace race;

TEST_CASE("a_wing_and_a_floor_gain_near_the_ground_until_they_choke") {
  CHECK(GroundAero::wing(1.f) == doctest::Approx(1.f).epsilon(0.01));
  CHECK(GroundAero::wing(0.06f) > 1.4f * GroundAero::wing(0.30f));  // under a fifth of its chord: much more
  CHECK(GroundAero::wing(0.03f) > GroundAero::wing(0.06f));         // best near a tenth
  CHECK(GroundAero::wing(0.03f) > GroundAero::wing(0.005f));        // stalled
  CHECK(GroundAero::floor(0.06f) > 1.5f * GroundAero::floor(0.20f));
  CHECK(GroundAero::floor(0.05f) > GroundAero::floor(0.01f));
}

TEST_CASE("the_parts_make_the_whole_and_its_balance") {
  const RaceCarSpec s = raceSpecFor("formula_v10");
  const GroundAero::Share as = GroundAero::still(s);
  const float f = GroundAero::front(as, 1.f, 1.f), r = GroundAero::rear(as, 1.f, 1.f);
  CHECK(f + r == doctest::Approx(1.f));
  CHECK(f == doctest::Approx(s.aeroFront).epsilon(0.02));
  // a front wing gone: the balance goes back, and the floor stays
  const float f0 = GroundAero::front(as, 0.f, 1.f), r0 = GroundAero::rear(as, 0.f, 1.f);
  CHECK(f0 < 0.2f);
  CHECK(f0 + r0 == doctest::Approx(1.f - GroundAero::kFront));
  // a gravel setup's height costs it a fifth or so before it has met a bump
  const GroundAero::Share up = GroundAero::still(withSetup(s, Setup::Rally, Cover::Gravel));
  const float high = GroundAero::front(up, 1.f, 1.f) + GroundAero::rear(up, 1.f, 1.f);
  CHECK(high > 0.65f);
  CHECK(high < 0.85f);
}

namespace {
// the mean of its downforce's share, held at a speed along a track for a few seconds
float share(const char* car, const Track& t, Setup set, float s0, float v, float secs, Cover road = Cover::Earth) {
  RaceCar c(withSetup(raceSpecFor(car), set, road), es::test::i4(), es::test::hatch(), t);
  c.damageOn = false;
  c.reset(t.centre(s0), t.heading(s0));
  const float h = t.heading(s0);
  c.setVelocity({v * std::cos(h), v * std::sin(h), 0});
  RaceInput in;
  in.gear = 0;
  double sum = 0;
  int n = 0;
  for (float time = 0; time < secs; time += 1e-3f) {
    const TrackHit q = t.query(c.pos().x, c.pos().y);
    const V3 rel = c.rot().toMat3().transpose().mul(t.centre(q.s + 5.f + 0.5f * c.speedMs()) - c.pos());
    in.steer = std::clamp(2.f * std::atan2(rel.y, rel.x), -1.f, 1.f);
    c.step(in, 1e-3f);
    if (time > 0.3f) { sum += c.downforceShare(); ++n; }
  }
  return float(sum / n);
}
}  // namespace

TEST_CASE("speed_sucks_it_down_and_rough_ground_loses_it") {
  const Track flat = Track::flat(), quarry = Track::layout(8);
  const float slow = share("formula_v10", flat, Setup::Stock, 0.f, 10.f, 1.5f), fast = share("formula_v10", flat, Setup::Stock, 0.f, 70.f, 1.5f);
  const float raised = share("formula_v10", flat, Setup::Rally, 0.f, 12.f, 2.f, Cover::Gravel);
  const TrailPart* whoops = nullptr;
  for (const TrailPart& p : quarry.trailParts()) if (p.kind == TrailPart::Whoops) { whoops = &p; break; }
  REQUIRE(whoops);
  const float rough = share("formula_v10", quarry, Setup::Rally, whoops->s0, 12.f, 2.5f, Cover::Gravel);
  MESSAGE("of its downforce: " << slow << " at 10 m/s, " << fast << " at 70, " << raised << " raised, " << rough << " raised over whoops");
  CHECK(slow == doctest::Approx(1.f).epsilon(0.05));
  CHECK(fast > 1.08f);
  CHECK(raised < 0.9f);
  CHECK(rough < raised - 0.02f);
  CHECK(share("ev_dual_motor", flat, Setup::Stock, 0.f, 50.f, 0.5f) == 1.f);  // (the others have too little for it to matter)
}
