#include <doctest/doctest.h>
#include "Cones.h"
#include "DriftZones.h"
#include <cmath>

using namespace race;

namespace {
const Cones::Ground kFlat = [](float, float) { return Cones::Under{}; };
void run(Cones& c, float s) { for (float t = 0; t < s; t += 1.f / 60.f) c.step(1.f / 60.f, kFlat, [](const Cones::Struck&) {}); }
}  // namespace

TEST_CASE("a_cone_stands_until_it_is_struck_then_flies_and_comes_to_rest") {
  Cones c;
  c.stand({{10, 0, 0}, {10, 6, 0}}, {});
  run(c, 1.f);
  CHECK(c.all()[0].p.z == doctest::Approx(Cones::kCentre));
  int heard = 0;
  float x = 0.f, top = 0.f;
  for (int i = 0; i < 60 * 8; ++i) {
    x += 15.f / 60.f;
    if (x < 40.f) c.hit({x, 0, 0.7f}, M3{}, {2.f, 0.9f, 0.55f}, {15, 0, 0}, {0, 0, 0}, [&](const Cones::Struck&) { ++heard; });
    c.step(1.f / 60.f, kFlat, [&](const Cones::Struck&) { ++heard; });
    top = std::max(top, c.all()[0].p.z);
    CHECK(len(c.all()[0].v) < 40.f);
  }
  MESSAGE("thrown to " << c.all()[0].p.x << " m, " << top << " m up, heard " << heard << " times");
  CHECK(heard > 0);
  CHECK(c.all()[0].p.x > 15.f);
  CHECK(c.all()[0].p.x < 80.f);
  CHECK(top < 6.f);
  CHECK(c.all()[0].resting);
  CHECK(c.all()[0].p.z > 0.02f);
  CHECK(c.all()[0].p.z < 0.2f);
  CHECK(c.all()[1].p.x == 10.f);  // (the other, untouched)
  c.reset();
  CHECK(c.all()[0].p.x == 10.f);
}

TEST_CASE("a_cone_nudged_a_little_rights_itself_on_its_heavy_foot") {
  Cones c;
  c.stand({{0, 0, 0}}, {});
  c.hit({-2.20f, 0, 0.7f}, M3{}, {2.f, 0.9f, 0.55f}, {0.3f, 0, 0}, {0, 0, 0}, [](const Cones::Struck&) {});
  run(c, 3.f);
  CHECK_FALSE(c.all()[0].fallen());
}

TEST_CASE("cones_mark_the_drift_zones_off_the_road_and_inside_the_walls") {
  for (int k = 0; k < Track::layouts(); ++k) {
    if (Track::layoutKind(k) != TrackKind::Circuit && Track::layoutKind(k) != TrackKind::Street) continue;
    const Track t = Track::layout(k);
    const DriftZones z(t);
    const std::vector<V3> at = z.cones();
    CHECK(at.size() > z.zones().size());
    int bad = 0;
    for (const V3& p : at) {
      const TrackHit q = t.query(p.x, p.y);
      bad += std::fabs(q.lateral) < t.tarmacHalf() || std::fabs(q.lateral) > t.barrier(q.lateral) - 0.15f || std::fabs(q.height - p.z) > 0.01f;
    }
    CHECK_MESSAGE(bad == 0, "track " << k << ", " << at.size() << " cones");
  }
}

TEST_CASE("a_cone_knocked_at_a_wall_stays_on_its_own_side_unless_it_flies_over") {
  const Cones::Ground wall = [](float x, float) { return Cones::Under{0.f, {0, 0, 1}, {-1, 0, 0}, x - 12.f}; };
  Cones c;
  c.stand({{11.5f, 0, 0}}, {});
  bool over = false;
  for (int i = 0; i < 60 * 6; ++i) {
    const float x = 5.f + 12.f * float(i) / 60.f;
    if (x < 9.9f) c.hit({x, 0, 0.7f}, M3{}, {2.f, 0.9f, 0.55f}, {12, 0, 0}, {0, 0, 0}, [](const Cones::Struck&) {});
    c.step(1.f / 60.f, wall, [](const Cones::Struck&) {});
    const V3 p = c.all()[0].p;
    over = over || (p.x > 11.9f && p.z > Cones::kWall);
    if (!over) CHECK(p.x < 12.3f);
  }
  CHECK(c.all()[0].resting);
}
