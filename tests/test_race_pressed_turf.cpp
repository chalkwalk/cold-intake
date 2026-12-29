#include <doctest/doctest.h>
#include "../race/sim/PressedTurf.h"
#include <cmath>

using namespace race;

TEST_CASE("grass_lies_where_a_wheel_rolled_it_and_the_way_it_went") {
  PressedTurf t;
  CHECK(t.down(3.f, 2.f) == 0.f);
  t.roll({-2.f, -5.f, 0.f}, {8.f, -5.f, 0.f}, 0.14f, 1.f);
  V3 way{};
  CHECK(t.down(3.f, -5.f, &way) > 0.6f);
  CHECK(way.x == doctest::Approx(1.f));
  CHECK(t.down(3.f, -4.5f) == 0.f);
  CHECK(t.down(9.f, -5.f) == 0.f);
  // a lighter wheel the other way turns it, and does not raise it
  const float was = t.down(3.f, -5.f);
  t.roll({8.f, -5.f, 0.f}, {-2.f, -5.f, 0.f}, 0.14f, 0.9f);
  CHECK(t.down(3.f, -5.f, &way) >= was - 0.02f);
  CHECK(way.x < 0.f);
}

TEST_CASE("the_window_round_the_eye_holds_each_cell_at_its_own_place") {
  PressedTurf t;
  t.roll({-101.f, 57.f, 0.f}, {-99.f, 57.f, 0.f}, 0.3f, 1.f);
  std::vector<signed char> w;
  REQUIRE(t.window(-95.f, 60.f, w));
  CHECK_FALSE(t.window(-95.f, 60.f, w));
  auto cell = [&](float x, float y) {
    const int n = PressedTurf::kWindow, ix = int(std::floor(x / PressedTurf::kCell)), iy = int(std::floor(y / PressedTurf::kCell));
    return w[size_t(2 * (((iy % n + n) % n) * n + (ix % n + n) % n))];
  };
  CHECK(cell(-100.f, 57.f) > 100);
  CHECK(cell(-100.f, 58.f) == 0);
  // far away it is not in the window
  REQUIRE(t.window(200.f, 60.f, w));
  CHECK(cell(-100.f, 57.f) == 0);
}
