#include <doctest/doctest.h>
#include "ContactShadow.h"
#include <cmath>

using namespace race;

namespace {
// a car standing level on flat ground at height g: wheelbase 2.6 m, track 1.55 m,
// CoM 0.5 m up, tyres 0.32 m
ShadowInput level(float g, float lift = 0.f) {
  ShadowInput in;
  in.pos = {10, 20, g + 0.5f + lift};
  in.origin = {0, 0, -0.5f};
  in.footMin = {-2.2f, -0.9f, 0.16f};
  in.footMax = {2.2f, 0.9f, 0.16f};
  in.tyreRadius = 0.32f;
  const float hx[4] = {1.3f, 1.3f, -1.3f, -1.3f}, hy[4] = {0.775f, -0.775f, 0.775f, -0.775f};
  for (int i = 0; i < 4; ++i) {
    in.hardpoint[i] = {hx[i], hy[i], 0.f};
    in.contact[i] = {in.pos.x + hx[i], in.pos.y + hy[i], g};
    in.centre[i] = {in.pos.x + hx[i], in.pos.y + hy[i], g + 0.32f + lift};
  }
  return in;
}
}  // namespace

TEST_CASE("contact_shadow_alpha_fades_between_its_heights") {
  CHECK(shadowAlpha(0.10f, 0.2f, 0.8f) == doctest::Approx(1.f));
  CHECK(shadowAlpha(0.50f, 0.2f, 0.8f) == doctest::Approx(0.5f));
  CHECK(shadowAlpha(0.90f, 0.2f, 0.8f) == doctest::Approx(0.f));
}

TEST_CASE("under_cloud_a_car_hides_the_sky_below_it_and_beside_it") {
  const float L = 2.2f, W = 0.9f, h = 0.16f;
  CHECK(skyHidden(0.f, 0.f, L, W, h) > 0.95f);                                        // black beneath its middle
  CHECK(skyHidden(0.f, W, L, W, h) == doctest::Approx(0.5f).epsilon(0.02));           // half the sky at its sill
  CHECK(skyHidden(L, W, L, W, h) == doctest::Approx(0.25f).epsilon(0.02));            // a quarter at a corner
  CHECK(skyHidden(0.f, W + 1.f, L, W, h) == doctest::Approx(0.5f * (1.f - std::sqrt(0.5f))).epsilon(0.1));  // as far off as it is high
  for (float y = 0.f; y < 3.f; y += 0.05f) CHECK(skyHidden(0.f, y + 0.05f, L, W, h) <= skyHidden(0.f, y, L, W, h));
  const ContactShadows s = contactShadows(level(3.f));
  CHECK(s.sky.corner[0].x - 10.f == doctest::Approx(2.2f + kSkyReach));
  CHECK(s.sky.corner[2].y - 20.f == doctest::Approx(-0.9f - kSkyReach));
  CHECK(s.sky.corner[1].z == doctest::Approx(3.02f).epsilon(1e-4));
  CHECK(contactShadows(level(3.f, 1.f)).sky.alpha[0] == doctest::Approx(0.f));        // and none under a car in the air
}

TEST_CASE("contact_shadow_full_under_a_standing_car_gone_under_a_jumping_one") {
  const ContactShadows s = contactShadows(level(3.f));
  for (int k = 0; k < 4; ++k) {
    CHECK(s.body.alpha[k] == doctest::Approx(1.f));
    CHECK(s.body.corner[k].z == doctest::Approx(3.02f).epsilon(1e-4));  // on the ground, 2 cm up
  }
  for (int i = 0; i < 4; ++i)
    for (int k = 0; k < 4; ++k) CHECK(s.wheel[i].alpha[k] == doctest::Approx(1.f));
  // the quad is the footprint: clear for 15 cm in from its outline, fully dark from 45 cm in
  CHECK(s.body.corner[0].x - 10.f == doctest::Approx(2.2f));
  CHECK(s.body.inU * 4.4f == doctest::Approx(0.15f));
  CHECK((s.body.inU + s.body.edgeU) * 4.4f == doctest::Approx(0.45f));
  CHECK((s.body.inV + s.body.edgeV) * 1.8f == doctest::Approx(0.45f));
  // a tyre's reaches past its own width on every side, however wide it is
  ShadowInput wide = level(3.f);
  for (float& h : wide.tyreHalf) h = 0.19f;
  const ShadowQuad w = contactShadows(wide).wheel[0];
  CHECK(w.inV == doctest::Approx(0.19f));
  CHECK(w.corner[0].y - wide.contact[0].y == doctest::Approx(0.19f + kTyreReach));
  const ContactShadows up = contactShadows(level(3.f, 1.f));
  for (int k = 0; k < 4; ++k) CHECK(up.body.alpha[k] == doctest::Approx(0.f));
  for (int i = 0; i < 4; ++i) CHECK(up.wheel[i].alpha[0] == doctest::Approx(0.f));
}

TEST_CASE("contact_shade_takes_the_skys_light_only") {
  CHECK(contactShade(0.8f, 1.f, 4.f, 1.f) == doctest::Approx(0.16f));  // in the sun: a fifth of the light is the sky's
  CHECK(contactShade(0.8f, 1.f, 4.f, 0.f) == doctest::Approx(0.8f));   // in shade: all of it
  CHECK(contactShade(0.8f, 0.f, 0.f, 1.f) == doctest::Approx(0.f));
}

TEST_CASE("contact_shadow_lighter_under_the_raised_side") {
  // rolled 20 degrees, left side up (about +x): the left corners stand higher
  ShadowInput in = level(0.f);
  const float a = 20.f * 3.14159265f / 180.f;
  in.rot.m[1][1] = std::cos(a); in.rot.m[1][2] = -std::sin(a);
  in.rot.m[2][1] = std::sin(a); in.rot.m[2][2] = std::cos(a);
  const ContactShadows s = contactShadows(in);
  float left = 0, right = 0;
  for (int k = 0; k < 4; ++k) (s.body.corner[k].y > in.pos.y ? left : right) += s.body.alpha[k];
  CHECK(left < right);
}

TEST_CASE("the_road_under_a_leaning_car_is_where_its_tyres_stand") {
  // squatting 2 degrees and rolled 3 to the left over a level road: the road under the tail, 1.1 m behind the rear wheels, as the car's frame has it
  const float squat = 2.f / 57.3f, roll = 3.f / 57.3f;
  auto road = [&](float x, float y) { return -0.5f + squat * x + roll * y; };
  const V3 t[4] = {{1.3f, 0.8f, road(1.3f, 0.8f)}, {1.3f, -0.8f, road(1.3f, -0.8f)}, {-1.4f, 0.82f, road(-1.4f, 0.82f)}, {-1.4f, -0.82f, road(-1.4f, -0.82f)}};
  const RoadUnder r = roadUnderCar(t, 0.04f);
  for (float y : {-0.9f, 0.f, 0.9f}) CHECK(r.at + r.along * -2.5f + r.across * y == doctest::Approx(road(-2.5f, y) + 0.04f).epsilon(0.01));
}

TEST_CASE("the_light_goes_out_of_the_gap_between_a_tread_and_the_road") {
  for (float deg : {10.f, 20.f, 30.f, 45.f, 60.f}) {
    CAPTURE(deg);
    const float p = deg * 0.0174533f, px = std::sin(p), h = 1.f - std::cos(p);
    double got = 0, all = 0;
    for (int k = 0; k < 20000; ++k) {  // every way the tread sees: the sky, or the road there with what sky it has
      const double a = (k + 0.5) / 20000 * 6.283185307, dx = std::cos(a), dz = std::sin(a), w = dx * std::sin(p) - dz * std::cos(p);
      if (w <= 0) continue;
      const double x = dz < 0 ? px - h / dz * dx : 0.0;
      got += w * (dz < 0 ? x * x / (x * x + 1) : 1.0);
      all += w;
    }
    CHECK(tyreOpen(h) == doctest::Approx(got / all).epsilon(0.05));
  }
  CHECK(tyreOpen(0.f) == 0.f);
}
