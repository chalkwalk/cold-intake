#include <doctest/doctest.h>
#include "vehicle/RaceCar.h"
#include "CarStyle.h"
#include "TestConfigs.h"
#include <cmath>
#include <string>

using namespace race;

namespace {
// a car sliding straight into the barrier at `speed` m/s from 4 m inside the run-off's
// edge, on side `side` (+1 left) of the centre line at s: the fastest it comes back
// off the barrier, and how far past the run-off's edge it got
struct Hit { float rebound, deepest; };
Hit crash(const Track& t, float s, float side, float speed) {
  RaceCar c(raceSpecFor("i4_na"), es::test::i4(), es::test::hatch(), t);
  const V3 ctr = t.centre(s);
  const float hd = t.heading(s);
  const V3 left{-std::sin(hd), std::cos(hd), 0};
  const V3 out = left * side;
  c.reset(ctr + out * (t.runoff() - 4.f), std::atan2(out.y, out.x));
  c.setVelocity(out * speed);
  RaceInput in; in.gear = 0; in.brake = 1.f;
  in.brake = 0.f;  // rolling, so the speed back off the wall is the wall's doing
  float deepest = 0, rebound = 0;
  for (int i = 0; i < 3000; ++i) {
    c.step(in, 1e-3f);
    const TrackHit h = t.query(c.pos().x, c.pos().y);
    deepest = std::max(deepest, std::fabs(h.lateral) - t.runoff());
    rebound = std::max(rebound, -(c.vel().x * out.x + c.vel().y * out.y));
  }
  return {rebound, deepest};
}
}  // namespace

// Tyre walls stand on the outside of the tight corners (where the gravel is): they
// catch a car rather than bounce it back, as the bare wall elsewhere does.
TEST_CASE("tyre_walls_line_the_outside_of_tight_corners_and_absorb_a_hit") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    if (t.kind() != TrackKind::Circuit) continue;  // (tyre walls guard gravel traps)
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    // find a stretch with tyres and one without, on either side
    float sTyres = -1, sideTyres = 0, sBare = -1, sideBare = 0;
    float tyreMetres = 0;
    for (float s = 0; s < t.length(); s += 1.f) {
      const V3 ctr = t.centre(s);
      const float hd = t.heading(s);
      const V3 left{-std::sin(hd), std::cos(hd), 0};
      for (float side : {-1.f, 1.f}) {
        const V3 p = ctr + left * (side * (t.runoff() + 0.5f));
        const TrackHit h = t.query(p.x, p.y);
        if (h.type != SurfaceType::Wall || std::fabs(h.s - s) > 2.f) continue;
        if (h.tyres) {
          tyreMetres += 1.f;
          // a tyre wall is only ever on the outside of a corner with gravel before it
          const V3 g = ctr + left * (side * (t.runoff() - 3.f));
          CHECK(t.query(g.x, g.y).type == SurfaceType::Gravel);
          if (sTyres < 0 && t.query(g.x, g.y).type == SurfaceType::Gravel) { sTyres = s; sideTyres = side; }
        } else if (sBare < 0 && s > 300.f) {
          const V3 g = ctr + left * (side * (t.runoff() - 3.f));
          if (t.query(g.x, g.y).type == SurfaceType::Grass) { sBare = s; sideBare = side; }
        }
      }
    }
    MESSAGE(layout << ": " << tyreMetres << " m of tyre wall, the first at s = " << sTyres);
    REQUIRE(sTyres >= 0);
    REQUIRE(sBare >= 0);
    CHECK(tyreMetres > 300.f);
    const Hit tyres = crash(t, sTyres, sideTyres, 15.f), bare = crash(t, sBare, sideBare, 15.f);
    MESSAGE("at 15 m/s: tyres rebound " << tyres.rebound << " m/s, " << tyres.deepest << " m deep; bare wall rebound "
            << bare.rebound << " m/s, " << bare.deepest << " m deep");
    CHECK(tyres.rebound < 0.25f * bare.rebound);
    CHECK(tyres.deepest < 2.f);  // stopped by the tyres and the wall behind
  }
}

TEST_CASE("harbour_barrier_blocks_cuboid_corners_without_tunneling") {
  const Track t = Track::layout(3);  // Harbour streets
  REQUIRE(t.kind() == TrackKind::Street);
  const float s = 120.f;  // on the first straight
  const V3 ctr = t.centre(s);
  const float hd = t.heading(s);
  const V3 left{-std::sin(hd), std::cos(hd), 0};
  const float hx = 0.5f * raceSpecFor("i4_na").boxSize.x;
  const float hy = 0.5f * raceSpecFor("i4_na").boxSize.y;
  for (float angleDeg : {0.f, 30.f}) {
    for (float side : {-1.f, 1.f}) {
      RaceCar c(raceSpecFor("i4_na"), es::test::i4(), es::test::hatch(), t);
      const V3 out = left * side;
      const float aim = std::atan2(out.y, out.x) + angleDeg * 0.01745329f * side;
      const V3 dir{std::cos(aim), std::sin(aim), 0};
      c.reset(ctr + out * (t.barrier() - 3.5f), aim);
      c.setVelocity(dir * 35.f);  // 126 km/h straight/angled into concrete wall
      RaceInput in; in.gear = 0; in.brake = 0.f;
      float worstCorner = 0.f;
      for (int i = 0; i < 1500; ++i) {
        c.step(in, 1e-3f);
        const M3 R = c.rot().toMat3();
        for (float cx : {-hx, hx})
          for (float cy : {-hy, hy}) {
            const V3 p = c.pos() + R.mul(V3{cx, cy, 0.f});
            const float lat = std::fabs(t.query(p.x, p.y).lateral);
            worstCorner = std::max(worstCorner, lat - t.barrier());
          }
      }
      MESSAGE("Harbour wall angle=" << angleDeg << " side=" << side << " worstCornerOver=" << worstCorner);
      CHECK(worstCorner <= 0.25f);
    }
  }
}
