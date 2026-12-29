#include <doctest/doctest.h>
#include "DriftScore.h"

using race::DriftScore;
namespace {
void slide(DriftScore& s, float deg, float v, float sec, bool road = true, bool hit = false) {
  const float a = deg * 0.0174533f;
  for (float t = 0; t < sec; t += 1.f / 60.f) s.update(v * std::cos(a), v * std::sin(a), road, hit, 1.f / 60.f);
}
}  // namespace

TEST_CASE("drift_a_slide_scores_when_it_is_caught") {
  DriftScore s;
  slide(s, 5, 25, 3);
  CHECK(!s.on());
  slide(s, 30, 20, 2);
  CHECK(s.on());
  CHECK(s.points() == doctest::Approx(200).epsilon(0.05));
  CHECK(s.total() == 0.f);
  slide(s, 0, 20, 1);
  CHECK(!s.on());
  CHECK(s.last() == DriftScore::End::Banked);
  CHECK(s.best() == doctest::Approx(200).epsilon(0.05));
}

TEST_CASE("drift_more_angle_speed_and_swings_score_more") {
  DriftScore a, b, c, d;
  slide(a, 20, 20, 2); slide(b, 40, 20, 2); slide(c, 20, 30, 2);
  slide(d, 20, 20, 1); slide(d, 0, 20, 0.3f); slide(d, -20, 20, 1);
  CHECK(b.points() > 1.8f * a.points());
  CHECK(c.points() > 1.4f * a.points());
  CHECK(d.times() == doctest::Approx(1.5f));
  CHECK(d.points() > 1.15f * a.points());
}

TEST_CASE("drift_a_slide_lost_scores_nothing") {
  for (int how = 0; how < 3; ++how) {
    DriftScore s;
    slide(s, 35, 20, 2);
    if (how == 0) slide(s, 120, 15, 0.1f);
    if (how == 1) slide(s, 35, 20, 0.1f, false);
    if (how == 2) slide(s, 35, 20, 0.02f, true, true);
    CHECK(!s.on());
    CHECK(s.last() == (how == 0 ? DriftScore::End::Spun : how == 1 ? DriftScore::End::Off : DriftScore::End::Hit));
    CHECK(s.total() == 0.f);
  }
}
