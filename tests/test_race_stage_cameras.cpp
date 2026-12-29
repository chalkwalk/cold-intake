// A stage's trackside cameras stand between the trees that are drawn, not in them.
#include <doctest/doctest.h>
#include "Scenery.h"
#include <cmath>
using namespace race;

TEST_CASE("a_stages_cameras_stand_clear_of_its_trees") {
  int stage = -1;
  for (int i = 0; i < Track::layouts(); ++i)
    if (Track::layout(i).kind() == TrackKind::Rally) stage = i;
  REQUIRE(stage >= 0);
  const Track t = Track::layout(stage);
  const auto& trees = treesFor(stage);
  const auto& posts = stagePosts(stage);
  CHECK(trees.size() > 5000);
  REQUIRE(posts.size() == size_t(int(t.length() / kPostGap)));
  int crowded = 0;
  for (const V3& p : posts) {
    const TrackHit q = t.query(p.x, p.y);
    CHECK(std::fabs(q.lateral) > t.tarmacHalf());  // off the road, short of the tree line
    CHECK(std::fabs(q.lateral) < t.treeLine());
    CHECK(p.z > q.height + 2.f);
    float room = 1e9f;
    for (const V3& c : trees) room = std::min(room, std::hypot(c.x - p.x, c.y - p.y) - kCrownFull * c.z);
    crowded += room < 0.f;
  }
  MESSAGE(crowded << " of " << posts.size() << " stand under a crown");
  CHECK(crowded == 0);
}

TEST_CASE("no_television_camera_stands_in_a_building_or_looks_through_one") {
  for (int layout = 0; layout < Track::layouts(); ++layout) {
    const Track t = Track::layout(layout);
    const auto& things = laidOut(layout).things;
    int inside = 0, behind = 0, all = 0;
    for (float s = 0; s < t.length(); s += 25.f) {
      const V3 car = t.centre(s) + V3{0, 0, 0.5f}, e = televisionEye(layout, t, car);
      ++all, inside += buildingBetween(things, e, e), behind += buildingBetween(things, e, car);
    }
    INFO("layout " << layout << ": " << inside << " inside, " << behind << " behind one, of " << all);
    CHECK(inside == 0);
    CHECK(behind == 0);
  }
}

TEST_CASE("no_billboard_stands_between_a_trackside_camera_and_the_car") {
  for (int layout = 0; layout < Track::layouts(); ++layout) {
    if (Track::layoutKind(layout) == TrackKind::Rally) continue;
    CAPTURE(layout);
    const Track t = Track::layout(layout);
    const std::vector<SceneryInstance>& things = laidOut(layout).things;
    int hidden = 0, places = 0;
    for (float s = 0.f; s < t.length(); s += 10.f, ++places) {
      const V3 car = t.centre(s) + V3{0, 0, 0.5f};
      hidden += billboardBetween(things, televisionEye(layout, t, car), car);
    }
    CHECK(places > 100);
    CHECK(hidden == 0);
  }
}
