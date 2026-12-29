// The marks left on the road before today (race/sim/OldMarks), and the pen that lays them (race/Skids.h).
#include "OldMarks.h"
#include "../race/Skids.h"
#include <doctest/doctest.h>
#include <cmath>
#include <vector>

using namespace race;

TEST_CASE("old_marks_lie_on_the_ground_inside_the_walls_and_mostly_at_corners") {
  for (int layout : {0, 1, 3, 5}) {
    const Track t = Track::layout(layout);
    const RacingLine line(t);
    int on = 0, tarmac = 0, off = 0;
    std::vector<int> per(size_t(t.length() / 50.f) + 1, 0);
    layOldMarks(t, line, 7, [&](const MarkPoint& m) {
      if (!m.on) return;
      ++on;
      const TrackHit h = t.query(m.at.x, m.at.y);
      CHECK(std::fabs(m.at.z - h.height) < 1e-3f);
      CHECK(std::fabs(h.lateral) < t.barrier(h.lateral));
      CHECK(m.dark <= 1.f);
      (m.soil ? off : tarmac)++;
      ++per[size_t(h.s / 50.f)];
    });
    int bare = 0;
    for (int n : per) bare += n < 5;
    MESSAGE("layout " << layout << ": " << on << " points, " << tarmac << " on the road, " << off << " off it, " << bare << " of " << per.size() << " 50 m lengths bare");
    CHECK(on > 300);
    CHECK(on < SkidMarks::kCapacity / 2);  // (leaving the ring to today's)
    CHECK(tarmac > 4 * off);
  }
}

TEST_CASE("a_gravel_stage_keeps_no_old_rubber") {
  const Track t = Track::layout(4);
  const RacingLine line(t);
  int n = 0;
  layOldMarks(t, line, 7, [&](const MarkPoint&) { ++n; });
  CHECK(n == 0);
}

TEST_CASE("a_mark_is_as_wide_as_the_tyre_rolling_and_as_long_as_its_patch_dragged_sideways") {
  auto wide = [](V3 left) {
    SkidMarks s;
    for (int i = 0; i < 4; ++i) s.update(0, true, {float(i), 0, 0}, left, {0, 0, 1}, 0.22f, 0.5f, false);
    REQUIRE(s.count() == 3);
    const float* v = s.data() + 2 * SkidMarks::kFloats;  // the last piece's first two corners
    const float dx = v[6] - v[0], dy = v[7] - v[1];
    return std::sqrt(dx * dx + dy * dy);
  };
  CHECK(wide({0, 1, 0}) == doctest::Approx(0.22f));
  CHECK(wide({1, 0, 0}) == doctest::Approx(0.15f));
}
