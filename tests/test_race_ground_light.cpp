#include <doctest/doctest.h>
#include "../race/sim/GroundLight.h"
#include "../race/sim/Standing.h"
#include "../race/sim/Track.h"
#include <cmath>

using namespace race;

TEST_CASE("the_ground_beside_a_car_lights_it_by_its_colour_and_whether_the_sun_gets_there") {
  const Track gravel = Track::flat(SurfaceType::Gravel), tarmac = Track::flat(SurfaceType::Tarmac);
  const V3 sun = norm(V3{0.f, 1.f, 0.7f});  // from the left, 35 degrees up
  const float s = std::hypot(sun.x, sun.y);
  REQUIRE(s > 0.f);
  auto at = [&](const Track& t, const Standing* st, float wet = 0.f) { return GroundLight::at(t, st, {0, 0, 0.5f}, {1, 0, 0}, 2.2f, 0.9f, 1.4f, sun, 1.f, 0.2f, wet); };
  const GroundLight g = at(gravel, nullptr), r = at(tarmac, nullptr);
  // pale gravel throws back three times what tarmac does, and warmer
  CHECK(g.side[2].x > 2.5f * r.side[2].x);
  CHECK(g.side[2].x > 1.5f * g.side[2].z);
  // on the side away from the sun the car's own shadow lies: only part of the ground there is lit
  CHECK(g.side[3].x < 0.75f * g.side[2].x);
  CHECK(g.side[3].x > 0.f);
  CHECK(at(gravel, nullptr, 1.f).side[2].x == doctest::Approx(0.67f * g.side[2].x));
  // behind a tall house toward the sun: the sky's share alone
  Standing st(128, -64.f, -64.f, 128.f, [](float, float) { return 0.f; }, {0.1f, 0.1f, 0.1f});
  st.crown({0.f, 20.f, 0.f}, 14.f, 60.f, {0.3f, 0.3f, 0.3f});
  const GroundLight dark = at(gravel, &st);
  CHECK(dark.side[2].x == doctest::Approx(0.292f * 0.2f).epsilon(0.02));
}

TEST_CASE("the_ground_map_holds_the_grounds_colour_height_and_where_the_sun_gets") {
  const Track gravel = Track::flat(SurfaceType::Gravel);
  const V3 sun = norm(V3{0.f, 1.f, 0.7f});
  GroundMap g(gravel, 64, -64.f, -64.f, 128.f);
  Standing st(128, -64.f, -64.f, 128.f, [](float, float) { return 0.f; }, {0.1f, 0.1f, 0.1f});
  st.crown({0.f, 20.f, 0.f}, 8.f, 20.f, {0.3f, 0.3f, 0.3f});
  g.light(&st, sun);
  auto k = [&](float x, float y) { return size_t((y + 64.f) / 2.f) * 64u + size_t((x + 64.f) / 2.f); };
  CHECK(g.colour[k(0, 0)].x == doctest::Approx(0.292f));
  CHECK(std::fabs(g.height[k(10, 10)]) < 0.02f);
  CHECK(g.sun[k(0, 4)] == 0.f);    // behind it, from the sun
  CHECK(g.sun[k(0, 45)] == 1.f);   // before it
  CHECK(g.sun[k(30, 4)] == 1.f);   // beside its shadow
  CHECK(len(g.at(32, 32) - V3{1.f, 1.f, 0.f}) < 0.02f);
  g.light(nullptr, sun);
  CHECK(g.sun[k(0, 4)] == 1.f);
}

TEST_CASE("the_sky_is_hidden_by_what_stands_round_a_place") {
  const Track t = Track::flat(SurfaceType::Tarmac);
  auto flat = [](float, float) { return 0.f; };
  Standing none(256, -128.f, -128.f, 256.f, flat, {0.1f, 0.1f, 0.1f}), ring = none;
  // a round wall 20 m off and 20.8 m high: 45 degrees from 0.8 m up, so it hides half of the light, 0.85 solid
  for (int j = 0; j < ring.n; ++j)
    for (int i = 0; i < ring.n; ++i) {
      const float r = std::hypot(ring.x0 + float(i) + 0.5f, ring.y0 + float(j) + 0.5f);
      if (r > 20.f && r < 60.f) ring.rgbz[(size_t(j) * size_t(ring.n) + size_t(i)) * 4 + 3] = 20.8f;
    }
  GroundMap g(t, 64, -128.f, -128.f, 256.f);
  const size_t mid = 32 * 64 + 32;
  g.open(none);
  CHECK(g.sky[mid] == doctest::Approx(1.f));
  CHECK(g.round[mid].x == doctest::Approx(0.f));
  g.open(ring);
  CHECK(g.sky[mid] == doctest::Approx(1.f - 0.85f * 0.5f).epsilon(0.12));
  CHECK(g.skyUp[mid] > g.sky[mid] + 0.1f);  // higher up, more of it
  CHECK(g.round[mid].x == doctest::Approx(0.1f * (1.f - g.sky[mid])).epsilon(0.02));
}

TEST_CASE("a_wall_in_the_sun_colours_the_street_before_it_and_one_in_shade_does_not") {
  const Track t = Track::flat(SurfaceType::Tarmac);
  Standing st(256, -128.f, -128.f, 256.f, [](float, float) { return 0.f; }, {0.1f, 0.1f, 0.1f});
  // a red wall to the east of the street, a blue one to the west, both 12 m off and 12 m high
  for (int j = 0; j < st.n; ++j)
    for (int i = 0; i < st.n; ++i) {
      const float x = st.x0 + float(i) + 0.5f;
      if (std::fabs(x) < 12.f || std::fabs(x) > 20.f) continue;
      float* q = &st.rgbz[(size_t(j) * size_t(st.n) + size_t(i)) * 4];
      q[0] = x > 0.f ? 0.5f : 0.05f; q[1] = 0.05f; q[2] = x > 0.f ? 0.05f : 0.5f; q[3] = 12.f;
    }
  GroundMap g(t, 64, -128.f, -128.f, 256.f);
  g.open(st);
  const size_t mid = 32 * 64 + 32;
  auto under = [&](V3 sun) { sun = norm(sun); g.sun.assign(g.sky.size(), 1.f); g.light(&st, sun); g.bounce(sun); return g.round[mid]; };
  const V3 afternoon = under({-1.f, 0.f, 1.2f});  // the sun in the west shines on the eastern wall
  const float strong = g.roundSun[mid];
  const V3 morning = under({1.f, 0.f, 1.2f});
  CHECK(afternoon.x > 1.5f * afternoon.z);
  CHECK(morning.z > 1.5f * morning.x);
  under({0.f, 1.f, 1.2f});  // along the street: neither faces it
  CHECK(g.roundSun[mid] < 0.6f * strong);
}
