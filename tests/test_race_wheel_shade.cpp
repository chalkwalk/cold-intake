#include <doctest/doctest.h>
#include "../race/sim/WheelShade.h"

using namespace race;

namespace {
// a disc across the wheel at depth y
std::vector<float> plate(float r, float y) {
  return {-r, y, -r, r, y, -r, r, y, r, -r, y, -r, r, y, r, -r, y, r};
}
}  // namespace

TEST_CASE("a_wheel_is_open_at_its_face_and_dark_behind_it") {
  WheelShade w(0.32f, 0.23f, 0.11f);
  // nothing in it: the face's plane looks out, the arch side sees none of the day
  CHECK(w.open({0, 0.108f, 0}, {0, 1, 0}) > 0.95f);
  CHECK(w.open({0, 0, 0}, {0, -1, 0}) == 0.f);
  // down a well as deep as its radius, half of it is seen (r2 / (r2 + d2))
  CHECK(w.open({0, -0.09f, 0}, {0, 1, 0}) == doctest::Approx(0.23f * 0.23f / (0.23f * 0.23f + 0.2f * 0.2f)).epsilon(0.12));
  // the barrel's wall sees out less than half the way round, and less the deeper in
  const float near = w.open({0.225f, 0.07f, 0}, {-1, 0, 0}), deep = w.open({0.225f, -0.07f, 0}, {-1, 0, 0});
  CHECK(near < 0.5f);
  CHECK(deep < 0.6f * near);
  // spokes in front take the rest
  w.add(plate(0.17f, 0.05f), 3);
  CHECK(w.open({0, -0.09f, 0}, {0, 1, 0}) < 0.25f);
  CHECK(w.open({0, 0.05f, 0}, {0, 1, 0}) > 0.8f);
}

TEST_CASE("light_that_bounces_fills_a_pale_wheel_more_than_a_black_one") {
  CHECK(manyBounces(1.f, 0.6f) == doctest::Approx(1.f));
  CHECK(manyBounces(0.3f, 0.f) == doctest::Approx(0.3f));
  CHECK(manyBounces(0.3f, 0.6f) > 1.5f * 0.3f);
}
