// The stage's road has no built edge: it wanders, runs into the verge over a metre or so, and is
// softest there, which rain turns to mud (Track::query, Surface.h stageGround).
#include "Track.h"
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>

using namespace race;

namespace {
const Track& stage() { static const Track t = Track::layout(4); return t; }
TrackHit at(float s, float lat) {
  const Track& t = stage();
  const V3 c = t.centre(s);
  const float h = t.heading(s);
  return t.query(c.x - std::sin(h) * lat, c.y + std::cos(h) * lat);
}
}  // namespace

TEST_CASE("the_stages_edge_wanders_and_leaves_a_road_to_drive_on") {
  REQUIRE(stage().kind() == TrackKind::Rally);
  float lo = 1e9f, hi = 0.f, step = 0.f, sum = 0.f;
  int n = 0;
  for (float s = 0.f; s < stage().length(); s += 1.f)
    for (float side : {-1.f, 1.f}) {
      const float e = stage().roadEdge(s, side);
      lo = std::min(lo, e); hi = std::max(hi, e); sum += e; ++n;
      step = std::max(step, std::fabs(e - stage().roadEdge(s + 1.f, side)));
    }
  MESSAGE("the road ends " << lo << " to " << hi << " m from its middle, " << sum / float(n) << " on average");
  CHECK(lo > 3.2f);
  CHECK(hi < stage().runoff());
  CHECK(hi - lo > 1.f);
  CHECK(step < 0.35f);  // no steps in it
}

TEST_CASE("road_and_verge_run_into_each_other") {
  float worst = 0.f, width = 0.f;
  int n = 0;
  for (float s = 20.f; s < stage().length(); s += 37.f)
    for (float side : {-1.f, 1.f}) {
      CHECK(at(s, side * 2.f).type == SurfaceType::Dirt);
      CHECK(at(s, side * 2.f).verge == 0.f);
      float was = 0.f, was2 = at(s, side * 2.5f).height;
      for (float l = 2.5f; l < 6.f; l += 0.05f) {
        const TrackHit h = at(s, side * l);
        worst = std::max(worst, std::fabs(h.verge - was));
        CHECK(std::fabs(h.height - was2) < 0.09f);  // (its steepest bank and roughness; no step)
        was = h.verge; was2 = h.height;
        width += h.verge > 0.02f && h.verge < 0.98f ? 0.05f : 0.f;
      }
      CHECK(was == doctest::Approx(1.f));
      ++n;
    }
  MESSAGE("the change takes " << width / float(n) << " m on average");
  CHECK(worst < 0.2f);
  CHECK(width / float(n) > 0.6f);
}

TEST_CASE("rain_makes_mud_and_most_of_it_in_the_gutter") {
  float mid = 0.f, gutter = 0.f;
  int n = 0;
  for (float s = 200.f; s < stage().length() - 200.f; s += 23.f)
    for (float side : {-1.f, 1.f}) {
      mid += at(s, side * 2.4f).soft;
      gutter += at(s, side * (stage().roadEdge(s, side) + 0.25f)).soft;
      ++n;
    }
  MESSAGE("soft: between the ruts and the edge " << mid / float(n) << ", in the gutter " << gutter / float(n));
  CHECK(gutter > 4.f * mid);
  const Surface dry = stageGround(0.f, 0.f, 0.f), wet = stageGround(0.f, 0.f, 1.f), mud = stageGround(0.3f, 1.f, 1.f), loose = stageGround(0.3f, 1.f, 0.f);
  // the packed road is what it was, wet or dry (what the water does to it is wetGrip's)
  CHECK(dry.grip == surface(SurfaceType::Dirt).grip);
  CHECK(wet.rollRes == surface(SurfaceType::Dirt).rollRes);
  CHECK(mud.grip < 0.75f * dry.grip);
  CHECK(mud.rollRes > 0.08f);  // Caterpillar: 8% on soft rutted dirt, 14% deeper
  CHECK(mud.rollRes < 0.14f);
  CHECK(loose.rollRes < 0.06f);
}
