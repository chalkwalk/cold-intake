// The cars' mirrors (race/sim/Mirror).
#include "Mirror.h"
#include <doctest/doctest.h>
#include <cmath>

using namespace race;

namespace {
std::vector<MirrorGlass> coupe(CarStyle& st) {
  st = CarStyle{};
  return mirrorsFor(st, {{0.384f, -0.117f, 1.169f}, {0.416f, 0.117f, 1.231f}}, {{0.615f, 0.90f, 0.919f}, {0.728f, 1.058f, 0.985f}});
}
}  // namespace

TEST_CASE("each_mirror_shows_its_driver_what_is_behind") {
  CarStyle st;
  const auto g = coupe(st);
  REQUIRE(g.size() == 3);
  for (const MirrorGlass& m : g) {
    const V3 r = mirrorRay(m, st.eye, 0.f, 0.f);
    CHECK(r.x < -0.97f);                  // back down the road
    CHECK(dot(r, m.view) > 0.998f);       // the way it was set
    CHECK(dot(m.n, st.eye - m.centre) > 0.f);  // its face to the driver
    CHECK(m.centre.x + m.hw * std::fabs(m.u.x) < (m.door ? 0.615f : 0.384f));  // clear of its housing
  }
  // the door mirrors look outwards, each to its own side
  CHECK(g[1].centre.y > 0.9f);
  CHECK(mirrorRay(g[1], st.eye, 0, 0).y > 0.05f);
  CHECK(mirrorRay(g[2], st.eye, 0, 0).y < -0.05f);
}

TEST_CASE("a_mirror_swaps_left_and_right_and_a_convex_one_sees_wider") {
  CarStyle st;
  auto g = coupe(st);
  // the edge of the glass nearer the driver's left (+y) shows what is further to the car's left
  const MirrorGlass& in = g[0];
  const float s = in.u.y > 0 ? 1.f : -1.f;
  CHECK(mirrorRay(in, st.eye, s * in.hw, 0).y > mirrorRay(in, st.eye, -s * in.hw, 0).y);
  CHECK(mirrorRay(in, st.eye, 0, in.hh).z > mirrorRay(in, st.eye, 0, -in.hh).z);  // (and up stays up)
  float across, up, flatAcross, flatUp;
  mirrorField(g[1], st.eye, across, up);
  MirrorGlass flat = g[1];
  flat.radius = 0.f;
  mirrorField(flat, st.eye, flatAcross, flatUp);
  MESSAGE("half the door mirror's field: convex " << std::atan(across) * 57.3f << " deg, flat " << std::atan(flatAcross) * 57.3f);
  CHECK(across > 1.4f * flatAcross);
  CHECK(std::atan(across) * 57.3f < 25.f);
}

TEST_CASE("the_single_seaters_mirrors_show_the_tyre_low_and_the_road_beside_it") {
  const CarStyle st = carStyleFor("formula_v10");
  const auto g = mirrorsFor(st, {}, {{0.449f, 0.39f, 0.672f}, {0.591f, 0.481f, 0.734f}});
  REQUIRE(g.size() == 2);
  for (const MirrorGlass& m : g) {
    const float side = m.centre.y > 0 ? 1.f : -1.f;
    // well inside the driver's picture (60 degrees high, 16:9)
    const V3 at = m.centre - st.eye;
    CHECK((std::fabs(at.y) + m.hw) / at.x < 0.95f);
    // the tyre's top edge (0.66 m up, at the axle) a quarter of the way up the glass
    const V3 to = V3{-0.5f * st.wheelbase, side * 0.71f, 0.33f} - m.centre;
    const float top = std::atan2(to.z, std::hypot(to.x, to.y)) + std::asin(0.33f / len(to));
    float up = 9.f, near = 1e9f;
    for (int i = -40; i <= 40; ++i)
      for (int j = -40; j <= 40; ++j) {
        const V3 r = mirrorRay(m, st.eye, m.hw * i / 40.f, m.hh * j / 40.f);
        const float e = std::hypot(std::atan2(r.y, -r.x) - std::atan2(to.y, -to.x), std::asin(r.z) - top);
        if (e < near) near = e, up = 0.5f + 0.5f * j / 40.f / 0.93f;  // (of the glass inside its rim)
      }
    MESSAGE("tyre top " << up << " of the way up; half width " << m.hw << ", turned " << std::atan2(m.view.y, -m.view.x) * 57.3f);
    CHECK(near < 0.01f);
    CHECK(up == doctest::Approx(0.25f).epsilon(0.15f));
  }
}
